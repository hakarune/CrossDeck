add_executable(AppHookTest
  AppHookTest.cpp
  ${REPO_ROOT}/src/util/PluginEvents.cpp
  ${REPO_ROOT}/src/util/PluginHttp.cpp
)
target_compile_definitions(AppHookTest PRIVATE CROSSDECK_RUNTIME=1)
target_include_directories(AppHookTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../plugin_event_budget/stubs
  ${REPO_ROOT}/src
)
target_link_libraries(AppHookTest PRIVATE crosspoint_test_common plugin_event_budget_arduinojson GTest::gtest_main)
gtest_discover_tests(AppHookTest)
