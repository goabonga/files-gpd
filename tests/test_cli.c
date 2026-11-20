/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "files.h"

#include <stdio.h>

#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(cond)                                                            \
	do {                                                                   \
		if (!(cond)) {                                                 \
			fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, \
				__LINE__, #cond);                              \
			failures++;                                            \
		}                                                              \
	} while (0)

typedef struct run {
	int status;
	const char *root;
	char out[4096], err[4096];
} run;

static void slurp(FILE *f, char *buf, size_t cap)
{
	size_t n = 0;

	if (fseek(f, 0, SEEK_SET) == 0)
		n = fread(buf, 1, cap - 1, f);
	buf[n] = '\0';
	fclose(f);
}

static run cli(int argc, const char *const *args)
{
	run r;
	char *argv[8];
	FILE *out = tmpfile(), *err = tmpfile();

	if (!out || !err) {
		perror("tmpfile");
		exit(1);
	}
	for (int i = 0; i < argc; i++)
		argv[i] = (char *)args[i];
	argv[argc] = NULL;
	r.status = files_cli(argc, argv, out, err, &r.root);
	slurp(out, r.out, sizeof(r.out));
	slurp(err, r.err, sizeof(r.err));
	return r;
}

static void test_version(void)
{
	const char *args[] = {"files", "--version"};
	run r = cli(2, args);

	CHECK(r.status == 0);
	CHECK(strcmp(r.out, FILES_VERSION "\n") == 0);
	CHECK(r.err[0] == '\0');
}

static void test_invalid_arguments(void)
{
	const char *unknown[] = {"files", "--unknown"};
	const char *extra[] = {"files", "--version", "extra"};
	run r = cli(2, unknown);

	CHECK(r.status == 2);
	CHECK(strncmp(r.err, "Usage: files", 12) == 0);
	CHECK(r.out[0] == '\0');
	r = cli(3, extra);
	CHECK(r.status == 2);
	CHECK(strncmp(r.err, "Usage: files", 12) == 0);
}

static void test_interface_root(void)
{
	const char *none[] = {"files"};
	const char *folder[] = {"files", "some/folder"};
	run r = cli(1, none);

	CHECK(r.status == -1);
	CHECK(r.root == NULL);
	CHECK(r.out[0] == '\0' && r.err[0] == '\0');
	r = cli(2, folder);
	CHECK(r.status == -1);
	CHECK(r.root && strcmp(r.root, "some/folder") == 0);
}

static void test_help(void)
{
	const char *options[] = {"--help", "-h"};

	for (size_t i = 0; i < 2; i++) {
		const char *args[] = {"files", options[i]};
		run r = cli(2, args);
		CHECK(r.status == 0);
		CHECK(strncmp(r.out, "Usage: files", 12) == 0);
		CHECK(strstr(r.out, "Ctrl+Q") != NULL);
		CHECK(r.err[0] == '\0');
	}
}

int main(void)
{
	test_version();
	test_invalid_arguments();
	test_interface_root();
	test_help();
	if (failures) {
		fprintf(stderr, "%d check(s) failed\n", failures);
		return 1;
	}
	puts("all tests passed");
	return 0;
}
