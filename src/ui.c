/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "config.h"
#include "files.h"
#include "help.h"
#include "info.h"
#include "mime.h"
#include "ops.h"
#include "preview.h"

#include <ctui/canvas.h>
#include <ctui/image.h>
#include <ctui/picker.h>
#include <ctui/scrollbar.h>
#include <ctui/statusbar.h>
#include <ctui/tabbar.h>
#include <ctui/tabpanel.h>
#include <ctui/terminal.h>
#include <ctui/theme.h>
#include <ctui/tree.h>
#include <curses.h>
#include <locale.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BRAND_UNICODE "\xef\x81\xbc" /* the open folder of the ctui tree */
#define BRAND_ASCII "[F]"
#define WHEEL_ROWS 3	     /* scrolled by a notch of the wheel */
#define PANEL_MIN_COLUMNS 80 /* narrower terminals show the tree alone */
#define WAVE_ROWS 6	     /* of the waveform of a sound */

enum { PANEL_INFO, PANEL_PREVIEW, PANEL_COUNT };

/* The operation whose dialog is open. */
typedef enum files_op {
	OP_NONE,
	OP_COPY,
	OP_MOVE,
	OP_RENAME,
	OP_DELETE
} files_op;

/* The operation of each action. */
static const files_op action_ops[FILES_ACT_COUNT] = {
    [FILES_ACT_COPY] = OP_COPY,
    [FILES_ACT_MOVE] = OP_MOVE,
    [FILES_ACT_RENAME] = OP_RENAME,
    [FILES_ACT_DELETE] = OP_DELETE,
};

static const char *const panel_labels[PANEL_COUNT] = {"Info", "Preview"};

typedef struct files_view {
	files_config config;
	files_help help;
	bool help_visible;
	files_op op;
	char target[4096]; /* the entry of the operation */
	char input[4096];
	char question[4200]; /* of the prompt */
	bool picking; /* the folder of a copy or a move is being chosen */
	ctui_picker picker;
	char folder[CTUI_PICKER_PATH]; /* the chosen one */
	ctui_prompt prompt;
	ctui_confirm confirm;
	ctui_tree tree;
	ctui_scrollbar scrollbar;
	bool tree_moved; /* the rows of the tree left the selection */
	ctui_tabpanel tabs;
	ctui_panel info;
	files_preview preview;
	char panel_path[4096]; /* the entry in the panels, empty to reread it */
	struct preview_key {   /* what the preview was built for */
		char path[4096];
		int width;
		off_t size;
		struct timespec mtime;
	} built;
	char scrolled[4096]; /* the entry top[] belongs to */
	size_t top[PANEL_COUNT];
	ctui_scrollbar panel_bar;
	char message[256]; /* the last tree error, until the next key */
} files_view;

/* The ctui tree key performing each navigation action. */
static const int tree_keys[FILES_ACT_COUNT] = {
    [FILES_ACT_UP] = KEY_UP,	     [FILES_ACT_DOWN] = KEY_DOWN,
    [FILES_ACT_PAGE_UP] = KEY_PPAGE, [FILES_ACT_PAGE_DOWN] = KEY_NPAGE,
    [FILES_ACT_FIRST] = KEY_HOME,    [FILES_ACT_LAST] = KEY_END,
    [FILES_ACT_OPEN] = '\n',	     [FILES_ACT_CLOSE] = KEY_LEFT,
};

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

static int panel_width(void)
{
	return COLS >= PANEL_MIN_COLUMNS ? COLS / 2 : 0;
}

static void draw_tree(files_view *v)
{
	int rows = tree_rows(),
	    width = COLS - (panel_width() ? panel_width() + 1 : 0);

	if (rows < 1 || width < 1)
		return;
	size_t last =
	    v->tree.count > (size_t)rows ? v->tree.count - (size_t)rows : 0;
	if (!v->tree_moved)
		ctui_tree_scroll(&v->tree, (size_t)rows);
	else if (v->tree.top > last)
		v->tree.top = last;
	ctui_scrollbar_set(&v->scrollbar, v->tree.count, (size_t)rows,
			   v->tree.top);
	bool scrolling = v->tree.count > (size_t)rows && width > 1;
	if (scrolling)
		width--;
	ctui_scrollbar_place(&v->scrollbar, 1, width, scrolling ? rows : 0);
	ctui_tree_draw(&v->tree, 1, 0, width, rows, !v->help_visible);
	if (scrolling)
		ctui_scrollbar_draw(&v->scrollbar, false);
}

