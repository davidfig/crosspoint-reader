#include <FootnoteNoteExtractor.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>

namespace {

using Status = FootnoteNoteExtractor::Status;

struct Result {
  Status status;
  std::string html;
  size_t bytesFed;
};

Result extract(const std::string& doc, const char* anchor, const size_t chunk) {
  FootnoteNoteExtractor extractor(anchor);
  size_t fed = 0;
  bool more = true;
  while (more && fed < doc.size()) {
    const size_t len = std::min(chunk, doc.size() - fed);
    more = extractor.feed(doc.data() + fed, len);
    fed += len;
  }
  const Status status = extractor.finish();
  return {status, extractor.html(), fed};
}

std::string xhtml(const std::string& body) {
  return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
         "<!DOCTYPE html>\n"
         "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\">"
         "<head><title>Notes</title></head><body>" +
         body + "</body></html>";
}

// Every case runs with several chunk sizes, including one byte, so element and
// entity boundaries fall inside chunks.
constexpr size_t CHUNKS[] = {1, 7, 64, 100000};

void expectNote(const std::string& doc, const char* anchor, const std::string& expected) {
  for (const size_t chunk : CHUNKS) {
    const Result r = extract(doc, anchor, chunk);
    EXPECT_EQ(r.status, Status::Found) << "chunk " << chunk;
    EXPECT_EQ(r.html, expected) << "chunk " << chunk;
  }
}

void expectStatus(const std::string& doc, const char* anchor, const Status expected) {
  for (const size_t chunk : CHUNKS) {
    EXPECT_EQ(extract(doc, anchor, chunk).status, expected) << "chunk " << chunk;
  }
}

}  // namespace

TEST(FootnoteNoteExtractorTest, Epub3AsideDropsBacklink) {
  const std::string doc = xhtml(
      "<p>Body text.</p>"
      "<aside epub:type=\"footnote\" id=\"fn1\"><p><a href=\"ch1.xhtml#ref1\">1.</a> First <em>note</em>.</p></aside>"
      "<aside epub:type=\"footnote\" id=\"fn2\"><p>Second note.</p></aside>");
  expectNote(doc, "fn1", "<p>First <em>note</em>.</p>");
  expectNote(doc, "fn2", "<p>Second note.</p>");
}

TEST(FootnoteNoteExtractorTest, EndnoteListItemDropsTrailingArrow) {
  const std::string doc = xhtml(
      "<ol><li id=\"n1\"><p>See the appendix. <a href=\"ch2.xhtml#r1\" role=\"doc-backlink\">back</a></p></li>"
      "<li id=\"n2\"><p>Plain. <a href=\"ch2.xhtml#r2\">\xE2\x86\xA9</a></p></li></ol>");
  expectNote(doc, "n1", "<p>See the appendix. </p>");
  expectNote(doc, "n2", "<p>Plain. </p>");
}

TEST(FootnoteNoteExtractorTest, CalibreAnchorInsideParagraph) {
  const std::string doc = xhtml(
      "<div class=\"notes\">"
      "<p class=\"fn\"><a id=\"_ftn1\" href=\"chapter_split_001.html#_ftnref1\">[1]</a> Calibre note &amp; more.</p>"
      "<p class=\"fn\"><sup><a id=\"_ftn2\" href=\"chapter_split_001.html#_ftnref2\">2</a></sup> Second.</p>"
      "</div>");
  expectNote(doc, "_ftn1", "Calibre note &amp; more.");
  expectNote(doc, "_ftn2", "Second.");
}

TEST(FootnoteNoteExtractorTest, EmptyMarkerBeforeNoteBlock) {
  const std::string doc = xhtml("<a id=\"m1\"></a><p>Marked note.</p><a id=\"m2\"></a><h2>Next chapter</h2>");
  expectNote(doc, "m1", "Marked note.");
  expectStatus(doc, "m2", Status::NotANote);
}

