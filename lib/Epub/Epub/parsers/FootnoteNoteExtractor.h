#pragma once

#include <expat.h>

#include <cstddef>
#include <cstdint>
#include <string>

// Streams one XHTML file and copies out the note whose id matches an anchor,
// as a small XHTML fragment for buildDictionaryHtmlPages(). Feed the file in
// chunks; feed() returns false once the result is decided, so the caller can
// stop reading early. Anything that does not look like a note (a heading, a
// section, an anchor inside running text, an empty or oversized element) is
// reported so the caller can jump to the anchor instead.
class FootnoteNoteExtractor {
 public:
  enum class Status : uint8_t { Searching, Found, NotFound, NotANote, TooLong, Error };

  // Longest fragment kept. A note past this is more likely a chapter section.
  static constexpr size_t MAX_NOTE_BYTES = 4096;

  explicit FootnoteNoteExtractor(const char* anchorId);
  ~FootnoteNoteExtractor();
  FootnoteNoteExtractor(const FootnoteNoteExtractor&) = delete;
  FootnoteNoteExtractor& operator=(const FootnoteNoteExtractor&) = delete;

  bool feed(const char* data, size_t len);
  // Ends the stream; returns the final status.
  Status finish();
  Status status() const { return state; }
  // The note fragment, valid when status() is Found.
  std::string& html() { return out; }

 private:
  enum class Kind : uint8_t { Inline, Block, Container, Heading, Skip };
  static constexpr int MAX_DEPTH = 64;
  static constexpr size_t MAX_LINK_TEXT = 32;

  static void XMLCALL onStart(void* user, const XML_Char* name, const XML_Char** atts);
  static void XMLCALL onEnd(void* user, const XML_Char* name);
  static void XMLCALL onText(void* user, const XML_Char* s, int len);
  static void XMLCALL onDefault(void* user, const XML_Char* s, int len);

  void start(const char* name, const char** atts);
  void end();
  void text(const char* s, size_t len);
  bool matchesAnchor(const char* name, const char** atts) const;
  void beginCapture(int targetDepth);
  void emitStart(const char* name);
  void appendEscaped(const char* s, size_t len);
  void endLink();
  void decide(Status result);

  XML_Parser parser = nullptr;
  std::string anchor;
  std::string out;
  Status state = Status::Searching;

  int depth = 0;
  Kind kinds[MAX_DEPTH + 1] = {};
  // Tag emitted for the element open at each depth, or nullptr.
  const char* emitted[MAX_DEPTH + 1] = {};
  // Visible text bytes seen in the file when each element opened; an inline
  // anchor marks a note only when its block has no text before it.
  uint32_t textBefore[MAX_DEPTH + 1] = {};
  uint32_t textSeen = 0;

  int captureDepth = -1;    // capture ends when this depth closes
  int siblingDepth = -1;    // an empty anchor in a container: capture its next sibling block
  int skipDepth = -1;       // inside an element whose content is dropped
  int linkDepth = -1;       // inside an internal link whose text is held back
  size_t pendingClose = 0;  // bytes the open emitted tags will need to close
  bool hasText = false;     // the note has visible text so far
  std::string linkText;
};
