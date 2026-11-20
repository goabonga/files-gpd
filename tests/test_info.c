/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "check.h"
#include "info.h"
#include "mime.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static char root[] = "/tmp/files-info-XXXXXX";

/* The panel line holding label, or NULL. */
static const char *line(const ctui_panel *panel, const char *label)
{
	char start[64];

	snprintf(start, sizeof(start), "  %-12s ", label);
	for (size_t i = 0; i < panel->count; i++)
		if (panel->lines[i].text &&
		    strncmp(panel->lines[i].text, start, strlen(start)) == 0)
			return panel->lines[i].text + strlen(start);
	return NULL;
}

static bool has(const ctui_panel *panel, const char *label, const char *value)
{
	const char *text = line(panel, label);

	if (text && strcmp(text, value) == 0)
		return true;
	fprintf(stderr, "  %s: expected \"%s\", got \"%s\"\n", label, value,
		text ? text : "(none)");
	return false;
}

static void make_path(char *buf, size_t cap, const char *name)
{
	snprintf(buf, cap, "%s/%s", root, name);
}

static void test_sizes(void)
{
	char buf[32];

	files_info_size(buf, sizeof(buf), 0);
	CHECK(strcmp(buf, "0 B") == 0);
	files_info_size(buf, sizeof(buf), 1023);
	CHECK(strcmp(buf, "1023 B") == 0);
	files_info_size(buf, sizeof(buf), 1024);
	CHECK(strcmp(buf, "1.0 KiB") == 0);
	files_info_size(buf, sizeof(buf), 1234);
	CHECK(strcmp(buf, "1.2 KiB") == 0);
	files_info_size(buf, sizeof(buf), (uint64_t)5 * 1024 * 1024);
	CHECK(strcmp(buf, "5.0 MiB") == 0);
	files_info_size(buf, sizeof(buf),
			(uint64_t)3 * 1024 * 1024 * 1024 * 1024);
	CHECK(strcmp(buf, "3.0 TiB") == 0);
}

static void test_file(void)
{
	char path[128];
	ctui_panel panel;
	struct timespec times[2] = {{1767323040, 0}, {1767323040, 0}};
	FILE *f;

	make_path(path, sizeof(path), "notes.txt");
	f = fopen(path, "w");
	CHECK(f != NULL);
	if (!f)
		return;
	for (int i = 0; i < 1234; i++)
		fputc('x', f);
	fclose(f);
	chmod(path, 0640);
	utimensat(AT_FDCWD, path, times, 0);
	ctui_panel_init(&panel);
	files_info_build(&panel, path);
	CHECK(has(&panel, "Name", "notes.txt"));
	CHECK(has(&panel, "Kind", "File"));
	CHECK(has(&panel, "MIME", "text/plain"));
	CHECK(has(&panel, "Charset", "us-ascii"));
	CHECK(has(&panel, "Size", "1.2 KiB (1234 B)"));
	CHECK(has(&panel, "Permissions", "-rw-r-----  0640"));
	CHECK(has(&panel, "Modified", "2026-01-02 03:04"));
	CHECK(has(&panel, "Accessed", "2026-01-02 03:04"));
	CHECK(line(&panel, "Owner") != NULL);
	CHECK(line(&panel, "Items") == NULL);
	ctui_panel_free(&panel);
}

static void test_folder(void)
{
	char path[128], child[160];
	ctui_panel panel;

	make_path(path, sizeof(path), "folder");
	mkdir(path, 0750);
	for (int i = 0; i < 2; i++) {
		snprintf(child, sizeof(child), "%s/%d", path, i);
		FILE *f = fopen(child, "w");
		CHECK(f != NULL);
		if (f)
			fclose(f);
	}
	ctui_panel_init(&panel);
	files_info_build(&panel, path);
	CHECK(has(&panel, "Kind", "Folder"));
	CHECK(has(&panel, "MIME", "inode/directory"));
	CHECK(line(&panel, "Charset") == NULL);
	CHECK(has(&panel, "Items", "2"));
	CHECK(has(&panel, "Permissions", "drwxr-x---  0750"));
	CHECK(line(&panel, "Size") == NULL);
	files_info_build(&panel, path);
	CHECK(has(&panel, "Items", "2"));
	ctui_panel_free(&panel);
}

static void test_symbolic_link(void)
{
	char path[128];
	ctui_panel panel;

	make_path(path, sizeof(path), "link");
	CHECK(symlink("notes.txt", path) == 0);
	ctui_panel_init(&panel);
	files_info_build(&panel, path);
	CHECK(has(&panel, "Name", "link"));
	CHECK(has(&panel, "Kind", "Symbolic link"));
	CHECK(has(&panel, "MIME", "inode/symlink"));
	CHECK(has(&panel, "Target", "notes.txt"));
	const char *mode = line(&panel, "Permissions");
	CHECK(mode && mode[0] == 'l');
	ctui_panel_free(&panel);
}

static void test_special_bits(void)
{
	char path[128];
	ctui_panel panel;

	make_path(path, sizeof(path), "shared");
	mkdir(path, 0700);
	chmod(path, 01777);
	ctui_panel_init(&panel);
	files_info_build(&panel, path);
	CHECK(has(&panel, "Permissions", "drwxrwxrwt  1777"));
	ctui_panel_free(&panel);
}

static void test_mime(void)
{
	static const unsigned char png[] = {0x89, 'P',	'N', 'G', '\r', '\n',
					    0x1a, '\n', 0,   0,	  0,	13,
					    'I',  'H',	'D', 'R'};
	const char *encoding;

	encoding = files_mime_encoding("plain text\n", 11);
	CHECK(encoding && strcmp(encoding, "us-ascii") == 0);
	encoding = files_mime_encoding(png, sizeof(png));
	CHECK(encoding && strcmp(encoding, "binary") == 0);
	CHECK(files_mime_file("/nonexistent/files-test") == NULL);
}

static void test_missing(void)
{
	char path[128];
	ctui_panel panel;

	make_path(path, sizeof(path), "missing");
	ctui_panel_init(&panel);
	files_info_build(&panel, path);
	CHECK(panel.count == 1);
	CHECK(panel.count && strstr(panel.lines[0].text, "No such file"));
	ctui_panel_free(&panel);
}

static void cleanup(void)
{
	static const char *const files[] = {"notes.txt", "folder/0", "folder/1",
					    "link"};
	static const char *const folders[] = {"folder", "shared"};
	char path[128];

	for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
		make_path(path, sizeof(path), files[i]);
		unlink(path);
	}
	for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++) {
		make_path(path, sizeof(path), folders[i]);
		rmdir(path);
	}
	rmdir(root);
}

int main(void)
{

	setenv("TZ", "UTC", 1);
	tzset();
	if (!mkdtemp(root))
		return 1;
	test_sizes();
	test_file();
	test_folder();
	test_symbolic_link();
	test_special_bits();
	test_mime();
	test_missing();
	files_mime_close();
	cleanup();
	return check_report();
}
