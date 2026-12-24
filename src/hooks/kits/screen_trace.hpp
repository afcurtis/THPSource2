#pragma once

// What a report of a flickering or black screen needs, in every played run's run.txt (`screen:` lines; docs/RUN_LOGS.md): the display and its state once the window is up,
// who started the game, the overlays loaded into it, the frame rate as it changes (a variable refresh display follows it, and some flicker when it swings) and, at exit, the
// frames shown, late and held back. A clock read a present; it draws nothing. The window's own events (focus, full screen, display, HDR) are in input.txt (sdl_window.cpp).
#include "../../hal/sdl/sdl_api.h"
#include "diag_frames.hpp"

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#endif

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace opentony::kitdll::screen_trace {

inline diag::Rates g_rates;
inline bool g_on = false;
inline std::uint32_t g_told = 0;
constexpr std::uint32_t kTold = 40;   // rate lines a run

inline void at_exit() {
    if (g_rates.frames != 0) {
        std::printf("screen: %u frames shown in %.0f s, %u of them late (1.8 times the usual gap), longest gap %.0f ms, %u held back, the rate changed %u times\n", g_rates.frames,
                    g_rates.seconds(), g_rates.late, g_rates.longest * 1000.0, g_rates.held, g_rates.changes);
        std::fflush(stdout);
    }
}

#ifdef _WIN32
// "THPSource2.exe < launcher.exe < explorer.exe": the programs that started this one, their file names only
inline std::string started_by() {
    std::string names;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE) {
        return names;
    }
    const auto find = [all](DWORD id, PROCESSENTRY32W& entry) {
        entry.dwSize = sizeof entry;
        for (BOOL more = Process32FirstW(all, &entry); more; more = Process32NextW(all, &entry)) {
            if (entry.th32ProcessID == id) {
                return true;
            }
        }
        return false;
    };
    PROCESSENTRY32W entry = {};
    DWORD id = find(GetCurrentProcessId(), entry) ? entry.th32ParentProcessID : 0;
    for (int up = 0; up < 4 && id != 0 && find(id, entry); ++up) {
        char name[MAX_PATH * 3] = {};
        WideCharToMultiByte(CP_UTF8, 0, entry.szExeFile, -1, name, sizeof name, nullptr, nullptr);
        names += (names.empty() ? "" : " < ") + std::string(name);
        id = entry.th32ParentProcessID;
    }
    CloseHandle(all);
    return names;
}

inline std::string overlays() {
    std::string names;
    for (const char* dll : {"GameOverlayRenderer64.dll", "DiscordHook64.dll", "RTSSHooks64.dll", "nvspcap64.dll", "EOSOVH-Win64-Shipping.dll", "overlay64.dll", "ow-graphics-hook64.dll",
                            "graphics-hook64.dll", "ReShade64.dll", "SpecialK64.dll", "igo64.dll"}) {
        if (GetModuleHandleA(dll) != nullptr) {
            names += (names.empty() ? "" : ", ") + std::string(dll);
        }
    }
    return names;
}
#endif

// once the window and its GL context are up, the swap interval set
inline void start(SDL_Window* window) {
    if (window == nullptr) {
        return;
    }
    g_on = true;
    const SDL_DisplayID display = OT_SDL(SDL_GetDisplayForWindow)(window);
    const char* name = OT_SDL(SDL_GetDisplayName)(display);
    const SDL_DisplayMode* now = OT_SDL(SDL_GetCurrentDisplayMode)(display);
    const SDL_DisplayMode* desktop = OT_SDL(SDL_GetDesktopDisplayMode)(display);
    int displays = 0;
    OT_SDL(SDL_free)(OT_SDL(SDL_GetDisplays)(&displays));
    int interval = 0;
    const bool told = OT_SDL(SDL_GL_GetSwapInterval)(&interval);
    const SDL_WindowFlags flags = OT_SDL(SDL_GetWindowFlags)(window);
    std::printf("screen: on \"%s\" (%d in all), %d x %d at %.2f Hz (the desktop's %d x %d at %.2f), HDR %s, %s, swap interval %s%d\n", name != nullptr ? name : "?", displays,
                now != nullptr ? now->w : 0, now != nullptr ? now->h : 0, now != nullptr ? static_cast<double>(now->refresh_rate) : 0.0, desktop != nullptr ? desktop->w : 0,
                desktop != nullptr ? desktop->h : 0, desktop != nullptr ? static_cast<double>(desktop->refresh_rate) : 0.0,
                OT_SDL(SDL_GetBooleanProperty)(OT_SDL(SDL_GetDisplayProperties)(display), SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN, false) ? "on" : "off",
                (flags & SDL_WINDOW_FULLSCREEN) != 0 ? "full screen" : "a window", told ? "" : "not known ", interval);
#ifdef _WIN32
    // SDL's rate can be wrong (3.4.16 said 60 for a desktop at 144, 2026-12-24): Windows' own beside it, and whether overlay planes were turned off in the registry (the usual
    // cure for a screen that flickers on an NVIDIA card: 5 is off)
    DEVMODEA mode = {};
    mode.dmSize = sizeof mode;
    const bool known = EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode) != 0;
    DWORD planes = 0, size = sizeof planes;
    const bool set = RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows\\Dwm", "OverlayTestMode", RRF_RT_REG_DWORD, nullptr, &planes, &size) == ERROR_SUCCESS;
    std::printf("screen: Windows says %lu Hz (the main display), OverlayTestMode %s\n", known ? mode.dmDisplayFrequency : 0ul, set ? std::to_string(planes).c_str() : "not set");
    std::printf("screen: started by %s\n", started_by().c_str());
#endif
    std::atexit(&at_exit);
}

inline void held() {
    g_rates.held += g_on ? 1u : 0u;
}

inline void shown() {
    if (!g_on) {
        return;
    }
    const diag::Rates::Change change = g_rates.shown(static_cast<double>(OT_SDL(SDL_GetTicksNS)()) / 1e9);
    if (change.changed && g_told < kTold) {
        ++g_told;
        std::printf("screen: %.1f s: %.0f frames a second%s\n", change.at, change.to, change.from == 0.0 ? "" : change.to < change.from ? " (down)" : " (up)");
    }
#ifdef _WIN32
    if (g_rates.frames == 300) {   // an overlay hooks in after the first frames
        const std::string names = overlays();
        std::printf("screen: overlays in the game: %s\n", names.empty() ? "none known" : names.c_str());
    }
#endif
}

} // namespace opentony::kitdll::screen_trace
