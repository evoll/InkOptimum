# Measuring tool, not a test: runs the inkemu conformance checks through our XtApp runtime.
# Usage: ./xtapp_conformance <inkemu>/tests/conformance [section...]
add_executable(xtapp_conformance
  Runner.cpp
  ${REPO_ROOT}/lib/XtApp/XtApp.cpp
  ${REPO_ROOT}/lib/XtApp/XtAppJson.cpp
  ${REPO_ROOT}/lib/XtApp/XtAppUtil.cpp)
target_include_directories(xtapp_conformance PRIVATE ${REPO_ROOT}/lib/XtApp)
target_link_libraries(xtapp_conformance PRIVATE xtapp_lua inkopt_test_common)
