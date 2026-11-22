/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "media.h"

#include <dirent.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_PACKETS 512	 /* read before giving up on a picture */
#define WAVE_WINDOW 0.05 /* seconds read for each stretch of a sound */

typedef struct decoder {
	AVFormatContext *format;
	AVCodecContext *codec;
	AVPacket *packet;
	AVFrame *frame;
	int stream;
} decoder;

static void close_decoder(decoder *d)
{
	av_frame_free(&d->frame);
	av_packet_free(&d->packet);
	avcodec_free_context(&d->codec);
	avformat_close_input(&d->format);
}

static bool open_input(decoder *d, const char *path)
{
	char url[4200];

	/* The file protocol only, whatever the name of the file holds. */
	snprintf(url, sizeof(url), "file:%s", path);
	return avformat_open_input(&d->format, url, NULL, NULL) >= 0 &&
	       avformat_find_stream_info(d->format, NULL) >= 0;
}

/* Opens the decoder of the best stream of type; false without one. */
static bool open_decoder(decoder *d, enum AVMediaType type)
{
	const AVCodec *codec = NULL;

	d->stream = av_find_best_stream(d->format, type, -1, -1, &codec, 0);
	if (d->stream < 0 || !codec)
		return false;
	d->codec = avcodec_alloc_context3(codec);
	d->packet = av_packet_alloc();
	d->frame = av_frame_alloc();
	return d->codec && d->packet && d->frame &&
	       avcodec_parameters_to_context(
		   d->codec, d->format->streams[d->stream]->codecpar) >= 0 &&
	       avcodec_open2(d->codec, codec, NULL) >= 0;
}

/* A file whose duration is known and whose stream has more than one frame
 * is a video; pictures, animated ones included, are images. */
static bool is_video(const decoder *d)
{
	const AVStream *s = d->format->streams[d->stream];

	if ((unsigned)s->disposition & (unsigned)AV_DISPOSITION_ATTACHED_PIC)
		return false;
	return d->format->duration > AV_TIME_BASE / 10 &&
	       !((unsigned)d->format->iformat->flags &
		 (unsigned)AVFMT_NOTIMESTAMPS) &&
	       strstr(d->format->iformat->name, "_pipe") == NULL &&
	       strcmp(d->format->iformat->name, "image2") != 0 &&
	       strcmp(d->format->iformat->name, "gif") != 0 &&
	       strcmp(d->format->iformat->name, "webp") != 0;
}

static bool decode_frame(decoder *d)
{
	for (int read = 0; read < MAX_PACKETS; read++) {
		int status = av_read_frame(d->format, d->packet);
		if (status < 0) {
			avcodec_send_packet(d->codec, NULL); /* drain */
			return avcodec_receive_frame(d->codec, d->frame) >= 0;
		}
		bool ours = d->packet->stream_index == d->stream;
		if (ours)
			avcodec_send_packet(d->codec, d->packet);
		av_packet_unref(d->packet);
		if (ours && avcodec_receive_frame(d->codec, d->frame) >= 0)
			return true;
	}
	return false;
}

static bool convert(files_media *m, const AVFrame *f)
{
	int w = f->width, h = f->height;

	if (w < 1 || h < 1)
		return false;
	if (w > FILES_MEDIA_MAX_PIXELS || h > FILES_MEDIA_MAX_PIXELS) {
		double scale = (double)FILES_MEDIA_MAX_PIXELS / (w > h ? w : h);
		w = (int)(w * scale) > 0 ? (int)(w * scale) : 1;
		h = (int)(h * scale) > 0 ? (int)(h * scale) : 1;
	}
	struct SwsContext *sws =
	    sws_getContext(f->width, f->height, (enum AVPixelFormat)f->format,
			   w, h, AV_PIX_FMT_RGB24, SWS_AREA, NULL, NULL, NULL);
	m->pixels = malloc((size_t)w * (size_t)h * 3);
	if (!sws || !m->pixels) {
		sws_freeContext(sws);
		return false;
	}
	uint8_t *planes[4] = {m->pixels, NULL, NULL, NULL};
	int strides[4] = {w * 3, 0, 0, 0};
	int rows = sws_scale(sws, (const uint8_t *const *)f->data, f->linesize,
			     0, f->height, planes, strides);
	sws_freeContext(sws);
	m->width = w;
	m->height = h;
	return rows == h;
}

