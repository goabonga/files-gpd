/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "mime.h"

#include <magic.h>
#include <stdbool.h>

static magic_t cookie;
static bool failed;

static magic_t open_magic(int flags)
{
	if (!cookie && !failed) {
		cookie = magic_open(MAGIC_NONE);
		if (cookie && magic_load(cookie, NULL) != 0) {
			magic_close(cookie);
			cookie = NULL;
		}
		failed = !cookie;
	}
	if (cookie && magic_setflags(cookie, flags) != 0)
		return NULL;
	return cookie;
}

const char *files_mime_file(const char *path)
{
	magic_t m = open_magic(MAGIC_MIME | MAGIC_ERROR);

	return m ? magic_file(m, path) : NULL;
}

const char *files_mime_type(const void *data, size_t size)
{
	magic_t m = open_magic(MAGIC_MIME_TYPE);

	return m ? magic_buffer(m, data, size) : NULL;
}

const char *files_mime_encoding(const void *data, size_t size)
{
	magic_t m = open_magic(MAGIC_MIME_ENCODING);

	return m ? magic_buffer(m, data, size) : NULL;
}

void files_mime_close(void)
{
	if (cookie)
		magic_close(cookie);
	cookie = NULL;
	failed = false;
}
