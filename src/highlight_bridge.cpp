/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */
#include "highlight.h"
#include <cstdlib>
#include <cstring>
#include <memory>
#include <srchilite/formatter.h>
#include <srchilite/formattermanager.h>
#include <srchilite/instances.h>
#include <srchilite/langdefmanager.h>
#include <srchilite/langmap.h>
#include <srchilite/languageinfer.h>
#include <srchilite/settings.h>
#include <srchilite/sourcehighlighter.h>
#include <sstream>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

struct files_highlighter {
	std::string language;
	srchilite::HighlightStatePtr state;
	std::unique_ptr<srchilite::FormatterManager> formatters;
	std::unique_ptr<srchilite::SourceHighlighter> highlighter;
	std::vector<std::pair<files_syntax, std::string>> pieces;
};

namespace
{
/* Hands each element source-highlight finds to the callback of the line. */
class collector : public srchilite::Formatter
{
	files_highlighter *owner;
	files_syntax kind;

      public:
	collector(files_highlighter *owner, files_syntax kind)
	    : owner(owner), kind(kind)
	{
	}
	void format(const std::string &text,
		    const srchilite::FormatterParams * /*params*/) override
	{
		if (text.empty())
			return;
		if (!owner->pieces.empty() &&
		    owner->pieces.back().first == kind)
			owner->pieces.back().second += text;
		else
			owner->pieces.emplace_back(kind, text);
	}
};

/* The elements of the language definitions, by the colour they take. */
const struct {
	const char *element;
	files_syntax kind;
} elements[] = {
    {"comment", FILES_SYNTAX_COMMENT},	{"todo", FILES_SYNTAX_COMMENT},
    {"url", FILES_SYNTAX_COMMENT},	{"string", FILES_SYNTAX_STRING},
    {"regexp", FILES_SYNTAX_STRING},	{"specialchar", FILES_SYNTAX_STRING},
    {"keyword", FILES_SYNTAX_KEYWORD},	{"type", FILES_SYNTAX_KEYWORD},
    {"usertype", FILES_SYNTAX_KEYWORD}, {"classname", FILES_SYNTAX_KEYWORD},
    {"number", FILES_SYNTAX_NUMBER},	{"preproc", FILES_SYNTAX_PREPROCESSOR},
};

/* The folder of the definitions files adds to those of source-highlight:
 * $FILES_DATADIR, else share/files beside the folder of the program once
 * installed, else data in the source tree (build/files); "" without one. */
std::string own_folder()
{
	const char *forced = std::getenv("FILES_DATADIR");
	char exe[4096];
	ssize_t n;

	if (forced && *forced)
		return forced;
	n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	if (n <= 0)
		return "";
	exe[n] = '\0';
	std::string bin(exe);
	bin.erase(bin.rfind('/'));
	for (const char *relative : {"/../share/files", "/../data"}) {
		std::string folder = bin + relative;
		if (access((folder + "/lang.map").c_str(), R_OK) == 0)
			return folder;
	}
	return "";
}

/* The definitions of files, nullptr without them. */
srchilite::LangMap *own_map(std::string &folder)
{
	static std::string found = own_folder();
	static std::unique_ptr<srchilite::LangMap> map;

	folder = found;
	if (!map && !found.empty()) {
		try {
			map.reset(new srchilite::LangMap(found, "lang.map"));
			map->open();
		} catch (...) {
			map.reset();
			found.clear();
		}
	}
	return map.get();
}

/* The definition of a language by the name of a file: its extension, else
 * the name itself (Makefile, ChangeLog). */
std::string by_name(srchilite::LangMap *map, std::string name)
{
	std::string file = map->getMappedFileNameFromFileName(name);

	if (file.empty()) {
		for (auto &c : name)
			if (c >= 'A' && c <= 'Z')
				c = static_cast<char>(c - 'A' + 'a');
		file = map->getMappedFileName(name);
	}
	return file;
}

/* The definition file for path and the folder that holds it; empty when
 * there is none. */
std::string language_file(const char *path, const char *data, size_t size,
			  std::string &folder)
{
	srchilite::LangMap *map = srchilite::Instances::getLangMap();
	srchilite::LangMap *own = own_map(folder);
	const char *slash = std::strrchr(path, '/');
	std::string name(slash ? slash + 1 : path);
	std::string file = own ? by_name(own, name) : "";

	if (!file.empty())
		return file;
	folder = srchilite::Settings::retrieveDataDir();
	file = by_name(map, name);
	if (file.empty()) {
		std::istringstream start(std::string(data, size));
		srchilite::LanguageInfer infer;
		std::string language = infer.infer(start);
		if (!language.empty())
			file = map->getMappedFileName(language);
		/* #!/usr/bin/env python3: the language without its version. */
		size_t end = language.find_last_not_of("0123456789.");
		if (file.empty() && end != std::string::npos &&
		    end + 1 < language.size())
			file =
			    map->getMappedFileName(language.substr(0, end + 1));
	}
	return file;
}
} // namespace

extern "C" files_highlighter *
files_highlighter_new(const char *path, const char *data, size_t size)
{
	try {
		std::string folder;
		std::string file = language_file(path, data, size, folder);
		if (file.empty())
			return nullptr;
		std::unique_ptr<files_highlighter> h(new files_highlighter);
		h->language = file.substr(0, file.rfind(".lang"));
		h->state = srchilite::Instances::getLangDefManager()
			       ->getHighlightState(folder, file);
		srchilite::FormatterPtr plain(
		    new collector(h.get(), FILES_SYNTAX_PLAIN));
		h->formatters.reset(new srchilite::FormatterManager(plain));
		for (const auto &e : elements)
			h->formatters->addFormatter(
			    e.element, srchilite::FormatterPtr(
					   new collector(h.get(), e.kind)));
		h->highlighter.reset(
		    new srchilite::SourceHighlighter(h->state));
		h->highlighter->setFormatterManager(h->formatters.get());
		h->highlighter->setOptimize(true);
		return h.release();
	} catch (...) {
		return nullptr;
	}
}

extern "C" const char *
files_highlighter_language(const files_highlighter *highlighter)
{
	return highlighter->language.c_str();
}

extern "C" void files_highlighter_line(files_highlighter *highlighter,
				       const char *line,
				       files_highlight_token token,
				       void *context)
{
	highlighter->pieces.clear();
	try {
		highlighter->highlighter->highlightParagraph(line);
	} catch (...) {
		/* A rule that fails leaves the line plain. */
		highlighter->pieces.clear();
		highlighter->highlighter->clearStateStack();
		token(context, FILES_SYNTAX_PLAIN, line, std::strlen(line));
		return;
	}
	for (const auto &piece : highlighter->pieces)
		token(context, piece.first, piece.second.data(),
		      piece.second.size());
	highlighter->pieces.clear();
}

extern "C" void files_highlighter_free(files_highlighter *highlighter)
{
	delete highlighter;
}
