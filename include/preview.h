/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_PREVIEW_H
#define FILES_PREVIEW_H

#include <ctui/panel.h>
#include <stdbool.h>
#include <stddef.h>

#define FILES_PREVIEW_BYTES 16384 /* read from the start of a file */
#define FILES_PREVIEW_LINES 4096  /* kept for scrolling */

/*
 * Replaces the content of panel with at most lines lines, each fitting in
 * width columns, previewing path: the start of a regular file, as text or as
 * a hex dump when libmagic finds it binary, or the entries of a folder,
 * folders first. Anything else, links included, is not opened. unicode keeps
 * non-ASCII text as is; otherwise each such character becomes one ASCII
 * cell. The panel must be initialised.
 */
void files_preview_build(ctui_panel *panel, const char *path, int width,
			 size_t lines, bool unicode);

#endif /* FILES_PREVIEW_H */