static void erase_rows(int y, int x, int width, int rows)
{
	for (int r = 0; r < rows; r++)
		mvhline(y + r, x, ' ', width);
}

static int panel_rows(void)
{
	return tree_rows() - CTUI_TABPANEL_ROWS;
}

/* Draws the selected tab from row y in a width x rows area; returns the rows
 * of its whole content. */
/* Rebuilds the preview, which may decode a video, only when the entry, its
 * size or date, or the width changed. */
static void refresh_preview(files_view *v, const char *path, int width)
{
	struct stat st = {0};
	struct preview_key *b = &v->built;

	lstat(path, &st);
	if (strcmp(b->path, path) == 0 && b->width == width &&
	    b->size == st.st_size && b->mtime.tv_sec == st.st_mtim.tv_sec &&
	    b->mtime.tv_nsec == st.st_mtim.tv_nsec)
		return;
	files_preview_build(&v->preview, path, width, ctui_theme_unicode());
	snprintf(b->path, sizeof(b->path), "%s", path);
	b->width = width;
	b->size = st.st_size;
	b->mtime = st.st_mtim;
}

/* The waveform of a sound in Braille dots ('*' without UTF-8): each column
 * of dots joins the lowest and the highest sample of the stretches it
 * covers, around the middle line. */
static void draw_wave(const files_media *m, int y, int x, int width, int rows)
{
	ctui_canvas c;
	size_t stretches = m->wave_frames / 2;

	if (!ctui_canvas_init(&c, width, rows))
		return;
	int dots = ctui_canvas_width(&c);
	double mid = (ctui_canvas_height(&c) - 1) / 2.0;
	for (int col = 0; col < dots; col++) {
		size_t a = (size_t)col * stretches / (size_t)dots;
		size_t b = (size_t)(col + 1) * stretches / (size_t)dots;
		float low = 0, high = 0;

		if (b <= a)
			b = a + 1;
		for (size_t i = a; i < b && i < stretches; i++) {
			low = fminf(low, m->wave[2 * i]);
			high = fmaxf(high, m->wave[2 * i + 1]);
		}
		ctui_canvas_line(&c, col, (int)lround(mid - high * mid), col,
				 (int)lround(mid - low * mid), CTUI_ICON_CYAN);
	}
	ctui_canvas_draw(&c, y, x);
	ctui_canvas_free(&c);
}

/* The picture above its caption and the waveform of a sound below it;
 * nothing scrolls. */
static size_t draw_media(files_view *v, int y, int x, int width, int rows)
{
	const files_media *m = &v->preview.media;
	int caption = (int)v->preview.doc.line_count;
	int wave = m->wave_frames ? WAVE_ROWS : 0;
	int picture =
	    m->pixels ? rows - caption - 1 - (wave ? wave + 1 : 0) : 0;
	ctui_rt_view text = {.ellipsis = true};

	if (picture < 2)
		picture = 0;
	if (picture) {
		ctui_image image = {m->pixels, m->width, m->height, 3,
				    (size_t)m->width * 3};
		ctui_image_view view = ctui_image_view_default();
		view.renderer = CTUI_IMAGE_PIXELS;
		ctui_image_draw(&image, &view, y, x, width, picture);
	}
	int top = y + (picture ? picture + 1 : 0);
	ctui_rt_draw(&v->preview.doc, &text, top, x, width, y + rows - top);
	top += caption + 1;
	if (wave > y + rows - top)
		wave = y + rows - top;
	if (wave >= 2)
		draw_wave(m, top, x, width, wave);
	return (size_t)rows;
}

static size_t draw_tab(files_view *v, int y, int x, int width, int rows,
		       size_t top)
{
	if (v->tabs.selected == PANEL_PREVIEW && v->preview.has_media)
		return draw_media(v, y, x + 2, width - 2, rows);
	if (v->tabs.selected == PANEL_PREVIEW) {
		/* Two columns of margin, like the rows of the Info tab. */
		ctui_rt_view view = {.ellipsis = true, .top = top};
		ctui_style_begin(&v->config.preview_style);
		ctui_rt_draw(&v->preview.doc, &view, y, x + 2, width - 2, rows);
		ctui_style_end();
		return ctui_rt_height(&v->preview.doc, width - 2, false);
	}
	ctui_panel_layout layout;
	ctui_panel_arrange(&v->info, width, false, &layout);
	ctui_panel_draw(&v->info, &layout, y, x, rows, top);
	size_t total = layout.rows;
	ctui_panel_layout_free(&layout);
	return total;
}

