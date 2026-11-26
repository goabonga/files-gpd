/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "help.h"

static const char *const titles[FILES_HELP_GROUPS] = {
    "Navigation", "Folders", "Files", "Panel", "General"};

static const struct {
	files_action action;
	size_t group;
	const char *description;
} rows[] = {
    {FILES_ACT_UP, 0, "Select the previous entry"},
    {FILES_ACT_DOWN, 0, "Select the next entry"},
    {FILES_ACT_PAGE_UP, 0, "Move one page up"},
    {FILES_ACT_PAGE_DOWN, 0, "Move one page down"},
    {FILES_ACT_FIRST, 0, "Select the first entry"},
    {FILES_ACT_LAST, 0, "Select the last entry"},
    {FILES_ACT_OPEN, 1, "Expand or collapse the selected folder"},
    {FILES_ACT_CLOSE, 1, "Collapse the folder or select its parent"},
    {FILES_ACT_COPY, 2, "Copy the selected entry"},
    {FILES_ACT_MOVE, 2, "Move the selected entry"},
    {FILES_ACT_RENAME, 2, "Rename the selected entry"},
    {FILES_ACT_DELETE, 2, "Delete the selected entry"},
    {FILES_ACT_SWITCH_PANEL, 3, "Switch between the details and the preview"},
    {FILES_ACT_SCROLL_DOWN, 3, "Scroll the panel down half a page"},
    {FILES_ACT_SCROLL_UP, 3, "Scroll the panel up half a page"},
    {FILES_ACT_HELP, 4, "Show the shortcuts"},
    {FILES_ACT_QUIT, 4, "Quit"},
};

void files_help_init(files_help *help, const files_config *config)
{
	size_t used = 0;

	for (size_t group = 0; group < FILES_HELP_GROUPS; group++) {
		size_t start = used;
		for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
			if (rows[i].group == group)
				help->entries[used++] = (ctui_help_entry){
				    config->bindings[rows[i].action].label,
				    rows[i].description};
		if (group == FILES_HELP_GROUPS - 1)
			help->entries[used++] = (ctui_help_entry){
			    "Esc / Enter", "Close the shortcuts"};
		help->groups[group] = (ctui_help_group){
		    titles[group], help->entries + start, used - start};
	}
	ctui_helpview_init(&help->view, help->groups, FILES_HELP_GROUPS);
	help->view.title = "Keyboard shortcuts";
}
