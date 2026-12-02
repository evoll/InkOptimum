add_executable(WriteBehindTest WriteBehindTest.cpp)
target_include_directories(WriteBehindTest PRIVATE ${REPO_ROOT}/lib/hal)
target_link_libraries(WriteBehindTest PRIVATE inkopt_test_common GTest::gtest_main)
gtest_discover_tests(WriteBehindTest)
