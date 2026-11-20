/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "archive_list.h"
#include "check.h"

#include <archive.h>
#include <archive_entry.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/files-archive-XXXXXX";

typedef struct listing {
	char names[8][64];
	int64_t sizes[8];
	bool folders[8];
	size_t count;
} listing;

static void collect(void *context, const char *path, int64_t size, bool folder)
{
	listing *l = context;

	if (l->count == 8)
		return;
	snprintf(l->names[l->count], sizeof(l->names[0]), "%s", path);
	l->sizes[l->count] = size;
	l->folders[l->count++] = folder;
}

static void make_path(char *buf, size_t cap, const char *name)
{
	snprintf(buf, cap, "%s/%s", root, name);
}

/* Writes an archive of the given format and filter holding a folder and
 * count files of 1234 bytes. */
static void write_archive(const char *name, int format, int filter,
			  size_t count)
{
	char path[128], data[1234];
	struct archive *a = archive_write_new();
	struct archive_entry *e = archive_entry_new();

	memset(data, 'x', sizeof(data));
	make_path(path, sizeof(path), name);
	archive_write_set_format(a, format);
	if (filter)
		archive_write_add_filter(a, filter);
	CHECK(archive_write_open_filename(a, path) == ARCHIVE_OK);
	if (format == ARCHIVE_FORMAT_RAW) {
		/* The raw format holds the data of a single file. */
		archive_entry_set_pathname(e, "single");
		archive_entry_set_filetype(e, AE_IFREG);
		archive_entry_set_size(e, sizeof(data));
		archive_write_header(a, e);
		archive_write_data(a, data, sizeof(data));
	} else if (count) {
		archive_entry_set_pathname(e, "docs");
		archive_entry_set_filetype(e, AE_IFDIR);
		archive_entry_set_perm(e, 0755);
		archive_write_header(a, e);
	}
	for (size_t i = 0; i < count; i++) {
		char member[32];
		snprintf(member, sizeof(member), "docs/%zu.txt", i);
		archive_entry_clear(e);
		archive_entry_set_pathname(e, member);
		archive_entry_set_filetype(e, AE_IFREG);
		archive_entry_set_perm(e, 0644);
		archive_entry_set_size(e, sizeof(data));
		archive_write_header(a, e);
		archive_write_data(a, data, sizeof(data));
	}
	archive_entry_free(e);
	archive_write_close(a);
	archive_write_free(a);
}

static const char *list(const char *name, size_t max, listing *l, bool *more)
{
	char path[128];
	int fd;
	const char *format;

	make_path(path, sizeof(path), name);
	fd = open(path, O_RDONLY);
	CHECK(fd >= 0);
	memset(l, 0, sizeof(*l));
	format = fd >= 0 ? files_archive_list(fd, max, collect, l, more) : NULL;
	if (fd >= 0)
		close(fd);
	return format;
}

static void test_tar_gz(void)
{
	listing l;
	bool more = false;
	const char *format;

	write_archive("docs.tar.gz", ARCHIVE_FORMAT_TAR_PAX_RESTRICTED,
		      ARCHIVE_FILTER_GZIP, 2);
	format = list("docs.tar.gz", 10, &l, &more);
	CHECK(format && strstr(format, "tar"));
	CHECK(!more);
	CHECK(l.count == 3);
	CHECK(strncmp(l.names[0], "docs", 4) == 0 && l.folders[0]);
	CHECK(strcmp(l.names[1], "docs/0.txt") == 0 && !l.folders[1]);
	CHECK(l.sizes[1] == 1234);
	format = list("docs.tar.gz", 2, &l, &more);
	CHECK(format && more && l.count == 2);
}

static void test_zip(void)
{
	listing l;
	bool more = false;
	const char *format;

	write_archive("docs.zip", ARCHIVE_FORMAT_ZIP, 0, 1);
	format = list("docs.zip", 10, &l, &more);
	CHECK(format && strstr(format, "ZIP"));
	CHECK(l.count == 2);
	CHECK(strcmp(l.names[1], "docs/0.txt") == 0);
}

static void test_empty_archive(void)
{
	listing l;
	bool more = false;
	const char *format;

	write_archive("empty.tar", ARCHIVE_FORMAT_TAR_USTAR, 0, 0);
	format = list("empty.tar", 10, &l, &more);
	CHECK(format != NULL);
	CHECK(l.count == 0 && !more);
}

static void test_not_archives(void)
{
	static const char text[] = "plain text, not an archive\n";
	char path[128];
	listing l;
	bool more = false;
	FILE *f;

	make_path(path, sizeof(path), "plain.txt");
	f = fopen(path, "w");
	CHECK(f != NULL);
	if (f) {
		fputs(text, f);
		fclose(f);
	}
	CHECK(list("plain.txt", 10, &l, &more) == NULL);
	/* gzip of a single file, without tar: compressed, but no archive. */
	write_archive("single.gz", ARCHIVE_FORMAT_RAW, ARCHIVE_FILTER_GZIP, 0);
	CHECK(list("single.gz", 10, &l, &more) == NULL);
	/* Empty data is no archive either. */
	make_path(path, sizeof(path), "nothing.gz");
	f = fopen(path, "w");
	CHECK(f != NULL);
	if (f)
		fclose(f);
	CHECK(list("nothing.gz", 10, &l, &more) == NULL);
}

int main(void)
{
	static const char *const names[] = {"docs.tar.gz", "docs.zip",
					    "empty.tar",   "plain.txt",
					    "single.gz",   "nothing.gz"};
	char path[128];

	if (!mkdtemp(root))
		return 1;
	test_tar_gz();
	test_zip();
	test_empty_archive();
	test_not_archives();
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		make_path(path, sizeof(path), names[i]);
		unlink(path);
	}
	rmdir(root);
	return check_report();
}
