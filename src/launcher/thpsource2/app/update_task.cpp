// THPSource2 launcher: the update notice's one web request (update_task.hpp).
#include "update_task.hpp"

#include "game_files.hpp"
#include "platform.hpp"
#include "update_check.hpp"

#include <fstream>
#include <filesystem>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace thpsource2 {

namespace fs = std::filesystem;

std::shared_ptr<UpdateCheck> UpdateCheck::start(const std::string& repository_url, const std::string& running_tag) {
    auto check = std::make_shared<UpdateCheck>();
    // the thread owns a share of the check, so it may outlive the window; it only ever writes through finish()
    std::thread([check, repository_url, running_tag] {
        const fs::path curl = system_program("curl.exe");   // Windows 10 1803 and later ship it, as the texture upscaler's download already relies on
        std::error_code ec;
        if (!fs::is_regular_file(curl, ec)) {
            check->finish(State::Failed, {});
            return;
        }
        // HEAD of <repository>/releases/latest, not followed: GitHub answers 302 with the release's own page as the address, and curl writes that address out.
        // A repository with no release answers with its releases list instead, a missing one with 404 (an empty address). --ssl-no-revoke: Windows' certificate
        // revocation lookup fails behind some proxies and antivirus filters, and a check that silently never works is worse than one that skips it; the answer
        // only ever decides whether a notice shows, and the notice opens an address of the launcher's own, never one from the network.
        const std::vector<std::string> arguments = {"--silent", "--head", "--ssl-no-revoke", "--proto", "=https", "--connect-timeout", "5", "--max-time", "10",
                                                    "--user-agent", "THPSource2/" + running_tag, "--output",
#ifdef _WIN32
                                                    "NUL",
#else
                                                    "/dev/null",
#endif
 "--write-out", "%{redirect_url}",
                                                    repository_url + "/releases/latest"};
        std::string location, error;
        const long code = run_process(curl, arguments, curl.parent_path(), {},
                                      [&location](const std::string& line) {
                                          if (location.empty()) {
                                              location = line;
                                          }
                                      },
                                      nullptr, error);
        if (code != 0 || !error.empty()) {
            check->finish(State::Failed, {});
            return;
        }
        const std::optional<std::string> tag = update::tag_from_redirect(location, repository_url);
        if (!tag) {
            check->finish(State::NoRelease, {});
            return;
        }
        const bool newer = update::is_newer(*tag, running_tag);
        check->finish(newer ? State::Newer : State::Current, *tag);
        if (!newer) {
            return;
        }
        // the notes: the API's page for that release (unauthenticated requests are limited to 60 an hour for an address, and only a newer release asks)
        const auto ask = [&curl, &running_tag](const std::string& api) {   // the answer, or nothing
            std::string json;
            std::string api_error;
            const std::vector<std::string> api_arguments = {"--silent", "--fail", "--ssl-no-revoke", "--proto", "=https", "--connect-timeout", "5", "--max-time", "15",
                                                            "--user-agent", "THPSource2/" + running_tag, "--header", "Accept: application/vnd.github+json", api};
            if (api.empty() || run_process(curl, api_arguments, curl.parent_path(), {}, [&json](const std::string& line) { json += line + "\n"; }, nullptr, api_error) != 0) {
                json.clear();
            }
            return json;
        };
        if (const std::optional<update::Release> release = update::parse_release(ask(update::api_url(repository_url, *tag)), *tag)) {
            check->finish_release(*release);
        }
        // and every release's, for the change log and the notice's "See all N updates"
        if (std::vector<update::LogEntry> log = update::parse_release_list(ask(update::list_url(repository_url))); !log.empty()) {
            check->finish_log(std::move(log));
        }
    }).detach();
    return check;
}

std::shared_ptr<UpdateCheck> UpdateCheck::answered(State state, const std::string& latest_tag, const std::optional<update::Release>& release) {
    auto check = std::make_shared<UpdateCheck>();
    check->finish(state, latest_tag);
    if (release) {
        check->finish_release(*release);
    }
    return check;
}

UpdateCheck::State UpdateCheck::state() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return state_;
}

std::string UpdateCheck::latest() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return latest_;
}

std::optional<update::Release> UpdateCheck::release() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return release_;
}

