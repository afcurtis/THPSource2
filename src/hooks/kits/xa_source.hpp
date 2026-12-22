// The imported PSX songs for the music seam (xa_source.cpp)
#pragma once

#include "ffmpeg/movie_source.h"

#include <memory>
#include <string>

namespace opentony::kitdll {

[[nodiscard]] bool is_xa_file(const std::string& path);
// `path` in UTF-8; nullptr with `error` when it cannot be opened or holds no sound
[[nodiscard]] std::unique_ptr<hal::MovieSource> open_xa(const std::string& path, std::string& error);

}  // namespace opentony::kitdll
