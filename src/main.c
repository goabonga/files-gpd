/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "files.h"

#include <stdio.h>

int main(int argc, char **argv)
{
	return files_cli(argc, argv, stdout, stderr);
}
