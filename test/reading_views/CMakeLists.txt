# The strings are generated, like the firmware build does before compiling. I18n.cpp
# is built from a copy beside them: in lib/I18n it would find the firmware's own.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(READING_VIEWS_I18N ${CMAKE_CURRENT_BINARY_DIR}/i18n)
foreach(I18N_FILE I18n.h I18n.cpp)
  configure_file(${REPO_ROOT}/lib/I18n/${I18N_FILE} ${READING_VIEWS_I18N}/${I18N_FILE} COPYONLY)
endforeach()
file(GLOB TRANSLATIONS ${REPO_ROOT}/lib/I18n/translations/*.yaml)
add_custom_command(
  OUTPUT ${READING_VIEWS_I18N}/I18nStrings.cpp ${READING_VIEWS_I18N}/I18nStrings.h ${READING_VIEWS_I18N}/I18nKeys.h
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/gen_i18n.py ${REPO_ROOT}/lib/I18n/translations ${READING_VIEWS_I18N}
  DEPENDS ${TRANSLATIONS} ${REPO_ROOT}/scripts/gen_i18n.py
  WORKING_DIRECTORY ${REPO_ROOT}
)

# Same declaration as plugin_event_budget: ArduinoJson 7.4.2 as pinned in platformio.ini.
FetchContent_Declare(arduinojson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2
                     SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(arduinojson)

# The screens and what they are drawn with, for all tests.
add_library(ReadingScreens STATIC
  stubs/GfxRenderer.cpp
  ${READING_VIEWS_I18N}/I18n.cpp
  ${READING_VIEWS_I18N}/I18nStrings.cpp
  ${REPO_ROOT}/src/components/BookMoments.cpp
  ${REPO_ROOT}/src/components/EndCards.cpp
  ${REPO_ROOT}/src/components/MedalArt.cpp
  ${REPO_ROOT}/src/components/ReadingViews.cpp
  ${REPO_ROOT}/src/components/ShelfViews.cpp
  ${REPO_ROOT}/src/components/SleepWidgets.cpp
  ${REPO_ROOT}/src/shelf/ShelfFile.cpp
  ${REPO_ROOT}/src/stats/ReadingStats.cpp
  ${REPO_ROOT}/src/util/BookLink.cpp
  ${REPO_ROOT}/src/util/SavedForecastFile.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFontFamily.cpp
  ${REPO_ROOT}/lib/EpdFont/FontDecompressor.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_include_directories(ReadingScreens PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${READING_VIEWS_I18N}
  ${REPO_ROOT}/test/font_decompressor/stubs
  ${REPO_ROOT}/test/reading_stats/stubs
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/uzlib/src
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/Memory
)
target_include_directories(ReadingScreens SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_link_libraries(ReadingScreens PUBLIC crosspoint_test_common)

foreach(SCREEN_TEST BookMomentsTest EndCardsTest ReadingViewsTest ShelfViewsTest SleepWidgetsTest)
  add_executable(${SCREEN_TEST} ${SCREEN_TEST}.cpp)
  target_link_libraries(${SCREEN_TEST} PRIVATE ReadingScreens GTest::gtest_main)
  gtest_discover_tests(${SCREEN_TEST})
endforeach()
