add_executable(ReadingPlacesTest
  ReadingPlacesTest.cpp
)

target_link_libraries(ReadingPlacesTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ReadingPlacesTest)
