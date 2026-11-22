/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "preview.h"
#include "archive_list.h"
#include "highlight.h"
#include "info.h"
#include "media.h"
#include "mime.h"

#include <ctui/text.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define TAB_WIDTH 4
#define FOLDER_ENTRIES 65536 /* sorted at most, the rest is counted */
#define TEXT_CAP                                                               \
	((size_t)4 * FILES_PREVIEW_BYTES + (size_t)64 * FILES_PREVIEW_LINES)
#define SPAN_CAP ((size_t)8 * FILES_PREVIEW_LINES)

const int files_syntax_pairs[FILES_SYNTAX_COUNT] = {
    [FILES_SYNTAX_PLAIN] = 0,
    [FILES_SYNTAX_COMMENT] = CTUI_PAIR_GAUGE_EMPTY,
    [FILES_SYNTAX_STRING] = CTUI_PAIR_GAUGE_YELLOW,
    [FILES_SYNTAX_KEYWORD] = CTUI_PAIR_GAUGE_RED,
    [FILES_SYNTAX_NUMBER] = CTUI_PAIR_GAUGE_GREEN,
    [FILES_SYNTAX_PREPROCESSOR] = CTUI_PAIR_CURSOR,
};

typedef struct builder {
	files_preview *out;
	int columns;
	bool unicode;
} builder;

static bool full(const builder *p)
{
	return p->out->doc.line_count >= p->out->doc.line_cap;
}

/* Starts a new line; false when there is no room left. */
static bool line(builder *p)
{
	ctui_rt_doc *doc = &p->out->doc;

	if (full(p))
		return false;
	doc->lines[doc->line_count++] =
	    (ctui_rt_line){.first = doc->span_count, .count = 0};
	return true;
}

/* Appends text to the current line in the colours of pair. */
static void span(builder *p, int pair, const char *text)
{
	ctui_rt_doc *doc = &p->out->doc;
	char clean[CTUI_TEXT_MAX];
	size_t length;

	if (!doc->line_count || !*text)
		return;
	ctui_sanitize(clean, sizeof(clean), text, p->unicode);
	length = strlen(clean);
	if (doc->text_len + length > doc->text_cap ||
	    (doc->span_count == doc->span_cap &&
	     !(doc->lines[doc->line_count - 1].count &&
	       doc->spans[doc->span_count - 1].pair == pair)))
		return;
	memcpy(doc->text + doc->text_len, clean, length);
	ctui_span *last =
	    doc->span_count ? &doc->spans[doc->span_count - 1] : NULL;
	if (doc->lines[doc->line_count - 1].count && last &&
	    last->pair == pair && !last->attrs &&
	    last->text + last->len == doc->text + doc->text_len) {
		/* The same colour goes on: one span. */
		last->len += length;
		doc->text_len += length;
		return;
	}
	doc->spans[doc->span_count++] = (ctui_span){
	    .text = doc->text + doc->text_len, .len = length, .pair = pair};
	doc->text_len += length;
	doc->lines[doc->line_count - 1].count++;
}

/* A line of plain text. */
static void add(builder *p, const char *text)
{
	if (line(p))
		span(p, 0, text);
}

static void highlighted(void *context, files_syntax kind, const char *text,
			size_t length)
{
	builder *p = context;
	char piece[CTUI_TEXT_MAX];

	if (length >= sizeof(piece))
		length = sizeof(piece) - 1;
	memcpy(piece, text, length);
	piece[length] = '\0';
	span(p, files_syntax_pairs[kind], piece);
}

/* Copies the line [start, end) with the tabs expanded and the other control
 * characters shown as dots, in the colours of highlighter when there is
 * one. */
static void text_line(builder *p, files_highlighter *highlighter,
		      const char *start, const char *end)
{
	char row[CTUI_TEXT_MAX];
	size_t n = 0, column = 0;

	for (const char *c = start; c < end && n + TAB_WIDTH < sizeof(row);
	     c++) {
		unsigned char ch = (unsigned char)*c;
		if (ch == '\t') {
			do
				row[n++] = ' ';
			while (++column % TAB_WIDTH);
		} else if (ch == '\r' && c + 1 == end) {
			break;
		} else {
			row[n++] = ch < 32 || ch == 127 ? '.' : (char)ch;
			if ((ch & 0xc0u) != 0x80u)
				column++;
		}
	}
	row[n] = '\0';
	if (!highlighter)
		add(p, row);
	else if (!full(p) && line(p))
		files_highlighter_line(highlighter, row, highlighted, p);
}

