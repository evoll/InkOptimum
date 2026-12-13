include(FetchContent)
if(NOT TARGET ArduinoJson)
  FetchContent_Declare(
    ArduinoJson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG v7.4.3
  )
  FetchContent_MakeAvailable(ArduinoJson)
endif()

add_executable(organizer_test OrganizerTest.cpp ${REPO_ROOT}/lib/Organizer/Organizer.cpp)
target_include_directories(organizer_test PRIVATE ${REPO_ROOT}/lib/Organizer)
target_link_libraries(organizer_test PRIVATE ArduinoJson GTest::gtest_main)
gtest_discover_tests(organizer_test)
