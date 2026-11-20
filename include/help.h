/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_HELP_H
#define FILES_HELP_H

#include "config.h"

#include <ctui/helpview.h>

#define FILES_HELP_GROUPS 3

typedef struct files_help {
	ctui_help_entry entries[FILES_ACT_COUNT + 1];
	ctui_help_group groups[FILES_HELP_GROUPS];
	ctui_helpview view;
} files_help;

/* Lists the shortcuts of config, whose labels must outlive help, and
 * scrolls the view back to the top. */
void files_help_init(files_help *help, const files_config *config);

#endif /* FILES_HELP_H */