/* libmagic decides; without its database, a NUL byte makes data binary. */
static bool binary(const unsigned char *data, size_t size)
{
	const char *encoding = files_mime_encoding(data, size);

	return encoding ? strcmp(encoding, "binary") == 0
			: memchr(data, 0, size) != NULL;
}

static void hex_dump(builder *p, const unsigned char *data, size_t size)
{
	/* "00000000 " then 3 columns and 1 character per byte, one space. */
	size_t per_row = p->columns > 14 ? (size_t)(p->columns - 10) / 4 : 1;
	char line[CTUI_TEXT_MAX];

	per_row = per_row >= 16 ? 16 : per_row >= 4 ? per_row & ~(size_t)3 : 1;
	for (size_t at = 0; at < size && !full(p); at += per_row) {
		int n = snprintf(line, sizeof(line), "%08zx ", at);
		for (size_t i = 0; i < per_row; i++)
			n += snprintf(line + n, sizeof(line) - (size_t)n,
				      at + i < size ? " %02x" : "   ",
				      at + i < size ? data[at + i] : 0);
		n += snprintf(line + n, sizeof(line) - (size_t)n, " ");
		for (size_t i = 0; i < per_row && at + i < size; i++)
			line[n++] = data[at + i] >= 32 && data[at + i] < 127
					? (char)data[at + i]
					: '.';
		line[n] = '\0';
		add(p, line);
	}
}

typedef struct archive_state {
	char **lines;
	size_t count;
} archive_state;

static void archive_entry_line(void *context, const char *path, int64_t size,
			       bool folder)
{
	archive_state *state = context;
	char text[CTUI_TEXT_MAX], human[32] = "";
	size_t length = strlen(path);

	if (!folder && size >= 0)
		files_info_size(human, sizeof(human), (uint64_t)size);
	snprintf(text, sizeof(text), "%10s  %s%s", human, path,
		 folder && length && path[length - 1] != '/' ? "/" : "");
	state->lines[state->count] = strdup(text);
	if (state->lines[state->count])
		state->count++;
}

/* The entries of the archive in fd, under a title; false when it holds
 * none. */
static bool archive_preview(builder *p, int fd)
{
	size_t max = FILES_PREVIEW_LINES - 3;
	archive_state state = {(char **)malloc(max * sizeof(char *)), 0};
	const char *format = NULL;
	char title[128];
	bool more = false;

	if (state.lines && lseek(fd, 0, SEEK_SET) == 0)
		format = files_archive_list(fd, max, archive_entry_line, &state,
					    &more);
	if (format) {
		if (line(p)) {
			span(p, CTUI_PAIR_HEADING, format);
			p->out->doc.spans[p->out->doc.span_count - 1].attrs =
			    CTUI_RT_BOLD;
		}
		snprintf(title, sizeof(title), "%zu%s %s", state.count,
			 more ? "+" : "",
			 state.count == 1 ? "entry" : "entries");
		if (line(p))
			span(p, CTUI_PAIR_MUTED, title);
		for (size_t i = 0; i < state.count; i++)
			add(p, state.lines[i]);
		if (!state.count)
			add(p, "(empty archive)");
		if (more)
			add(p, "...");
	}
	for (size_t i = 0; i < state.count; i++)
		free(state.lines[i]);
	free((void *)state.lines);
	return format != NULL;
}

/* Images, videos and sounds, by their MIME type; SVG is text and stays
 * one. */
static bool media_type(const char *type)
{
	return type && !strstr(type, "svg") &&
	       (strncmp(type, "image/", 6) == 0 ||
		strncmp(type, "video/", 6) == 0 ||
		strncmp(type, "audio/", 6) == 0 ||
		strcmp(type, "application/ogg") == 0);
}

static bool media_preview(builder *p, const char *path,
			  const unsigned char *data, size_t size)
{
	if (!media_type(files_mime_type(data, size)) ||
	    !files_media_load(&p->out->media, path))
		return false;
	p->out->has_media =
	    p->out->media.pixels != NULL || p->out->media.wave_frames > 0;
	for (size_t i = 0; i < p->out->media.line_count; i++) {
		if (!line(p))
			break;
		span(p, i ? CTUI_PAIR_MUTED : CTUI_PAIR_HEADING,
		     p->out->media.lines[i]);
		if (!i)
			p->out->doc.spans[p->out->doc.span_count - 1].attrs =
			    CTUI_RT_BOLD;
	}
	return true;
}

