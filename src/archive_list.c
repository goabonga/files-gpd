/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "archive_list.h"

#include <archive.h>
#include <archive_entry.h>
#include <stdio.h>
#include <string.h>

const char *files_archive_list(int fd, size_t max, files_archive_entry entry,
			       void *context, bool *more)
{
	static char format[64];
	struct archive *a = archive_read_new();
	struct archive_entry *e;
	size_t count = 0;
	int status;

	*more = false;
	if (!a)
		return NULL;
	archive_read_support_filter_all(a);
	archive_read_support_format_all(a);
	if (archive_read_open_fd(a, fd, 16384) != ARCHIVE_OK) {
		archive_read_free(a);
		return NULL;
	}
	while ((status = archive_read_next_header(a, &e)) == ARCHIVE_OK ||
	       status == ARCHIVE_WARN) {
		if (count == 0)
			snprintf(format, sizeof(format), "%s",
				 archive_format_name(a) ? archive_format_name(a)
							: "archive");
		if (count == max) {
			*more = true;
			break;
		}
		const char *path = archive_entry_pathname_utf8(e);
		if (!path)
			path = archive_entry_pathname(e);
		entry(context, path ? path : "?",
		      archive_entry_size_is_set(e) ? archive_entry_size(e) : -1,
		      archive_entry_filetype(e) == AE_IFDIR);
		count++;
		archive_read_data_skip(a);
	}
	/* An empty archive still has a format once its end was read; empty
	 * data (the "empty" format) is no archive. */
	bool empty = !count && status == ARCHIVE_EOF && archive_format(a) &&
		     archive_format(a) != ARCHIVE_FORMAT_EMPTY;
	if (empty)
		snprintf(format, sizeof(format), "%s", archive_format_name(a));
	bool found = count || empty;
	archive_read_free(a);
	return found ? format : NULL;
}
