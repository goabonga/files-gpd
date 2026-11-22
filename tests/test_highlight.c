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

/* The definitions of files, from $FILES_DATADIR (set by make test). */
static void test_yaml(void)
{
	static const char yaml[] = "name: ci\n";
	files_highlighter *h =
	    files_highlighter_new(".github/ci.yml", yaml, sizeof(yaml) - 1);
	pieces p;

	CHECK(h != NULL);
	if (!h)
		return;
	CHECK(strcmp(files_highlighter_language(h), "yaml") == 0);
	CHECK(is(line(h, "---", &p), "5:---"));
	CHECK(is(line(h, "runs-on: ubuntu-24.04 # pinned", &p),
		 "3:runs-on|0:: ubuntu-24.04 |1:# pinned"));
	CHECK(is(line(h, "  - name: \"a: b\"", &p),
		 "0:  - |3:name|0:: |2:\"a: b\""));
	CHECK(is(line(h, "on: [true, 3, ~]", &p),
		 "3:on|0:: [|4:true|0:, |4:3|0:, |4:~|0:]"));
	CHECK(is(line(h, "base: &base", &p), "3:base|0:: |5:&base"));
	CHECK(is(line(h, "url: a#b", &p), "3:url|0:: a#b"));
	files_highlighter_free(h);
	h = files_highlighter_new("/src/.clang-format", "", 0);
	CHECK(h && strcmp(files_highlighter_language(h), "yaml") == 0);
	files_highlighter_free(h);
}

static void test_toml(void)
{
	files_highlighter *h = files_highlighter_new("Cargo.toml", "", 0);
	pieces p;

	CHECK(h != NULL);
	if (!h)
		return;
	CHECK(strcmp(files_highlighter_language(h), "toml") == 0);
	CHECK(is(line(h, "[[bin]]", &p), "5:[[bin]]"));
	CHECK(is(line(h, "name = \"files\" # the name", &p),
		 "3:name|0: = |2:\"files\"|0: |1:# the name"));
	CHECK(is(line(h, "up = [\"Up\", \"k\"]", &p),
		 "3:up|0: = [|2:\"Up\"|0:, |2:\"k\"|0:]"));
	CHECK(is(line(h, "on = true", &p), "3:on|0: = |4:true"));
	CHECK(is(line(h, "bar = -1", &p), "3:bar|0: = |4:-1"));
	CHECK(is(line(h, "when = 1979-05-27T07:32:00Z", &p),
		 "3:when|0: = |4:1979-05-27T07:32:00Z"));
	/* A multi-line string carries over. */
	CHECK(is(line(h, "text = \"\"\"first", &p),
		 "3:text|0: = |2:\"\"\"first"));
	CHECK(is(line(h, "# still text\"\"\"", &p), "2:# still text\"\"\""));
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
	test_yaml();
	test_toml();
	test_unknown();
	return check_report();
}
