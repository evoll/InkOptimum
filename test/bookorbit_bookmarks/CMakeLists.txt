if(NOT TARGET ArduinoJson)
  include(FetchContent)
  FetchContent_Declare(
    ArduinoJson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG v7.4.3
  )
  FetchContent_MakeAvailable(ArduinoJson)
endif()

add_executable(BookOrbitBookmarksTest BookOrbitBookmarksTest.cpp ${REPO_ROOT}/lib/BookOrbitBookmarks/BookOrbitBookmarks.cpp)
target_include_directories(BookOrbitBookmarksTest PRIVATE ${REPO_ROOT}/lib/BookOrbitBookmarks)
target_link_libraries(BookOrbitBookmarksTest PRIVATE ArduinoJson GTest::gtest_main)
gtest_discover_tests(BookOrbitBookmarksTest)
