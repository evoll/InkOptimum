add_executable(localsend_test LocalsendTest.cpp ${REPO_ROOT}/lib/Localsend/LocalsendHttp.cpp ${REPO_ROOT}/lib/Localsend/LocalsendService.cpp)
target_include_directories(localsend_test PRIVATE ${REPO_ROOT}/lib/Localsend)
target_link_libraries(localsend_test PRIVATE GTest::gtest_main)
gtest_discover_tests(localsend_test)
