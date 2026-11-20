/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "files.h"

#include <stdio.h>

int main(int argc, char **argv)
{
	const char *root;
	int status = files_cli(argc, argv, stdout, stderr, &root);

	return status >= 0 ? status : files_run(root);
}
