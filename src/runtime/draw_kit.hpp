#pragma once

#include "../hal/video.h"
#include "atmosphere.hpp"
#include "host_options.hpp"
#include "retail_memory.hpp"
#include "retail_services.hpp"
#include "particles.hpp"
#include "weather.hpp"

#include <cstdint>
#include <vector>

namespace opentony::runtime::drawkit {

// Milestone 7c: the draw path of a program with no retail image, on the retail memory model. Retail's D3D_DrawPolygonList walks the frame's ordering table and
// dispatches each packet through D3DPrimitiveDispatchTable (0x0065f82c) to the D3D_Draw* functions, which drive Direct3D 7. The hooked build replaces that walk with an
// adapter over the live process (src/hooks/hal/video_shadow.cpp, the same draws as retail on 1,306 Warehouse frames); this Kit is that adapter again on RetailMemory, drawing
// into the HAL backend the program sets, with the textures of the surface store (the service `ddraw_hal_texture_for`). The scene bracket around it (D3DPoly_StartScene,
// D3D_PresentFrame) and Db_ClearOrderingTable are here too.
//
// Besides the draws, the Kit writes the retail words the walk and the scene functions write, as their disassembly shows (the scene flags and count, the fog threshold and
// yon scale, the device-state caches 0x00549da0..0x00549db8, D3DPolyAlpha, TexpageBlendMode, the packet words 0x0065fc5c / 0x006a0064, the primitive count 0x006a0068,
// the texture descriptor word 0x006a0080, and the handlers' tails: the bound texture 0x006a04c0, the bindings 0x006a0084, the address-mode byte 0x006a04b4).
// tony/standalone_frame.py checks them: after 60 ticks of Options the memory image equals retail's but for stated masks. Milestone 8d added the D3DTLVERTEX staging buffers of
// the PSX handlers (0x00549dc0 textured, 0x00549e30 untextured), which hold the last primitive drawn (7c could not see their absence: the last primitive of the Options frame is
// the mouse cursor, the same as in the start image); tony/draw_oracle.py compares every word of the draw path with retail's functions on one-packet lists. Not written: the
// render and texture-stage states retail sends to the device (the HAL draw state is explicit per draw). Only the hardware renderer exists: a set D3DSoftwareRenderer stops
// the program.

// ---- retail's words ---------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kSceneActive = 0x006a04c4;        // byte: D3DSceneActive
constexpr std::uint32_t kSceneListDrawn = 0x006a04c5;     // byte: D3DSceneListDrawn
constexpr std::uint32_t kSceneCount = 0x006a04b8;         // scenes begun
constexpr std::uint32_t kSceneWord = 0x006a04c0;          // cleared when a scene begins
constexpr std::uint32_t kStagesSet = 0x006a04b4;          // byte: set when a scene begins on the hardware renderer
constexpr std::uint32_t kTexpageBlendMode = 0x006a04bc;
constexpr std::uint32_t kCacheA = 0x00549da0;             // the device-state caches D3DPoly_StartScene resets (-1, then 0 on the hardware renderer)
constexpr std::uint32_t kColorBlendCache = 0x00549da4;    // D3D_SetColorBlendMode's mode
constexpr std::uint32_t kCacheC = 0x00549da8;
constexpr std::uint32_t kDepthCache = 0x00549dac;         // D3D_SetTextureBlendMode's mode: 0 no depth test, 1 test, 2 test and write; -1 after a scene begins
constexpr std::uint32_t kAlphaStageCache = 0x00549db0;    // 1: the alpha stage modulates (a textured PSX packet), 0: it selects
constexpr std::uint32_t kCacheF = 0x00549db4;
constexpr std::uint32_t kCacheG = 0x00549db8;
constexpr std::uint32_t kBoundTexture = 0x006a04c0;       // the surface holder the device has bound (D3D_Draw* handlers; cleared when a scene begins)
constexpr std::uint32_t kBindings = 0x006a0084;           // texture bindings made
constexpr std::uint32_t kPolyAlpha = 0x0069fc60;          // D3DPolyAlpha: the alpha of the packet being drawn
constexpr std::uint32_t kPacketFlags = 0x0065fc5c;        // 0 for a PSX packet, then 8 | the semi-transparency mode << 4
constexpr std::uint32_t kPacketRaw = 0x006a0064;          // byte: the packet's "raw texture" bit (command & 1)
constexpr std::uint32_t kPrimitiveCount = 0x006a0068;     // polygons the D3D_Draw* handlers were given
constexpr std::uint32_t kTextureDescriptor = 0x006a0080;  // the descriptor (+0x14) of the last texture record a packet named
constexpr std::uint32_t kColorLevelRed = 0x006a00b4;      // three 256-entry tables: a colour channel at the device's level, in place
constexpr std::uint32_t kColorLevelGreen = 0x005dd340;
constexpr std::uint32_t kColorLevelBlue = 0x0069fc64;
constexpr std::uint32_t kRedFog = 0x0061d82c;             // four 256 x 256 tables (channel x fog level) that D3D_SetupFog fills
constexpr std::uint32_t kGreenFog = 0x0065fc60;
constexpr std::uint32_t kAlphaFog = 0x0059d340;
constexpr std::uint32_t kBlueFog = 0x005dd740;
constexpr std::uint32_t kFogThreshold = 0x00549d9c;       // float
constexpr std::uint32_t kFogYonScale = 0x00549d98;        // float
constexpr std::uint32_t kDpqMin = 0x00563a44;
constexpr std::uint32_t kViewportEdges = 0x00563a38;      // RenderViewportEdges (a pointer)
constexpr std::uint32_t kMovieRecord = 0x006a69f8;        // the movie's texture record (Bink's surface, set by CreateBinkSurface; audio_movie.cpp's draw_movie_window queues a quad with it)
constexpr std::uint32_t kUnitScale = 0x00518d70;         // RenderProjectionUnitScale (float, 1.0)
constexpr std::uint32_t kVideoFogYonScale = 0x005485a0;   // float
constexpr std::uint32_t kCurrentLevel = 0x0056a898;       // the level in play (0 Hangar .. 12 Warehouse); set at once by a quick start, so it says nothing alone
constexpr std::uint32_t kViewRecord = 0x005620e0;         // the view record (a pointer): its position at +4, its matrix, nine shorts, at +0x74
constexpr std::uint32_t kSplitViewportMode = 0x0056a928;  // the viewport layout (CoreKit::display): 1 side by side, 2 one above the other
constexpr std::uint32_t kSplitViews = 0x0055f7c8;         // the views' records, 0xa4 bytes each (core_kit.hpp kViews): +4 the camera position, +0x74 its matrix
constexpr std::uint32_t kSplitViewStride = 0xa4;
constexpr std::uint32_t kSplitViewportEdges = 0x00533fa8; // the layouts' viewport edges, 0x18 bytes each: layout L's view i at 2L - 1 + i (CoreKit::display)
constexpr std::uint32_t kBackgroundYScale = 0x00549d60;   // float (1.15): the sky models' camera-space y is multiplied by it before the projection (render_model.cpp, state bit 0x10)
constexpr std::uint32_t kPausedWord = 0x00561c04;         // 1 in the pause menu
constexpr std::uint32_t kRunClock = 0x0056e320;           // the simulation time: set to 0 when a run starts (Game_Init's reset), runs only while not paused
constexpr std::uint32_t kSkaterCamera = 0x0056a960;       // the skater camera's record: 0 while a level loads and in the shells, a pointer in play
constexpr std::uint32_t kParkTheme = 0x005614c8;          // a park editor park's theme (level_gen.hpp kTheme): 0 Power Plant and 1 Industrial are indoors, 2 Outdoor and 3 School open air
constexpr std::uint32_t kTextureMode = 0x006a6964;        // D3DTextureMode
constexpr std::uint32_t kSoftwareRenderer = 0x029da3a0;   // D3DSoftwareRenderer
constexpr std::uint32_t kStagingTextured = 0x00549dc0;    // the D3DTLVERTEX staging buffers of the PSX handlers: four 28-byte entries, then four 20-byte ones
constexpr std::uint32_t kStagingPlain = 0x00549e30;
constexpr std::uint32_t kScreenWidth = 0x029da394;
constexpr std::uint32_t kScreenHeight = 0x029da398;

// ---- the program's side ----------------------------------------------------------------------------------------------------
// Where the draws go and what happens at a present. Set by the program (the standalone DLL's exports); the default draws nothing and records nothing, which is what a
// replay or the hooked build gets (the memory effects remain).
struct Output {
    const OtHalVideoBackend* video = nullptr;
    bool record = false;                                       // keep each frame's primitive stream (stream())
    void (*on_present)(std::uint32_t frame, void* user) = nullptr;   // after the HAL presented frame `frame` (0 first)
    void* user = nullptr;
    std::uint32_t (*movie_texture)() = nullptr;                // the HAL texture of the open in-game clip, current, or 0: what the quad of the movie's record (0x006a69f8) shows
    void (*atmosphere)(const OtHalAtmosphere* look) = nullptr; // the video's atmosphere program takes the grade of the scene about to be drawn (atmosphere.hpp); null: it has none
    void (*cover)(const OtHalCover* cover) = nullptr;          // W6: ... and the level's cover map, once a level, for wet ground and settled snow; null: no surface
    void (*look)(const OtHalLook* look) = nullptr;             // the Graphical Enhancements' scene values, once a view, only while one of them is on (look_scene); null: none
    // The HAL texture of a game surface, asked once a textured draw: the program's surface layer answers it directly (the same answer as the service
    // `ddraw_hal_texture_for`, without the named call's strings and copies). Null: the draw asks the service (a test's host, a program that sets none).
    std::uint32_t (*texture_for)(std::uint32_t surface) = nullptr;
    // Button prompts: the HAL texture of a controller button's picture (button_prompts.hpp) for the size it is to be drawn at, and the size it has (another
    // height: it is to be drawn at its own). Null or 0: nothing is drawn
    std::uint32_t (*button_texture)(int picture, int* width, int* height) = nullptr;
    // retail_fixes: whether a game surface's semi-transparent polygons are drawn solid (HalTextureCache::solid). Null: never
    bool (*texture_solid)(std::uint32_t surface) = nullptr;
    // enhancedlights.md: a HAL texture's lamp kind from the video's lit list (0 not lit, else 1 + the kind; rgb_reach: the light's colour and its pool's reach). Null: none
    int (*texture_lit)(std::uint32_t texture, float* rgb_reach) = nullptr;
    // enhancedlights.md L2: the level's lamps, read from its faces with texture_lit, once a level; null: none (the video finds them as they are drawn)
    void (*lamps)(const OtHalLamps* lamps) = nullptr;
};
void set_output(const Output& output);

// What the program changes of the game's picture on its way to the video (the launcher's options, standalone_options.cpp). The default changes nothing: the draws are
// retail's. None of it touches the game's memory.
struct Presentation {
    // A screen wider than 4:3 (the game's screen words say `screen_width`): the 2D layer, which the game lays out by scaling 512 PlayStation columns to the screen's
    // width, keeps the shape it has on a screen `hud_width` wide and sits in the middle. Both 0: off. Equal: the 2D layer is stretched with the screen.
    std::int32_t screen_width = 0;
    std::int32_t hud_width = 0;
    // Each texture drawn with the colour it was made for. The PC port sends every vertex colour through its gamma tables (ColorLevelRed, 0x006a00b4) and multiplies
    // the texel by it once; its replacement bitmaps (NEWTEX, NEWBMP: record flags 4 and 8) were drawn for that. A texture that is still the PlayStation's own (a
    // level's without a replacement, the skaters, the fonts, everything with the "PSX textures" option) was drawn for the PlayStation's blend, texel x colour x 2
    // with 0x80 leaving the texel as it is, and comes out dark and flat through the PC's. With this, such a texture is drawn the PlayStation's way.
    bool psx_colour = false;
};
void set_presentation(const Presentation& presentation);
[[nodiscard]] const Presentation& presentation();

// The primitive stream of the frame being drawn, as the records of an .otvh file (src/hooks/hal/video_shadow.cpp's format: type 1 draw = OtHalDrawState, topology,
// count, vertices; 2 viewport = x, y, w, h; 3 unsupported = command, reason). A draw's texture is the game's surface word (the texture record's word 0), as the shadow
// records it, not the HAL handle. Cleared when a scene begins.
[[nodiscard]] const std::vector<std::uint8_t>& stream();
[[nodiscard]] std::uint32_t stream_records();
// the .otvh file of the stream: header {"OTVH", 1, frame, records} and the records
[[nodiscard]] std::vector<std::uint8_t> stream_file(std::uint32_t frame);

struct Counters {
    std::uint32_t draws = 0;
    std::uint32_t unsupported = 0;
    std::uint32_t presents = 0;
    std::uint32_t packets = 0;           // packets walked (word 4 set)
    std::uint32_t no_texture = 0;        // textured PSX packets without a record, a descriptor or a surface: not drawn, as in retail
    std::uint32_t oversized = 0;         // dropped by the size guard
    std::uint32_t faded = 0;             // general polygons whose every vertex faded out
};
[[nodiscard]] const Counters& counters();

class DrawKit final {
public:
    static constexpr int kFlatScenes = 4;   // scenes in a row with no projected draw before a scene counts as a screen of the 2D layer alone (a loading or menu screen lasts far longer)
    DrawKit(RetailMemory& memory, RetailServices& services) : m_(memory), s_(services) {}

