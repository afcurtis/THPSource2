// The system's fonts that the launcher and the game's trophy card (hooks/kits/standalone_trophy_card.cpp) write with: Segoe UI and its semibold on Windows, the first of the
// common sans-serif families a Linux desktop has. Any of them can be empty.
#pragma once

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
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

// The scripts the launcher's own font lacks and a song's title may be in, each with the system's font for it: big files (10 to 20 MB), read only once such a title is there
enum LettersBit : unsigned { kJapanese = 1, kKorean = 2, kChinese = 4 };

inline unsigned letters_in(std::string_view utf8) {
    unsigned found = 0;
    for (std::size_t k = 0; k + 2 < utf8.size(); ++k) {
        const auto a = static_cast<unsigned char>(utf8[k]), b = static_cast<unsigned char>(utf8[k + 1]), c = static_cast<unsigned char>(utf8[k + 2]);
        if ((a & 0xf0u) != 0xe0u) {
            continue;   // (all of them are of three bytes)
        }
        const unsigned code = (a & 0x0fu) << 12 | (b & 0x3fu) << 6 | (c & 0x3fu);
        found |= (code >= 0x3040 && code <= 0x30ff) || (code >= 0xff66 && code <= 0xff9f) ? kJapanese
                 : (code >= 0xac00 && code <= 0xd7a3) || (code >= 0x1100 && code <= 0x11ff) || (code >= 0x3130 && code <= 0x318f) ? kKorean
                 : (code >= 0x3400 && code <= 0x9fff) || (code >= 0xf900 && code <= 0xfaff) ? kChinese : 0u;
    }
    return found;
}

// The first font there is for one of them; empty: none
inline std::filesystem::path letters_font(LettersBit script) {
    namespace fs = std::filesystem;
    std::error_code ec;
#ifdef _WIN32
    const char* windows = std::getenv("WINDIR");
    const fs::path folder = fs::path(windows != nullptr ? windows : "C:\\Windows") / "Fonts";
    static constexpr const char* kFonts[][4] = {{"YuGothM.ttc", "meiryo.ttc", "msgothic.ttc", "msyh.ttc"}, {"malgun.ttf", "gulim.ttc", "", ""}, {"msyh.ttc", "simsun.ttc", "msjh.ttc", "YuGothM.ttc"}};
    for (const char* name : kFonts[script == kJapanese ? 0 : script == kKorean ? 1 : 2]) {
        if (*name != '\0' && fs::is_regular_file(folder / name, ec)) {
            return folder / name;
        }
    }
#else
    (void)script;   // (one font has all three)
    for (const char* path : {"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
                             "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf"}) {
        if (fs::is_regular_file(path, ec)) {
            return path;
        }
    }
#endif
    return {};
}

}  // namespace opentony
