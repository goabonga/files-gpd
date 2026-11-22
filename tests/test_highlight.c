/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "check.h"
#include "highlight.h"

#include <stdbool.h>
#include <string.h>

/* The pieces of one line, as "kind:text" joined by "|". */
typedef struct pieces {
	char text[512];
	size_t used;
} pieces;

static void collect(void *context, files_syntax kind, const char *text,
		    size_t length)
{
	pieces *p = context;
	int n =
	    snprintf(p->text + p->used, sizeof(p->text) - p->used, "%s%d:%.*s",
		     p->used ? "|" : "", (int)kind, (int)length, text);

	if (n > 0 && p->used + (size_t)n < sizeof(p->text))
		p->used += (size_t)n;
}

static const char *line(files_highlighter *h, const char *text, pieces *p)
{
	memset(p, 0, sizeof(*p));
	files_highlighter_line(h, text, collect, p);
	return p->text;
}

static bool is(const char *got, const char *expected)
{
	if (strcmp(got, expected) == 0)
		return true;
	fprintf(stderr, "  expected \"%s\", got \"%s\"\n", expected, got);
	return false;
}

static void test_c(void)
{
	static const char code[] = "int main(void) { return 42; }\n";
	files_highlighter *h =
	    files_highlighter_new("/src/main.c", code, sizeof(code) - 1);
	pieces p;

	CHECK(h != NULL);
	if (!h)
		return;
	CHECK(strcmp(files_highlighter_language(h), "c") == 0);
	CHECK(is(line(h, "#include <stdio.h>", &p),
		 "5:#include|0: |2:<stdio.h>"));
	CHECK(is(line(h, "int x = 42; // answer", &p),
		 "3:int|0: x = |4:42|0:; |1:// answer"));
	CHECK(is(line(h, "char *s = \"hi\";", &p),
		 "3:char|0: *s = |2:\"hi\"|0:;"));
	/* A comment carries over to the next lines. */
	CHECK(is(line(h, "/* start", &p), "1:/* start"));
	CHECK(is(line(h, "   still */ return", &p),
		 "1:   still */|0: |3:return"));
	CHECK(is(line(h, "", &p), ""));
	files_highlighter_free(h);
}

static void test_first_line(void)
{
	static const char script[] = "#!/bin/sh\necho hi\n";
	static const char python[] = "#!/usr/bin/env python3\nprint(1)\n";
	files_highlighter *h =
	    files_highlighter_new("run", script, sizeof(script) - 1);

	CHECK(h && strcmp(files_highlighter_language(h), "sh") == 0);
	files_highlighter_free(h);
	h = files_highlighter_new("tool", python, sizeof(python) - 1);
	CHECK(h && strcmp(files_highlighter_language(h), "python") == 0);
	files_highlighter_free(h);
	/* A name without extension can be the language. */
	h = files_highlighter_new("src/Makefile", "all:\n", 5);
	CHECK(h && strcmp(files_highlighter_language(h), "makefile") == 0);
	files_highlighter_free(h);
}

static void test_unknown(void)
{
	static const char text[] = "just some words\n";

	CHECK(files_highlighter_new("notes", text, sizeof(text) - 1) == NULL);
	CHECK(files_highlighter_new("data.unknownext", text,
				    sizeof(text) - 1) == NULL);
	CHECK(files_highlighter_new("empty", "", 0) == NULL);
}

int main(void)
{
	test_c();
	test_first_line();
	test_unknown();
	return check_report();
}
