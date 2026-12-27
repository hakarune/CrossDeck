# Same declaration as plugin_event_budget: ArduinoJson 7.4.2 as pinned in platformio.ini.
FetchContent_Declare(arduinojson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2
                     SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(arduinojson)

add_executable(AppStoreTest
  AppStoreTest.cpp
  ${REPO_ROOT}/src/store/AppIconFormat.cpp
  ${REPO_ROOT}/src/store/AppStoreCore.cpp
)
target_include_directories(AppStoreTest PRIVATE
  ${REPO_ROOT}/src
)
target_include_directories(AppStoreTest SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_link_libraries(AppStoreTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(AppStoreTest)
