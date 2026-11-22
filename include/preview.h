/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_PREVIEW_H
#define FILES_PREVIEW_H

#include "highlight.h"
#include "media.h"

#include <ctui/richtext.h>
#include <stdbool.h>
#include <stddef.h>

#define FILES_PREVIEW_BYTES 16384 /* read from the start of a file */
#define FILES_PREVIEW_LINES 4096  /* kept for scrolling */

/* A preview as ctui rich text: one line of spans per row. */
typedef struct files_preview {
	ctui_rt_doc doc;
	char *text;
	ctui_span *spans;
	ctui_rt_line *lines;
	bool has_media; /* a picture above the text, a waveform below it */
	files_media media;
} files_preview;

/* The ctui pair each kind of source code is drawn with in the preview;
 * files_config_apply() gives them the syntax colours in the preview style. */
extern const int files_syntax_pairs[FILES_SYNTAX_COUNT];

/* False when out of memory; the preview is then empty but usable. */
bool files_preview_init(files_preview *preview);
void files_preview_free(files_preview *preview);

/*
 * Replaces the preview with path: the start of a regular file, as text
 * (coloured by GNU source-highlight when its language is known) or
 * as a hex dump fitting in width columns when libmagic finds it binary, or
 * the entries of a folder, folders first; an image or a video holds the
 * picture ffmpeg decodes, with its caption as text, and a sound its cover,
 * format, tags, duration, stream and waveform. Anything else, links
 * included, is not opened. unicode keeps non-ASCII text as is; otherwise
 * each such character becomes one ASCII cell.
 */
void files_preview_build(files_preview *preview, const char *path, int width,
			 bool unicode);

#endif /* FILES_PREVIEW_H */