static void add_line(files_media *m, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

static void add_line(files_media *m, const char *format, ...)
{
	va_list ap;

	if (m->line_count == FILES_MEDIA_LINES)
		return;
	va_start(ap, format);
	vsnprintf(m->lines[m->line_count++], sizeof(m->lines[0]), format, ap);
	va_end(ap);
}

static void add_duration(files_media *m, int64_t duration)
{
	int64_t seconds = duration / AV_TIME_BASE;

	add_line(m, "Duration %02lld:%02lld:%02lld",
		 (long long)(seconds / 3600), (long long)(seconds / 60 % 60),
		 (long long)(seconds % 60));
}

/* "Audio flac, 44100 Hz, 2 channels", then its depth and bit rate. */
static void add_audio(files_media *m, const AVCodecParameters *a,
		      int64_t bit_rate)
{
	char more[64] = "";
	/* The depth of lossless codecs; that of PCM is only in its header. */
	bool pcm = a->codec_id >= AV_CODEC_ID_FIRST_AUDIO &&
		   a->codec_id < AV_CODEC_ID_ADPCM_IMA_QT;
	int bits = a->bits_per_raw_sample > 0 ? a->bits_per_raw_sample
		   : pcm		      ? a->bits_per_coded_sample
					      : 0;

	if (bits > 0)
		snprintf(more, sizeof(more), ", %d bits", bits);
	if (bit_rate > 0)
		snprintf(more + strlen(more), sizeof(more) - strlen(more),
			 ", %lld kb/s", (long long)(bit_rate / 1000));
	add_line(m, "Audio %s, %d Hz, %d channels%s",
		 avcodec_get_name(a->codec_id), a->sample_rate,
		 a->ch_layout.nb_channels, more);
}

static const char *format_name(const AVFormatContext *f)
{
	return f->iformat->long_name ? f->iformat->long_name : f->iformat->name;
}

static void describe(files_media *m, const decoder *d)
{
	const AVCodecParameters *p = d->format->streams[d->stream]->codecpar;
	const char *codec = avcodec_get_name(p->codec_id);

	m->line_count = 0;
	if (!m->video) {
		add_line(m, "%s image, %dx%d", codec, p->width, p->height);
		return;
	}
	add_line(m, "%s", format_name(d->format));
	add_duration(m, d->format->duration);
	AVRational rate = d->format->streams[d->stream]->avg_frame_rate;
	add_line(m, "Video %s %dx%d, %.2f fps", codec, p->width, p->height,
		 rate.den ? av_q2d(rate) : 0.0);
	int audio = av_find_best_stream(d->format, AVMEDIA_TYPE_AUDIO, -1,
					d->stream, NULL, 0);
	if (audio >= 0) {
		const AVCodecParameters *a =
		    d->format->streams[audio]->codecpar;
		add_line(m, "Audio %s, %d Hz, %d channels",
			 avcodec_get_name(a->codec_id), a->sample_rate,
			 a->ch_layout.nb_channels);
	}
}

/* A tag of the file, else of its stream (Ogg and Opus keep them there). */
static const char *tag(const decoder *d, int stream, const char *key)
{
	const AVDictionaryEntry *e =
	    av_dict_get(d->format->metadata, key, NULL, 0);

	if (!e && stream >= 0)
		e = av_dict_get(d->format->streams[stream]->metadata, key, NULL,
				0);
	return e && *e->value ? e->value : NULL;
}

/* Its format, its tags, its duration and its stream. */
static void describe_audio(files_media *m, const decoder *d, int stream)
{
	static const struct {
		const char *key, *label;
	} tags[] = {{"title", "Title"},	     {"artist", "Artist"},
		    {"album", "Album"},	     {"album_artist", "Album artist"},
		    {"date", "Date"},	     {"genre", "Genre"},
		    {"track", "Track"},	     {"disc", "Disc"},
		    {"composer", "Composer"}};

	m->line_count = 0;
	add_line(m, "%s", format_name(d->format));
	for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) {
		const char *value = tag(d, stream, tags[i].key);
		if (value)
			add_line(m, "%-13s%s", tags[i].label, value);
	}
	if (d->format->duration > 0)
		add_duration(m, d->format->duration);
	const AVCodecParameters *a = d->format->streams[stream]->codecpar;
	add_audio(m, a, a->bit_rate > 0 ? a->bit_rate : d->format->bit_rate);
}

