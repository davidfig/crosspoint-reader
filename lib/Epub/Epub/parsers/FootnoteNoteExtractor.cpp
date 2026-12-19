#include "FootnoteNoteExtractor.h"

#include <XmlParserUtils.h>

#include <cctype>
#include <cstring>
#include <iterator>

#include "Epub/htmlEntities.h"

namespace {

bool nameIn(const char* name, const char* const* list, const size_t count) {
  for (size_t i = 0; i < count; ++i) {
    if (strcmp(name, list[i]) == 0) return true;
  }
  return false;
}

const char* attribute(const char** atts, const char* key) {
  for (size_t i = 0; atts && atts[i]; i += 2) {
    if (strcmp(atts[i], key) == 0) return atts[i + 1];
  }
  return nullptr;
}

// True when the space-separated attribute value holds one of the tokens.
bool attributeHasToken(const char** atts, const char* key, const char* const* tokens, const size_t count) {
  const char* value = attribute(atts, key);
  while (value && *value) {
    while (*value && std::isspace(static_cast<unsigned char>(*value))) ++value;
    const char* end = value;
    while (*end && !std::isspace(static_cast<unsigned char>(*end))) ++end;
    for (size_t i = 0; i < count; ++i) {
      if (strlen(tokens[i]) == static_cast<size_t>(end - value) && strncmp(value, tokens[i], end - value) == 0) {
        return true;
      }
    }
    value = end;
  }
  return false;
}

// Tags kept in the fragment. Returning the table's own pointer keeps the
// emitted-tag stack free of copies.
const char* keptTag(const char* name) {
  static const char* const KEPT[] = {"p",  "div", "br",  "em",    "i",          "b",  "strong",
                                     "u",  "sup", "sub", "small", "blockquote", "ul", "ol",
                                     "li", "dl",  "dt",  "dd",    "cite",       "q",  "code"};
  for (const char* tag : KEPT) {
    if (strcmp(name, tag) == 0) return tag;
  }
  return nullptr;
}

bool isInternalHref(const char* href) { return href && href[0] != '\0' && strchr(href, ':') == nullptr; }

// Decodes one UTF-8 code point; malformed bytes read as U+FFFD.
uint32_t nextCodepoint(const std::string& s, size_t& i) {
  const auto byte = [&s](const size_t at) { return static_cast<uint8_t>(s[at]); };
  const uint8_t lead = byte(i);
  int extra = 0;
  uint32_t cp = lead;
  if (lead >= 0xF0) {
    extra = 3;
    cp = lead & 0x07;
  } else if (lead >= 0xE0) {
    extra = 2;
    cp = lead & 0x0F;
  } else if (lead >= 0xC0) {
    extra = 1;
    cp = lead & 0x1F;
  } else if (lead >= 0x80) {
    ++i;
    return 0xFFFD;
  }
  ++i;
  for (; extra > 0; --extra, ++i) {
    if (i >= s.size() || (byte(i) & 0xC0) != 0x80) return 0xFFFD;
    cp = (cp << 6) | (byte(i) & 0x3F);
  }
  return cp;
}

bool isAsciiMark(const uint32_t cp) { return cp < 0x80 && (std::ispunct(cp) || std::isspace(cp)); }

// A note's own number before its text: "12", "[3]", "12a", "iv.", "*", "†".
// Letters count only as roman numerals or one suffix after digits, so a
// leading word such as "See" or "Smith" stays.
bool isNoteNumber(const std::string& s) {
  if (s.empty() || s.size() > 16) return false;
  int digits = 0;
  int letters = 0;
  int otherLetters = 0;
  for (size_t i = 0; i < s.size();) {
    const uint32_t cp = nextCodepoint(s, i);
    if (cp < 0x80 && std::isdigit(cp)) {
      ++digits;
      continue;
    }
    if (cp < 0x80 && std::isalpha(cp)) {
      ++letters;
      if (!strchr("ivxlcdmIVXLCDM", static_cast<char>(cp))) ++otherLetters;
      continue;
    }
    const bool symbol = cp == 0x2020 || cp == 0x2021 || cp == 0xA7 || cp == 0xB6 || cp == 0xB9 || cp == 0xB2 ||
                        cp == 0xB3 || (cp >= 0x2070 && cp <= 0x2079);
    if (!isAsciiMark(cp) && !symbol) return false;
  }
  if (digits > 0) return letters <= 1;
  return otherLetters == 0 && letters <= 4;
}

// A return link after the note's text: "↩", "↑", "^".
bool isReturnMark(const std::string& s) {
  if (s.empty()) return false;
  for (size_t i = 0; i < s.size();) {
    const uint32_t cp = nextCodepoint(s, i);
    // U+FE0E/U+FE0F pick text or emoji style for the arrow before them.
    const bool arrow = (cp >= 0x2190 && cp <= 0x21FF) || cp == 0x2934 || cp == 0x2935 || cp == 0xFE0E || cp == 0xFE0F;
    if (!isAsciiMark(cp) && !arrow) return false;
  }
  return true;
}

size_t visibleBytes(const char* s, const size_t len) {
  size_t count = 0;
  for (size_t i = 0; i < len; ++i) {
    if (!std::isspace(static_cast<unsigned char>(s[i]))) ++count;
  }
  return count;
}

}  // namespace

