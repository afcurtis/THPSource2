// The Films page's films checked without the launcher (scripts/play/films/check.sh builds and runs it; plans PSXAssets.md A13).
//   check compare FILE.str REF.yuv REF.pcm   every picture and sample of a disc's film against FFmpeg's (rawvideo yuv420p on REF.yuv, s16le on REF.pcm; "-": stdin)
//   check sofdec FILE.sfd REF.yuv REF.pcm    the same for a Dreamcast film as imported and read by the shipped FFmpeg, against another FFmpeg on the disc's own file
//   check play psx|ffmpeg FILE OUT.rgba      the launcher's own player on SDL's dummy screen and sound: 1 s of the start, the middle, then the last 1.5 s to its end;
//                                            the three pictures go to OUT.rgba (320x240 each) and a line says when the picture and the sound ended
#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "film_player.hpp"
#include "hal/ffmpeg/movie_source.h"
#include "psx_film.hpp"
#include "sfd_film.hpp"

std::string utf8_of(const std::filesystem::path& path) { return path.string(); }   // (app/platform.hpp's)
namespace thpsource2 { std::string utf8_of(const std::filesystem::path& path) { return path.string(); } }

namespace {

using namespace thpsource2;

int compare(const char* film_path, const char* yuv, const char* pcm) {
    psx::Film film;
    std::string error;
    if (!film.open(film_path, error)) {
        std::printf("FAIL %s: %s\n", film_path, error.c_str());
        return 1;
    }
    std::FILE* in = std::strcmp(yuv, "-") == 0 ? stdin : std::fopen(yuv, "rb");
    const std::size_t w = static_cast<std::size_t>(film.width), h = static_cast<std::size_t>(film.height);
    std::vector<unsigned char> ref(w * h * 3 / 2);
    std::size_t frames = 0, undecoded = 0;
    double sum = 0.0;
    int worst = 0;
    while (std::fread(ref.data(), 1, ref.size(), in) == ref.size()) {
        psx::Picture p;
        if (frames >= film.pictures() || !film.picture(frames, p)) {
            ++undecoded;
            ++frames;
            continue;
        }
        ++frames;
        const auto plane = [&](const std::vector<std::uint8_t>& mine, std::size_t stride, const unsigned char* theirs, std::size_t pw, std::size_t ph) {
            for (std::size_t y = 0; y < ph; ++y) {
                for (std::size_t x = 0; x < pw; ++x) {
                    const int d = std::abs(int(mine[y * stride + x]) - int(theirs[y * pw + x]));
                    worst = std::max(worst, d);
                    sum += d;
                }
            }
        };
        const std::size_t stride = static_cast<std::size_t>(p.stride);
        plane(p.y, stride, ref.data(), w, h);
        plane(p.cb, stride / 2, ref.data() + w * h, w / 2, h / 2);
        plane(p.cr, stride / 2, ref.data() + w * h * 5 / 4, w / 2, h / 2);
    }
    std::vector<std::int16_t> sound;
    for (std::size_t k = 0; k < film.sound_sectors(); ++k) {
        film.sound_sector(k, sound);
    }
    std::ifstream other(pcm, std::ios::binary);
    std::vector<char> bytes{std::istreambuf_iterator<char>(other), std::istreambuf_iterator<char>()};
    const std::size_t samples = bytes.size() / 2;
    int sound_worst = 0;
    for (std::size_t k = 0; k < std::min(samples, sound.size()); ++k) {
        std::int16_t v;
        std::memcpy(&v, bytes.data() + k * 2, 2);
        sound_worst = std::max(sound_worst, std::abs(int(v) - int(sound[k])));
    }
    const bool ok = undecoded == 0 && frames == film.pictures() && samples == sound.size() && sound_worst == 0 && worst <= 3;
    std::printf("%s %s pictures %zu/%zu undecoded %zu worst %d mean %.4f samples %zu/%zu worst %d\n", ok ? "ok  " : "DIFF", film_path, film.pictures(), frames, undecoded, worst,
                sum / std::max(1.0, double(frames) * double(ref.size())), sound.size(), samples, sound_worst);
    return ok ? 0 : 1;
}

int compare_sofdec(const char* film_path, const char* yuv, const char* pcm) {
    std::string error;
    const auto source = opentony::hal::MovieSource::open(film_path, true, true, error);
    SfdInfo info;
    if (!source || !sfd_info(film_path, info)) {
        std::printf("FAIL %s: %s\n", film_path, error.c_str());
        return 1;
    }
    std::FILE* in = std::strcmp(yuv, "-") == 0 ? stdin : std::fopen(yuv, "rb");
    const std::size_t w = static_cast<std::size_t>(info.width), h = static_cast<std::size_t>(info.height);
    std::vector<unsigned char> ref(w * h * 3 / 2);
    std::size_t theirs = 0, mine = 0;
    double sum = 0.0;
    int worst = 0;
    opentony::hal::VideoFrame frame;
    while (std::fread(ref.data(), 1, ref.size(), in) == ref.size()) {
        ++theirs;
        if (!source->next_video(frame)) {
            continue;
        }
        ++mine;
        const auto plane = [&](const std::uint8_t* own, std::int32_t stride, const unsigned char* other, std::size_t pw, std::size_t ph) {
            for (std::size_t y = 0; y < ph; ++y) {
                for (std::size_t x = 0; x < pw; ++x) {
                    const int d = std::abs(int(own[y * static_cast<std::size_t>(stride) + x]) - int(other[y * pw + x]));
                    worst = std::max(worst, d);
                    sum += d;
                }
            }
        };
        plane(frame.y, frame.stride_y, ref.data(), w, h);
        plane(frame.u, frame.stride_uv, ref.data() + w * h, w / 2, h / 2);
        plane(frame.v, frame.stride_uv, ref.data() + w * h * 5 / 4, w / 2, h / 2);
    }
    while (source->next_video(frame)) {
        ++mine;
    }
    std::vector<std::int16_t> sound, part(4410 * 2);
    const std::size_t channels = static_cast<std::size_t>(std::max(source->info().audio_channels, 1));
    while (const std::size_t got = source->info().has_audio ? source->read_audio(part.data(), 4410) : 0) {
        sound.insert(sound.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(got * channels));
    }
    std::ifstream other(pcm, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(other), std::istreambuf_iterator<char>()};
    int sound_worst = 0;
    for (std::size_t k = 0; k < std::min(bytes.size() / 2, sound.size()); ++k) {
        std::int16_t v;
        std::memcpy(&v, bytes.data() + k * 2, 2);
        sound_worst = std::max(sound_worst, std::abs(int(v) - int(sound[k])));
    }
    const bool ok = mine == theirs && mine == info.pictures && bytes.size() / 2 == sound.size() && sound_worst == 0 && worst <= 3;
    std::printf("%s %s pictures %zu/%zu counted %zu worst %d mean %.4f samples %zu/%zu worst %d\n", ok ? "ok  " : "DIFF", film_path, mine, theirs, info.pictures, worst,
                sum / std::max(1.0, double(mine) * double(ref.size())), sound.size(), bytes.size() / 2, sound_worst);
    return ok ? 0 : 1;
}

int play(bool psx, const char* path, const char* out) {
    std::string error;
    double pictures_end = 0.0, sound_end = 0.0, last = 0.0;
    std::size_t pictures = 0, declared = 0;
    {   // the whole file once: how many pictures come out, and how long the sound is
        const auto reader = FilmReader::open(path, psx, error);
        if (!reader) {
            std::printf("FAIL %s: %s\n", path, error.c_str());
            return 1;
        }
        declared = reader->picture_count;
        FilmPicture picture;
        std::vector<std::int16_t> sound;
        bool more = true;
        while (more) {
            more = reader->next_picture(picture);
            if (more) {
                ++pictures;
                last = picture.at;
            }
            sound.clear();
            if (reader->rate != 0 && reader->next_sound(sound)) {
                sound_end += double(sound.size()) / reader->channels / reader->rate;
                more = true;
            }
        }
        pictures_end = last + last / double(std::max<std::size_t>(pictures, 2) - 1);
    }
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window* window = SDL_CreateWindow("check", 320, 240, 0);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    FilmPlayer player;
    player.set_volume(80);
    if (renderer == nullptr || !player.open(renderer, path, psx, error)) {
        std::printf("FAIL %s: %s %s\n", path, error.c_str(), SDL_GetError());
        return 1;
    }
    std::ofstream file(out, std::ios::binary);
    bool drawn = true;
    const auto shoot = [&] {
        SDL_RenderClear(renderer);
        drawn = drawn && player.texture() != nullptr;
        SDL_RenderTexture(renderer, player.texture(), nullptr, nullptr);
        SDL_Surface* got = SDL_RenderReadPixels(renderer, nullptr);
        SDL_Surface* rgba = got != nullptr ? SDL_ConvertSurface(got, SDL_PIXELFORMAT_RGBA32) : nullptr;
        for (int y = 0; rgba != nullptr && y < rgba->h; ++y) {
            file.write(static_cast<const char*>(rgba->pixels) + y * rgba->pitch, rgba->w * 4);
        }
        SDL_DestroySurface(got);
        SDL_DestroySurface(rgba);
    };
    const bool sounding = player.sounding();
    const Uint64 start = SDL_GetTicksNS();
    const auto run = [&](double seconds) {
        const Uint64 from = SDL_GetTicksNS();
        while (!player.ended() && double(SDL_GetTicksNS() - from) / 1e9 < seconds) {
            player.tick();
            SDL_Delay(8);
        }
        return double(SDL_GetTicksNS() - from) / 1e9;
    };
    const double first = run(1.0);
    const double at_first = player.position();
    shoot();
    player.jump(player.seconds() / 2.0);
    Uint64 from = SDL_GetTicksNS();
    while (player.jumping()) {
        player.tick();
    }
    const double jump_middle = double(SDL_GetTicksNS() - from) / 1e9;
    run(0.3);
    shoot();
    player.jump(player.seconds() - 1.5);
    while (player.jumping()) {
        player.tick();
    }
    run(0.5);
    shoot();
    const double rest = run(10.0) + 0.5;
    const bool on_time = std::fabs(rest - 1.5) < 0.25 && std::fabs(at_first - first) < 0.2;
    const bool together = sound_end == 0.0 || std::fabs(sound_end - pictures_end) < 0.35;
    const bool ok = drawn && player.ended() && on_time && together && pictures == declared;
    std::printf("%s %s %dx%d %.2fs pictures %zu/%zu end %.2f sound end %.2f %s after 1 s at %.2f, jump %.2f s, last 1.5 s took %.2f, run %.1f s\n", ok ? "ok  " : "LOOK", path, player.width(),
                player.height(), player.seconds(), pictures, declared, pictures_end, sound_end, sounding ? "sound" : "silent", at_first, jump_middle, rest,
                double(SDL_GetTicksNS() - start) / 1e9);
    player.close();
    SDL_Quit();
    return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 5 && std::strcmp(argv[1], "compare") == 0) {
        return compare(argv[2], argv[3], argv[4]);
    }
    if (argc == 5 && std::strcmp(argv[1], "sofdec") == 0) {
        return compare_sofdec(argv[2], argv[3], argv[4]);
    }
    if (argc == 5 && std::strcmp(argv[1], "play") == 0) {
        return play(std::strcmp(argv[2], "psx") == 0, argv[3], argv[4]);
    }
    std::fprintf(stderr, "see the top of check.cpp\n");
    return 2;
}