    void clear_ordering_table(std::uint32_t table, std::uint32_t count);   // 0x004d3b00 Db_ClearOrderingTable
    void start_scene(std::uint32_t fog_colour, std::uint32_t clear_colour);   // 0x004d3b40 D3DPoly_StartScene
    void draw_polygon_list(std::uint32_t list);                         // 0x004d3160 D3D_DrawPolygonList
    void present_frame();                                               // 0x004d0c30 D3D_PresentFrame

    // Milestone 8c: the seams of the draw path as natives. The D3D_Draw* handlers (0x004d42f0..0x004d68b0) are what the retail walk calls for one packet with the packet's
    // state already set (kPacketFlags, kPolyAlpha, the caches): `kind` is the PSX command (0x20 F3 ... 0x50 LINE_G2, 0x60 the rectangle, 0xb0 the general polygon). A program
    // that calls one directly gets the draw `walk` would have made after setting that state, from the words as they are.
    void draw_handler(std::uint32_t kind, std::uint32_t packet);
    void set_viewport_rect(std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height);   // 0x004d36c0 D3D_SetViewportRect
    void clear_buffers();                                                                               // 0x004d0ec0 D3D_ClearBuffers: the back buffer black

private:
    void walk(std::uint32_t list);
    void general_polygon(std::uint32_t packet);
    void button_polygon(std::uint32_t packet);
    void psx_polygon(std::uint32_t layout, std::uint32_t packet, bool raw, std::uint32_t alpha, int colour_mode, int depth_mode);
    void psx_tile(std::uint32_t packet, std::int32_t size, std::uint32_t alpha, int colour_mode, int depth_mode);
    void viewport(std::uint32_t packet);
    void stage(bool textured, std::uint32_t count, bool closes);         // the handlers' D3DTLVERTEX staging buffers (8d)
    void handler_tail(std::uint32_t descriptor);                        // the caches and the texture binding of a drawn PSX primitive
    void bind_texture(std::uint32_t descriptor);
    void emit(OtHalDrawState state, std::uint32_t topology, std::uint32_t count);
    void fit_flat(std::uint32_t count);                                  // Presentation: a 2D primitive's corners from the wide screen to the middle
    void place_hud_group(HostOptions::HudGroup& group, float screen, float hud, float height);   // the point an element of the in-level HUD is placed about (host_options.hpp)
    void fit_viewport(OtHalRect& area);                                // Presentation: a part-width view's rectangle to its place in the squeezed 2D layout
    void unsupported(std::uint32_t command, std::uint32_t reason);
    void general_outline(std::uint32_t packet);                         // 0x004d71f0: a general polygon's outline (a line strip)
    void colour_blend_mode(std::uint32_t mode);                         // D3D_SetColorBlendMode's cache
    void depth_mode(std::uint32_t mode);                                // D3D_SetTextureBlendMode's cache
    [[nodiscard]] std::uint32_t level(std::uint32_t colour) const;
    [[nodiscard]] std::uint32_t packet_colour(std::uint32_t packet, std::uint32_t offset, std::uint32_t alpha) const;
    // the fog's numbers, the same for every vertex of a polygon
    struct FogScale {
        bool on = false;
        float threshold = 0.0f;
        float unit = 0.0f;
        float far_edge = 0.0f;
        float reach = 0.0f;    // span x yon
        float fade = 0.0f;     // unit - threshold
    };
    [[nodiscard]] FogScale fog_scale() const;
    [[nodiscard]] static int fog_level(const FogScale& scale, float rhw);
    [[nodiscard]] int fog_level(float rhw) const { return fog_level(fog_scale(), rhw); }
    [[nodiscard]] float f32(std::uint32_t address) const;
    // what runs per polygon or per vertex, over the memory it is given: guest::DirectMemory, or RetailMemory& (direct_memory.hpp); the names without `_in` choose
    template <typename M>
    void colour_blend_mode_in(M m, std::uint32_t mode);
    template <typename M>
    void depth_mode_in(M m, std::uint32_t mode);
    template <typename M>
    [[nodiscard]] std::uint32_t level_in(M m, std::uint32_t colour) const;
    template <typename M>
    [[nodiscard]] FogScale fog_scale_in(M m) const;
    template <typename M>
    [[nodiscard]] std::uint32_t fogged_in(M m, std::uint32_t colour, std::uint32_t alpha, int fog) const;
    template <typename M>
    void general_texture_tail_in(M m, std::uint32_t flags, std::uint32_t descriptor);
    template <typename M>
    void walk_in(M m, std::uint32_t list);
    template <typename M>
    void general_polygon_in(M m, std::uint32_t packet);
    [[nodiscard]] std::uint32_t hal_texture(std::uint32_t surface);
    void software_renderer_check() const;

