// What the program hosting the runtime asks of it, kept apart from the ported game code: every value is the game's own behaviour until a host sets it (the
// standalone does from the player's options, standalone_options.cpp). Gates and scenarios never set one.
#pragma once

#include "button_prompts.hpp"
#include "moves_presets.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace opentony::runtime {

struct HostOptions {
    // Fixes of the retail game's own mistakes, the kind a player never chooses (OT_RETAIL_FIXES: the launcher always sets it, as it does OT_VEHICLE_SOUND_FIX; unset, as in
    // every gate and scenario, the game is retail's). Each use names the mistake it corrects.
    bool retail_fixes = false;
    // Adds OpenTony's missing punctuation and arrow glyphs to 64-bit standalone fonts (OT_EXTENDED_FONT_CHARACTERS).
    bool extended_font_characters = false;
    // The park editor has no piece limit (OT_PARK_UNLIMITED: the launcher always sets it; unset, as in every gate and scenario, retail's): the game's heap block is
    // kParkUnlimitedHeap instead of 6 MB (CoreKit::init_at_start), the generator's node ring kParkUnlimitedRing times retail's (GenObjs), the zone room is what is left of 40,000 objects
    // (LevelGen::zone_room), and the editor's budget bar and its warning are not drawn (LevelEditor::ui_draw, refresh_budget). The rest of the extended
    // editor (its own park format, sizes) is park_extended.hpp.
    bool park_unlimited = false;
    // Cheats belong to Classic Mode (docs/plans Cheats.md; set for Arcade Mode and the launcher's Split Screen): no pause code does anything (BitKit::cheat_code) and every
    // cheat reads as off (Career::get_cheat); the host puts what a save or an earlier screen left back to off at every poll (kits' standalone_cheats.cpp)
    bool cheats_off = false;
    // The game's Cheats menu has every cheat (OT_CHEATS_MENU, set by the launcher; never with cheats_off): below retail's 17 rows those that only a pause code reaches, and the
    // one-time ones, which ask before they change the career (options_controls.cpp). It opens with nothing earned
    bool cheats_menu = false;
    // A one-time cheat's code was accepted (cheats.hpp: the Id's number), and whether in the pause menu (false: the main or the Cheats menu): it has no state to see it by, and the run it was used in does not count
    void (*cheat_used)(int id, bool in_level) = nullptr;
    // The launcher's cheats and Unlock all cheats (cheat_choice.hpp Layer; standalone_cheats.cpp). cheats_listed: a bit a cheat of the game's 17 that is listed by its name
    // though the career has not earned it (Career::cheat_unlocked); the save image's earned bytes stay as they are. The calls, null in every gate:
    //   career_replaced  the save image was made anew or a loaded one applied, and the original has cleared its cheat words
    //   cheats_chosen    the game's Cheats menu was left, or a button of a pause code pressed
    //   career_write     around the writing of a career file: false before, true after
    std::uint32_t cheats_listed = 0;
    void (*career_replaced)() = nullptr;
    void (*cheats_chosen)() = nullptr;
    void (*career_write)(bool done) = nullptr;
    bool unlock_movies = false;   // the movie list (OptionsScreen::movie_unlocked) offers every movie that exists, not only those the career has earned
    bool disable_controls = false;   // Options > Player and Display controls (the pad and key mapping screens) are greyed and answer with the error sound: the player's launcher has its own
    // The main menu wheel's Multiplayer entry (row 0, answer 0x27, the network lobby) is dimmed and answers with the error sound: retail's own state for it with no second
    // pad (MainMenu::poll_to, wheel_update). The network game does not work; the launcher has the Split Screen.
    bool disable_multiplayer = false;
    bool disable_display = false;   // Options > Display Options (trick tips, score display) is greyed and answers with the error sound: the launcher's HUD options have them
    // The cameras the view toggle goes round: 2, the game's close and far; 6 (OT_CAMERA_VIEWS), those, three more framings (core_display.cpp,
    // kExtraCameras) and First person (first_person.hpp).
    int camera_views = 2;
    // The camera drawn this frame, 1..camera_views (0: none, a menu or split screen), set by the level's viewport set-up (core_display.cpp) and read and cleared
    // by the video layer's Debug mode counter (standalone_options.cpp ot_standalone_camera_shown)
    int camera_shown = 0;
    int default_camera = 0;       // the in-level camera the game starts each level on: 0 its first position, 1 the second (the one the pad's view toggle switches to), 2..5 the extra ones
    // Remember last used camera (OT_REMEMBER_CAMERA): told the camera the player chose with the view button in single-screen play (camera_choice.hpp chosen, which
    // also makes it default_camera); the host writes it for the launcher's next launch. Null: the game's own, each level on default_camera
    void (*camera_chosen)(int camera) = nullptr;
    // Button prompts (OT_BUTTON_ICONS, standalone_prompts.cpp; names and pictures: button_prompts.hpp). Null, as in every gate: each text is retail's and Arcade's menus
    // have no line of buttons.
    //   prompt_line   a line about to be measured or drawn, with the keys it names put for the device in use; true when it changed (FontTools)
    //   prompt_token  what does `action` for a player (0, 1; -1 whoever pressed last): a picture's character, a key's name, or nothing when no button does
    //   prompt_symbol the picture for a letter of the trick screens' symbol fonts (trick_menu.cpp trick_button_glyphs), -1 to leave the glyph
    bool (*prompt_line)(std::string& text) = nullptr;
    std::string (*prompt_token)(prompts::Action action, int player) = nullptr;
    int (*prompt_symbol)(std::uint32_t character) = nullptr;
    //   prompt_arrow  the picture's character of one way of the d-pad (0 up, 1 down, 2 left, 3 right), for the pad of player one
    std::string (*prompt_arrow)(int way) = nullptr;
    // The right face button as Back in the menus (kits' menu_back.hpp, OT_MENU_BACK): what the game tells the input poll. pad_circle_job: a screen up has a use of its own for
    // the button (the career level select's goals, a created skater's load, the deck shop's trucks), set each frame to a few polls and counted down by them; editor_menu: one
    // of the park editor's menus is up
    int pad_circle_job = 0;
    bool editor_menu = false;
    // What the host asks of the level in play, answered by the front end's update (FrontScreens::update) at its next frame; the game's own behaviour with none:
    //   1 pause: puts up the pause menu as the Start button does, for both pads (a riding player's controller went away: standalone_platform.cpp)
    //   2 retry: pause, then take the pause menu's Retry choice on its first frame (the retry hotkey), so the pause set-up and tear-down are retail's own
    //   3 retry, menu up (set by the update itself)
    int request = 0;
    // The next-track hotkey (standalone_platform.cpp, A3b): the front end's update moves the music on as the sound page's track line does (0x004abcb0 with 1) at its
    // next frame in a level, whatever is up
    bool next_track = false;
    // The launcher's quick start (OT_QUICK_START): the player is kept out of anything that writes the save file or leads back to the shell. The end-of-run menu's Update
    // save file, Save Career and Spend Some Cash lines and the replay menus' Save Replay are greyed (CMenu's own "cannot be chosen", the cursor passes over them), the
    // career's "Save Career?" questions after an unlock message are answered No without being asked, and the pause menu has a Quit line: Quit there or on the end-of-run
    // menu, once confirmed, sets quit_to_launcher, and the host ends the program at its next poll (the launcher comes back, as with the Quit hotkey).
    bool quick_play = false;
    bool quit_to_launcher = false;
    // The quick start's Level Select (the end-of-run menu's line): a list of the levels in the menu's own font (FrontScreens status kStatusQuickLevels, the game's names from
    // its level table), the current one under the cursor. quick_levels has bit L set for each level L offered (the host's choice: a Goals Speed Run offers only the levels
    // with goals); 0 keeps the line greyed (the Split Screen). The chosen level goes to quick_next_level and the menu takes retail's Level Select way out of the level
    // (the shell's level select, which the host passes over as at the start, answering that level with everything else the launcher set: mode, skater, tricks, weather).
    std::uint32_t quick_levels = 0;
    int quick_next_level = -1;
    // Arcade Mode (OT_ARCADE, plans ArcadeMode.md): a quick start whose home is an in-level menu (FrontScreens status kStatusArcade) over the level, the skater idling
    // under it. arcade_menu asks for that menu at the next frame of play (FrontScreens::update, case 0); the host sets it at the boot. Off: the game is the quick start.
    bool arcade = false;
    bool arcade_menu = false;
    bool arcade_release = false;   // the menu closed into play: the skater's pad stays cleared until every button is let go (the choosing press is not an ollie)
    // The skater sees no pad while an Arcade menu is up (or arcade_release): CoreKit::game_input_update copies both players' blocks here and clears them, and the
    // front end's update puts the copy back for its own read only (FrontScreens::update). arcade_pad_kept: the copy is this frame's
    static constexpr std::uint32_t kArcadePadBytes = 2 * 0x16c;
    std::uint8_t arcade_pad[kArcadePadBytes] = {};
    bool arcade_pad_kept = false;
    // The run Arcade plays (0 free skate, 1 single session, 2 goals speed run, 3 competition, 4 career, 5 gap attack; standalone_options.cpp QuickMode) and the mode its next level select
    // takes (-1 the same): the level list sets quick_next_mode with quick_next_level
    int arcade_mode = 0;
    int quick_next_mode = -1;
    // The menu camera (standalone_options.cpp arcade_each_poll): the picture's centre moved right by this share of half its width, in percent, so the skater stands
    // beside the menu (RenderKit::view_matrices adds it to the GTE's x offset); 0 the game's
    int view_shift_percent = 0;
    // The skater's turn under an Arcade menu (A3b), 12-bit (0x1000 a turn) about its up axis: facing the camera, a little to its own left. Only the model drawn turns
    // (CoreKit::game_display); the facing the physics and the camera read is held as it was, so the camera keeps its shot
    static constexpr int kArcadeTurn = 0x800 - 0x140;
    // The menu's view is up (standalone_options.cpp arcade_each_poll): the Arcade menu, or a level list opened from it; not CHANGE LEVEL's list from a run, which
    // keeps the run's camera and skater as paused
    bool arcade_menu_view = false;
    // CHANGE LEVEL's modes list (A10, the main menu's status 0x41 with the mode lines alone) is up: like its level list, it keeps the run's camera and skater
    bool arcade_modes_list = false;
    // Arcade's home (A3b): New York with the main menu, at the boot and after ARCADE MENU (which reloads it). The sky there is clear at the PC clock's hour; a run takes
    // the launcher's time and weather (standalone_options.cpp arcade_each_poll). A level list's choice ends it
    bool arcade_home = false;
    // Arcade's menu music (standalone_options.cpp arcade_menu_music): a song the home's load starts is paused at once
    // (AudioGame::redbook_play), so the loading screen stays quiet until the menu's own music plays
    bool arcade_hold_music = false;
    // Set by arcade_menu_music around its front end bank swap: a one-shot of the bank closed that is still playing plays to its end (standalone_audio.cpp keep_one_shots)
    bool arcade_bank_swap = false;
    // Arcade's home: no looping sound starts before this time (standalone_clock_micros), set to 1 s after the menu's view comes up (standalone_options.cpp
    // arcade_each_poll; standalone_audio.cpp play_sound). New York's start script plays loop 240 and kills it a few frames later, which at a high frame rate lands just
    // after the menu opens: a low burp in the quiet home
    std::uint64_t arcade_loops_after = 0;
    // A level list's TO BEAT line (mode as arcade_mode, level 0..12): the host reads its score file; null, no line
    std::string (*arcade_to_beat)(int mode, int level) = nullptr;
    // Arcade's Settings (A4; standalone_options.cpp, kits/arcade_settings.hpp): the menu's row `row` (0 the first shown) after a step of `direction` (-1, 0, +1) of it;
    // empty past the last row. Null: no Settings (the line stays greyed). arcade_settings_close writes THPSource2.ini when a value changed. The values apply from the
    // next level that loads, never to the level on screen.
    std::string (*arcade_setting)(int row, int direction) = nullptr;
    bool (*arcade_setting_off)(int row) = nullptr;   // a greyed row (STYLE for a one-style skater): in place, skipped
    void (*arcade_settings_close)() = nullptr;
    // A level list's pick (A4): the Settings' RANDOM rows drawn for it; true when its skater, style, time or weather differ from the level loaded, so even the same
    // level and mode load again (no Retry in place)
    bool (*arcade_pick)(int level) = nullptr;
    // CAREER (A11; standalone_challenge.cpp, kits/arcade_career.hpp): a level's state in its chain, 0 locked, 1 open, 2 complete (every goal got). Null (the 32-bit
    // build): no CAREER line
    int (*arcade_career_state)(int level) = nullptr;
    // CAREER's THPS4 page (plans THPS4career.md F6): its locked levels are bought with goal points. 0: not for sale now, 1: it is, ask, 2 (`confirmed`): bought.
    // arcade_career_asking: the level pressed once (the lines under the list ask for the second press), -1 none
    int (*arcade_career_buy)(int level, bool confirmed) = nullptr;
    int arcade_career_asking = -1;
    // The deck of another game or skater on a player's board (plans PSXAssets.md A3; standalone_deck.cpp): given the board picture the load is about to read
    // ("s2gXXXXX.bmp" of `character`'s deck) for player `slot`, puts in its place a name of 12 characters that the file backend serves, or leaves it
    void (*board_picture)(std::uint32_t slot, std::uint32_t character, char (&name)[16]) = nullptr;
    // The style of another game on a player's skater (plans PSXAssets.md A4; standalone_style.cpp): true with the model's name (at most 8 characters, its .psx and
    // .psh served by the file backend) that player `slot`'s `character` takes in place of the row's; asked wherever the row's name was (Skater_SelectModelName)
    bool (*style_model)(std::uint32_t slot, std::uint32_t character, char (&name)[16]) = nullptr;
    // The imported discs' loading pictures and pick-up models (plans PSXAssets.md A11; standalone_pictures.cpp; null: the game's own). loading_picture: true with
    // the level's own game's picture, toned for the rules' light text (a `checklist`'s in its own colours, checklist_light set; a name the file backend serves) and whether its titles and goals are drawn in (no lines over it). level_items, at a level's
    // load: the power-up kinds (a bit each) its own game has models for, `name` the items file to load for them ("" : none, or the THPS3 set's own)
    bool (*loading_picture)(std::int32_t level, bool park, bool checklist, char (&name)[16], bool& own_text) = nullptr;
    std::uint32_t (*level_items)(std::int32_t level, char (&name)[16]) = nullptr;
    // The moves of other games (plans PSXAssets.md A7; moves.hpp, standalone_moves.cpp): the switches in play, whose numbers they go by, and a text in the game's
    // memory for a trick's name. THPS2's own in every gate, Classic Mode and Quick Start
    std::uint32_t move_bits = moves::kThps2;
    int moves_game = 2;
    int physics_game = 2;     // whose speed and jump (moves_numbers.hpp, X1)
    std::uint32_t (*moves_text)(const char* text) = nullptr;
    // The merged trick list (plans PSXAssets.md A6; trick_list.hpp, standalone_trick_list.cpp): the size of the TRICKS.BIN served when a set holds an imported trick,
    // 0 the game's own file, whose offsets are signed words; the merged one's are unsigned (trick_offset). wide_animations: the SK2ANIM.PSX served has more than
    // 256 animations, which the replay's 8 bits and the pose cache's byte do not hold. extra_animations: numbers to keep at a level's load though no trick of the
    // players names them (a move's: trick_list.hpp kMoveAnimations, by moves.hpp's Animation), 0 none. before_animations: asked just before a level loads SK2ANIM.PSX, for
    // the moves on it (standalone_moves.cpp)
    std::uint32_t tricks_image = 0;
    bool wide_animations = false;
    std::uint16_t extra_animations[8] = {};
    void (*before_animations)() = nullptr;
    // The goals checklist now loading is written in light over a see-through dark panel, the picture in its own colours (standalone_pictures.cpp; the THPS3 and THPS4 sets'):
    // the goal font and the strike-out are then the files kLightGoalFont and kLightStrike, which the backend serves. The game's own checklist: dark on its paper, no panel
    static constexpr const char* kLightGoalFont = "otgoal.fnt";
    static constexpr const char* kLightStrike = "otscrib.bmp";
    bool checklist_light = false;
    bool picture_has_text = false;       // the picture now up has its lines drawn in: none over it, on the loading screen or the goals screen after it
    std::uint32_t items_region = 0xff;   // `name`'s PSX region while the level is loaded
    std::uint32_t items_kinds = 0;
    std::uint32_t arcade_medal_images[3] = {0, 0, 0};   // the medal pictures (S2MEDAL1..3.BMP: gold, silver, bronze) of PROGRESS and THPS4's contests, made when first drawn, deleted with the level's panels (CoreKit::init_cleanup)
    // Settings' live home (2026-12-11): the time and weather show at once (the host's arcade_setting); a new skater or style needs the home reloaded:
    // arcade_settings_skater is true while the one chosen is not the one on screen. arcade_reopen_settings: the reload's first frame opens Settings on that
    // row (-1 the main menu; with arcade_reopen_main, the main menu on SETTINGS). arcade_open_levels: a goal screen's Back in Arcade: home at the level's
    // first frame (QUIT's trip, FrontScreens::arcade_line_go)
    bool (*arcade_settings_skater)() = nullptr;
    int arcade_reopen_settings = -1;
    bool arcade_reopen_main = false;
    int arcade_home_list = -1;   // the mode whose level list the home opens in after a level (the end menu's CHANGE LEVEL, FrontScreens::arcade_line_go); -1: the Arcade menu on CAREER
    bool arcade_open_levels = false;
    // Arcade's results screen and free skate card (A6; standalone_scores.cpp, kits/arcade_results.hpp). arcade_results_open: a finished run's results are waiting
    // (the host held it), and the screen is built; the front end asks at the end-of-run and heat menus. arcade_card_open: a free skate's card for the visit (30 s or
    // more skated). arcade_results_lines: the screen's text this frame, in the 512 x 240 menu space. arcade_results_input: letter steps (up and down), cursor steps
    // (left and right) and a select or back; true when the screen is done (the run is written, with the initials chosen). Null (the 32-bit build, every gate):
    // retail's statistics screen.
    struct ArcadeText {
        std::string text;
        std::int32_t x = 0x100;
        std::int32_t y = 0;
        std::uint32_t scale = 0x100;
        std::uint8_t r = 0x7a, g = 0x7a, b = 0x7a;
        std::uint8_t justify = 0;
        bool pulse = false;
        bool grow = false;   // its size pulses (the results screen's initials entry: the letter under the cursor)
        std::uint8_t medal = 0;   // 1 bronze .. 3 gold: the game's medal picture before the text (a THPS4 career contest's)
    };
    bool (*arcade_results_open)() = nullptr;
    bool (*arcade_card_open)() = nullptr;
    void (*arcade_results_lines)(std::vector<ArcadeText>& out) = nullptr;
    bool (*arcade_results_input)(int letter, int cursor, bool done) = nullptr;
    bool (*arcade_results_entry)() = nullptr;   // the initials entry is open (the letter and cursor sounds play only then); null: never
    // Arcade's PROGRESS (standalone_challenge.cpp, kits/arcade_progress.hpp): the skaters its page goes through (the Settings' skaters) and the loaded one's place
    // among them; a skater's page, the skater `index` of `count`. Null (the 32-bit build): PROGRESS greyed
    void (*arcade_progress_skaters)(std::vector<int>& skaters, int& start) = nullptr;
    void (*arcade_skater_lines)(int skater, int index, int count, std::vector<ArcadeText>& out) = nullptr;
    // Arcade's menu says a career's progress is not being saved; the goals screen after a CAREER run says a cheat kept it from counting. Null, or a null text: nothing
    const char* (*arcade_notice)() = nullptr;
    const char* (*arcade_run_note)() = nullptr;
    // The pointer for the in-level menus (FrontScreens::menu_mouse), filled by the host's poll in Arcade Mode: where it is on the 512 x 240 menu layer, whether it moved, and
    // the presses since the last frame (the front end clears them as it reads them; back is a right click or Esc). seen is false until the mouse is used, and while a pad was last used.
    struct MenuMouse {
        bool seen = false;
        bool moved = false;
        std::int32_t x = 0;
        std::int32_t y = 0;
        bool click = false;
        bool back = false;
        std::int32_t wheel = 0;
    };
    MenuMouse menu_mouse;
    // The launcher's Split Screen (OT_SPLIT_SCREEN; docs/LAUNCHER.md "Split Screen"): a quick play of one of the game's own two-player modes. The game's split screen is
    // switched off by CoreKit::display, which writes layout 0 to the viewport word every frame; with split_screen it keeps the word LaunchGame set (never one it did not:
    // Horse's one view has a single skater, and a second view of a null player faults). LaunchGame sets split_layout (1 side by side, 2 top / bottom) where retail sets 1.
    // The rules the game asks for in the level are answered before it: split_time (ticks, 0: the game asks) goes to 0x005685fc with the time select's flag 0x00568618 set,
    // and split_word (Horse, 1..10 letters, empty: the game asks) to the word entry's words with 0x0056a8c0 set. The results screen of Trick Attack, Graffiti and Tag goes
    // to the end-of-run menu (Retry plays again, Quit goes back to the launcher) instead of the shell, and the end menu's Main Menu is greyed.
    // The level's music plays as in a single session (CoreKit::game_level_loop and game_display; retail stops it in modes 5..9).
    bool split_screen = false;
    // E2, distance haze (enhancedgraphics.md; OT_HAZE, the launcher's Graphical Enhancements): 1..100 percent of the tuned strength, 0 off. On, DrawKit hands the video an
    // OtHalLook once a view (look_scene); off, nothing is worked out or called.
    int haze = 0;
    // OT_SKY_CLASS=1, a test switch: the draws the atmosphere takes as the sky (the sky models and what else is drawn with no fog) in magenta, with OT_ATMOSPHERE=hour=own
    bool sky_class_check = false;
    // The gap gates (plans gapattack.md; gap_gates.hpp): every gap of the level shown as glowing curtains where its triggers stand, an arc and a label at the nearest. Set by
    // the host (OT_GAP_GATES=1 in a quick start); off, nothing is read or drawn.
    bool gap_gates = false;
    // Arcade's GAP ATTACK (plans gapattack.md G2; standalone_gaps.cpp): the run in play is one, a single session whose score word is the points of the different
    // gaps landed, each once: it goes in no table of the game's. hud_gaps_total: the level's gaps, for the label "14 OF 38 GAPS" over the score, hud_gaps_found of them landed (0: Gap Hunt's "GAPS"). arcade_gaps_page: after its results, the
    // page of the gaps got and missed from row `top`; returns the last row it can start from. Null (the 32-bit build): GAP ATTACK is greyed.
    bool gap_attack = false;
    int hud_gaps_total = 0;
    int hud_gaps_found = 0;
    int (*arcade_gaps_page)(int top, std::vector<ArcadeText>& out) = nullptr;
    // E3, film grain and vignette (OT_FILM_GRAIN, OT_VIGNETTE; drawn by the video): either on, DrawKit sends the look as for the haze, so the video knows a level is in view
    bool lens = false;
    // Enhanced night lighting (OT_NIGHT_LIGHTS=0 turns them off; the launcher's Graphical Enhancements): with a chosen hour the lit textures (W4) come on at night and throw
    // light on what is near them. Off: the atmosphere's look leaves look.lit zero, the game's own lights under the hour's grade.
    bool night_lights = true;
    // E7, ambient effects (OT_AMBIENT_FX, the launcher's Graphical Enhancements): 1..100 percent of the most motes, 0 off. On, DrawKit keeps the scene's additive world draws
    // as light beams and draws dust in them (particles.hpp) in the indoor levels; off, nothing is kept or drawn.
    int ambient = 0;
    // A two-player game plays the level as one player does (WorldKit, world_trig.cpp): the one-player autoexec (type 4: the full objects and vehicles) instead of the
    // two-player one (type 15), the one-player start (its full geometry, fog and visibility boxes) instead of the two-player restart (SetRestart2 0xb2 and its `<Level>_2`
    // geometry with nearer fog), player two at the level's second-player marker when it is beside that start (otherwise a step ahead of player one, retail's fallback),
    // and Horse's home restarts load the one-player start's files instead of their `_2` / `_H` ones. retail_two_player_levels (OT_RETAIL_2P_LEVELS=1, not in the
    // launcher: for comparisons) keeps retail's cut-down two-player levels. Retail by default (the retail-call tests, the hooks in the retail program); the standalone
    // clears it at its boot unless that variable is set.
    bool retail_two_player_levels = true;
    int split_layout = 1;
    std::uint32_t split_time = 0;
    std::string split_word;
    // Called once a frame by CoreKit::game_display just before the level is drawn, when set (the Split Screen's new modes, standalone_split.cpp): the input poll comes
    // before the frame's play, so a score word the host keeps would otherwise be drawn for one frame as the play left it (a landed line's points added). Null: nothing.
    void (*before_level_draw)() = nullptr;
    // The Split Screen's Gap Hunt: the score block's label reads GAPS (text where the SCORE sprite goes; Panel::display_score). Its number is the score
    // word, which the host keeps at the gaps found.
    bool hud_gaps_label = false;
    // The Split Screen's Combo Duel and Gap Hunt keep the score word themselves (before_level_draw): the HUD's score lets a landed line's points run out a step a frame
    // (the trick's points under its name show as long as ever) without adding them to the word, or the number would flash up by a step at each landing.
    bool hud_score_kept = false;
    // The goals screen (the career's level checklist, GoalScreens::goals_run) is up and waiting for the player. A Goals Speed Run waits there for Play instead of passing
    // the screen by itself (standalone_options.cpp); its clock starts once the screen is gone. In a quick start the screen's Back goes to the launcher, not to the shell.
    bool goals_screen_up = false;
    // A Single Session or Competition quick start from the launcher (OT_QUICK_WAIT): its rules screen (GoalScreens::loading_start, then goals_run) shows PLAY alone, in the
    // middle (retail's prompt mode 2), and waits for it; the screen's Back (Esc, the pad's back button) does nothing there. Off: the quick start presses PLAY itself.
    bool quick_wait_play = false;
    // The quick start's Goals Speed Run (OT_QUICK_MODE=speedrun): a career run whose clock counts up (the skater's +0x2cc8 holds the time so far, the count-up byte
    // 0x029da3a4 set: retail's own mode of the clock, standalone_options.cpp writes both every poll). Panel::display_holding draws it without the last-ten-seconds flash
    // and beep, which retail's count-up keeps from the countdown and which would sound in the run's first ten seconds.
    bool speed_run = false;
    // The level set in play (OT_LEVEL_SET, plans thps1.md; level_set.hpp): 0 THPS2's own table; 1 THPS1's nine career levels as rows 0..8 (PARTYMOD's rows, gaps and
    // sound banks written by the host, standalone_level_set.cpp), with the engine's "first-game level" behaviours (retail's rows 10..12) on those rows. Only the host
    // sets it, and only with the data written; 0 in every gate and scenario.
    int level_set = 0;
    // THPS1's levels played from its Dreamcast disc's files (dreamcastTHPS1.md D4; standalone_level_set.cpp): bit k its k-th career level. Set once, at the start
    unsigned dreamcast_levels = 0;
    // Arcade's level lists offer THPS1's nine levels on a second page (plans thps1.md T3; arcade_lists.hpp): the host can swap the set between levels (64-bit)
    bool thps1_levels = false;
    // and THPS3's and THPS4's pages (plans THPS3+4.md L5b), open when the player imported that disc: bit 1 << set (level_set.hpp kThps3, kThps4); greyed without
    unsigned imported_sets = 0;
    // CAREER's THPS3 page (plans THPS3goals.md G4) open: the import has its goals too (goals.bin; an import made before it has none)
    bool career_thps3 = false;
    // and its contests' judges and purses (ClassicCareer.md C3; goals.bin "OTG2"): CAREER's THPS3 page open (SPEED RUN's takes career_thps3 alone)
    bool career_thps3_contests = false;
    // THPS4's own career (plans THPS4career.md): the import has goals4.bin and the item models (one made before F2 has neither: the disc is asked for again)
    bool career_thps4 = false;
    bool thps4_moves_missing = false;   // the Moveset chosen leaves out a move THPS4's goals ask for (standalone_moves.cpp): its CAREER page says so
    // The quick start's Competition Session (OT_QUICK_MODE=competition), on any level (the host marks the level a contest for the session):
    //   judge_level   the level whose judging Competition::judge_score uses (its three score thresholds and its deduction rule), -1 the level in play: 7, The Bullring.
    //                 Set, GoalScreens::loading_start gives a contest that is not one of the three the plain loading picture (retail leaves its lines unset there)
    //   hold_intro    the level has no point for the competition's opening shot (its record's position and turns are all 0, as on every level that is not a contest but
    //                 Chopper Drop): CameraKit::point_mode swoops in from high up and further back, looking down at the skater, instead of swinging in from the world's origin
    int judge_level = -1;
    bool hold_intro = false;
    // Arcade CAREER's contests (ClassicCareer.md C3): the crowd (its loop, cheers, roars, groans and boos) whatever the level's record says (+0x3c: retail's three
    // contests), borrowed where the level's bank has none (standalone_audio.cpp crowd_borrow). Off in every other run
    bool crowd_everywhere = false;
    // A Quick Start that is not a competition (single session, free skate): on a level whose record has an opening shot (Marseille, Skate Street, The Bullring,
    // Chopper Drop) the shot plays at the start (CoreKit's level start: retail plays it there only in a contest or on Chopper Drop), and CameraKit::start_competition_intro
    // leaves out the heat title ("level - heat 1"): the fly-in without a competition's words
    bool plain_intro = false;
    // A Quick Start that is not a competition (free skate, single session, goals speed run): the crowd's reactions to a trick, a score, a bail and its boos are not
    // heard (AudioGame's crowd_react_*, crowd_boo; retail cheers on the levels with a crowd, Skate Street's too, in every mode). The reactions still draw their random
    // numbers, so the run is the same run; only the sounds are left out. Career, the Split Screen and a competition quick start keep them.
    bool quiet_crowd = false;
    // The custom soundtrack plays (standalone_music.cpp): the pause menu's Sound > TRACK line (FrontScreens::display, status 0x2f) reads just its label (SKIP TRACK), with no number:
    // the game's track number would name a disc track the playlist has replaced. The line still skips songs
    bool custom_soundtrack = false;
    bool hide_hud = false;        // the in-level HUD (Panel::display) is not drawn: its code still runs, only its draws are dropped (screenshots and video)
    // The game's own pointer (the arrow NetGame::mouse_draw_cursor draws in the menus) is not drawn: a pad was the last device used. The host sets it on a pad button or a
    // stick or trigger pushed, and clears it when the mouse moves or a mouse button goes down (standalone_platform.cpp). Only the draw is dropped: the pointer's position, its
    // drag state and the menus' hit tests go on as retail's.
    bool pointer_hidden = false;
    // The desktop's pointer stands in for the game's arrow (a live run in a window; the host's choice, never set in a scenario): NetGame::mouse_draw_cursor draws nothing
    // and sets pointer_drawn instead, and the host shows the system pointer with the arrow's picture at the next present when it is set, hides it when not, and clears it.
    // The menus run at 30 fps, so the drawn arrow trailed the mouse by a frame or two; the system's pointer follows it at the monitor's rate. Position and hit tests as retail.
    bool os_pointer = false;
    bool pointer_drawn = false;
    // Single elements of the in-level HUD left out (the launcher's Display > HUD toggles, OT_HUD_HIDE): their draws are muted the way hide_hud mutes the whole HUD
    // (hidden_packets), their code still runs. 0 = every element drawn, as retail.
    enum HudPart : std::uint32_t {
        kHudScore = 1u << 0,       // the score block: the score and the special meter (Panel::display_score)
        kHudClock = 1u << 1,       // the clock (Panel::display_holding)
        kHudSwitch = 1u << 2,      // the switch / fakie icon (Panel::draw_switch_icon)
        kHudTricks = 1u << 3,      // the trick string: the trick names and their points (Panel::display_trick_names, display_trick_points)
        kHudManual = 1u << 4,      // the manual balance meter (CoreKit::display's 0x0048ac60) and the balance icon (Panel::draw_balance_icon)
    };
    std::uint32_t hud_hidden = 0;
    [[nodiscard]] bool hud_part_hidden(std::uint32_t part) const { return hide_hud || (hud_hidden & part) != 0; }
    bool grind_meter = false;     // a horizontal balance bar is drawn while a skater grinds (CoreKit::display): the PlayStation game's, which the PC game's panel code has but never calls
    bool draws_muted = false;    // DrawKit::walk sets it while it takes a hidden packet: the packet is walked as usual (its state carries on) but DrawKit::emit draws nothing
    // The HUD's polygons are packets written to the polygon arena and drawn later, when the frame's ordering table is walked: the arena range Panel::display wrote with hide_hud
    // on, [begin, end), which DrawKit::walk does not draw. Cleared when the frame is presented. (Read only inside the runtime's own module: the video layer is another DLL with its own copy.)
    std::vector<std::pair<std::uint32_t, std::uint32_t>> hidden_packets;
    // The in-level HUD's layout (the launcher's "HUD anchor", "HUD size" and "HUD margin"). With none of the three asked for the HUD is drawn as it always was (4:3 in the
    // middle of a wide picture). Otherwise Panel::display records each of its elements (the score block, the switch icon, the clock, ...) as a group of arena packets, and
    // DrawKit::fit_flat places a group about one point: a left element hugs the picture's left edge, a right one its right edge, the rest stay where they are, and
    // `hud_scale` grows or shrinks the element about that point. Cleared when the frame is presented; read only inside the runtime's own module, like hidden_packets.
    bool hud_anchor = false;      // elements near an edge of the retail layout go to that edge of the (wide) picture
    float hud_scale = 1.0f;       // 1 is the game's size
    float hud_margin = 0.0f;      // the part of the picture's width and height kept clear at the edge an element is anchored to (a TV's overscan)
    [[nodiscard]] bool hud_layout() const { return hud_anchor || hud_scale != 1.0f || hud_margin > 0.0f; }
    struct HudGroup {
        std::uint32_t begin = 0;    // the arena range [begin, end) of the element's packets
        std::uint32_t end = 0;
        float fx = 0.5f;            // where Panel::display put the element, as a part of the picture's width and height (its x of 512 and y of 240 PlayStation units)
        float fy = 0.5f;
        int half = 0;               // the Split Screen side by side: 1 the element is in the left half's view, 2 the right's (placed within that half); 0 the whole picture
        float lay_fx = -1.0f;       // where it is laid out, if not at fx (a part of the width): the right player's score, drawn where the game puts it, is placed as the left one's
        std::uint32_t object = 0;   // the game object drawn (a park editor button), so the pointer's hit tests can follow it (hud_pick_places); 0 for none
        bool placed = false;        // the point below is known (worked out by the first of its primitives that is drawn)
        float from_x = 0.0f;        // the element's point in the game's own layout, and where it goes: x' = to_x + (x - from_x) * scale, the same for y
        float to_x = 0.0f;
        float from_y = 0.0f;
        float to_y = 0.0f;
    };
    std::vector<HudGroup> hud_groups;
    // Where the laid-out elements that name an object (HudGroup::object) were placed: map a point of the screen back into the game's own layout (pixels of the screen) by
    // game = from + (screen - to) / k. hud_places_next fills while a frame draws; at its present it becomes hud_pick_places, which the pointer's hit tests read
    // (NetGame::hit_rect while hud_pick_object names one: the park editor's buttons are clicked where they are drawn). Empty unless the HUD is laid out.
    struct HudPlace {
        float from_x = 0.0f, to_x = 0.0f, kx = 1.0f;
        float from_y = 0.0f, to_y = 0.0f, ky = 1.0f;
        float screen = 0.0f, height = 0.0f;
    };
    std::unordered_map<std::uint32_t, HudPlace> hud_places_next;
    std::unordered_map<std::uint32_t, HudPlace> hud_pick_places;
    std::uint32_t hud_pick_object = 0;
    // HudGroup::object of the park editor's two corner panels (the set's and the piece's up/down arrows), which are clicked through no object of the game's but through the
    // fixed bars of NetGame::pointer_frame. Not guest addresses.
    static constexpr std::uint32_t kParkSetPanel = 1;
    static constexpr std::uint32_t kParkPiecePanel = 2;
    // The pointer across the whole picture (0 its left edge, 1 its right; may lie outside), set by the host's poll with the mouse in a window; -1 when not known (a script).
    // The game's own pointer is held to the 4:3 middle the 2D layer is drawn in, so a laid-out element out at the edges is reached only through this.
    float pointer_fx = -1.0f;
    // Panel::display sets it while the horse game's words are drawn into a laid-out HUD (Horse_DisplayWords draws both players' at once): the words then record each
    // player's label and letters as an element of its own, so the second player's follow the right edge as the first's follow the left, instead of riding along with the
    // first's group into the clock. Read only inside the runtime's own module, like hud_groups.
    bool hud_horse_words = false;
    // The host's own banner messages that are laid out with the HUD (the song's name, standalone_music.cpp): Mess::display records a message whose text is at `text` as one
    // more element of hud_groups about (x, y) in the 512 x 240 units of the layout, so on a wide picture it follows the anchor, size and margin like the score does. The
    // game's own messages are not touched. Set once by the host; read only inside the runtime's own module, like hud_groups.
    struct HudMessage {
        std::uint32_t text = 0;
        std::int32_t x = 0;
        std::int32_t y = 0;
    };
    std::vector<HudMessage> hud_messages;
    int detail_distance = 100;    // percent of the distance at which an object takes its rougher model or is dropped (RenderKit::render_objects); 100 is the game's
    bool sky_behind_yon = false;  // the background (the sky) is drawn at the far plane when that is beyond the game's fixed depth (background_depth); set with the player's fog distance
    float item_reach_scale = 0.0f;   // the player's fog distance as a multiple of the level's (0: the game's): the reach of a power-up (cash, letters, goal items; item_reach)
    // A level's trigger script hides whole areas of its geometry with boxes (CoreKit::update_visibility_bounds, TRG command 0x8d) and shows them again as the skater rides
    // through a trigger: with the game's fog they lie at or past the fog, with it pushed out or off a block of the city appears in one frame (NYC, 8 seconds from the start).
    // With draw_hidden_areas (set with the player's fog distance) the environment objects the boxes hid are drawn anyway (M3dKit::cull_objects_to_view, while the polygon
    // arena has room); `area_hidden` is each one's flag word as the boxes wrote it, so an object whose word another writer has changed since (a goal's crates and items share
    // the bits) keeps the game's rule, and so does an object a box drawn tight round it hid (area_sized_box: Hangar's chopper debris, hidden until the chopper comes through
    // the roof). Cleared at each level clean-up (CoreKit::init_cleanup).
    bool draw_hidden_areas = false;
    std::unordered_map<std::uint32_t, std::uint16_t> area_hidden;
    // A traffic car's road can leave the level where the game's fog hid it: New York's two elevated trains run off the far end of the track, climb to a node 6600 units
    // above anything in the level and dive back to the start of the track. With hide_traffic_sky_legs (set with the player's fog distance) a car is not drawn while the
    // segment it drives (its node, +0x1dc, to the node that names) has an end above the level's ceiling: kSkyLegMargin over the highest restart or rail point of the TRG
    // (traffic_on_sky_leg). Only the drawing changes: the car moves, sounds and records its position as the game's. `sky_records` / `sky_count` are the TRG the ceiling
    // was taken from (its record table and count; 0: none yet), cleared at each level clean-up (CoreKit::init_cleanup).
    bool hide_traffic_sky_legs = false;
    std::uint32_t sky_records = 0;
    std::uint32_t sky_count = 0;
    bool sky_has_ceiling = false;
    std::int32_t sky_ceiling = 0;
    // The polygon arena (RenderKit::db_init): each of its two buffers is poly_buffer_scale times the game's size, so the far scenery the options above add does not reach
    // the three-quarters guards of render_objects and cull_objects_to_view (School II with fog off filled 94% of retail's). At 1, retail: the area comes from the game's
    // heap. Above 1 it comes from the guest heap (the C runtime's operator new), outside the game's heap, kPolyBufferPad bytes longer. The standalone sets it once at its
    // boot (poly_buffer_scale_for). `poly_buffer_area_scale` is the scale of the area db_init holds: 0 while that is the game's own, or there is none.
    int poly_buffer_scale = 1;
    int poly_buffer_area_scale = 0;
    // With an enlarged area held, a polygon that finds the arena full is dropped (RenderKit::model_allocate_polygon) instead of stopping the program, as retail's overflow would. Faces
    // dropped since the level began, and whether retail's message was logged for this level (once). Cleared by CoreKit::init_cleanup. Never touched at poly_buffer_area_scale <= 1.
    std::uint32_t poly_overflows = 0;
    bool poly_overflow_logged = false;
};

