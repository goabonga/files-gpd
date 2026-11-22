/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "check.h"
#include "mime.h"
#include "preview.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/files-preview-XXXXXX";
static files_preview preview;

static void make_path(char *buf, size_t cap, const char *name)
{
	snprintf(buf, cap, "%s/%s", root, name);
}

static void write_file(const char *name, const void *data, size_t size)
{
	char path[160];
	FILE *f;

	make_path(path, sizeof(path), name);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (!f)
		return;
	CHECK(fwrite(data, 1, size, f) == size);
	fclose(f);
}

/* Builds the preview of name and returns its number of lines. */
static size_t preview_of(const char *name, int width, bool unicode)
{
	char path[160];

	make_path(path, sizeof(path), name);
	files_preview_build(&preview, path, width, unicode);
	return preview.doc.line_count;
}

static bool line_is(size_t row, const char *text)
{
	char out[1024] = "";

	if (ctui_rt_row_text(&preview.doc, 1000, false, row, out,
			     sizeof(out)) &&
	    strcmp(out, text) == 0)
		return true;
	fprintf(stderr, "  line %zu: expected \"%s\", got \"%s\"\n", row, text,
		out);
	return false;
}

static void test_text(void)
{
	static const char text[] =
	    "a\tb\r\nctrl\x1bx\n\n12345678901234567890\nlast";

	write_file("text.c", text, sizeof(text) - 1);
	CHECK(preview_of("text.c", 12, true) == 5);
	CHECK(line_is(0, "a   b"));
	CHECK(line_is(1, "ctrl.x"));
	CHECK(line_is(2, ""));
	CHECK(line_is(3, "12345678901234567890"));
	CHECK(line_is(4, "last"));
}

/* The kinds of the spans of a line, by their ctui pair. */
static bool has_pair(size_t row, int pair)
{
	const ctui_rt_line *l = &preview.doc.lines[row];

	for (size_t i = 0; i < l->count; i++)
		if (preview.doc.spans[l->first + i].pair == pair)
			return true;
	return false;
}

static void test_syntax(void)
{
	static const char code[] = "/* note */\nint\tx = 7;\n";
	static const char words[] = "int x = 7;\n";

	write_file("code.c", code, sizeof(code) - 1);
	CHECK(preview_of("code.c", 40, true) == 2);
	CHECK(line_is(0, "/* note */"));
	CHECK(line_is(1, "int x = 7;"));
	CHECK(has_pair(0, files_syntax_pairs[FILES_SYNTAX_COMMENT]));
	CHECK(has_pair(1, files_syntax_pairs[FILES_SYNTAX_KEYWORD]));
	CHECK(has_pair(1, files_syntax_pairs[FILES_SYNTAX_NUMBER]));
	/* Text without a known language stays plain. */
	write_file("notes", words, sizeof(words) - 1);
	CHECK(preview_of("notes", 40, true) == 1);
	CHECK(preview.doc.span_count == 1 && preview.doc.spans[0].pair == 0);
}

static void test_unicode(void)
{
	static const char text[] = "caf\xc3\xa9 \xff!\n";

	write_file("utf8.txt", text, sizeof(text) - 1);
	CHECK(preview_of("utf8.txt", 40, true) == 1);
	CHECK(line_is(0, "caf\xc3\xa9 ?!"));
	CHECK(preview_of("utf8.txt", 40, false) == 1);
	CHECK(preview.doc.text_len == strlen("cafe ?!"));
}

static void test_empty_file(void)
{
	write_file("empty", "", 0);
	CHECK(preview_of("empty", 40, true) == 1);
	CHECK(line_is(0, "(empty file)"));
}

static void test_binary(void)
{
	static const unsigned char data[] = {0x7f, 'E', 'L', 'F', 2,   1, 1,
					     0,	   0,	0,   0,	  0,   0, 0,
					     0,	   0,	3,   0,	  '>', 0};
	char row[256] = "";

	write_file("program", data, sizeof(data));
	CHECK(preview_of("program", 38, true) == 5);
	CHECK(line_is(0, "00000000  7f 45 4c 46 .ELF"));
	CHECK(line_is(4, "00000010  03 00 3e 00 ..>."));
	CHECK(preview_of("program", 77, true) == 2);
	/* 16 bytes a row: the missing ones leave their three columns blank. */
	CHECK(ctui_rt_row_text(&preview.doc, 1000, false, 1, row, sizeof(row)));
	CHECK(strlen(row) == 9 + 16 * 3 + 1 + 4);
	CHECK(strncmp(row, "00000010  03 00 3e 00   ", 24) == 0);
	CHECK(strcmp(row + strlen(row) - 5, " ..>.") == 0);
}

