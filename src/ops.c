/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "ops.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

/* Fails with "what: the error of errno". */
static bool fail(char *error, size_t cap, const char *what)
{
	snprintf(error, cap, "%s: %s", what, strerror(errno));
	return false;
}

/* Whether path exists, a dangling symbolic link included. */
static bool exists(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0;
}

/* The length of the folder part of path, its last '/' excluded. */
static size_t folder_length(const char *path)
{
	const char *slash = strrchr(path, '/');

	return slash ? (size_t)(slash - path) : 0;
}

bool files_ops_rename(const char *path, const char *name, char *renamed,
		      size_t size, char *error, size_t cap)
{
	size_t folder = folder_length(path);

	if (!*name || !strcmp(name, ".") || !strcmp(name, "..") ||
	    strchr(name, '/')) {
		snprintf(error, cap, "%s: not a valid name", name);
		return false;
	}
	if ((size_t)snprintf(renamed, size, "%.*s/%s", (int)folder, path,
			     name) >= size) {
		snprintf(error, cap, "%s: name too long", name);
		return false;
	}
	if (!strcmp(renamed, path))
		return true;
	if (exists(renamed)) {
		snprintf(error, cap, "%s: already exists", name);
		return false;
	}
	return rename(path, renamed) == 0 || fail(error, cap, name);
}
