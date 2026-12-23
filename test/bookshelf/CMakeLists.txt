add_executable(BookshelfTest
  BookshelfTest.cpp
  ${REPO_ROOT}/src/shelf/Collections.cpp
  ${REPO_ROOT}/src/shelf/ShelfBuilder.cpp
  ${REPO_ROOT}/src/shelf/ShelfFile.cpp
  ${REPO_ROOT}/src/stats/ReadingStats.cpp
  ${REPO_ROOT}/lib/LibraryIndex/LibraryText.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
# The card in memory is the one the reading stats are tested on.
target_include_directories(BookshelfTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${CMAKE_CURRENT_SOURCE_DIR}/../reading_stats/stubs
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/Utf8
)
# After the stubs: only LibraryFormat.h and LibraryText.h come from here.
target_include_directories(BookshelfTest SYSTEM PRIVATE ${REPO_ROOT}/lib/LibraryIndex)
target_link_libraries(BookshelfTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookshelfTest)
