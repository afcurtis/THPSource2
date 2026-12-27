# The standalone's programs, shared by the Windows build (src/hooks/kits/CMakeLists.txt) and the native Linux build (src/linux/CMakeLists.txt): one list of
# sources per program and the reconstruction's compile options, so a file added to one platform's build is in the other's. Each build adds only what is its
# own (resources and system libraries on Windows; the POSIX layer of src/platform on Linux) and the files listed as Windows-only below.
#
# Include after setting OPENTONY_ROOT.

set(_kits "${OPENTONY_ROOT}/src/hooks/kits")
set(_hal "${OPENTONY_ROOT}/src/hal")
set(_launcher "${OPENTONY_ROOT}/src/launcher/thpsource2")

# The reconstruction compiles with signed overflow defined as the retail compiler's (two's complement wrap-around): the ported functions rely on it.
set(OPENTONY_KITS_RUNTIME_OPTIONS -fwrapv)

# Upstream zlib from the pinned source (re/config/zlib.yml), as a static library: it stands in for the retail executable's zlib 1.1.2 (0x004f9c80..0x004ffd39) in
# the zlib seams of the standalone (standalone_host.cpp) and pkr_asset.cpp (the PKR archive reader). An archive member that nothing references is not linked.
function(opentony_add_zlib source)
    if(NOT EXISTS "${source}/zlib.h")
        message(FATAL_ERROR "OPENTONY_ZLIB_SOURCE must contain zlib.h (re/config/zlib.yml; `tony hooks build` and `tony linux build` pass it)")
    endif()
    set(files adler32 compress crc32 deflate inflate infback inffast inftrees trees uncompr zutil)
    list(TRANSFORM files PREPEND "${source}/")
    list(TRANSFORM files APPEND ".c")
    add_library(opentony_zlib STATIC ${files})
    target_include_directories(opentony_zlib SYSTEM PUBLIC "${source}")
    target_compile_options(opentony_zlib PRIVATE -w)   # upstream code, built as shipped
endfunction()

