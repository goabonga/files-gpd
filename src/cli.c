/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "files.h"

#include <string.h>

static const char usage[] = "Usage: files [folder | --help | --version]\n";

int files_cli(int argc, char **argv, FILE *out, FILE *err, const char **root)
{
	*root = NULL;
	if (argc == 1)
		return -1;
	if (argc == 2 && strcmp(argv[1], "--version") == 0) {
		fputs(FILES_VERSION "\n", out);
		return 0;
	}
	if (argc == 2 &&
	    (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
		fputs(usage, out);
		fputs("\nBrowse a folder (default: the current one) in a "
		      "terminal file tree.\nDefaults: q or Ctrl+Q "
		      "quits.\n",
		      out);
		return 0;
	}
	if (argc == 2 && argv[1][0] != '-') {
		*root = argv[1];
		return -1;
	}
	fputs(usage, err);
	return 2;
}