inline HostOptions& host_options();
// An offset of TRICKS.BIN as the game reads it: a signed word in retail's file, unsigned in a merged one
inline std::uint32_t trick_offset(std::uint32_t half) {
    return host_options().tricks_image != 0 ? half & 0xffffu : static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(half)));
}
inline HostOptions& host_options() {
    static HostOptions options;
    return options;
}

// A level-of-detail distance as the game works it out, stretched by HostOptions::detail_distance. At 100 it is the same value (no arithmetic); the product is made after the
// game's own 16-bit narrowing, so a large percentage cannot wrap, and is held to what a 32-bit compare can take.
inline std::int32_t detail_reach(std::int32_t limit) {
    const std::int64_t percent = host_options().detail_distance;
    if (percent == 100) {
        return limit;
    }
    const std::int64_t wide = static_cast<std::int64_t>(limit) * percent / 100;
    return static_cast<std::int32_t>(wide > INT32_MAX ? INT32_MAX : (wide < INT32_MIN ? INT32_MIN : wide));
}

// One limit of the box around the camera outside which an object is not drawn (M3dKit::cull_objects_to_view: -32767 and 32767 world units on each axis, the reach of the GTE's 16-bit
// vector), stretched by HostOptions::detail_distance when `room` (the polygon arena has room). At 100, or without room, the game's value. A distant block of School II sits 32800 to
// 34600 units from the start and came in object by object as the skater rode up to the first planter. RenderKit::render_objects rotates the position of an object past 16 bits
// in 64-bit arithmetic (the GTE would wrap it).
// The distance from the skater within which a power-up (cash, the letters, a goal's items) is shown (WorldKit::powerup_update). Retail's is the level's fog far distance unscaled, so
// with the far plane pushed out (yon = that distance times the fog scale) the item pops in well inside the drawn scenery (School II's cash). With the player's fog distance it is
// stretched by the same scale; at 0 (unset) or 1 and below, the game's value.
inline std::uint32_t item_reach(std::uint32_t limit) {
    const float scale = host_options().item_reach_scale;
    if (!(scale > 1.0f)) {
        return limit;
    }
    const double reach = static_cast<double>(limit) * scale;
    return reach >= 4294967295.0 ? 0xffffffffu : static_cast<std::uint32_t>(reach);
}