static void draw_panel(files_view *v)
{
	int rows = panel_rows(), width = panel_width(), x = COLS - width;
	int y = 1 + CTUI_TABPANEL_ROWS;
	const char *path = v->tree.entries[v->tree.selected].path;
	size_t *top = &v->top[v->tabs.selected];

	if (rows < 1 || width < 4)
		return;
	if (strcmp(path, v->scrolled) != 0) {
		memset(v->top, 0, sizeof(v->top));
		snprintf(v->scrolled, sizeof(v->scrolled), "%s", path);
	}
	/* The last column is kept for the scrollbar. */
	if (strcmp(path, v->panel_path) != 0) {
		files_info_build(&v->info, path);
		refresh_preview(v, path, width - 3);
		snprintf(v->panel_path, sizeof(v->panel_path), "%s", path);
	}
	ctui_tabpanel_draw(&v->tabs, 1, x, width, false);
	size_t total = draw_tab(v, y, x, width - 1, rows, *top);
	size_t last = total > (size_t)rows ? total - (size_t)rows : 0;
	if (*top > last) {
		*top = last;
		erase_rows(y, x, width - 1, rows);
		draw_tab(v, y, x, width - 1, rows, *top);
	}
	ctui_scrollbar_set(&v->panel_bar, total, (size_t)rows, *top);
	ctui_scrollbar_place(&v->panel_bar, y, COLS - 1, last ? rows : 0);
	if (last)
		ctui_scrollbar_draw(&v->panel_bar, false);
}

/* Half a page of the panel, at least one row. */
static size_t scroll_step(void)
{
	return panel_rows() > 3 ? (size_t)panel_rows() / 2 : 1;
}

static void draw(files_view *v)
{
	const ctui_tree_entry *root = &v->tree.entries[0];
	char where[4096], position[64];

	ctui_style_begin(&v->config.style);
	erase();
	ctui_tab tab = {.label = root->name, .enabled = true};
	ctui_tabbar bar = {.brand = ctui_theme_unicode() ? BRAND_UNICODE
							 : BRAND_ASCII,
			   .tabs = &tab,
			   .count = 1};
	if (LINES > 0)
		ctui_tabbar_draw(0, &bar);
	draw_tree(v);
	draw_panel(v);
	snprintf(position, sizeof(position), "%zu/%zu", v->tree.selected + 1,
		 v->tree.count);
	const ctui_segment left[] = {
	    {"files", CTUI_TONE_DARK, true},
	    {home_relative(root->path, where, sizeof(where)), CTUI_TONE_IDLE,
	     false},
	    {v->message[0] ? v->message : selected_path(&v->tree),
	     v->message[0] ? CTUI_TONE_BAD : CTUI_TONE_INFO, false}};
	const ctui_segment right[] = {{position, CTUI_TONE_IDLE, false},
				      {FILES_VERSION, CTUI_TONE_DARK, false}};
	/* The bar drops a right run that does not fit: give up the version
	 * first, so that the position stays as long as there is room. */
	size_t right_count = 2;
	if (ctui_statusbar_width(left, 3) + ctui_statusbar_width(right, 2) >=
	    COLS)
		right_count = 1;
	if (LINES > 1)
		ctui_statusbar_draw(LINES - 1, left, 3, right, right_count);
	if (v->help_visible)
		ctui_helpview_draw(&v->help.view);
	curs_set(v->op != OP_NONE && v->op != OP_DELETE && !v->picking);
	if (v->picking)
		ctui_picker_draw(&v->picker);
	else if (v->op == OP_DELETE)
		ctui_confirm_draw(&v->confirm);
	else if (v->op != OP_NONE)
		ctui_prompt_draw(&v->prompt);
	ctui_style_end();
	refresh();
	ctui_image_flush(NULL);
}

/* Whether path is in the n paths of list. */
static bool listed(char *const *list, size_t n, const char *path)
{
	for (size_t i = 0; i < n; i++)
		if (!strcmp(list[i], path))
			return true;
	return false;
}

/* Reads the tree again with the same folders expanded and selects path,
 * else the entry at the place of the selection. */
