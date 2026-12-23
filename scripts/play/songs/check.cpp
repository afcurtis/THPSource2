// The music player's songs checked without the launcher (scripts/play/songs/check.sh builds and runs it; plans LauncherMusic.md M2), on SDL's dummy sound device:
//   check xa|bink FILE...   each song read whole (its length against the one the list shows), then the player: 1 s of the start, a jump to the middle, one back, the last 1.5 s to its end
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "song_library.hpp"
#include "song_player.hpp"

namespace thpsource2 { std::string utf8_of(const std::filesystem::path& path) { return path.string(); } }   // (app/platform.hpp's)

int main(int argc, char** argv) {
    using namespace thpsource2;
    const bool xa = argc > 1 && std::strcmp(argv[1], "xa") == 0;
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    int bad = 0;
    for (int k = 2; k < argc; ++k) {
        std::string error;
        const auto reader = SongReader::open(argv[k], xa, error);
        if (!reader) {
            std::printf("FAIL %s: %s\n", argv[k], error.c_str());
            ++bad;
            continue;
        }
        std::vector<std::int16_t> sound;
        double heard = 0.0;
        int loudest = 0;
        while (sound.clear(), reader->next(sound)) {
            heard += double(sound.size()) / reader->channels / reader->rate;
            for (const std::int16_t v : sound) loudest = std::max(loudest, std::abs(int(v)));
        }
        SongPlayer player;
        if (!player.open(argv[k], xa, error)) {
            std::printf("FAIL %s: %s\n", argv[k], error.c_str());
            return 1;
        }
        const auto run = [&player](double seconds) {
            const Uint64 from = SDL_GetTicksNS();
            while (!player.ended() && double(SDL_GetTicksNS() - from) / 1e9 < seconds) {
                player.tick();
                SDL_Delay(8);
            }
            return double(SDL_GetTicksNS() - from) / 1e9;
        };
        const auto jump = [&player](double to) {
            const Uint64 from = SDL_GetTicksNS();
            player.jump(to);
            while (player.jumping()) player.tick();
            return double(SDL_GetTicksNS() - from) / 1e9;
        };
        const double first = std::fabs(run(1.0) - player.position());
        const double middle = jump(player.seconds() / 2.0);
        run(0.3);
        const double at_middle = std::fabs(player.position() - player.seconds() / 2.0 - 0.3);
        const double back = jump(player.seconds() / 4.0);
        player.pause(true);
        run(0.2);
        const double still = std::fabs(player.position() - player.seconds() / 4.0);
        player.pause(false);
        jump(player.seconds() - 1.5);
        const double rest = run(10.0);
        const double listed = song_seconds(argv[k], xa);
        const bool ok = std::fabs(listed - heard) < 0.1 && loudest > 1000 && first < 0.2 && at_middle < 0.2 && still < 0.1 && player.ended() && std::fabs(rest - 1.5) < 0.25;
        bad += ok ? 0 : 1;
        std::printf("%s %s listed %.2f heard %.2f loudest %d; off by %.2f %.2f %.2f; jumps %.3f %.3f s; last 1.5 s took %.2f\n", ok ? "ok  " : "LOOK", argv[k], listed, heard, loudest, first, at_middle,
                    still, middle, back, rest);
    }
    return bad == 0 ? 0 : 1;
}
