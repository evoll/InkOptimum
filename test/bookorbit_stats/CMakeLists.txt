add_executable(BookOrbitStatsTest BookOrbitStatsTest.cpp ${REPO_ROOT}/lib/BookOrbitStats/BookOrbitStats.cpp)
target_include_directories(BookOrbitStatsTest PRIVATE ${REPO_ROOT}/lib/BookOrbitStats)
target_link_libraries(BookOrbitStatsTest PRIVATE inkopt_test_common GTest::gtest_main)
gtest_discover_tests(BookOrbitStatsTest)