FootnoteNoteExtractor::FootnoteNoteExtractor(const char* anchorId) : anchor(anchorId ? anchorId : "") {
  parser = XML_ParserCreate(nullptr);
  if (!parser || anchor.empty()) {
    state = Status::Error;
    return;
  }
  XML_SetUserData(parser, this);
  XML_SetElementHandler(parser, onStart, onEnd);
  XML_SetCharacterDataHandler(parser, onText);
  // Expat leaves HTML entities such as &nbsp; to the default handler.
  XML_SetDefaultHandlerExpand(parser, onDefault);
}

FootnoteNoteExtractor::~FootnoteNoteExtractor() { destroyXmlParser(parser); }

bool FootnoteNoteExtractor::feed(const char* data, const size_t len) {
  if (state != Status::Searching) return false;
  if (XML_Parse(parser, data, static_cast<int>(len), XML_FALSE) == XML_STATUS_ERROR && state == Status::Searching) {
    state = Status::Error;
  }
  return state == Status::Searching;
}

FootnoteNoteExtractor::Status FootnoteNoteExtractor::finish() {
  if (state != Status::Searching) return state;
  if (XML_Parse(parser, "", 0, XML_TRUE) == XML_STATUS_ERROR && state == Status::Searching) {
    state = Status::Error;
  } else if (state == Status::Searching) {
    state = Status::NotFound;
  }
  return state;
}

void FootnoteNoteExtractor::decide(const Status result) {
  state = result;
  XML_StopParser(parser, XML_FALSE);
}

void XMLCALL FootnoteNoteExtractor::onStart(void* user, const XML_Char* name, const XML_Char** atts) {
  static_cast<FootnoteNoteExtractor*>(user)->start(xmlLocalName(name), atts);
}

void XMLCALL FootnoteNoteExtractor::onEnd(void* user, const XML_Char*) {
  static_cast<FootnoteNoteExtractor*>(user)->end();
}

void XMLCALL FootnoteNoteExtractor::onText(void* user, const XML_Char* s, const int len) {
  static_cast<FootnoteNoteExtractor*>(user)->text(s, static_cast<size_t>(len));
}

void XMLCALL FootnoteNoteExtractor::onDefault(void* user, const XML_Char* s, const int len) {
  if (len < 3 || s[0] != '&' || s[len - 1] != ';') return;
  const char* utf8 = lookupHtmlEntity(s, static_cast<size_t>(len));
  if (utf8) static_cast<FootnoteNoteExtractor*>(user)->text(utf8, strlen(utf8));
}