/* A picture stream that is not the cover of a song. */
static bool has_picture(const decoder *d)
{
	int video =
	    av_find_best_stream(d->format, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);

	return video >= 0 &&
	       !((unsigned)d->format->streams[video]->disposition &
		 (unsigned)AV_DISPOSITION_ATTACHED_PIC);
}

/* The cover a sound holds (an attached picture of mp3, FLAC, MP4...). */
static bool embedded_cover(files_media *media, decoder *d)
{
	if (!open_decoder(d, AVMEDIA_TYPE_VIDEO))
		return false;
	const AVPacket *cover = &d->format->streams[d->stream]->attached_pic;
	if (cover->size <= 0 || avcodec_send_packet(d->codec, cover) < 0)
		return false;
	avcodec_send_packet(d->codec, NULL); /* drain */
	return avcodec_receive_frame(d->codec, d->frame) >= 0 &&
	       convert(media, d->frame);
}

static bool load_picture(files_media *media, decoder *d);

/* The picture of the image at path into media, its caption left alone. */
static bool picture_file(files_media *media, const char *path)
{
	decoder d = {0};
	files_media picture = {0};
	bool ok = open_input(&d, path) && has_picture(&d) &&
		  load_picture(&picture, &d) && !picture.video;

	close_decoder(&d);
	if (ok) {
		media->pixels = picture.pixels;
		media->width = picture.width;
		media->height = picture.height;
	} else {
		free(picture.pixels);
	}
	return ok;
}

/* cover.jpg, folder.png, front.webp... beside the sound, whatever their
 * case, in the order of the names. */
static bool folder_cover(files_media *media, const char *path)
{
	static const char *const names[] = {"cover", "folder", "front",
					    "album"};
	static const char *const types[] = {".jpg", ".jpeg", ".png", ".webp"};
	const char *slash = strrchr(path, '/');
	char folder[4096], found[4352];
	int length = slash ? (int)(slash - path) : 1;

	snprintf(folder, sizeof(folder), "%.*s", length,
		 slash ? (slash == path ? "/" : path) : ".");
	for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++) {
		DIR *dir = opendir(folder);
		bool ok = false;
		if (!dir)
			return false;
		for (struct dirent *e = readdir(dir); !ok && e;
		     e = readdir(dir)) {
			size_t stem = strlen(names[n]);
			if (strncasecmp(e->d_name, names[n], stem) != 0)
				continue;
			for (size_t t = 0; t < sizeof(types) / sizeof(types[0]);
			     t++)
				if (strcasecmp(e->d_name + stem, types[t]) ==
				    0) {
					snprintf(found, sizeof(found), "%s/%s",
						 folder, e->d_name);
					ok = picture_file(media, found);
					break;
				}
		}
		closedir(dir);
		if (ok)
			return true;
	}
	return false;
}

/* Sample i of channel ch of f, between -1 and 1. */
static double sample(const AVFrame *f, int ch, int i)
{
	int planar = av_sample_fmt_is_planar((enum AVSampleFormat)f->format);
	const uint8_t *base = f->extended_data[planar ? ch : 0];
	size_t at =
	    planar ? (size_t)i
		   : (size_t)i * (size_t)f->ch_layout.nb_channels + (size_t)ch;

	switch (av_get_packed_sample_fmt((enum AVSampleFormat)f->format)) {
	case AV_SAMPLE_FMT_U8:
		return (base[at] - 128) / 128.0;
	case AV_SAMPLE_FMT_S16:
		return ((const int16_t *)(const void *)base)[at] / 32768.0;
	case AV_SAMPLE_FMT_S32:
		return ((const int32_t *)(const void *)base)[at] / 2147483648.0;
	case AV_SAMPLE_FMT_S64:
		return (double)((const int64_t *)(const void *)base)[at] /
		       9223372036854775808.0;
	case AV_SAMPLE_FMT_FLT:
		return ((const float *)(const void *)base)[at];
	case AV_SAMPLE_FMT_DBL:
		return ((const double *)(const void *)base)[at];
	default:
		return 0;
	}
}