# Phase 5.4a: opentony_standalone (.dll / .so), for a program with no retail image: the same Kits and the same host code (kit_dll.cpp with OPENTONY_STANDALONE)
# over EVERY native by retail address (standalone_kits_generated.cpp) and the seams (standalone_seams.cpp).
set(OPENTONY_STANDALONE_SOURCES
    "${_kits}/kit_dll.cpp"
    "${_kits}/standalone_kits_generated.cpp"
    "${_kits}/guest_arena.cpp"                      # 11b: the guest arena and the guest heap, docs/PORT64_AUDIT.md section 5
    "${_kits}/standalone_seams.cpp"
    "${_kits}/standalone_movie.cpp"
    "${_kits}/standalone_files.cpp"
    "${_kits}/standalone_pieces.cpp"                # custom park editor pieces from a mod (runtime/custom_pieces.hpp)
    "${_kits}/standalone_surfaces.cpp"
    "${_kits}/standalone_platform.cpp"
    "${_kits}/standalone_music.cpp"                 # the custom soundtrack (docs/LAUNCHER.md): the player's Bink files in Mods\Music for the level songs
    "${_kits}/xa_source.cpp"                        # the imported PSX songs (docs/PSX_ASSETS.md) for the music seam
    "${_kits}/standalone_options.cpp"               # the player's options (docs/LAUNCHER.md): the display, fog, colour, controller options
    "${_kits}/standalone_scores.cpp"                # the score file (docs/LAUNCHER.md, "Scores"): every finished run appended to OT_SCORES_FILE
    "${_kits}/standalone_cheats.cpp"                # which cheats are on, none in Arcade and the Split Screen, the banner (runtime/cheats.hpp)
    "${_kits}/standalone_stats.cpp"                 # the stats file (docs/LAUNCHER.md, "Stats"): every visit to a level appended to OT_STATS_FILE
    "${_kits}/standalone_trophies.cpp"              # the trophies earned in play (plans trophies.md): logged to OT_TROPHIES, queued for the card
    "${_kits}/standalone_challenge.cpp"             # the quick start's Goals Speed Run and Competition Session (docs/LAUNCHER.md, "Quick start")
    "${_kits}/standalone_thps4.cpp"                 # THPS4's own career in play (plans THPS4career.md): the goal icons, the prompt, the goals (runtime/thps4_career.hpp)
    "${_kits}/standalone_deck.cpp"                  # a deck of another skater or game on the board (plans PSXAssets.md A3)
    "${_kits}/standalone_new_skaters.cpp"           # the skaters of the THPS3 and THPS4 discs (plans PSXAssets.md A5)
    "${_kits}/standalone_style.cpp"                 # a skater's style of another game (plans PSXAssets.md A4)
    "${_kits}/standalone_moves.cpp"                 # the moves of the four games: the choice and the score tag (plans PSXAssets.md A7)
    "${_kits}/standalone_trick_list.cpp"            # the tricks of THPS3 and THPS4 behind THPS2's own (plans PSXAssets.md A6)
    "${_kits}/standalone_prompts.cpp"              # the buttons the game's texts name, by the device in use (plans LaunchFixes.md M4c)
    "${_kits}/standalone_pictures.cpp"             # the imported discs' loading pictures and pick-up models (plans PSXAssets.md A11)
    "${_kits}/standalone_level_set.cpp"             # the level set (plans thps1.md): OT_LEVEL_SET=thps1 writes THPS1's rows, gaps and banks (runtime/level_set.hpp)
    "${_kits}/standalone_split.cpp"                 # the launcher's Split Screen (docs/LAUNCHER.md, "Split Screen"): two players' launch and devices
    "${_kits}/standalone_gaps.cpp"                  # Arcade's GAP ATTACK (plans gapattack.md): the count, the gates' states, the gaps page
    "${_kits}/standalone_ride.cpp"                  # the ride of Arcade's Free Skate (plans golfcart.md): the golf cart's model file and controls (runtime/ride.hpp)
    "${_kits}/standalone_freelook.cpp"              # the free look's switches (runtime/free_look.hpp)
    "${_kits}/standalone_audio.cpp"
    "${_kits}/standalone_host.cpp"
    "${_kits}/standalone_boot.cpp"                  # 9: the cold boot
    "${_kits}/standalone_static_init_generated.cpp" # 9: scripts/static_init_transcribe.py
    "${_kits}/standalone_session.cpp"               # 9: the session recorder
    "${_kits}/standalone_scenario.cpp"              # 10f: a Warehouse scenario (the retail capture's frontend bootstrap, input and frame recorder)
    "${OPENTONY_ROOT}/src/capture/win32/shared_buffer.cpp"   # 10f: the capture's own frame writer, so the wire layout is the retail recorder's
    "${OPENTONY_ROOT}/src/hooks/mod_overlay.cpp"    # the loose-file overlay of 5.2, in front of the file backend (standalone_files.cpp)
    "${_launcher}/core/ini.cpp"                     # Arcade's Settings (kits/arcade_settings.hpp): THPSource2.ini read and written as the launcher does
    "${_launcher}/core/settings.cpp"
    "${_launcher}/core/bindings.cpp"                # the names of the keys and pad buttons, as the launcher shows them (standalone_thps4.cpp's prompt)
    "${_hal}/keymap.cpp"                            # (bindings.cpp needs it)
)

# Phase 5.4a: the program that holds the guest memory and runs the standalone
set(OPENTONY_SPIKE_SOURCES "${_kits}/standalone_spike.cpp" "${OPENTONY_ROOT}/src/hooks/oracle_script.cpp")