static void reload(files_view *v, const char *path)
{
	char **expanded = (char **)calloc(v->tree.count, sizeof(*expanded));
	char root[4096], error[sizeof(v->message)];
	size_t n = 0, selected = v->tree.selected;
	ctui_tree fresh = {0};

	if (!expanded)
		return;
	for (size_t i = 1; i < v->tree.count; i++)
		if (v->tree.entries[i].expanded)
			expanded[n++] = strdup(v->tree.entries[i].path);
	snprintf(root, sizeof(root), "%s", v->tree.entries[0].path);
	if (ctui_tree_init(&fresh, root, error, sizeof(error))) {
		ctui_tree_free(&v->tree);
		v->tree = fresh;
		v->tree_moved = false;
		for (size_t i = 1; i < v->tree.count; i++)
			if (v->tree.entries[i].directory &&
			    !v->tree.entries[i].expanded &&
			    listed(expanded, n, v->tree.entries[i].path))
				ctui_tree_toggle(&v->tree, i, error,
						 sizeof(error));
		v->tree.selected =
		    selected < v->tree.count ? selected : v->tree.count - 1;
		for (size_t i = 0; path && i < v->tree.count; i++)
			if (!strcmp(v->tree.entries[i].path, path))
				v->tree.selected = i;
	} else
		snprintf(v->message, sizeof(v->message), "%s", error);
	for (size_t i = 0; i < n; i++)
		free(expanded[i]);
	free((void *)expanded);
}

/* Opens the dialog of an operation on the selected entry; the root of the
 * tree takes none. */
static void start(files_view *v, files_op op)
{
	const ctui_tree_entry *entry = &v->tree.entries[v->tree.selected];

	if (v->tree.selected == 0) {
		snprintf(v->message, sizeof(v->message),
			 "%s: the root of the tree", entry->name);
		return;
	}
	snprintf(v->target, sizeof(v->target), "%s", entry->path);
	snprintf(v->input, sizeof(v->input), "%s", entry->name);
	if (op == OP_COPY || op == OP_MOVE) {
		char folder[4096];
		snprintf(folder, sizeof(folder), "%.*s",
			 (int)(strrchr(entry->path, '/') - entry->path),
			 entry->path);
		if (!ctui_picker_open(&v->picker, CTUI_PICKER_FOLDER, folder)) {
			snprintf(v->message, sizeof(v->message), "%s",
				 v->picker.error);
			ctui_picker_free(&v->picker);
			return;
		}
		v->picking = true;
	} else if (op == OP_DELETE)
		ctui_confirm_init(&v->confirm, "Delete", entry->name);
	else
		ctui_prompt_init(&v->prompt, "Rename to", v->input,
				 sizeof(v->input));
	v->op = op;
}

/* The picker of a copy or a move gave result: a chosen folder leads to the
 * prompt of the name there, anything but OPEN closes the picker. */
static void picked(files_view *v, ctui_dialog_result result)
{
	char where[4096];

	if (result == CTUI_DIALOG_OPEN)
		return;
	v->picking = false;
	if (result == CTUI_DIALOG_ACCEPTED) {
		snprintf(v->folder, sizeof(v->folder), "%s", v->picker.chosen);
		snprintf(v->question, sizeof(v->question), "%s into %s as",
			 v->op == OP_MOVE ? "Move" : "Copy",
			 home_relative(v->folder, where, sizeof(where)));
		ctui_prompt_init(&v->prompt, v->question, v->input,
				 sizeof(v->input));
	} else
		v->op = OP_NONE;
	ctui_picker_free(&v->picker);
}

/* Runs the accepted operation and shows its result in the tree. */
static void run(files_view *v)
{
	char done[4096];

	if (v->op == OP_DELETE) {
		if (files_ops_delete(v->target, v->message, sizeof(v->message)))
			reload(v, NULL);
		else
			reload(v, v->target); /* a part may be gone */
	} else if (v->op == OP_COPY || v->op == OP_MOVE) {
		char to[sizeof(v->folder) + sizeof(v->input)];
		snprintf(to, sizeof(to), "%s/%s",
			 strcmp(v->folder, "/") ? v->folder : "", v->input);
		if ((v->op == OP_COPY ? files_ops_copy : files_ops_move)(
			v->target, to, done, sizeof(done), v->message,
			sizeof(v->message)))
			reload(v, done);
		else
			reload(v, v->target); /* a part may be there */
	} else if (files_ops_rename(v->target, v->input, done, sizeof(done),
				    v->message, sizeof(v->message)))
		reload(v, done);
}

