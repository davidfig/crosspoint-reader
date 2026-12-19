#!/usr/bin/env python3
"""Generate test_footnote_preview.epub: one note of each shape the footnote
preview handles (EPUB3 aside, endnote list item, Calibre anchor in a paragraph,
a long note that pages, HTML entities), a note at the end of a large notes
file (shows the Loading popup), and links that jump instead of previewing: a
chapter, a heading, and a place inside running text.

Usage: python3 generate_footnote_preview_epub.py [output.epub]
"""
import sys
import zipfile
from pathlib import Path

out = sys.argv[1] if len(sys.argv) > 1 else str(Path(__file__).with_name("test_footnote_preview.epub"))
X11 = '<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html PUBLIC "-//W3C//DTD XHTML 1.1//EN" "http://www.w3.org/TR/xhtml11/DTD/xhtml11.dtd">\n'
def page(title, body):
    return X11 + f'<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><head><title>{title}</title></head><body>{body}</body></html>'
filler = "<p>" + " ".join(["The quick brown fox jumps over the lazy dog."]*6) + "</p>"
long_note = " ".join([f"Sentence {i} of a long note that keeps going so the popup has to page." for i in range(1, 40)])
ch1 = page("Chapter One",
  '<h1>Chapter One</h1>'
  '<p>An EPUB3 footnote<a epub:type="noteref" href="#fn1"><sup>1</sup></a>, an endnote<a href="notes.xhtml#en1"><sup>2</sup></a>, '
  'a Calibre style note<a id="_ftnref3" href="notes.xhtml#_ftn3"><sup>[3]</sup></a>, a long note<a href="notes.xhtml#en4"><sup>4</sup></a>, '
  'a note with entities<a href="notes.xhtml#en5"><sup>5</sup></a>, and a link to <a href="ch2.xhtml">Chapter Two</a> and to <a href="ch2.xhtml#h2">its heading</a>.</p>'
  + filler.replace("<p>The quick", '<p>The <a id="mid"></a>quick', 1) +
  '<aside epub:type="footnote" id="fn1"><p><a href="#ref1">1.</a> A short EPUB3 footnote with <em>italic</em> text.</p></aside>')
notes = page("Notes",
  '<h1>Notes</h1><ol>'
  '<li id="en1"><p>An endnote from a separate notes file. <a href="ch1.xhtml#r2" role="doc-backlink">↩</a></p></li>'
  '</ol>'
  '<div class="notes"><p class="fn"><a id="_ftn3" href="ch1.xhtml#_ftnref3">[3]</a> A Calibre note that sits inside a paragraph.</p></div>'
  f'<p id="en4">{long_note}</p>'
  '<div id="en5"><p>Entities: caf&eacute;&nbsp;au&nbsp;lait &mdash; 3&nbsp;&lt;&nbsp;4.</p></div>')
ch2 = page("Chapter Two",
  '<h1 id="h2">Chapter Two</h1>'
  '<p>A note at the end of a large file<a href="bignotes.xhtml#big1"><sup>6</sup></a>, and a link into '
  '<a href="ch1.xhtml#mid">running text</a>.</p>' + filler)
big_filler = "".join(f"<p>Padding paragraph {i} so this notes file is larger than the Loading popup threshold.</p>" for i in range(1, 1800))
bignotes = page("More Notes", '<h1>More Notes</h1>' + big_filler + '<aside epub:type="footnote" id="big1"><p>The note at the end of a large file.</p></aside>')
opf = '''<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
<dc:identifier id="id">footnote-preview-test</dc:identifier><dc:title>Footnote Preview Test</dc:title><dc:language>en</dc:language><dc:creator>CrossPoint tests</dc:creator>
<meta property="dcterms:modified">2026-12-19T00:00:00Z</meta></metadata>
<manifest><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
<item id="ch1" href="ch1.xhtml" media-type="application/xhtml+xml"/><item id="ch2" href="ch2.xhtml" media-type="application/xhtml+xml"/>
<item id="notes" href="notes.xhtml" media-type="application/xhtml+xml"/><item id="bignotes" href="bignotes.xhtml" media-type="application/xhtml+xml"/></manifest>
<spine><itemref idref="ch1"/><itemref idref="ch2"/><itemref idref="notes"/><itemref idref="bignotes"/></spine></package>'''
nav = page("Contents", '<nav epub:type="toc"><ol><li><a href="ch1.xhtml">Chapter One</a></li><li><a href="ch2.xhtml">Chapter Two</a></li><li><a href="notes.xhtml">Notes</a></li></ol></nav>')
container = '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>'
FIXED_TIME = (2026, 1, 1, 0, 0, 0)  # reproducible archive bytes


def add(z, name, data, compress):
    info = zipfile.ZipInfo(name, FIXED_TIME)
    info.compress_type = compress
    z.writestr(info, data)


with zipfile.ZipFile(out, "w") as z:
    add(z, "mimetype", "application/epub+zip", zipfile.ZIP_STORED)
    add(z, "META-INF/container.xml", container, zipfile.ZIP_DEFLATED)
    for name, data in [("content.opf", opf), ("nav.xhtml", nav), ("ch1.xhtml", ch1), ("ch2.xhtml", ch2), ("notes.xhtml", notes), ("bignotes.xhtml", bignotes)]:
        add(z, "OEBPS/" + name, data, zipfile.ZIP_DEFLATED)
