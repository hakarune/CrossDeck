add_executable(ReadingStatsTest
  ReadingStatsTest.cpp
  ${REPO_ROOT}/src/stats/ReadingStats.cpp
)

target_link_libraries(ReadingStatsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ReadingStatsTest)

# Same declaration as plugin_event_budget: ArduinoJson 7.4.2 as pinned in platformio.ini.
FetchContent_Declare(arduinojson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2
                     SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(arduinojson)

add_executable(ReadingStatsStoreTest
  ReadingStatsStoreTest.cpp
  ${REPO_ROOT}/src/stats/ReadingStats.cpp
  ${REPO_ROOT}/src/stats/ReadingStatsStore.cpp
  ${REPO_ROOT}/src/shelf/ShelfFile.cpp
)
target_include_directories(ReadingStatsStoreTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/src
)
target_include_directories(ReadingStatsStoreTest SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_link_libraries(ReadingStatsStoreTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReadingStatsStoreTest)
