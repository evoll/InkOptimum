add_executable(book_progress_test BookProgressTest.cpp ${REPO_ROOT}/lib/BookProgress/BookProgress.cpp)
target_include_directories(book_progress_test PRIVATE ${REPO_ROOT}/lib/BookProgress)
target_link_libraries(book_progress_test PRIVATE GTest::gtest_main)
gtest_discover_tests(book_progress_test)
