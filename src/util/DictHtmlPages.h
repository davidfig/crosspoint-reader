#pragma once

#include <Epub/Page.h>

#include <memory>
#include <string>
#include <vector>

class GfxRenderer;

// Lays out an HTML fragment (a StarDict definition, a book description, a
// footnote) through the EPUB chapter parser, yielding the same styled,
// paginated Pages the reader renders. Returns false when the fragment cannot be
// normalized into parseable XHTML, or on low memory; callers fall back (to
// plain text, or for a footnote to jumping to it). Its heap floors apply to
// every caller.
bool buildDictionaryHtmlPages(GfxRenderer& renderer, const std::string& definition, uint16_t viewportWidth,
                              uint16_t viewportHeight, std::vector<std::unique_ptr<Page>>& pagesOut);
