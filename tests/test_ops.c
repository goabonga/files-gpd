/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "check.h"
#include "ops.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/files-ops-XXXXXX";

static void make_path(char *buf, size_t cap, const char *name)
{
	snprintf(buf, cap, "%s/%s", root, name);
}

static void write_text(const char *name, const char *text)
{
	char path[160];
	FILE *f;

	make_path(path, sizeof(path), name);
	f = fopen(path, "w");
	CHECK(f != NULL);
	if (!f)
		return;
	fputs(text, f);
	fclose(f);
}

/* Whether name holds exactly text. */
static bool holds(const char *name, const char *text)
{
	char path[160], buf[64] = {0};
	FILE *f;

	make_path(path, sizeof(path), name);
	f = fopen(path, "r");
	if (!f)
		return false;
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	return n == strlen(text) && memcmp(buf, text, n) == 0;
}

static bool present(const char *name)
{
	char path[160];
	struct stat st;

	make_path(path, sizeof(path), name);
	return lstat(path, &st) == 0;
}

static void test_rename(void)
{
	char path[160], renamed[160], expected[160], error[256];

	write_text("one.txt", "one");
	write_text("two.txt", "two");
	make_path(path, sizeof(path), "one.txt");
	make_path(expected, sizeof(expected), "three.txt");
	CHECK(files_ops_rename(path, "three.txt", renamed, sizeof(renamed),
			       error, sizeof(error)));
	CHECK(strcmp(renamed, expected) == 0);
	CHECK(!present("one.txt") && holds("three.txt", "one"));
	/* An entry that exists is kept. */
	make_path(path, sizeof(path), "three.txt");
	CHECK(!files_ops_rename(path, "two.txt", renamed, sizeof(renamed),
				error, sizeof(error)));
	CHECK(strcmp(error, "two.txt: already exists") == 0);
	CHECK(holds("two.txt", "two") && holds("three.txt", "one"));
	/* The same name changes nothing. */
	CHECK(files_ops_rename(path, "three.txt", renamed, sizeof(renamed),
			       error, sizeof(error)));
	CHECK(holds("three.txt", "one"));
	/* Names that would leave the folder or name none. */
	const char *invalid[] = {"", ".", "..", "sub/four.txt", "/four.txt"};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		CHECK(!files_ops_rename(path, invalid[i], renamed,
					sizeof(renamed), error, sizeof(error)));
		CHECK(strstr(error, "not a valid name") != NULL);
	}
	CHECK(holds("three.txt", "one"));
	/* A missing entry. */
	make_path(path, sizeof(path), "missing.txt");
	CHECK(!files_ops_rename(path, "found.txt", renamed, sizeof(renamed),
				error, sizeof(error)));
	CHECK(strcmp(error, "found.txt: No such file or directory") == 0);
}

static void test_delete(void)
{
	char path[160], target[160], error[256];

	write_text("kept.txt", "kept");
	make_path(path, sizeof(path), "tree");
	CHECK(mkdir(path, 0755) == 0);
	make_path(path, sizeof(path), "tree/inner");
	CHECK(mkdir(path, 0755) == 0);
	write_text("tree/inner/deep.txt", "deep");
	write_text("tree/top.txt", "top");
	/* A link inside goes, what it points to stays. */
	make_path(target, sizeof(target), "kept.txt");
	make_path(path, sizeof(path), "tree/link");
	CHECK(symlink(target, path) == 0);
	make_path(path, sizeof(path), "tree");
	CHECK(files_ops_delete(path, error, sizeof(error)));
	CHECK(!present("tree"));
	CHECK(holds("kept.txt", "kept"));
	/* A file. */
	make_path(path, sizeof(path), "kept.txt");
	CHECK(files_ops_delete(path, error, sizeof(error)));
	CHECK(!present("kept.txt"));
	/* A missing entry. */
	CHECK(!files_ops_delete(path, error, sizeof(error)));
	CHECK(strstr(error, "No such file or directory") != NULL);
}

/* Removes the files the tests leave, then the folder. */
static void clean(void)
{
	const char *names[] = {"two.txt", "three.txt"};
	char path[160];

	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		make_path(path, sizeof(path), names[i]);
		unlink(path);
	}
	CHECK(rmdir(root) == 0);
}

int main(void)
{
	if (!mkdtemp(root))
		return 1;
	test_rename();
	test_delete();
	clean();
	return check_report();
}
