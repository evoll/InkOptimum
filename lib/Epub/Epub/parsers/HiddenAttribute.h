#pragma once

#include <cstring>

// The HTML `hidden` attribute: the publisher does not want the element shown. Notes are the exception - many
// books hide the footnote asides and expect the reader to open them from the link, which is how this firmware
// reaches them too. Idea: papyrix (MIT snapshot 28f6600); written anew.
namespace hidden_attribute {

inline bool skipsElement(const char* name, const char* const* atts) {
  if (!atts || strcmp(name, "html") == 0 || strcmp(name, "body") == 0 || strcmp(name, "aside") == 0) return false;
  bool hidden = false;
  for (int i = 0; atts[i]; i += 2) {
    if (strcmp(atts[i], "hidden") == 0) {
      hidden = true;
    } else if (strcmp(atts[i], "epub:type") == 0 || strcmp(atts[i], "role") == 0) {
      // footnote, footnotes, rearnote(s), endnote(s), doc-footnote, doc-endnotes
      if (strstr(atts[i + 1], "note")) return false;
    }
  }
  return hidden;
}

}  // namespace hidden_attribute
