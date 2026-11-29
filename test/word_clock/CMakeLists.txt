add_executable(word_clock_test WordClockTest.cpp)
target_include_directories(word_clock_test PRIVATE ${REPO_ROOT}/src/util)
target_link_libraries(word_clock_test PRIVATE GTest::gtest_main)
gtest_discover_tests(word_clock_test)