bool FootnoteNoteExtractor::matchesAnchor(const char* name, const char** atts) const {
  const char* id = attribute(atts, "id");
  if (id && anchor == id) return true;
  const char* legacyName = strcmp(name, "a") == 0 ? attribute(atts, "name") : nullptr;
  return legacyName && anchor == legacyName;
}

void FootnoteNoteExtractor::beginCapture(const int targetDepth) {
  captureDepth = targetDepth;
  siblingDepth = -1;
  out.reserve(512);  // most notes fit; one allocation instead of several small regrowths
}

void FootnoteNoteExtractor::start(const char* name, const char** atts) {
  if (state != Status::Searching) return;
  ++depth;
  if (depth > MAX_DEPTH) {
    if (captureDepth >= 0 && skipDepth < 0) skipDepth = depth;
    return;
  }

  static const char* const INLINE[] = {"a", "span", "sup", "sub",  "em",   "i",    "b", "strong", "small",
                                       "u", "cite", "q",   "code", "abbr", "mark", "s", "font",   "br"};
  static const char* const CONTAINER[] = {"html", "body", "section", "article", "main", "nav", "header", "footer"};
  static const char* const HEADING[] = {"h1", "h2", "h3", "h4", "h5", "h6"};
  static const char* const SKIP[] = {"head", "title", "img", "image", "svg", "script", "style", "math", "object"};
  // Singular types mark one note; plural ones ("footnotes") mark the list of them.
  static const char* const NOTE_TYPES[] = {"footnote", "endnote", "note", "rearnote", "doc-footnote", "doc-endnote"};

  Kind kind = Kind::Block;
  if (nameIn(name, INLINE, std::size(INLINE))) {
    kind = Kind::Inline;
  } else if (nameIn(name, HEADING, std::size(HEADING))) {
    kind = Kind::Heading;
  } else if (nameIn(name, SKIP, std::size(SKIP))) {
    kind = Kind::Skip;
  } else if (nameIn(name, CONTAINER, std::size(CONTAINER))) {
    const bool note = attributeHasToken(atts, "epub:type", NOTE_TYPES, std::size(NOTE_TYPES)) ||
                      attributeHasToken(atts, "role", NOTE_TYPES, std::size(NOTE_TYPES));
    kind = note ? Kind::Block : Kind::Container;
  }
  kinds[depth] = kind;
  emitted[depth] = nullptr;
  textBefore[depth] = textSeen;

  if (captureDepth < 0) {
    if (siblingDepth >= 0) {
      if (depth != siblingDepth) return;
      if (kind == Kind::Block) {
        beginCapture(depth);
      } else {
        decide(Status::NotANote);
      }
      return;
    }
    if (!matchesAnchor(name, atts)) return;
    if (kind == Kind::Block) {
      beginCapture(depth);
      return;
    }
    if (kind != Kind::Inline) {
      decide(Status::NotANote);
      return;
    }
    // An inline anchor marks a note that its nearest block holds.
    int block = depth - 1;
    while (block > 0 && kinds[block] == Kind::Inline) --block;
    if (block <= 0 || kinds[block] == Kind::Container) {
      siblingDepth = block + 1;  // an empty marker before the note's own block
      return;
    }
    // Text before the anchor means it marks a place in running text, not a note.
    if (kinds[block] != Kind::Block || textSeen != textBefore[block]) {
      decide(Status::NotANote);
      return;
    }
    beginCapture(block);
    // The anchor itself is part of the note; fall through to emit it.
  } else if (kind == Kind::Heading || kind == Kind::Container) {
    decide(Status::NotANote);  // the target is a section, not a note
    return;
  }

  if (skipDepth >= 0 || linkDepth >= 0) return;
  if (kind == Kind::Skip) {
    skipDepth = depth;
    return;
  }
  if (strcmp(name, "a") == 0) {
    static const char* const BACKLINK[] = {"backlink", "doc-backlink"};
    if (attributeHasToken(atts, "role", BACKLINK, std::size(BACKLINK)) ||
        attributeHasToken(atts, "epub:type", BACKLINK, std::size(BACKLINK))) {
      skipDepth = depth;
      return;
    }
    if (isInternalHref(attribute(atts, "href"))) {
      linkDepth = depth;
      linkText.clear();
    }
    return;
  }
  emitStart(name);
}