    RetailMemory& m_;
    RetailServices& s_;
    OtHalVertex fan_[64]{};
    float view_shift_ = 0.0f;      // Presentation: the horizontal shift of the draw about to be emitted (a part-width view's polygon, render_presentation.hpp)
    bool texture_is_hal_ = false;   // the draw about to be emitted has a HAL texture handle in its state, not a game surface word
    std::int32_t hud_group_ = -1;  // the HUD element (host_options().hud_groups) of the packet being walked, or -1
    bool flat_next_ = false;      // fit_flat ran for the draw about to be emitted: it is a 2D layer primitive
    bool scene_projected_ = false;  // the scene being drawn has had a draw that is not of the 2D layer (a level, a model): the next scene's clear keeps the game's colour across a wide screen
    int flat_scenes_ = kFlatScenes;  // (the first scene counts as one) scenes in a row without such a draw: a screen of the 2D layer alone only once there are kFlatScenes, so one scene drawn without the level in play (a flash: no haze, no sky) is not taken for one
    bool double_colour_ = false;  // Presentation::psx_colour: the draw being emitted is a PlayStation texture, texel x colour x 2
    std::uint32_t plain_[64]{};    // its vertex colours before the PC port's colour levels
    // The atmosphere (atmosphere.hpp): a level's world draws carry the light before the fog, the fog amount and their class to the video, which grades them per pixel. Only the
    // copy sent to the video differs (the packet, the recorded stream and the caches are retail's); with the option off none of this is touched.
    bool atmosphere_active_ = false;       // this scene is a level's and the atmosphere is on
    bool imported_level_ = false;            // the scene is a THPS3 or THPS4 level (atmosphere_scene)
    int atmosphere_class_ = -1;            // the draw about to be emitted: an OtHalAtmosphereClass, or -1 (not graded: 2D, effects, the shadow)
    std::uint32_t light_[64]{};            // its vertex colours as the light: the levels applied, the fog not mixed in (alpha as retail's chain leaves it)
    std::uint32_t light_plain_[64]{};      // ... with Presentation::psx_colour, the light before the levels as well
    std::uint8_t fog_amount_[64]{};        // retail's fog level of each vertex, 0 none .. 255 all of the fog colour
    // W3: the sky (sun, moon, stars, the glow of the horizon) is drawn once a scene, additive, just before the first draw of the level's own world; the skater's shadow fades with the sun
    bool sky_pending_ = false;             // this scene has a sky pass still to draw
    atmosphere::SkyView sky_view_{};
    double sky_seconds_ = 0.0;             // the game's time with a pause held (a shooting star runs on it)
    float shadow_fade_ = 1.0f;             // the shadow's strength this scene
    bool shadow_next_ = false;             // the draw about to be emitted is the skater's shadow
    std::vector<OtHalVertex> sky_vertices_;
    bool backdrop_pending_ = false;        // W3 follow-up: this scene's sky gradient is drawn after the clear
    OtHalAtmosphere backdrop_look_{};      // the look it is worked out from (the camera and the two colours)
    // W10: at a chosen hour a level whose sky class is only its sky models has them left out of what the video gets; the program's clouds are drawn with the sky pass instead
    bool own_sky_hidden_ = false;
    atmosphere::Clouds clouds_{};
    std::vector<OtHalVertex> cloud_vertices_;
    // W5: rain and snow, drawn once a scene just before the first draw of the 2D layer (after the world, before the HUD), depth-tested against the world; the cover map of the level is read
    // from the game's memory once (when the environment list changes)
    bool precipitation_pending_ = false;
    weather::Precipitation precipitation_{};
    weather::Camera precipitation_camera_{};
    weather::Cover cover_;
    std::uint32_t cover_head_ = 0;
    int cover_level_ = -1;
    // enhancedlights.md L2: the environment list and level the lamp table was last read for, and the scenes waited (OT_LAMP_DUMP_DELAY)
    std::uint32_t lamps_head_ = 0;
    int lamps_level_ = -1;
    int lamps_wait_ = 0;
    std::vector<OtHalVertex> precipitation_vertices_;
    // W6: how wet the open ground is and how much snow lies on it (stepped on the game's time), and whether the video has this level's cover map
    atmosphere::Surface surface_{};
    int surface_level_ = -1;
    std::uint32_t surface_clock_ = 0;      // the run's clock last scene: it falls back to 0 when a run starts (a retry, a replay), and the ground starts bare again
    atmosphere::DayClock day_clock_{};     // Day to Night: how far the run has gone (atmosphere::day_progress)
    int cover_sent_level_ = -1;
    std::vector<std::int16_t> cover_top_;
    // The Split Screen (host_options().split_screen, layout 1 or 2): the game draws two views in one scene, and the camera words hold the last view's at the scene's start.
    // The backdrop, the sky pass and the rain are then drawn once a view, each from its own view's camera, and the video gets the look again with that camera (its lamps
    // and its pixels' place in the world); the grade is the scene's. Set by atmosphere_scene, used at each viewport the walk sets (split_view_ends, split_view_begins).
    bool split_views_ = false;
    std::uint32_t split_layout_ = 0;
    bool split_backdrop_ = false;
    bool split_sky_ = false;
    bool split_rain_ = false;
    OtHalAtmosphere split_look_{};
    // The Graphical Enhancements (enhancedgraphics.md): the scene's look (colours, the level's haze, the sun in the world), sent once a view with that view's camera
    OtHalLook look_{};
    float look_sun_[3] = {0.0f, 0.0f, 0.0f};
    float atmo_fog_[3] = {0.0f, 0.0f, 0.0f};   // the atmosphere's graded fog colour of this scene (when atmosphere_active_)
    bool look_split_ = false;
    void look_scene(std::uint32_t fog_colour, std::uint32_t clear, bool flat_screen);   // flat_screen: a screen of the 2D layer alone (no haze)
    void look_view(std::uint32_t view, std::uint32_t edges);
    void split_view_ends();                                                              // before a viewport change: the view being left gets its rain
    void split_view_begins(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h);   // after it: a player's view gets its camera, backdrop and sky
    void precipitation_pass();   // E7: the particle layer (particles.hpp): the rain and snow, and the dust in the beams
    // The ride's marks, smoke, shadow and lights (ride.hpp; plans golfcart.md C2): with the particle layer, before it; nothing without a ride
    void ride_scene(bool flat_screen);
    // The gap gates (gap_gates.hpp): over the world and under the particle layer, once a view; nothing with the switch off
    void gates_scene(bool flat_screen);
    void gates_pass();
    bool gates_pending_ = false;
    bool split_gates_ = false;
    weather::Camera gates_camera_{};
    int gates_player_ = 0;
    std::vector<OtHalVertex> gates_vertices_;
    void ride_pass();
    bool ride_pending_ = false;
    weather::Camera ride_camera_{};
    void backdrop_pass();
    // E7, ambient effects (host_options().ambient): dust in the indoor levels' light beams. The beams are the scene's additive world draws, kept as they go by (emit) while
    // dust is wanted; the motes are drawn with the rain's pass, from the same camera, and the beams forgotten there (one view's beams light that view's dust).
    void ambient_scene(bool flat_screen);
    void particle_camera(std::uint32_t view, std::uint32_t edges);
    [[nodiscard]] bool particles_pending() const { return precipitation_pending_ || dust_pending_ || mist_pending_; }
    // E9, ground mist (the atmosphere's mist=, weather only): wisps over the open ground, drawn with the rain's pass from the same camera
    bool mist_pending_ = false;
    bool split_mist_ = false;
    particles::Mist mist_{};
    double mist_seconds_ = 0.0;
    std::vector<OtHalVertex> mist_vertices_;
    bool dust_pending_ = false;
    bool split_dust_ = false;
    bool beams_wanted_ = false;
    double dust_seconds_ = 0.0;
    particles::Dust dust_{};
    particles::Beams beams_;
    std::vector<OtHalVertex> particle_additive_;
    void sky_pass();
    void atmosphere_scene(std::uint32_t fog_colour, std::uint32_t& clear);   // start_scene: the grade of this scene, handed to the video; the clear colour graded
    [[nodiscard]] bool psx_texture(std::uint32_t descriptor) const;   // Presentation::psx_colour and the texture record is not one of the PC port's bitmaps
};

}  // namespace opentony::runtime::drawkit