inline float cull_reach(float limit, bool room) {
    const int percent = host_options().detail_distance;
    if (percent == 100 || !room) {
        return limit;
    }
    return static_cast<float>(static_cast<double>(limit) * percent / 100.0);
}

// The depth the background's polygons (the sky: RenderKit::model_classify_depth, depth mode 4) are moved back by before the reciprocal is taken. Retail's is a fixed 16380, and the sky
// writes depth, so a world surface farther than that loses the depth test to the sky and is cut off with a hard edge that moves as the camera does. At the game's fog distances the
// far plane (yon) is nearer than 16380 and fog hides the cut; with fog pushed out or off it shows (School II's far buildings from the first planter). With sky_behind_yon the
// sky is put at the far plane when that is the farther: the same value whenever yon <= 16380, so the game's own fog distances are untouched. The draw order is the same either
// way (the bucket is held at its last, 0xfff, from 16380 on).
inline float background_depth(float forced, float yon) {
    return host_options().sky_behind_yon && yon > forced ? yon : forced;
}

// The polygon arena's scale (HostOptions::poly_buffer_scale) from the standalone's options. `requested` is OT_POLY_BUFFER: a whole number, held to 1 (retail) ..
// kPolyBufferScaleMax. Unset, empty or not a number: kPolyBufferScaleAuto when an option draws beyond retail (`beyond_retail`: a detail distance not 100, or a fog
// distance of the player's), else 1.
inline constexpr std::uint32_t kRetailHeap = 0x005dc000;          // Init_AtStart's block: the game's two memory zones
inline constexpr std::uint32_t kParkUnlimitedHeap = 0x04000000;   // 64 MB with park_unlimited (ten layers a cell)
inline constexpr std::uint32_t kParkUnlimitedRing = 128;          // the generator ring's size and its usable count, times retail's, with park_unlimited
inline std::uint32_t game_heap_size() { return host_options().park_unlimited ? kParkUnlimitedHeap : kRetailHeap; }

