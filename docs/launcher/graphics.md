# THPSource2 launcher: Graphics: supersampling, the picture, frame rate

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

### Supersampling and the downsample

- **Supersampling** multiplies the size of the render target (each side) when the render resolution is Native; PSX and PC ignore it. The factor is lowered
  in steps of 5% until the target fits `GL_MAX_RENDERBUFFER_SIZE` and about 400 MB (width x height x 8 bytes x samples; a fixed budget, not the card's memory, and only the factor is lowered by it: a window-sized target is made whatever it costs); `run.txt` says what it got
  (`video: picture ... rendered at ...`, then `video: supersampling 150% of 1.5`). A target past the driver's limit with no supersampling is clamped to the largest of its shape.
- **The downsample.** A target larger than the rectangle it is shown in is presented through a box filter over each output pixel's footprint (N x N bilinear taps, N the
  footprint rounded up, at most 6), not the bilinear blit, which skips texels above 2x. Smaller targets keep the old paths. The multisample resolve stays a blit and comes first.
- **LOD bias.** With supersampling at factor f the world's filtered textures get a bias of -log2(f) (at most -2), so they are as sharp as at the picture's own size.
- **Smooth cut-out edges.** The game never uses the alpha test: a fence or leaf is a blended texture whose alpha is 0 or 255. With multisampling, a world draw that blends plainly
  (source alpha, one minus source alpha) a texture of that kind with untinted vertices is drawn without blending and its alpha, sharpened around one half, becomes the coverage,
  so the multisampling antialiases the cut-out's edge. Anything else (tinted, translucent, smooth alpha, the 2D layer) is drawn as before.

## How each one works

- **The picture's shape.** The game's screen words (`0x029da394` / `0x029da398`) are 640 x 480. For a wider picture the program raises the width
  (`ot_standalone_set_display`; 16:9 = 854 x 480) before the boot, and the game's own projection does the rest: `M3dInit_SetResolution`
  (`0x00464690`) sets the view's pixel aspect words (`0x00563a6c` / `0x00563a70`) from the screen size. Retail's branch for a wide screen magnifies the view
  (written for displays without square pixels, never reached by a mode retail lists), so `write_wide_aspect` sets both words to
  `1 / sqrt(width / 640)` in 4.12, which keeps the view's height and adds width: **Hor+**, with the same framing as 4:3 at the centre. The view planes
  (culling) follow, being built from the same words. Verified on 16:9: the level at the sides, the same vertical framing.
- **The 2D layer.** The HUD, menus and loading screens are laid out by scaling the PlayStation's 512 columns to the screen width. `DrawKit::fit_flat`
  maps the corners of every 2D primitive (z below the winding threshold, or a general polygon whose reciprocal depths are all exactly 1: the sprite quads of
  `D3D_BuildSpriteQuad`) from the wide screen to a 4:3 area in the middle. A primitive that reaches both screen edges (a fade, a bar) is left alone. The
  mouse is mapped back the same way (`window_to_display`).
- **The in-level HUD's layout (anchor, size, margin).** With any of the three set, `Panel::display` records each element it draws (the score block with the special meter,
  the switch icon, the clock, the balance icon, trick points and names, the SKATE letters, the level message) as the arena range its packets use plus where the game put it
  (`ElementScope`, `host_options().hud_groups`); `DrawKit::walk` tells a packet which element it belongs to and `fit_flat` places the element about one point
  (`place_hud_group`): x' = to + (x - from) x (hud width / screen width) x size, y' = to + (y - from) x size. An element whose point is in the left third of the game's layout
  goes to the picture's left edge (from = 0, to = margin), the right third to the right edge, the top and bottom thirds the same for the height; the middle keeps its place in
  the 4:3 middle, which is where the game put it. So the score and the special meter hug the left edge, the switch icon and the SKATE letters the right, the clock, trick
  names and trick points stay in the centre. Size is about that point, so it grows or shrinks an element away from its edge. Only a layout that uses the picture's width
  (one player, one above the other, or the launcher's Split Screen side by side, each player's HUD within its own half: "Split Screen") is recorded; retail's two players side by side keep the 4:3 layout, and the banner messages (`Mess`) and the menus are not touched. Auto
  is 100% up to 1080 lines and `sqrt(1080 / lines)` beyond (1440: 85%, 2160: 70%, never below 70%) from the window's height (or the display's, for automatic windows and
  fullscreen), fixed when the game starts. The gates set none of it: the 2D layer is retail's.
