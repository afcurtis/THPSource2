// The end of the standalone's process from the game's thread: use leave_process, not ExitProcess. The diagnostics' sampler (standalone_diag.cpp, OT_DIAG / OT_PROFILE) suspends that
// thread for each sample; ExitProcess ends the sampler's thread first, and one ended between its suspend and its resume leaves the game's thread suspended for ever: a process with
// no window that taskkill does not end either (seen once in about 300 closes, 2026-12-25).
// Include it last, after windows.h (win32_posix.h on Linux), whose macros the runtime's headers do not bear.
#pragma once

namespace opentony::kitdll {

// the sampler is told to stop and waited for (opentony_spike_video.dll holds it; nothing to do when that DLL is not loaded)
inline void stop_sampler() {
#ifdef _WIN32
    if (const HMODULE video = GetModuleHandleA("opentony_spike_video.dll"); video != nullptr) {
        if (const auto stop = reinterpret_cast<void(__cdecl*)()>(GetProcAddress(video, "ot_standalone_stop_sampler")); stop != nullptr) {
            stop();
        }
    }
#endif
}

[[noreturn]] inline void leave_process(unsigned code) {
    stop_sampler();
    ExitProcess(code);
}

}  // namespace opentony::kitdll