TEST(FootnoteNoteExtractorTest, LegacyNameAttribute) {
  expectNote(xhtml("<p><a name=\"old1\"></a>Old style note.</p>"), "old1", "Old style note.");
}

TEST(FootnoteNoteExtractorTest, KeepsCrossReferenceText) {
  const std::string doc =
      xhtml("<aside id=\"x\">Compare <a href=\"ch3.xhtml#s2\">the third chapter</a> and <a href=\"#y\">7</a>.</aside>");
  expectNote(doc, "x", "Compare the third chapter and 7.");
}

// Expat skips undefined entities only when the file names an external DTD, as
// EPUB2 XHTML does; the chapter parser has the same limit.
TEST(FootnoteNoteExtractorTest, HtmlEntitiesExpand) {
  const std::string doc =
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
      "<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.1//EN\" \"http://www.w3.org/TR/xhtml11/DTD/xhtml11.dtd\">"
      "<html xmlns=\"http://www.w3.org/1999/xhtml\"><body><div id=\"e\">A&nbsp;B &mdash; C</div></body></html>";
  expectNote(doc, "e",
             "A\xC2\xA0"
             "B \xE2\x80\x94 C");
}

TEST(FootnoteNoteExtractorTest, DropsImagesAndUnknownTags) {
  expectNote(xhtml("<div id=\"d\"><img src=\"a.png\" alt=\"x\"/><table><tr><td>Cell</td></tr></table></div>"), "d",
             "Cell");
}

TEST(FootnoteNoteExtractorTest, SectionMarkedAsNoteIsANote) {
  expectNote(xhtml("<section epub:type=\"endnote\" id=\"s1\"><p>Endnote.</p></section>"), "s1", "<p>Endnote.</p>");
}

TEST(FootnoteNoteExtractorTest, ChapterTargetsAreNotNotes) {
  const std::string doc = xhtml("<section id=\"ch\"><h1 id=\"title\">Chapter</h1><p>Text</p></section>");
  expectStatus(doc, "ch", Status::NotANote);
  expectStatus(doc, "title", Status::NotANote);
  expectStatus(xhtml("<h2><a id=\"in-heading\"></a>Part</h2>"), "in-heading", Status::NotANote);
}

TEST(FootnoteNoteExtractorTest, TargetHoldingAHeadingIsNotANote) {
  expectStatus(xhtml("<div id=\"s\"><h2>Short chapter</h2><p>x</p></div>"), "s", Status::NotANote);
}

TEST(FootnoteNoteExtractorTest, PluralNoteSectionIsAListNotANote) {
  const std::string doc = xhtml(
      "<section epub:type=\"footnotes\" id=\"notes\"><a id=\"m1\"></a><p>Note one.</p><p>Note two.</p></section>");
  expectStatus(doc, "notes", Status::NotANote);
  expectNote(doc, "m1", "Note one.");
}

TEST(FootnoteNoteExtractorTest, AnchorInsideRunningTextIsNotANote) {
  expectStatus(xhtml("<p>Body text <a id=\"idx\"></a>continues here.</p>"), "idx", Status::NotANote);
  expectStatus(xhtml("<p>Body <span>text <a id=\"deep\"></a></span>more.</p>"), "deep", Status::NotANote);
}

TEST(FootnoteNoteExtractorTest, KeepsLeadingCitationLink) {
  expectNote(xhtml("<aside id=\"c\"><a href=\"bib.xhtml#smith\">Smith</a>, 1999, p. 4.</aside>"), "c",
             "Smith, 1999, p. 4.");
}

TEST(FootnoteNoteExtractorTest, KeepsShortNonLatinCrossReference) {
  expectNote(
      xhtml("<aside id=\"j\">\xE5\x8F\x82\xE7\x85\xA7<a href=\"#k\">\xE7\xAC\xAC\xE4\xBA\x8C</a>\xE3\x80\x82</aside>"),
      "j", "\xE5\x8F\x82\xE7\x85\xA7\xE7\xAC\xAC\xE4\xBA\x8C\xE3\x80\x82");
}

