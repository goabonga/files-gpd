/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "ops.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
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

/* Where path goes for to (see files_ops_copy), written to out (size
 * bytes); false when that is no new place for it. */
static bool destination(const char *path, const char *to, char *out,
			size_t size, char *error, size_t cap)
{
	size_t folder = folder_length(path), n = strlen(to);
	const char *name = path + folder + 1;
	struct stat st;
	int written;

	while (n > 1 && to[n - 1] == '/')
		n--;
	if (!n) {
		snprintf(error, cap, "not a valid destination");
		return false;
	}
	written = to[0] == '/' ? snprintf(out, size, "%.*s", (int)n, to)
			       : snprintf(out, size, "%.*s/%.*s", (int)folder,
					  path, (int)n, to);
	if (written > 0 && (size_t)written < size && stat(out, &st) == 0 &&
	    S_ISDIR(st.st_mode))
		written =
		    snprintf(out + written, size - (size_t)written, "%s%s",
			     out[written - 1] == '/' ? "" : "/", name) +
		    written;
	if (written < 0 || (size_t)written >= size) {
		snprintf(error, cap, "%s: name too long", to);
		return false;
	}
	/* The real folder of the destination may not be path or under it. */
	char real[PATH_MAX], folder_of[PATH_MAX], parent[PATH_MAX];
	size_t at = folder_length(out);
	snprintf(folder_of, sizeof(folder_of), "%.*s", at ? (int)at : 1, out);
	if (!realpath(path, real) || !realpath(folder_of, parent))
		return fail(error, cap, folder_of);
	size_t length = strlen(real);
	if (lstat(path, &st) == 0 && S_ISDIR(st.st_mode) &&
	    !strncmp(parent, real, length) &&
	    (parent[length] == '/' || parent[length] == '\0')) {
		snprintf(error, cap, "%s: cannot go inside itself", name);
		return false;
	}
	/* The new path from the real folder, without . or .. in it. */
	char last[PATH_MAX];
	snprintf(last, sizeof(last), "%s", out + at + 1);
	written = snprintf(out, size, "%s/%s",
			   strcmp(parent, "/") ? parent : "", last);
	if (written < 0 || (size_t)written >= size) {
		snprintf(error, cap, "%s: name too long", to);
		return false;
	}
	if (exists(out)) {
		snprintf(error, cap, "%s: already exists", out);
		return false;
	}
	return true;
}

/* Copies the bytes of the regular file from into the new file to. */
static bool copy_file(const char *from, const char *to, mode_t mode,
		      char *error, size_t cap)
{
	char buf[65536];
	ssize_t n = 0;
	int in = open(from, O_RDONLY), out = -1;
	bool ok = in >= 0;

	if (ok)
		out = open(to, O_WRONLY | O_CREAT | O_EXCL, mode & 07777u);
	ok = ok && out >= 0;
	while (ok && (n = read(in, buf, sizeof(buf))) > 0)
		for (ssize_t done = 0, w; ok && done < n; done += w) {
			w = write(out, buf + done, (size_t)(n - done));
			ok = w > 0;
		}
	ok = ok && n == 0;
	if (!ok)
		fail(error, cap, in < 0 ? from : to);
	if (in >= 0)
		close(in);
	if (out >= 0 && close(out) != 0 && ok)
		ok = fail(error, cap, to);
	return ok;
}

/* Copies from to the new path to, a folder with what it holds. */
static bool copy_tree(const char *from, const char *to, char *error, size_t cap)
{
	struct stat st;
	char link[PATH_MAX];

	if (lstat(from, &st) != 0)
		return fail(error, cap, from);
	if (S_ISREG(st.st_mode))
		return copy_file(from, to, st.st_mode, error, cap);
	if (S_ISLNK(st.st_mode)) {
		ssize_t n = readlink(from, link, sizeof(link) - 1);
		if (n < 0)
			return fail(error, cap, from);
		link[n] = '\0';
		return symlink(link, to) == 0 || fail(error, cap, to);
	}
	if (!S_ISDIR(st.st_mode)) {
		snprintf(error, cap, "%s: not a file, a folder or a link",
			 from);
		return false;
	}
	if (mkdir(to, 0700) != 0)
		return fail(error, cap, to);
	DIR *dir = opendir(from);
	if (!dir)
		return fail(error, cap, from);
	bool ok = true;
	for (struct dirent *e = readdir(dir); ok && e; e = readdir(dir)) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		char *source = child_path(from, e->d_name);
		char *target = child_path(to, e->d_name);
		ok = source && target ? copy_tree(source, target, error, cap)
				      : fail(error, cap, to);
		free(source);
		free(target);
	}
	closedir(dir);
	return ok &&
	       (chmod(to, st.st_mode & 07777u) == 0 || fail(error, cap, to));
}

bool files_ops_copy(const char *path, const char *to, char *copied, size_t size,
		    char *error, size_t cap)
{
	return destination(path, to, copied, size, error, cap) &&
	       copy_tree(path, copied, error, cap);
}

bool files_ops_move(const char *path, const char *to, char *moved, size_t size,
		    char *error, size_t cap)
{
	if (!destination(path, to, moved, size, error, cap))
		return false;
	if (rename(path, moved) == 0)
		return true;
	if (errno != EXDEV)
		return fail(error, cap, moved);
	return copy_tree(path, moved, error, cap) &&
	       files_ops_delete(path, error, cap);
}
