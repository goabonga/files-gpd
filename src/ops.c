/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "ops.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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

/* The path of name in folder, allocated; NULL with errno set when it does
 * not fit or memory runs out. */
static char *child_path(const char *folder, const char *name)
{
	size_t length = strlen(folder), extra = strlen(name);
	char *path;

	if (length + extra + 2 > 4096) {
		errno = ENAMETOOLONG;
		return NULL;
	}
	path = malloc(length + extra + 2);
	if (path) {
		memcpy(path, folder, length);
		path[length] = '/';
		memcpy(path + length + 1, name, extra + 1);
	}
	return path;
}

bool files_ops_delete(const char *path, char *error, size_t cap)
{
	struct stat st;

	if (lstat(path, &st) != 0)
		return fail(error, cap, path);
	if (!S_ISDIR(st.st_mode))
		return unlink(path) == 0 || fail(error, cap, path);
	DIR *dir = opendir(path);
	if (!dir)
		return fail(error, cap, path);
	bool ok = true;
	for (struct dirent *e = readdir(dir); ok && e; e = readdir(dir)) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		char *child = child_path(path, e->d_name);
		ok = child ? files_ops_delete(child, error, cap)
			   : fail(error, cap, path);
		free(child);
	}
	closedir(dir);
	return ok && (rmdir(path) == 0 || fail(error, cap, path));
}
