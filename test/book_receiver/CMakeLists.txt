add_executable(BookReceiverTest BookReceiverTest.cpp ${REPO_ROOT}/src/bluetooth/BookReceiver.cpp)
target_include_directories(BookReceiverTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(BookReceiverTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookReceiverTest)

# The receiver on standard input and output, for the sending page's own test (CrossDeck-apps, tests/send.mjs).
add_executable(receive-run receive-run.cpp ${REPO_ROOT}/src/bluetooth/BookReceiver.cpp)
target_include_directories(receive-run PRIVATE ${REPO_ROOT}/src)
target_link_libraries(receive-run PRIVATE crosspoint_test_common)
