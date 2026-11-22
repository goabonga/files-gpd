/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "check.h"
#include "config.h"

#include <curses.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char home[] = "/tmp/files-config-XXXXXX";
static char folder[64], path[96];

static bool load(const char *text, files_config *c, char *error, size_t cap)
{
	FILE *f = fopen(path, "w");

	files_config_default(c);
	if (!f)
		return false;
	fputs(text, f);
	fclose(f);
	return files_config_load(c, error, cap);
}

static void test_key_names(void)
{
	CHECK(files_config_key("Ctrl+Q") == 17);
	CHECK(files_config_key("ctrl+q") == 17);
	CHECK(files_config_key("F1") == KEY_F(1));
	CHECK(files_config_key("F24") == KEY_F(24));
	CHECK(files_config_key("PageDown") == KEY_NPAGE);
	CHECK(files_config_key("Enter") == '\n');
	CHECK(files_config_key("?") == '?');
	CHECK(files_config_key("F25") == -1);
	CHECK(files_config_key("Hyper+X") == -1);
	CHECK(files_config_key("") == -1);
}

static void test_defaults(void)
{
	files_config c;

	files_config_default(&c);
	CHECK(files_config_action(&c, 'q') == FILES_ACT_QUIT);
	CHECK(files_config_action(&c, 17) == FILES_ACT_QUIT);
	CHECK(files_config_action(&c, KEY_DOWN) == FILES_ACT_DOWN);
	CHECK(files_config_action(&c, '\r') == FILES_ACT_OPEN);
	CHECK(files_config_action(&c, KEY_ENTER) == FILES_ACT_OPEN);
	CHECK(files_config_action(&c, '\t') == FILES_ACT_SWITCH_PANEL);
	CHECK(files_config_action(&c, 4) == FILES_ACT_SCROLL_DOWN);
	CHECK(files_config_action(&c, 21) == FILES_ACT_SCROLL_UP);
	CHECK(files_config_action(&c, 'x') == FILES_ACT_COUNT);
	CHECK(strcmp(c.bindings[FILES_ACT_QUIT].label, "q / Ctrl+Q") == 0);
	CHECK(c.foreground == -1 && c.background == -1);
	CHECK(c.graphics == FILES_GRAPHICS_AUTO);
}

static void test_missing_file(void)
{
	files_config c;
	char error[256] = "";

	unlink(path);
	CHECK(files_config_load(&c, error, sizeof(error)));
	CHECK(c.path[0] == '\0');
	CHECK(files_config_action(&c, 'q') == FILES_ACT_QUIT);
}

static void test_overrides(void)
{
	files_config c;
	char error[256] = "";

	CHECK(load("[keybindings]\nquit = \"x\"\nfirst = []\n"
		   "[theme]\nbar = 17\naccent = \"#ff0000\"\n"
		   "background = \"bright_blue\"\nforeground = \"default\"\n",
		   &c, error, sizeof(error)));
	CHECK(strcmp(c.path, path) == 0);
	CHECK(files_config_action(&c, 'x') == FILES_ACT_QUIT);
	CHECK(files_config_action(&c, 'q') == FILES_ACT_COUNT);
	CHECK(files_config_action(&c, KEY_HOME) == FILES_ACT_COUNT);
	CHECK(strcmp(c.bindings[FILES_ACT_FIRST].label, "Disabled") == 0);
	CHECK(files_config_action(&c, KEY_UP) == FILES_ACT_UP);
	CHECK(c.palette.bar == 17);
	CHECK(c.palette.accent == 196);
	CHECK(c.background == 12);
	CHECK(c.foreground == -1);
}

static void test_errors(void)
{
	static const struct {
		const char *text, *message;
	} cases[] = {
	    {"[keybindings]\nfly = \"f\"\n", "fly: unknown action"},
	    {"[keybindings]\nquit = []\n", "quit: must have a shortcut"},
	    {"[keybindings]\nquit = \"Hyper+X\"\n", "quit: invalid shortcut"},
	    {"[keybindings]\nup = \"q\"\n",
	     "keybindings: conflict between up and quit"},
	    {"[keybindings]\nup = 1\n", "expected a shortcut string or array"},
	    {"[theme]\nbar = 256\n", "bar: expected -1..255"},
	    {"[theme]\nbar = \"#12345\"\n", "bar: expected -1..255"},
	    {"[theme]\nglow = 1\n", "glow: unknown theme color"},
	    {"[colours]\n", "colours: unknown configuration table"},
	    {"[keybindings\n", path},
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		files_config c;
		char error[512] = "";
		bool ok = load(cases[i].text, &c, error, sizeof(error));
		CHECK(!ok);
		CHECK(strstr(error, cases[i].message) != NULL);
		if (ok || !strstr(error, cases[i].message))
			fprintf(stderr, "  case %zu: %s\n", i, error);
		CHECK(c.path[0] != '\0');
	}
}

