/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "info.h"
#include "mime.h"

#include <dirent.h>
#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

void files_info_size(char *buf, size_t cap, uint64_t size)
{
	static const char *const units[] = {"KiB", "MiB", "GiB", "TiB", "PiB"};
	double value = (double)size;
	size_t unit = 0;

	if (size < 1024) {
		snprintf(buf, cap, "%llu B", (unsigned long long)size);
		return;
	}
	value /= 1024;
	while (value >= 1024 && unit + 1 < sizeof(units) / sizeof(units[0])) {
		value /= 1024;
		unit++;
	}
	snprintf(buf, cap, "%.1f %s", value, units[unit]);
}

static void row(ctui_panel *panel, const char *label, const char *value)
{
	char line[4200];

	snprintf(line, sizeof(line), "  %-12s %s", label, value);
	ctui_panel_add_line(panel, line);
}

static const char *kind(mode_t mode)
{
	if (S_ISDIR(mode))
		return "Folder";
	if (S_ISREG(mode))
		return "File";
	if (S_ISLNK(mode))
		return "Symbolic link";
	if (S_ISFIFO(mode))
		return "Named pipe";
	if (S_ISSOCK(mode))
		return "Socket";
	if (S_ISCHR(mode))
		return "Character device";
	if (S_ISBLK(mode))
		return "Block device";
	return "Unknown";
}

static void permissions(char out[11], mode_t mode)
{
	static const char bits[] = "rwxrwxrwx";
	unsigned m = (unsigned)mode;

	out[0] = S_ISDIR(mode)	  ? 'd'
		 : S_ISLNK(mode)  ? 'l'
		 : S_ISFIFO(mode) ? 'p'
		 : S_ISSOCK(mode) ? 's'
		 : S_ISCHR(mode)  ? 'c'
		 : S_ISBLK(mode)  ? 'b'
				  : '-';
	for (unsigned i = 0; i < 9; i++)
		out[i + 1] = (m & (1u << (8u - i))) ? bits[i] : '-';
	if (m & (unsigned)S_ISUID)
		out[3] = out[3] == 'x' ? 's' : 'S';
	if (m & (unsigned)S_ISGID)
		out[6] = out[6] == 'x' ? 's' : 'S';
	if (m & (unsigned)S_ISVTX)
		out[9] = out[9] == 'x' ? 't' : 'T';
	out[10] = '\0';
}

static void when(char *buf, size_t cap, time_t t)
{
	struct tm tm;

	if (!localtime_r(&t, &tm) || !strftime(buf, cap, "%Y-%m-%d %H:%M", &tm))
		snprintf(buf, cap, "%lld", (long long)t);
}

/* Entries of a folder other than . and .., or -1 when it cannot be read. */
static long count_entries(const char *path)
{
	DIR *dir = opendir(path);
	long count = 0;
	const struct dirent *entry;

	if (!dir)
		return -1;
	while ((entry = readdir(dir)))
		if (strcmp(entry->d_name, ".") != 0 &&
		    strcmp(entry->d_name, "..") != 0)
			count++;
	closedir(dir);
	return count;
}

/* The MIME type, then the charset of text. */
static void mime_rows(ctui_panel *panel, const char *path)
{
	const char *mime = files_mime_file(path), *charset;
	char type[256];
	size_t length;

	if (!mime) {
		row(panel, "MIME", "unknown");
		return;
	}
	charset = strstr(mime, "; charset=");
	length = charset ? (size_t)(charset - mime) : strlen(mime);
	if (length >= sizeof(type))
		length = sizeof(type) - 1;
	memcpy(type, mime, length);
	type[length] = '\0';
	row(panel, "MIME", type);
	if (charset && strcmp(charset + 10, "binary") != 0)
		row(panel, "Charset", charset + 10);
}

static void entry_section(ctui_panel *panel, const char *path,
			  const struct stat *st)
{
	const char *slash = strrchr(path, '/');
	char text[4096], size[64];

	ctui_panel_section(panel, "Entry");
	row(panel, "Name", slash && slash[1] ? slash + 1 : path);
	row(panel, "Kind", kind(st->st_mode));
	mime_rows(panel, path);
	if (S_ISDIR(st->st_mode)) {
		long count = count_entries(path);
		if (count >= 0)
			snprintf(text, sizeof(text), "%ld", count);
		else
			snprintf(text, sizeof(text), "%s", strerror(errno));
		row(panel, "Items", text);
	} else {
		files_info_size(size, sizeof(size), (uint64_t)st->st_size);
		if (st->st_size >= 1024)
			snprintf(text, sizeof(text), "%s (%lld B)", size,
				 (long long)st->st_size);
		else
			snprintf(text, sizeof(text), "%s", size);
		row(panel, "Size", text);
	}
	if (S_ISLNK(st->st_mode)) {
		ssize_t n = readlink(path, text, sizeof(text) - 1);
		text[n > 0 ? n : 0] = '\0';
		row(panel, "Target", n > 0 ? text : "?");
	}
}

static void access_section(ctui_panel *panel, const struct stat *st)
{
	const struct passwd *user = getpwuid(st->st_uid);
	const struct group *group = getgrgid(st->st_gid);
	char mode[11], text[256], uid[24], gid[24];

	permissions(mode, st->st_mode);
	ctui_panel_section(panel, "Access");
	snprintf(text, sizeof(text), "%s  %04o", mode,
		 (unsigned)st->st_mode & 07777u);
	row(panel, "Permissions", text);
	snprintf(uid, sizeof(uid), "%u", (unsigned)st->st_uid);
	snprintf(gid, sizeof(gid), "%u", (unsigned)st->st_gid);
	snprintf(text, sizeof(text), "%s:%s", user ? user->pw_name : uid,
		 group ? group->gr_name : gid);
	row(panel, "Owner", text);
}

static void dates_section(ctui_panel *panel, const struct stat *st)
{
	char text[64];

	ctui_panel_section(panel, "Dates");
	when(text, sizeof(text), st->st_mtime);
	row(panel, "Modified", text);
	when(text, sizeof(text), st->st_atime);
	row(panel, "Accessed", text);
	when(text, sizeof(text), st->st_ctime);
	row(panel, "Changed", text);
}

void files_info_build(ctui_panel *panel, const char *path)
{
	struct stat st;

	ctui_panel_free(panel);
	if (lstat(path, &st) != 0) {
		ctui_panel_finish(panel, strerror(errno));
		return;
	}
	entry_section(panel, path, &st);
	access_section(panel, &st);
	dates_section(panel, &st);
	ctui_panel_finish(panel, NULL);
}