TEST(FootnoteNoteExtractorTest, DropsRomanAndSymbolNumbers) {
  expectNote(xhtml("<p id=\"r\"><a href=\"#x\">iv.</a> Roman.</p>"), "r", "Roman.");
  expectNote(xhtml("<p id=\"d\"><a href=\"#x\">\xE2\x80\xA0</a> Dagger.</p>"), "d", "Dagger.");
}

// Each "&amp;" grows back to five bytes when escaped, so one text run can
// expand past the cap; the cap must hold anyway.
TEST(FootnoteNoteExtractorTest, LargeTextRunStopsAtTheCap) {
  std::string body = "<div id=\"amp\">";
  for (int i = 0; i < 1000; ++i) body += "&amp;";
  body += "</div>";
  const std::string doc = xhtml(body);
  for (const size_t chunk : CHUNKS) {
    const Result r = extract(doc, "amp", chunk);
    EXPECT_EQ(r.status, Status::TooLong) << "chunk " << chunk;
    EXPECT_LE(r.html.size(), FootnoteNoteExtractor::MAX_NOTE_BYTES) << "chunk " << chunk;
  }
}

TEST(FootnoteNoteExtractorTest, DropsTextStyleReturnArrow) {
  expectNote(xhtml("<p id=\"t\">Pandoc note. <a href=\"#r\">\xE2\x86\xA9\xEF\xB8\x8E</a></p>"), "t", "Pandoc note. ");
}

TEST(FootnoteNoteExtractorTest, KeepsLeadingWordLinks) {
  expectNote(xhtml("<p id=\"w\"><a href=\"#x\">See</a> chapter 4.</p>"), "w", "See chapter 4.");
  expectNote(xhtml("<p id=\"v\"><a href=\"#x\">Cf.</a> Smith.</p>"), "v", "Cf. Smith.");
  expectNote(xhtml("<p id=\"s\"><a href=\"#x\">12a</a> Suffixed.</p>"), "s", "Suffixed.");
}

TEST(FootnoteNoteExtractorTest, ClosingTagsStayWithinTheCap) {
  std::string body = "<div id=\"nest\">";
  for (int i = 0; i < 40; ++i) body += "<blockquote>";
  body += std::string(4000, 'x');
  for (int i = 0; i < 40; ++i) body += "</blockquote>";
  body += "</div>";
  for (const size_t chunk : CHUNKS) {
    const Result r = extract(xhtml(body), "nest", chunk);
    EXPECT_EQ(r.status, Status::TooLong) << "chunk " << chunk;
    EXPECT_LE(r.html.size(), FootnoteNoteExtractor::MAX_NOTE_BYTES) << "chunk " << chunk;
  }
}

TEST(FootnoteNoteExtractorTest, EmptyTargetIsNotANote) {
  expectStatus(xhtml("<div id=\"blank\">  </div>"), "blank", Status::NotANote);
}

TEST(FootnoteNoteExtractorTest, MissingAnchor) { expectStatus(xhtml("<p id=\"a\">x</p>"), "b", Status::NotFound); }

TEST(FootnoteNoteExtractorTest, LongTargetIsTooLong) {
  std::string body = "<div id=\"big\">";
  for (int i = 0; i < 400; ++i) body += "<p>Some long paragraph text.</p>";
  body += "</div>";
  expectStatus(xhtml(body), "big", Status::TooLong);
}

TEST(FootnoteNoteExtractorTest, StopsReadingOnceFound) {
  std::string doc = xhtml("<aside id=\"early\">Early.</aside>" + std::string(20000, ' ') + "<p>tail</p>");
  const Result r = extract(doc, "early", 512);
  EXPECT_EQ(r.status, Status::Found);
  EXPECT_LT(r.bytesFed, 2048u);
}

TEST(FootnoteNoteExtractorTest, MalformedDocumentIsAnError) {
  expectStatus("<html><body><p>unclosed</div></body></html>", "z", Status::Error);
}
