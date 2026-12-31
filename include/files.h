/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_H
#define FILES_H

#include <stdio.h>

#define FILES_VERSION "0.2.0"

/*
 * Handles the command line. Returns the exit status of an option that ran,
 * or -1 when the interface must start on *root (NULL: the current folder).
 */
int files_cli(int argc, char **argv, FILE *out, FILE *err, const char **root);

/* Runs the interface on root (NULL: the current folder); returns the exit
 * status. */
int files_run(const char *root);

#endif /* FILES_H */
