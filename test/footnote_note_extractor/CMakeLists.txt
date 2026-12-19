add_executable(FootnoteNoteExtractorTest
  FootnoteNoteExtractorTest.cpp
  ${REPO_ROOT}/lib/Epub/Epub/parsers/FootnoteNoteExtractor.cpp
  ${REPO_ROOT}/lib/Epub/Epub/htmlEntities.cpp
  ${REPO_ROOT}/lib/expat/xmlparse.c
  ${REPO_ROOT}/lib/expat/xmlrole.c
  ${REPO_ROOT}/lib/expat/xmltok.c
)

target_include_directories(FootnoteNoteExtractorTest PRIVATE
  ${REPO_ROOT}/lib/Epub/Epub/parsers
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/XmlParserUtils
  ${REPO_ROOT}/lib/expat
)

target_compile_definitions(FootnoteNoteExtractorTest PRIVATE
  XML_CONTEXT_BYTES=0
  XML_GE=0
)

target_link_libraries(FootnoteNoteExtractorTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FootnoteNoteExtractorTest)