static void test_help_binding(void)
{
	files_config c;
	char error[256] = "";

	files_config_default(&c);
	CHECK(files_config_action(&c, KEY_F(1)) == FILES_ACT_HELP);
	CHECK(files_config_action(&c, '?') == FILES_ACT_HELP);
	CHECK(load("[keybindings]\nhelp = []\n", &c, error, sizeof(error)));
	CHECK(files_config_action(&c, KEY_F(1)) == FILES_ACT_COUNT);
	CHECK(strcmp(c.bindings[FILES_ACT_HELP].label, "Disabled") == 0);
}

static void test_syntax_colors(void)
{
	files_config c;
	char error[256] = "";

	files_config_default(&c);
	CHECK(c.syntax[FILES_SYNTAX_COMMENT] == c.palette.soft);
	CHECK(c.syntax[FILES_SYNTAX_KEYWORD] == c.palette.info);
	CHECK(c.syntax[FILES_SYNTAX_PREPROCESSOR] == c.palette.cyan);
	/* They follow the theme unless set. */
	CHECK(load("[theme]\nsoft = 22\ninfo = 33\n[syntax]\nkeyword = "
		   "\"#ff0000\"\nstring = \"bright_green\"\n",
		   &c, error, sizeof(error)));
	CHECK(c.syntax[FILES_SYNTAX_COMMENT] == 22);
	CHECK(c.syntax[FILES_SYNTAX_KEYWORD] == 196);
	CHECK(c.syntax[FILES_SYNTAX_STRING] == 10);
	CHECK(c.syntax[FILES_SYNTAX_NUMBER] == c.palette.green);
	CHECK(!load("[syntax]\nplain = 1\n", &c, error, sizeof(error)));
	CHECK(strstr(error, "plain: unknown syntax color") != NULL);
	CHECK(!load("[syntax]\nnumber = 300\n", &c, error, sizeof(error)));
	CHECK(strstr(error, "number: expected -1..255") != NULL);
	CHECK(!load("syntax = 1\n", &c, error, sizeof(error)));
}

static void test_graphics(void)
{
	static const char *const names[] = {"auto", "kitty", "sixel", "none"};
	files_config c;
	char text[64], error[256] = "";

	for (int g = 0; g < FILES_GRAPHICS_COUNT; g++) {
		snprintf(text, sizeof(text), "[preview]\ngraphics = \"%s\"\n",
			 names[g]);
		CHECK(load(text, &c, error, sizeof(error)));
		CHECK(c.graphics == (files_graphics)g);
		CHECK(strcmp(files_config_graphics_name(c.graphics),
			     names[g]) == 0);
	}
	CHECK(!load("[preview]\ngraphics = \"iterm\"\n", &c, error,
		    sizeof(error)));
	CHECK(strstr(error, "graphics: expected \"auto\"") != NULL);
	CHECK(!load("[preview]\ngraphics = 1\n", &c, error, sizeof(error)));
	CHECK(!load("[preview]\nzoom = 2\n", &c, error, sizeof(error)));
	CHECK(strstr(error, "zoom: unknown preview setting") != NULL);
	CHECK(!load("preview = 1\n", &c, error, sizeof(error)));

	/* auto keeps the variable the user set; the others replace it. */
	setenv("CTUI_IMAGE_PROTOCOL", "kitty", 1);
	files_config_default(&c);
	files_config_apply_graphics(&c);
	CHECK(strcmp(getenv("CTUI_IMAGE_PROTOCOL"), "kitty") == 0);
	c.graphics = FILES_GRAPHICS_SIXEL;
	files_config_apply_graphics(&c);
	CHECK(strcmp(getenv("CTUI_IMAGE_PROTOCOL"), "sixel") == 0);
	c.graphics = FILES_GRAPHICS_NONE;
	files_config_apply_graphics(&c);
	CHECK(strcmp(getenv("CTUI_IMAGE_PROTOCOL"), "none") == 0);
	unsetenv("CTUI_IMAGE_PROTOCOL");
}

static void test_dump_is_valid(void)
{
	files_config c, defaults;
	char error[512] = "";
	FILE *f = fopen(path, "w");

	CHECK(f != NULL);
	if (!f)
		return;
	files_config_dump(f);
	fclose(f);
	CHECK(files_config_load(&c, error, sizeof(error)));
	files_config_default(&defaults);
	CHECK(memcmp(c.bindings, defaults.bindings, sizeof(c.bindings)) == 0);
	CHECK(memcmp(&c.palette, &defaults.palette, sizeof(c.palette)) == 0);
	CHECK(c.graphics == defaults.graphics);
	CHECK(memcmp(c.syntax, defaults.syntax, sizeof(c.syntax)) == 0);
}

int main(void)
{
	if (!mkdtemp(home))
		return 1;
	snprintf(folder, sizeof(folder), "%s/files", home);
	snprintf(path, sizeof(path), "%s/config.toml", folder);
	mkdir(folder, 0700);
	setenv("XDG_CONFIG_HOME", home, 1);
	test_key_names();
	test_defaults();
	test_missing_file();
	test_overrides();
	test_errors();
	test_help_binding();
	test_syntax_colors();
	test_graphics();
	test_dump_is_valid();
	unlink(path);
	rmdir(folder);
	rmdir(home);
	return check_report();
}