static void test_folder(void)
{
	static const char *const files[] = {"b.txt", "A.txt", "c.txt"};
	char path[160];

	make_path(path, sizeof(path), "folder");
	mkdir(path, 0700);
	make_path(path, sizeof(path), "folder/zeta");
	mkdir(path, 0700);
	for (size_t i = 0; i < 3; i++) {
		char name[64];
		snprintf(name, sizeof(name), "folder/%s", files[i]);
		write_file(name, "", 0);
	}
	CHECK(preview_of("folder", 40, true) == 4);
	CHECK(line_is(0, "zeta/"));
	CHECK(line_is(1, "A.txt"));
	CHECK(line_is(2, "b.txt"));
	CHECK(line_is(3, "c.txt"));
	CHECK(preview_of("folder/zeta", 40, true) == 1);
	CHECK(line_is(0, "(empty folder)"));
}

static void test_long_folder(void)
{
	char path[160], name[64];
	size_t total = FILES_PREVIEW_LINES + 10;

	make_path(path, sizeof(path), "many");
	mkdir(path, 0700);
	for (size_t i = 0; i < total; i++) {
		snprintf(name, sizeof(name), "many/%05zu", i);
		write_file(name, "", 0);
	}
	CHECK(preview_of("many", 40, true) == FILES_PREVIEW_LINES);
	CHECK(line_is(0, "00000"));
	snprintf(name, sizeof(name), "... %zu more",
		 total - FILES_PREVIEW_LINES + 1);
	CHECK(line_is(FILES_PREVIEW_LINES - 1, name));
	for (size_t i = 0; i < total; i++) {
		snprintf(name, sizeof(name), "many/%05zu", i);
		make_path(path, sizeof(path), name);
		unlink(path);
	}
	make_path(path, sizeof(path), "many");
	rmdir(path);
}

static void test_nothing_to_open(void)
{
	char path[160];

	make_path(path, sizeof(path), "pipe");
	CHECK(mkfifo(path, 0600) == 0);
	CHECK(preview_of("pipe", 40, true) == 1 && line_is(0, "(no preview)"));
	make_path(path, sizeof(path), "link");
	CHECK(symlink("text.c", path) == 0);
	CHECK(preview_of("link", 40, true) == 1 && line_is(0, "(no preview)"));
	CHECK(preview_of("missing", 40, true) == 1);
	CHECK(line_is(0, "No such file or directory"));
	CHECK(preview_of("text.c", 0, true) == 0);
}

static void test_libmagic_decides(void)
{
	/* Mostly control characters but no NUL: text for libmagic. */
	static const char text[] = "\x1b[1mbold\x1b[0m\n";

	write_file("escapes", text, sizeof(text) - 1);
	CHECK(preview_of("escapes", 40, true) == 1);
	CHECK(line_is(0, ".[1mbold.[0m"));
}

static void cleanup(void)
{
	static const char *const names[] = {
	    "text.c",	    "utf8.txt",	    "empty",	    "program",
	    "folder/b.txt", "folder/A.txt", "folder/c.txt", "pipe",
	    "link",	    "escapes",	    "code.c",	    "notes"};
	char path[160];

	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		make_path(path, sizeof(path), names[i]);
		unlink(path);
	}
	make_path(path, sizeof(path), "folder/zeta");
	rmdir(path);
	make_path(path, sizeof(path), "folder");
	rmdir(path);
	rmdir(root);
}

int main(void)
{
	if (!mkdtemp(root) || !files_preview_init(&preview))
		return 1;
	test_text();
	test_syntax();
	test_unicode();
	test_empty_file();
	test_binary();
	test_folder();
	test_long_folder();
	test_nothing_to_open();
	test_libmagic_decides();
	files_preview_free(&preview);
	files_mime_close();
	cleanup();
	return check_report();
}
