/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "files.h"

#include <ctui/scrollbar.h>
#include <ctui/statusbar.h>
#include <ctui/tabbar.h>
#include <ctui/terminal.h>
#include <ctui/theme.h>
#include <ctui/tree.h>
#include <curses.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define BRAND_UNICODE "\xef\x81\xbc" /* the open folder of the ctui tree */
#define BRAND_ASCII "[F]"
#define CTRL_Q 17

typedef struct files_view {
	ctui_tree tree;
	ctui_scrollbar scrollbar;
	char message[256]; /* the last tree error, until the next key */
} files_view;

static int tree_rows(void)
{
	return LINES > 2 ? LINES - 2 : 0;
}

static const char *home_relative(const char *path, char *buf, size_t cap)
{
	const char *home = getenv("HOME");
	size_t n = home ? strlen(home) : 0;

	if (n > 1 && strncmp(path, home, n) == 0 &&
	    (path[n] == '/' || path[n] == '\0')) {
		snprintf(buf, cap, "~%s", path + n);
		return buf;
	}
	return path;
}

static const char *selected_path(const ctui_tree *tree)
{
	if (tree->selected >= tree->count || tree->selected == 0)
		return ".";
	const char *path = tree->entries[tree->selected].path;
	size_t root = strlen(tree->entries[0].path);

	return path[root] == '/' ? path + root + 1 : path;
}

static void draw_tree(files_view *v)
{
	int rows = tree_rows(), width = COLS;

	if (rows < 1 || width < 1)
		return;
	ctui_tree_scroll(&v->tree, (size_t)rows);
	ctui_scrollbar_set(&v->scrollbar, v->tree.count, (size_t)rows,
			   v->tree.top);
	bool scrolling = v->tree.count > (size_t)rows && width > 1;
	if (scrolling)
		width--;
	ctui_scrollbar_place(&v->scrollbar, 1, width, scrolling ? rows : 0);
	ctui_tree_draw(&v->tree, 1, 0, width, rows, true);
	if (scrolling)
		ctui_scrollbar_draw(&v->scrollbar, false);
}

static void draw(files_view *v)
{
	const ctui_tree_entry *root = &v->tree.entries[0];
	char where[4096], position[64];

	erase();
	ctui_tab tab = {.label = root->name, .enabled = true};
	ctui_tabbar bar = {.brand = ctui_theme_unicode() ? BRAND_UNICODE
							 : BRAND_ASCII,
			   .tabs = &tab,
			   .count = 1};
	if (LINES > 0)
		ctui_tabbar_draw(0, &bar);
	draw_tree(v);
	snprintf(position, sizeof(position), "%zu/%zu", v->tree.selected + 1,
		 v->tree.count);
	const ctui_segment left[] = {
	    {home_relative(root->path, where, sizeof(where)), CTUI_TONE_DARK,
	     true},
	    {v->message[0] ? v->message : selected_path(&v->tree),
	     v->message[0] ? CTUI_TONE_BAD : CTUI_TONE_INFO, false}};
	const ctui_segment right[] = {{position, CTUI_TONE_DARK, false}};
	if (LINES > 1)
		ctui_statusbar_draw(LINES - 1, left, 2, right, 1);
	refresh();
}

/* Applies a key; false when the interface must close. */
static bool handle(files_view *v, int key)
{
	if (key == 'q' || key == CTRL_Q)
		return false;
	if (key == '\r' || key == KEY_ENTER)
		key = '\n';
	int rows = tree_rows();
	char error[sizeof(v->message)];
	v->message[0] = '\0';
	if (ctui_tree_key(&v->tree, key, rows > 0 ? (size_t)rows : 1, error,
			  sizeof(error)) == CTUI_TREE_ERROR)
		snprintf(v->message, sizeof(v->message), "%s", error);
	return true;
}

static int loop(files_view *v)
{
	for (;;) {
		draw(v);
		int key = getch();
		if (key == ERR)
			return 1;
		if (key == KEY_RESIZE)
			clearok(stdscr, true);
		else if (!handle(v, key))
			return 0;
	}
}

int files_run(const char *root)
{
	static files_view view;
	files_view *v = &view;
	char error[512];

	if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
		fputs("files: an interactive terminal is required\n", stderr);
		return 1;
	}
	setlocale(LC_ALL, "");
	if (!ctui_tree_init(&v->tree, root ? root : ".", error,
			    sizeof(error))) {
		fprintf(stderr, "files: %s\n", error);
		return 1;
	}
	SCREEN *screen = newterm(NULL, stdout, stdin);
	if (!screen) {
		ctui_tree_free(&v->tree);
		fputs("files: cannot initialise the terminal\n", stderr);
		return 1;
	}
	bool ready =
	    raw() != ERR && noecho() != ERR && keypad(stdscr, true) != ERR;
	int status = 1;
	if (ready) {
		curs_set(0);
		ctui_theme_init();
		ctui_terminal_register_keys();
		status = loop(v);
	}
	endwin();
	delscreen(screen);
	ctui_tree_free(&v->tree);
	if (!ready)
		fputs("files: cannot configure the terminal\n", stderr);
	return status;
}
