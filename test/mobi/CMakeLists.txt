add_executable(MobiTest
  MobiTest.cpp
  ${REPO_ROOT}/lib/Mobi/Mobi.cpp
  ${REPO_ROOT}/lib/Mobi/MobiFile.cpp
  ${REPO_ROOT}/lib/Mobi/MobiHtml.cpp
)
target_include_directories(MobiTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/lib/Memory
  ${REPO_ROOT}/lib/Mobi
)
target_link_libraries(MobiTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(MobiTest)