std::shared_ptr<const std::vector<update::LogEntry>> UpdateCheck::log() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return log_;
}

void UpdateCheck::finish_log(std::vector<update::LogEntry> log) {
    const std::lock_guard<std::mutex> guard(lock_);
    log_ = std::make_shared<const std::vector<update::LogEntry>>(std::move(log));
}

void UpdateCheck::finish_release(const update::Release& release) {
    const std::lock_guard<std::mutex> guard(lock_);
    release_ = release;
}

void UpdateCheck::finish(State state, const std::string& latest_tag) {
    const std::lock_guard<std::mutex> guard(lock_);
    state_ = state;
    latest_ = latest_tag;
}

// ---- the install ----

fs::path UpdateInstall::staging(const fs::path& install_folder) {
    return install_folder / "Data" / "Update";
}

void UpdateInstall::discard(const fs::path& install_folder) {
    std::error_code ec;
    const fs::path folder = staging(install_folder);
    fs::remove_all(folder / "unpack", ec);
    fs::remove(folder / update::kPackageName, ec);
    fs::remove(folder / update::kChecksumName, ec);
    fs::remove(folder / update::kScriptName, ec);
    fs::remove(folder / "curl.txt", ec);
    fs::remove(folder, ec);   // only when it is empty (failed.txt, the updater's own note, stays until the launcher has shown it)
}

