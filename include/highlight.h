/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef FILES_HIGHLIGHT_H
#define FILES_HIGHLIGHT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What a piece of source code is, as editor colours it. */
typedef enum files_syntax {
	FILES_SYNTAX_PLAIN,
	FILES_SYNTAX_COMMENT,
	FILES_SYNTAX_STRING,
	FILES_SYNTAX_KEYWORD,
	FILES_SYNTAX_NUMBER,
	FILES_SYNTAX_PREPROCESSOR,
	FILES_SYNTAX_COUNT
} files_syntax;

typedef struct files_highlighter files_highlighter;

/* Receives the pieces of a line in order; together they are the line. */
typedef void (*files_highlight_token)(void *context, files_syntax kind,
				      const char *text, size_t length);

/*
 * A highlighter for the language of path, found by GNU source-highlight
 * from the name of the file, else from its first line (data, size bytes:
 * a #! line, an Emacs or Vim mode line, an XML declaration...). NULL when
 * the language is unknown or its definition cannot be loaded.
 */
files_highlighter *files_highlighter_new(const char *path, const char *data,
					 size_t size);

/* The name of the language definition, "c" or "python" for instance. */
const char *files_highlighter_language(const files_highlighter *highlighter);

/* Highlights the next line (without its newline): comments and strings
 * spanning several lines carry over from one call to the next. */
void files_highlighter_line(files_highlighter *highlighter, const char *line,
			    files_highlight_token token, void *context);

void files_highlighter_free(files_highlighter *highlighter);

#ifdef __cplusplus
}
#endif

#endif /* FILES_HIGHLIGHT_H */
