#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "FileReplace.h"

// Rewrite a small state file so that a power cut leaves either the old or the new content.
// `Fs` is FileReplace's filesystem plus openFileForWrite(tag, std::string, File&); `File` needs write() and close().
namespace safewrite {

// A cut between the two renames of a replace leaves only "<path>.old": bring it back before reading.
template <class Fs>
void recover(Fs& fs, const std::string& path) {
  const std::string backup = path + ".old";
  if (!fs.exists(path.c_str()) && fs.exists(backup.c_str())) fs.rename(backup.c_str(), path.c_str());
}

// `fill(file)` writes the content and returns false when it could not write all of it.
template <class File, class Fs, class Fill>
bool writeWith(Fs& fs, const char* tag, const std::string& path, Fill fill) {
  recover(fs, path);
  const std::string temp = path + ".tmp";
  File file;
  if (!fs.openFileForWrite(tag, temp, file)) return false;
  const bool complete = fill(file);
  const bool closed = file.close();
  if (!complete || !closed || !FileReplace::replace(fs, temp.c_str(), path.c_str())) {
    fs.remove(temp.c_str());
    return false;
  }
  return true;
}

template <class File, class Fs>
bool write(Fs& fs, const char* tag, const std::string& path, const uint8_t* data, const size_t len) {
  return writeWith<File>(fs, tag, path, [&](File& file) { return file.write(data, len) == len; });
}

}  // namespace safewrite