void FootnoteNoteExtractor::emitStart(const char* name) {
  const char* tag = keptTag(name);
  if (!tag) return;
  const bool lineBreak = strcmp(tag, "br") == 0;
  const size_t closeBytes = lineBreak ? 0 : strlen(tag) + 3;
  if (out.size() + pendingClose + strlen(tag) + 3 + closeBytes > MAX_NOTE_BYTES) {
    decide(Status::TooLong);
    return;
  }
  if (lineBreak) {
    out += "<br/>";
  } else {
    out += '<';
    out += tag;
    out += '>';
    emitted[depth] = tag;
    pendingClose += closeBytes;
  }
}

void FootnoteNoteExtractor::end() {
  if (state != Status::Searching) return;
  if (depth <= MAX_DEPTH) {
    if (captureDepth >= 0) {
      if (depth == captureDepth) {
        decide(hasText ? Status::Found : Status::NotANote);
        return;
      }
      if (depth == skipDepth) {
        skipDepth = -1;
      } else if (depth == linkDepth) {
        endLink();
      } else if (skipDepth < 0 && linkDepth < 0 && emitted[depth]) {
        // Already counted in pendingClose when the tag opened.
        out += "</";
        out += emitted[depth];
        out += '>';
        pendingClose -= strlen(emitted[depth]) + 3;
      }
    } else if (siblingDepth >= 0 && depth < siblingDepth) {
      decide(Status::NotANote);  // the container closed before any note block
      return;
    }
  } else if (depth == skipDepth) {
    skipDepth = -1;
  }
  --depth;
}

void FootnoteNoteExtractor::text(const char* s, const size_t len) {
  if (state != Status::Searching) return;
  textSeen += static_cast<uint32_t>(visibleBytes(s, len));
  if (captureDepth < 0 || skipDepth >= 0) return;
  if (linkDepth >= 0) {
    if (linkText.size() + len <= MAX_LINK_TEXT) {
      linkText.append(s, len);
      return;
    }
    // Too long to be a number or return link: keep it as ordinary text.
    appendEscaped(linkText.data(), linkText.size());
    linkText.clear();
    linkDepth = -1;
  }
  appendEscaped(s, len);
}

// Drops the note's own number before its text and a return arrow after it;
// other links keep their text.
void FootnoteNoteExtractor::endLink() {
  linkDepth = -1;
  size_t first = 0;
  size_t last = linkText.size();
  while (first < last && std::isspace(static_cast<unsigned char>(linkText[first]))) ++first;
  while (last > first && std::isspace(static_cast<unsigned char>(linkText[last - 1]))) --last;
  const std::string trimmed = linkText.substr(first, last - first);
  const bool drop = hasText ? isReturnMark(trimmed) : isNoteNumber(trimmed);
  if (!drop) appendEscaped(linkText.data(), linkText.size());
  linkText.clear();
}

void FootnoteNoteExtractor::appendEscaped(const char* s, const size_t len) {
  size_t i = 0;
  if (!hasText) {
    // Space left by a dropped number would indent the note's first line.
    while (i < len && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i == len) return;
    hasText = true;
  }
  for (; i < len; ++i) {
    const char* escaped = nullptr;
    switch (s[i]) {
      case '&':
        escaped = "&amp;";
        break;
      case '<':
        escaped = "&lt;";
        break;
      case '>':
        escaped = "&gt;";
        break;
      default:
        break;
    }
    // Checked before appending so one large text run cannot grow past the cap.
    if (out.size() + pendingClose + (escaped ? 5 : 1) > MAX_NOTE_BYTES) {
      decide(Status::TooLong);
      return;
    }
    if (escaped) {
      out += escaped;
    } else {
      out += s[i];
    }
  }
}
