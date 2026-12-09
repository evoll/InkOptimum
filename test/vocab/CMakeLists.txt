add_executable(vocab_test VocabTest.cpp ${REPO_ROOT}/lib/Vocab/Vocab.cpp)
target_include_directories(vocab_test PRIVATE ${REPO_ROOT}/lib/Vocab)
target_link_libraries(vocab_test PRIVATE GTest::gtest_main)
gtest_discover_tests(vocab_test)
