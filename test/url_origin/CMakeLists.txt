add_executable(UrlOriginTest UrlOriginTest.cpp ${REPO_ROOT}/src/util/UrlUtils.cpp)
target_include_directories(UrlOriginTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(UrlOriginTest PRIVATE GTest::gtest_main)
gtest_discover_tests(UrlOriginTest)
