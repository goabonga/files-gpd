/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_MEDIA_H
#define FILES_MEDIA_H

#include <stdbool.h>
#include <stddef.h>

#define FILES_MEDIA_MAX_PIXELS 1024 /* longest side of a decoded picture */
#define FILES_MEDIA_LINES 12

/* A picture decoded by ffmpeg and what was learnt about its file. */
typedef struct files_media {
	/* RGB, width * 3 bytes a row; NULL for a sound without a cover. */
	unsigned char *pixels;
	int width, height;
	bool video;
	bool audio; /* a sound: its format, tags, duration and stream */
	/* "PNG image, 640x480", then for a video its streams and duration. */
	char lines[FILES_MEDIA_LINES][128];
	size_t line_count;
} files_media;

/*
 * Decodes the picture of the image or video at path with ffmpeg (a video
 * gives its frame at a tenth of its duration), scaled down to at most
 * FILES_MEDIA_MAX_PIXELS on its longest side. A sound (a file whose only
 * picture, if any, is a cover) gives its description and its cover: the
 * picture it holds, else cover, folder, front or album .jpg, .jpeg, .png or
 * .webp beside it, whatever their case; none without one. Only the file
 * protocol is used. False, with media empty, when path holds neither.
 */
bool files_media_load(files_media *media, const char *path);
void files_media_free(files_media *media);

#endif /* FILES_MEDIA_H */
