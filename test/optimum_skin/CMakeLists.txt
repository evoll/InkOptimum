add_executable(optimum_skin_test OptimumSkinTest.cpp)
target_include_directories(optimum_skin_test PRIVATE ${REPO_ROOT}/lib/OptimumSkin)
target_link_libraries(optimum_skin_test PRIVATE GTest::gtest_main)
gtest_discover_tests(optimum_skin_test)