static void file_preview(builder *p, const char *path)
{
	unsigned char data[FILES_PREVIEW_BYTES];
	struct stat st;
	ssize_t got;
	size_t size = 0;
	int fd = open(path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);

	if (fd < 0) {
		add(p, strerror(errno));
		return;
	}
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
		close(fd);
		return;
	}
	while (size < sizeof(data) &&
	       ((got = read(fd, data + size, sizeof(data) - size)) > 0 ||
		(got < 0 && errno == EINTR)))
		if (got > 0)
			size += (size_t)got;
	if (!size) {
		close(fd);
		add(p, "(empty file)");
		return;
	}
	if (media_preview(p, path, data, size)) {
		close(fd);
		return;
	}
	if (binary(data, size)) {
		if (!archive_preview(p, fd))
			hex_dump(p, data, size);
		close(fd);
		return;
	}
	close(fd);
	const char *text = (const char *)data, *end = text + size;
	files_highlighter *highlighter =
	    files_highlighter_new(path, text, size);
	while (text < end && !full(p)) {
		const char *eol = memchr(text, '\n', (size_t)(end - text));
		text_line(p, highlighter, text, eol ? eol : end);
		text = eol ? eol + 1 : end;
	}
	if (highlighter)
		files_highlighter_free(highlighter);
}

typedef struct name {
	char *text;
	bool folder;
} name;

static int compare(const void *a, const void *b)
{
	const name *x = a, *y = b;

	if (x->folder != y->folder)
		return x->folder ? -1 : 1;
	int order = strcasecmp(x->text, y->text);
	return order ? order : strcmp(x->text, y->text);
}

static void folder_preview(builder *p, const char *path)
{
	DIR *dir = opendir(path);
	name *names;
	size_t count = 0, more = 0;
	const struct dirent *entry;
	char line[CTUI_TEXT_MAX];

	if (!dir) {
		add(p, strerror(errno));
		return;
	}
	names = malloc(FOLDER_ENTRIES * sizeof(*names));
	int fd = dirfd(dir);
	while (names) {
		struct stat st;
		entry = readdir(dir);
		if (!entry)
			break;
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		if (count == FOLDER_ENTRIES) {
			more++;
			continue;
		}
		names[count].folder =
		    fd >= 0 &&
		    fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 &&
		    S_ISDIR(st.st_mode);
		names[count].text = strdup(entry->d_name);
		if (names[count].text)
			count++;
	}
	closedir(dir);
	if (!names) {
		add(p, strerror(ENOMEM));
		return;
	}
	qsort(names, count, sizeof(*names), compare);
	if (!count)
		add(p, "(empty folder)");
	for (size_t i = 0; i < count; i++) {
		size_t left = count - i + more;
		if (p->out->doc.line_count + 1 == p->out->doc.line_cap &&
		    left > 1) {
			snprintf(line, sizeof(line), "... %zu more", left);
			add(p, line);
		} else {
			snprintf(line, sizeof(line), "%s%s", names[i].text,
				 names[i].folder ? "/" : "");
			add(p, line);
		}
		free(names[i].text);
	}
	free(names);
}

bool files_preview_init(files_preview *preview)
{
	preview->text = malloc(TEXT_CAP);
	preview->spans = malloc(SPAN_CAP * sizeof(*preview->spans));
	preview->lines = malloc(FILES_PREVIEW_LINES * sizeof(*preview->lines));
	bool ok = preview->text && preview->spans && preview->lines;
	ctui_rt_doc_init(&preview->doc, preview->text, ok ? TEXT_CAP : 0,
			 preview->spans, ok ? SPAN_CAP : 0, preview->lines,
			 ok ? FILES_PREVIEW_LINES : 0);
	return ok;
}

void files_preview_free(files_preview *preview)
{
	free(preview->text);
	free(preview->spans);
	free(preview->lines);
	files_media_free(&preview->media);
	preview->has_media = false;
	ctui_rt_doc_init(&preview->doc, NULL, 0, NULL, 0, NULL, 0);
	preview->text = NULL;
	preview->spans = NULL;
	preview->lines = NULL;
}

void files_preview_build(files_preview *preview, const char *path, int width,
			 bool unicode)
{
	builder p = {preview, width, unicode};
	struct stat st;

	preview->doc.span_count = preview->doc.line_count = 0;
	preview->doc.text_len = 0;
	files_media_free(&preview->media);
	preview->has_media = false;
	if (width < 1)
		return;
	if (lstat(path, &st) != 0)
		add(&p, strerror(errno));
	else if (S_ISDIR(st.st_mode))
		folder_preview(&p, path);
	else if (S_ISREG(st.st_mode))
		file_preview(&p, path);
	else
		add(&p, "(no preview)");
}
