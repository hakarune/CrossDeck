add_executable(TypingTouchTest TypingTouchTest.cpp)

target_include_directories(TypingTouchTest PRIVATE ../../src)

target_link_libraries(TypingTouchTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TypingTouchTest)
