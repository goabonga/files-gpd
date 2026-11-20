/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_MIME_H
#define FILES_MIME_H

#include <stddef.h>

/*
 * Content detection with libmagic, the library of file(1). The magic
 * database is loaded on first use; the strings returned stay valid until
 * the next call.
 */

/* "type/subtype; charset=..." of path, read without following a final
 * symbolic link and without opening special files; NULL when unknown. */
const char *files_mime_file(const char *path);

/* The MIME type of data ("image/png"); NULL when unknown. */
const char *files_mime_type(const void *data, size_t size);

/* The charset of data, "binary" when it is not text; NULL when unknown. */
const char *files_mime_encoding(const void *data, size_t size);

/* Releases the magic database. */
void files_mime_close(void);

#endif /* FILES_MIME_H */
