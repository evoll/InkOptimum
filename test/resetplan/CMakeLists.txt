add_executable(resetplan_test ResetPlanTest.cpp ${REPO_ROOT}/lib/ResetPlan/ResetPlan.cpp)
target_include_directories(resetplan_test PRIVATE ${REPO_ROOT}/lib/ResetPlan)
target_link_libraries(resetplan_test PRIVATE GTest::gtest_main)
gtest_discover_tests(resetplan_test)
