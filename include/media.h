/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_MEDIA_H
#define FILES_MEDIA_H

#include <stdbool.h>
#include <stddef.h>

#define FILES_MEDIA_MAX_PIXELS 1024 /* longest side of a decoded picture */
#define FILES_MEDIA_LINES 4

/* A picture decoded by ffmpeg and what was learnt about its file. */
typedef struct files_media {
	unsigned char *pixels; /* RGB, width * 3 bytes a row */
	int width, height;
	bool video;
	/* "PNG image, 640x480", then for a video its streams and duration. */
	char lines[FILES_MEDIA_LINES][128];
	size_t line_count;
} files_media;

/*
 * Decodes the picture of the image or video at path with ffmpeg (a video
 * gives its frame at a tenth of its duration), scaled down to at most
 * FILES_MEDIA_MAX_PIXELS on its longest side. Only the file protocol is
 * used. False, with media empty, when path holds no picture.
 */
bool files_media_load(files_media *media, const char *path);
void files_media_free(files_media *media);

#endif /* FILES_MEDIA_H */