- **The render target.** `ot_hal_sdl_video_gl_options`: the target need not have the mode's size. Vertices stay in mode pixels, the viewport stretches them
  over a target of any size, multisampled or not; scissors, clears and lines (widened to a mode pixel) follow. `follow_window` remakes the target between
  frames when the window changes. `sharp` scaling is the "sharp bilinear" shader (whole source texels, one blended pixel at the edges).
- **PSX colour.** The PC port sends every vertex colour through its gamma tables and multiplies the texel once. A texture that is still the PlayStation's
  own (a texture record without flags 4 or 8: levels without a replacement bitmap, skaters, fonts) was made for the PlayStation's blend, texel x colour x 2,
  and comes out dark through the PC's. With PSX colour the draw path hands those draws the colour from before the levels and the video doubles it
  (`OT_HAL_DRAW_MODULATE_2X`). Replacement bitmaps keep the PC maths.
- **PSX textures.** The game's own switch (`D3DConfiguredTextureRootEnabled`) is passed over while a level loads (texture mode 1), so the option stops
  the loads of `NEWTEX\...` at the file backend: every texture is the level's own.
- **Fog.** `VideoFogYonScale` (`0x005485a0`, the options file's `FOGSCALE` / 100) is replaced after the options are read and kept; "off" is 64 times
  the level's own. The Options menu's slider stops at 500 %.
- **Unlocks.** `AllLevelsOpen` (`0x0056a8e4`, the game's own switch), the hidden characters as `Career::unlock_character` opens them, the cheat list's
  "earned" bytes. Put back at every poll; the career is not written unless the player saves.
- **All movies.** `OptionsScreen::movie_unlocked` (`0x00486910`) answers true for every kind but 3 (the one the game never unlocks) when `HostOptions::unlock_movies` is set.
- **Frame rate.** The game limits a scene to one per two simulation ticks (1/60 s each): `PcSystem::begin_scene`'s wait, the only limiter in a level, is `limiter_ticks`
  of `runtime/frame_pacing.hpp` (2 = retail's 30 fps, in realtime waited for to its deadline like the others: with the old timer steps one frame in eight took 50 ms). 60 makes it 1 (120: half a tick, on the sub-tick clock; realtime waits for the limiter's own deadline with a high-resolution waitable timer, then a yield, and the clock resumes from the deadline); the game's own variable time step (`CoreKit::animation_clock_update`: `AnimationTimeScale`
  `0x0056865c` = the last three frames' ticks x 256 / 6, 128 at 60) keeps speeds the same. In realtime `deliver_tick` then does what the timer callback does with the
  wall clock's elapsed time as the step (both accumulators, the tick words truncated), since 0.96 tick a call would show a 32 ms frame every 0.4 s, and raises the Windows
  timer resolution to 1 ms for `Sleep(1)`. A counter the game keeps in frames must count 30 Hz frames, not frames: `framepacing::frame_count_step` adds
  `0x0056a940` (the game's own "30 Hz frames this frame is worth", 0 or 1 at 60) in place of 1; the ollie's charge (`+0x2de8`), and the pad records' counters (`PadInput::advance_action_state`: a wall ride takes a grind let go under 20 frames before the wall, 0.67 s; up to v1.2.1 that was 0.33 s at 60 and 0.14 s at 144). The point timer credits
  `(step x share) >> 12` a call, so at 60 a share of 1 (a manual's point a frame) was shifted away: `framepacing::point_credit` carries the half points, and the trick script's
  rate points (command `0x17`) leave out the scale the step already applies. Skater physics (F1.5C): the ground brake no longer scales its acceleration a second time
  (`acceleration_term`), the turn accumulator's per-frame decay keeps its rate a second (`decay_amount`), `scale x N >> 8` clock windows keep N (`clock_threshold`), and a per-frame ease or
  random kick is owed in proportion (`scaled_step`, one grind-balance draw per 30 Hz frame). The trick input's pad history records every change of the stick's direction (`SkaterKit::refresh_trick_history`), and a special's Right, Down + button fails with a Down-Right recorded between them; retail looked once per 30 Hz frame and mostly missed a roll through the diagonal, so above 30 a diagonal's press still the newest record when the stick moves on under 2 clock units later is taken back (`drops_passing_diagonal`). The specials' windows themselves are on the animation clock (real time: 25 units, 0.42 s), the same at every rate. Checked 2026-12-20 on twelve of the person's D-pad runs (`build/specials_probe/sim.py`: the press times of an `input.txt` through the matcher at 144 fps and at 30 Hz over 200 phases): 38 specials at 144 against 36.5 expected at 30 Hz. Specials carry no diagonal skip (descriptor `0x8019`, no `0x400`), so a corner held 50 ms or more between the two directions fails at both rates; a direction touched for under one 30 Hz frame (via neutral, not a diagonal) is always recorded at 144 and only sometimes at 30, about one special in a run, offset by the diagonal drop. Left as is; sampling the history on 30 Hz frames only would match retail's odds exactly but bring back the diagonal misses. World objects and effects update on 30 Hz frames only (the gate in
  `CoreKit::game_gameplay_update`); cars and platforms (vtable `0x005194f8`: the Bullring's helicopter, moving and thrown props) are drawn one retail frame behind, between two of
  their last 30 Hz states (`framepacing::motion_state`, `drawn_motion`), their real state put back at the start of the next frame. Each state is kept with its time (the sum of the frame scales): the
  30 Hz steps are 4 or 5 frames long at 144, and a slow or empty frame shifts them at 60, where blending over the last step's length repeated or doubled a frame. A platform's states are timed on an even beat instead (`even_beat`), at most this frame behind the clock: further behind, it stood still just before each late update (Roswell at 144). A car's turn, uneven in retail (the last
  11 degrees at once), is drawn as its mean over four retail frames. Paused, they stay where they were drawn. Check: `scripts/play/qs/movers.py`. Menus keep their own two-tick limiters (30 fps). Lockstep is unchanged: one tick a delivery, so one tick a frame.
  **Pacing and input at 60 and 120 (realtime).** The limiter's deadline is waited for at the top of the frame, in `Game_FrameTick`'s delivery, not in `begin_scene` after the
  frame's input and update: a high-resolution waitable timer, then a yield, to the deadline; the frame accumulator is set to it exactly and the clock resumes from it. The
  window's messages are taken after the wait, so the keyboard state the input poll reads is current (SDL's own message loop is off; pads are read at the poll). A loop that
  draws nothing (the menus' limiters, loading) waits for the next whole tick from its third delivery since a scene. 30 keeps retail's order and `Sleep(1)`. `OT_FPS=log`
  prints the shortest and longest frame of each half second (`video: fps 120 (frames 7.10 to 9.60 ms)`) with the game's draws a frame and the GL calls they became (batched: `docs/HAL.md`; `OT_GL_BATCH=0` one call each), then (its line ends with the processor's clock and `on battery` or `on mains` on Linux: a laptop on battery halves the clock, and every time in the line doubles) where the frame's time went (`video: frame split`: the game's
  update less the limiter's wait, the game's drawing, the backend's calls by kind, the present and swap, and the GPU's own time from timestamp queries read a few frames
  late, idle gaps included) and the atmosphere's per-frame counts (`video: atmosphere per frame`: draws in its program, GL calls lit by the lamps, program switches, lamp searches, lamps), and the parts of the split's `draws` time (`video: draw parts per frame`, `sdl_video_gl.cpp` `parts_start`: working out a draw's state, its cover,
  the search for a run to join, the queue, timed at one draw in 16 and scaled up; then the flush's order, upload, depth pre-pass and replay, and what the log's own clock costs),
  the swap (`video: swap per frame`: its time, how much of it the game's thread worked rather than waited, how often it came after the next update (`docs/HAL.md` "The held swap on Mesa"), and on Linux
  the processor time of Mesa's three threads), and the window line is followed by the desktop's refresh rate
  and the vertical sync setting. The launcher warns under the frame rate when vertical sync is not off and the display's refresh is not a whole multiple of the rate
  (`frame_rate_judders`: 120 or 60 on a 144 Hz display).
  `OT_PROFILE=<file>` (diagnosis, not a launcher setting) samples the game's thread about every millisecond, with the stack, and writes the samples at exit;
  `scripts/play/perf/profile.py` names them (`standalone_video.cpp`, `Sampler`). `OT_VIDEO_NORECORD=1` with `OT_VIDEO_DIR` starts the headless video without keeping the frame stream
  (recording it cost a third of the game's update time in a timing run).
