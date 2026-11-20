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

static void make_path(char *buf, size_t cap, const char *name)
{
	snprintf(buf, cap, "%s/%s", root, name);
}

static void write_file(const char *name, const void *data, size_t size)
{
	char path[128];
	FILE *f;

	make_path(path, sizeof(path), name);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (!f)
		return;
	CHECK(fwrite(data, 1, size, f) == size);
	fclose(f);
}

/* Builds the preview of name and returns its lines (count in *n). */
static ctui_panel panel;
static const ctui_panel_line *preview_of(const char *name, int width,
					 size_t lines, bool unicode, size_t *n)
{
	char path[128];

	make_path(path, sizeof(path), name);
	files_preview_build(&panel, path, width, lines, unicode);
	*n = panel.count;
	return panel.lines;
}

static bool line_is(const ctui_panel_line *line, const char *text)
{
	if (line && strcmp(line->text, text) == 0)
		return true;
	fprintf(stderr, "  expected \"%s\", got \"%s\"\n", text,
		line ? line->text : "(none)");
	return false;
}

static void test_text(void)
{
	static const char text[] =
	    "a\tb\r\nctrl\x1bx\n\n12345678901234567890\nlast";
	const ctui_panel_line *l;
	size_t n;

	write_file("text.c", text, sizeof(text) - 1);
	l = preview_of("text.c", 12, 10, true, &n);
	CHECK(n == 5);
	CHECK(line_is(&l[0], "  a   b"));
	CHECK(line_is(&l[1], "  ctrl.x"));
	CHECK(line_is(&l[2], "  "));
	CHECK(line_is(&l[3], "  1234567890"));
	CHECK(line_is(&l[4], "  last"));
	l = preview_of("text.c", 12, 2, true, &n);
	CHECK(n == 2 && line_is(&l[1], "  ctrl.x"));
}

static void test_unicode(void)
{
	static const char text[] = "caf\xc3\xa9 \xff!\n";
	const ctui_panel_line *l;
	size_t n;

	write_file("utf8.txt", text, sizeof(text) - 1);
	l = preview_of("utf8.txt", 40, 5, true, &n);
	CHECK(n == 1 && line_is(&l[0], "  caf\xc3\xa9 ?!"));
	l = preview_of("utf8.txt", 40, 5, false, &n);
	CHECK(n == 1 && strlen(l[0].text) == strlen("  cafe ?!"));
}

static void test_empty_file(void)
{
	const ctui_panel_line *l;
	size_t n;

	write_file("empty", "", 0);
	l = preview_of("empty", 40, 5, true, &n);
	CHECK(n == 1 && line_is(&l[0], "  (empty file)"));
}

static void test_binary(void)
{
	static const unsigned char data[] = {0x7f, 'E', 'L', 'F', 2,   1, 1,
					     0,	   0,	0,   0,	  0,   0, 0,
					     0,	   0,	3,   0,	  '>', 0};
	const ctui_panel_line *l;
	size_t n;

	write_file("program", data, sizeof(data));
	l = preview_of("program", 40, 10, true, &n);
	CHECK(n == 5);
	CHECK(line_is(&l[0], "  00000000  7f 45 4c 46 .ELF"));
	CHECK(line_is(&l[4], "  00000010  03 00 3e 00 ..>."));
	l = preview_of("program", 79, 10, true, &n);
	CHECK(n == 2);
	/* 16 bytes a row: the missing ones leave their three columns blank. */
	CHECK(n == 2 && strlen(l[1].text) == 2 + 9 + 16 * 3 + 1 + 4);
	CHECK(n == 2 &&
	      strncmp(l[1].text, "  00000010  03 00 3e 00   ", 26) == 0);
	CHECK(n == 2 &&
	      strcmp(l[1].text + strlen(l[1].text) - 5, " ..>.") == 0);
}

static void test_folder(void)
{
	static const char *const files[] = {"b.txt", "A.txt", "c.txt"};
	char path[128];
	const ctui_panel_line *l;
	size_t n;

	make_path(path, sizeof(path), "folder");
	mkdir(path, 0700);
	make_path(path, sizeof(path), "folder/zeta");
	mkdir(path, 0700);
	for (size_t i = 0; i < 3; i++) {
		char name[64];
		snprintf(name, sizeof(name), "folder/%s", files[i]);
		write_file(name, "", 0);
	}
	l = preview_of("folder", 40, 10, true, &n);
	CHECK(n == 4);
	CHECK(line_is(&l[0], "  zeta/"));
	CHECK(line_is(&l[1], "  A.txt"));
	CHECK(line_is(&l[2], "  b.txt"));
	CHECK(line_is(&l[3], "  c.txt"));
	l = preview_of("folder", 40, 2, true, &n);
	CHECK(n == 2);
	CHECK(line_is(&l[0], "  zeta/"));
	CHECK(line_is(&l[1], "  ... 3 more"));
	make_path(path, sizeof(path), "folder/zeta");
	l = preview_of("folder/zeta", 40, 3, true, &n);
	CHECK(n == 1 && line_is(&l[0], "  (empty folder)"));
}

static void test_nothing_to_open(void)
{
	char path[128];
	const ctui_panel_line *l;
	size_t n;

	make_path(path, sizeof(path), "pipe");
	CHECK(mkfifo(path, 0600) == 0);
	l = preview_of("pipe", 40, 5, true, &n);
	CHECK(n == 1 && line_is(&l[0], "  (no preview)"));
	make_path(path, sizeof(path), "link");
	CHECK(symlink("text.c", path) == 0);
	l = preview_of("link", 40, 5, true, &n);
	CHECK(n == 1 && line_is(&l[0], "  (no preview)"));
	l = preview_of("missing", 40, 5, true, &n);
	CHECK(n == 1 && strstr(l[0].text, "No such file"));
	preview_of("text.c", 40, 0, true, &n);
	CHECK(n == 0);
	preview_of("text.c", 2, 5, true, &n);
	CHECK(n == 0);
}

static void test_libmagic_decides(void)
{
	/* Mostly control characters but no NUL: text for libmagic. */
	static const char text[] = "\x1b[1mbold\x1b[0m\n";
	const ctui_panel_line *l;
	size_t n;

	write_file("escapes", text, sizeof(text) - 1);
	l = preview_of("escapes", 40, 5, true, &n);
	CHECK(n == 1 && line_is(&l[0], "  .[1mbold.[0m"));
}

static void cleanup(void)
{
	static const char *const names[] = {
	    "text.c",	    "utf8.txt",	    "empty", "program", "folder/b.txt",
	    "folder/A.txt", "folder/c.txt", "pipe",  "link",	"escapes"};
	char path[128];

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
	if (!mkdtemp(root))
		return 1;
	ctui_panel_init(&panel);
	test_text();
	test_unicode();
	test_empty_file();
	test_binary();
	test_folder();
	test_nothing_to_open();
	test_libmagic_decides();
	ctui_panel_free(&panel);
	files_mime_close();
	cleanup();
	return check_report();
}