// The 256-colour palettes there may be at once: retail's strip in the PlayStation's memory has room for `strip` of them (0x50), and its assertion speaks when it is full. THPS1's
// Dreamcast levels (dreamcastTHPS1.md D3) need 84 (Warehouse) to 190 for themselves. The strip's picture is not drawn from here, so with the player's options (park_unlimited, which the
// launcher always sets) the slot numbers go on to 255, the flag table's size, with no row of their own; past 255 they share the last (RenderKit::get_free256_slot).
inline std::uint32_t wide_palette_slots(std::uint32_t strip) { return host_options().park_unlimited && strip < 0xff ? 0xff : strip; }

inline constexpr int kPolyBufferScaleMax = 16;
inline constexpr int kPolyBufferScaleAuto = 4;           // School II's 94% of retail's arena becomes about 24%; the guards then trip at three times retail's whole arena
inline constexpr std::uint32_t kPolyBufferPad = 0x100;   // a loose check (cursor < end, then a 0xc0-byte slot) can write past the second buffer's end, as retail's can
inline int poly_buffer_scale_for(const char* requested, bool beyond_retail) {
    const int automatic = beyond_retail ? kPolyBufferScaleAuto : 1;
    if (requested == nullptr || *requested == '\0') {
        return automatic;
    }
    int value = 0;
    for (const char* c = requested; *c != '\0'; ++c) {
        if (*c < '0' || *c > '9') {
            return automatic;
        }
        value = value > kPolyBufferScaleMax ? value : value * 10 + (*c - '0');
    }
    return value < 1 ? 1 : (value > kPolyBufferScaleMax ? kPolyBufferScaleMax : value);
}