/* Applies a key; false when the interface must close. */
static bool handle(files_view *v, int key)
{
	files_action action = files_config_action(&v->config, key);

	if (v->picking) {
		ctui_rect box;
		size_t rows =
		    ctui_picker_geometry_for(&v->picker, LINES, COLS, &box)
			? ctui_picker_rows(box.height)
			: 1;
		picked(v, ctui_picker_key(&v->picker, key, rows));
		return true;
	}
	if (v->op != OP_NONE) {
		ctui_dialog_result result =
		    v->op == OP_DELETE ? ctui_confirm_key(&v->confirm, key)
				       : ctui_prompt_key(&v->prompt, key);
		if (result == CTUI_DIALOG_ACCEPTED)
			run(v);
		if (result != CTUI_DIALOG_OPEN)
			v->op = OP_NONE;
		return true;
	}
	v->message[0] = '\0';
	if (v->help_visible) {
		if (action == FILES_ACT_HELP ||
		    ctui_helpview_key(&v->help.view, key, LINES, COLS) !=
			CTUI_DIALOG_OPEN)
			v->help_visible = false;
		return true;
	}
	if (action == FILES_ACT_QUIT)
		return false;
	if (action != FILES_ACT_COUNT && action_ops[action] != OP_NONE) {
		start(v, action_ops[action]);
		return true;
	}
	if (action == FILES_ACT_SWITCH_PANEL) {
		ctui_tabpanel_select(&v->tabs,
				     (v->tabs.selected + 1) % PANEL_COUNT);
		return true;
	}
	if (action == FILES_ACT_SCROLL_DOWN || action == FILES_ACT_SCROLL_UP) {
		size_t *top = &v->top[v->tabs.selected], step = scroll_step();
		if (action == FILES_ACT_SCROLL_DOWN)
			*top += step; /* clamped when drawn */
		else
			*top = *top > step ? *top - step : 0;
		return true;
	}
	if (action == FILES_ACT_HELP) {
		files_help_init(&v->help, &v->config);
		v->help_visible = true;
		return true;
	}
	if (action == FILES_ACT_COUNT || !tree_keys[action])
		return true;
	int rows = tree_rows();
	char error[sizeof(v->message)];
	v->tree_moved = false;
	if (ctui_tree_key(&v->tree, tree_keys[action],
			  rows > 0 ? (size_t)rows : 1, error,
			  sizeof(error)) == CTUI_TREE_ERROR)
		snprintf(v->message, sizeof(v->message), "%s", error);
	return true;
}

/* A left press on row y of the tree selects the entry there; on the
 * selected entry it expands or collapses that folder. */
static void click_tree(files_view *v, int y)
{
	int row = y - 1;
	char error[sizeof(v->message)];

	if (row < 0 || row >= tree_rows())
		return;
	size_t index = v->tree.top + (size_t)row;
	if (index >= v->tree.count)
		return;
	v->message[0] = '\0';
	if (index != v->tree.selected)
		v->tree.selected = index;
	else if (!ctui_tree_toggle(&v->tree, index, error, sizeof(error)))
		snprintf(v->message, sizeof(v->message), "%s", error);
}

/* Shows the rows of the tree from the offset of its scrollbar; the
 * selection stays where it is, and so does the panel, until a key moves it
 * into view again. */
static void scroll_tree(files_view *v)
{
	v->tree.top = v->scrollbar.offset;
	v->tree_moved = true;
}

/* Shows the tab from the offset of the scrollbar of the panel. */
static void scroll_panel(files_view *v)
{
	v->top[v->tabs.selected] = v->panel_bar.offset;
}

/* A left press on column x of the labels of the panel shows that tab. */
static void click_tabs(files_view *v, int x)
{
	int tab = ctui_tabpanel_hit(&v->tabs, panel_width(), x);

	if (tab >= 0)
		ctui_tabpanel_select(&v->tabs, (size_t)tab);
}

/* A notch of the wheel at column x, dir 1 down or -1 up: it scrolls the
 * shortcuts when they are open, else the tab under the pointer or the
 * tree, like their scrollbars; the folder picker when it is open, and
 * nothing under the other dialogs of an operation. */
static void wheel(files_view *v, int x, int dir)
{
	int panel = panel_width();

	if (v->picking) {
		ctui_picker_wheel(&v->picker, LINES, COLS, dir * WHEEL_ROWS);
		return;
	}
	if (v->op != OP_NONE)
		return; /* the dialog of an operation scrolls nothing */
	if (v->help_visible)
		ctui_helpview_wheel(&v->help.view, LINES, COLS, dir);
	else if (panel && x >= COLS - panel) {
		if (ctui_scrollbar_wheel(&v->panel_bar, dir * WHEEL_ROWS))
			scroll_panel(v);
	} else if (ctui_scrollbar_wheel(&v->scrollbar, dir * WHEEL_ROWS))
		scroll_tree(v);
}

