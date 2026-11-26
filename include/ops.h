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

#endif /* FILES_OPS_H */
