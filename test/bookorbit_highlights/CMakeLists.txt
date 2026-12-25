if(NOT TARGET ArduinoJson)
  include(FetchContent)
  FetchContent_Declare(
    ArduinoJson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG v7.4.3
  )
  FetchContent_MakeAvailable(ArduinoJson)
endif()

find_library(SYSTEM_EXPAT expat)
if(NOT SYSTEM_EXPAT)
  message(FATAL_ERROR "libexpat-dev is needed for the BookOrbit highlight tests")
endif()

add_executable(BookOrbitHighlightsTest
  BookOrbitHighlightsTest.cpp
  ${REPO_ROOT}/lib/BookOrbitHighlights/BookOrbitHighlights.cpp
  ${REPO_ROOT}/lib/BookOrbitHighlights/ClippingNotes.cpp
  ${REPO_ROOT}/lib/BookOrbitHighlights/HighlightResolver.cpp
  ${REPO_ROOT}/lib/BookOrbitBookmarks/BookOrbitBookmarks.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_include_directories(BookOrbitHighlightsTest PRIVATE
  ${REPO_ROOT}/lib/BookOrbitHighlights
  ${REPO_ROOT}/lib/BookOrbitBookmarks
  ${REPO_ROOT}/lib/Utf8
)
target_link_libraries(BookOrbitHighlightsTest PRIVATE ArduinoJson ${SYSTEM_EXPAT} GTest::gtest_main)
gtest_discover_tests(BookOrbitHighlightsTest)
