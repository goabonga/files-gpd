/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_CONFIG_H
#define FILES_CONFIG_H

#include <ctui/theme.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define FILES_BINDING_KEYS 4

typedef enum files_action {
	FILES_ACT_UP,
	FILES_ACT_DOWN,
	FILES_ACT_PAGE_UP,
	FILES_ACT_PAGE_DOWN,
	FILES_ACT_FIRST,
	FILES_ACT_LAST,
	FILES_ACT_OPEN,
	FILES_ACT_CLOSE,
	FILES_ACT_SWITCH_PANEL,
	FILES_ACT_SCROLL_DOWN,
	FILES_ACT_SCROLL_UP,
	FILES_ACT_HELP,
	FILES_ACT_QUIT,
	FILES_ACT_COUNT
} files_action;

typedef struct files_binding {
	int keys[FILES_BINDING_KEYS];
	size_t count;
	char label[128]; /* "Up / k", or "Disabled" */
} files_binding;

typedef struct files_config {
	files_binding bindings[FILES_ACT_COUNT];
	ctui_palette palette;
	ctui_style style;
	int foreground, background;
	char path[4096]; /* the file that was read, empty for the defaults */
} files_config;

void files_config_default(files_config *config);

/*
 * The defaults, overridden by $XDG_CONFIG_HOME/files/config.toml (or
 * ~/.config/files/config.toml) when it exists. False with a message in
 * error when the file cannot be read or is invalid.
 */
bool files_config_load(files_config *config, char *error, size_t cap);

/* The action bound to key, or FILES_ACT_COUNT. */
files_action files_config_action(const files_config *config, int key);

/* The key code of a shortcut name ("Ctrl+Q", "F1", "PageUp", "q"), or -1. */
int files_config_key(const char *name);

/* Installs the palette and the colours; call after initscr(). */
void files_config_apply(files_config *config);

/* Writes the default configuration as TOML. */
void files_config_dump(FILE *out);

#endif /* FILES_CONFIG_H */
