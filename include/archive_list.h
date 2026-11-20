/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_ARCHIVE_LIST_H
#define FILES_ARCHIVE_LIST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One entry of an archive; size is -1 when the archive does not say. */
typedef void (*files_archive_entry)(void *context, const char *path,
				    int64_t size, bool folder);

/*
 * Lists, with libarchive, the archive read from fd (from its current
 * position): zip, tar (compressed or not), 7z, cpio, ISO 9660, rar and the
 * other formats libarchive reads. At most max entries are sent to entry;
 * *more is set when there were others. Returns the name of the format, or
 * NULL when fd holds no archive (a compressed single file is not one).
 */
const char *files_archive_list(int fd, size_t max, files_archive_entry entry,
			       void *context, bool *more);

#endif /* FILES_ARCHIVE_LIST_H */