# Milestone 7c: the program's video (standalone_video.cpp), a recording layer over the HAL's SDL GL backend, SDL3 loaded at run time. Its own module, loaded by the
# spike. The diagnostics are a platform file, linked second (the Windows DLL's object order): OPENTONY_SPIKE_VIDEO_DIAG_WINDOWS (standalone_diag.cpp samples the
# game's thread with the Win32 thread API) or the Linux build's standalone_diag_stub.cpp. A target lists OPENTONY_SPIKE_VIDEO_MAIN, the diagnostics, then
# OPENTONY_SPIKE_VIDEO_SOURCES.
set(OPENTONY_SPIKE_VIDEO_MAIN "${_kits}/standalone_video.cpp")
set(OPENTONY_SPIKE_VIDEO_SOURCES
    "${_kits}/standalone_png.cpp"
    "${_kits}/standalone_texture_dump.cpp"
    "${_kits}/standalone_trophy_card.cpp"           # the card a trophy earned in play has (plans trophies.md T7)
    "${_hal}/video.cpp"
    "${_hal}/keymap.cpp"
    "${_hal}/sdl/sdl_loader.cpp"
    "${_hal}/sdl/sdl_window.cpp"
    "${_hal}/sdl/sdl_input.cpp"
    "${_hal}/sdl/sdl_audio.cpp"
    "${_hal}/audio.cpp"
    "${_hal}/movie_video.cpp"
    "${_hal}/sdl/sdl_video_gl.cpp"
    "${_hal}/sdl/sdl_video_gpu.cpp"
    "${_hal}/oracle/video_gpu.cpp"
)
set(OPENTONY_SPIKE_VIDEO_DIAG_WINDOWS "${_kits}/standalone_diag.cpp")   # the diagnostics (OT_DIAG, the launcher's Debug mode) and the sampling profiler (OT_PROFILE)
set(OPENTONY_SPIKE_VIDEO_DIAG_POSIX "${_kits}/standalone_diag_stub.cpp")

# Milestone 12: what a player starts. It writes the static-data image from THawk2.exe and unpacks ALL.PKR once, then runs opentony_spike.
set(OPENTONY_RUNNER_SOURCES "${OPENTONY_ROOT}/src/launcher/opentony_launcher.cpp" "${OPENTONY_ROOT}/src/assets/pkr_asset.cpp")

