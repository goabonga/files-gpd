/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_H
#define FILES_H

#include <stdio.h>

#define FILES_VERSION "0.0.0"

/* Handles the command line; returns the exit status. */
int files_cli(int argc, char **argv, FILE *out, FILE *err);

#endif /* FILES_H */
