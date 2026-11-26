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

static mode_t mode_of(const char *name)
{
	char path[160];
	struct stat st;

	make_path(path, sizeof(path), name);
	return lstat(path, &st) == 0 ? st.st_mode & 07777u : 0;
}

static void test_copy(void)
{
	char path[160], copied[160], expected[160], error[256], link[160];

	write_text("song.txt", "la");
	make_path(path, sizeof(path), "song.txt");
	CHECK(chmod(path, 0640) == 0);
	/* A name in the same folder. */
	make_path(expected, sizeof(expected), "copy.txt");
	CHECK(files_ops_copy(path, "copy.txt", copied, sizeof(copied), error,
			     sizeof(error)));
	CHECK(strcmp(copied, expected) == 0);
	CHECK(holds("copy.txt", "la") && holds("song.txt", "la"));
	CHECK(mode_of("copy.txt") == 0640);
	/* Into a folder that exists, given relative or absolute. */
	make_path(path, sizeof(path), "box");
	CHECK(mkdir(path, 0750) == 0);
	make_path(path, sizeof(path), "song.txt");
	CHECK(files_ops_copy(path, "box/", copied, sizeof(copied), error,
			     sizeof(error)));
	CHECK(holds("box/song.txt", "la"));
	CHECK(!files_ops_copy(path, "box", copied, sizeof(copied), error,
			      sizeof(error)));
	CHECK(strstr(error, "box/song.txt: already exists") != NULL);
	make_path(expected, sizeof(expected), "box/other.txt");
	CHECK(files_ops_copy(path, expected, copied, sizeof(copied), error,
			     sizeof(error)));
	CHECK(holds("box/other.txt", "la"));
	/* A folder with what it holds, its link as a link. */
	make_path(path, sizeof(path), "box/inner");
	CHECK(mkdir(path, 0700) == 0);
	write_text("box/inner/deep.txt", "deep");
	make_path(path, sizeof(path), "box/link");
	CHECK(symlink("inner/deep.txt", path) == 0);
	make_path(path, sizeof(path), "box");
	CHECK(files_ops_copy(path, "crate", copied, sizeof(copied), error,
			     sizeof(error)));
	CHECK(holds("crate/song.txt", "la") &&
	      holds("crate/inner/deep.txt", "deep"));
	CHECK(mode_of("crate") == 0750 && mode_of("crate/inner") == 0700);
	make_path(path, sizeof(path), "crate/link");
	ssize_t n = readlink(path, link, sizeof(link) - 1);
	CHECK(n == (ssize_t)strlen("inner/deep.txt"));
	link[n > 0 ? n : 0] = '\0';
	CHECK(strcmp(link, "inner/deep.txt") == 0);
	/* The new path comes from the real folder. */
	make_path(path, sizeof(path), "song.txt");
	make_path(expected, sizeof(expected), "plain.txt");
	CHECK(files_ops_copy(path, "box/../plain.txt", copied, sizeof(copied),
			     error, sizeof(error)));
	CHECK(strcmp(copied, expected) == 0 && holds("plain.txt", "la"));
	/* Never inside itself, nor to nothing. */
	make_path(path, sizeof(path), "box");
	CHECK(!files_ops_copy(path, "box/inner", copied, sizeof(copied), error,
			      sizeof(error)));
	CHECK(strcmp(error, "box: cannot go inside itself") == 0);
	CHECK(!present("box/inner/box"));
	CHECK(!files_ops_copy(path, "", copied, sizeof(copied), error,
			      sizeof(error)));
	CHECK(strcmp(error, "not a valid destination") == 0);
}

static void test_move(void)
{
	char path[160], moved[160], expected[160], error[256];
	struct stat here, there;

	write_text("move.txt", "move");
	make_path(path, sizeof(path), "move.txt");
	make_path(expected, sizeof(expected), "moved.txt");
	CHECK(files_ops_move(path, "moved.txt", moved, sizeof(moved), error,
			     sizeof(error)));
	CHECK(strcmp(moved, expected) == 0);
	CHECK(!present("move.txt") && holds("moved.txt", "move"));
	/* Into a folder, then refusals. */
	make_path(path, sizeof(path), "moved.txt");
	CHECK(files_ops_move(path, "crate", moved, sizeof(moved), error,
			     sizeof(error)));
	CHECK(!present("moved.txt") && holds("crate/moved.txt", "move"));
	write_text("moved.txt", "again");
	CHECK(!files_ops_move(path, "crate", moved, sizeof(moved), error,
			      sizeof(error)));
	CHECK(strstr(error, "crate/moved.txt: already exists") != NULL);
	CHECK(holds("moved.txt", "again"));
	make_path(path, sizeof(path), "crate");
	CHECK(!files_ops_move(path, "crate/inner", moved, sizeof(moved), error,
			      sizeof(error)));
	CHECK(strcmp(error, "crate: cannot go inside itself") == 0);
	CHECK(present("crate/inner/deep.txt"));
	/* To another file system, when /dev/shm is one: copied, then
	 * deleted. */
	if (stat(root, &here) != 0 || stat("/dev/shm", &there) != 0 ||
	    here.st_dev == there.st_dev || access("/dev/shm", W_OK) != 0)
		return;
	char away[160];
	snprintf(away, sizeof(away), "/dev/shm/files-ops-%ld", (long)getpid());
	CHECK(files_ops_move(path, away, moved, sizeof(moved), error,
			     sizeof(error)));
	CHECK(strcmp(moved, away) == 0 && !present("crate"));
	CHECK(files_ops_move(away, path, moved, sizeof(moved), error,
			     sizeof(error)));
	CHECK(present("crate/inner/deep.txt") &&
	      holds("crate/moved.txt", "move"));
	CHECK(access(away, F_OK) != 0);
}

int main(void)
{
	char error[256];

	if (!mkdtemp(root))
		return 1;
	test_rename();
	test_delete();
	test_copy();
	test_move();
	CHECK(files_ops_delete(root, error, sizeof(error)));
	return check_report();
}