# THPSource2 (docs/LAUNCHER.md): the player's launcher, Dear ImGui on SDL3. The platform files are the build's own (app/platform.cpp and launcher.rc on Windows,
# app/platform_posix.cpp and the embedded resources on Linux) and go between OPENTONY_LAUNCHER_MAIN and OPENTONY_LAUNCHER_SOURCES (the Windows program's object order).
set(OPENTONY_LAUNCHER_MAIN "${_launcher}/app/main.cpp")
set(OPENTONY_LAUNCHER_SOURCES
    "${_launcher}/core/ini.cpp"
    "${_launcher}/core/settings.cpp"
    "${_launcher}/core/bindings.cpp"
    "${_launcher}/core/iso9660.cpp"
    "${_launcher}/core/chd.cpp"
    "${_launcher}/core/dreamcast_disc.cpp"
    "${_launcher}/core/neversoft_wad.cpp"
    "${_launcher}/core/deck_library.cpp"
    "${_launcher}/core/skater_model.cpp"
    "${_launcher}/core/film_library.cpp"
    "${_launcher}/core/media_files.cpp"
    "${_launcher}/core/song_library.cpp"
    "${_launcher}/core/music_index.cpp"
    "${_launcher}/core/psx_film.cpp"
    "${_launcher}/core/ps1_assets.cpp"
    "${_launcher}/core/psx6_convert.cpp"
    "${_launcher}/core/ps1_sound.cpp"
    "${_launcher}/core/game_files.cpp"
    "${_launcher}/core/inno_setup.cpp"
    "${_launcher}/core/zip_archive.cpp"
    "${_launcher}/core/lzma.cpp"
    "${_launcher}/core/digest.cpp"
    "${_launcher}/core/png.cpp"
    "${_launcher}/core/true_colour.cpp"
    "${_launcher}/core/vector_font.cpp"
    "${_launcher}/core/font_style.cpp"
    "${_launcher}/core/font_redraw.cpp"
    "${_launcher}/core/upscale.cpp"
    "${_launcher}/core/upscale_setup.cpp"
    "${_launcher}/core/trick_sets.cpp"
    "${_launcher}/core/update_check.cpp"
    "${OPENTONY_ROOT}/src/runtime/trick_database.cpp"
    "${OPENTONY_ROOT}/src/runtime/trick_combo_tables.cpp"
    "${OPENTONY_ROOT}/src/runtime/trick_list.cpp"
    "${OPENTONY_ROOT}/src/runtime/trick_list_thps1.cpp"
    "${OPENTONY_ROOT}/src/runtime/level_set.cpp"      # the THPS3/THPS4 levels' files, for core/neversoft_wad.cpp's import
    "${OPENTONY_ROOT}/src/runtime/thps4_goals.cpp"    # and THPS4's goals
    "${OPENTONY_ROOT}/src/runtime/thps4_lend.cpp"    # and the tricks they lend
    "${OPENTONY_ROOT}/src/runtime/thps4_standins.cpp"    # with this game's stand-ins
    "${OPENTONY_ROOT}/src/runtime/thps4_career.cpp"    # and what the saved goals are worth (launcher/thps4_progress.hpp)
    "${OPENTONY_ROOT}/src/runtime/thps4_contest.cpp"
    "${OPENTONY_ROOT}/src/runtime/thps1_data.cpp"
    "${_launcher}/app/upscale_command.cpp"
    "${_launcher}/app/upscale_task.cpp"
    "${_launcher}/app/update_task.cpp"
    "${_launcher}/app/film_reader.cpp"      # the Movies page's films; links opentony_movie_source (FFmpeg for THPS2's)
    "${_launcher}/app/film_player.cpp"
    "${_launcher}/app/song_player.cpp"
    "${_launcher}/app/trophies_page.cpp"
    "${_hal}/keymap.cpp"
    "${_launcher}/app/build_stamp.cpp"
)
include("${CMAKE_CURRENT_LIST_DIR}/opentony_font_hints.cmake")   # OPENTONY_FONT_HINTS_INCLUDE: the launcher's targets add it
# build_stamp.cpp holds __DATE__/__TIME__ (the launcher's bottom-left corner): it recompiles whenever any launcher source or header changes,
# so the stamp is the time the launcher's code was last built.
file(GLOB_RECURSE _launcher_stamp_inputs CONFIGURE_DEPENDS "${_launcher}/*.cpp" "${_launcher}/*.hpp" "${_launcher}/*.h")
list(REMOVE_ITEM _launcher_stamp_inputs "${_launcher}/app/build_stamp.cpp")
set_source_files_properties("${_launcher}/app/build_stamp.cpp" PROPERTIES OBJECT_DEPENDS "${_launcher_stamp_inputs}")

# Dear ImGui from the pinned source (re/config/imgui.yml)
function(opentony_add_imgui source sdl3_include)
    if(NOT EXISTS "${source}/imgui.h")
        message(FATAL_ERROR "OPENTONY_IMGUI_SOURCE must contain imgui.h (re/config/imgui.yml; `tony hooks build` and `tony linux build` pass it)")
    endif()
    add_library(opentony_imgui STATIC
        "${source}/imgui.cpp"
        "${source}/imgui_draw.cpp"
        "${source}/imgui_tables.cpp"
        "${source}/imgui_widgets.cpp"
        "${source}/backends/imgui_impl_sdl3.cpp"
        "${source}/backends/imgui_impl_sdlrenderer3.cpp"
    )
    target_include_directories(opentony_imgui SYSTEM PUBLIC "${source}" "${source}/backends" "${sdl3_include}")
    target_compile_definitions(opentony_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
    target_compile_options(opentony_imgui PRIVATE -w)   # upstream code, built as shipped
endfunction()

unset(_kits)
unset(_hal)
unset(_launcher)