// The bits of an object's flag word (+4) that hide it: 0x01 for the first skater's view, 0x40 for the second's (both in a one-player game).
inline constexpr std::uint16_t kAreaHiddenBits = 0x41;

// The same command (TRG 0x8d) also hides single objects until an event shows them: Hangar's chopper debris and roof pieces (boxes 166 and 372 units across) wait at the
// start for the chopper to come through the roof, NYC's, Philadelphia's and the 34-unit cubes of Marseille, Venice and others hold one object each. Those boxes are drawn
// tight round the object; an area's are the size of a room or a block. A box whose narrower side across the ground (x or z) is under kAreaBoxMinSide hides an object, and the
// game's rule stays for it. Every level's boxes (2026-11): objects at most 373 across, areas at least 830 (Hangar's), nearly all over 1500.
inline constexpr std::int32_t kAreaBoxMinSide = 512;
inline bool area_sized_box(std::int32_t min_x, std::int32_t min_z, std::int32_t max_x, std::int32_t max_z) {
    const std::int64_t x = static_cast<std::int64_t>(max_x) - min_x;
    const std::int64_t z = static_cast<std::int64_t>(max_z) - min_z;
    return x >= kAreaBoxMinSide && z >= kAreaBoxMinSide;
}

// CoreKit::update_visibility_bounds has written `flags` to the environment object at `object`: remember it while it hides the object (HostOptions::draw_hidden_areas only),
// when the box that did is an area's (`area`: area_sized_box); a box round a single object makes it forgotten, so the game's rule decides.
inline void note_area_visibility(std::uint32_t object, std::uint16_t flags, bool area = true) {
    HostOptions& o = host_options();
    if (!o.draw_hidden_areas) {
        return;
    }
    if (area && (flags & kAreaHiddenBits) != 0) {
        o.area_hidden[object] = static_cast<std::uint16_t>(flags & 0x7fff);
    } else {
        o.area_hidden.erase(object);
    }
}

