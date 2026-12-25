#!/bin/sh
# Usage: build.sh <directory with ArduinoJson.h> [output]
set -e
cd "$(dirname "$0")/../.."
g++ -std=c++20 -O1 -I"$1" -Ilib/BookOrbitBookmarks -Ilib/BookOrbitHighlights -Ilib/BookOrbitStats -Ilib/Utf8 \
  -Ilib/XmlParserUtils test/bookorbit_live/harness.cpp lib/BookOrbitBookmarks/BookOrbitBookmarks.cpp \
  lib/BookOrbitHighlights/BookOrbitHighlights.cpp lib/BookOrbitHighlights/HighlightResolver.cpp \
  lib/BookOrbitStats/BookOrbitStats.cpp $(ls lib/Utf8/*.cpp) -lexpat -o "${2:-/tmp/bo_harness}"
