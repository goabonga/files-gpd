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

static void put16(FILE *f, unsigned v)
{
	fputc((int)(v & 0xffu), f);
	fputc((int)(v >> 8u & 0xffu), f);
}

static void put32(FILE *f, unsigned long v)
{
	put16(f, (unsigned)(v & 0xffffu));
	put16(f, (unsigned)(v >> 16u & 0xffffu));
}

/* Two seconds of 8 kHz mono 16-bit PCM, a 440 Hz tone and then silence,
 * titled "Song" by "Band" in its LIST INFO chunk. */
static void write_wav(const char *name)
{
	static const char info[] = "INFOINAM\6\0\0\0Song\0\0"
				   "IART\6\0\0\0Band\0\0";
	const unsigned long rate = 8000, samples = 2 * rate;
	const unsigned long info_size = sizeof(info) - 1;
	char path[160];
	FILE *f;

	make_path(path, sizeof(path), name);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (!f)
		return;
	fputs("RIFF", f);
	put32(f, 4 + 8 + 16 + 8 + info_size + 8 + samples * 2);
	fputs("WAVEfmt ", f);
	put32(f, 16);
	put16(f, 1); /* PCM */
	put16(f, 1);
	put32(f, rate);
	put32(f, rate * 2);
	put16(f, 2);
	put16(f, 16);
	fputs("LIST", f);
	put32(f, info_size);
	fwrite(info, 1, info_size, f);
	fputs("data", f);
	put32(f, samples * 2);
	for (unsigned long i = 0; i < samples; i++) {
		/* A square wave keeps it free of libm: 440 Hz is ~18 samples.
		 */
		int v = i < rate ? ((i / 9) % 2 ? 26000 : -26000) : 0;
		put16(f, (unsigned)v & 0xffffu);
	}
	fclose(f);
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

static void test_sound(void)
{
	char path[160];
	files_media m;

	write_wav("tone.wav");
	make_path(path, sizeof(path), "tone.wav");
	CHECK(files_media_load(&m, path));
	CHECK(m.audio && !m.video && m.pixels == NULL);
	CHECK(m.line_count == 5);
	CHECK(strcmp(m.lines[0], "WAV / WAVE (Waveform Audio)") == 0);
	CHECK(strcmp(m.lines[1], "Title        Song") == 0);
	CHECK(strcmp(m.lines[2], "Artist       Band") == 0);
	CHECK(strcmp(m.lines[3], "Duration 00:00:02") == 0);
	CHECK(strcmp(m.lines[4],
		     "Audio pcm_s16le, 8000 Hz, 1 channels, 16 bits, "
		     "128 kb/s") == 0);
	/* Loud for its first second, silent for the next: the lowest and the
	 * highest sample of each stretch. */
	CHECK(m.wave_frames == 2 * (size_t)FILES_MEDIA_PEAKS);
	CHECK(m.wave[0] < -0.99F && m.wave[1] > 0.99F);
	CHECK(m.wave[FILES_MEDIA_PEAKS - 2] < -0.99F);
	CHECK(m.wave[FILES_MEDIA_PEAKS - 1] > 0.99F);
	CHECK(m.wave[FILES_MEDIA_PEAKS] == 0.0F &&
	      m.wave[FILES_MEDIA_PEAKS + 1] == 0.0F);
	CHECK(m.wave[2 * FILES_MEDIA_PEAKS - 1] == 0.0F);
	files_media_free(&m);
	CHECK(!m.audio && m.line_count == 0 && m.wave_frames == 0);
	/* A cover beside it that is no picture is not one. */
	write_text("cover.png", "not a picture\n");
	CHECK(files_media_load(&m, path));
	CHECK(m.audio && m.pixels == NULL && m.width == 0);
	files_media_free(&m);
	/* Nor is a sound named like one. */
	write_wav("folder.png");
	CHECK(files_media_load(&m, path));
	CHECK(m.audio && m.pixels == NULL);
	files_media_free(&m);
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
	/* A sound without a cover is its description, as text. */
	make_path(path, sizeof(path), "tone.wav");
	files_preview_build(&p, path, 40, true);
	/* Its waveform is drawn below its caption, by ctui. */
	CHECK(p.has_media && p.media.audio && p.media.pixels == NULL);
	CHECK(p.media.wave_frames == 2 * (size_t)FILES_MEDIA_PEAKS);
	CHECK(p.doc.line_count == 5);
	files_preview_free(&p);
}

int main(void)
{
	static const char *const names[] = {
	    "picture.ppm", "http:example.ppm", "notes.txt", "drawing.svg",
	    "tone.wav",	   "cover.png",	       "folder.png"};
	char path[160];

	if (!mkdtemp(root))
		return 1;
	test_image();
	test_only_files();
	test_sound();
	test_preview();
	files_mime_close();
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		make_path(path, sizeof(path), names[i]);
		unlink(path);
	}
	rmdir(root);
	return check_report();
}
