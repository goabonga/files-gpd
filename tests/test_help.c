/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "check.h"
#include "help.h"

#include <string.h>

static const ctui_help_entry *find(const files_help *h, const char *text)
{
	for (size_t g = 0; g < FILES_HELP_GROUPS; g++)
		for (size_t i = 0; i < h->groups[g].count; i++)
			if (!strcmp(h->groups[g].entries[i].description, text))
				return &h->groups[g].entries[i];
	return NULL;
}

static void test_groups(void)
{
	files_config c;
	files_help h;
	size_t entries = 0;

	files_config_default(&c);
	files_help_init(&h, &c);
	CHECK(h.view.groups == h.groups);
	CHECK(h.view.group_count == FILES_HELP_GROUPS);
	CHECK(strcmp(h.view.title, "Keyboard shortcuts") == 0);
	CHECK(strcmp(h.groups[0].title, "Navigation") == 0);
	CHECK(strcmp(h.groups[1].title, "Folders") == 0);
	CHECK(strcmp(h.groups[2].title, "Files") == 0);
	CHECK(strcmp(h.groups[3].title, "Panel") == 0);
	CHECK(strcmp(h.groups[4].title, "General") == 0);
	for (size_t g = 0; g < FILES_HELP_GROUPS; g++)
		entries += h.groups[g].count;
	CHECK(entries == FILES_ACT_COUNT + 1);
	CHECK(ctui_helpview_lines(&h.view) > entries);
}

static void test_labels_follow_the_bindings(void)
{
	files_config c;
	files_help h;
	const ctui_help_entry *e;

	files_config_default(&c);
	snprintf(c.bindings[FILES_ACT_QUIT].label,
		 sizeof(c.bindings[FILES_ACT_QUIT].label), "x");
	files_help_init(&h, &c);
	e = find(&h, "Quit");
	CHECK(e && strcmp(e->keys, "x") == 0);
	e = find(&h, "Show the shortcuts");
	CHECK(e && strcmp(e->keys, "F1 / ?") == 0);
	e = find(&h, "Close the shortcuts");
	CHECK(e && strcmp(e->keys, "Esc / Enter") == 0);
}

static void test_reopen_scrolls_to_top(void)
{
	files_config c;
	files_help h;

	files_config_default(&c);
	files_help_init(&h, &c);
	h.view.top = 5;
	files_help_init(&h, &c);
	CHECK(h.view.top == 0);
}

int main(void)
{
	test_groups();
	test_labels_follow_the_bindings();
	test_reopen_scrolls_to_top();
	return check_report();
}