/* Applies the mouse events behind a KEY_MOUSE: a click on the close button
 * of the shortcuts closes them, a click on the tree selects or opens, its
 * scrollbar scrolls it by a page or follows a drag of its thumb, a click on
 * a label of the panel shows its tab, the scrollbar of the tab scrolls it
 * like that of the tree, and the wheel scrolls what is under the pointer. */
static void mouse(files_view *v)
{
	MEVENT event;

	while (getmouse(&event) == OK) {
		if (event.bstate & (mmask_t)BUTTON1_RELEASED) {
			ctui_scrollbar_release(&v->scrollbar);
			ctui_scrollbar_release(&v->panel_bar);
			continue;
		}
		if (v->scrollbar.dragging) {
			if (ctui_scrollbar_drag(&v->scrollbar, event.y))
				scroll_tree(v);
			continue;
		}
		if (v->panel_bar.dragging) {
			if (ctui_scrollbar_drag(&v->panel_bar, event.y))
				scroll_panel(v);
			continue;
		}
		if (event.bstate &
		    (mmask_t)(BUTTON4_PRESSED | BUTTON5_PRESSED)) {
			wheel(v, event.x,
			      event.bstate & (mmask_t)BUTTON4_PRESSED ? -1 : 1);
			continue;
		}
		if (!(event.bstate & (mmask_t)BUTTON1_PRESSED))
			continue;
		if (v->picking) {
			picked(v, ctui_picker_click(&v->picker, LINES, COLS,
						    event.y, event.x));
			continue;
		}
		if (v->op == OP_DELETE) {
			int hit = ctui_confirm_hit(&v->confirm, LINES, COLS,
						   event.y, event.x);
			if (hit == 1)
				run(v);
			if (hit >= 0)
				v->op = OP_NONE;
			continue;
		}
		if (v->op != OP_NONE) {
			if (ctui_prompt_close_hit(&v->prompt, LINES, COLS,
						  event.y, event.x))
				v->op = OP_NONE;
			continue;
		}
		if (v->help_visible) {
			if (ctui_helpview_click(&v->help.view, LINES, COLS,
						event.y, event.x) ==
			    CTUI_DIALOG_CANCELLED)
				v->help_visible = false;
			continue;
		}
		int panel = panel_width();
		if (ctui_scrollbar_press(&v->scrollbar, event.y, event.x))
			scroll_tree(v);
		else if (ctui_scrollbar_press(&v->panel_bar, event.y, event.x))
			scroll_panel(v);
		else if (event.x < COLS - (panel ? panel + 1 : 0))
			click_tree(v, event.y);
		else if (panel && event.y == 1)
			click_tabs(v, event.x - (COLS - panel));
	}
}

static int loop(files_view *v)
{
	for (;;) {
		draw(v);
		int key = getch();
		if (key == ERR)
			return 1;
		v->panel_path[0] = '\0';
		if (key == KEY_RESIZE) {
			ctui_image_pixels_reset();
			clearok(stdscr, true);
		} else if (key == KEY_MOUSE)
			mouse(v);
		else if (!handle(v, key))
			return 0;
	}
}

/* ncurses asks an xterm for presses and releases only (mode 1000); a drag
 * also needs the moves made with a button held (mode 1002). */
static void drag_reports(bool on)
{
	fputs(on ? "\033[?1002h" : "\033[?1002l", stdout);
	fflush(stdout);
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
	if (!files_config_load(&v->config, error, sizeof(error))) {
		fprintf(stderr, "files: %s\n", error);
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
		set_escdelay(25);
		files_config_apply(&v->config);
		files_config_apply_graphics(&v->config);
		ctui_terminal_register_keys();
		mouseinterval(0);
		/* Presses, releases and the moves between them, for drags. */
		mousemask(BUTTON1_PRESSED | BUTTON1_RELEASED |
			      REPORT_MOUSE_POSITION | BUTTON4_PRESSED |
			      BUTTON5_PRESSED,
			  NULL);
		drag_reports(true);
		ctui_tabpanel_init(&v->tabs, panel_labels, PANEL_COUNT);
		files_preview_init(&v->preview);
		status = loop(v);
		drag_reports(false);
	}
	endwin();
	delscreen(screen);
	ctui_tree_free(&v->tree);
	ctui_panel_free(&v->info);
	files_preview_free(&v->preview);
	files_mime_close();
	if (!ready)
		fputs("files: cannot configure the terminal\n", stderr);
	return status;
}
