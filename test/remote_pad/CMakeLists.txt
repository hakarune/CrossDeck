add_executable(RemotePadInputTest RemotePadInputTest.cpp)

target_include_directories(RemotePadInputTest PRIVATE ../../src)

target_link_libraries(RemotePadInputTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(RemotePadInputTest)
