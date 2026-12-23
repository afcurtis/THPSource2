// The system's fonts that the launcher and the game's trophy card (hooks/kits/standalone_trophy_card.cpp) write with: Segoe UI and its semibold on Windows, the first of the
// common sans-serif families a Linux desktop has. Any of them can be empty.
#pragma once

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <system_error>

namespace opentony {

struct UiFonts {
    std::filesystem::path regular;
    std::filesystem::path heading;   // the same family, heavier
    std::filesystem::path symbols;   // the arrows of the trick lists
};

inline UiFonts find_ui_fonts() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto there = [&ec](const fs::path& path) { return fs::is_regular_file(path, ec) ? path : fs::path(); };
    UiFonts fonts;
#ifdef _WIN32
    const char* windows = std::getenv("WINDIR");
    const fs::path folder = fs::path(windows != nullptr ? windows : "C:\\Windows") / "Fonts";
    fonts.regular = there(folder / "segoeui.ttf");
    fonts.heading = there(folder / "seguisb.ttf");
    fonts.symbols = there(folder / "seguisym.ttf");
#else
    struct Family {
        const char* regular;
        const char* heading;
    };
    static constexpr Family kFamilies[] = {
        {"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-SemiBold.ttf"},
        {"/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto/NotoSans-SemiBold.ttf"},
        {"/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/google-noto/NotoSans-SemiBold.ttf"},
        {"/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf", "/usr/share/fonts/truetype/ubuntu/Ubuntu-M.ttf"},
        {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"},
    };
    for (const Family& family : kFamilies) {
        if (fonts.regular = there(family.regular); fonts.regular.empty()) {
            continue;
        }
        fonts.heading = there(family.heading);
        if (std::string bold = family.heading; fonts.heading.empty()) {   // a family without its semibold: the bold
            if (const std::size_t at = bold.find("SemiBold"); at != std::string::npos) {
                fonts.heading = there(bold.replace(at, 8, "Bold"));
            }
        }
        break;
    }
    for (const char* path : {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf"}) {
        if (fonts.symbols = there(path); !fonts.symbols.empty()) {
            break;
        }
    }
#endif
    return fonts;
}

}  // namespace opentony