std::shared_ptr<UpdateInstall> UpdateInstall::start(const std::string& repository_url, const update::Release& release, const fs::path& install_folder) {
    auto install = std::make_shared<UpdateInstall>();
    install->tag_ = release.tag;
    install->install_ = install_folder;
    install->total_ = release.zip_size;
    std::thread([install, repository_url, release, install_folder] {
        const fs::path folder = staging(install_folder);
        const fs::path zip = folder / update::kPackageName;
        const fs::path checksum_file = folder / update::kChecksumName;
        std::error_code ec;
        discard(install_folder);
        fs::create_directories(folder, ec);
        const fs::path curl = system_program("curl.exe");
        const fs::path tar = system_program("tar.exe");
        if (!fs::is_regular_file(curl, ec) || !fs::is_regular_file(tar, ec)) {
#ifdef _WIN32
            install->finish(State::Failed, "curl.exe or tar.exe is missing from Windows (both come with Windows 10 1803 and later).");
#else
            install->finish(State::Failed, "The update needs curl and tar: install them with your package manager, or download the release.");
#endif
            return;
        }
        if (!fs::is_directory(folder, ec)) {
            install->finish(State::Failed, "Cannot write in " + utf8_of(folder) + ". Is the folder read-only?");
            return;
        }
        auto fail = [&](const std::string& why) {
            const bool cancelled = install->cancel_;
            std::error_code remove_ec;
            fs::remove(zip, remove_ec);
            fs::remove(checksum_file, remove_ec);
            fs::remove_all(folder / "unpack", remove_ec);
            install->finish(State::Failed, cancelled ? "Canceled." : why);
        };
        // curl needs --location: a release asset is served from another host. --proto-redir keeps every hop on https
        const std::vector<std::string> common = {"--location", "--fail", "--silent", "--show-error", "--ssl-no-revoke", "--proto", "=https", "--proto-redir", "=https",
                                                 "--connect-timeout", "10", "--retry", "2", "--user-agent", "THPSource2/" + release.tag};
        // 1. the checksum file, a few dozen bytes
        {
            std::vector<std::string> arguments = common;
            arguments.insert(arguments.end(), {"--max-time", "30", "--output", utf8_of(checksum_file), update::asset_url(repository_url, release.tag, update::kChecksumName)});
            std::string said, run_error;
            const long code = run_process(curl, arguments, folder, {}, [&said](const std::string& line) { said = line; }, nullptr, run_error);
            if (code != 0) {
                fail("This release has no checksum file to check the download against" + (said.empty() ? std::string() : " (" + said + ")") + ".");
                return;
            }
        }
        std::string expected;
        {
            std::ifstream in(checksum_file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            const std::optional<std::string> hash = update::checksum_from_file(text.str(), update::kPackageName);
            if (!hash) {
                fail(std::string("The release's ") + update::kChecksumName + " is not a checksum of " + update::kPackageName + ".");
                return;
            }
            expected = *hash;
        }
        // 2. the package, with the bar fed by the size of the file as it grows (run_isolated asks every half second whether to go on: a cancel ends curl)
        {
            std::vector<std::string> arguments = common;
            arguments.insert(arguments.end(), {"--max-time", "1800", "--output", utf8_of(zip), update::asset_url(repository_url, release.tag, update::kPackageName)});
            std::string run_error;
            const long code = run_isolated(curl, arguments, folder, {}, folder / "curl.txt",
                                           [&install, &zip] {
                                               // the size through an open handle: Windows' directory entry (fs::file_size) stays at 0 while curl holds the file open
                                               std::ifstream growing(zip, std::ios::binary | std::ios::ate);
                                               const std::streamoff size = growing ? static_cast<std::streamoff>(growing.tellg()) : 0;
                                               install->done_ = size > 0 ? static_cast<std::uint64_t>(size) : 0;
                                               return !install->cancel_;
                                           },
                                           run_error);
            std::string said;
            {
                std::ifstream log(folder / "curl.txt");
                for (std::string line; std::getline(log, line);) {
                    if (!line.empty()) {
                        said = line;
                    }
                }
            }
            if (code != 0) {
                fail("The download failed (" + (run_error.empty() ? "curl exit " + std::to_string(code) : run_error) + (said.empty() ? std::string() : ": " + said) + "). Is the PC online?");
                return;
            }
        }
        std::error_code size_ec;
        const std::uintmax_t size = fs::file_size(zip, size_ec);
        if (size_ec || size == 0 || (release.zip_size != 0 && size != release.zip_size)) {
            fail("The download is " + std::to_string(size_ec ? 0 : size) + " bytes, the release lists " + std::to_string(release.zip_size) + ".");
            return;
        }
        install->done_ = size;
        if (install->cancel_) {
            fail("Canceled.");
            return;
        }
        if (sha256_file(zip) != expected) {
            fail("The download does not match the release's checksum, so it was thrown away. Try again, or download it from the release page.");
            return;
        }
        // 3. unpack: a package holds one folder (thpsource2-win64, thpsource2-linux-x86_64) with the launcher, Build and Licenses in it
        install->finish(State::Unpacking, {});
        const fs::path unpack = folder / "unpack";
        fs::create_directories(unpack, ec);
        std::string run_error;
        // names in the working folder, not full paths: Windows' tar.exe cannot open a path with letters outside the system's code page
        const long code = run_process(tar, {"-xf", utf8_of(zip.filename()), "-C", utf8_of(unpack.filename())}, folder, {}, nullptr, nullptr, run_error);
        const fs::path release_root = unpack / update::kPackageFolder;
#ifdef _WIN32
        const char* const needed[] = {"THPSource2.exe", "Build/opentony.exe", "Build/SDL3.dll"};
#else
        const char* const needed[] = {"THPSource2", "Build/opentony", "Build/opentony_standalone.so", "Build/libSDL3.so.0"};
#endif
        bool complete = code == 0;
        for (const char* file : needed) {
            complete = complete && fs::is_regular_file(release_root / file, ec);
        }
        if (!complete) {
            fail("The download could not be unpacked (" + (run_error.empty() ? "tar exit " + std::to_string(code) : run_error) + "), or it is not a THPSource2 release.");
            return;
        }
        // 4. the script
        std::ofstream script(folder / update::kScriptName, std::ios::binary | std::ios::trunc);
#ifdef _WIN32
        script << update::apply_script(release.tag);
#else
        script << update::apply_shell_script(release.tag);
#endif
        script.close();
        if (!script) {
            fail("Cannot write the updater script in " + utf8_of(folder) + ".");
            return;
        }
        install->finish(State::Ready, {});
    }).detach();
    return install;
}

UpdateInstall::State UpdateInstall::state() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return state_;
}

std::string UpdateInstall::error() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return error_;
}

void UpdateInstall::finish(State state, const std::string& error) {
    const std::lock_guard<std::mutex> guard(lock_);
    state_ = state;
    error_ = error;
}

bool UpdateInstall::apply(std::string& error) {
    if (state() != State::Ready) {
        error = "The update is not ready.";
        return false;
    }
    return start_batch(staging(install_) / update::kScriptName, std::to_string(current_process_id()), error);
}

}  // namespace thpsource2
