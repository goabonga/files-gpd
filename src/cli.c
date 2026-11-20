/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "config.h"
#include "files.h"

#include <string.h>

static const char usage[] = "Usage: files [folder | --help | --version | "
			    "--dump-config | --check-config]\n";

static int check_config(FILE *out, FILE *err)
{
	files_config config;
	char error[512];

	if (!files_config_load(&config, error, sizeof(error))) {
		fprintf(err, "files: %s\n", error);
		return 1;
	}
	fprintf(out, "Configuration valid: %s\n",
		config.path[0] ? config.path : "defaults");
	return 0;
}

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
		      "terminal file tree.\nDefaults: F1 or ? shows the "
		      "shortcuts; q or Ctrl+Q quits.\n",
		      out);
		return 0;
	}
	if (argc == 2 && strcmp(argv[1], "--dump-config") == 0) {
		files_config_dump(out);
		return 0;
	}
	if (argc == 2 && strcmp(argv[1], "--check-config") == 0)
		return check_config(out, err);
	if (argc == 2 && argv[1][0] != '-') {
		*root = argv[1];
		return -1;
	}
	fputs(usage, err);
	return 2;
}
