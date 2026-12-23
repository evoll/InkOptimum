#pragma once

// Finds the KOReader xpointer pair that delimits a highlighted text inside one EPUB chapter.
// Ported from agosez/CrossInk-Bookorbit, lib/EpubPosition/HighlightPositionResolver and XPathBuildCommon.h (MIT,
// Copyright (c) 2025 Dave Allie and the CrossInk contributors). Changes: the chapter is supplied by a callback instead of
// an Epub object; repeated occurrences are told apart by their position in the chapter (InkOptimum clippings carry a
// page, not a paragraph index); hyphens are ignored in matching because rendered words keep the hyphen of a line break.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace bookorbithighlights {

// Receives the chapter XHTML piece by piece; false = stop reading.
using ChapterSink = std::function<bool(const uint8_t* data, size_t size)>;
// Streams the whole chapter into the sink. False when the chapter could not be read. Called twice per resolution.
using ChapterFeeder = std::function<bool(const ChapterSink& sink)>;

// The text with everything that rendering may change removed: whitespace of any kind, soft hyphens and hyphens.
std::string strippedText(const std::string& text);

struct TextRange {
  std::string pos0;  // e.g. /body/DocFragment[8]/body/div[2]/p[4]/text()[1].96
  std::string pos1;  // exclusive
  std::string text;  // the exact source text between them, whitespace collapsed, block breaks as newlines
};

// `fraction` (0..1) says roughly where in the chapter the highlight is; it only chooses between repeated occurrences.
bool resolveHighlight(const ChapterFeeder& feeder, int spineIndex, float fraction, const std::string& text,
                      TextRange& out);

}  // namespace bookorbithighlights