// The object at `object` is outside the view only because of `hit` (its flag word `flags` met the cull's mask in those bits), and the area boxes are what hid it, its word
// unchanged since: M3dKit::cull_objects_to_view goes on to test it against the view as any other.
inline bool hidden_only_by_area(std::uint32_t object, std::uint16_t flags, std::uint16_t hit) {
    const HostOptions& o = host_options();
    if (!o.draw_hidden_areas || (hit & ~kAreaHiddenBits) != 0) {
        return false;
    }
    const auto found = o.area_hidden.find(object);
    return found != o.area_hidden.end() && found->second == (flags & 0x7fff);
}

// HostOptions::hide_traffic_sky_legs. The TRG's record table and count are at kTrgRecords and kTrgRecordCount; a record starts with its type (a short). Height is y,
// whole units, and smaller is higher (the game's y points down). Every level's TRG (2026-11): only New York's trains have a node above the ceiling, 9770 up against
// its highest rail point at 3116; every other car's road (School II, Marseille, Philadelphia, the Bullring) stays below its level's highest restart or rail point.
inline constexpr std::uint32_t kTrgRecords = 0x0056e210;
inline constexpr std::uint32_t kTrgRecordCount = 0x0056e214;
inline constexpr std::int32_t kSkyLegMargin = 2048;
inline constexpr std::uint32_t kSkyMaxRecords = 0x10000;

