add_executable(DriftTapTest DriftTapTest.cpp)

target_include_directories(DriftTapTest PRIVATE ../../src)

target_link_libraries(DriftTapTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DriftTapTest)
