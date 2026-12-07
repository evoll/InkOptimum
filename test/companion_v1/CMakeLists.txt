enable_language(C)  # Monocypher is plain C; the top-level project is CXX-only

include(FetchContent)
if(NOT TARGET ArduinoJson)
  FetchContent_Declare(
    ArduinoJson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG v7.4.3
  )
  FetchContent_MakeAvailable(ArduinoJson)
endif()

add_executable(companion_v1_test
  CompanionV1Test.cpp
  ${REPO_ROOT}/lib/CompanionV1/CompanionV1.cpp
  ${REPO_ROOT}/lib/XtApp/XtAppUtil.cpp
  monocypher_core.c)
target_include_directories(companion_v1_test PRIVATE
  ${REPO_ROOT}/lib/CompanionV1 ${REPO_ROOT}/lib/XtApp ${REPO_ROOT}/lib/Monocypher)
target_compile_definitions(companion_v1_test PRIVATE API_VECTORS_PATH="${REPO_ROOT}/docs/api_v1_vectors.json")
target_link_libraries(companion_v1_test PRIVATE inkopt_test_common ArduinoJson GTest::gtest_main)
gtest_discover_tests(companion_v1_test)
