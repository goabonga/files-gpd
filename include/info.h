/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_INFO_H
#define FILES_INFO_H

#include <ctui/panel.h>
#include <stddef.h>
#include <stdint.h>

/* Writes size as "512 B", "1.2 KiB", "3.0 MiB", ... into buf. */
void files_info_size(char *buf, size_t cap, uint64_t size);

/*
 * Replaces the content of panel with the details of path, read without
 * following a final symbolic link: its kind, MIME type (from libmagic), size
 * or number of entries, link target, permissions, owner and dates. The panel
 * must be initialised.
 */
void files_info_build(ctui_panel *panel, const char *path);

#endif /* FILES_INFO_H */
