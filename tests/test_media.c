/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "check.h"
#include "media.h"
#include "mime.h"
#include "preview.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char root[] = "/tmp/files-media-XXXXXX";

static void make_path(char *buf, size_t cap, const char *name)
{
	snprintf(buf, cap, "%s/%s", root, name);
}

/* A 4 x 2 binary PPM: red, green, blue, white, then four greys. */
static void write_ppm(const char *name)
{
	static const unsigned char pixels[] = {
	    255, 0,  0,	 0,  255, 0,  0,   0,	255, 255, 255, 255,
	    10,	 10, 10, 60, 60,  60, 110, 110, 110, 160, 160, 160};
	char path[160];
	FILE *f;

	make_path(path, sizeof(path), name);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (!f)
		return;
	fputs("P6\n4 2\n255\n", f);
	CHECK(fwrite(pixels, 1, sizeof(pixels), f) == sizeof(pixels));
	fclose(f);
}

static void write_text(const char *name, const char *text)
{
	char path[160];
	FILE *f;

	make_path(path, sizeof(path), name);
	f = fopen(path, "w");
	CHECK(f != NULL);
	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

static void test_image(void)
{
	char path[160];
	files_media m;

	write_ppm("picture.ppm");
	make_path(path, sizeof(path), "picture.ppm");
	CHECK(files_media_load(&m, path));
	CHECK(m.width == 4 && m.height == 2 && !m.video);
	CHECK(m.pixels && m.pixels[0] == 255 && m.pixels[1] == 0);
	CHECK(m.pixels && m.pixels[9] == 255 && m.pixels[10] == 255);
	CHECK(m.line_count == 1 && strcmp(m.lines[0], "ppm image, 4x2") == 0);
	files_media_free(&m);
	CHECK(m.pixels == NULL);
}

static void test_only_files(void)
{
	char path[160];
	files_media m;

	/* A name that looks like a URL is still a file. */
	write_ppm("http:example.ppm");
	make_path(path, sizeof(path), "http:example.ppm");
	CHECK(files_media_load(&m, path));
	files_media_free(&m);
	make_path(path, sizeof(path), "missing.ppm");
	CHECK(!files_media_load(&m, path));
	write_text("notes.txt", "not a picture\n");
	make_path(path, sizeof(path), "notes.txt");
	CHECK(!files_media_load(&m, path));
	CHECK(m.pixels == NULL && m.line_count == 0);
}

static void test_preview(void)
{
	char path[160];
	files_preview p;

	CHECK(files_preview_init(&p));
	make_path(path, sizeof(path), "picture.ppm");
	files_preview_build(&p, path, 40, true);
	CHECK(p.has_media && p.media.width == 4);
	CHECK(p.doc.line_count == 1);
	write_text("drawing.svg",
		   "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"4\" "
		   "height=\"4\"><rect width=\"4\" height=\"4\"/></svg>\n");
	make_path(path, sizeof(path), "drawing.svg");
	files_preview_build(&p, path, 40, true);
	CHECK(!p.has_media && p.media.pixels == NULL);
	CHECK(p.doc.line_count == 1);
	files_preview_free(&p);
}

int main(void)
{
	static const char *const names[] = {"picture.ppm", "http:example.ppm",
					    "notes.txt", "drawing.svg"};
	char path[160];

	if (!mkdtemp(root))
		return 1;
	test_image();
	test_only_files();
	test_preview();
	files_mime_close();
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		make_path(path, sizeof(path), names[i]);
		unlink(path);
	}
	rmdir(root);
	return check_report();
}