// The y of record `index` (as TRG_DecodeNodePosition, 0x004c8650, finds it, for the types a road or the ceiling uses: a baddy (1), a point (3), a restart (8), a rail
// point (10, and 11 once the level has built its rails from it), a road point (0x3e8, 0x3e9)); false for any other type or index. `read(address, bytes)` answers 1, 2 or 4 bytes of guest memory, zero-extended.
template <class Read>
bool trg_record_height(const Read& read, std::uint32_t records, std::uint32_t count, std::uint32_t index, std::int32_t& y) {
    if (index >= count) {
        return false;
    }
    const std::uint32_t record = read(records + 4 * index, 4);
    const std::uint32_t type = read(record, 2);
    std::uint32_t at = 0;
    if (type == 1) {
        at = record + 2 * read(record + 6, 2) + 8;
        for (int guard = 0; read(at, 1) != 0xff; ++at) {
            if (++guard > 0x400) {
                return false;
            }
        }
        at = (at + 4) & ~3u;
    } else if (type == 3 || type == 8 || type == 10 || type == 11 || type == 0x3e8 || type == 0x3e9) {
        at = (record + 2 * read(record + 2, 2) + 7) & ~3u;
    } else {
        return false;
    }
    y = static_cast<std::int32_t>(read(at + 4, 4));
    return true;
}

