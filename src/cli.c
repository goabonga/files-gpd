/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "files.h"

#include <string.h>

int files_cli(int argc, char **argv, FILE *out, FILE *err)
{
	if (argc == 2 && strcmp(argv[1], "--version") == 0) {
		fputs(FILES_VERSION "\n", out);
		return 0;
	}
	fputs("Usage: files --version\n", err);
	return 2;
}
