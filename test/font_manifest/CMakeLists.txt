if(NOT TARGET ArduinoJson)
  include(FetchContent)
  FetchContent_Declare(
    ArduinoJson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG v7.4.3
  )
  FetchContent_MakeAvailable(ArduinoJson)
endif()

add_executable(FontManifestTest FontManifestTest.cpp)
target_include_directories(FontManifestTest PRIVATE ${REPO_ROOT}/lib/FontManifest)
target_link_libraries(FontManifestTest PRIVATE ArduinoJson GTest::gtest_main)
gtest_discover_tests(FontManifestTest)