// The first link of record `index` (TRG_GetNodeLinks, 0x004c8550: after the baddy's six bytes, a point's or road point's two), when it has one.
template <class Read>
bool trg_first_link(const Read& read, std::uint32_t records, std::uint32_t count, std::uint32_t index, std::uint32_t& next) {
    if (index >= count) {
        return false;
    }
    const std::uint32_t record = read(records + 4 * index, 4);
    const std::uint32_t type = read(record, 2);
    const std::uint32_t links = type == 1 ? record + 6 : (type == 3 || type == 0x3e8 || type == 0x3e9) ? record + 2 : 0;
    if (links == 0 || read(links, 2) == 0) {
        return false;
    }
    next = read(links + 2, 2);
    return next < count;
}

// The car whose road node (+0x1dc) is `node` drives a segment with an end above the level's ceiling (HostOptions::hide_traffic_sky_legs). The ceiling is taken from the
// TRG the first time a level asks.
template <class Read>
bool traffic_on_sky_leg(const Read& read, std::uint32_t node) {
    HostOptions& o = host_options();
    if (!o.hide_traffic_sky_legs) {
        return false;
    }
    const std::uint32_t records = read(kTrgRecords, 4);
    const std::uint32_t count = read(kTrgRecordCount, 4);
    if (records == 0 || count == 0 || count > kSkyMaxRecords) {
        return false;
    }
    if (o.sky_records != records || o.sky_count != count) {
        o.sky_records = records;
        o.sky_count = count;
        o.sky_has_ceiling = false;
        for (std::uint32_t index = 0; index < count; ++index) {
            const std::uint32_t type = read(read(records + 4 * index, 4), 2);
            std::int32_t y = 0;
            if ((type == 8 || type == 10 || type == 11) && trg_record_height(read, records, count, index, y) && (!o.sky_has_ceiling || y < o.sky_ceiling)) {
                o.sky_ceiling = y;
                o.sky_has_ceiling = true;
            }
        }
        if (o.sky_has_ceiling) {
            o.sky_ceiling -= kSkyLegMargin;
        }
    }
    std::uint32_t next = 0;
    std::int32_t from = 0;
    std::int32_t to = 0;
    return o.sky_has_ceiling && trg_first_link(read, records, count, node, next) && trg_record_height(read, records, count, node, from) &&
           trg_record_height(read, records, count, next, to) && (from < o.sky_ceiling || to < o.sky_ceiling);
}

}  // namespace opentony::runtime