/* The lowest and highest samples of up to want samples from where the
 * stream was sought, over all channels; want goes down by those read. */
static void extent(decoder *d, int64_t *want, double *low, double *high)
{
	*low = *high = 0;
	while (*want > 0 && decode_frame(d)) {
		const AVFrame *f = d->frame;
		int n = f->nb_samples < *want ? f->nb_samples : (int)*want;
		for (int ch = 0; ch < f->ch_layout.nb_channels; ch++)
			for (int i = 0; i < n; i++) {
				double v = sample(f, ch, i);
				*low = v < *low ? v : *low;
				*high = v > *high ? v : *high;
			}
		*want -= f->nb_samples;
	}
}

/* The waveform of the sound as FILES_MEDIA_PEAKS stretches, each two frames
 * (its lowest then its highest sample) scaled so that the loudest reaches
 * 1: a window of at most WAVE_WINDOW seconds read at the start of each, so
 * that a long sound costs no more than a short one. */
static void waveform(files_media *media, const char *path)
{
	decoder d = {0};
	double loudest = 0;

	if (!open_input(&d, path) || d.format->duration <= 0 ||
	    !open_decoder(&d, AVMEDIA_TYPE_AUDIO) ||
	    d.codec->sample_rate <= 0) {
		close_decoder(&d);
		return;
	}
	const AVStream *s = d.format->streams[d.stream];
	int64_t length = d.format->duration;
	int64_t start =
	    d.format->start_time != AV_NOPTS_VALUE ? d.format->start_time : 0;
	double window = (double)length / AV_TIME_BASE / FILES_MEDIA_PEAKS;
	if (window > WAVE_WINDOW)
		window = WAVE_WINDOW;
	for (int b = 0; b < FILES_MEDIA_PEAKS; b++) {
		int64_t at = start + length * b / FILES_MEDIA_PEAKS;
		int64_t want = (int64_t)(window * d.codec->sample_rate) + 1;
		double low, high;
		if (b && av_seek_frame(
			     d.format, d.stream,
			     av_rescale_q(at, AV_TIME_BASE_Q, s->time_base),
			     AVSEEK_FLAG_BACKWARD) < 0)
			break;
		avcodec_flush_buffers(d.codec);
		extent(&d, &want, &low, &high);
		media->wave[2 * (size_t)b] = (float)low;
		media->wave[2 * (size_t)b + 1] = (float)high;
		loudest = -low > loudest ? -low : loudest;
		loudest = high > loudest ? high : loudest;
		media->wave_frames = 2 * (size_t)b + 2;
	}
	for (size_t f = 0; f < media->wave_frames && loudest > 0; f++)
		media->wave[f] = (float)(media->wave[f] / loudest);
	close_decoder(&d);
}

static bool load_audio(files_media *media, decoder *d, const char *path)
{
	int stream =
	    av_find_best_stream(d->format, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);

	if (stream < 0)
		return false;
	media->audio = true;
	describe_audio(media, d, stream);
	waveform(media, path);
	if (!embedded_cover(media, d)) {
		free(media->pixels);
		media->pixels = NULL;
		media->width = media->height = 0;
		folder_cover(media, path);
	}
	return true;
}

/* The picture of an image, or the frame at a tenth of a video. */
static bool load_picture(files_media *media, decoder *d)
{
	if (!open_decoder(d, AVMEDIA_TYPE_VIDEO))
		return false;
	media->video = is_video(d);
	if (media->video &&
	    av_seek_frame(d->format, -1, d->format->duration / 10,
			  AVSEEK_FLAG_BACKWARD) >= 0)
		avcodec_flush_buffers(d->codec);
	if (!decode_frame(d) || !convert(media, d->frame))
		return false;
	describe(media, d);
	return true;
}

bool files_media_load(files_media *media, const char *path)
{
	decoder d = {0};
	bool ok;

	memset(media, 0, sizeof(*media));
	av_log_set_level(AV_LOG_QUIET); /* nothing may reach the terminal */
	ok = open_input(&d, path) &&
	     (has_picture(&d) ? load_picture(media, &d)
			      : load_audio(media, &d, path));
	close_decoder(&d);
	if (!ok)
		files_media_free(media);
	return ok;
}

void files_media_free(files_media *media)
{
	free(media->pixels);
	memset(media, 0, sizeof(*media));
}
