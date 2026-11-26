/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_OPS_H
#define FILES_OPS_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Operations on the entries of the tree. None of them overwrites an entry
 * that exists; each returns false with a message in error (cap bytes) when
 * it cannot be done.
 */

/* Renames path to name in the same folder and writes the new path to
 * renamed (size bytes). name may not be empty, "." or "..", nor hold a
 * '/'. */
bool files_ops_rename(const char *path, const char *name, char *renamed,
		      size_t size, char *error, size_t cap);

/* Deletes path, a folder with everything it holds; symbolic links are
 * removed, never followed. */
bool files_ops_delete(const char *path, char *error, size_t cap);

/* Copies path to to: into a folder that exists, under its own name, else to
 * that path; a relative to starts from the folder of path. The new path
 * goes to copied (size bytes). A folder is copied with everything it holds,
 * links as links, modes kept; it cannot go inside itself. */
bool files_ops_copy(const char *path, const char *to, char *copied, size_t size,
		    char *error, size_t cap);

/* Moves path to to, found as for files_ops_copy, and writes the new path to
 * moved; to another file system it is copied, then deleted. */
bool files_ops_move(const char *path, const char *to, char *moved, size_t size,
		    char *error, size_t cap);

#endif /* FILES_OPS_H */
