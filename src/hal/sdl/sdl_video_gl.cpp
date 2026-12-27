#include "sdl_internal.h"
#include "sdl_video.h"

#define GL_GLEXT_PROTOTYPES 1
#include <SDL3/SDL_opengl.h>

#include "../texture_key_hash.h"
#include "lit_textures.h"
#include "swap_hold.h"

#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#endif

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

// Video service on SDL3 + OpenGL 3.3 core (docs/HAL.md, "Video").
//
// Frames render into an offscreen framebuffer of the mode's size, so
// read_back is independent of the window; present blits it to the window.
// Vertices arrive pre-transformed as Direct3D 7 submits them (OtHalVertex),
// and the shaders reproduce its conventions: pixel centres on integer
// coordinates, depth 0..1, w = 1/rhw so every attribute interpolates
// perspective-correctly as a Direct3D 7 device does today (the retail
// D3DRS_TEXTUREPERSPECTIVE switch is ignored by current implementations),
// flat shading from each triangle's first vertex.
//
// The target need not have the mode's size (ot_hal_sdl_video_gl_options): the
// vertices stay in mode pixels and the viewport stretches them over a target
// of any size, multisampled or not, so the game's 640 x 480 picture can be
// drawn at the window's resolution. With no options set every call is what
// it was before they existed.

namespace {

// OpenGL entry points, resolved through SDL_GL_GetProcAddress.
#define OT_GL_FUNCTIONS(X)                                                                                         \
    X(glGetString) X(glGetError) X(glViewport) X(glScissor) X(glEnable) X(glDisable) X(glClearColor)              \
    X(glClearDepth) X(glClear) X(glBlendFuncSeparate) X(glBlendEquation) X(glDepthFunc) X(glDepthMask) X(glPolygonOffset)            \
    X(glFinish) X(glFlush) X(glGenTextures) X(glDeleteTextures) X(glBindTexture) X(glTexImage2D) X(glTexSubImage2D) X(glTexParameteri)  \
    X(glPixelStorei) X(glActiveTexture) X(glReadPixels) X(glCreateShader) X(glShaderSource) X(glCompileShader)    \
    X(glGetShaderiv) X(glGetShaderInfoLog) X(glCreateProgram) X(glAttachShader) X(glLinkProgram)                  \
    X(glGetProgramiv) X(glGetProgramInfoLog) X(glUseProgram) X(glGetUniformLocation) X(glUniform1i)               \
    X(glUniform1f) X(glUniform4f) X(glGenVertexArrays) X(glBindVertexArray) X(glGenBuffers) X(glBindBuffer)       \
    X(glBufferData) X(glVertexAttribPointer) X(glEnableVertexAttribArray) X(glGenFramebuffers)                    \
    X(glBindFramebuffer) X(glFramebufferRenderbuffer) X(glGenRenderbuffers) X(glBindRenderbuffer)                 \
    X(glRenderbufferStorage) X(glCheckFramebufferStatus) X(glBlitFramebuffer) X(glDeleteFramebuffers)             \
    X(glDeleteRenderbuffers) X(glDeleteBuffers) X(glDeleteVertexArrays) X(glDeleteProgram) X(glDeleteShader)      \
    X(glProvokingVertex) X(glDrawArrays) X(glGetIntegerv) X(glRenderbufferStorageMultisample)                      \
    X(glFramebufferTexture2D) X(glUniform2f)                                                                       \
    X(glGenerateMipmap) X(glGetFloatv) X(glGetStringi) X(glGenSamplers) X(glDeleteSamplers) X(glBindSampler)      \
    X(glSamplerParameteri) X(glSamplerParameterf) X(glGetTexImage) X(glTexImage2DMultisample) X(glDrawBuffer) X(glReadBuffer) X(glUniform2i) X(glUniform4fv) \
    X(glDrawBuffers) X(glClearBufferfv) X(glColorMask) X(glMultiDrawArrays) X(glDepthRange)

struct GlApi {
#define OT_GL_POINTER(name) decltype(&::name) name;
    OT_GL_FUNCTIONS(OT_GL_POINTER)
#undef OT_GL_POINTER
};
GlApi gl;

const char *kVertexShader =
    "#version 330 core\n"
    "layout(location = 0) in vec4 a_position;\n" // x, y, z, rhw
    "layout(location = 1) in vec4 a_color;\n"
    "layout(location = 2) in vec2 a_uv;\n"
    "invariant gl_Position;\n"  // the depth pre-pass (kDepthOnlyFragmentShader) draws the same triangles to the same depths, bit for bit
    "uniform vec4 u_target;\n" // width, height, perspective (0/1)
    "out vec4 v_color;\n"
    "flat out vec4 v_flat_color;\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    vec2 pixel = a_position.xy + vec2(0.5);\n"
    "    vec2 ndc = vec2(pixel.x / u_target.x * 2.0 - 1.0, 1.0 - pixel.y / u_target.y * 2.0);\n"
    "    float w = (u_target.z != 0.0 && a_position.w > 0.0) ? 1.0 / a_position.w : 1.0;\n"
    "    gl_Position = vec4(ndc * w, (a_position.z * 2.0 - 1.0) * w, w);\n"
    "    v_color = a_color;\n"
    "    v_flat_color = a_color;\n"
    "    v_uv = a_uv;\n"
    "}\n";

// The depth pre-pass (depth_first): kVertexShader with nothing to colour
const char *kDepthOnlyFragmentShader =
    "#version 330 core\n"
    "void main() {}\n";

const char *kFragmentShader =
    "#version 330 core\n"
    "in vec4 v_color;\n"
    "flat in vec4 v_flat_color;\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_texture;\n"
    "uniform int u_mode;\n" // 0 colour, 1 texture, 2 texture x colour
    "uniform int u_flat;\n"
    "uniform int u_alpha_test;\n"
    "uniform float u_alpha_ref;\n"
    "uniform int u_coverage;\n" // alpha-to-coverage: the alpha is sharpened around one half and left to the multisample coverage
    "uniform vec2 u_sharp;\n"   // sharp 2D: the texture's size in texels (0 = off). Each texel keeps its whole area, only the last output pixel at its edge blends
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec4 color = u_flat != 0 ? v_flat_color : v_color;\n"
    "    vec4 result = color;\n"
    "    vec2 uv = v_uv;\n"
    "    if (u_sharp.x != 0.0) {\n"
    "        vec2 t = v_uv * u_sharp;\n"
    "        vec2 w = clamp(fwidth(t), vec2(1e-4), vec2(1.0));\n" // texels per output pixel; 1 or more = plain bilinear
    "        w = mix(w, vec2(1.0), 0.4);\n"                       // played at 4K, the full-sharp edge was a touch hard: 60% of the way from bilinear (w = 1) to sharp
    "        vec2 off = fract(t) - vec2(0.5);\n"
    "        vec2 range = vec2(0.5) - vec2(0.5) * w;\n"
    "        uv = (floor(t) + vec2(0.5) + (off - clamp(off, -range, range)) / w) / u_sharp;\n"
    "    }\n"
    "    if (u_mode == 1) result = texture(u_texture, uv);\n"
    "    else if (u_mode == 2) result = texture(u_texture, uv) * color;\n"
    "    else if (u_mode == 3) result = texture(u_texture, uv) * color * vec4(2.0, 2.0, 2.0, 1.0);\n"
    "    if (u_alpha_test != 0 && result.a <= u_alpha_ref) discard;\n"
    "    if (u_coverage != 0) result.a = clamp((result.a - 0.5) / max(fwidth(result.a), 1e-4) + 0.5, 0.0, 1.0);\n"
    "    o_color = result;\n"
    "}\n";

// The atmosphere's program (weather.md, W2), built the first time the host hands over a grade (ot_hal_sdl_video_gl_atmosphere): the draws that carry
// OT_HAL_DRAW_ATMOSPHERE use it, every other draw the program above, untouched. The vertex colour of such a draw is the light before the fog and the specular alpha is
// 255 minus the fog amount. Per pixel: grade the light by the draw's class (gamma, gain, saturation, floor), mix the fog colour in by the vertex's fog amount or the
// haze's (the nearer of the two never makes the fog thinner), then texel x colour as the draw's mode says. With the identity grade and a fog colour the game's own this is
// the fixed pipeline's picture (the fog mixed into the vertex colour first, then the texel multiplied in: that is retail's order, and the texel is tinted by the fog).
const char *kAtmosphereVertexShader =
    "#version 330 core\n"
    "layout(location = 0) in vec4 a_position;\n"
    "layout(location = 1) in vec4 a_color;\n"
    "layout(location = 2) in vec2 a_uv;\n"
    "layout(location = 3) in vec4 a_specular;\n" // alpha: 255 minus the fog amount
    "invariant gl_Position;\n"
    "uniform vec4 u_target;\n"
    "out vec4 v_color;\n"
    "flat out vec4 v_flat_color;\n"
    "out vec2 v_uv;\n"
    "out float v_fog;\n"
    "void main() {\n"
    "    vec2 pixel = a_position.xy + vec2(0.5);\n"
    "    vec2 ndc = vec2(pixel.x / u_target.x * 2.0 - 1.0, 1.0 - pixel.y / u_target.y * 2.0);\n"
    "    float w = (u_target.z != 0.0 && a_position.w > 0.0) ? 1.0 / a_position.w : 1.0;\n"
    "    gl_Position = vec4(ndc * w, (a_position.z * 2.0 - 1.0) * w, w);\n"
    "    v_color = a_color;\n"
    "    v_flat_color = a_color;\n"
    "    v_uv = a_uv;\n"
    "    v_fog = a_specular.a;\n"
    "}\n";

// The text has no OT_LAMPS, OT_SURF or OT_SKY of its own: atmosphere_source puts them after its #version line, a set for each kind of draw (AtmoKind).
const char *kAtmosphereFragmentShader =
    "#version 330 core\n"
    "in vec4 v_color;\n"
    "flat in vec4 v_flat_color;\n"
    "in vec2 v_uv;\n"
    "in float v_fog;\n"
    "uniform sampler2D u_texture;\n"
    "uniform int u_mode;\n"
    "uniform int u_flat;\n"
    "uniform int u_alpha_test;\n"
    "uniform float u_alpha_ref;\n"
    "uniform int u_coverage;\n"
    "uniform vec4 u_grade;\n"    // this draw's class: gain rgb, gamma
    "uniform vec4 u_tone;\n"     // saturation, floor
    "uniform vec4 u_fog;\n"      // fog colour rgb, haze strength (0 for the sky: it has no fog)
    "uniform float u_distance;\n" // a pixel's distance as a part of the far plane = w * u_distance
    "uniform vec4 u_lit;\n"      // this draw's lit texture (W4): lights on (this texture's own), lights off, gain, kind (0 none, 1 a lit texture, 2 a blended one, 3 daylight that fades by night: .y)
    "uniform vec4 u_lit_kind;\n" // E4b: warm (1: the light is a lamp's warm orange), how much the light dims when off (0.45 a sign's, 1 a lamp's), 0, 0
    "uniform vec4 u_view_pos;\n" // the camera in the world
    "uniform vec4 u_view_inv[3];\n" // the inverse of the view matrix, a row each
    "uniform vec4 u_proj;\n"     // focal, cx, cy, the sky models' y stretch (0: none)
    "uniform vec4 u_screen;\n"   // the game's picture size, the render target's size
    "uniform int u_lamps;\n"     // lamps lighting what is near them (0: none)
    "uniform float u_lamp_gain;\n" // how much of it this draw takes (the skater a little less than the world) x the night's strength
    // enhancedlights.md L3: every lamp of the level. u_lamp_data (unit 4): a texel a lamp in one row (lamp_pack: the place's three floats, then the colour and the reach
    // in one word: one read a lamp, 2026-12-25; it was two, and one more for its index). u_lamp_grid (unit 5): an x/z grid, kLampCellTexels texels of four 16-bit numbers a
    // cell side by side: the count (its low 8 bits; above it the first and last slab of height the cell's pools reach, 4 bits each), then up to 24 lamp indices; u_lamp_at: the
    // grid's corner x, z, 1 / cell; u_lamp_box: the lowest height a pool reaches, 1 / slab, the cells across and down (textureSize asks the sampler)
    "uniform usampler2D u_lamp_data;\n"
    "uniform usampler2D u_lamp_grid;\n"
    "uniform vec4 u_lamp_at;\n"
    "uniform vec4 u_lamp_box;\n"
    "uniform int u_sky_on;\n"    // a sky model of a level whose sky class is only sky models (W3 follow-up): recolour it and (1; not 2) fade its band's edges into the sky behind
    "uniform vec4 u_sky_h;\n"    // the sky behind: rgb at the horizon
    "uniform vec4 u_sky_z;\n"    // rgb overhead, w how far the texels are turned grey
    "uniform vec4 u_sky_band[64];\n" // the band's lowest and highest elevation (as its sine) in 128 bins of azimuth, two to a vec4 (lowest > highest: not seen)
    "uniform int u_surf;\n"      // W6: this draw's ground answers the weather (a projected, unblended world draw with the level's cover map)
    "uniform vec4 u_surface;\n"  // wet, snow cover, ripples (raining now), the game's seconds
    "uniform vec4 u_reflect;\n"  // rgb: the sky the wet ground shows at a grazing angle
    "uniform sampler2D u_cover;\n" // the cover map: the topmost surface's height (world y, down positive) of each cell, 32767 none
    "uniform vec4 u_cover_at;\n" // the map's corner x, z, 1 / cell, the height above a pixel that makes a roof
    "out vec4 o_color;\n"
    // W6's helpers: a fixed hash of a cell (the host's own numbers, never the game's), value noise on the world's ground plane, the rings of drops landing
    "uint hash_u(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }\n"
    "float hash2(ivec2 c) { return float(hash_u(uint(c.x) * 0x9e3779b1u ^ hash_u(uint(c.y) + 0x632be5abu)) >> 8) * (1.0 / 16777216.0); }\n"
    "float vnoise(vec2 x) {\n"
    "    vec2 i = floor(x);\n"
    "    vec2 f = x - i;\n"
    "    vec2 u = f * f * (3.0 - 2.0 * f);\n"
    "    ivec2 c = ivec2(i) + ivec2(65536);\n"
    "    return mix(mix(hash2(c), hash2(c + ivec2(1, 0)), u.x), mix(hash2(c + ivec2(0, 1)), hash2(c + ivec2(1, 1)), u.x), u.y);\n"
    "}\n"
    // how open the sky is over a pixel, 0..1: each of the four nearest cells is open when its topmost surface is not a roof's height above the pixel; blended over a cell, so the
    // dry ground under a roof has a soft edge
    "float cover_open(vec3 p) {\n"
    "    vec2 c = (p.xz - u_cover_at.xy) * u_cover_at.z - vec2(0.5);\n"
    "    vec2 i = floor(c);\n"
    "    vec2 f = c - i;\n"
    "    ivec2 size = textureSize(u_cover, 0);\n"
    "    float o = 0.0;\n"
    "    for (int k = 0; k < 4; ++k) {\n"
    "        ivec2 q = ivec2(i) + ivec2(k & 1, k >> 1);\n"
    "        float top = (q.x < 0 || q.y < 0 || q.x >= size.x || q.y >= size.y) ? 32767.0 : texelFetch(u_cover, q, 0).r;\n"
    "        float w = ((k & 1) == 1 ? f.x : 1.0 - f.x) * ((k >> 1) == 1 ? f.y : 1.0 - f.y);\n"
    "        o += (top >= p.y - u_cover_at.w ? 1.0 : 0.0) * w;\n"
    "    }\n"
    "    return smoothstep(0.0, 1.0, o);\n"
    "}\n"
    // rings where drops land: two offset grids of 56-unit cells, a ring in each that grows from its own point and fades, each on its own phase
    "float ripple(vec2 q, float t) {\n"
    "    float r = 0.0;\n"
    "    for (int layer = 0; layer < 2; ++layer) {\n"
    "        vec2 g = q / 56.0 + vec2(float(layer) * 0.5);\n"
    "        vec2 i = floor(g);\n"
    "        ivec2 c = ivec2(i) + ivec2(65536 + layer * 977);\n"
    "        float ph = fract(t * 1.4 + hash2(c));\n"
    "        vec2 centre = i + vec2(0.3) + 0.4 * vec2(hash2(c + ivec2(13, 7)), hash2(c + ivec2(5, 31)));\n"
    "        float d = length(g - centre) * 56.0;\n"
    "        float x = (d - ph * 18.0) / 2.5;\n"
    "        r += exp(-x * x) * (1.0 - ph) * step(0.55, hash2(c + ivec2(71, 3)));\n"
    "    }\n"
    "    return r;\n"
    "}\n"
    // lamp_pack's colour (its top two bits are the reach: kLampReach, kBulbReach, kFloodReach)
    "vec3 lamp_colour(uint word) { return vec3(float(word & 1023u), float((word >> 10) & 1023u), float((word >> 20) & 1023u)) * (2.5 / 1023.0); }\n"
    // the face's direction from the screen derivatives' product n: a unit long (nl: its length before; 0: none) and turned toward the camera
    "void face_normal(vec3 p, inout vec3 n, out float nl) {\n"
    "    nl = length(n);\n"
    "    n = nl > 0.0 ? n / nl : vec3(0.0, -1.0, 0.0);\n"
    "    if (dot(n, u_view_pos.xyz - p) < 0.0) n = -n;\n"
    "}\n"
    "void main() {\n"
    "    vec4 color = u_flat != 0 ? v_flat_color : v_color;\n"
    "    vec3 light = color.rgb;\n"
    "    if (OT_SKY != 0) light = mix(light, vec3(dot(light, vec3(0.299, 0.587, 0.114))), u_sky_z.w);\n"
    "    if (u_grade.w != 1.0) light = pow(max(light, vec3(0.0)), vec3(u_grade.w));\n"
    "    light *= u_grade.rgb;\n"
    "    if (u_tone.x != 1.0) light = mix(vec3(dot(light, vec3(0.299, 0.587, 0.114))), light, u_tone.x);\n"
    "    light = max(light, vec3(u_tone.y));\n"
    // lamp light on what is near a lit face: the pixel's place in the world from its depth (the plan's W1: world = cam + R^-1 ((x - cx) / rhw, (y - cy) / rhw, f / rhw)), the face's
    // direction from the screen derivatives (turned toward the camera: what is seen faces it), a soft pool by distance, kept off faces that point away from the lamp
    "    vec3 p = vec3(0.0);\n"
    "    vec3 n = vec3(0.0, -1.0, 0.0);\n"
    "    float nl = 0.0;\n"
    "    vec3 lamp = vec3(0.0);\n"
    "    if (OT_LAMPS || OT_SURF) {\n"
    "        vec2 px = vec2(gl_FragCoord.x / u_screen.z * u_screen.x, (1.0 - gl_FragCoord.y / u_screen.w) * u_screen.y) - vec2(0.5);\n"
    "        vec3 v = vec3(px.x - u_proj.y, px.y - u_proj.z, u_proj.x) / gl_FragCoord.w;\n"
    "        p = u_view_pos.xyz + vec3(dot(u_view_inv[0].xyz, v), dot(u_view_inv[1].xyz, v), dot(u_view_inv[2].xyz, v));\n"
    "        n = cross(dFdx(p), dFdy(p));\n"
    "        if (OT_SURF) face_normal(p, n, nl);\n"
    "    }\n"
    // 2026-12-19: not on a lit face (a window, a lamp): it glows already, and its own lamp sits 16 units off it, where the derivative normal's noise far away
    // turned its pool on and off from frame to frame (a New York window flickered)
    "    if (OT_LAMPS && (u_lit.w < 0.5 || u_lit.w > 2.5)) {\n"
    "        ivec2 cell = ivec2(floor((p.xz - u_lamp_at.xy) * u_lamp_at.z));\n"
    "        ivec2 cells = ivec2(u_lamp_box.zw);\n"
    "        uvec4 four = uvec4(0u);\n"
    "        if (cell.x >= 0 && cell.y >= 0 && cell.x < cells.x && cell.y < cells.y) four = texelFetch(u_lamp_grid, ivec2(cell.x * 7, cell.y), 0);\n"
    // most pixels have no lamp (three in four of Tokyo's faces): above or below every pool of the cell its list is not read, and all that only lamps need is worked out in here
    "        int slab = int(floor((p.y - u_lamp_box.x) * u_lamp_box.y));\n"
    "        int count = slab >= int((four.x >> 8) & 15u) && slab <= int(four.x >> 12) ? int(four.x & 255u) : 0;\n"
    "        if (count > 0) {\n"
    "            if (!OT_SURF) face_normal(p, n, nl);\n"
    // the lamps of one kind (colour and reach: a level has a few) lie together in a cell's list, so the colour is worked out once a kind and only the strengths are summed
    "            uint kind = 0u;\n"
    "            float per_reach = 0.0;\n"
    "            float sum = 0.0;\n"
    "            for (int k = 1; k <= count; ++k) {\n"
    // the next index is moved into x: an index worked out in the shader (four[k & 3]) is dear on Intel graphics
    "                if ((k & 3) == 0) four = texelFetch(u_lamp_grid, ivec2(cell.x * 7 + (k >> 2), cell.y), 0);\n"
    "                else four = four.yzwx;\n"
    "                uvec4 at = texelFetch(u_lamp_data, ivec2(int(four.x), 0), 0);\n"
    "                if (at.w != kind) {\n"
    "                    lamp += lamp_colour(kind) * sum;\n"
    "                    sum = 0.0;\n"
    "                    kind = at.w;\n"
    "                    per_reach = 1.0 / ((kind >> 30) == 0u ? 650.0 : (kind >> 30) == 1u ? 1900.0 : 4200.0);\n"
    "                }\n"
    "                vec3 d = uintBitsToFloat(at.xyz) - p;\n"
    "                float dd = dot(d, d);\n"
    "                float per = inversesqrt(max(dd, 1.0));\n"
    "                float f = max(1.0 - dd * per * per_reach, 0.0);\n"
    "                float t = clamp(dot(n, d) * per * (1.0 / 0.6) + (0.2 / 0.6), 0.0, 1.0);\n"
    "                sum += f * f * (nl > 0.0 ? t * t * (3.0 - 2.0 * t) : 0.5);\n"
    "            }\n"
    "            lamp += lamp_colour(kind) * sum;\n"
    "            lamp *= u_lamp_gain * (u_mode == 3 ? 0.5 : 1.0);\n"
    "            light += lamp;\n"
    "        }\n"
    "    }\n"
    "    float fog = clamp(1.0 - v_fog, 0.0, 1.0);\n"
    "    if (u_fog.w > 0.0) fog = max(fog, u_fog.w * clamp((u_distance / gl_FragCoord.w - 0.1) / 0.9, 0.0, 1.0));\n"
    "    vec3 raw = mix(color.rgb, u_fog.rgb, fog);\n" // the light as the art has it, before the grade (the lit texels use it)
    "    vec3 graded = light;\n"   // the graded light before the fog (settled snow is lit by it)
    "    light = mix(light, u_fog.rgb, fog);\n"
    "    vec4 lit = vec4(light, color.a);\n"
    "    vec4 result = lit;\n"
    "    vec4 tex = vec4(1.0);\n"
    "    if (u_mode >= 1) tex = texture(u_texture, v_uv);\n"
    "    if (OT_SKY != 0) tex.rgb = mix(tex.rgb, vec3(dot(tex.rgb, vec3(0.299, 0.587, 0.114))), u_sky_z.w);\n"
    // W6: the ground answers the weather. Where the sky is open over a pixel (the cover map) the paint darkens and deepens when wet (walls less than the ground), and on flat
    // ground a slow noise picks puddles, darker still; snow lies on faces that point up, through a noise edge that grows from patches to a blanket with the cover, never on a
    // face steeper than about 40 degrees, and capped so the paint underneath shows a little
    "    float wet = 0.0;\n"
    "    float puddle = 0.0;\n"
    "    float snow = 0.0;\n"
    "    float upness = 0.0;\n"
    "    float nearby = 0.0;\n"
    "    float paint = dot(tex.rgb, vec3(0.299, 0.587, 0.114));\n"
    "    if (OT_SURF && u_mode >= 2) {\n"
    "        float open = cover_open(p);\n"
    "        upness = nl > 0.0 ? -n.y : 0.0;\n"
    "        nearby = 1.0 - smoothstep(2200.0, 4200.0, length(p - u_view_pos.xyz));\n"
    "        if (u_surface.x > 0.0) {\n"
    "            wet = u_surface.x * open;\n"
    "            puddle = wet * smoothstep(0.85, 0.97, upness) * smoothstep(0.56, 0.72, vnoise(p.xz / 420.0) * 0.7 + vnoise(p.xz / 130.0) * 0.3);\n"
    "            float darken = wet * mix(0.45, 1.0, smoothstep(0.3, 0.8, upness));\n"
    "            vec3 soaked = max(mix(vec3(paint), tex.rgb, 1.3) * 0.6, vec3(0.0));\n"
    "            tex.rgb = mix(tex.rgb, soaked, clamp(darken * 0.85 + puddle * 0.15, 0.0, 1.0)) * (1.0 - 0.25 * puddle);\n"
    "        }\n"
    "        if (u_surface.y > 0.0) {\n"
    "            float pattern = vnoise(p.xz / 300.0) * 0.6 + vnoise(p.xz / 90.0) * 0.3 + mix(0.5, vnoise(p.xz / 23.0), nearby) * 0.1;\n"
    "            float edge = 1.0 - u_surface.y * 1.15;\n"
    "            snow = smoothstep(edge - 0.04, edge + 0.04, pattern) * open * smoothstep(0.74, 0.90, upness) * 0.78;\n"
    "        }\n"
    "    }\n"
    "    if (u_mode == 1) result = tex;\n"
    "    else if (u_mode == 2) result = tex * lit;\n"
    "    else if (u_mode == 3) result = tex * lit * vec4(2.0, 2.0, 2.0, 1.0);\n"
    // a lit texture (a window, a lamp, a sign): its bright texels keep the art's light, not the night's, and gain a little; with the lights off they are dimmed, and a blended one
    // (a glow) is faded out
    // daylight drawn additively indoors (a sunbeam, the glare on a window): faded out by the night (2026-12-05)
    "    if (u_lit.w > 2.5) {\n"
    "        result.rgb *= 1.0 - u_lit.y;\n"
    "    } else if (u_lit.w > 0.5 && u_mode >= 2) {\n"
    "        float blended = step(1.5, u_lit.w);\n"
    "        float mask = mix(smoothstep(0.55, 0.85, max(tex.r, max(tex.g, tex.b))), 1.0, blended);\n"
    "        vec3 emit = tex.rgb * (raw * (1.0 + 1.5 * u_lit.z) + vec3(0.2 * u_lit.z * (1.0 - fog))) * (u_mode == 3 ? 2.0 : 1.0);\n"
    // E4b: a lamp or a window lights warm whatever colour the art painted it (its brightness kept, a little more)
    "        if (u_lit_kind.x > 0.5) emit = vec3(1.0, 0.70, 0.38) * (dot(emit, vec3(0.299, 0.587, 0.114)) * 1.25);\n"
    "        result.rgb = mix(result.rgb, emit, mask * u_lit.x);\n"
    "        result.rgb *= 1.0 - mix(u_lit_kind.y, 1.0, blended) * u_lit.y * mask;\n"
    "    }\n"
    // W6: the snow, lit as the ground is and fogged as a texture is (the paint shows faintly through it); then the wet ground's sheen: the sky's colour (and the lamps' light)
    // at grazing angles (Schlick's curve), stronger on the puddles, with the rings of the rain on them near the camera
    "    if (OT_SURF && u_mode >= 2) {\n"
    "        if (snow > 0.0) {\n"
    "            float scale = u_mode == 3 ? 2.0 : 1.0;\n"
    "            vec3 lit_snow = mix(graded * (u_mode == 3 ? 0.85 : 1.45), u_fog.rgb, fog) * scale;\n"
    "            vec3 flake = vec3(0.90, 0.93, 0.98) * mix(0.62, 1.0, clamp(paint * 1.6, 0.0, 1.0));\n"
    "            result.rgb = mix(result.rgb, min(flake * lit_snow, vec3(1.0)), snow);\n"
    "        }\n"
    "        if (wet > 0.0) {\n"
    "            float ndv = clamp(dot(n, normalize(u_view_pos.xyz - p)), 0.0, 1.0);\n"
    "            float fresnel = 0.03 + 0.97 * pow(1.0 - ndv, 5.0);\n"
    "            float rings = u_surface.z > 0.0 ? ripple(p.xz, u_surface.w) * nearby : 0.0;\n"
    "            float face = smoothstep(0.5, 0.9, upness);\n"
    "            float sheen = face * (wet * 0.22 + puddle * 0.38) * fresnel * (1.0 + 1.5 * rings) + face * rings * (wet * 0.015 + puddle * 0.05);\n"
    "            result.rgb += (u_reflect.rgb + lamp * 1.5) * sheen * (1.0 - fog);\n"
    "        }\n"
    "    }\n"
    // the sky model's band: the pixel's view ray (W1's formula without the depth), its elevation and azimuth; near the band's lowest and highest elevation at that azimuth
    // (interpolated between the bins) the model fades into the sky behind it, which the host drew with the same gradient
    "    if (OT_SKY == 1) {\n"
    "        vec2 px = vec2(gl_FragCoord.x / u_screen.z * u_screen.x, (1.0 - gl_FragCoord.y / u_screen.w) * u_screen.y) - vec2(0.5);\n"
    "        vec3 v = vec3(px.x - u_proj.y, px.y - u_proj.z, u_proj.x);\n"
    "        vec3 d = normalize(vec3(dot(u_view_inv[0].xyz, v), dot(u_view_inv[1].xyz, v), dot(u_view_inv[2].xyz, v)));\n"
    "        float e = asin(clamp(-d.y, -1.0, 1.0));\n"
    // the direction of the model the pixel shows: the game stretched the sky models' y in the camera before the projection, so their band sits higher or lower on the
    // screen with the camera's pitch; undone, the band's edges are where they were learned at any pitch
    "        vec3 vm = vec3(v.x, v.y / (u_proj.w > 0.0 ? u_proj.w : 1.0), v.z);\n"
    "        vec3 m = normalize(vec3(dot(u_view_inv[0].xyz, vm), dot(u_view_inv[1].xyz, vm), dot(u_view_inv[2].xyz, vm)));\n"
    "        float sn = clamp(-m.y, -1.0, 1.0);\n"
    "        float f = (atan(m.z, m.x) + 3.14159265) / 6.2831853 * 128.0 - 0.5;\n"
    "        float fl = floor(f);\n"
    "        int i0 = int(mod(fl, 128.0));\n"
    "        int i1 = int(mod(fl + 1.0, 128.0));\n"
    "        vec4 q0 = u_sky_band[i0 / 2];\n"
    "        vec4 q1 = u_sky_band[i1 / 2];\n"
    "        vec2 b0 = (i0 % 2) == 0 ? q0.xy : q0.zw;\n"
    "        vec2 b1 = (i1 % 2) == 0 ? q1.xy : q1.zw;\n"
    "        bool s0 = b0.x <= b0.y;\n"
    "        bool s1 = b1.x <= b1.y;\n"
    "        if (s0 || s1) {\n"
    "            vec2 b = (s0 && s1) ? mix(b0, b1, f - fl) : (s0 ? b0 : b1);\n"
    "            float w = clamp((b.y - b.x) * 0.25, 0.02, 0.14);\n"
    "            float edge = smoothstep(b.x, b.x + w, sn) * (1.0 - smoothstep(b.y - w, b.y, sn));\n"
    "            vec3 behind = mix(u_sky_h.rgb, u_sky_z.rgb, smoothstep(0.0, 0.698, e));\n"
    "            result.rgb = mix(behind, result.rgb, edge);\n"
    "        }\n"
    "    }\n"
    "    if (u_alpha_test != 0 && result.a <= u_alpha_ref) discard;\n"
    "    if (u_coverage != 0) result.a = clamp((result.a - 0.5) / max(fwidth(result.a), 1e-4) + 0.5, 0.0, 1.0);\n"
    "    o_color = result;\n"
    "}\n";

// The curved screen (g_options.crt_curve), shared by every present shader (with_curve puts it after the #version line): a barrel warp in which each axis bulges by the
// square of the other (1/32 across, 1/24 down at the corners), the screen's edge a rounded rectangle (corner radius 3% of the height) faded over one output pixel. Returns
// the warped uv and, in edge, the coverage of the output pixel (1 inside, 0 outside: black). u_curve 0 returns the uv as it came.
const char *kCurveGlsl =
    "uniform float u_curve;\n" // 1: the curved screen
    "uniform vec2 u_shown;\n"  // the shown rectangle in output pixels
    "vec2 curve_warp(vec2 v, out float edge) {\n"
    "    edge = 1.0;\n"
    "    if (u_curve < 0.5) return v;\n"
    "    vec2 c = v * 2.0 - vec2(1.0);\n"
    "    c *= vec2(1.0 + c.y * c.y / 32.0, 1.0 + c.x * c.x / 24.0);\n"
    "    vec2 uv = c * 0.5 + vec2(0.5);\n"
    "    float radius = 0.03 * u_shown.y;\n"
    "    vec2 q = abs(uv - vec2(0.5)) * u_shown - (u_shown * 0.5 - vec2(radius));\n"
    "    float outside = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - radius;\n"
    "    edge = clamp(0.5 - outside, 0.0, 1.0);\n"
    "    return uv;\n"
    "}\n";

// The picture over the window: a triangle over the viewport, which is the picture's own rectangle, so a fragment is a texel
const char *kOverlayFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_image;\n"
    "uniform float u_right;\n" // where the game's picture ends: nothing over the black bar beside it
    "out vec4 o_color;\n"
    "void main() {\n"
    "    if (gl_FragCoord.x >= u_right) discard;\n"
    "    o_color = texture(u_image, vec2(v_uv.x, 1.0 - v_uv.y));\n"
    "}\n";

// The present of OT_HAL_SDL_PRESENT_SHARP: one triangle over the shown rectangle; each source texel keeps its whole
// area and only the last output pixel at its edges is blended with the neighbour ("sharp bilinear").
const char *kPresentVertexShader =
    "#version 330 core\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "    v_uv = corner;\n"
    "    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

const char *kPresentFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_image;\n"
    "uniform vec2 u_source;\n" // the image's size in texels
    "uniform vec2 u_scale;\n"  // output pixels per texel
    "out vec4 o_color;\n"
    "void main() {\n"
    "    float edge;\n"
    "    vec2 uv = curve_warp(v_uv, edge);\n"
    "    if (edge <= 0.0) {\n"
    "        o_color = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec2 texel = uv * u_source;\n"
    "    vec2 scale = max(floor(u_scale), vec2(1.0));\n"
    "    vec2 range = vec2(0.5) - vec2(0.5) / scale;\n"
    "    vec2 off = fract(texel) - vec2(0.5);\n"
    "    vec2 f = (off - clamp(off, -range, range)) * scale + vec2(0.5);\n"
    "    o_color = vec4(texture(u_image, (floor(texel) + f) / u_source).rgb * edge, 1.0);\n"
    "}\n";

// The present of a target larger than the rectangle it is shown in: a box filter over each output pixel's footprint in the source, as taps.x x taps.y bilinear taps
// spread evenly across it (taps = the footprint's size in texels, rounded up). Uses the present's vertex shader; the source is sampled with linear filtering.
const char *kDownsampleFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_image;\n"
    "uniform vec2 u_source;\n" // the image's size in texels
    "uniform vec2 u_ratio;\n"  // source texels per output pixel
    "uniform vec2 u_taps;\n"   // taps across and down (whole numbers)
    "out vec4 o_color;\n"
    "void main() {\n"
    "    float edge;\n"
    "    vec2 uv = curve_warp(v_uv, edge);\n"
    "    if (edge <= 0.0) {\n"
    "        o_color = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec2 centre = uv * u_source;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    for (int j = 0; j < int(u_taps.y); ++j) {\n"
    "        for (int i = 0; i < int(u_taps.x); ++i) {\n"
    "            vec2 along = (vec2(float(i), float(j)) + vec2(0.5)) / u_taps - vec2(0.5);\n"
    "            sum += texture(u_image, (centre + along * u_ratio) / u_source).rgb;\n"
    "        }\n"
    "    }\n"
    "    o_color = vec4(sum / (u_taps.x * u_taps.y) * edge, 1.0);\n"
    "}\n";

// The CRT present (OT_HAL_SDL_PRESENT_CRT), written for this project (no shader pack). Per output pixel, 4 sub-samples across its height, so a window height that is not a
// multiple of the source's gives no moire: each takes the source line it falls in (never blending lines, so the lines stay distinct), 3 taps across the line (a soft
// blur of about one source pixel), and a beam profile down the line: a Gaussian that is wider on bright pixels, so bright pixels darken less between lines. u_mask (the
// output has at least 4 pixels a texel across) adds a faint red, green, blue column mask. The curved screen is not part of it: curve_warp, when g_options.crt_curve is on.
const char *kCrtFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_image;\n"
    "uniform vec2 u_source;\n" // the image's size in texels
    "uniform vec2 u_scale;\n"  // output pixels per texel
    "uniform float u_mask;\n"  // 1: the aperture mask
    "out vec4 o_color;\n"
    "void main() {\n"
    "    float edge;\n"
    "    vec2 uv = curve_warp(v_uv, edge);\n"
    "    if (edge <= 0.0) {\n"
    "        o_color = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec2 texel = uv * u_source;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    for (int k = 0; k < 4; ++k) {\n"
    "        float y = texel.y + ((float(k) + 0.5) / 4.0 - 0.5) / u_scale.y;\n"
    "        float row = floor(y);\n"
    "        float dy = y - row - 0.5;\n"
    "        float v = (row + 0.5) / u_source.y;\n"
    "        vec3 c = texture(u_image, vec2((texel.x - 0.75) / u_source.x, v)).rgb * 0.25 + texture(u_image, vec2(texel.x / u_source.x, v)).rgb * 0.5 +\n"
    "                 texture(u_image, vec2((texel.x + 0.75) / u_source.x, v)).rgb * 0.25;\n"
    "        float sigma = mix(0.22, 0.40, dot(c, vec3(0.299, 0.587, 0.114)));\n"
    "        sum += c * exp(-dy * dy / (2.0 * sigma * sigma));\n"
    "    }\n"
    "    vec3 colour = sum * (1.35 / 4.0);\n"
    "    if (u_mask > 0.5) {\n"
    "        int column = int(mod(floor(gl_FragCoord.x), 3.0));\n"
    "        vec3 mask = vec3(0.72);\n"
    "        mask[column] = 1.0;\n"
    "        colour *= mask * 1.18;\n"
    "    }\n"
    "    o_color = vec4(min(colour, vec3(1.0)) * edge, 1.0);\n"
    "}\n";

// The present of the curved screen when no other present shader is wanted (a linear or nearest scaling): the picture through curve_warp, read with the texture's own
// linear filter, or (u_nearest) by the nearest texel.
const char *kPlainFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_image;\n"
    "uniform vec2 u_source;\n"   // the image's size in texels
    "uniform float u_nearest;\n" // 1: the nearest texel
    "out vec4 o_color;\n"
    "void main() {\n"
    "    float edge;\n"
    "    vec2 uv = curve_warp(v_uv, edge);\n"
    "    if (edge <= 0.0) {\n"
    "        o_color = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec3 colour = u_nearest > 0.5 ? texelFetch(u_image, ivec2(clamp(floor(uv * u_source), vec2(0.0), u_source - vec2(1.0))), 0).rgb : texture(u_image, uv).rgb;\n"
    "    o_color = vec4(colour * edge, 1.0);\n"
    "}\n";

// The PlayStation dither (g_options.psx_dither), over the finished single-sample picture at its own size: the console added this 4 x 4 matrix to each 8-bit channel
// before dropping the low three bits (psx-spx, "GPU Rendering Attributes", dithering; Nocash's PSX specifications). Applied here to the whole picture, not only to the
// shaded polygons as the console did. Output: 5 bits a channel, expanded back to 8 (c * 255 / 31).
const char *kDitherFragmentShader =
    "#version 330 core\n"
    "uniform sampler2D u_image;\n"
    "uniform ivec2 u_size;\n"
    "out vec4 o_color;\n"
    "const int kMatrix[16] = int[16](-4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2);\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    int d = kMatrix[((u_size.y - 1 - p.y) & 3) * 4 + (p.x & 3)];\n"
    "    vec3 c = floor(texelFetch(u_image, p, 0).rgb * 255.0 + 0.5) + float(d);\n"
    "    c = floor(clamp(c, 0.0, 255.0) / 8.0);\n"
    "    o_color = vec4(c / 31.0, 1.0);\n"
    "}\n";

// Ambient occlusion (g_options.ambient_occlusion). Depth is the game's reciprocal z = near / depth (larger is nearer, cleared to 0), so a view-space position is
// proportional to (ndc x tan_x, ndc y tan_y, 1) / z in units of the near plane. The near plane's size and the field of view are not known to the backend (they are the
// game's, in guest memory): the radius, the field of view and the strengths below were tuned by eye against the Warehouse, the School and New York.
// Pass 1 (half resolution): from a copy of the depth, per pixel the view position, a normal from the smaller depth step on each axis, and taps spread on a
// spiral (rotated per pixel by interleaved gradient noise) within a radius that shrinks with distance; a tap occludes by how far above the surface plane it
// lies, fading out with its distance from the pixel. Output: occlusion (r) and the depth (g, for the blur and the upsample).
// Pass 2: a separable 7-tap blur, weighted by depth similarity. Pass 3 (full resolution): a bilateral upsample of the occlusion multiplied onto the colour.
const char *kAoFragmentShader =
    "#version 330 core\n"
    "uniform sampler2D u_depth;\n"
    "uniform vec4 u_size;\n"   // full width, full height
    "uniform vec4 u_params;\n" // radius (near units), strength, tan of half the vertical field of view, bias
    "uniform int u_taps;\n"
    "out vec2 o_color;\n"
    "float depth_at(ivec2 p) { return texelFetch(u_depth, clamp(p, ivec2(0), ivec2(u_size.xy) - ivec2(1)), 0).r; }\n"
    "vec3 view_pos(vec2 pixel, float z) {\n"
    "    vec2 ndc = pixel / u_size.xy * 2.0 - 1.0;\n"
    "    float tan_y = u_params.z;\n"
    "    return vec3(ndc.x * tan_y * u_size.x / u_size.y, ndc.y * tan_y, 1.0) / max(z, 1e-5);\n"
    "}\n"
    "void main() {\n"
    "    ivec2 base = ivec2(gl_FragCoord.xy) * 2;\n"
    "    float z = depth_at(base);\n"
    "    if (z <= 1e-5) { o_color = vec2(1.0, 0.0); return; }\n"
    "    vec2 centre = vec2(base) + 0.5;\n"
    "    vec3 p = view_pos(centre, z);\n"
    "    float zr = depth_at(base + ivec2(2, 0)); float zl = depth_at(base - ivec2(2, 0));\n"
    "    float zu = depth_at(base + ivec2(0, 2)); float zd = depth_at(base - ivec2(0, 2));\n"
    "    vec3 dx = abs(1.0 / max(zr, 1e-5) - 1.0 / z) < abs(1.0 / z - 1.0 / max(zl, 1e-5)) ? view_pos(centre + vec2(2.0, 0.0), zr) - p : p - view_pos(centre - vec2(2.0, 0.0), zl);\n"
    "    vec3 dy = abs(1.0 / max(zu, 1e-5) - 1.0 / z) < abs(1.0 / z - 1.0 / max(zd, 1e-5)) ? view_pos(centre + vec2(0.0, 2.0), zu) - p : p - view_pos(centre - vec2(0.0, 2.0), zd);\n"
    "    vec3 n = normalize(cross(dx, dy));\n"
    "    if (dot(n, p) > 0.0) n = -n;\n"
    "    float radius = u_params.x;\n"
    "    float focal = u_size.y / (2.0 * u_params.z);\n"
    "    float reach = clamp(radius * z * focal, 3.0, 0.08 * u_size.y);\n"
    "    float noise = fract(52.9829189 * fract(dot(vec2(base), vec2(0.06711056, 0.00583715))));\n"
    "    float sum = 0.0;\n"
    "    for (int i = 0; i < u_taps; ++i) {\n"
    "        float a = float(i) * 2.399963 + noise * 6.2831853;\n"
    "        float r = sqrt((float(i) + 0.5) / float(u_taps));\n"
    "        vec2 sp = centre + vec2(cos(a), sin(a)) * r * reach;\n"
    "        float zs = depth_at(ivec2(sp));\n"
    "        if (zs <= 1e-5) continue;\n"
    "        vec3 v = view_pos(vec2(ivec2(sp)) + 0.5, zs) - p;\n"
    "        float dist = max(length(v), 1e-5);\n"
    "        float occlusion = max(dot(n, v) / dist - u_params.w, 0.0);\n"
    "        sum += occlusion * (1.0 - smoothstep(0.6 * radius, 1.6 * radius, dist));\n"
    "    }\n"
    "    o_color = vec2(clamp(1.0 - u_params.y * sum / float(u_taps), 0.0, 1.0), z);\n"
    "}\n";

const char *kAoBlurFragmentShader =
    "#version 330 core\n"
    "uniform sampler2D u_ao;\n"
    "uniform ivec2 u_dir;\n"
    "out vec2 o_color;\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    ivec2 last = textureSize(u_ao, 0) - ivec2(1);\n"
    "    vec2 c = texelFetch(u_ao, p, 0).rg;\n"
    "    if (c.g <= 0.0) { o_color = c; return; }\n"
    "    float sum = c.r * 4.0;\n"
    "    float total = 4.0;\n"
    "    for (int i = -3; i <= 3; ++i) {\n"
    "        if (i == 0) continue;\n"
    "        vec2 s = texelFetch(u_ao, clamp(p + i * u_dir, ivec2(0), last), 0).rg;\n"
    "        float w = s.g > 0.0 ? float(4 - abs(i)) * exp(-abs(s.g / c.g - 1.0) * 30.0) : 0.0;\n"
    "        sum += s.r * w;\n"
    "        total += w;\n"
    "    }\n"
    "    o_color = vec2(sum / total, c.g);\n"
    "}\n";

const char *kAoCompositeFragmentShader =
    "#version 330 core\n"
    "uniform sampler2D u_depth;\n"
    "uniform sampler2D u_ao;\n"
    "uniform vec2 u_fade;\n" // the depth (reciprocal) below which the occlusion fades out, and the depth at which it is whole
    "out vec4 o_color;\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    float z = texelFetch(u_depth, p, 0).r;\n"
    "    if (z <= 1e-5) { o_color = vec4(1.0); return; }\n"
    "    ivec2 last = textureSize(u_ao, 0) - ivec2(1);\n"
    "    vec2 h = (vec2(p) + 0.5) * 0.5 - 0.5;\n"
    "    ivec2 b = ivec2(floor(h));\n"
    "    vec2 f = h - vec2(b);\n"
    "    float sum = 0.0;\n"
    "    float total = 0.0;\n"
    "    for (int k = 0; k < 4; ++k) {\n"
    "        ivec2 at = b + ivec2(k & 1, k >> 1);\n"
    "        vec2 s = texelFetch(u_ao, clamp(at, ivec2(0), last), 0).rg;\n"
    "        float bilinear = ((k & 1) != 0 ? f.x : 1.0 - f.x) * ((k >> 1) != 0 ? f.y : 1.0 - f.y);\n"
    "        float w = s.g > 0.0 ? bilinear * exp(-abs(s.g / z - 1.0) * 30.0) : 0.0;\n"
    "        sum += s.r * w;\n"
    "        total += w;\n"
    "    }\n"
    "    float ao = total > 1e-4 ? sum / total : 1.0;\n"
    "    ao = mix(1.0, ao, smoothstep(u_fade.x, u_fade.y, z));\n"
    "    o_color = vec4(ao, ao, ao, 1.0);\n"
    "}\n";

// The world pass's debug view (OT_WORLD_DEBUG=distance): each world pixel's distance from the camera, from the depth copy alone. The game's z is near / Z and rhw
// focal / Z (weather.cpp), so Z = near / z, and the pixel's view-space position is (x - cx, y - cy, focal) Z / focal (W1). u_proj: focal, cx, cy (game pixels),
// near / focal; u_size: target width, height, game width, height. Bands of 4096 world units: red fract(d / 4096), green the band number's parity, blue the
// depth along the view axis with a focal of 320 assumed. Without the projection (no atmosphere scene) only blue is drawn. The sky (cleared depth) is left black.
// E2, distance haze (enhancedgraphics.md; OtHalLook): air over the world, from the depth copy alone, blended over the world's pixels before the 2D layer. A pixel's
// view-space position is (x - cx, y - cy, focal) Z / focal with Z / focal = (near / focal) / z (as the debug view); its place relative to the camera is view_inv times that.
// h = 1 - exp(-(max(0, d - start) x density)^2), the density thinned with the height of the ray's middle above the camera (world y points down); the sky (cleared depth, or
// beyond u_shape's far edge: the sky models at the background's depth) gets a band at the horizon only, so it keeps its colours. The band is broad (about 30 degrees):
// the distant scenery shares the sky's depth, and a narrow one drew a hard line across a backdrop building at the camera's eye level that rode up and down with it. Towards the sun (view space) the colour
// warms. Output alpha is the haze amount (u_haze.a the most: the strength), blended over the colour; the target's alpha is kept.
const char *kHazeFragmentShader =
    "#version 330 core\n"
    "uniform sampler2D u_depth;\n"
    "uniform vec4 u_size;\n"      // target width, height, game width, height
    "uniform vec4 u_proj;\n"      // focal, cx, cy, near / focal
    "uniform vec4 u_inv0;\n"
    "uniform vec4 u_inv1;\n"
    "uniform vec4 u_inv2;\n"
    "uniform vec4 u_haze;\n"      // rgb, the most
    "uniform vec4 u_shape;\n"     // start, density, height falloff, sun warmth
    "uniform vec4 u_sun;\n"       // view-space direction, above the horizon
    "out vec4 o_color;\n"
    "void main() {\n"
    "    float z = texelFetch(u_depth, ivec2(gl_FragCoord.xy), 0).r;\n"
    "    vec2 px = vec2(gl_FragCoord.x / u_size.x * u_size.z, (1.0 - gl_FragCoord.y / u_size.y) * u_size.w) - vec2(0.5);\n"
    "    vec3 ray = vec3(px.x - u_proj.y, px.y - u_proj.z, u_proj.x);\n"
    "    vec3 world_ray = vec3(dot(u_inv0.xyz, ray), dot(u_inv1.xyz, ray), dot(u_inv2.xyz, ray));\n"
    "    float d = z > 1e-6 ? length(ray) * u_proj.w / z : 1e30;\n"
    "    float far_edge = u_shape.x + 6.0 / u_shape.y;\n"
    "    float h;\n"
    "    if (d > far_edge) {\n"
    "        float up = -normalize(world_ray).y;\n"
    "        h = 0.85 * (1.0 - smoothstep(-0.08, 0.45, up));\n"
    "    } else {\n"
    "        float above = -world_ray.y * (d / length(ray));\n"
    "        float density = u_shape.y * min(1.2, exp(-0.5 * above / u_shape.z));\n"   // smooth through the camera's height (a step there drew a line at eye level)

    "        float t = max(0.0, d - u_shape.x) * density;\n"
    "        h = 1.0 - exp(-t * t);\n"
    "    }\n"
    "    float towards = max(0.0, dot(normalize(ray), u_sun.xyz));\n"
    "    float warm = towards * towards * towards * towards * u_shape.w * u_sun.w;\n"
    "    vec3 colour = mix(u_haze.rgb, clamp(u_haze.rgb * vec3(1.20, 1.0, 0.72) + vec3(0.10, 0.05, 0.0), 0.0, 1.0), warm);\n"
    "    o_color = vec4(colour, h * u_haze.a);\n"
    "}\n";

// E3, film grain and vignette (enhancedgraphics.md): one draw over the view's world (u_rect, target pixels), blended as dst x 2 x src (GL_DST_COLOR, GL_SRC_COLOR), so
// src 0.5 keeps the pixel: no colour copy. The vignette is a soft oval of the view, darkening its corners by at most u_params.y; the grain is monochrome hash noise in cells
// of u_params.z target pixels (about one output pixel, so a supersampled target's downsample does not average it away), new u_params.w times a second (film's 24), at most
// +-u_params.x. Multiplied, so it is strongest in the light parts and leaves black black.
const char *kLensFragmentShader =
    "#version 330 core\n"
    "uniform vec4 u_rect;\n"     // view left, bottom, width, height in target pixels
    "uniform vec4 u_params;\n"   // grain amount, vignette amount, grain cell, seed
    "out vec4 o_color;\n"
    "float hash(vec3 p) {\n"
    "    p = fract(p * vec3(0.1031, 0.1030, 0.0973));\n"
    "    p += dot(p, p.yxz + 33.33);\n"
    "    return fract((p.x + p.y) * p.z);\n"
    "}\n"
    "void main() {\n"
    "    vec2 uv = (gl_FragCoord.xy - u_rect.xy) / u_rect.zw * 2.0 - 1.0;\n"
    "    float r = length(uv) * 0.7071;\n"
    "    float v = 1.0 - u_params.y * smoothstep(0.35, 1.0, r);\n"
    "    vec2 cell = floor(gl_FragCoord.xy / u_params.z);\n"
    "    float n = hash(vec3(cell, u_params.w)) + hash(vec3(cell + 17.0, u_params.w + 0.5)) - 1.0;\n"   // triangular, -1..1
    "    float k = v * (1.0 + n * u_params.x);\n"
    "    o_color = vec4(vec3(0.5 * k), 1.0);\n"
    "}\n";

// E4, glow (enhancedgraphics.md): what gives off light glows, chosen by the light mask, never by brightness alone. With g_options.glow the two draw programs get a second
// output (glow_variant): o_mask, the draw's light weight, written to the target's second colour attachment with the draw's own blend (additive lights add, glass over a light
// lowers it, an opaque face puts 0 over what it hides). u_glow: x the weight of the whole draw (an additive world draw: the game's glows, sparks, beams), y that of a lit
// texture's bright texels (lit_textures.h). The pass: the colour times the mask, plus the sky round the sun (from the look), at half resolution, then a dual-filter blur
// (kGlowLevels levels down and up again) added back over the world.
const char *kGlowMaskPlain =
    "    float glow_b = max(result.r, max(result.g, result.b));\n"
    "    float glow_m = u_glow.x >= 0.0 ? u_glow.x * glow_b : -u_glow.x * smoothstep(0.45, 0.9, glow_b);\n"
    "    if (u_glow.y > 0.0 && u_mode >= 1) { vec4 glow_t = texture(u_texture, uv); glow_m = max(glow_m, u_glow.y * smoothstep(0.55, 0.85, max(glow_t.r, max(glow_t.g, glow_t.b)))); }\n"
    "    o_mask = vec4(glow_m, glow_m, glow_m, result.a);\n";
// with an atmosphere a lit texture glows as much as its lights are on (u_lit.x, the night's `on`)
const char *kGlowMaskAtmosphere =
    "    float glow_b = max(result.r, max(result.g, result.b));\n"
    "    float glow_m = u_glow.x >= 0.0 ? u_glow.x * glow_b : -u_glow.x * smoothstep(0.45, 0.9, glow_b);\n"
    "    if (u_glow.y > 0.0 && u_mode >= 1) glow_m = max(glow_m, u_glow.y * smoothstep(0.55, 0.85, max(tex.r, max(tex.g, tex.b))) * (u_lit.w > 0.5 && u_lit.w < 2.5 ? u_lit.x : 1.0));\n"
    "    o_mask = vec4(glow_m, glow_m, glow_m, result.a);\n";

// The source at half resolution: each half pixel averages its 2 x 2 (bilinear between the texel centres) of colour x mask. Sky pixels (the far depth) round the sun add
// the sky's own colour: a small bright core and a broad soft halo, u_params.y of it. A soft knee drops what is too dim to show.
// E4b: u_look is the look's glow: the sun's warmth (1 low in the sky), how clear the sky is (0 overcast, rain, snow), the halo's spread, 1 when the host's sky draws the
// sun and the moon itself (they are in the mask then: only the halo is made here, never the core).
const char *kGlowPrefilterFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_color;\n"
    "uniform sampler2D u_mask;\n"
    "uniform sampler2D u_depth;\n"
    "uniform vec4 u_size;\n"     // target width, height, game width, height
    "uniform vec4 u_proj;\n"     // focal, cx, cy, near / focal
    "uniform vec4 u_sun;\n"      // view-space direction, above the horizon
    "uniform vec4 u_params;\n"   // knee, sun share
    "uniform vec4 u_look;\n"     // warmth, clear, spread, the host draws the bodies
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec3 c = texture(u_color, v_uv).rgb;\n"
    "    vec3 src = c * clamp(texture(u_mask, v_uv).r, 0.0, 1.0);\n"
    "    if (u_sun.w > 0.0 && u_proj.x > 0.0 && u_params.y > 0.0) {\n"
    "        float z = texture(u_depth, v_uv).r;\n"
    "        float sky = 1.0 - smoothstep(0.0015, 0.003, z);\n"
    "        vec2 px = vec2(v_uv.x * u_size.z, (1.0 - v_uv.y) * u_size.w) - vec2(0.5);\n"
    "        float t = max(0.0, dot(normalize(vec3(px.x - u_proj.y, px.y - u_proj.z, u_proj.x)), u_sun.xyz));\n"
    // low in the sky the halo is wide and orange; overcast leaves only a faint broad brightening where the sun is behind the cloud
    "        float warm = u_look.x;\n"
    "        float core = u_look.w > 0.5 ? 0.0 : pow(t, 600.0) * u_look.y;\n"
    "        float halo = pow(t, mix(40.0, 16.0, warm)) * mix(0.3, 0.4, warm) * u_look.y;\n"
    "        float veil = pow(t, 6.0) * 0.25 * (1.0 - u_look.y);\n"
    "        vec3 tint = mix(vec3(1.0), vec3(1.35, 0.85, 0.45), warm);\n"
    "        src += c * tint * (sky * (core + halo + veil) * u_params.y * u_sun.w);\n"
    "    }\n"
    "    float b = max(src.r, max(src.g, src.b));\n"
    "    o_color = vec4(src * smoothstep(0.0, u_params.x, b), 1.0);\n"
    "}\n";

// E4b, the lights on wet ground: a streak below each light (a reflection's smear on a wet street), from the half-resolution source: taps going down the screen, fading
const char *kGlowStreakFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_src;\n"
    "uniform vec2 u_texel;\n"   // a tap's step (the streak's length / taps), in uv
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec3 s = vec3(0.0);\n"
    "    float total = 0.0;\n"
    "    for (int k = 1; k <= 32; ++k) {\n"
    "        float w = exp(-float(k) / 12.0);\n"
    "        s += texture(u_src, v_uv + vec2(0.0, float(k) * u_texel.y)).rgb * w;\n"   // what is above this pixel smears down onto it
    "        total += w;\n"
    "    }\n"
    "    o_color = vec4(s / total * 2.0, 1.0);\n"
    "}\n";

// Dual filter, down: the centre and four diagonal taps of the larger level (u_texel: its texel)
const char *kGlowDownFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_src;\n"
    "uniform vec2 u_texel;\n"
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec2 h = u_texel;\n"
    "    vec3 s = texture(u_src, v_uv).rgb * 4.0;\n"
    "    s += texture(u_src, v_uv + vec2(-h.x, -h.y)).rgb + texture(u_src, v_uv + vec2(h.x, -h.y)).rgb;\n"
    "    s += texture(u_src, v_uv + vec2(-h.x, h.y)).rgb + texture(u_src, v_uv + vec2(h.x, h.y)).rgb;\n"
    "    o_color = vec4(s / 8.0, 1.0);\n"
    "}\n";

// Dual filter, up: eight taps of the smaller level (u_texel: its texel), added to the larger one's own (blend ONE, ONE)
const char *kGlowUpFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_src;\n"
    "uniform vec2 u_texel;\n"
    "uniform float u_gain;\n"   // E4b: the halo's spread (more of the wider levels in mist, rain and snow)
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec2 h = u_texel;\n"
    "    vec3 s = texture(u_src, v_uv + vec2(-2.0 * h.x, 0.0)).rgb + texture(u_src, v_uv + vec2(2.0 * h.x, 0.0)).rgb;\n"
    "    s += texture(u_src, v_uv + vec2(0.0, -2.0 * h.y)).rgb + texture(u_src, v_uv + vec2(0.0, 2.0 * h.y)).rgb;\n"
    "    s += (texture(u_src, v_uv + vec2(-h.x, h.y)).rgb + texture(u_src, v_uv + vec2(h.x, h.y)).rgb) * 2.0;\n"
    "    s += (texture(u_src, v_uv + vec2(-h.x, -h.y)).rgb + texture(u_src, v_uv + vec2(h.x, -h.y)).rgb) * 2.0;\n"
    "    o_color = vec4(s / 12.0 * u_gain, 1.0);\n"
    "}\n";

// The blurred light over the world (blend ONE, ONE inside the view's world)
const char *kGlowCompositeFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_src;\n"
    "uniform sampler2D u_streak;\n"
    "uniform float u_strength;\n"
    "uniform float u_wet;\n"   // E4b: the streaks' share (0: none)
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec3 g = texture(u_src, v_uv).rgb;\n"
    "    if (u_wet > 0.0) g += texture(u_streak, v_uv).rgb * u_wet;\n"
    "    o_color = vec4(g * u_strength, 0.0);\n"
    "}\n";

// E5, sun shafts (enhancedgraphics.md): light from the sky round the sun, smeared towards the sun's place on screen, so what stands in front of the sky (geometry has
// depth, the sky has none) cuts rays out of it. The source, at half resolution: sky pixels (the far depth, as the glow's) weighted by how near the sun they are (a dark
// cloud over the sun gives less): one number a pixel, the warm sun's colour is the composite's. Only with a chosen hour, outdoors (the look's glow[3]).
const char *kShaftSourceFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_color;\n"
    "uniform sampler2D u_depth;\n"
    "uniform vec4 u_size;\n"     // target width, height, game width, height
    "uniform vec4 u_proj;\n"     // focal, cx, cy, near / focal
    "uniform vec4 u_sun;\n"      // view-space direction, above the horizon
    "out vec4 o_color;\n"
    "void main() {\n"
    "    float z = texture(u_depth, v_uv).r;\n"
    "    float sky = z <= 1e-6 ? 1.0 : 0.0;\n"
    "    vec2 px = vec2(v_uv.x * u_size.z, (1.0 - v_uv.y) * u_size.w) - vec2(0.5);\n"
    "    float t = max(0.0, dot(normalize(vec3(px.x - u_proj.y, px.y - u_proj.z, u_proj.x)), u_sun.xyz));\n"
    "    float near_sun = pow(t, 16.0) * 0.45 + pow(t, 400.0) * 3.0;\n"
    "    vec3 c = texture(u_color, v_uv).rgb;\n"
    "    float b = max(c.r, max(c.g, c.b));\n"   // a cloud drawn over the sun dims it
    "    o_color = vec4(sky * near_sun * (0.35 + 0.65 * smoothstep(0.25, 0.85, b)), 0.0, 0.0, 1.0);\n"
    "}\n";

// The radial blur: each pixel gathers the source along the way to the sun (u_sun_uv, which may be off the screen), the far taps weaker; a per-pixel start offset hides the
// taps' steps
const char *kShaftBlurFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_src;\n"
    "uniform vec2 u_sun_uv;\n"
    "uniform vec4 u_blur;\n"     // length (of the way to the sun), decay per tap
    "out vec4 o_color;\n"
    "void main() {\n"
    "    const int taps = 48;\n"
    "    vec2 step_uv = (u_sun_uv - v_uv) * (u_blur.x / float(taps));\n"
    "    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n"
    "    vec2 uv = v_uv + step_uv * jitter;\n"
    "    float sum = 0.0;\n"
    "    float w = 1.0;\n"
    "    for (int k = 0; k < taps; ++k) {\n"
    "        sum += texture(u_src, uv).r * w;\n"
    "        w *= u_blur.y;\n"
    "        uv += step_uv;\n"
    "    }\n"
    "    o_color = vec4(sum * (2.0 / float(taps)), 0.0, 0.0, 1.0);\n"
    "}\n";

// The rays over the world (blend ONE, ONE inside the view's world): u_gain is the strength, the tint and the fade as the sun leaves the screen
const char *kShaftCompositeFragmentShader =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_src;\n"
    "uniform vec4 u_gain;\n"
    "out vec4 o_color;\n"
    "void main() {\n"
    "    o_color = vec4(texture(u_src, v_uv).r * vec3(1.0, 0.86, 0.66) * u_gain.rgb, 0.0);\n"
    "}\n";

const char *kWorldDebugFragmentShader =
    "#version 330 core\n"
    "uniform sampler2D u_depth;\n"
    "uniform vec4 u_size;\n"
    "uniform vec4 u_proj;\n"
    "out vec4 o_color;\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    float z = texelFetch(u_depth, p, 0).r;\n"
    "    if (z <= 1e-5 || u_proj.w <= 0.0) { o_color = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"
    "    float zf = u_proj.w / z;\n"   // Z / focal
    "    vec2 px = vec2(gl_FragCoord.x / u_size.x * u_size.z, (1.0 - gl_FragCoord.y / u_size.y) * u_size.w) - vec2(0.5);\n"
    "    float axis = zf * (u_proj.x > 0.0 ? u_proj.x : 320.0);\n"
    "    float blue = fract(axis / 4096.0);\n"
    "    if (u_proj.x <= 0.0) { o_color = vec4(0.0, 0.0, blue, 1.0); return; }\n"
    "    float d = length(vec3(px.x - u_proj.y, px.y - u_proj.z, u_proj.x)) * zf;\n"
    "    float band = floor(d / 4096.0);\n"
    "    o_color = vec4(fract(d / 4096.0), mod(band, 2.0) * 0.6, 0.0, 1.0);\n"
    "}\n";

const uint32_t kMaxTextures = 8192;
const uint32_t kMaxPalettes = 1024;

struct Texture {
    GLuint name;
    int32_t width;
    int32_t height;
    uint32_t format;
    OtHalHandle palette;
    uint32_t palette_version; // indexed textures: the version last converted
    uint8_t *indices;         // indexed textures: texels kept for palette changes
    uint8_t mips_dirty;       // level 0 changed since the mip chain was built (or it never was)
    uint8_t cutout;           // 0 not looked at since level 0 changed, 1 a cut-out (alpha only 0 or 255, some of each), 2 not
    uint8_t solid;            // 1: every texel of level 0 (the pack's picture, when it has one) is known to have alpha 255, so an alpha-blended draw of it covers (run_covers)
    // texture pack (g_options.texture_pack): width and height stay what the game thinks (its sprite rectangles, the 2D layer); the GL texture has the real size
    int32_t real_width;
    int32_t real_height;
    uint8_t replaced;         // level 0 is a picture from the pack; `cutout` was settled from the original texels and stays
    uint8_t hashed;           // the last whole upload was hashed: `key` is its key (replaced or not)
    uint8_t logged;           // texture_pack_log: bit 0 a 2D draw of this upload was logged, bit 1 a world draw
    uint64_t key;
    uint32_t serial;          // which upload (or creation) of this texture it is now, from g_pack_serial: a picture decoded for an earlier one is not used
    uint32_t pending;         // the job (its slot + 1) decoding this upload's picture, which a draw waits for (pack_settle); 0 none, or none that is waited for
    uint8_t pending_plain;    // that picture cannot change how a draw is set up (not a cut-out): the draw is queued, the flush waits
    uint32_t queued_in;       // g_flushes when a draw of it was last queued: equal to it now, the queue may hold one
    // lit textures (weather.md, W4; only with the atmosphere's list on): a whole upload whose key is on the list is a light source
    uint8_t lit;
    uint8_t lit_offset;       // 0..255 from the key: this texture's lights come on a little before or after the rest at dusk
    float lit_rgb[3];         // the mean colour of its bright texels (the colour of the light it throws on what is near it)
    uint8_t lit_kind;         // E4b: 0 the art's colour (a sign), 1 warm (a lamp, a window: warm light, off by day outdoors), 2 steady (on at every hour), 3 a bulb (warm at night, its own paint by day, a wider pool: 2026-12-07)
    uint64_t lit_key;         // enhancedlights.md L1 (temporary): the key the lit list matched
    uint8_t flood;            // 2026-12-09: a floodlight (kLitFloodKeys): a bulb whose pool is kFloodReach, brighter
    uint8_t water;            // 2026-12-22 (with the lit list on): on kWaterKeys: no snow settles on it
    uint8_t daylight;         // 2026-12-05 (with the lit list on): 1 a pane (a window, a painted view of the outside: the sky's grade), 2 a beam (daylight drawn additive: faded at night)
    GLint set_filter;         // the filter and wrap last set on the GL texture by a draw (0: not set); only flush_draws sets them
    GLint set_wrap;
};

struct Palette {
    uint32_t used;
    uint32_t version;
    uint32_t count;
    uint32_t colors[256];
};

Texture g_textures[kMaxTextures];
uint32_t g_flushes = 1;            // flush_draws so far, and one
bool g_queued_pending = false;    // a queued draw has a texture whose picture is still being decoded
Palette g_palettes[kMaxPalettes];
SDL_GLContext g_context = 0;
// Texture names made ahead. glGenTextures returns a value, so with NVIDIA's threaded driver it waits for the driver's thread, which is 50-120 ms behind just after a level's
// load (its uploads): the first texture made after a load paid that (texture_create 53-82 ms in the frame after it, measured on the rig 2026-12-01). The names come from
// this pool, made at video_init and filled again only after kNameCalmFrames frames that made no texture, when the driver has long caught up.
const uint32_t kNamePool = 1024;
const uint32_t kNameCalmFrames = 60;
GLuint g_names[kNamePool];
uint32_t g_name_count = 0;
uint32_t g_name_calm = 0;      // frames in a row that made no texture
bool g_name_made = false;      // a texture was made since the last begin_frame
// A frame that made this many textures is a level's load: its present waits for the driver to finish (glFinish after the swap, the level's first picture on the screen), so
// the frames after it do not pay for the load's uploads (the driver's thread 50-80 ms behind; one call in the next frame waited for it: texture_create, then with the name
// pool a texture_update or a draw, 35-55 ms, measured on the rig 2026-12-01)
const uint32_t kLoadCreates = 32;
const uint32_t kHoldCreates = 8;   // a frame that made this many shows at once, and one made after it shows a held one: a load may be starting (show_held)
uint32_t g_frame_creates = 0;
GLuint g_program = 0;
GLuint g_vertex_array = 0;
GLuint g_vertex_buffer = 0;
GLuint g_framebuffer = 0;
GLuint g_color_buffer = 0;          // multisampled only
GLuint g_color_texture = 0;       // single-sampled: the target's colour is this texture (and g_color_buffer 0), read by the glow, the shafts and the present without a copy
GLuint g_depth_buffer = 0;
GLint g_uniform_target = -1;
GLint g_uniform_mode = -1;
GLint g_uniform_flat = -1;
GLint g_uniform_alpha_test = -1;
GLint g_uniform_alpha_ref = -1;
OtHalVideoMode g_mode;
OtHalSdlVideoOptions g_options = {};
int32_t g_target_width = 0;  // the render target in pixels (the mode's size unless the options say otherwise)
int32_t g_target_height = 0;
int32_t g_samples = 0;       // of the target; 0 = not multisampled
GLuint g_resolve_framebuffer = 0; // a single-sample copy of a multisampled target
GLuint g_resolve_texture = 0;
GLuint g_present_program = 0;
GLuint g_present_array = 0;
GLint g_present_source = -1;
GLint g_present_scale = -1;
GLuint g_crt_program = 0;
GLuint g_plain_program = 0;       // crt_curve with a linear or nearest scaling
GLint g_plain_source = -1;
GLint g_plain_nearest = -1;
GLint g_crt_source = -1;
GLint g_crt_scale = -1;
GLint g_crt_mask = -1;
GLuint g_dither_program = 0;      // psx_dither: the pass, and the single-sample copy it writes (the present reads that instead of the resolve)
GLint g_dither_size = -1;
GLuint g_dither_texture = 0;
GLuint g_dither_fbo = 0;
GLuint g_downsample_program = 0;
GLint g_downsample_source = -1;
GLint g_downsample_ratio = -1;
GLint g_downsample_taps = -1;
GLint g_uniform_coverage = -1;
GLint g_uniform_sharp = -1;
// The atmosphere program (built at the first grade the host hands over; never otherwise) and its uniforms
// The atmosphere's shader is built once for each kind of draw (2026-12-26): a pixel of a plain wall does not carry the lamps' loop, the weather's ground and the sky's
// table (on Intel graphics unused code costs registers). kAtmoFull asks its uniforms for everything; the others are the same text with the rest left out.
enum AtmoKind { kAtmoPlain, kAtmoLamps, kAtmoSky, kAtmoFull, kAtmoKinds };
struct AtmoProgram {
    GLuint name;
    GLint target, mode, flat, alpha_test, alpha_ref, coverage, grade, tone, fog, distance;
    GLint sky_on, sky_h, sky_z, sky_band, surf, surface, reflect, cover_at;
    GLint lit_kind, lamp_gain, lit, view_pos, view_inv, proj, screen, lamps, lamp_at, lamp_box, glow;
    // what the program holds: the look (its serial, ~0u: none) its grade, camera, lamp grid and surface came from, the class whose grade it has (-1: none)
    uint32_t look_sent, view_sent, lamps_sent, surface_sent;
    int32_t view_sent_target[2];
    int class_set;
    // the uniforms this replay has set (see ReplayState)
    int known_mode, known_perspective, known_flat, known_alpha_test, known_coverage, known_lamps, known_sky, known_surf;
    float known_alpha_ref, known_lamp_gain, known_lit[4], known_glow[2], known_lit_kind[2];
};
AtmoProgram g_atmo_programs[kAtmoKinds] = {};
AtmoProgram *g_atmo = g_atmo_programs;   // the one in use, or last used
bool g_atmo_built = false;
int g_atmo_kinds = 1;                    // OT_GL_KINDS=0: kAtmoFull for every draw (read at video_init)
OtHalAtmosphere g_atmo_look;       // the grade of the scene being drawn
bool g_atmo_look_valid = false;
// The atmosphere's program stays current over a run of its draws (a level's world is thousands in a row: switching to it and back for each one doubled the GPU's frame,
// 2026-11-25); leave_atmosphere() makes the plain program current again before a plain draw and before any other work that uses a program or the plain one's uniforms.
bool g_atmo_current = false;
// The camera and the lamp lists change only with a scene's look (ot_hal_sdl_video_gl_atmosphere): sent to the program once a look, not with every draw
uint32_t g_atmo_scene_serial = 0;
int32_t g_plain_coverage = -1;     // u_coverage as last set in the plain program (-1 not set): an atmosphere draw changes the coverage state without it
bool g_atmo_tried = false;
// W6: the level's cover map (ot_hal_sdl_video_gl_cover) as a float texture on unit 2, which nothing else binds; the surface uniforms are sent once a look
GLuint g_cover_texture = 0;
// 1 x 1 white, bound where a program declares a sampler that has nothing to read: unit 0 under an untextured run when what is bound there is not known (a deleted texture
// leaves 0), unit 2 (u_cover) before a level's cover map is made. A draw never reads it (u_mode 0, u_surf 0), but the driver reports "texture object (0) bound to texture image
// unit N does not have a defined base level" for a sampler with no texture behind it
GLuint g_blank_texture = 0;

// The placeholder, made the first time it is asked for (on the active unit, which the caller binds it to)
GLuint blank_texture() {
    if (g_blank_texture == 0) {
        const uint32_t white = 0xffffffffu;
        gl.glGenTextures(1, &g_blank_texture);
        gl.glBindTexture(GL_TEXTURE_2D, g_blank_texture);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_BGRA, GL_UNSIGNED_BYTE, &white);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    }
    return g_blank_texture;
}
int32_t g_cover_level = -1;
float g_cover_at[4] = {0.0f, 0.0f, 0.0f, 0.0f};
const float kCoverRoof = 240.0f;      // a surface this far above a pixel (world units; the skater is about 164 tall) keeps it dry
// The sky models' band (W3 follow-up): per level, the lowest and highest elevation the sky class covers in each of 128 bins of azimuth, from the draws seen (they are placed by
// the camera's rotation alone, so the band stays put in the directions); a new level forgets the last one's
const int kSkyBins = 128;
float g_sky_band[kSkyBins * 2];
int32_t g_sky_level = -2;
// The lit textures and the lamps the lit faces make (W4). The list is the file's (lit_textures.h) with the player's `+` / `-` lines on it; off until the host asks for it.
const int kMaxLitOverrides = 512;
const int kMaxLamps = 768;
const float kLampReach = 650.0f;      // world units (the skater is about 164 tall)
const float kFloodReach = 4200.0f;    // a floodlight hung over an arena (2026-12-09, the Bullring's cable lamps): its pool covers the floor below
const float kBulbReach = 1900.0f;     // a street lamp's bulb sits high on its pole: its pool reaches the ground (2026-12-07, Marseille's T-lamps)
bool g_lit_watch = false;
uint64_t g_lit_override_key[kMaxLitOverrides];
int8_t g_lit_override_sign[kMaxLitOverrides];
uint8_t g_lit_override_kind[kMaxLitOverrides];   // E4b: 3 a warm lamp (`+<key> lamp`), 4 a steady light (`+<key> steady`)
const float kWarmLight[3] = {1.0f, 0.70f, 0.38f};   // E4b: a warm lamp's light, a sodium and tungsten orange (brightness kept)   // 0 a lit texture, 1 a pane, 2 a beam (the word after the key: `+<key> pane`, `+<key> beam`); `-<key>` takes the key off every list
int g_lit_override_count = 0;
struct Lamp {
    float pos[3];
    float rgb[3];
    uint32_t seen;    // scenes it was drawn in (once a scene)
    uint32_t last;    // the scene it was last drawn in (g_atmo_scene_serial)
    uint64_t first_ms;   // when its present unbroken run of sightings began
    uint64_t last_ms;    // when it was last drawn
    float reach;         // its pool's radius: kLampReach, a bulb's kBulbReach
    bool confirmed;      // a lamp for good: kLampConfirm scenes over kLampConfirmMs without a break of kLampBreakMs
};
// A lamp lights nothing until it was drawn in the same place in kLampConfirm scenes over kLampConfirmMs of the clock, unbroken (a gap of kLampBreakMs starts the count
// again): a moving light (a cart's headlights, a taxi's) is never in one place that long, so it leaves no trail of pools behind it. In time, not scenes, from 2026-12-07:
// at 144 fps 45 scenes were 0.3 s, and a taxi passing at speed confirmed itself; a taxi going round its loop added to the same points on every pass.
// One not confirmed and not drawn for kLampForget scenes is dropped.
const uint32_t kLampConfirm = 45;
const uint64_t kLampConfirmMs = 1500;
const uint64_t kLampBreakMs = 500;
const uint32_t kLampForget = 300;
Lamp g_lamps[kMaxLamps];             // what the lit faces drawn so far in this level are: points on them
int g_lamp_count = 0;
int32_t g_lamp_level = -2;
int g_lamps_shown = 0;               // the confirmed lamps lighting this scene (all of them: enhancedlights.md L3), 0 with the lamps off
// enhancedlights.md L3: every confirmed lamp lights, through two textures made again when the confirmed set changes (g_lamp_grid_dirty): the lamps (unit 4) and an x/z grid
// of cells, each listing the lamps whose reach covers it (unit 5); the program loops only its pixel's cell
const int kLampCellLamps = 24;       // at most this many lamps a cell; past that the strongest at the cell's centre are kept
const int kLampCellTexels = 7;       // RGBA16UI texels a cell: the count, then the indices (1 + 24 = 25 numbers)
const int kLampGridMax = 128;        // cells a side at most
const int kLampSlabs = 16;           // slabs of height a cell's span of its pools is told in (four bits each end)
GLuint g_lamp_data_texture = 0;
GLuint g_lamp_grid_texture = 0;
bool g_lamp_grid_dirty = true;
int g_lamp_grid_lamps = 0;           // the lamps in the textures (0: none made, nothing lights)
float g_lamp_at[4] = {0.0f, 0.0f, 0.0f, 0.0f};
float g_lamp_box[4] = {0.0f, 0.0f, 0.0f, 0.0f};   // the lamps' heights: the lowest y their pools reach, 1 / a slab of them (kLampSlabs); the grid's cells across and down
// enhancedlights.md L2: the level's lamp table (ot_hal_sdl_video_gl_lamps), read from its faces at load: put in g_lamps confirmed when its level's first look comes (or at once,
// if that level is already up); at most half the list, the rest is left for the lamps found as they are drawn (on cars and props, which the table cannot hold)
const int kMaxTableLamps = kMaxLamps / 2;
OtHalLamp g_lamp_table[kMaxTableLamps];
int g_lamp_table_count = 0;
int32_t g_lamp_table_level = -3;
void lamps_from_table() {
    g_lamp_count = 0;
    if (g_lamp_table_level != g_lamp_level) {
        return;
    }
    for (int k = 0; k < g_lamp_table_count; ++k) {
        Lamp &lamp = g_lamps[g_lamp_count++];
        for (int c = 0; c < 3; ++c) {
            lamp.pos[c] = g_lamp_table[k].pos[c];
            lamp.rgb[c] = g_lamp_table[k].rgb[c];
        }
        lamp.reach = g_lamp_table[k].reach;
        lamp.seen = kLampConfirm;
        lamp.last = 0;
        lamp.first_ms = 0;
        lamp.last_ms = 0;
        lamp.confirmed = true;
    }
    g_lamp_grid_dirty = true;
}
float g_sharp_width = 0.0f;       // u_sharp as last set (the texture's size, 0 = off); only touched with g_options.sharp_2d
float g_sharp_height = 0.0f;
// The world pass (enhancedgraphics.md, E1): once per viewport, before the first 2D draw that follows a world draw (and at a depth clear and at the present), the
// depth is copied to a single-sample texture and a list of full-screen passes runs over the part of the frame the world covered: ambient occlusion, then the
// debug view. The 2D layer is drawn after it and is never touched. Only touched when world_pass_wanted(); otherwise no GL call differs.
GLuint g_depth_texture = 0;       // the target's depth when it is a texture (multisampled with the target); else 0 and g_depth_buffer is a renderbuffer
GLuint g_world_depth = 0;         // a single-sample copy of it, made when the passes run
GLuint g_world_depth_fbo = 0;
bool g_world_depth_fresh = false; // the copy is what the target's depth is now
GLuint g_pass_fbo = 0;            // the colour alone of a single-sampled target: the passes draw through it and read the depth where it is, without the copy (0: multisampled)
bool g_target_dither = false;     // psx_dither when the target was made
bool g_soft_ready = false;        // E9: the depth copy for the soft draws exists (g_soft_programs)
bool g_world_ready = false;       // the depth copy and at least one pass exist for the current target
// The debug view (g_options.world_debug, OT_WORLD_DEBUG): 1 colours each world pixel by fract(distance / 4096), distance from the depth and the atmosphere's projection
GLuint g_debug_program = 0;
GLint g_debug_u_size = -1;
GLint g_debug_u_proj = -1;
bool g_debug_tried = false;
bool g_debug_ready = false;
// E2, distance haze (g_options.haze, OT_HAZE): the look of the view being drawn (ot_hal_sdl_video_gl_look) and the haze program
OtHalLook g_look;
bool g_look_valid = false;
GLuint g_haze_program = 0;
GLint g_haze_u_size = -1;
GLint g_haze_u_proj = -1;
GLint g_haze_u_inv[3] = {-1, -1, -1};
GLint g_haze_u_haze = -1;
GLint g_haze_u_shape = -1;
GLint g_haze_u_sun = -1;
bool g_haze_tried = false;
bool g_haze_ready = false;
// E3, film grain and vignette (g_options.film_grain, g_options.vignette): one program, drawn after the haze in a level only (the look's level)
GLuint g_lens_program = 0;
GLint g_lens_u_rect = -1;
GLint g_lens_u_params = -1;
bool g_lens_tried = false;
bool g_lens_ready = false;
// E4, glow (g_options.glow): the draw programs' second output and the target's second attachment, the copies the pass reads, its levels and programs
const int kGlowLevels = 5;           // half, quarter ... 1/32 of the target
const float kGlowMost = 2.4f;        // the composite's strength at 100 (of the levels' sum; 50: 1.2)
const float kGlowKnee = 0.12f;       // a light dimmer than this (colour x mask) fades out
const float kGlowSun = 0.5f;         // the sky round the sun, as a share of a light
const float kGlowSkyLight = 1.6f;    // E4b: the sky's sun, moon and stars in the mask (small discs: a lamp's weight left them faint)
const float kGlowStreak = 0.9f;      // E4b: the wet ground's streaks under the lights, at full wet
GLuint g_glow_streak = 0, g_glow_streak_fbo = 0, g_glow_streak_program = 0;   // half resolution, like level 0
GLint g_glow_u_streak_texel = -1, g_glow_u_gain = -1, g_glow_u_wet = -1, g_glow_u_look = -1;
bool g_glow_programs = false;        // the draw programs were built with o_mask and u_glow (g_options.glow at video_init)
GLint g_uniform_glow = -1;           // u_glow of the plain program
GLuint g_mask_buffer = 0;            // the target's second colour attachment (multisampled with it)
GLuint g_mask_texture = 0;           // the same when it is single-sampled (g_mask_buffer 0)
GLuint g_glow_copy[2] = {0, 0};      // single-sample copies of the colour and the mask (only of a multisampled target)
GLuint g_glow_copy_fbo[2] = {0, 0};
GLuint g_glow_tex[kGlowLevels] = {};
GLuint g_glow_fbo[kGlowLevels] = {};
int32_t g_glow_size[kGlowLevels][2] = {};
GLuint g_glow_prefilter = 0, g_glow_down = 0, g_glow_up = 0, g_glow_composite = 0;
GLint g_glow_u_size = -1, g_glow_u_proj = -1, g_glow_u_sun = -1, g_glow_u_params = -1, g_glow_u_down_texel = -1, g_glow_u_up_texel = -1, g_glow_u_strength = -1;
bool g_glow_tried = false;
bool g_glow_ready = false;
void release_glow_buffers();
// E5, sun shafts (g_options.sun_shafts): a resolved copy of the colour, the sky's light round the sun and its radial blur, and the programs
const float kShaftsMost = 1.4f;      // the composite's gain at 100 (50: 0.7)
const float kShaftsLength = 0.9f;    // how far towards the sun a pixel gathers (of the way there)
GLuint g_shaft_copy = 0, g_shaft_copy_fbo = 0;
GLuint g_shaft_tex[2] = {0, 0}, g_shaft_fbo[2] = {0, 0};
int32_t g_shaft_size[2][2] = {};     // the source's (half) and the rays' (a quarter: 48 taps a pixel, and too smooth to show it)
GLuint g_shaft_source = 0, g_shaft_blur = 0, g_shaft_composite = 0;
GLint g_shaft_u_size = -1, g_shaft_u_proj = -1, g_shaft_u_sun = -1, g_shaft_u_sun_uv = -1, g_shaft_u_blur = -1, g_shaft_u_gain = -1;
bool g_shaft_tried = false;
bool g_shaft_ready = false;
void release_shaft_buffers();
void ensure_present_array();
const float kGrainMost = 0.12f;      // the grain's most at 100: +-12% (50, the middle: +-6%)
const float kVignetteMost = 0.6f;    // the corners' darkening at 100: 60% (50: 30%)
const float kHazeMost = 0.6f;     // the haze's most at 100%: distant buildings soften but stay
float g_near_over_focal = 0.0f;   // z / rhw of the world's vertices (the game's z is near / Z and rhw focal / Z): the near plane in units of the focal length
// Ambient occlusion state (only touched with g_options.ambient_occlusion)
GLuint g_ao_texture[2] = {0, 0};  // half resolution, RG16F: occlusion and depth
GLuint g_ao_fbo[2] = {0, 0};
GLuint g_ao_program = 0;
GLuint g_ao_blur_program = 0;
GLuint g_ao_composite_program = 0;
GLint g_ao_u_size = -1;
GLint g_ao_u_params = -1;
GLint g_ao_u_taps = -1;
GLint g_ao_u_dir = -1;
GLint g_ao_u_fade = -1;
bool g_target_world = false;      // the target was made for the world pass (an option of it was on)
bool g_ao_ready = false;          // the occlusion's programs and buffers exist for the current target
bool g_world_pending = false;     // a world draw since the last pass
bool g_ao_programs_tried = false;
bool g_world_after_pass = false;  // a pass ran in this frame (for ao_late)
int32_t g_world_rect[4] = {0, 0, 0, 0}; // the union of the scissors of those draws, mode pixels: left, top, right, bottom
int32_t g_scissor[4] = {0, 0, 0, 0}; // the scissor as last set, mode pixels: x, y, w, h
// Tuned by eye (see the header comment of the shaders): the radius in near units, the strength, tan of half the vertical field of view, the bias, and the depths
// (reciprocal) between which the occlusion fades in (the far scenery, and the sky drawn at a fixed depth, get none).
const float kAoRadius = 4.0f;
const float kAoStrength = 3.0f;
const float kAoTan = 0.7f;
const float kAoBias = 0.1f;
const float kAoFadeFrom = 0.003f;
const float kAoFadeTo = 0.012f;
int32_t g_supersample_used = 100; // the factor (x100) wanted_target() settled on
// the most bytes a supersampled target may cost (width x height x (8 x samples + 6 with ambient occlusion)). A fixed number, not the card's memory: 1 GB crashed
// an AMD driver stack within seconds of the first frames (2026-11 report), so it is 400 MB
const int64_t kSupersampleBudget = 400000000ll;
int32_t g_coverage_state = -1;    // alpha-to-coverage on (1) or off (0) as last set; -1 not set yet
OtHalVertex *g_line_quads = 0;    // lines widened to quads for a target larger than the mode
uint32_t g_line_capacity = 0;
uint32_t *g_read_back = 0;
// The picture as the present shows it (ot_hal_sdl_video_gl_capture_shown): the window's shown rectangle, read back after a present that does not swap
uint32_t *g_shown_pixels = 0;
size_t g_shown_capacity = 0;     // pixels
int32_t g_shown_width = 0;
int32_t g_shown_height = 0;
bool g_capturing = false;        // video_present is running for a capture: it reads the shown rectangle in place of the swap
// The picture over the window (ot_hal_sdl_video_gl_overlay): made at the first one asked for
OtHalOverlay g_overlay;          // the next present's; rgba 0: none
GLuint g_overlay_program = 0;
GLuint g_overlay_texture = 0;
GLint g_overlay_right = -1;
uint32_t g_overlay_serial = 0;   // of the picture in the texture
bool g_overlay_tried = false;
OtHalVideoStats g_stats;
// Texture detail (g_options.anisotropy != 0): world draws sample a mip chain through sampler objects. Made on the first draw that needs them, and again when the options change.
GLuint g_samplers[6] = {0, 0, 0, 0, 0, 0}; // [0,1] nearest, [2,3] linear, [4,5] linear with mips and anisotropy; each clamp then repeat
bool g_samplers_made = false;
int32_t g_sampler_anisotropy = -1;
float g_sampler_bias = 0.0f;
bool g_sampler_bound = false;     // a sampler object is bound to unit 0 (the draws' own parameters would not apply)
bool g_anisotropy_checked = false;
float g_anisotropy_limit = 1.0f;  // 1: the driver has no anisotropic filtering
char g_error[256];
// Texture pack: the folders (copied from the options, several joined by '|': the first one holding a key supplies its picture), and the keys of their files, sorted,
// read at the first upload that could use them
char g_pack_dir[4096];   // up to six folders
struct PackKey {
    uint64_t key;
    uint32_t dir; // which folder (0 = the first)
    uint32_t last; // the last folder that has it too: the unscaled picture of an upscaled one (see_through)
};
PackKey *g_pack_keys = 0;
uint32_t g_pack_count = 0;
bool g_pack_scanned = false;
// Pictures decoded off the game's thread (see pack_replace_timed): the frame count of the last burst of uploads (a level's load), and how many uploads this frame has had
uint32_t g_pack_serial = 0;
uint32_t g_pack_upload_frame = 0;
uint32_t g_pack_frame_uploads = 0;
uint32_t g_pack_burst_frame = 0;
bool g_pack_burst_seen = false;
void pack_worker_stop();   // joins the decoding threads, drops what it had not delivered
uint64_t g_swap_ticks = 0; // time_draws: ticks inside SDL_GL_SwapWindow
uint64_t g_swap_own_ns = 0; // time_draws: the calling thread's processor time inside it (Linux): the rest is waiting
// The swap that waits for the next update (swap_hold.h)
opentony::SwapHold g_hold;
bool g_hold_mesa = false;            // the driver is Mesa and OT_SWAP_HOLD is not 0 (read at stream_start)
bool g_hold_wanted = false;          // the host says when its limiter waits (ot_hal_sdl_video_gl_hold_swaps)
uint32_t g_hold_draws = 0;           // g_stats.draws at the last present
SDL_Window *g_held_window = 0;       // the window whose swap is still to come
uint64_t g_present_ticks = 0; // time_draws: ticks inside video_present before the swap
uint64_t g_ao_ticks = 0;      // time_draws: ticks inside the ambient occlusion passes
// time_draws: the GPU's own clock (GL 3.3 timestamp queries) at the frame's start, at the present's start, just before the swap and around each occlusion pass. Each frame
// has a slot of queries; a slot is read when it comes round again, kGpuSlots frames later, and only if the GPU has answered (never waited for: the game would stall on it).
// Resolved apart from the GL list above: a driver without them still runs, with no GPU numbers.
struct GpuQueryApi {
    decltype(&::glGenQueries) gen;
    decltype(&::glQueryCounter) counter;
    decltype(&::glGetQueryObjectiv) get_iv;
    decltype(&::glGetQueryObjectui64v) get_u64;
};
GpuQueryApi g_gpu_api = {0, 0, 0, 0};
const int kGpuSlots = 8;
const int kGpuAoPairs = 4;
struct GpuSlot {
    GLuint query[3 + 2 * kGpuAoPairs]; // 0 the frame's start, 1 the present's start, 2 before the swap, then the occlusion passes' start and end
    int ao_pairs;
    bool pending;                      // stamped, not read yet
};
GpuSlot g_gpu_slots[kGpuSlots];
bool g_gpu_tried = false;
bool g_gpu_ready = false;
int g_gpu_slot = 0;
bool g_gpu_open = false;               // the current frame's start is stamped
uint64_t g_mip_ticks = 0;  // performance-counter ticks spent building mip chains (build_mips), all textures
uint64_t g_shader_ticks = 0; // performance-counter ticks spent compiling shaders
int g_memory_kind = 0;     // log_gpu: 0 no memory query, 1 GL_NVX_gpu_memory_info, 2 GL_ATI_meminfo
// options.diagnostics: the driver's debug messages (KHR_debug), which come on the driver's own thread. Each kind (source, type, id) is counted; the first of a kind is
// queued for ot_hal_sdl_video_gl_driver_message. Asynchronous output only: GL_DEBUG_OUTPUT_SYNCHRONOUS would make the driver call back inside each GL call, which
// on NVIDIA takes its threaded optimisation away (the thing the frame times measure). glGetError is never asked per frame for the same reason: it waits for the driver.
const int kDriverKinds = 128;
const int kDriverQueue = 16;
const int kDriverText = 320;
struct DriverKind {
    uint32_t source, type, id;
};
DriverKind g_driver_kinds[kDriverKinds];
int g_driver_kind_count = 0;
char g_driver_queue[kDriverQueue][kDriverText];
int g_driver_queued = 0;         // waiting in g_driver_queue, oldest first
SDL_Mutex *g_driver_lock = 0;
bool g_driver_on = false;
uint64_t g_pack_ticks = 0; // performance-counter ticks spent in pack_replace (the folder scan, hashing, decoding, uploading), all uploads
const int32_t kPackMaxSide = 1024; // a larger picture is refused (a 256 x 256 texture at 4x)

void set_error(const char *text) {
    OT_SDL(SDL_strlcpy)(g_error, text, sizeof(g_error));
}

// Draw batching (2026-11-25, fix 2 of the long views: OPEN_ITEMS). A long view is 4,000-5,000 of the game's polygons a frame, 3-64 vertices each; one GL call each (a
// buffer upload and about 15 state calls) took 1.5 ms of the main thread. draw_impl does a draw's CPU work and queues its vertices: onto the last run when its GL state
// is the same (one triangle list: a fan is cut into triangles), else as a new run. flush_draws uploads the queue once and replays the runs in the order the draws came
// (the game's painter's order is the picture; GL keeps the order of the triangles within a call), setting only the state that changed from one run to the next. A sky
// draw (each one widens the sky band its own uniform shows), a strip and lines are a run of their own. Whatever draws otherwise, reads the target, changes a texture
// or changes the state a queued draw is drawn with flushes first. OT_GL_BATCH=0: each draw in its own call, at once.
struct DrawRun {
    OtHalDrawState state;  // the run's (every draw in it has the same)
    uint32_t topology;     // OT_HAL_TRIANGLES for a run that can grow
    int32_t mode;          // u_mode
    int32_t sampler;       // the sampler object's index (texture detail on), or -1: the texture's own filter and wrap
    GLint filter;
    GLint wrap;
    float sharp_width;     // u_sharp
    float sharp_height;
    bool textured;
    bool coverage;         // alpha-to-coverage
    bool atmosphere;       // in the atmosphere's program
    bool open;             // a later draw with the same state may join
    float glow[2];         // E4, u_glow: the whole draw's light weight, a lit texture's (0 0 without the glow)
    bool opaque;           // every vertex so far has alpha 255
    bool solid;            // run_covers, asked at the flush (its texture is settled by then)
    float soft;            // E9, u_soft: the soft fade of a draw with OT_HAL_DRAW_SOFT (0 none)
    uint32_t first;        // its vertices in the queue
    uint32_t count;
};
DrawRun *g_runs = 0;           // the runs queued since the last flush, in the game's order
uint32_t g_run_count = 0;
uint32_t g_run_room = 0;
OtHalVertex *g_queue = 0;      // their vertices, uploaded at the flush in one buffer
uint32_t g_queued = 0;
uint32_t g_queue_room = 0;
int g_batching = 1;            // OT_GL_BATCH=0 turns it off (read at video_init)
int g_depth_first = 1;         // OT_GL_DEPTH_FIRST=0 turns the depth pre-pass off (depth_first; read at video_init)
GLuint g_depth_program = 0;    // made at the first flush that wants it; g_depth_tried: it could not be
bool g_depth_tried = false;
GLint g_depth_u_target = -1;
int32_t g_depth_cleared[4] = {0, 0, 0, 0};   // the rectangle whose depth was cleared to 0 (the far end) with nothing written to it since; w 0: none
GLint *g_depth_firsts = 0;     // the pre-pass's ranges of the queue
GLsizei *g_depth_counts = 0;
uint32_t g_depth_room = 0;
// A draw also joins an earlier run than the last (2026-12-26): find_run. What a run covers of the picture, in tiles, says which runs a draw may be moved before; its
// vertices are then in pieces of the queue, put together at the flush.
const int kRunTiles = 64;
// What the search reads of every run it passes (find_run), two to a cache line: a street's RunCovers are more than a laptop processor's second cache holds
struct RunBrief {
    uint64_t columns;             // all its rows'
    uint32_t key;                 // run_key
    uint32_t before;              // the run before it in its slot of g_run_slots (+ 1; 0 none)
    float nearest_of_all;         // the largest of `nearest`
    int16_t top, bottom;          // none: top > bottom
    bool solid;                   // every draw of it covers what is behind it (draw_covers)
};
struct RunCover {
    uint32_t head, tail;          // its pieces
    uint32_t faces;               // the last of its draws' SolidFace (+ 1; 0 none): all of them while `solid`
    uint64_t rows[kRunTiles];     // the tiles its draws' boxes touch (rows outside top..bottom are not set)
    float nearest[kRunTiles];     // the nearest depth in each row (reversed: the largest)
};
// A solid draw, for the draws that would be moved before it (find_run)
struct SolidFace {
    // left, top, farthest depth, nearest depth; right, bottom, the nearest depth and a little (faces_apart), 0. Neighbours on an edge only touch, and no pixel is in both
    float from[4], to[4];
    float plane[3];               // its depth at a pixel: x, y, 1 (face_plane, when first asked for)
    int flat;                     // 1 it is one plane, 0 it is not, -1 not asked yet
    uint32_t first, count;        // its vertices in the queue
    uint32_t next;
};
SolidFace *g_faces = 0;
uint32_t g_face_count = 0;
uint32_t g_face_room = 0;
int g_face_test = 1;              // OT_GL_FACES=0: solid draws that share a tile keep their order unless one lies wholly behind (read at video_init)
struct RunPiece {
    uint32_t first, count, next;
};
RunCover *g_covers = 0;        // one for each of g_runs
uint32_t g_cover_room = 0;
RunBrief *g_briefs = 0;        // and one of these
uint32_t g_brief_room = 0;
const uint32_t kRunSlots = 1024;
uint32_t g_run_slots[kRunSlots];   // the last run queued with a key that falls in the slot (+ 1; 0 none), emptied at each flush: most draws that start a run have none to look for
RunPiece *g_pieces = 0;
uint32_t g_piece_count = 0;
uint32_t g_piece_room = 0;
OtHalVertex *g_ordered = 0;    // the queue in the runs' order (place_queue), where there is no mapped buffer to put it in
uint32_t g_ordered_room = 0;
bool g_moved = false;          // a run has more than one piece
int g_reach = 64;              // how many runs back a draw looks; OT_GL_REACH=N, 0: only the last one (read at video_init)
void flush_draws();

// The queue's vertices on Mesa (2026-12-26): a buffer mapped for good, in kStreamParts parts used a frame each. Mesa runs the GL calls on a thread of its own and a large
// glBufferData waits for that thread: half of the video calls' time on a laptop. Written here instead, nothing waits; a part comes round again after its fence. Elsewhere
// (NVIDIA's threaded driver would wait at the fence) and with OT_GL_STREAM=0: glBufferData.
#ifndef GL_MAP_PERSISTENT_BIT
#define GL_MAP_PERSISTENT_BIT 0x0040
#define GL_MAP_COHERENT_BIT 0x0080
#endif
const int kStreamParts = 4;
const uint32_t kStreamLeast = 65536;       // vertices a part (2 MB); doubled when a frame does not fit
const uint32_t kStreamMost = 1048576;      // no larger: past it the driver catches up and the part starts over (thousands of flushes with no present)
struct StreamApi {
    void (GLAPIENTRY *storage)(GLenum, GLsizeiptr, const void *, GLbitfield);
    void *(GLAPIENTRY *map)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
    GLsync (GLAPIENTRY *fence)(GLenum, GLbitfield);
    GLenum (GLAPIENTRY *wait)(GLsync, GLbitfield, GLuint64);
    void (GLAPIENTRY *drop)(GLsync);
};
StreamApi g_stream_api;
bool g_stream = false;                     // in use; g_vertex_buffer is the mapped buffer once g_stream_at is set
OtHalVertex *g_stream_at = 0;
uint32_t g_stream_room = 0;                // vertices a part
uint32_t g_stream_used = 0;                // of this frame's part
int g_stream_part = 0;
GLsync g_stream_fence[kStreamParts] = {};

void stream_start() {
    g_stream = false;
    g_stream_at = 0;
    g_stream_room = g_stream_used = 0;
    g_stream_part = 0;
    memset(g_stream_fence, 0, sizeof(g_stream_fence));
    const char *wanted = getenv("OT_GL_STREAM");
    const char *version = reinterpret_cast<const char *>(gl.glGetString(GL_VERSION));
    const char *hold = getenv("OT_SWAP_HOLD");
    g_hold = opentony::SwapHold();
    g_hold_draws = 0;
    g_held_window = 0;
    g_hold_mesa = version != 0 && strstr(version, "Mesa") != 0 && (hold == 0 || strcmp(hold, "0") != 0);
    if ((wanted != 0 && strcmp(wanted, "0") == 0) || version == 0 || strstr(version, "Mesa") == 0) {
        return;
    }
    GLint count = 0;
    gl.glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    bool has = false;
    for (GLint index = 0; index < count && !has; ++index) {
        const char *name = reinterpret_cast<const char *>(gl.glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(index)));
        has = name != 0 && strcmp(name, "GL_ARB_buffer_storage") == 0;
    }
    if (!has) {
        return;
    }
    g_stream_api.storage = reinterpret_cast<decltype(g_stream_api.storage)>(OT_SDL(SDL_GL_GetProcAddress)("glBufferStorage"));
    g_stream_api.map = reinterpret_cast<decltype(g_stream_api.map)>(OT_SDL(SDL_GL_GetProcAddress)("glMapBufferRange"));
    g_stream_api.fence = reinterpret_cast<decltype(g_stream_api.fence)>(OT_SDL(SDL_GL_GetProcAddress)("glFenceSync"));
    g_stream_api.wait = reinterpret_cast<decltype(g_stream_api.wait)>(OT_SDL(SDL_GL_GetProcAddress)("glClientWaitSync"));
    g_stream_api.drop = reinterpret_cast<decltype(g_stream_api.drop)>(OT_SDL(SDL_GL_GetProcAddress)("glDeleteSync"));
    g_stream = g_stream_api.storage != 0 && g_stream_api.map != 0 && g_stream_api.fence != 0 && g_stream_api.wait != 0 && g_stream_api.drop != 0;
}

void stream_forget_fences() {
    for (GLsync &fence : g_stream_fence) {
        if (fence != 0) {
            g_stream_api.drop(fence);
            fence = 0;
        }
    }
}

// A new mapped buffer with this room a part, the vertex array reading it. The one before stays the driver's until the draws from it are done.
bool stream_make(uint32_t room) {
    GLuint made = 0;
    const GLsizeiptr bytes = static_cast<GLsizeiptr>(room) * kStreamParts * static_cast<GLsizeiptr>(sizeof(OtHalVertex));
    const GLbitfield access = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    gl.glGenBuffers(1, &made);
    gl.glBindBuffer(GL_ARRAY_BUFFER, made);
    g_stream_api.storage(GL_ARRAY_BUFFER, bytes, 0, access);
    void *at = g_stream_api.map(GL_ARRAY_BUFFER, 0, bytes, access);
    if (at == 0) {   // glBufferData from here on, into a buffer that can be given new storage
        gl.glDeleteBuffers(1, &made);
        made = 0;
        if (g_stream_at != 0) {
            gl.glGenBuffers(1, &made);
        }
        g_stream = false;
        printf("video: no mapped vertex buffer\n");
    }
    stream_forget_fences();
    if (made != 0) {
        gl.glDeleteBuffers(1, &g_vertex_buffer);
        g_vertex_buffer = made;
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, g_vertex_buffer);
    gl.glBindVertexArray(g_vertex_array);
    gl.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(OtHalVertex), reinterpret_cast<void *>(0));
    gl.glVertexAttribPointer(1, GL_BGRA, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(OtHalVertex), reinterpret_cast<void *>(16));
    gl.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(OtHalVertex), reinterpret_cast<void *>(24));
    gl.glVertexAttribPointer(3, GL_BGRA, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(OtHalVertex), reinterpret_cast<void *>(20));   // read only once the atmosphere's program enables it
    g_stream_at = static_cast<OtHalVertex *>(at);
    g_stream_room = at != 0 ? room : 0;
    g_stream_used = 0;
    g_stream_part = 0;
    return at != 0;
}

// The queue in the runs' order, each run's vertices together again
void place_queue(OtHalVertex *out, uint32_t runs) {
    if (!g_moved) {
        memcpy(out, g_queue, static_cast<size_t>(g_queued) * sizeof(OtHalVertex));
        return;
    }
    for (uint32_t index = 0; index < runs; ++index) {
        for (uint32_t piece = g_covers[index].head; piece != 0; piece = g_pieces[piece - 1].next) {
            memcpy(out, g_queue + g_pieces[piece - 1].first, static_cast<size_t>(g_pieces[piece - 1].count) * sizeof(OtHalVertex));
            out += g_pieces[piece - 1].count;
        }
    }
}

template <typename T>
bool grow(T *&items, uint32_t &room, uint32_t used, uint32_t more);

// The queue to the GPU, in the runs' order, and the number of its first vertex in the buffer; false without the memory to put it in order
bool upload_queue(uint32_t runs, uint32_t *base) {
    if (g_stream && (g_stream_at == 0 || g_queued > g_stream_room - g_stream_used)) {
        if (g_queued <= g_stream_room && g_stream_room >= kStreamMost) {
            gl.glFinish();
            g_stream_used = 0;
        } else {
            uint32_t room = g_stream_room == 0 ? kStreamLeast : g_stream_room * 2u;
            while (room < g_queued) {
                room *= 2u;
            }
            stream_make(room);
        }
    }
    if (g_stream) {
        const uint32_t first = static_cast<uint32_t>(g_stream_part) * g_stream_room + g_stream_used;
        place_queue(g_stream_at + first, runs);
        g_stream_used += g_queued;
        *base = first;
        return true;
    }
    if (g_moved) {
        if (!grow(g_ordered, g_ordered_room, 0, g_queued)) {
            return false;
        }
        place_queue(g_ordered, runs);
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, g_vertex_buffer);
    gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(g_queued * sizeof(OtHalVertex)), g_moved ? g_ordered : g_queue, GL_STREAM_DRAW);
    *base = 0;
    return true;
}

// After the swap, where Mesa's thread has caught up already: the next frame's part, once the GPU is done with what it held
void stream_next_frame() {
    if (!g_stream || g_stream_used == 0) {
        return;
    }
    g_stream_fence[g_stream_part] = g_stream_api.fence(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    g_stream_part = (g_stream_part + 1) % kStreamParts;
    g_stream_used = 0;
    GLsync &fence = g_stream_fence[g_stream_part];
    if (fence != 0) {
        const GLenum done = g_stream_api.wait(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000u);
        if (done != GL_ALREADY_SIGNALED && done != GL_CONDITION_SATISFIED) {
            gl.glFinish();
        }
        g_stream_api.drop(fence);
        fence = 0;
    }
}

uint64_t thread_work_ns() {
#ifdef __linux__
    timespec now;
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now) == 0 ? static_cast<uint64_t>(now.tv_sec) * 1000000000u + static_cast<uint64_t>(now.tv_nsec) : 0;
#else
    return 0;
#endif
}

// The swap itself, at the present or, held, later; the microseconds it took
uint32_t swap_window(SDL_Window *window) {
    const uint64_t frequency = OT_SDL(SDL_GetPerformanceFrequency)();
    const uint64_t work = g_options.time_draws ? thread_work_ns() : 0;
    const uint64_t start = OT_SDL(SDL_GetPerformanceCounter)();
    OT_SDL(SDL_GL_SwapWindow)(window);
    const uint64_t spent = OT_SDL(SDL_GetPerformanceCounter)() - start;
    if (g_options.time_draws) {
        g_swap_ticks += spent;
        g_stats.swap_us = g_swap_ticks * 1000000u / frequency;
        g_swap_own_ns += thread_work_ns() - work;
        g_stats.swap_own_us = g_swap_own_ns / 1000u;
    }
    stream_next_frame();
    return static_cast<uint32_t>(spent * 1000000u / frequency);
}

// The held swap, if there is one: before anything that draws, reads the picture, or waits
void show_held() {
    if (g_held_window != 0) {
        SDL_Window *window = g_held_window;
        g_held_window = 0;
        swap_window(window);
        g_hold.shown_late();
        ++g_stats.swaps_late;
    }
}

// the plain program current again after a run of atmosphere draws
void leave_atmosphere() {
    if (g_atmo_current) {
        gl.glUseProgram(g_program);
        g_atmo_current = false;
        ++g_stats.program_switches;
    }
}

// time_draws: the timestamp queries, made at the first frame that wants them
bool gpu_timer_ready() {
    if (!g_options.time_draws) {
        return false;
    }
    if (!g_gpu_tried) {
        g_gpu_tried = true;
        g_gpu_api.gen = reinterpret_cast<decltype(g_gpu_api.gen)>(OT_SDL(SDL_GL_GetProcAddress)("glGenQueries"));
        g_gpu_api.counter = reinterpret_cast<decltype(g_gpu_api.counter)>(OT_SDL(SDL_GL_GetProcAddress)("glQueryCounter"));
        g_gpu_api.get_iv = reinterpret_cast<decltype(g_gpu_api.get_iv)>(OT_SDL(SDL_GL_GetProcAddress)("glGetQueryObjectiv"));
        g_gpu_api.get_u64 = reinterpret_cast<decltype(g_gpu_api.get_u64)>(OT_SDL(SDL_GL_GetProcAddress)("glGetQueryObjectui64v"));
        if (g_gpu_api.gen != 0 && g_gpu_api.counter != 0 && g_gpu_api.get_iv != 0 && g_gpu_api.get_u64 != 0) {
            for (int slot = 0; slot < kGpuSlots; ++slot) {
                g_gpu_api.gen(3 + 2 * kGpuAoPairs, g_gpu_slots[slot].query);
                g_gpu_slots[slot].ao_pairs = 0;
                g_gpu_slots[slot].pending = false;
            }
            g_gpu_ready = true;
        }
    }
    return g_gpu_ready;
}

uint64_t gpu_query_value(GLuint query) {
    GLuint64 value = 0;
    g_gpu_api.get_u64(query, GL_QUERY_RESULT, &value);
    return static_cast<uint64_t>(value);
}

// a slot stamped kGpuSlots frames ago: its times into the stats if the GPU has answered (its last stamp is the swap's; the earlier ones are answered before it)
void gpu_collect(GpuSlot &slot) {
    if (!slot.pending) {
        return;
    }
    slot.pending = false;
    GLint available = 0;
    g_gpu_api.get_iv(slot.query[2], GL_QUERY_RESULT_AVAILABLE, &available);
    if (!available) {
        ++g_stats.gpu_dropped;
        return;
    }
    const uint64_t start = gpu_query_value(slot.query[0]);
    const uint64_t present = gpu_query_value(slot.query[1]);
    const uint64_t end = gpu_query_value(slot.query[2]);
    if (end > start && end - start > 250000000u) {
        return;   // over a quarter second: the frame a level loads in (its textures and chains), not a GPU number; the half second after it would carry it as 15-27 ms a frame
    }
    g_stats.gpu_us += end > start ? (end - start) / 1000u : 0u;
    g_stats.gpu_present_us += end > present ? (end - present) / 1000u : 0u;
    for (int pair = 0; pair < slot.ao_pairs; ++pair) {
        const uint64_t from = gpu_query_value(slot.query[3 + 2 * pair]);
        const uint64_t to = gpu_query_value(slot.query[4 + 2 * pair]);
        g_stats.gpu_ao_us += to > from ? (to - from) / 1000u : 0u;
    }
    ++g_stats.gpu_frames;
}

// the stamps of a frame: its start (the first begin_frame after a present), the present's start, and the end before the swap
void gpu_frame_start() {
    if (g_gpu_open || !gpu_timer_ready()) {
        return;
    }
    GpuSlot &slot = g_gpu_slots[g_gpu_slot];
    gpu_collect(slot);
    g_gpu_api.counter(slot.query[0], GL_TIMESTAMP);
    slot.ao_pairs = 0;
    g_gpu_open = true;
}

void gpu_present_start() {
    if (g_gpu_open) {
        g_gpu_api.counter(g_gpu_slots[g_gpu_slot].query[1], GL_TIMESTAMP);
    }
}

void gpu_frame_end() {
    if (!g_gpu_open) {
        return;
    }
    GpuSlot &slot = g_gpu_slots[g_gpu_slot];
    g_gpu_api.counter(slot.query[2], GL_TIMESTAMP);
    slot.pending = true;
    g_gpu_open = false;
    g_gpu_slot = (g_gpu_slot + 1) % kGpuSlots;
}

// an occlusion pass's start (true: its end is to be stamped too) and end
bool gpu_ao_start() {
    GpuSlot &slot = g_gpu_slots[g_gpu_slot];
    if (!g_gpu_open || slot.ao_pairs >= kGpuAoPairs) {
        return false;
    }
    g_gpu_api.counter(slot.query[3 + 2 * slot.ao_pairs], GL_TIMESTAMP);
    return true;
}

void gpu_ao_end() {
    GpuSlot &slot = g_gpu_slots[g_gpu_slot];
    g_gpu_api.counter(slot.query[4 + 2 * slot.ao_pairs], GL_TIMESTAMP);
    ++slot.ao_pairs;
}

bool load_gl() {
    bool complete = true;
#define OT_GL_RESOLVE(name)                                                                              \
    gl.name = reinterpret_cast<decltype(gl.name)>(OT_SDL(SDL_GL_GetProcAddress)(#name));                  \
    if (gl.name == 0) {                                                                                  \
        set_error("OpenGL lacks " #name);                                                                \
        complete = false;                                                                                \
    }
    OT_GL_FUNCTIONS(OT_GL_RESOLVE)
#undef OT_GL_RESOLVE
    return complete;
}

// One line in run.txt naming the GPU and the driver the picture goes through (a crash report says only which DLL faulted), and the video memory where the driver says:
// GL_NVX_gpu_memory_info (total dedicated and what is free now) or GL_ATI_meminfo (what is free now). Neither is standard; with neither the line has no memory
void log_gpu() {
    const char *vendor = reinterpret_cast<const char *>(gl.glGetString(GL_VENDOR));
    const char *renderer = reinterpret_cast<const char *>(gl.glGetString(GL_RENDERER));
    const char *version = reinterpret_cast<const char *>(gl.glGetString(GL_VERSION));
    // 0 = no memory query, 1 = total and free (NVIDIA), 2 = free only (AMD)
    int memory_kind = 0;
    GLint total_mb = 0;
    GLint free_mb = 0;
    GLint count = 0;
    gl.glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint index = 0; index < count && memory_kind == 0; ++index) {
        const char *name = reinterpret_cast<const char *>(gl.glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(index)));
        if (name == 0) {
            continue;
        }
        GLint kb[4] = {0, 0, 0, 0};
        if (strcmp(name, "GL_NVX_gpu_memory_info") == 0) {
            GLint free_kb = 0;
            gl.glGetIntegerv(0x9047 /* GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX */, kb);
            gl.glGetIntegerv(0x9049 /* GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX */, &free_kb);
            total_mb = kb[0] / 1024;
            free_mb = free_kb / 1024;
            memory_kind = 1;
        } else if (strcmp(name, "GL_ATI_meminfo") == 0) {
            gl.glGetIntegerv(0x87FC /* TEXTURE_FREE_MEMORY_ATI */, kb);
            free_mb = kb[0] / 1024;
            memory_kind = 2;
        }
    }
    gl.glGetError(); // a query the driver refused leaves an error that is not the draws'
    g_memory_kind = memory_kind;
    // (no snprintf: the 32-bit VC6 SDK has none)
    printf("video: GPU %s | %s | OpenGL %s", vendor != 0 ? vendor : "?", renderer != 0 ? renderer : "?", version != 0 ? version : "?");
    if (memory_kind == 1) {
        printf(", %d MB video memory, %d MB free", total_mb, free_mb);
    } else if (memory_kind == 2) {
        printf(", %d MB of video memory free", free_mb);
    }
    printf("\n");
}

const char *driver_type_name(GLenum type) {
    switch (type) {
    case GL_DEBUG_TYPE_ERROR: return "error";
    case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "deprecated";
    case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: return "undefined";
    case GL_DEBUG_TYPE_PORTABILITY: return "portability";
    case GL_DEBUG_TYPE_PERFORMANCE: return "performance";
    case GL_DEBUG_TYPE_MARKER: return "marker";
    default: return "other";
    }
}

const char *driver_severity_name(GLenum severity) {
    switch (severity) {
    case GL_DEBUG_SEVERITY_HIGH: return "high";
    case GL_DEBUG_SEVERITY_MEDIUM: return "medium";
    case GL_DEBUG_SEVERITY_LOW: return "low";
    default: return "note";
    }
}

// appends text to out (used of capacity), always terminated; no snprintf in the 32-bit VC6 SDK
void append_text(char *out, int *used, int capacity, const char *text, int length) {
    for (int k = 0; (length < 0 ? text[k] != '\0' : k < length) && *used + 1 < capacity; ++k) {
        const char c = text[k];
        out[(*used)++] = c == '\n' || c == '\r' ? ' ' : c;
    }
    out[*used] = '\0';
}

void append_number(char *out, int *used, int capacity, uint32_t value) {
    char digits[12];
    int count = 0;
    do {
        digits[count++] = static_cast<char>('0' + value % 10u);
        value /= 10u;
    } while (value != 0 && count < 11);
    char text[12];
    for (int k = 0; k < count; ++k) {
        text[k] = digits[count - 1 - k];
    }
    append_text(out, used, capacity, text, count);
}

void GLAPIENTRY on_driver_message(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *message, const void *) {
    if (g_driver_lock == 0) {
        return;
    }
    OT_SDL(SDL_LockMutex)(g_driver_lock);
    ++g_stats.driver_messages;
    g_stats.driver_errors += type == GL_DEBUG_TYPE_ERROR ? 1u : 0u;
    g_stats.driver_performance += type == GL_DEBUG_TYPE_PERFORMANCE ? 1u : 0u;
    bool known = false;
    for (int k = 0; k < g_driver_kind_count && !known; ++k) {
        known = g_driver_kinds[k].source == source && g_driver_kinds[k].type == type && g_driver_kinds[k].id == id;
    }
    if (!known && g_driver_kind_count < kDriverKinds) {
        DriverKind &kind = g_driver_kinds[g_driver_kind_count++];
        kind.source = source;
        kind.type = type;
        kind.id = id;
        if (g_driver_queued < kDriverQueue) {
            char *text = g_driver_queue[g_driver_queued++];
            int used = 0;
            text[0] = '\0';
            append_text(text, &used, kDriverText, driver_type_name(type), -1);
            append_text(text, &used, kDriverText, " ", -1);
            append_text(text, &used, kDriverText, driver_severity_name(severity), -1);
            append_text(text, &used, kDriverText, " #", -1);
            append_number(text, &used, kDriverText, id);
            append_text(text, &used, kDriverText, ": ", -1);
            append_text(text, &used, kDriverText, message != 0 ? message : "", message != 0 ? static_cast<int>(length) : 0);
        }
    }   // a kind past kDriverKinds is counted, not shown
    OT_SDL(SDL_UnlockMutex)(g_driver_lock);
}

// options.diagnostics: the driver's messages asked for, where it has KHR_debug (GL 4.3) or ARB_debug_output (the latter only speaks in a debug context)
void start_driver_messages() {
    if (!g_options.diagnostics || g_driver_on) {
        return;
    }
    typedef void(GLAPIENTRY * Callback)(GLDEBUGPROC, const void *);
    Callback set = reinterpret_cast<Callback>(OT_SDL(SDL_GL_GetProcAddress)("glDebugMessageCallback"));
    const char *which = "KHR_debug";
    if (set == 0) {
        set = reinterpret_cast<Callback>(OT_SDL(SDL_GL_GetProcAddress)("glDebugMessageCallbackARB"));
        which = "ARB_debug_output";
    }
    if (set == 0) {
        printf("video: driver messages: the driver has no debug output\n");
        return;
    }
    if (g_driver_lock == 0) {
        g_driver_lock = OT_SDL(SDL_CreateMutex)();
    }
    if (g_driver_lock == 0) {
        return;
    }
    set(&on_driver_message, 0);
    gl.glEnable(GL_DEBUG_OUTPUT);
    gl.glGetError();   // ARB_debug_output has no GL_DEBUG_OUTPUT switch: the enable is refused there
    // every severity but the notes: NVIDIA sends a note for each buffer it places ("will use VIDEO memory"), thousands a second with the draws' vertex buffer
    typedef void(GLAPIENTRY * Control)(GLenum, GLenum, GLenum, GLsizei, const GLuint *, GLboolean);
    typedef void(GLAPIENTRY * Insert)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar *);
    const bool khr = which[0] == 'K';
    Control control = reinterpret_cast<Control>(OT_SDL(SDL_GL_GetProcAddress)(khr ? "glDebugMessageControl" : "glDebugMessageControlARB"));
    Insert insert = reinterpret_cast<Insert>(OT_SDL(SDL_GL_GetProcAddress)(khr ? "glDebugMessageInsert" : "glDebugMessageInsertARB"));
    if (control != 0) {
        control(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, 0, GL_TRUE);
        control(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, 0, GL_FALSE);
        gl.glGetError();   // ARB_debug_output has no notes to switch off
    }
    g_driver_on = true;
    printf("video: driver messages on (%s, asynchronous, notes left out)\n", which);
    if (insert != 0) {   // one message of our own: the run's log shows the way from the driver to it works (a "marker" line)
        insert(GL_DEBUG_SOURCE_APPLICATION, khr ? GL_DEBUG_TYPE_MARKER : GL_DEBUG_TYPE_OTHER, 1, GL_DEBUG_SEVERITY_LOW, -1, "THPSource2: the driver's messages reach run.txt");
        gl.glGetError();
    }
}

void stop_driver_messages() {
    if (!g_driver_on) {
        return;
    }
    typedef void(GLAPIENTRY * Callback)(GLDEBUGPROC, const void *);
    Callback set = reinterpret_cast<Callback>(OT_SDL(SDL_GL_GetProcAddress)("glDebugMessageCallback"));
    if (set == 0) {
        set = reinterpret_cast<Callback>(OT_SDL(SDL_GL_GetProcAddress)("glDebugMessageCallbackARB"));
    }
    gl.glDisable(GL_DEBUG_OUTPUT);
    if (set != 0) {
        set(0, 0);
    }
    g_driver_on = false;
}

GLuint compile(GLenum type, const char *source) {
    const uint64_t from = OT_SDL(SDL_GetPerformanceCounter)();
    GLuint shader = gl.glCreateShader(type);
    gl.glShaderSource(shader, 1, &source, 0);
    gl.glCompileShader(shader);
    GLint ok = 0;
    gl.glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);   // the status waits for the compile: the time below is the compile's
    g_shader_ticks += OT_SDL(SDL_GetPerformanceCounter)() - from;
    ++g_stats.shader_compiles;
    if (!ok) {
        gl.glGetShaderInfoLog(shader, sizeof(g_error), 0, g_error);
        gl.glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLenum gl_factor(uint8_t factor) {
    switch (factor) {
    case OT_HAL_FACTOR_ZERO: return GL_ZERO;
    case OT_HAL_FACTOR_SRC_COLOR: return GL_SRC_COLOR;
    case OT_HAL_FACTOR_INV_SRC_COLOR: return GL_ONE_MINUS_SRC_COLOR;
    case OT_HAL_FACTOR_SRC_ALPHA: return GL_SRC_ALPHA;
    case OT_HAL_FACTOR_INV_SRC_ALPHA: return GL_ONE_MINUS_SRC_ALPHA;
    case OT_HAL_FACTOR_DST_COLOR: return GL_DST_COLOR;
    case OT_HAL_FACTOR_INV_DST_COLOR: return GL_ONE_MINUS_DST_COLOR;
    case OT_HAL_FACTOR_DST_ALPHA: return GL_DST_ALPHA;
    case OT_HAL_FACTOR_INV_DST_ALPHA: return GL_ONE_MINUS_DST_ALPHA;
    default: return GL_ONE;
    }
}

GLenum gl_topology(uint32_t topology) {
    switch (topology) {
    case OT_HAL_TRIANGLE_STRIP: return GL_TRIANGLE_STRIP;
    case OT_HAL_TRIANGLE_FAN: return GL_TRIANGLE_FAN;
    case OT_HAL_LINES: return GL_LINES;
    case OT_HAL_LINE_STRIP: return GL_LINE_STRIP;
    default: return GL_TRIANGLES;
    }
}

void release_target() {
    if (g_framebuffer != 0) {
        gl.glDeleteFramebuffers(1, &g_framebuffer);
        gl.glDeleteFramebuffers(1, &g_pass_fbo);   // 0 (none) is ignored
        g_pass_fbo = 0;
        g_world_depth_fresh = false;
        if (g_color_texture != 0) {
            gl.glDeleteTextures(1, &g_color_texture);
            g_color_texture = 0;
        } else {
            gl.glDeleteRenderbuffers(1, &g_color_buffer);
        }
        g_color_buffer = 0;
        if (g_depth_texture != 0) {
            gl.glDeleteTextures(1, &g_depth_texture);
            g_depth_texture = 0;
        } else {
            gl.glDeleteRenderbuffers(1, &g_depth_buffer);
        }
        g_framebuffer = 0;
    }
    if (g_world_depth_fbo != 0) {
        gl.glDeleteFramebuffers(1, &g_world_depth_fbo);
        gl.glDeleteTextures(1, &g_world_depth);
        gl.glDeleteFramebuffers(2, g_ao_fbo);
        gl.glDeleteTextures(2, g_ao_texture);
        g_world_depth_fbo = 0;
        g_world_depth = 0;
        g_ao_fbo[0] = g_ao_fbo[1] = 0;
        g_ao_texture[0] = g_ao_texture[1] = 0;
    }
    g_ao_ready = false;
    g_debug_ready = false;
    g_haze_ready = false;
    g_lens_ready = false;
    release_glow_buffers();
    release_shaft_buffers();
    g_world_ready = false;
    g_soft_ready = false;
    g_world_pending = false;
    if (g_dither_fbo != 0) {
        gl.glDeleteFramebuffers(1, &g_dither_fbo);
        gl.glDeleteTextures(1, &g_dither_texture);
        g_dither_fbo = 0;
        g_dither_texture = 0;
    }
    if (g_resolve_framebuffer != 0) {
        gl.glDeleteFramebuffers(1, &g_resolve_framebuffer);
        gl.glDeleteTextures(1, &g_resolve_texture);
        g_resolve_framebuffer = 0;
        g_resolve_texture = 0;
    }
}

// A present fragment shader with the curved screen's code after its #version line (a shader too long for the buffer is cut, and fails to compile)
struct CurvedShader {
    char text[8192];
};

void append_shader_text(CurvedShader *shader, size_t *used, const char *text, size_t length) {
    const size_t room = sizeof(shader->text) - 1 - *used;
    const size_t count = length < room ? length : room;
    memcpy(shader->text + *used, text, count);
    *used += count;
    shader->text[*used] = 0;
}

CurvedShader with_curve(const char *fragment) {
    CurvedShader shader;
    size_t used = 0;
    shader.text[0] = 0;
    const char *line_end = strchr(fragment, '\n');
    const size_t head = line_end != 0 ? static_cast<size_t>(line_end - fragment) + 1 : 0;
    append_shader_text(&shader, &used, fragment, head);
    append_shader_text(&shader, &used, kCurveGlsl, strlen(kCurveGlsl));
    append_shader_text(&shader, &used, fragment + head, strlen(fragment + head));
    return shader;
}

// u_curve and u_shown of the program in use: the present's curved screen over a shown rectangle of this size
void set_curve(GLuint program, int32_t width, int32_t height) {
    gl.glUniform1f(gl.glGetUniformLocation(program, "u_curve"), g_options.crt_curve != 0 ? 1.0f : 0.0f);
    gl.glUniform2f(gl.glGetUniformLocation(program, "u_shown"), static_cast<float>(width), static_cast<float>(height));
}

// The programs of the ambient occlusion passes, made at the first target that wants them (never with the option off)
GLuint make_program(const char *vertex_source, const char *fragment_source) {
    GLuint vertex = compile(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment = compile(GL_FRAGMENT_SHADER, fragment_source);
    GLuint program = 0;
    if (vertex != 0 && fragment != 0) {
        program = gl.glCreateProgram();
        gl.glAttachShader(program, vertex);
        gl.glAttachShader(program, fragment);
        gl.glLinkProgram(program);
        GLint linked = 0;
        gl.glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
            gl.glGetProgramInfoLog(program, sizeof(g_error), 0, g_error);
            gl.glDeleteProgram(program);
            program = 0;
        }
    }
    if (vertex != 0) {
        gl.glDeleteShader(vertex);
    }
    if (fragment != 0) {
        gl.glDeleteShader(fragment);
    }
    return program;
}

// A draw program's fragment shader with the glow's second output (E4): o_mask and u_glow declared after o_color, the mask written after the colour. The text is the
// same shader otherwise; without g_options.glow at video_init the programs are built from the plain text and no GL call differs.
const char *glow_variant(const char *source, const char *mask, char *out, size_t room) {
    const char *decl = "out vec4 o_color;\n";
    const char *write = "    o_color = result;\n";
    const char *at_decl = strstr(source, decl);
    const char *at_write = at_decl != 0 ? strstr(at_decl, write) : 0;
    const char *extra_decl = "layout(location = 1) out vec4 o_mask;\nuniform vec4 u_glow;\n";
    if (at_write == 0 || strlen(source) + strlen(extra_decl) + strlen(mask) + 1 > room) {
        return source;
    }
    size_t used = 0;
    const size_t head = static_cast<size_t>(at_decl - source) + strlen(decl);
    memcpy(out, source, head);
    used = head;
    memcpy(out + used, extra_decl, strlen(extra_decl));
    used += strlen(extra_decl);
    const size_t middle = static_cast<size_t>(at_write - source) + strlen(write) - head;
    memcpy(out + used, source + head, middle);
    used += middle;
    memcpy(out + used, mask, strlen(mask));
    used += strlen(mask);
    const size_t rest = strlen(source) - (head + middle);
    memcpy(out + used, source + head + middle, rest + 1);
    return out;
}
char g_glow_source[32768];

// E9, soft particles (the ground mist): the plain program's fragment shader with u_soft and u_soft_depth (unit 1, a single-sample copy of the depth made just before the
// draw). A pixel of a draw with u_soft > 0 loses its alpha as it nears the surface behind it: the game's reversed depth is near / Z, so the ratio of the pixel's depth to the
// surface's is how many times farther the surface is; within 1 + u_soft of it the pixel fades to nothing, so a wisp has no hard line where the ground cuts it. Without
// g_options.soft_particles at video_init the program is built from the plain text and no GL call differs.
const char *soft_variant(const char *source, char *out, size_t room) {
    const char *decl = "out vec4 o_color;\n";
    const char *write = "    o_color = result;\n";
    const char *extra_decl = "uniform float u_soft;\nuniform sampler2D u_soft_depth;\n";
    const char *fade = "    if (u_soft > 0.0) { float soft_s = texelFetch(u_soft_depth, ivec2(gl_FragCoord.xy), 0).r;"
                       " result.a *= soft_s <= 0.0 ? 1.0 : smoothstep(0.0, 1.0, (gl_FragCoord.z / soft_s - 1.0) / u_soft); }\n";
    const char *at_decl = strstr(source, decl);
    const char *at_write = at_decl != 0 ? strstr(at_decl, write) : 0;
    if (at_write == 0 || strlen(source) + strlen(extra_decl) + strlen(fade) + 1 > room) {
        return source;
    }
    const size_t head = static_cast<size_t>(at_decl - source) + strlen(decl);
    const size_t middle = static_cast<size_t>(at_write - source) - head;
    size_t used = 0;
    memcpy(out, source, head);
    used = head;
    memcpy(out + used, extra_decl, strlen(extra_decl));
    used += strlen(extra_decl);
    memcpy(out + used, source + head, middle);
    used += middle;
    memcpy(out + used, fade, strlen(fade));
    used += strlen(fade);
    memcpy(out + used, at_write, strlen(at_write) + 1);
    return out;
}
char g_soft_source[32768];
bool g_soft_programs = false;   // the plain program was built with u_soft (g_options.soft_particles at video_init)
GLint g_uniform_soft = -1;
float g_soft_current = 0.0f;
constexpr float kSoftRange = 0.12f;   // the fade: over the last 12% of the distance to the surface behind

bool ensure_ao_programs() {
    if (!g_ao_programs_tried) {
        g_ao_programs_tried = true;
        g_ao_program = make_program(kPresentVertexShader, kAoFragmentShader);
        g_ao_blur_program = make_program(kPresentVertexShader, kAoBlurFragmentShader);
        g_ao_composite_program = make_program(kPresentVertexShader, kAoCompositeFragmentShader);
        if (g_ao_program == 0 || g_ao_blur_program == 0 || g_ao_composite_program == 0) {
            printf("video: ambient occlusion unavailable: %s\n", g_error);
            return false;
        }
        gl.glUseProgram(g_ao_program);
        gl.glUniform1i(gl.glGetUniformLocation(g_ao_program, "u_depth"), 0);
        g_ao_u_size = gl.glGetUniformLocation(g_ao_program, "u_size");
        g_ao_u_params = gl.glGetUniformLocation(g_ao_program, "u_params");
        g_ao_u_taps = gl.glGetUniformLocation(g_ao_program, "u_taps");
        gl.glUseProgram(g_ao_blur_program);
        gl.glUniform1i(gl.glGetUniformLocation(g_ao_blur_program, "u_ao"), 0);
        g_ao_u_dir = gl.glGetUniformLocation(g_ao_blur_program, "u_dir");
        gl.glUseProgram(g_ao_composite_program);
        gl.glUniform1i(gl.glGetUniformLocation(g_ao_composite_program, "u_depth"), 0);
        gl.glUniform1i(gl.glGetUniformLocation(g_ao_composite_program, "u_ao"), 1);
        g_ao_u_fade = gl.glGetUniformLocation(g_ao_composite_program, "u_fade");
        gl.glUseProgram(g_program);
        if (g_present_array == 0) {
            gl.glGenVertexArrays(1, &g_present_array);
        }
    }
    return g_ao_program != 0 && g_ao_blur_program != 0 && g_ao_composite_program != 0;
}

// A single-sample 2D texture for the occlusion passes: depth, or RG16F colour, with nearest filtering and no mip chain
GLuint make_ao_texture(GLenum internal_format, GLenum format, GLenum type, int32_t width, int32_t height) {
    GLuint texture = 0;
    gl.glGenTextures(1, &texture);
    gl.glBindTexture(GL_TEXTURE_2D, texture);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, internal_format, width, height, 0, format, type, 0);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

// The world pass's debug program, made at the first target that wants it (never with OT_WORLD_DEBUG unset)
bool ensure_haze_program() {
    if (!g_haze_tried) {
        g_haze_tried = true;
        g_haze_program = make_program(kPresentVertexShader, kHazeFragmentShader);
        if (g_haze_program == 0) {
            printf("video: distance haze unavailable: %s\n", g_error);
            return false;
        }
        gl.glUseProgram(g_haze_program);
        gl.glUniform1i(gl.glGetUniformLocation(g_haze_program, "u_depth"), 0);
        g_haze_u_size = gl.glGetUniformLocation(g_haze_program, "u_size");
        g_haze_u_proj = gl.glGetUniformLocation(g_haze_program, "u_proj");
        g_haze_u_inv[0] = gl.glGetUniformLocation(g_haze_program, "u_inv0");
        g_haze_u_inv[1] = gl.glGetUniformLocation(g_haze_program, "u_inv1");
        g_haze_u_inv[2] = gl.glGetUniformLocation(g_haze_program, "u_inv2");
        g_haze_u_haze = gl.glGetUniformLocation(g_haze_program, "u_haze");
        g_haze_u_shape = gl.glGetUniformLocation(g_haze_program, "u_shape");
        g_haze_u_sun = gl.glGetUniformLocation(g_haze_program, "u_sun");
        gl.glUseProgram(g_program);
        if (g_present_array == 0) {
            gl.glGenVertexArrays(1, &g_present_array);
        }
    }
    return g_haze_program != 0;
}

bool ensure_lens_program() {
    if (!g_lens_tried) {
        g_lens_tried = true;
        g_lens_program = make_program(kPresentVertexShader, kLensFragmentShader);
        if (g_lens_program == 0) {
            printf("video: film grain and vignette unavailable: %s\n", g_error);
            return false;
        }
        g_lens_u_rect = gl.glGetUniformLocation(g_lens_program, "u_rect");
        g_lens_u_params = gl.glGetUniformLocation(g_lens_program, "u_params");
        if (g_present_array == 0) {
            gl.glGenVertexArrays(1, &g_present_array);
        }
    }
    return g_lens_program != 0;
}

bool ensure_glow_programs() {
    if (!g_glow_tried) {
        g_glow_tried = true;
        g_glow_prefilter = make_program(kPresentVertexShader, kGlowPrefilterFragmentShader);
        g_glow_down = make_program(kPresentVertexShader, kGlowDownFragmentShader);
        g_glow_up = make_program(kPresentVertexShader, kGlowUpFragmentShader);
        g_glow_composite = make_program(kPresentVertexShader, kGlowCompositeFragmentShader);
        g_glow_streak_program = make_program(kPresentVertexShader, kGlowStreakFragmentShader);
        if (g_glow_prefilter == 0 || g_glow_down == 0 || g_glow_up == 0 || g_glow_composite == 0 || g_glow_streak_program == 0) {
            printf("video: glow unavailable: %s\n", g_error);
            return false;
        }
        gl.glUseProgram(g_glow_prefilter);
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_prefilter, "u_color"), 0);
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_prefilter, "u_mask"), 1);
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_prefilter, "u_depth"), 3);
        g_glow_u_size = gl.glGetUniformLocation(g_glow_prefilter, "u_size");
        g_glow_u_proj = gl.glGetUniformLocation(g_glow_prefilter, "u_proj");
        g_glow_u_sun = gl.glGetUniformLocation(g_glow_prefilter, "u_sun");
        g_glow_u_params = gl.glGetUniformLocation(g_glow_prefilter, "u_params");
        g_glow_u_look = gl.glGetUniformLocation(g_glow_prefilter, "u_look");
        gl.glUseProgram(g_glow_down);
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_down, "u_src"), 0);
        g_glow_u_down_texel = gl.glGetUniformLocation(g_glow_down, "u_texel");
        gl.glUseProgram(g_glow_up);
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_up, "u_src"), 0);
        g_glow_u_up_texel = gl.glGetUniformLocation(g_glow_up, "u_texel");
        g_glow_u_gain = gl.glGetUniformLocation(g_glow_up, "u_gain");
        gl.glUseProgram(g_glow_streak_program);
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_streak_program, "u_src"), 0);
        g_glow_u_streak_texel = gl.glGetUniformLocation(g_glow_streak_program, "u_texel");
        gl.glUseProgram(g_glow_composite);
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_composite, "u_src"), 0);
        g_glow_u_strength = gl.glGetUniformLocation(g_glow_composite, "u_strength");
        gl.glUniform1i(gl.glGetUniformLocation(g_glow_composite, "u_streak"), 1);
        g_glow_u_wet = gl.glGetUniformLocation(g_glow_composite, "u_wet");
        gl.glUseProgram(g_program);
        ensure_present_array();
    }
    return g_glow_prefilter != 0 && g_glow_down != 0 && g_glow_up != 0 && g_glow_composite != 0 && g_glow_streak_program != 0;
}

// A single-sample RGBA8 texture read with linear filtering: the target's colour and mask, or their copies
GLuint make_colour_texture(int32_t width, int32_t height, GLenum kind = GL_RGBA8) {
    GLuint name = 0;
    gl.glGenTextures(1, &name);
    gl.glBindTexture(GL_TEXTURE_2D, name);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(kind), width, height, 0, kind == GL_R8 ? GL_RED : GL_BGRA, GL_UNSIGNED_BYTE, 0);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return name;
}

// The glow's buffers: the copies at full size (of a multisampled target), the levels from half down. False when one is incomplete (the glow stays off)
bool create_glow_buffers(int32_t width, int32_t height) {
    bool complete = true;
    const int copies = g_color_texture != 0 ? 0 : 2;
    if (copies != 0) {
        gl.glGenFramebuffers(2, g_glow_copy_fbo);
    }
    for (int k = 0; k < copies; ++k) {
        g_glow_copy[k] = make_colour_texture(width, height, k == 0 ? GL_RGBA8 : GL_R8);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_glow_copy_fbo[k]);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_glow_copy[k], 0);
        complete = complete && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    gl.glGenFramebuffers(kGlowLevels, g_glow_fbo);
    gl.glGenTextures(kGlowLevels, g_glow_tex);
    int32_t w = width, h = height;
    for (int k = 0; k < kGlowLevels; ++k) {
        w = (w + 1) / 2;
        h = (h + 1) / 2;
        g_glow_size[k][0] = w;
        g_glow_size[k][1] = h;
        gl.glBindTexture(GL_TEXTURE_2D, g_glow_tex[k]);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, w, h, 0, GL_RGB, GL_FLOAT, 0);   // half the bytes of RGBA16F; nothing reads an alpha
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_glow_fbo[k]);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_glow_tex[k], 0);
        complete = complete && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    // E4b: the streaks, at the size of level 0
    gl.glGenFramebuffers(1, &g_glow_streak_fbo);
    gl.glGenTextures(1, &g_glow_streak);
    gl.glBindTexture(GL_TEXTURE_2D, g_glow_streak);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, g_glow_size[0][0], g_glow_size[0][1], 0, GL_RGB, GL_FLOAT, 0);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_glow_streak_fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_glow_streak, 0);
    complete = complete && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    return complete;
}

void release_glow_buffers() {
    if (g_glow_fbo[0] != 0) {
        gl.glDeleteFramebuffers(2, g_glow_copy_fbo);   // 0 (no copies) is ignored
        gl.glDeleteTextures(2, g_glow_copy);
        gl.glDeleteFramebuffers(kGlowLevels, g_glow_fbo);
        gl.glDeleteTextures(kGlowLevels, g_glow_tex);
        for (int k = 0; k < 2; ++k) {
            g_glow_copy_fbo[k] = 0;
            g_glow_copy[k] = 0;
        }
        for (int k = 0; k < kGlowLevels; ++k) {
            g_glow_fbo[k] = 0;
            g_glow_tex[k] = 0;
        }
        gl.glDeleteFramebuffers(1, &g_glow_streak_fbo);
        gl.glDeleteTextures(1, &g_glow_streak);
        g_glow_streak_fbo = 0;
        g_glow_streak = 0;
    }
    if (g_mask_buffer != 0) {
        gl.glDeleteRenderbuffers(1, &g_mask_buffer);
        g_mask_buffer = 0;
    }
    if (g_mask_texture != 0) {
        gl.glDeleteTextures(1, &g_mask_texture);
        g_mask_texture = 0;
    }
    g_glow_ready = false;
}

bool ensure_shaft_programs() {
    if (!g_shaft_tried) {
        g_shaft_tried = true;
        g_shaft_source = make_program(kPresentVertexShader, kShaftSourceFragmentShader);
        g_shaft_blur = make_program(kPresentVertexShader, kShaftBlurFragmentShader);
        g_shaft_composite = make_program(kPresentVertexShader, kShaftCompositeFragmentShader);
        if (g_shaft_source == 0 || g_shaft_blur == 0 || g_shaft_composite == 0) {
            printf("video: sun shafts unavailable: %s\n", g_error);
            return false;
        }
        gl.glUseProgram(g_shaft_source);
        gl.glUniform1i(gl.glGetUniformLocation(g_shaft_source, "u_color"), 0);
        gl.glUniform1i(gl.glGetUniformLocation(g_shaft_source, "u_depth"), 1);
        g_shaft_u_size = gl.glGetUniformLocation(g_shaft_source, "u_size");
        g_shaft_u_proj = gl.glGetUniformLocation(g_shaft_source, "u_proj");
        g_shaft_u_sun = gl.glGetUniformLocation(g_shaft_source, "u_sun");
        gl.glUseProgram(g_shaft_blur);
        gl.glUniform1i(gl.glGetUniformLocation(g_shaft_blur, "u_src"), 0);
        g_shaft_u_sun_uv = gl.glGetUniformLocation(g_shaft_blur, "u_sun_uv");
        g_shaft_u_blur = gl.glGetUniformLocation(g_shaft_blur, "u_blur");
        gl.glUseProgram(g_shaft_composite);
        gl.glUniform1i(gl.glGetUniformLocation(g_shaft_composite, "u_src"), 0);
        g_shaft_u_gain = gl.glGetUniformLocation(g_shaft_composite, "u_gain");
        gl.glUseProgram(g_program);
        ensure_present_array();
    }
    return g_shaft_source != 0 && g_shaft_blur != 0 && g_shaft_composite != 0;
}

bool create_shaft_buffers(int32_t width, int32_t height) {
    bool complete = true;
    if (g_color_texture == 0) {
        gl.glGenFramebuffers(1, &g_shaft_copy_fbo);
        g_shaft_copy = make_colour_texture(width, height);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_shaft_copy_fbo);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_shaft_copy, 0);
        complete = complete && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    for (int k = 0; k < 2; ++k) {
        const int32_t part = k == 0 ? 2 : 4;
        g_shaft_size[k][0] = (width + part - 1) / part;
        g_shaft_size[k][1] = (height + part - 1) / part;
    }
    gl.glGenFramebuffers(2, g_shaft_fbo);
    gl.glGenTextures(2, g_shaft_tex);
    for (int k = 0; k < 2; ++k) {
        gl.glBindTexture(GL_TEXTURE_2D, g_shaft_tex[k]);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, g_shaft_size[k][0], g_shaft_size[k][1], 0, GL_RED, GL_FLOAT, 0);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_shaft_fbo[k]);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_shaft_tex[k], 0);
        complete = complete && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    return complete;
}

void release_shaft_buffers() {
    if (g_shaft_fbo[0] != 0) {
        gl.glDeleteFramebuffers(1, &g_shaft_copy_fbo);   // 0 (no copy) is ignored
        gl.glDeleteTextures(1, &g_shaft_copy);
        gl.glDeleteFramebuffers(2, g_shaft_fbo);
        gl.glDeleteTextures(2, g_shaft_tex);
        g_shaft_copy_fbo = 0;
        g_shaft_copy = 0;
        g_shaft_fbo[0] = g_shaft_fbo[1] = 0;
        g_shaft_tex[0] = g_shaft_tex[1] = 0;
    }
    g_shaft_ready = false;
}

bool ensure_debug_program() {
    if (!g_debug_tried) {
        g_debug_tried = true;
        g_debug_program = make_program(kPresentVertexShader, kWorldDebugFragmentShader);
        if (g_debug_program == 0) {
            printf("video: world debug view unavailable: %s\n", g_error);
            return false;
        }
        gl.glUseProgram(g_debug_program);
        gl.glUniform1i(gl.glGetUniformLocation(g_debug_program, "u_depth"), 0);
        g_debug_u_size = gl.glGetUniformLocation(g_debug_program, "u_size");
        g_debug_u_proj = gl.glGetUniformLocation(g_debug_program, "u_proj");
        gl.glUseProgram(g_program);
        if (g_present_array == 0) {
            gl.glGenVertexArrays(1, &g_present_array);
        }
    }
    return g_debug_program != 0;
}

// Some option of the world pass is on: the target's depth is a texture and the passes run
bool world_pass_wanted() {
    return g_options.soft_particles != 0 || g_options.ambient_occlusion != 0 || g_options.world_debug != 0 || g_options.haze != 0 || g_options.film_grain != 0 || g_options.vignette != 0 ||
           (g_options.glow != 0 && g_glow_programs) || g_options.sun_shafts != 0;
}

// The single-sample depth copy every pass reads, then the buffers of the passes that are on (the occlusion's two half-resolution ones). False (the passes stay off)
// when the copy is incomplete; a pass whose own buffers are incomplete stays off alone.
bool create_world_buffers(int32_t width, int32_t height, bool occlusion) {
    const int32_t half_width = (width + 1) / 2;
    const int32_t half_height = (height + 1) / 2;
    g_world_depth = make_ao_texture(GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, width, height);
    gl.glGenFramebuffers(1, &g_world_depth_fbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_world_depth_fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_world_depth, 0);
    gl.glDrawBuffer(GL_NONE);
    gl.glReadBuffer(GL_NONE);
    const bool depth_complete = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!occlusion) {
        return depth_complete;
    }
    bool complete = depth_complete;
    gl.glGenFramebuffers(2, g_ao_fbo);
    for (int index = 0; index < 2; ++index) {
        g_ao_texture[index] = make_ao_texture(GL_RG16F, GL_RG, GL_FLOAT, half_width, half_height);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_ao_fbo[index]);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_ao_texture[index], 0);
        complete = complete && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    g_ao_ready = complete;
    return depth_complete;
}

// The CRT present's and the dither pass's programs, made the first time a target or a present wants them (never with their options off)
bool g_crt_tried = false;
bool g_dither_tried = false;

void ensure_present_array() {
    if (g_present_array == 0) {
        gl.glGenVertexArrays(1, &g_present_array);
    }
}

bool ensure_crt_program() {
    if (!g_crt_tried) {
        g_crt_tried = true;
        g_crt_program = make_program(kPresentVertexShader, with_curve(kCrtFragmentShader).text);
        if (g_crt_program == 0) {
            printf("video: CRT scaling unavailable: %s\n", g_error);
        } else {
            gl.glUseProgram(g_crt_program);
            gl.glUniform1i(gl.glGetUniformLocation(g_crt_program, "u_image"), 0);
            g_crt_source = gl.glGetUniformLocation(g_crt_program, "u_source");
            g_crt_scale = gl.glGetUniformLocation(g_crt_program, "u_scale");
            g_crt_mask = gl.glGetUniformLocation(g_crt_program, "u_mask");
            gl.glUseProgram(g_program);
            ensure_present_array();
        }
    }
    return g_crt_program != 0;
}

bool g_plain_tried = false;

bool ensure_plain_program() {
    if (!g_plain_tried) {
        g_plain_tried = true;
        g_plain_program = make_program(kPresentVertexShader, with_curve(kPlainFragmentShader).text);
        if (g_plain_program == 0) {
            printf("video: curved screen unavailable: %s\n", g_error);
        } else {
            gl.glUseProgram(g_plain_program);
            gl.glUniform1i(gl.glGetUniformLocation(g_plain_program, "u_image"), 0);
            g_plain_source = gl.glGetUniformLocation(g_plain_program, "u_source");
            g_plain_nearest = gl.glGetUniformLocation(g_plain_program, "u_nearest");
            gl.glUseProgram(g_program);
            ensure_present_array();
        }
    }
    return g_plain_program != 0;
}

bool ensure_dither_program() {
    if (!g_dither_tried) {
        g_dither_tried = true;
        g_dither_program = make_program(kPresentVertexShader, kDitherFragmentShader);
        if (g_dither_program == 0) {
            printf("video: PlayStation dither unavailable: %s\n", g_error);
        } else {
            gl.glUseProgram(g_dither_program);
            gl.glUniform1i(gl.glGetUniformLocation(g_dither_program, "u_image"), 0);
            g_dither_size = gl.glGetUniformLocation(g_dither_program, "u_size");
            gl.glUseProgram(g_program);
            ensure_present_array();
        }
    }
    return g_dither_program != 0;
}

bool create_target(int32_t width, int32_t height) {
    release_target();
    GLint max_samples = 0;
    gl.glGetIntegerv(GL_MAX_SAMPLES, &max_samples);
    g_samples = g_options.samples > max_samples ? max_samples : g_options.samples;
    if (g_samples < 2) {
        g_samples = 0;
    }
    // the world pass needs the depth as a texture; with its options off the depth is the renderbuffer it always was
    g_target_world = world_pass_wanted();
    const bool ao_on = g_options.ambient_occlusion != 0 && ensure_ao_programs();
    const bool debug_on = g_options.world_debug != 0 && ensure_debug_program();
    const bool haze_on = g_options.haze != 0 && ensure_haze_program();
    const bool lens_on = (g_options.film_grain != 0 || g_options.vignette != 0) && ensure_lens_program();
    const bool glow_on = g_options.glow != 0 && g_glow_programs && ensure_glow_programs();
    const bool shafts_on = g_options.sun_shafts != 0 && ensure_shaft_programs();
    const bool occlusion = ao_on || debug_on || haze_on || lens_on || glow_on || shafts_on || g_soft_programs;   // the depth is a texture (E9: the soft draws read its copy)
    gl.glGenFramebuffers(1, &g_framebuffer);
    if (g_samples == 0) {
        g_color_texture = make_colour_texture(width, height);
    } else {
        gl.glGenRenderbuffers(1, &g_color_buffer);
        gl.glBindRenderbuffer(GL_RENDERBUFFER, g_color_buffer);
        gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, g_samples, GL_RGBA8, width, height);
    }
    if (occlusion) {
        const GLenum kind = g_samples != 0 ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
        gl.glGenTextures(1, &g_depth_texture);
        gl.glBindTexture(kind, g_depth_texture);
        if (g_samples != 0) {
            gl.glTexImage2DMultisample(kind, g_samples, GL_DEPTH_COMPONENT24, width, height, GL_TRUE);
        } else {
            gl.glTexImage2D(kind, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 0);
            gl.glTexParameteri(kind, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            gl.glTexParameteri(kind, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    } else {
        gl.glGenRenderbuffers(1, &g_depth_buffer);
        gl.glBindRenderbuffer(GL_RENDERBUFFER, g_depth_buffer);
        if (g_samples != 0) {
            gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, g_samples, GL_DEPTH_COMPONENT24, width, height);
        } else {
            gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
        }
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    if (g_color_texture != 0) {
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_color_texture, 0);
    } else {
        gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_color_buffer);
    }
    if (glow_on) {
        // E4: the light mask, the draws' second output
        if (g_samples != 0) {
            gl.glGenRenderbuffers(1, &g_mask_buffer);
            gl.glBindRenderbuffer(GL_RENDERBUFFER, g_mask_buffer);
            gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, g_samples, GL_R8, width, height);
            gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, g_mask_buffer);
        } else {
            g_mask_texture = make_colour_texture(width, height, GL_R8);   // the light's weight: one number
            gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, g_mask_texture, 0);
        }
        const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        gl.glDrawBuffers(2, both);
    }
    if (occlusion) {
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, g_samples != 0 ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D, g_depth_texture, 0);
    } else {
        gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_depth_buffer);
    }
    if (gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        set_error("incomplete framebuffer");
        return false;
    }
    if (occlusion && g_color_texture != 0) {
        gl.glGenFramebuffers(1, &g_pass_fbo);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_pass_fbo);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_color_texture, 0);
        if (gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            gl.glDeleteFramebuffers(1, &g_pass_fbo);
            g_pass_fbo = 0;
        }
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    }
    if (occlusion) {
        g_world_ready = create_world_buffers(width, height, ao_on);
        g_debug_ready = g_world_ready && debug_on;
        g_haze_ready = g_world_ready && haze_on;
        g_lens_ready = g_world_ready && lens_on;
        g_glow_ready = g_world_ready && glow_on && create_glow_buffers(width, height);
        if (glow_on && !g_glow_ready) {
            printf("video: glow unavailable: incomplete buffers\n");
        } else if (g_glow_ready) {
            printf("video: glow on, strength %d\n", static_cast<int>(g_options.glow));
        }
        g_shaft_ready = g_world_ready && shafts_on && create_shaft_buffers(width, height);
        if (shafts_on && !g_shaft_ready) {
            printf("video: sun shafts unavailable: incomplete buffers\n");
        } else if (g_shaft_ready) {
            printf("video: sun shafts on, strength %d\n", static_cast<int>(g_options.sun_shafts));
        }
        g_ao_ready = g_world_ready && g_ao_ready;
        g_soft_ready = g_world_ready && g_soft_programs;   // E9: the depth copy alone is enough for the soft draws
        g_world_ready = g_ao_ready || g_debug_ready || g_haze_ready || g_lens_ready || g_glow_ready || g_shaft_ready;
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
        if (ao_on && !g_ao_ready) {
            printf("video: ambient occlusion unavailable: incomplete buffers\n");
        }
    }
    if (g_samples != 0) {   // a single-sampled colour is a texture: the present reads it where it is
        gl.glGenFramebuffers(1, &g_resolve_framebuffer);
        gl.glGenTextures(1, &g_resolve_texture);
        gl.glBindTexture(GL_TEXTURE_2D, g_resolve_texture);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_BYTE, 0);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_resolve_framebuffer);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_resolve_texture, 0);
        if (gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            set_error("incomplete resolve framebuffer");
            return false;
        }
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    }
    g_target_dither = g_options.psx_dither != 0;
    if (g_target_dither && ensure_dither_program()) {
        // the dithered copy of the picture: the present reads it instead of the resolved target
        gl.glGenFramebuffers(1, &g_dither_fbo);
        gl.glGenTextures(1, &g_dither_texture);
        gl.glBindTexture(GL_TEXTURE_2D, g_dither_texture);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_BYTE, 0);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_dither_fbo);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_dither_texture, 0);
        if (gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            printf("video: PlayStation dither unavailable: incomplete buffer\n");
            gl.glDeleteFramebuffers(1, &g_dither_fbo);
            gl.glDeleteTextures(1, &g_dither_texture);
            g_dither_fbo = 0;
            g_dither_texture = 0;
        }
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    }
    if (g_samples != 0) {
        gl.glEnable(GL_MULTISAMPLE);
    } else {
        gl.glDisable(GL_MULTISAMPLE);
    }
    gl.glViewport(0, 0, width, height);
    g_target_width = width;
    g_target_height = height;
    if (g_read_back != 0) {
        OT_SDL(SDL_free)(g_read_back);
    }
    g_read_back = static_cast<uint32_t *>(OT_SDL(SDL_malloc)(static_cast<size_t>(width) * height * 8u));
    return g_read_back != 0;
}

// The rectangle of a `width` x `height` window the picture covers: all of it when stretched, else the largest one of the mode's shape, centred.
void shown_rectangle(int width, int height, int *left, int *bottom, int *shown_width, int *shown_height) {
    *shown_width = width;
    *shown_height = height;
    if (!g_options.stretch && g_mode.width > 0 && g_mode.height > 0) {
        *shown_height = static_cast<int>(static_cast<long long>(width) * g_mode.height / g_mode.width);
        if (*shown_height > height) {
            *shown_height = height;
            *shown_width = static_cast<int>(static_cast<long long>(height) * g_mode.width / g_mode.height);
        }
    }
    *left = (width - *shown_width) / 2;
    *bottom = (height - *shown_height) / 2;
}

// The driver's limits, asked once: a glGet is a point where the driver's thread must have caught up with every call queued before it, so asking each frame made
// the first frame after a level's load (130 texture chains and a world's first draws queued behind it) wait 80-120 ms in it
GLint g_limit_renderbuffer = -1;
GLint g_limit_samples = -1;

// The size the options ask of the target: the mode's, a fixed one, or what the picture covers of the window
void wanted_target(int32_t *width, int32_t *height) {
    *width = g_mode.width;
    *height = g_mode.height;
    if (g_options.follow_window) {
        SDL_Window *window = ot_hal_sdl_window_get();
        int window_width = 0;
        int window_height = 0;
        if (window != 0 && OT_SDL(SDL_GetWindowSizeInPixels)(window, &window_width, &window_height) && window_width > 0 && window_height > 0) {
            int left = 0;
            int bottom = 0;
            int shown_width = 0;
            int shown_height = 0;
            shown_rectangle(window_width, window_height, &left, &bottom, &shown_width, &shown_height);
            if (shown_width > 0 && shown_height > 0) {
                *width = shown_width;
                *height = shown_height;
            }
        }
    } else if (g_options.target_width > 0 && g_options.target_height > 0) {
        *width = g_options.target_width;
        *height = g_options.target_height;
    }
    if (g_limit_renderbuffer < 0) {
        g_limit_renderbuffer = 0;
        gl.glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &g_limit_renderbuffer);
        g_limit_samples = 0;
        gl.glGetIntegerv(GL_MAX_SAMPLES, &g_limit_samples);
    }
    const GLint limit = g_limit_renderbuffer;
    g_supersample_used = 100;
    if (g_options.supersample > 100 && (g_options.follow_window || (g_options.target_width > 0 && g_options.target_height > 0))) {
        // the largest factor up to the one asked (in steps of 5%) whose target fits the driver's size limit and about 400 MB: width x height x (4 colour + 4 depth) x samples
        // (the budget limits only the factor: a window-sized target is made whatever it costs)
        const GLint max_samples = g_limit_samples;
        const int64_t samples = g_options.samples < 2 ? 1 : (g_options.samples > max_samples ? (max_samples < 1 ? 1 : max_samples) : g_options.samples);
        for (int32_t factor = g_options.supersample > 400 ? 400 : g_options.supersample; factor > 100; factor -= 5) {
            const int64_t scaled_width = (static_cast<int64_t>(*width) * factor / 100 + 1) & ~static_cast<int64_t>(1);
            const int64_t scaled_height = (static_cast<int64_t>(*height) * factor / 100 + 1) & ~static_cast<int64_t>(1);
            // (ambient occlusion adds a single-sample depth copy, 4 bytes, and two half-resolution RG16F buffers, 2 bytes, a pixel)
            if ((limit > 0 && (scaled_width > limit || scaled_height > limit)) ||
                scaled_width * scaled_height * (8 * samples + (g_options.ambient_occlusion != 0 ? 6 : 0)) > kSupersampleBudget) {
                continue;
            }
            *width = static_cast<int32_t>(scaled_width);
            *height = static_cast<int32_t>(scaled_height);
            g_supersample_used = factor;
            break;
        }
    }
    if (limit > 0 && (*width > limit || *height > limit)) {
        // still too big (a fixed size, or the window itself): the largest target of the same shape the driver takes
        const double fit = static_cast<double>(limit) / static_cast<double>(*width > *height ? *width : *height);
        *width = static_cast<int32_t>(static_cast<double>(*width) * fit) & ~1;
        *height = static_cast<int32_t>(static_cast<double>(*height) * fit) & ~1;
        if (*width < 2 || *height < 2) {
            *width = g_mode.width;
            *height = g_mode.height;
        }
    }
}

bool create_wanted_target() {
    int32_t width = 0;
    int32_t height = 0;
    wanted_target(&width, &height);
    return create_target(width, height);
}

// lround, which the VC6 SDK headers of the video_replay target lack: half away from zero
int64_t round_away(double value) { return static_cast<int64_t>(value >= 0.0 ? floor(value + 0.5) : ceil(value - 0.5)); }

// GL_EXT_texture_filter_anisotropic / ARB_texture_filter_anisotropic and its limit (1 without them)
void check_anisotropy() {
    if (g_anisotropy_checked) {
        return;
    }
    g_anisotropy_checked = true;
    GLint count = 0;
    gl.glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint index = 0; index < count; ++index) {
        const char *name = reinterpret_cast<const char *>(gl.glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(index)));
        if (name != 0 && (strcmp(name, "GL_EXT_texture_filter_anisotropic") == 0 || strcmp(name, "GL_ARB_texture_filter_anisotropic") == 0)) {
            GLfloat limit = 1.0f;
            gl.glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &limit);
            if (limit > 1.0f) {
                g_anisotropy_limit = limit;
            }
            return;
        }
    }
}

void release_samplers() {
    if (g_samplers_made) {
        gl.glDeleteSamplers(6, g_samplers);
        g_samplers_made = false;
    }
}

// The LOD bias of the world's filtered draws: the option's, and -log2 of the supersampling factor (at most -2), so a texture is as sharp as it is at the picture's own size
float world_lod_bias() {
    float bias = g_options.lod_bias;
    if (g_supersample_used > 100) {
        const float sharpen = -static_cast<float>(log(static_cast<double>(g_supersample_used) / 100.0) / 0.6931471805599453);
        bias += sharpen < -2.0f ? -2.0f : sharpen;
    }
    return bias;
}

// The six samplers for the options' anisotropy (1 = trilinear, 2..16 = that many taps up to the driver's limit) and LOD bias
bool samplers_current() {
    return g_samplers_made && g_sampler_anisotropy == g_options.anisotropy && g_sampler_bias == world_lod_bias();
}

void ensure_samplers() {
    if (samplers_current()) {
        return;
    }
    check_anisotropy();
    release_samplers();
    gl.glGenSamplers(6, g_samplers);
    float taps = static_cast<float>(g_options.anisotropy);
    if (taps > g_anisotropy_limit) {
        taps = g_anisotropy_limit;
    }
    for (int index = 0; index < 6; ++index) {
        const GLuint sampler = g_samplers[index];
        const GLint wrap = (index & 1) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        const GLint min_filter = index < 2 ? GL_NEAREST : index < 4 ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR;
        gl.glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, min_filter);
        gl.glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, index < 2 ? GL_NEAREST : GL_LINEAR);
        gl.glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, wrap);
        gl.glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, wrap);
        if (index >= 4) {
            if (taps > 1.0f) {
                gl.glSamplerParameterf(sampler, GL_TEXTURE_MAX_ANISOTROPY_EXT, taps);
            }
            if (world_lod_bias() != 0.0f) {
                gl.glSamplerParameterf(sampler, GL_TEXTURE_LOD_BIAS, world_lod_bias());
            }
        }
    }
    g_samplers_made = true;
    g_sampler_anisotropy = g_options.anisotropy;
    g_sampler_bias = world_lod_bias();
}

// The mip chain of a texture whose alpha is a cut-out (every texel 0 or 255: a fence, a leaf, a chain-link). Averaged alpha would thin it out with distance, and the
// colour of the clear texels would darken its edges, so: each level averages colour weighted by alpha, and its alpha is scaled (clipped at 1) until the share of
// texels past the cut-off (one half) is the base level's. `base` is level 0 as BGRA. False when there is nothing to preserve (opaque, or alpha that is not a cut-out):
// the caller lets the driver build the chain. `smooth`: level 0 is a picture from the texture pack of a texture that is a cut-out, whose alpha an upscaler made smooth;
// it counts as a cut-out all the same, its coverage being the texels at one half or more (for alpha of 0 and 255 only, the same count as without).
// The answer is levels 1 and up one after the other (upload_chain; SDL_free it), or 0. Touches no GL and no state of ours: the workers run it too.
struct MipTexel {
    float r, g, b, a; // colour 0..255, alpha 0..1 (the true average, which the next level is made from)
};

uint32_t *cutout_chain(const uint32_t *base, int32_t width, int32_t height, bool smooth) {
    const uint32_t texels = static_cast<uint32_t>(width) * static_cast<uint32_t>(height);
    uint32_t covered = 0;
    for (uint32_t index = 0; index < texels; ++index) {
        const uint32_t alpha = base[index] >> 24;
        if (!smooth && alpha != 0 && alpha != 255) {
            return 0;
        }
        covered += alpha >= 128 ? 1u : 0u;
    }
    if (covered == 0 || covered == texels || width * height < 2) {
        return 0;
    }
    const float target = static_cast<float>(covered) / static_cast<float>(texels);
    MipTexel *previous = static_cast<MipTexel *>(OT_SDL(SDL_malloc)(sizeof(MipTexel) * texels));
    MipTexel *current = static_cast<MipTexel *>(OT_SDL(SDL_malloc)(sizeof(MipTexel) * texels));
    uint32_t total = 0;
    for (int32_t w = width, h = height; w > 1 || h > 1;) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        total += static_cast<uint32_t>(w) * static_cast<uint32_t>(h);
    }
    uint32_t *chain = static_cast<uint32_t *>(OT_SDL(SDL_malloc)(sizeof(uint32_t) * total));
    uint32_t *bytes = chain;
    if (previous == 0 || current == 0 || chain == 0) {
        OT_SDL(SDL_free)(previous);
        OT_SDL(SDL_free)(current);
        OT_SDL(SDL_free)(chain);
        return 0;
    }
    for (uint32_t index = 0; index < texels; ++index) {
        previous[index].r = static_cast<float>((base[index] >> 16) & 0xffu);
        previous[index].g = static_cast<float>((base[index] >> 8) & 0xffu);
        previous[index].b = static_cast<float>(base[index] & 0xffu);
        previous[index].a = static_cast<float>(base[index] >> 24) / 255.0f;
    }
    int32_t source_width = width;
    int32_t source_height = height;
    while (source_width > 1 || source_height > 1) {
        const int32_t level_width = source_width > 1 ? source_width / 2 : 1;
        const int32_t level_height = source_height > 1 ? source_height / 2 : 1;
        const uint32_t count = static_cast<uint32_t>(level_width) * static_cast<uint32_t>(level_height);
        for (int32_t y = 0; y < level_height; ++y) {
            for (int32_t x = 0; x < level_width; ++x) {
                float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f, plain_r = 0.0f, plain_g = 0.0f, plain_b = 0.0f;
                for (int32_t k = 0; k < 4; ++k) {
                    const int32_t sx = (2 * x + (k & 1)) < source_width ? 2 * x + (k & 1) : source_width - 1;
                    const int32_t sy = (2 * y + (k >> 1)) < source_height ? 2 * y + (k >> 1) : source_height - 1;
                    const MipTexel &texel = previous[sy * source_width + sx];
                    r += texel.r * texel.a;
                    g += texel.g * texel.a;
                    b += texel.b * texel.a;
                    plain_r += texel.r;
                    plain_g += texel.g;
                    plain_b += texel.b;
                    a += texel.a;
                }
                MipTexel &out = current[y * level_width + x];
                out.a = a * 0.25f;
                out.r = a > 0.0f ? r / a : plain_r * 0.25f;
                out.g = a > 0.0f ? g / a : plain_g * 0.25f;
                out.b = a > 0.0f ? b / a : plain_b * 0.25f;
            }
        }
        // the smallest scale (1..64) that gives the base level's share of texels past one half
        float scale = 1.0f;
        uint32_t past = 0;
        for (uint32_t index = 0; index < count; ++index) {
            past += current[index].a > 0.5f ? 1u : 0u;
        }
        if (static_cast<float>(past) < target * static_cast<float>(count)) {
            float low = 1.0f;
            float high = 64.0f;
            for (int step = 0; step < 14; ++step) {
                const float middle = (low + high) * 0.5f;
                uint32_t over = 0;
                for (uint32_t index = 0; index < count; ++index) {
                    over += current[index].a * middle > 0.5f ? 1u : 0u;
                }
                if (static_cast<float>(over) >= target * static_cast<float>(count)) {
                    high = middle;
                } else {
                    low = middle;
                }
            }
            scale = high;
        }
        for (uint32_t index = 0; index < count; ++index) {
            const float alpha = current[index].a * scale;
            const uint32_t a8 = static_cast<uint32_t>((alpha > 1.0f ? 1.0f : alpha) * 255.0f + 0.5f);
            bytes[index] = (a8 << 24) | (static_cast<uint32_t>(current[index].r + 0.5f) << 16) | (static_cast<uint32_t>(current[index].g + 0.5f) << 8) |
                           static_cast<uint32_t>(current[index].b + 0.5f);
        }
        bytes += count;
        MipTexel *swap = previous;
        previous = current;
        current = swap;
        source_width = level_width;
        source_height = level_height;
    }
    OT_SDL(SDL_free)(previous);
    OT_SDL(SDL_free)(current);
    return chain;
}

// The levels of cutout_chain into the bound texture; frees them
void upload_chain(uint32_t *chain, int32_t width, int32_t height) {
    const uint32_t *bytes = chain;
    for (int32_t level = 1; width > 1 || height > 1; ++level) {
        width = width > 1 ? width / 2 : 1;
        height = height > 1 ? height / 2 : 1;
        gl.glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, bytes);
        bytes += static_cast<uint32_t>(width) * static_cast<uint32_t>(height);
    }
    OT_SDL(SDL_free)(chain);
}

// The bound texture's levels 1 and up: `chain` (a cut-out's), or the driver's own when it is 0
void finish_mips(uint32_t *chain, int32_t width, int32_t height) {
    if (chain != 0) {
        ++g_stats.mip_cutouts;
        upload_chain(chain, width, height);
    } else {
        gl.glGenerateMipmap(GL_TEXTURE_2D);
    }
}

// The mip chain of the bound texture, from its level 0 read back from it (a picture from the pack brings its own: pack_apply)
void build_mips(Texture &texture) {
    uint32_t *base = static_cast<uint32_t *>(OT_SDL(SDL_malloc)(static_cast<size_t>(texture.real_width) * texture.real_height * 4u));
    uint32_t *chain = 0;
    if (base != 0) {
        gl.glGetTexImage(GL_TEXTURE_2D, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, base);   // the driver's thread must have caught up with everything queued before this
        chain = cutout_chain(base, texture.real_width, texture.real_height, texture.replaced && texture.cutout == 1);
        if (!texture.replaced) {
            texture.cutout = chain != 0 ? 1 : 2; // a replaced texture's class is its original's: an upscaled alpha is smooth, which would drop it out of the cut-out path
        }
        OT_SDL(SDL_free)(base);
    }
    finish_mips(chain, texture.real_width, texture.real_height);
}

// Whether the bound texture is a cut-out (every texel's alpha 0 or 255, some of each), looked at once after its texels change (build_mips settles it too)
bool is_cutout(Texture &texture) {
    if (texture.cutout == 0) {
        const uint32_t texels = static_cast<uint32_t>(texture.width) * static_cast<uint32_t>(texture.height);
        uint32_t *base = static_cast<uint32_t *>(OT_SDL(SDL_malloc)(static_cast<size_t>(texels) * 4u));
        texture.cutout = 2;
        if (base != 0) {
            gl.glGetTexImage(GL_TEXTURE_2D, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, base);
            uint32_t clear = 0;
            uint32_t solid = 0;
            for (uint32_t index = 0; index < texels; ++index) {
                const uint32_t alpha = base[index] >> 24;
                clear += alpha == 0 ? 1u : 0u;
                solid += alpha == 255 ? 1u : 0u;
            }
            texture.cutout = (clear != 0 && solid != 0 && clear + solid == texels) ? 1 : 2;
            OT_SDL(SDL_free)(base);
        }
    }
    return texture.cutout == 1;
}

// A rectangle in mode pixels (top-left origin) as the target's scissor
void scissor_mode(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (g_run_count != 0 && (x != g_scissor[0] || y != g_scissor[1] || w != g_scissor[2] || h != g_scissor[3])) {
        flush_draws();   // the queued draws are clipped to the scissor they came with
    }
    g_scissor[0] = x;
    g_scissor[1] = y;
    g_scissor[2] = w;
    g_scissor[3] = h;
    if (g_target_width == g_mode.width && g_target_height == g_mode.height) {
        gl.glScissor(x, g_mode.height - y - h, w, h);
        return;
    }
    const double sx = static_cast<double>(g_target_width) / g_mode.width;
    const double sy = static_cast<double>(g_target_height) / g_mode.height;
    const int32_t left = static_cast<int32_t>(round_away(x * sx));
    const int32_t right = static_cast<int32_t>(round_away((x + w) * sx));
    const int32_t top = static_cast<int32_t>(round_away(y * sy));
    const int32_t bottom = static_cast<int32_t>(round_away((y + h) * sy));
    gl.glScissor(left, g_target_height - bottom, right - left, bottom - top);
}

// The single-sample picture of the target: the target itself, or its copy (made here) when there is one
GLuint resolved_target() {
    if (g_resolve_framebuffer == 0) {
        return g_framebuffer;
    }
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_framebuffer);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_resolve_framebuffer);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glBlitFramebuffer(0, 0, g_target_width, g_target_height, 0, 0, g_target_width, g_target_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    return g_resolve_framebuffer;
}

// Where the passes draw, and the depth they read: the target's own when it is single-sampled, else its copy
GLuint pass_target() { return g_pass_fbo != 0 ? g_pass_fbo : g_framebuffer; }
GLuint pass_depth() { return g_pass_fbo != 0 ? g_depth_texture : g_world_depth; }

// The target's depth into the single-sample copy (a multisampled one is resolved by taking a sample), unless it has not changed since the last
void copy_depth() {
    if (g_world_depth_fresh) {
        return;
    }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_framebuffer);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_world_depth_fbo);
    gl.glBlitFramebuffer(0, 0, g_target_width, g_target_height, 0, 0, g_target_width, g_target_height, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    g_world_depth_fresh = true;
}

// The ambient occlusion: from the depth copy, at half resolution, blurred, then multiplied onto the colour inside the part of the frame the world covered. Called by
// world_pass_apply with the present's vertex array bound, unit 0 active, blending, depth and scissor off; leaves blending off and the target bound.
void ao_pass(int32_t half_width, int32_t half_height) {
    // 1: the occlusion, from the depth copy
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_ao_fbo[0]);
    gl.glViewport(0, 0, half_width, half_height);
    gl.glUseProgram(g_ao_program);
    gl.glUniform4f(g_ao_u_size, static_cast<float>(g_target_width), static_cast<float>(g_target_height), 0.0f, 0.0f);
    gl.glUniform4f(g_ao_u_params, kAoRadius, kAoStrength, kAoTan, kAoBias);
    gl.glUniform1i(g_ao_u_taps, g_options.ambient_occlusion >= 2 ? 12 : 8);
    gl.glBindTexture(GL_TEXTURE_2D, pass_depth());
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    // 2: the blur, across and then down (the result is in the first buffer again)
    gl.glUseProgram(g_ao_blur_program);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_ao_fbo[1]);
    gl.glUniform2i(g_ao_u_dir, 1, 0);
    gl.glBindTexture(GL_TEXTURE_2D, g_ao_texture[0]);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_ao_fbo[0]);
    gl.glUniform2i(g_ao_u_dir, 0, 1);
    gl.glBindTexture(GL_TEXTURE_2D, g_ao_texture[1]);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    // 3: multiplied onto the colour, inside the part of the frame the world covered
    gl.glBindFramebuffer(GL_FRAMEBUFFER, pass_target());
    gl.glViewport(0, 0, g_target_width, g_target_height);
    scissor_mode(g_world_rect[0], g_world_rect[1], g_world_rect[2] - g_world_rect[0], g_world_rect[3] - g_world_rect[1]);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glEnable(GL_BLEND);
    gl.glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    gl.glBlendEquation(GL_FUNC_ADD);
    gl.glUseProgram(g_ao_composite_program);
    gl.glUniform2f(g_ao_u_fade, kAoFadeFrom, kAoFadeTo);
    gl.glActiveTexture(GL_TEXTURE1);
    gl.glBindTexture(GL_TEXTURE_2D, g_ao_texture[0]);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, pass_depth());
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glDisable(GL_BLEND);
}

// The debug view (OT_WORLD_DEBUG=distance): the world's pixels replaced by their distance bands (kWorldDebugFragmentShader)
// E2, distance haze: blended over the world's pixels by the look of this view (kHazeFragmentShader). Not run outside a level or without a camera (g_look.level -1).
void haze_pass() {
    if (!g_look_valid || g_look.level < 0 || !(g_look.haze[3] > 0.0f) || !(g_look.projection[0] > 0.0f) || !(g_look.projection[3] > 0.0f) || !(g_look.haze_shape[1] > 0.0f)) {
        return;
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, pass_target());
    gl.glViewport(0, 0, g_target_width, g_target_height);
    scissor_mode(g_world_rect[0], g_world_rect[1], g_world_rect[2] - g_world_rect[0], g_world_rect[3] - g_world_rect[1]);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glEnable(GL_BLEND);
    gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.glUseProgram(g_haze_program);
    gl.glUniform4f(g_haze_u_size, static_cast<float>(g_target_width), static_cast<float>(g_target_height), static_cast<float>(g_mode.width), static_cast<float>(g_mode.height));
    gl.glUniform4fv(g_haze_u_proj, 1, g_look.projection);
    for (int row = 0; row < 3; ++row) {
        gl.glUniform4fv(g_haze_u_inv[row], 1, g_look.view_inv[row]);
    }
    gl.glUniform4f(g_haze_u_haze, g_look.haze[0], g_look.haze[1], g_look.haze[2], g_look.haze[3] * kHazeMost);
    gl.glUniform4f(g_haze_u_shape, g_look.haze_shape[0], g_look.haze_shape[1], g_look.haze_shape[2] > 1.0f ? g_look.haze_shape[2] : 1.0f, g_look.haze_shape[3]);
    gl.glUniform4fv(g_haze_u_sun, 1, g_look.sun);
    gl.glBindTexture(GL_TEXTURE_2D, pass_depth());
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glDisable(GL_BLEND);
}

// E3: film grain and vignette over this view's world, in a level only (the look's level; the menus' 3D skater has none)
void lens_pass() {
    if (!g_look_valid || g_look.level < 0 || g_world_rect[2] <= g_world_rect[0] || g_world_rect[3] <= g_world_rect[1]) {
        return;
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, pass_target());
    gl.glViewport(0, 0, g_target_width, g_target_height);
    scissor_mode(g_world_rect[0], g_world_rect[1], g_world_rect[2] - g_world_rect[0], g_world_rect[3] - g_world_rect[1]);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glEnable(GL_BLEND);
    gl.glBlendFuncSeparate(GL_DST_COLOR, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    gl.glBlendEquation(GL_FUNC_ADD);
    gl.glUseProgram(g_lens_program);
    const float sx = static_cast<float>(g_target_width) / static_cast<float>(g_mode.width);
    const float sy = static_cast<float>(g_target_height) / static_cast<float>(g_mode.height);
    const float left = g_world_rect[0] * sx;
    const float width = (g_world_rect[2] - g_world_rect[0]) * sx;
    const float height = (g_world_rect[3] - g_world_rect[1]) * sy;
    const float bottom = static_cast<float>(g_target_height) - g_world_rect[3] * sy;
    gl.glUniform4f(g_lens_u_rect, left, bottom, width, height);
    // the grain's cell: about one pixel of a 1080-line output (a 2x supersampled 1080p target: 2 target pixels)
    const float cell = g_target_height > 1080 ? static_cast<float>(g_target_height) / 1080.0f : 1.0f;
    const uint64_t ticks = OT_SDL(SDL_GetTicksNS)() / 1000000u;
    const float seed = static_cast<float>((ticks * 24u / 1000u) % 4096u);
    gl.glUniform4f(g_lens_u_params, kGrainMost * static_cast<float>(g_options.film_grain) / 100.0f, kVignetteMost * static_cast<float>(g_options.vignette) / 100.0f, cell, seed);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glDisable(GL_BLEND);
}

// E4: the glow of this view, in a level only. The colour and the mask are copied out of the target (resolved), the source made at half resolution, blurred down and up
// again through the levels, and added over the view's world. Called with the target's draw buffers cut to the colour alone (world_pass_apply).
void glow_pass() {
    if (!g_look_valid || g_look.level < 0 || g_world_rect[2] <= g_world_rect[0] || g_world_rect[3] <= g_world_rect[1]) {
        return;
    }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_BLEND);
    if (g_color_texture == 0) {
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_framebuffer);
        for (int k = 0; k < 2; ++k) {
            gl.glReadBuffer(k == 0 ? GL_COLOR_ATTACHMENT0 : GL_COLOR_ATTACHMENT1);
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_glow_copy_fbo[k]);
            gl.glBlitFramebuffer(0, 0, g_target_width, g_target_height, 0, 0, g_target_width, g_target_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_framebuffer);
        gl.glReadBuffer(GL_COLOR_ATTACHMENT0);
    }
    // the source, at half resolution
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_glow_fbo[0]);
    gl.glViewport(0, 0, g_glow_size[0][0], g_glow_size[0][1]);
    gl.glUseProgram(g_glow_prefilter);
    gl.glUniform4f(g_glow_u_size, static_cast<float>(g_target_width), static_cast<float>(g_target_height), static_cast<float>(g_mode.width), static_cast<float>(g_mode.height));
    gl.glUniform4fv(g_glow_u_proj, 1, g_look.projection);
    gl.glUniform4fv(g_glow_u_sun, 1, g_look.sun);
    gl.glUniform4f(g_glow_u_params, kGlowKnee, kGlowSun, 0.0f, 0.0f);
    // the look's glow (E4b), or a clear sky of the level's own hour when the host sent none
    const bool told = g_look.glow[1] > 0.0f || g_look.glow[2] > 0.0f;
    const float spread = told && g_look.glow[2] > 0.0f ? g_look.glow[2] : 1.0f;
    gl.glUniform4f(g_glow_u_look, g_look.glow[0], told ? g_look.glow[1] : 1.0f, spread, g_look.glow[3]);
    gl.glActiveTexture(GL_TEXTURE3);
    gl.glBindTexture(GL_TEXTURE_2D, pass_depth());
    gl.glActiveTexture(GL_TEXTURE1);
    gl.glBindTexture(GL_TEXTURE_2D, g_mask_texture != 0 ? g_mask_texture : g_glow_copy[1]);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, g_color_texture != 0 ? g_color_texture : g_glow_copy[0]);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    // down
    gl.glUseProgram(g_glow_down);
    for (int k = 1; k < kGlowLevels; ++k) {
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_glow_fbo[k]);
        gl.glViewport(0, 0, g_glow_size[k][0], g_glow_size[k][1]);
        gl.glUniform2f(g_glow_u_down_texel, 1.0f / g_glow_size[k - 1][0], 1.0f / g_glow_size[k - 1][1]);
        gl.glBindTexture(GL_TEXTURE_2D, g_glow_tex[k - 1]);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // E4b: the streaks on wet ground, from the source before the levels are added onto it
    const float wet = g_atmo_look_valid ? g_atmo_look.surface[0] : 0.0f;
    if (wet > 0.0f) {
        gl.glUseProgram(g_glow_streak_program);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_glow_streak_fbo);
        gl.glViewport(0, 0, g_glow_size[0][0], g_glow_size[0][1]);
        gl.glUniform2f(g_glow_u_streak_texel, 0.0f, 0.28f / 32.0f);   // over 28% of the view's height
        gl.glBindTexture(GL_TEXTURE_2D, g_glow_tex[0]);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // up, each level added to the one above it
    gl.glEnable(GL_BLEND);
    gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    gl.glBlendEquation(GL_FUNC_ADD);
    gl.glUseProgram(g_glow_up);
    gl.glUniform1f(g_glow_u_gain, spread);
    for (int k = kGlowLevels - 2; k >= 0; --k) {
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_glow_fbo[k]);
        gl.glViewport(0, 0, g_glow_size[k][0], g_glow_size[k][1]);
        gl.glUniform2f(g_glow_u_up_texel, 1.0f / g_glow_size[k + 1][0], 1.0f / g_glow_size[k + 1][1]);
        gl.glBindTexture(GL_TEXTURE_2D, g_glow_tex[k + 1]);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // over the view's world
    gl.glBindFramebuffer(GL_FRAMEBUFFER, pass_target());
    gl.glViewport(0, 0, g_target_width, g_target_height);
    scissor_mode(g_world_rect[0], g_world_rect[1], g_world_rect[2] - g_world_rect[0], g_world_rect[3] - g_world_rect[1]);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glUseProgram(g_glow_composite);
    gl.glUniform1f(g_glow_u_strength, kGlowMost * static_cast<float>(g_options.glow) / 100.0f);
    gl.glUniform1f(g_glow_u_wet, wet * kGlowStreak);
    gl.glActiveTexture(GL_TEXTURE1);
    gl.glBindTexture(GL_TEXTURE_2D, wet > 0.0f ? g_glow_streak : g_glow_tex[0]);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, g_glow_tex[0]);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glDisable(GL_BLEND);
}

// E5: the sun shafts of this view, only with a chosen hour outdoors (the look's glow[3], which DrawKit sets with the atmosphere's hour), the sun above the horizon and in
// front of the camera, and a sky not hidden by cloud (glow[1]: 0 overcast, in rain and snow). The rays fade as the sun leaves the screen, so a turn of the camera never
// pops them. The colour is copied out (resolved), the source made at half resolution and the blur at a quarter, added over the view's world.
void shaft_pass() {
    if (!g_look_valid || g_look.level < 0 || !(g_look.glow[3] > 0.5f) || !(g_look.sun[3] > 0.0f) || !(g_look.glow[1] > 0.0f) || !(g_look.projection[0] > 0.0f) ||
        g_world_rect[2] <= g_world_rect[0] || g_world_rect[3] <= g_world_rect[1]) {
        return;
    }
    const float sz = g_look.sun[2];
    if (!(sz > 0.05f)) {
        return;   // behind the camera (or at its side: the screen position runs away)
    }
    const float focal = g_look.projection[0];
    const float sun_x = g_look.projection[1] + focal * g_look.sun[0] / sz;   // game pixels, y down
    const float sun_y = g_look.projection[2] + focal * g_look.sun[1] / sz;
    const float sun_u = (sun_x + 0.5f) / static_cast<float>(g_mode.width);
    const float sun_v = 1.0f - (sun_y + 0.5f) / static_cast<float>(g_mode.height);
    // the fade: whole while the sun is on the screen, gone a third of a screen past its edge
    const float out_u = sun_u < 0.0f ? -sun_u : sun_u > 1.0f ? sun_u - 1.0f : 0.0f;
    const float out_v = sun_v < 0.0f ? -sun_v : sun_v > 1.0f ? sun_v - 1.0f : 0.0f;
    const float out = (out_u > out_v ? out_u : out_v) / 0.35f;
    const float fade = out >= 1.0f ? 0.0f : (1.0f - out) * (1.0f - out) * (3.0f - 2.0f * (1.0f - out)) * 1.0f;
    const float on = fade * g_look.sun[3] * (g_look.glow[1] > 1.0f ? 1.0f : g_look.glow[1]);
    if (!(on > 0.002f)) {
        return;
    }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_BLEND);
    if (g_color_texture == 0) {
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_framebuffer);
        gl.glReadBuffer(GL_COLOR_ATTACHMENT0);
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_shaft_copy_fbo);
        gl.glBlitFramebuffer(0, 0, g_target_width, g_target_height, 0, 0, g_target_width, g_target_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    // the source
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_shaft_fbo[0]);
    gl.glViewport(0, 0, g_shaft_size[0][0], g_shaft_size[0][1]);
    gl.glUseProgram(g_shaft_source);
    gl.glUniform4f(g_shaft_u_size, static_cast<float>(g_target_width), static_cast<float>(g_target_height), static_cast<float>(g_mode.width), static_cast<float>(g_mode.height));
    gl.glUniform4fv(g_shaft_u_proj, 1, g_look.projection);
    gl.glUniform4fv(g_shaft_u_sun, 1, g_look.sun);
    gl.glActiveTexture(GL_TEXTURE1);
    gl.glBindTexture(GL_TEXTURE_2D, pass_depth());
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, g_color_texture != 0 ? g_color_texture : g_shaft_copy);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    // the rays
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_shaft_fbo[1]);
    gl.glViewport(0, 0, g_shaft_size[1][0], g_shaft_size[1][1]);
    gl.glUseProgram(g_shaft_blur);
    gl.glUniform2f(g_shaft_u_sun_uv, sun_u, sun_v);
    gl.glUniform4f(g_shaft_u_blur, kShaftsLength, 0.965f, 0.0f, 0.0f);
    gl.glBindTexture(GL_TEXTURE_2D, g_shaft_tex[0]);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    // over the view's world, warmer low in the sky (the look's glow[0])
    gl.glBindFramebuffer(GL_FRAMEBUFFER, pass_target());
    gl.glViewport(0, 0, g_target_width, g_target_height);
    scissor_mode(g_world_rect[0], g_world_rect[1], g_world_rect[2] - g_world_rect[0], g_world_rect[3] - g_world_rect[1]);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glEnable(GL_BLEND);
    gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    gl.glBlendEquation(GL_FUNC_ADD);
    gl.glUseProgram(g_shaft_composite);
    const float warm = g_look.glow[0] < 0.0f ? 0.0f : g_look.glow[0] > 1.0f ? 1.0f : g_look.glow[0];
    const float gain = kShaftsMost * static_cast<float>(g_options.sun_shafts) / 100.0f * on;
    gl.glUniform4f(g_shaft_u_gain, gain * (1.0f + 0.15f * warm), gain * (1.0f - 0.05f * warm), gain * (1.0f - 0.35f * warm), 0.0f);
    gl.glBindTexture(GL_TEXTURE_2D, g_shaft_tex[1]);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glDisable(GL_BLEND);
}

void debug_pass() {
    gl.glBindFramebuffer(GL_FRAMEBUFFER, pass_target());
    gl.glViewport(0, 0, g_target_width, g_target_height);
    scissor_mode(g_world_rect[0], g_world_rect[1], g_world_rect[2] - g_world_rect[0], g_world_rect[3] - g_world_rect[1]);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glUseProgram(g_debug_program);
    gl.glUniform4f(g_debug_u_size, static_cast<float>(g_target_width), static_cast<float>(g_target_height), static_cast<float>(g_mode.width), static_cast<float>(g_mode.height));
    const bool placed = g_atmo_look_valid && g_atmo_look.projection[0] > 0.0f;
    gl.glUniform4f(g_debug_u_proj, placed ? g_atmo_look.projection[0] : 0.0f, placed ? g_atmo_look.projection[1] : 0.0f, placed ? g_atmo_look.projection[2] : 0.0f, g_near_over_focal);
    gl.glBindTexture(GL_TEXTURE_2D, pass_depth());
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
}

// The world pass (see g_world_depth): over the part of the frame the world draws since the last pass covered (g_world_rect), a single-sample copy of the depth, then
// each pass that is on, in order. Leaves the state a draw expects: the target bound, the main program and vertex array, the full viewport, the scissor as it was.
void world_pass_apply() {
    if (!g_world_pending) {
        return;
    }
    flush_draws();   // the world draws queued are part of what the passes change
    leave_atmosphere();
    g_world_pending = false;
    if (!g_world_ready) {
        return;
    }
    const uint64_t timed_from = g_options.time_draws ? OT_SDL(SDL_GetPerformanceCounter)() : 0;
    const bool gpu_timed = g_options.time_draws && gpu_ao_start();
    const int32_t saved[4] = {g_scissor[0], g_scissor[1], g_scissor[2], g_scissor[3]};
    const int32_t half_width = (g_target_width + 1) / 2;
    const int32_t half_height = (g_target_height + 1) / 2;
    // the draws that follow may leave these on: the coverage would take the composite's alpha, a sampler object would replace the textures' own parameters
    if (g_coverage_state == 1) {
        g_coverage_state = 0;
        g_plain_coverage = 0;
        gl.glUniform1i(g_uniform_coverage, 0);
        gl.glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    if (g_sampler_bound) {
        gl.glBindSampler(0, 0);
        g_sampler_bound = false;
    }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDepthMask(GL_FALSE);
    if (g_pass_fbo == 0) {
        copy_depth();
    }
    gl.glBindVertexArray(g_present_array);
    gl.glActiveTexture(GL_TEXTURE0);
    const GLenum colour_only = GL_COLOR_ATTACHMENT0;
    const bool cut = g_pass_fbo == 0 && (g_mask_buffer != 0 || g_mask_texture != 0);
    if (cut) {   // the passes write the colour alone: the mask keeps the draws' lights until the glow has read it
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
        gl.glDrawBuffers(1, &colour_only);
    }
    if (g_ao_ready) {
        ao_pass(half_width, half_height);
    }
    if (g_haze_ready) {
        haze_pass();
    }
    if (g_glow_ready) {
        glow_pass();
    }
    if (g_shaft_ready) {
        shaft_pass();
    }
    if (g_lens_ready) {
        lens_pass();
    }
    if (g_debug_ready) {
        debug_pass();
    }
    if (g_pass_fbo != 0) {
        // the draws that follow write the depth and the colour the passes read: neither stays bound
        const GLenum read[3] = {GL_TEXTURE3, GL_TEXTURE1, GL_TEXTURE0};
        for (const GLenum unit : read) {
            gl.glActiveTexture(unit);
            gl.glBindTexture(GL_TEXTURE_2D, blank_texture());
        }
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    }
    if (cut) {
        const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
        gl.glDrawBuffers(2, both);
    }
    gl.glUseProgram(g_program);
    gl.glBindVertexArray(g_vertex_array);
    scissor_mode(saved[0], saved[1], saved[2], saved[3]);
    gl.glEnable(GL_SCISSOR_TEST);   // a pass turns it on only where it composites: outside a level all but the occlusion return first, and the 2D layer would not be clipped
    ++g_stats.ao_passes;
    g_world_after_pass = true;
    if (gpu_timed) {
        gpu_ao_end();
    }
    if (g_options.time_draws) {
        g_ao_ticks += OT_SDL(SDL_GetPerformanceCounter)() - timed_from;
        g_stats.ao_us = g_ao_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
    }
}

void names_fill() {
    if (g_name_count < kNamePool) {
        gl.glGenTextures(static_cast<GLsizei>(kNamePool - g_name_count), g_names + g_name_count);
        g_name_count = kNamePool;
    }
}

GLuint name_take() {
    g_name_made = true;
    if (++g_frame_creates == kHoldCreates) {
        show_held();
    }
    if (g_name_count == 0) {
        names_fill();   // a pool used up between calm frames: made now, as before
    }
    return g_names[--g_name_count];
}

// at each begin_frame: the pool filled again after a calm stretch
void names_between_frames() {
    g_frame_creates = 0;
    g_name_calm = g_name_made ? 0 : g_name_calm + 1;
    g_name_made = false;
    if (g_name_calm >= kNameCalmFrames && g_name_count < kNamePool / 2) {
        names_fill();
    }
}

void names_release() {
    if (g_name_count != 0) {
        gl.glDeleteTextures(static_cast<GLsizei>(g_name_count), g_names);
    }
    g_name_count = 0;
    g_name_calm = 0;
    g_name_made = false;
}

int OT_HAL_CALL video_init(const OtHalVideoMode *mode) {
    SDL_Window *window = ot_hal_sdl_window_get();
    if (window == 0) {
        set_error("no SDL window");
        return 0;
    }
    g_context = OT_SDL(SDL_GL_CreateContext)(window);
    if (g_context == 0) {
        set_error(OT_SDL(SDL_GetError)());
        return 0;
    }
    OT_SDL(SDL_GL_MakeCurrent)(window, g_context);
    if (!load_gl()) {
        return 0;
    }
    log_gpu();
    names_fill();
    memset(&g_stats, 0, sizeof(g_stats));   // before the first compile, which counts (the rest of the state is reset below, as before)
    g_shader_ticks = 0;
    start_driver_messages();
    GLuint vertex = compile(GL_VERTEX_SHADER, kVertexShader);
    g_glow_programs = g_options.glow != 0;   // E4: the draw programs get the light mask's output
    g_soft_programs = g_options.soft_particles != 0;   // E9: the plain program gets the soft fade
    const char *plain_source = g_glow_programs ? glow_variant(kFragmentShader, kGlowMaskPlain, g_glow_source, sizeof(g_glow_source)) : kFragmentShader;
    if (g_soft_programs) {
        plain_source = soft_variant(plain_source, g_soft_source, sizeof(g_soft_source));
    }
    GLuint fragment = compile(GL_FRAGMENT_SHADER, plain_source);
    if (vertex == 0 || fragment == 0) {
        return 0;
    }
    g_program = gl.glCreateProgram();
    gl.glAttachShader(g_program, vertex);
    gl.glAttachShader(g_program, fragment);
    gl.glLinkProgram(g_program);
    GLint linked = 0;
    gl.glGetProgramiv(g_program, GL_LINK_STATUS, &linked);
    gl.glDeleteShader(vertex);
    gl.glDeleteShader(fragment);
    if (!linked) {
        gl.glGetProgramInfoLog(g_program, sizeof(g_error), 0, g_error);
        return 0;
    }
    gl.glUseProgram(g_program);
    g_uniform_target = gl.glGetUniformLocation(g_program, "u_target");
    g_uniform_mode = gl.glGetUniformLocation(g_program, "u_mode");
    g_uniform_flat = gl.glGetUniformLocation(g_program, "u_flat");
    g_uniform_alpha_test = gl.glGetUniformLocation(g_program, "u_alpha_test");
    g_uniform_alpha_ref = gl.glGetUniformLocation(g_program, "u_alpha_ref");
    g_uniform_coverage = gl.glGetUniformLocation(g_program, "u_coverage");
    g_uniform_sharp = gl.glGetUniformLocation(g_program, "u_sharp");
    g_uniform_glow = g_glow_programs ? gl.glGetUniformLocation(g_program, "u_glow") : -1;
    if (g_glow_programs) {
        gl.glUniform4f(g_uniform_glow, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    g_uniform_soft = g_soft_programs ? gl.glGetUniformLocation(g_program, "u_soft") : -1;
    g_soft_current = 0.0f;
    if (g_soft_programs) {
        gl.glUniform1f(g_uniform_soft, 0.0f);
        gl.glUniform1i(gl.glGetUniformLocation(g_program, "u_soft_depth"), 1);
    }
    g_sharp_width = 0.0f;
    g_sharp_height = 0.0f;
    g_coverage_state = -1;
    g_plain_coverage = -1;
    g_atmo_current = false;   // a new plain program is current
    gl.glUniform1i(gl.glGetUniformLocation(g_program, "u_texture"), 0);

    gl.glGenVertexArrays(1, &g_vertex_array);
    gl.glBindVertexArray(g_vertex_array);
    gl.glGenBuffers(1, &g_vertex_buffer);
    gl.glBindBuffer(GL_ARRAY_BUFFER, g_vertex_buffer);
    gl.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(OtHalVertex), reinterpret_cast<void *>(0));
    gl.glVertexAttribPointer(1, GL_BGRA, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(OtHalVertex), reinterpret_cast<void *>(16));
    gl.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(OtHalVertex), reinterpret_cast<void *>(24));
    gl.glEnableVertexAttribArray(0);
    gl.glEnableVertexAttribArray(1);
    gl.glEnableVertexAttribArray(2);
    gl.glProvokingVertex(GL_FIRST_VERTEX_CONVENTION);
    stream_start();
    {
        const char *batch = getenv("OT_GL_BATCH");
        g_batching = (batch != 0 && strcmp(batch, "0") == 0) ? 0 : 1;
        if (g_batching == 0) {
            printf("video: draws not batched (OT_GL_BATCH=0)\n");
        }
        const char *first = getenv("OT_GL_DEPTH_FIRST");
        g_depth_first = (first != 0 && strcmp(first, "0") == 0) ? 0 : 1;
        if (g_depth_first == 0) {
            printf("video: no depth pre-pass (OT_GL_DEPTH_FIRST=0)\n");
        }
        const char *reach = getenv("OT_GL_REACH");
        g_reach = reach != 0 ? atoi(reach) : 64;
        const char *faces = getenv("OT_GL_FACES");
        g_face_test = (faces != 0 && strcmp(faces, "0") == 0) ? 0 : 1;
        const char *kinds = getenv("OT_GL_KINDS");
        g_atmo_kinds = (kinds != 0 && strcmp(kinds, "0") == 0) ? 0 : 1;
    }
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.glPixelStorei(GL_PACK_ALIGNMENT, 1);
    gl.glDepthFunc(GL_LEQUAL);
    gl.glEnable(GL_SCISSOR_TEST);
    memset(g_textures, 0, sizeof(g_textures));
    memset(g_palettes, 0, sizeof(g_palettes));
    {   // the counts so far are this init's own shaders and messages
        const uint32_t compiles = g_stats.shader_compiles, messages = g_stats.driver_messages, errors = g_stats.driver_errors, performance = g_stats.driver_performance;
        memset(&g_stats, 0, sizeof(g_stats));
        g_stats.shader_compiles = compiles;
        g_stats.driver_messages = messages;
        g_stats.driver_errors = errors;
        g_stats.driver_performance = performance;
    }
    g_pack_scanned = false; // the folder is read at the first upload that could use it
    g_pack_ticks = 0;
    g_pack_upload_frame = 0;
    g_pack_frame_uploads = 0;
    g_pack_burst_frame = 0;
    g_pack_burst_seen = false;
    g_mip_ticks = 0;
    g_swap_ticks = 0;
    g_present_ticks = 0;
    g_ao_ticks = 0;
    g_gpu_tried = false;   // a new context: the queries are made again at the first frame
    g_gpu_ready = false;
    g_gpu_open = false;
    g_gpu_slot = 0;
    g_samplers_made = false;
    g_sampler_bound = false;
    g_anisotropy_checked = false;
    g_anisotropy_limit = 1.0f;
    g_debug_tried = false;
    g_debug_program = 0;
    g_haze_tried = false;
    g_haze_program = 0;
    g_look_valid = false;
    g_ao_programs_tried = false;
    g_ao_program = 0;
    g_ao_blur_program = 0;
    g_ao_composite_program = 0;
    g_mode = *mode;
    // the sharp present's program and its empty vertex array (the triangle comes from gl_VertexID)
    {
        GLuint present_vertex = compile(GL_VERTEX_SHADER, kPresentVertexShader);
        GLuint present_fragment = compile(GL_FRAGMENT_SHADER, with_curve(kPresentFragmentShader).text);
        if (present_vertex != 0 && present_fragment != 0) {
            g_present_program = gl.glCreateProgram();
            gl.glAttachShader(g_present_program, present_vertex);
            gl.glAttachShader(g_present_program, present_fragment);
            gl.glLinkProgram(g_present_program);
            GLint present_linked = 0;
            gl.glGetProgramiv(g_present_program, GL_LINK_STATUS, &present_linked);
            if (!present_linked) {
                gl.glDeleteProgram(g_present_program);
                g_present_program = 0;
            } else {
                gl.glUseProgram(g_present_program);
                gl.glUniform1i(gl.glGetUniformLocation(g_present_program, "u_image"), 0);
                g_present_source = gl.glGetUniformLocation(g_present_program, "u_source");
                g_present_scale = gl.glGetUniformLocation(g_present_program, "u_scale");
                gl.glUseProgram(g_program);
                gl.glGenVertexArrays(1, &g_present_array);
            }
        }
        // the downsample's program, from the same vertex shader
        GLuint downsample_fragment = present_vertex != 0 ? compile(GL_FRAGMENT_SHADER, with_curve(kDownsampleFragmentShader).text) : 0;
        if (downsample_fragment != 0) {
            g_downsample_program = gl.glCreateProgram();
            gl.glAttachShader(g_downsample_program, present_vertex);
            gl.glAttachShader(g_downsample_program, downsample_fragment);
            gl.glLinkProgram(g_downsample_program);
            GLint downsample_linked = 0;
            gl.glGetProgramiv(g_downsample_program, GL_LINK_STATUS, &downsample_linked);
            if (!downsample_linked) {
                gl.glDeleteProgram(g_downsample_program);
                g_downsample_program = 0;
            } else {
                gl.glUseProgram(g_downsample_program);
                gl.glUniform1i(gl.glGetUniformLocation(g_downsample_program, "u_image"), 0);
                g_downsample_source = gl.glGetUniformLocation(g_downsample_program, "u_source");
                g_downsample_ratio = gl.glGetUniformLocation(g_downsample_program, "u_ratio");
                g_downsample_taps = gl.glGetUniformLocation(g_downsample_program, "u_taps");
                gl.glUseProgram(g_program);
                if (g_present_array == 0) {
                    gl.glGenVertexArrays(1, &g_present_array);
                }
            }
            gl.glDeleteShader(downsample_fragment);
        }
        if (present_vertex != 0) {
            gl.glDeleteShader(present_vertex);
        }
        if (present_fragment != 0) {
            gl.glDeleteShader(present_fragment);
        }
    }
    if (!create_wanted_target()) {
        return 0;
    }
    scissor_mode(0, 0, mode->width, mode->height);
    gl.glUniform4f(g_uniform_target, static_cast<float>(mode->width), static_cast<float>(mode->height), 0.0f, 0.0f);
    return 1;
}

void OT_HAL_CALL video_shutdown(void) {
    if (g_context == 0) {
        return;
    }
    memset(g_run_slots, 0, sizeof(g_run_slots));
    g_run_count = 0;   // nothing is shown after this
    g_held_window = 0;
    g_queued = 0;
    stop_driver_messages();   // the callback is not called on a context that is gone
    OT_SDL(SDL_free)(g_runs);
    OT_SDL(SDL_free)(g_queue);
    OT_SDL(SDL_free)(g_covers);
    OT_SDL(SDL_free)(g_briefs);
    OT_SDL(SDL_free)(g_pieces);
    OT_SDL(SDL_free)(g_faces);
    OT_SDL(SDL_free)(g_ordered);
    g_runs = 0;
    g_queue = 0;
    g_covers = 0;
    g_briefs = 0;
    g_pieces = 0;
    g_faces = 0;
    g_face_room = 0;
    g_face_count = 0;
    g_ordered = 0;
    g_run_room = 0;
    g_queue_room = 0;
    g_cover_room = 0;
    g_brief_room = 0;
    g_piece_room = 0;
    g_piece_count = 0;
    g_ordered_room = 0;
    g_moved = false;
    leave_atmosphere();
    names_release();
    for (uint32_t index = 1; index < kMaxTextures; ++index) {
        if (g_textures[index].name != 0) {
            gl.glDeleteTextures(1, &g_textures[index].name);
        }
        if (g_textures[index].indices != 0) {
            OT_SDL(SDL_free)(g_textures[index].indices);
        }
    }
    pack_worker_stop();
    OT_SDL(SDL_free)(g_pack_keys);
    g_pack_keys = 0;
    g_pack_count = 0;
    release_samplers();
    release_target();
    GLuint *const ao_programs[5] = {&g_ao_program, &g_ao_blur_program, &g_ao_composite_program, &g_debug_program, &g_haze_program};
    for (GLuint *program : ao_programs) {
        if (*program != 0) {
            gl.glDeleteProgram(*program);
            *program = 0;
        }
    }
    stream_forget_fences();
    g_stream = false;
    g_stream_at = 0;
    gl.glDeleteBuffers(1, &g_vertex_buffer);
    gl.glDeleteVertexArrays(1, &g_vertex_array);
    gl.glDeleteProgram(g_program);
    if (g_cover_texture != 0) {
        gl.glDeleteTextures(1, &g_cover_texture);
        g_cover_texture = 0;
        g_cover_level = -1;
    }
    if (g_lamp_data_texture != 0) {
        gl.glDeleteTextures(1, &g_lamp_data_texture);
        gl.glDeleteTextures(1, &g_lamp_grid_texture);
        g_lamp_data_texture = g_lamp_grid_texture = 0;
        g_lamp_grid_dirty = true;
    }
    if (g_blank_texture != 0) {
        gl.glDeleteTextures(1, &g_blank_texture);
        g_blank_texture = 0;
    }
    if (g_atmo_built) {
        for (AtmoProgram &program : g_atmo_programs) {
            gl.glDeleteProgram(program.name);   // 0 (a kind not built) is ignored
            program.name = 0;
        }
        g_atmo_built = false;
    }
    if (g_depth_program != 0) {
        gl.glDeleteProgram(g_depth_program);
        g_depth_program = 0;
    }
    g_depth_tried = false;
    g_atmo_tried = false;
    g_atmo_look_valid = false;
    if (g_present_program != 0) {
        gl.glDeleteProgram(g_present_program);
        g_present_program = 0;
    }
    if (g_downsample_program != 0) {
        gl.glDeleteProgram(g_downsample_program);
        g_downsample_program = 0;
    }
    if (g_overlay_texture != 0) {
        gl.glDeleteTextures(1, &g_overlay_texture);
        g_overlay_texture = 0;
    }
    g_overlay_serial = 0;
    g_overlay_tried = false;
    GLuint *const extra_programs[4] = {&g_crt_program, &g_plain_program, &g_dither_program, &g_overlay_program};
    for (GLuint *program : extra_programs) {
        if (*program != 0) {
            gl.glDeleteProgram(*program);
            *program = 0;
        }
    }
    g_crt_tried = false;
    g_plain_tried = false;
    g_dither_tried = false;
    if (g_present_array != 0) {
        gl.glDeleteVertexArrays(1, &g_present_array);
        g_present_array = 0;
    }
    OT_SDL(SDL_GL_DestroyContext)(g_context);
    g_context = 0;
    if (g_line_quads != 0) {
        OT_SDL(SDL_free)(g_line_quads);
        g_line_quads = 0;
        g_line_capacity = 0;
    }
    if (g_read_back != 0) {
        OT_SDL(SDL_free)(g_read_back);
        g_read_back = 0;
    }
    if (g_shown_pixels != 0) {
        OT_SDL(SDL_free)(g_shown_pixels);
        g_shown_pixels = 0;
        g_shown_capacity = 0;
    }
}

int OT_HAL_CALL video_set_mode(const OtHalVideoMode *mode) {
    flush_draws();
    leave_atmosphere();   // the plain program's uniform below
    g_mode = *mode;
    if (!create_wanted_target()) {
        return 0;
    }
    scissor_mode(0, 0, mode->width, mode->height);
    gl.glUniform4f(g_uniform_target, static_cast<float>(mode->width), static_cast<float>(mode->height), 0.0f, 0.0f);
    return 1;
}

uint32_t OT_HAL_CALL video_enumerate_modes(OtHalVideoMode *modes, uint32_t capacity) {
    // The offscreen target takes any size; report the retail defaults.
    static const int32_t kSizes[][2] = {{512, 384}, {640, 480}, {800, 600}, {1024, 768}, {1280, 960}};
    const uint32_t count = sizeof(kSizes) / sizeof(kSizes[0]);
    for (uint32_t index = 0; index < count && index < capacity; ++index) {
        modes[index].width = kSizes[index][0];
        modes[index].height = kSizes[index][1];
        modes[index].bits_per_pixel = 32;
        modes[index].fullscreen = 0;
        modes[index].vsync = 1;
    }
    return count;
}

// ---- Texture pack (g_options.texture_pack). Everything below is skipped while g_pack_dir is empty. ----

int compare_keys(const void *a, const void *b) {
    const PackKey &left = *static_cast<const PackKey *>(a);
    const PackKey &right = *static_cast<const PackKey *>(b);
    return left.key < right.key ? -1 : left.key > right.key ? 1 : left.dir < right.dir ? -1 : left.dir > right.dir ? 1 : 0;
}

int compare_key_only(const void *a, const void *b) {
    const uint64_t left = *static_cast<const uint64_t *>(a);
    const uint64_t right = static_cast<const PackKey *>(b)->key;
    return left < right ? -1 : left > right ? 1 : 0;
}

// The `index`-th folder of g_pack_dir (folders are joined by '|'): its start and length. False past the last one.
bool pack_folder(uint32_t index, const char *&start, size_t &length) {
    const char *at = g_pack_dir;
    for (;;) {
        const char *end = strchr(at, '|');
        const size_t size = end != 0 ? static_cast<size_t>(end - at) : strlen(at);
        if (index == 0) {
            start = at;
            length = size;
            return size != 0;
        }
        if (end == 0) {
            return false;
        }
        at = end + 1;
        --index;
    }
}

// The file of a key in the `dir`-th folder. False when there is no such folder or its name is too long.
bool pack_path(uint32_t dir, uint64_t key, char (&path)[1100]) {
    const char *start = 0;
    size_t length = 0;
    if (!pack_folder(dir, start, length) || length >= 1024) {
        return false;
    }
    memcpy(path, start, length);
    if (length > 0 && path[length - 1] != '\\' && path[length - 1] != '/') {
        path[length++] = '/';
    }
    for (int index = 15; index >= 0; --index) {
        path[length++] = "0123456789abcdef"[(key >> (4 * index)) & 0xfu];
    }
    memcpy(path + length, ".png", 5);
    return true;
}

// "<16 lower-case hex digits>.png" -> the key
bool pack_file_key(const char *name, uint64_t &key) {
    uint64_t value = 0;
    int digits = 0;
    for (; digits < 16; ++digits) {
        const char c = name[digits];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0) {
            return false;
        }
        value = (value << 4) | static_cast<uint64_t>(digit);
    }
    if (strcmp(name + 16, ".png") != 0) {
        return false;
    }
    key = value;
    return true;
}

// The names in the folders, once. A folder that cannot be read is an empty one. A key in several folders is kept for the first.
void pack_scan() {
    g_pack_scanned = true;
    OT_SDL(SDL_free)(g_pack_keys);
    g_pack_keys = 0;
    g_pack_count = 0;
    g_stats.pack_files = 0;
    uint32_t capacity = 0;
    for (uint32_t folder = 0; folder < 6; ++folder) {
        const char *start = 0;
        size_t length = 0;
        if (!pack_folder(folder, start, length) || length >= 1024) {
            continue;
        }
        char path[1024];
        memcpy(path, start, length);
        path[length] = '\0';
        int count = 0;
        char **names = OT_SDL(SDL_GlobDirectory)(path, 0, 0, &count);
        if (names == 0 || count <= 0) {
            OT_SDL(SDL_free)(names);
            continue;
        }
        PackKey *grown = static_cast<PackKey *>(OT_SDL(SDL_malloc)(sizeof(PackKey) * (capacity + static_cast<uint32_t>(count))));
        if (grown == 0) {
            OT_SDL(SDL_free)(names);
            continue;
        }
        if (g_pack_keys != 0) {
            memcpy(grown, g_pack_keys, sizeof(PackKey) * g_pack_count);
            OT_SDL(SDL_free)(g_pack_keys);
        }
        g_pack_keys = grown;
        capacity += static_cast<uint32_t>(count);
        for (int index = 0; index < count; ++index) {
            uint64_t key = 0;
            if (names[index] != 0 && pack_file_key(names[index], key)) {
                g_pack_keys[g_pack_count].key = key;
                g_pack_keys[g_pack_count].dir = folder;
                ++g_pack_count;
            }
        }
        OT_SDL(SDL_free)(names);
    }
    if (g_pack_count > 0) {
        qsort(g_pack_keys, g_pack_count, sizeof(PackKey), compare_keys);
        uint32_t kept = 0; // sorted by key then folder: the first of a run is the folder that wins
        for (uint32_t index = 0; index < g_pack_count; ++index) {
            if (kept == 0 || g_pack_keys[kept - 1].key != g_pack_keys[index].key) {
                g_pack_keys[kept++] = g_pack_keys[index];
            }
            g_pack_keys[kept - 1].last = g_pack_keys[index].dir;
        }
        g_pack_count = kept;
    }
    g_stats.pack_files = g_pack_count;
}

// Whether the texels of a texture the game uploads are a cut-out (some clear, some set, nothing between), the way is_cutout reads it from the GL texture
uint8_t original_cutout(uint32_t format, const void *pixels, int32_t width, int32_t height) {
    const uint32_t texels = static_cast<uint32_t>(width) * static_cast<uint32_t>(height);
    const uint8_t *bytes = static_cast<const uint8_t *>(pixels);
    uint32_t clear = 0;
    uint32_t solid = 0;
    for (uint32_t index = 0; index < texels; ++index) {
        switch (format) {
        case OT_HAL_PIXEL_ARGB1555: {
            const bool set = (bytes[2 * index + 1] & 0x80u) != 0;
            clear += set ? 0u : 1u;
            solid += set ? 1u : 0u;
            break;
        }
        case OT_HAL_PIXEL_ARGB4444: {
            const uint32_t alpha = bytes[2 * index + 1] >> 4;
            clear += alpha == 0 ? 1u : 0u;
            solid += alpha == 15 ? 1u : 0u;
            break;
        }
        case OT_HAL_PIXEL_ARGB8888: {
            const uint32_t alpha = bytes[4 * index + 3];
            clear += alpha == 0 ? 1u : 0u;
            solid += alpha == 255 ? 1u : 0u;
            break;
        }
        default: // RGB565 has no alpha
            solid += 1u;
            break;
        }
    }
    return (clear != 0 && solid != 0 && clear + solid == texels) ? 1 : 2;
}

// Whether every texel of an upload has the full alpha (Texture::solid)
bool all_opaque(uint32_t format, const void *pixels, int32_t width, int32_t height, int32_t pitch) {
    const uint8_t *row = static_cast<const uint8_t *>(pixels);
    for (int32_t y = 0; y < height; ++y, row += pitch) {
        for (int32_t x = 0; x < width; ++x) {
            if ((format == OT_HAL_PIXEL_ARGB1555 && !(row[2 * x + 1] & 0x80u)) || (format == OT_HAL_PIXEL_ARGB4444 && (row[2 * x + 1] >> 4) != 15) ||
                (format == OT_HAL_PIXEL_ARGB8888 && row[4 * x + 3] != 255)) {
                return false;
            }
        }
    }
    return true;
}

uint64_t pack_gpu_bytes(int32_t width, int32_t height) {
    const uint64_t level0 = static_cast<uint64_t>(width) * static_cast<uint64_t>(height) * 4u;
    return g_options.anisotropy > 0 ? level0 + level0 / 3u : level0;
}

// A texture that was drawn from the pack goes back to its own size (before it takes other texels, or is destroyed)
void pack_release(Texture &texture, bool respecify) {
    if (!texture.replaced) {
        return;
    }
    g_stats.pack_bytes -= pack_gpu_bytes(texture.real_width, texture.real_height);
    --g_stats.pack_live;
    texture.replaced = 0;
    texture.real_width = texture.width;
    texture.real_height = texture.height;
    if (respecify) {
        gl.glBindTexture(GL_TEXTURE_2D, texture.name);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texture.width, texture.height, 0, GL_BGRA, GL_UNSIGNED_BYTE, 0);
        texture.mips_dirty = 1;
        texture.cutout = 0;
        texture.solid = 0;   // the texels that follow set it
    }
}

// The picture of a pack file as ARGB8888, or 0. Touches no GL and no state of ours: the worker thread runs it too.
SDL_Surface *pack_decode(const char *path) {
    SDL_Surface *loaded = OT_SDL(SDL_LoadPNG)(path);
    SDL_Surface *picture = loaded != 0 ? OT_SDL(SDL_ConvertSurface)(loaded, SDL_PIXELFORMAT_ARGB8888) : 0;
    OT_SDL(SDL_DestroySurface)(loaded);
    return picture;
}

// A picture that is see-through by its own alpha (glass, a light beam, a shadow of THPS1's Dreamcast textures: core/psx6_convert.cpp), although the game's 1-bit copy of it looks like a
// cut-out: an eighth or more of its texels are neither clear nor solid. Drawn as a cut-out its alpha would be sharpened away. Only a picture of the texture's own size is asked: an
// upscaled cut-out has soft edges too, so for an upscaled picture pack_prepare asks the unscaled one, in the last of the folders.
bool see_through(int32_t width, int32_t height, const SDL_Surface *picture) {
    if (picture->w != width || picture->h != height) {
        return false;
    }
    uint32_t between = 0;
    for (int32_t y = 0; y < picture->h; ++y) {
        const uint32_t *row = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(picture->pixels) + static_cast<size_t>(y) * static_cast<size_t>(picture->pitch));
        for (int32_t x = 0; x < picture->w; ++x) {
            const uint32_t alpha = row[x] >> 24;
            between += alpha > 8 && alpha < 247 ? 1u : 0u;
        }
    }
    return between * 8 >= static_cast<uint32_t>(picture->w) * static_cast<uint32_t>(picture->h);
}

// A picture on its way to a texture: what the upload settled (width, height, cutout, mips, variant), then what the decoding made of it
struct PackPicture {
    int32_t width;        // the texture's own size
    int32_t height;
    uint8_t cutout;       // of the game's texels (original_cutout); 2 once the picture turns out see-through
    uint8_t mips;         // a mip chain is wanted
    uint8_t solid;        // the picture's every texel has alpha 255
    int variant;          // recolour it: pack_recolour's variant + 1 (on the game's thread only)
    SDL_Surface *picture; // 0: no such file, or not the texture's shape
    uint32_t *chain;      // cutout_chain's answer: 0 leaves the chain to the driver
};

uint32_t pack_picture_bytes(const PackPicture &made) { return made.picture != 0 ? static_cast<uint32_t>(made.picture->pitch) * static_cast<uint32_t>(made.picture->h) : 0u; }

void pack_drop(PackPicture &made) {
    OT_SDL(SDL_DestroySurface)(made.picture);
    OT_SDL(SDL_free)(made.chain);
    made.picture = 0;
    made.chain = 0;
}

// Everything about a picture that needs no GL: decode it, check its shape, look at its alpha, make a cut-out's mip chain. `unscaled`: the file to ask whether it is see-through
// (see_through), or "". The workers run it.
void pack_prepare(PackPicture &made, const char *path, const char *unscaled) {
    made.picture = pack_decode(path);
    made.chain = 0;
    SDL_Surface *picture = made.picture;
    // the same shape, never smaller, not past the cap: anything else is a file made for another texture
    if (picture == 0 || picture->pixels == 0 || picture->w < made.width || picture->h < made.height || picture->w > kPackMaxSide || picture->h > kPackMaxSide ||
        static_cast<int64_t>(picture->w) * made.height != static_cast<int64_t>(picture->h) * made.width || picture->pitch < picture->w * 4) {
        pack_drop(made);
        return;
    }
    if (made.variant > 0) {
        for (int row = 0; row < picture->h; ++row) {
            g_options.pack_recolour(made.variant - 1, reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(picture->pixels) + static_cast<size_t>(row) * picture->pitch), static_cast<size_t>(picture->w));
        }
    }
    if (made.cutout == 1 && unscaled[0] != '\0') {
        SDL_Surface *own = pack_decode(unscaled);
        if (own != 0 && own->pixels != 0 && see_through(made.width, made.height, own)) {
            made.cutout = 2;
        }
        OT_SDL(SDL_DestroySurface)(own);
    }
    if (made.cutout == 1 && see_through(made.width, made.height, picture)) {
        made.cutout = 2;
    }
    made.solid = all_opaque(OT_HAL_PIXEL_ARGB8888, picture->pixels, picture->w, picture->h, picture->pitch) ? 1 : 0;
    if (made.mips && picture->pitch == picture->w * 4) {
        made.chain = cutout_chain(static_cast<const uint32_t *>(picture->pixels), picture->w, picture->h, made.cutout == 1);
    }
}

// Make the texture's level 0 the picture, and its mip chain. Takes what pack_prepare made: false when there was no picture for it.
bool pack_apply(Texture &texture, PackPicture &made) {
    SDL_Surface *picture = made.picture;
    if (picture == 0) {
        ++g_stats.pack_rejected;
        return false;
    }
    pack_release(texture, false);
    gl.glBindTexture(GL_TEXTURE_2D, texture.name);
    gl.glPixelStorei(GL_UNPACK_ROW_LENGTH, picture->pitch / 4);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, picture->w, picture->h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, picture->pixels);
    gl.glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    texture.real_width = picture->w;
    texture.real_height = picture->h;
    texture.replaced = 1;
    texture.cutout = made.cutout;
    texture.solid = made.solid;
    texture.mips_dirty = 1;
    if (made.mips && picture->pitch == picture->w * 4) {
        // the chain now, from the picture in hand: made at the texture's first world draw it read the texture back (the driver's thread must have caught up for that),
        // 130 times in the frame a level loads in, and the work behind it came due in the frame after (80-120 ms of nothing)
        const uint64_t start = OT_SDL(SDL_GetPerformanceCounter)();
        finish_mips(made.chain, picture->w, picture->h);
        made.chain = 0;
        texture.mips_dirty = 0;
        ++g_stats.mip_builds;
        g_mip_ticks += OT_SDL(SDL_GetPerformanceCounter)() - start;
        g_stats.mip_us = g_mip_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
    }
    ++g_stats.pack_hits;
    ++g_stats.pack_live;
    g_stats.pack_bytes += pack_gpu_bytes(picture->w, picture->h);
    pack_drop(made);
    return true;
}

// ---- Pictures decoded off the game's thread ----
// Decoding a picture takes 5-40 ms, and a level uploads 150 to 190 of them in the frame it loads in. An upload whose picture is in the pack sends the game's own texels up at
// once and its picture to a few worker threads. In a load's burst of uploads the texture's first draw waits for its picture (pack_settle; the game's thread decodes it itself when
// no worker has begun it), so nothing is drawn with the game's small texels; a picture no draw has asked for comes with the next frames (pack_take). Once the burst is over nothing
// waits: the next frames take the finished ones (at most two a frame) and make them level 0. A texture uploaded or destroyed in between is not touched (the job's `serial` is no
// longer its own).
const uint32_t kPackBurst = 8;          // uploads of pack textures in one frame that make it a load's
const uint32_t kPackSettle = 60;        // frames after the last burst before pictures are no longer waited for
const int kPackTakenPerFrame = 2;
const uint32_t kPackReadyBytes = 128u << 20;   // decoded pictures waiting to go up: past this the workers rest

// A fixed table of jobs, one lock, a semaphore that wakes the workers (plain Win32 or POSIX threads: this file builds with no C++ library)
enum { kPackJobs = 512, kPackThreads = 6 };
enum { kJobFree = 0, kJobQueued = 1, kJobDecoding = 2, kJobDone = 3 };

struct PackJob {
    int state;
    uint32_t order;      // FIFO: the lowest queued is decoded first, the lowest finished is taken first
    uint32_t handle;
    uint32_t serial;
    PackPicture made;
    char path[1100];
    char unscaled[1100];
};

struct PackWorker {
    bool started;
    bool stop;
    uint32_t next_order;
    uint32_t ready_bytes; // of the finished pictures in the table
    PackJob jobs[kPackJobs];
#ifdef _WIN32
    CRITICAL_SECTION lock;
    HANDLE queued;       // a semaphore: a count wakes a worker, which then takes jobs until there are none (a count too many is harmless)
    HANDLE finished;     // an event: a worker has finished a job
    HANDLE threads[kPackThreads];
#else
    pthread_mutex_t lock;
    sem_t queued;
    sem_t finished;
    pthread_t threads[kPackThreads];
#endif
    int thread_count;
};

PackWorker g_pack_worker;

int pack_worker_loop();

// The operating system's half: the lock, the wake-ups, the threads
#ifdef _WIN32
void pack_lock() { EnterCriticalSection(&g_pack_worker.lock); }
void pack_unlock() { LeaveCriticalSection(&g_pack_worker.lock); }
void pack_wake(int count) { ReleaseSemaphore(g_pack_worker.queued, count, 0); }
void pack_wait_queued() { WaitForSingleObject(g_pack_worker.queued, INFINITE); }
void pack_tell_finished() { SetEvent(g_pack_worker.finished); }
void pack_wait_finished() { WaitForSingleObject(g_pack_worker.finished, 10); }
DWORD WINAPI pack_worker_main(LPVOID) {
    pack_worker_loop();
    return 0;
}

// Waits for the threads (told to stop) and lets go of what they used
void pack_threads_end() {
    for (int index = 0; index < g_pack_worker.thread_count; ++index) {
        WaitForSingleObject(g_pack_worker.threads[index], INFINITE);
        CloseHandle(g_pack_worker.threads[index]);
    }
    CloseHandle(g_pack_worker.queued);
    CloseHandle(g_pack_worker.finished);
    DeleteCriticalSection(&g_pack_worker.lock);
}

// One thread fewer than the CPU threads the program may use (the game's own thread decodes too while it waits), 1 to kPackThreads
int pack_thread_count() {
#ifdef _WIN64
    typedef DWORD_PTR AffinityMask;
#else
    typedef DWORD AffinityMask;   // the VC6 SDK has no DWORD_PTR
#endif
    AffinityMask ours = 0;
    AffinityMask all = 0;
    int count = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &ours, &all)) {
        for (; ours != 0; ours &= ours - 1) {
            ++count;
        }
    }
    --count;
    return count < 1 ? 1 : count > kPackThreads ? static_cast<int>(kPackThreads) : count;
}

bool pack_threads_start() {
    g_pack_worker.queued = CreateSemaphoreA(0, 0, 0x7fffffff, 0);
    g_pack_worker.finished = CreateEventA(0, FALSE, FALSE, 0);
    if (g_pack_worker.queued != 0 && g_pack_worker.finished != 0) {
        InitializeCriticalSection(&g_pack_worker.lock);
        const int wanted = pack_thread_count();
        while (g_pack_worker.thread_count < wanted) {
            const HANDLE thread = CreateThread(0, 0, pack_worker_main, 0, 0, 0);
            if (thread == 0) {
                break;
            }
            SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);   // what is left of a load's pictures must not take time from the level's first frames
            g_pack_worker.threads[g_pack_worker.thread_count++] = thread;
        }
        if (g_pack_worker.thread_count > 0) {
            return true;
        }
        DeleteCriticalSection(&g_pack_worker.lock);
    }
    if (g_pack_worker.queued != 0) {
        CloseHandle(g_pack_worker.queued);
    }
    if (g_pack_worker.finished != 0) {
        CloseHandle(g_pack_worker.finished);
    }
    return false;
}
#else
void pack_lock() { pthread_mutex_lock(&g_pack_worker.lock); }
void pack_unlock() { pthread_mutex_unlock(&g_pack_worker.lock); }
void pack_wake(int count) {
    for (; count > 0; --count) {
        sem_post(&g_pack_worker.queued);
    }
}
void pack_wait_queued() {
    while (sem_wait(&g_pack_worker.queued) != 0) {   // a signal: again
    }
}
void pack_tell_finished() {
    int waiting = 0;
    if (sem_getvalue(&g_pack_worker.finished, &waiting) == 0 && waiting <= 0) {   // as an event: told once is enough
        sem_post(&g_pack_worker.finished);
    }
}
void pack_wait_finished() {
    timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_nsec += 10000000;
    if (until.tv_nsec >= 1000000000) {
        until.tv_nsec -= 1000000000;
        ++until.tv_sec;
    }
    sem_timedwait(&g_pack_worker.finished, &until);
}

void *pack_worker_main(void *) {
    setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 5);   // Linux: of this thread alone; what is left of a load's pictures must not take time from play
    pack_worker_loop();
    return 0;
}

void pack_threads_end() {
    for (int index = 0; index < g_pack_worker.thread_count; ++index) {
        pthread_join(g_pack_worker.threads[index], 0);
    }
    sem_destroy(&g_pack_worker.queued);
    sem_destroy(&g_pack_worker.finished);
    pthread_mutex_destroy(&g_pack_worker.lock);
}

int pack_thread_count() {
    cpu_set_t ours;
    CPU_ZERO(&ours);
    const int count = sched_getaffinity(0, sizeof(ours), &ours) == 0 ? CPU_COUNT(&ours) - 1 : 1;
    return count < 1 ? 1 : count > kPackThreads ? static_cast<int>(kPackThreads) : count;
}

bool pack_threads_start() {
    if (sem_init(&g_pack_worker.queued, 0, 0) != 0) {
        return false;
    }
    if (sem_init(&g_pack_worker.finished, 0, 0) != 0 || pthread_mutex_init(&g_pack_worker.lock, 0) != 0) {
        sem_destroy(&g_pack_worker.queued);
        return false;
    }
    // the game's signals (the hang report's) are for its own thread
    sigset_t all, before;
    sigfillset(&all);
    const int crashes[5] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};   // these belong to the thread that made them: blocked, a crash here would leave no report
    for (const int number : crashes) {
        sigdelset(&all, number);
    }
    pthread_sigmask(SIG_SETMASK, &all, &before);
    const int wanted = pack_thread_count();
    while (g_pack_worker.thread_count < wanted && pthread_create(&g_pack_worker.threads[g_pack_worker.thread_count], 0, pack_worker_main, 0) == 0) {
        ++g_pack_worker.thread_count;
    }
    pthread_sigmask(SIG_SETMASK, &before, 0);
    if (g_pack_worker.thread_count > 0) {
        return true;
    }
    pack_threads_end();
    return false;
}
#endif

// The job in `wanted` state with the lowest order, or -1. The lock is held.
int pack_pick(int wanted) {
    int best = -1;
    for (int index = 0; index < kPackJobs; ++index) {
        const PackJob &job = g_pack_worker.jobs[index];
        if (job.state == wanted && (best < 0 || static_cast<int32_t>(job.order - g_pack_worker.jobs[best].order) < 0)) {
            best = index;
        }
    }
    return best;
}

// Decode a job that is this thread's (kJobDecoding: nobody else touches it until it is done)
void pack_run(PackJob &job) {
    pack_prepare(job.made, job.path, job.unscaled);
    pack_lock();
    g_pack_worker.ready_bytes += pack_picture_bytes(job.made);
    job.state = kJobDone;
    pack_unlock();
}

// A worker thread's life: 0 when it is told to stop
int pack_worker_loop() {
    for (;;) {
        pack_wait_queued();
        for (;;) {
            pack_lock();
            const bool stop = g_pack_worker.stop;
            const int index = stop || g_pack_worker.ready_bytes > kPackReadyBytes ? -1 : pack_pick(kJobQueued);
            if (index >= 0) {
                g_pack_worker.jobs[index].state = kJobDecoding;
            }
            pack_unlock();
            if (stop) {
                return 0;
            }
            if (index < 0) {
                break;
            }
            pack_run(g_pack_worker.jobs[index]);
            pack_tell_finished();
        }
    }
}

// Joins the decoding threads and drops what they had not delivered.
void pack_worker_stop() {
    if (!g_pack_worker.started) {
        return;
    }
    pack_lock();
    g_pack_worker.stop = true;
    pack_unlock();
    pack_wake(g_pack_worker.thread_count);
    pack_threads_end();
    for (int index = 0; index < kPackJobs; ++index) {
        pack_drop(g_pack_worker.jobs[index].made);
    }
    memset(&g_pack_worker, 0, sizeof(g_pack_worker));
}

bool pack_worker_start() {
    if (g_pack_worker.started) {
        return true;
    }
    memset(&g_pack_worker, 0, sizeof(g_pack_worker));
    g_pack_worker.started = pack_threads_start();
    if (!g_pack_worker.started) {
        memset(&g_pack_worker, 0, sizeof(g_pack_worker));
    }
    return g_pack_worker.started;
}

// Hand a picture to the workers; `waited`: the texture's first draw waits for it. False when the table is full (the upload then decodes at once).
bool pack_queue(uint32_t handle, Texture &texture, const PackPicture &wanted, const char *path, const char *unscaled, bool waited) {
    if (!pack_worker_start()) {
        return false;
    }
    pack_lock();
    int slot = -1;
    for (int index = 0; index < kPackJobs && slot < 0; ++index) {
        slot = g_pack_worker.jobs[index].state == kJobFree ? index : -1;
    }
    if (slot >= 0) {
        PackJob &job = g_pack_worker.jobs[slot];
        job.order = g_pack_worker.next_order++;
        job.handle = handle;
        job.serial = texture.serial;
        job.made = wanted;
        strcpy(job.path, path);
        strcpy(job.unscaled, unscaled);
        job.state = kJobQueued;
    }
    pack_unlock();
    if (slot < 0) {
        return false;
    }
    texture.pending = waited ? static_cast<uint32_t>(slot) + 1 : 0;
    texture.pending_plain = wanted.cutout == 1 ? 0 : 1;
    pack_wake(1);
    return true;
}

// The texture's texels change or it goes: a picture not begun yet is not decoded for nothing (one that is begun is dropped by its serial)
void pack_forget(Texture &texture) {
    if (texture.pending != 0 && g_pack_worker.started) {
        PackJob &job = g_pack_worker.jobs[texture.pending - 1];
        pack_lock();
        if (job.state == kJobQueued && job.serial == texture.serial) {
            job.state = kJobFree;
        }
        pack_unlock();
    }
    texture.pending = 0;
}

// Take the finished picture that has waited longest (or that of `slot`) to its texture. False when there is none.
bool pack_deliver(int slot) {
    pack_lock();
    const int index = slot >= 0 ? slot : pack_pick(kJobDone);
    if (index < 0) {
        pack_unlock();
        return false;
    }
    PackJob &job = g_pack_worker.jobs[index];
    PackPicture made = job.made;
    const uint32_t handle = job.handle;
    const uint32_t serial = job.serial;
    g_pack_worker.ready_bytes -= pack_picture_bytes(made);
    job.made.picture = 0;
    job.made.chain = 0;
    job.state = kJobFree;
    pack_unlock();
    pack_wake(1);   // a worker that rested (kPackReadyBytes) may go on
    Texture &texture = g_textures[handle];
    if (texture.name != 0 && texture.serial == serial) {
        texture.pending = 0;
        if (pack_apply(texture, made)) {
            texture.logged = 0;   // texture_pack_log: its draws so far were logged "missed" (the game's texels until now); the next one is logged "replaced"
        }
    } else {
        pack_drop(made);
    }
    return true;
}

// A draw wants a texture whose picture is still a job: have it now.
void pack_settle(uint32_t handle, Texture &texture) {
    const int slot = static_cast<int>(texture.pending) - 1;
    texture.pending = 0;
    if (!g_pack_worker.started) {
        return;
    }
    gl.glActiveTexture(GL_TEXTURE0);   // the queued draws need no flush: they want the picture too, and a flush binds everything anew
    const uint64_t start = OT_SDL(SDL_GetPerformanceCounter)();
    PackJob &job = g_pack_worker.jobs[slot];
    for (;;) {
        pack_lock();
        const bool ours = job.state != kJobFree && job.handle == handle && job.serial == texture.serial;
        const int state = job.state;
        const bool full = g_pack_worker.ready_bytes > kPackReadyBytes / 2;
        if (ours && state == kJobQueued) {
            job.state = kJobDecoding;
        }
        pack_unlock();
        if (!ours) {
            break;
        }
        if (state == kJobDone) {
            pack_deliver(slot);
            break;
        }
        if (state == kJobQueued) {
            pack_run(job);
        } else if (!full || !pack_deliver(-1)) {   // the workers are nearly at their limit: make room instead of only waiting
            pack_wait_finished();
        }
    }
    g_pack_ticks += OT_SDL(SDL_GetPerformanceCounter)() - start;
    g_stats.pack_us = g_pack_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
}

// Between frames: take the finished pictures (the queued draws are flushed).
void pack_take() {
    if (!g_pack_worker.started) {
        return;
    }
    const uint64_t start = OT_SDL(SDL_GetPerformanceCounter)();
    int taken = 0;
    while (taken < kPackTakenPerFrame && pack_deliver(-1)) {
        ++taken;
    }
    if (taken > 0) {
        g_pack_ticks += OT_SDL(SDL_GetPerformanceCounter)() - start;
        g_stats.pack_us = g_pack_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
    }
}

const int32_t kPackVariantTexels = 128 * 64;   // the largest texture asked about (pack_original)

// Whether a whole-texture upload has a picture in the pack; if so, the picture is level 0 and true is returned (the texels are not uploaded)
bool pack_replace_timed(OtHalHandle handle, Texture &texture, const OtHalRect *area, const void *pixels, int32_t pitch);

bool pack_replace(OtHalHandle handle, Texture &texture, const OtHalRect *area, const void *pixels, int32_t pitch) {
    const uint64_t start = OT_SDL(SDL_GetPerformanceCounter)();
    const bool replaced = pack_replace_timed(handle, texture, area, pixels, pitch);
    g_pack_ticks += OT_SDL(SDL_GetPerformanceCounter)() - start;
    g_stats.pack_us = g_pack_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
    return replaced;
}

bool pack_replace_timed(OtHalHandle handle, Texture &texture, const OtHalRect *area, const void *pixels, int32_t pitch) {
    texture.hashed = 0;
    texture.logged = 0;
    if (texture.indices != 0 || area->x != 0 || area->y != 0 || area->w != texture.width || area->h != texture.height || texture.width > 512 || texture.height > 512) {
        return false;
    }
    const int32_t bytes = texture.format == OT_HAL_PIXEL_ARGB8888 ? 4
                          : (texture.format == OT_HAL_PIXEL_ARGB1555 || texture.format == OT_HAL_PIXEL_ARGB4444 || texture.format == OT_HAL_PIXEL_RGB565) ? 2
                                                                                                                                                        : 0;
    if (bytes == 0 || pitch != texture.width * bytes) {
        return false;
    }
    if (!g_pack_scanned) {
        pack_scan();
    }
    if (g_pack_count == 0) {
        return false;
    }
    const uint64_t key = ot_hal_texture_key(texture.width, texture.height, texture.format, pixels, static_cast<size_t>(texture.width) * texture.height * bytes);
    ++g_stats.pack_hashes;
    texture.key = key;
    texture.hashed = 1;
    // a frame with a burst of uploads is a level's load
    if (g_pack_upload_frame != g_stats.frames) {
        g_pack_upload_frame = g_stats.frames;
        g_pack_frame_uploads = 0;
    }
    if (++g_pack_frame_uploads >= kPackBurst) {
        g_pack_burst_frame = g_stats.frames;
        g_pack_burst_seen = true;
    }
    const PackKey *found = static_cast<const PackKey *>(bsearch(&key, g_pack_keys, g_pack_count, sizeof(PackKey), compare_key_only));
    int variant = -1;
    uint64_t file_key = key;
    if (found == 0 && g_options.pack_original != 0 && g_options.pack_recolour != 0 && texture.format == OT_HAL_PIXEL_ARGB1555 && texture.width * texture.height <= kPackVariantTexels) {
        // a recoloured copy of a texture (the golf cart's paint): the original's picture, recoloured the same way
        static uint16_t original[kPackVariantTexels];
        variant = g_options.pack_original(texture.width, texture.height, pixels, original);
        if (variant >= 0) {
            file_key = ot_hal_texture_key(texture.width, texture.height, texture.format, original, static_cast<size_t>(texture.width) * texture.height * bytes);
            found = static_cast<const PackKey *>(bsearch(&file_key, g_pack_keys, g_pack_count, sizeof(PackKey), compare_key_only));
        }
    }
    if (found == 0) {
        return false;
    }
    char path[1100];
    if (!pack_path(found->dir, file_key, path)) {
        return false;
    }
    PackPicture wanted;
    memset(&wanted, 0, sizeof(wanted));
    wanted.width = texture.width;
    wanted.height = texture.height;
    wanted.cutout = original_cutout(texture.format, pixels, texture.width, texture.height);
    wanted.mips = g_options.anisotropy > 0 ? 1 : 0;
    if (variant >= 0) {
        wanted.variant = variant + 1;
        pack_prepare(wanted, path, "");
        return pack_apply(texture, wanted);
    }
    char unscaled[1100];
    if (wanted.cutout != 1 || found->last == found->dir || !pack_path(found->last, file_key, unscaled)) {
        unscaled[0] = '\0';
    }
    // The game's own texels go up now and the picture when it is decoded: before its first draw in a load's burst, else whenever a later frame finds it ready
    const bool settled = g_pack_burst_seen && g_stats.frames - g_pack_burst_frame >= kPackSettle;
    if (pack_queue(handle, texture, wanted, path, unscaled, !settled)) {
        return false;
    }
    pack_prepare(wanted, path, unscaled);
    return pack_apply(texture, wanted);
}

OtHalHandle OT_HAL_CALL video_texture_create(const OtHalTextureDesc *desc) {
    for (uint32_t index = 1; index < kMaxTextures; ++index) {
        Texture &texture = g_textures[index];
        if (texture.name != 0) {
            continue;
        }
        texture.name = name_take();
        gl.glBindTexture(GL_TEXTURE_2D, texture.name);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, desc->width, desc->height, 0, GL_BGRA, GL_UNSIGNED_BYTE, 0);
        texture.serial = ++g_pack_serial;
        texture.pending = 0;
        texture.width = desc->width;
        texture.height = desc->height;
        texture.real_width = desc->width;
        texture.real_height = desc->height;
        texture.replaced = 0;
        texture.format = desc->format;
        texture.palette = desc->palette;
        texture.palette_version = 0;
        texture.mips_dirty = 1;
        texture.cutout = 0;
        texture.solid = 0;
        texture.lit = 0;
        texture.lit_offset = 0;
        texture.water = 0;
        texture.daylight = 0;
        texture.set_filter = 0;
        texture.set_wrap = 0;
        if (desc->format == OT_HAL_PIXEL_INDEX8 || desc->format == OT_HAL_PIXEL_INDEX4) {
            texture.indices = static_cast<uint8_t *>(OT_SDL(SDL_malloc)(static_cast<size_t>(desc->width) * desc->height));
        }
        ++g_stats.textures;
        return index;
    }
    return OT_HAL_INVALID_HANDLE;
}

// Indexed texels -> BGRA through the palette, for the whole texture.
void upload_indexed(Texture &texture) {
    if (texture.indices == 0 || texture.palette == 0 || texture.palette >= kMaxPalettes) {
        return;
    }
    const Palette &palette = g_palettes[texture.palette];
    const uint32_t texels = static_cast<uint32_t>(texture.width) * static_cast<uint32_t>(texture.height);
    uint32_t *converted = static_cast<uint32_t *>(OT_SDL(SDL_malloc)(texels * 4u));
    if (converted == 0) {
        return;
    }
    uint32_t common = 0xff000000u;
    for (uint32_t index = 0; index < texels; ++index) {
        converted[index] = palette.colors[texture.indices[index] & 0xffu];
        common &= converted[index];
    }
    texture.solid = common == 0xff000000u ? 1 : 0;
    gl.glBindTexture(GL_TEXTURE_2D, texture.name);
    gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, texture.width, texture.height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
        converted);
    OT_SDL(SDL_free)(converted);
    texture.palette_version = palette.version;
    texture.mips_dirty = 1;
    texture.cutout = 0;
}

// Whether a whole upload is a light source (W4): its key is on the list, as the player's file has changed it. The mean colour of its bright texels is the colour of the light.
void lit_classify(Texture &texture, const void *pixels, int32_t pitch) {
    texture.lit = 0;
    texture.daylight = 0;
    texture.water = 0;
    if (texture.indices != 0 || texture.width <= 0 || texture.height <= 0) {
        return;
    }
    const int32_t bytes = texture.format == OT_HAL_PIXEL_ARGB8888 ? 4
                          : (texture.format == OT_HAL_PIXEL_ARGB1555 || texture.format == OT_HAL_PIXEL_ARGB4444 || texture.format == OT_HAL_PIXEL_RGB565) ? 2
                                                                                                                                                        : 0;
    if (bytes == 0 || pitch != texture.width * bytes) {
        return;
    }
    const uint64_t key = ot_hal_texture_key(texture.width, texture.height, texture.format, pixels, static_cast<size_t>(texture.width) * texture.height * bytes);
    int lit = 0;
    int daylight = 0;
    for (unsigned int entry = 0; entry < sizeof(kWaterKeys) / sizeof(kWaterKeys[0]); ++entry) {
        if (kWaterKeys[entry] == key) {
            texture.water = 1;
        }
    }
    for (unsigned int entry = 0; entry < sizeof(kLitDefaultKeys) / sizeof(kLitDefaultKeys[0]); ++entry) {
        if (kLitDefaultKeys[entry] == key) {
            lit = 1;
        }
    }
    for (unsigned int entry = 0; entry < sizeof(kLitBulbKeys) / sizeof(kLitBulbKeys[0]); ++entry) {
        if (kLitBulbKeys[entry] == key) {
            lit = 1;   // a bulb is lit by its own list (not also in kLitDefaultKeys)
        }
    }
    for (unsigned int entry = 0; entry < sizeof(kPaneDefaultKeys) / sizeof(kPaneDefaultKeys[0]); ++entry) {
        if (kPaneDefaultKeys[entry] == key) {
            daylight = 1;
        }
    }
    for (unsigned int entry = 0; entry < sizeof(kBeamDefaultKeys) / sizeof(kBeamDefaultKeys[0]); ++entry) {
        if (kBeamDefaultKeys[entry] == key) {
            daylight = 2;
        }
    }
    for (int over = 0; over < g_lit_override_count; ++over) {
        if (g_lit_override_key[over] == key) {
            if (g_lit_override_sign[over] < 0) {
                lit = 0;
                daylight = 0;
            } else if (g_lit_override_kind[over] == 0 || g_lit_override_kind[over] >= 3) {
                lit = 1;
                daylight = 0;
            } else {
                lit = 0;
                daylight = g_lit_override_kind[over];
            }
        }
    }
    texture.daylight = static_cast<uint8_t>(daylight);
    if (!lit) {
        return;
    }
    // the bright texels' mean colour
    float sum[3] = {0.0f, 0.0f, 0.0f};
    int count = 0;
    const int32_t texels = texture.width * texture.height;
    for (int32_t at = 0; at < texels; ++at) {
        float r, g, b, a = 1.0f;
        if (bytes == 4) {
            const uint32_t t = static_cast<const uint32_t *>(pixels)[at];
            a = static_cast<float>(t >> 24) / 255.0f;
            r = static_cast<float>((t >> 16) & 0xffu) / 255.0f;
            g = static_cast<float>((t >> 8) & 0xffu) / 255.0f;
            b = static_cast<float>(t & 0xffu) / 255.0f;
        } else {
            const uint32_t t = static_cast<const uint16_t *>(pixels)[at];
            if (texture.format == OT_HAL_PIXEL_RGB565) {
                r = static_cast<float>((t >> 11) & 0x1fu) / 31.0f;
                g = static_cast<float>((t >> 5) & 0x3fu) / 63.0f;
                b = static_cast<float>(t & 0x1fu) / 31.0f;
            } else if (texture.format == OT_HAL_PIXEL_ARGB1555) {
                a = static_cast<float>(t >> 15);
                r = static_cast<float>((t >> 10) & 0x1fu) / 31.0f;
                g = static_cast<float>((t >> 5) & 0x1fu) / 31.0f;
                b = static_cast<float>(t & 0x1fu) / 31.0f;
            } else {
                a = static_cast<float>(t >> 12) / 15.0f;
                r = static_cast<float>((t >> 8) & 0xfu) / 15.0f;
                g = static_cast<float>((t >> 4) & 0xfu) / 15.0f;
                b = static_cast<float>(t & 0xfu) / 15.0f;
            }
        }
        if (a >= 0.5f && 0.299f * r + 0.587f * g + 0.114f * b >= 0.6f) {
            sum[0] += r;
            sum[1] += g;
            sum[2] += b;
            ++count;
        }
    }
    texture.lit = 1;
    texture.lit_key = key;
    texture.lit_offset = static_cast<uint8_t>((key >> 8) & 0xffu);
    if (count > 0) {
        for (int c = 0; c < 3; ++c) {
            texture.lit_rgb[c] = sum[c] / static_cast<float>(count);
        }
    } else {
        texture.lit_rgb[0] = 1.0f;
        texture.lit_rgb[1] = 0.8f;
        texture.lit_rgb[2] = 0.5f;
    }
    // E4b: the kind of light (lit_textures.h); a warm one throws warm light on what is near it too
    texture.lit_kind = 0;
    for (unsigned int entry = 0; entry < sizeof(kLitWarmKeys) / sizeof(kLitWarmKeys[0]); ++entry) {
        texture.lit_kind = kLitWarmKeys[entry] == key ? 1 : texture.lit_kind;
    }
    for (unsigned int entry = 0; entry < sizeof(kLitSteadyKeys) / sizeof(kLitSteadyKeys[0]); ++entry) {
        texture.lit_kind = kLitSteadyKeys[entry] == key ? 2 : texture.lit_kind;
    }
    for (unsigned int entry = 0; entry < sizeof(kLitBulbKeys) / sizeof(kLitBulbKeys[0]); ++entry) {
        texture.lit_kind = kLitBulbKeys[entry] == key ? 3 : texture.lit_kind;
    }
    texture.flood = 0;
    for (unsigned int entry = 0; entry < sizeof(kLitFloodKeys) / sizeof(kLitFloodKeys[0]); ++entry) {
        texture.flood = kLitFloodKeys[entry] == key ? 1 : texture.flood;
    }
    for (int over = 0; over < g_lit_override_count; ++over) {
        if (g_lit_override_key[over] == key && g_lit_override_sign[over] > 0 && g_lit_override_kind[over] >= 3) {
            texture.lit_kind = static_cast<uint8_t>(g_lit_override_kind[over] - 2);
        }
    }
    if (texture.lit_kind == 1 || texture.lit_kind == 3) {
        const float bright = 0.299f * texture.lit_rgb[0] + 0.587f * texture.lit_rgb[1] + 0.114f * texture.lit_rgb[2];
        texture.lit_rgb[0] = bright * kWarmLight[0];
        texture.lit_rgb[1] = bright * kWarmLight[1];
        texture.lit_rgb[2] = bright * kWarmLight[2];
    }
    if (texture.flood) {   // a floodlight's housing is dark metal: its light is a bright warm white, not the paint's mean
        texture.lit_rgb[0] = 1.0f;
        texture.lit_rgb[1] = 0.86f;
        texture.lit_rgb[2] = 0.62f;
    }
}

void OT_HAL_CALL video_texture_update(OtHalHandle handle, const OtHalRect *area, const void *pixels, int32_t pitch) {
    if (handle == 0 || handle >= kMaxTextures || g_textures[handle].name == 0) {
        return;
    }
    Texture &texture = g_textures[handle];
    if (texture.queued_in == g_flushes) {
        flush_draws();   // the queued draws of it are of the texels before this. Others stay queued: a level's first frame uploads and draws in turn, and its pictures are
                         // decoded side by side only while no flush waits for them
    }
    pack_forget(texture);
    texture.serial = ++g_pack_serial;   // a picture being decoded for the texels before this is not for these
    if (g_lit_watch && area->x == 0 && area->y == 0 && area->w == texture.width && area->h == texture.height) {
        lit_classify(texture, pixels, pitch);
    }
    if (g_pack_dir[0] != '\0') {
        if (pack_replace(handle, texture, area, pixels, pitch)) {
            return;
        }
        pack_release(texture, true); // other texels than the ones whose picture it was
    }
    const uint8_t *rows = static_cast<const uint8_t *>(pixels);
    if (texture.indices != 0) {
        for (int32_t y = 0; y < area->h; ++y) {
            uint8_t *out = texture.indices + (area->y + y) * texture.width + area->x;
            const uint8_t *in = rows + y * pitch;
            for (int32_t x = 0; x < area->w; ++x) {
                out[x] = texture.format == OT_HAL_PIXEL_INDEX8 ? in[x]
                                                               : static_cast<uint8_t>((in[x / 2] >> ((x & 1) * 4)) & 0xf);
            }
        }
        upload_indexed(texture);
        return;
    }
    GLenum format = GL_BGRA;
    GLenum type = GL_UNSIGNED_INT_8_8_8_8_REV;
    int32_t bytes = 4;
    switch (texture.format) {
    case OT_HAL_PIXEL_ARGB1555: type = GL_UNSIGNED_SHORT_1_5_5_5_REV; bytes = 2; break;
    case OT_HAL_PIXEL_ARGB4444: type = GL_UNSIGNED_SHORT_4_4_4_4_REV; bytes = 2; break;
    case OT_HAL_PIXEL_RGB565: format = GL_RGB; type = GL_UNSIGNED_SHORT_5_6_5; bytes = 2; break;
    default: break;
    }
    gl.glBindTexture(GL_TEXTURE_2D, texture.name);
    if (pitch == area->w * bytes) {
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, area->x, area->y, area->w, area->h, format, type, pixels);
    } else {
        for (int32_t y = 0; y < area->h; ++y) {
            gl.glTexSubImage2D(GL_TEXTURE_2D, 0, area->x, area->y + y, area->w, 1, format, type, rows + y * pitch);
        }
    }
    texture.mips_dirty = 1;
    texture.cutout = 0;
    const bool whole = area->x == 0 && area->y == 0 && area->w == texture.width && area->h == texture.height;
    texture.solid = (whole || texture.solid != 0) && all_opaque(texture.format, pixels, area->w, area->h, pitch) ? 1 : 0;   // a part's texels: the rest stay what they were
}

void OT_HAL_CALL video_texture_destroy(OtHalHandle handle) {
    if (handle == 0 || handle >= kMaxTextures || g_textures[handle].name == 0) {
        return;
    }
    flush_draws();
    pack_forget(g_textures[handle]);
    pack_release(g_textures[handle], false);
    gl.glDeleteTextures(1, &g_textures[handle].name);
    if (g_textures[handle].indices != 0) {
        OT_SDL(SDL_free)(g_textures[handle].indices);
    }
    memset(&g_textures[handle], 0, sizeof(Texture));
}

OtHalHandle OT_HAL_CALL video_palette_create(uint32_t count) {
    for (uint32_t index = 1; index < kMaxPalettes; ++index) {
        if (!g_palettes[index].used) {
            memset(&g_palettes[index], 0, sizeof(Palette));
            g_palettes[index].used = 1;
            g_palettes[index].count = count > 256u ? 256u : count;
            return index;
        }
    }
    return OT_HAL_INVALID_HANDLE;
}

void OT_HAL_CALL video_palette_update(OtHalHandle handle, uint32_t first, uint32_t count, const uint32_t *colors) {
    if (handle == 0 || handle >= kMaxPalettes || !g_palettes[handle].used) {
        return;
    }
    Palette &palette = g_palettes[handle];
    for (uint32_t index = 0; index < count && first + index < 256u; ++index) {
        palette.colors[first + index] = colors[index];
    }
    ++palette.version;
}

void OT_HAL_CALL video_palette_destroy(OtHalHandle handle) {
    if (handle != 0 && handle < kMaxPalettes) {
        g_palettes[handle].used = 0;
    }
}

void OT_HAL_CALL video_begin_frame(void) {
    show_held();
    flush_draws();
    names_between_frames();
    pack_take();   // pictures the worker has decoded since the last frame
    leave_atmosphere();   // a target remade here may build the occlusion's programs, which end on the plain one
    // a target that follows the window, or whose options changed, is remade between frames
    int32_t width = 0;
    int32_t height = 0;
    wanted_target(&width, &height);
    const int32_t samples = g_options.samples < 2 ? 0 : g_options.samples;
    if (width != g_target_width || height != g_target_height || (samples == 0) != (g_samples == 0) ||
        world_pass_wanted() != g_target_world || (g_options.psx_dither != 0) != g_target_dither) {
        if (!create_target(width, height)) {
            create_target(g_mode.width, g_mode.height);
        }
        scissor_mode(0, 0, g_mode.width, g_mode.height);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    if (g_mask_buffer != 0 || g_mask_texture != 0) {
        // E4: a frame starts with no light in the mask, whether or not the game clears its colour
        const GLfloat none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        gl.glDisable(GL_SCISSOR_TEST);
        gl.glClearBufferfv(GL_COLOR, 1, none);
        gl.glEnable(GL_SCISSOR_TEST);
    }
    ++g_stats.frames;
    g_world_after_pass = false;
    gpu_frame_start();
}

void OT_HAL_CALL video_clear(uint32_t flags, uint32_t color, float depth, const OtHalRect *area) {
    show_held();
    flush_draws();
    GLbitfield mask = 0;
    if (g_world_pending && (flags & OT_HAL_CLEAR_DEPTH)) {
        world_pass_apply(); // the world drawn so far is about to lose its depth: its occlusion is made now
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    if (area != 0) {
        scissor_mode(area->x, area->y, area->w, area->h);
    } else {
        scissor_mode(0, 0, g_mode.width, g_mode.height);
    }
    if (flags & OT_HAL_CLEAR_COLOR) {
        gl.glClearColor(((color >> 16) & 0xff) / 255.0f, ((color >> 8) & 0xff) / 255.0f, (color & 0xff) / 255.0f,
            ((color >> 24) & 0xff) / 255.0f);
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if (flags & OT_HAL_CLEAR_DEPTH) {
        gl.glClearDepth(depth);
        gl.glDepthMask(GL_TRUE);
        mask |= GL_DEPTH_BUFFER_BIT;
        g_world_depth_fresh = false;
        g_depth_cleared[0] = g_scissor[0];
        g_depth_cleared[1] = g_scissor[1];
        g_depth_cleared[2] = depth == 0.0f ? g_scissor[2] : 0;
        g_depth_cleared[3] = g_scissor[3];
    }
    if (mask != 0) {
        if ((g_mask_buffer != 0 || g_mask_texture != 0) && (mask & GL_COLOR_BUFFER_BIT)) {
            // E4: glClear would give the mask the clear colour; it gets none (no light)
            const GLenum colour_only = GL_COLOR_ATTACHMENT0;
            const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
            const GLfloat none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            gl.glDrawBuffers(1, &colour_only);
            gl.glClear(mask);
            gl.glDrawBuffers(2, both);
            gl.glClearBufferfv(GL_COLOR, 1, none);
        } else {
            gl.glClear(mask);
        }
    }
    scissor_mode(0, 0, g_mode.width, g_mode.height);
}

void OT_HAL_CALL video_set_viewport(const OtHalRect *area) {
    // Pre-transformed vertices are already in target pixels: the viewport
    // only clips (Direct3D 7 clips TL vertices to it).
    scissor_mode(area->x, area->y, area->w, area->h);
}

void OT_HAL_CALL video_set_scissor(const OtHalRect *area) {
    if (area != 0) {
        scissor_mode(area->x, area->y, area->w, area->h);
    } else {
        scissor_mode(0, 0, g_mode.width, g_mode.height);
    }
}

// A line is one target pixel wide, which on a target larger than the mode is thinner than the mode pixel the game drew: each segment becomes a quad one mode pixel
// wide (two triangles), in g_line_quads. Returns the vertex count, 0 when the lines are drawn as they are.
uint32_t widen_lines(uint32_t topology, const OtHalVertex *vertices, uint32_t count) {
    const float scale = static_cast<float>(g_target_height) / static_cast<float>(g_mode.height);
    if ((topology != OT_HAL_LINES && topology != OT_HAL_LINE_STRIP) || scale < 1.5f || count < 2) {
        return 0;
    }
    const uint32_t segments = topology == OT_HAL_LINES ? count / 2 : count - 1;
    if (segments * 6 > g_line_capacity) {
        if (g_line_quads != 0) {
            OT_SDL(SDL_free)(g_line_quads);
        }
        g_line_capacity = segments * 6 + 60;
        g_line_quads = static_cast<OtHalVertex *>(OT_SDL(SDL_malloc)(g_line_capacity * sizeof(OtHalVertex)));
        if (g_line_quads == 0) {
            g_line_capacity = 0;
            return 0;
        }
    }
    uint32_t out = 0;
    for (uint32_t segment = 0; segment < segments; ++segment) {
        const OtHalVertex &a = vertices[topology == OT_HAL_LINES ? segment * 2 : segment];
        const OtHalVertex &b = vertices[topology == OT_HAL_LINES ? segment * 2 + 1 : segment + 1];
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        const float length = sqrtf(dx * dx + dy * dy);
        if (length > 0.0f) {
            dx /= length;
            dy /= length;
        } else {
            dx = 1.0f;
            dy = 0.0f;
        }
        const float nx = -dy * 0.5f;
        const float ny = dx * 0.5f;
        // the ends reach half a pixel further, as a line's own end pixels do
        OtHalVertex corners[4] = {a, a, b, b};
        corners[0].x = a.x - dx * 0.5f + nx;
        corners[0].y = a.y - dy * 0.5f + ny;
        corners[1].x = a.x - dx * 0.5f - nx;
        corners[1].y = a.y - dy * 0.5f - ny;
        corners[2].x = b.x + dx * 0.5f + nx;
        corners[2].y = b.y + dy * 0.5f + ny;
        corners[3].x = b.x + dx * 0.5f - nx;
        corners[3].y = b.y + dy * 0.5f - ny;
        const int order[6] = {0, 1, 2, 2, 1, 3};
        for (int k = 0; k < 6; ++k) {
            g_line_quads[out++] = corners[order[k]];
        }
    }
    return out;
}

// The atmosphere's fragment shader for one kind of draw: OT_LAMPS (lamps light it), OT_SURF (the ground answers the weather) and OT_SKY (0 none, else as u_sky_on)
const char *atmosphere_source(int kind) {
    static char text[32768];
    static char with_glow[32768];
    const char *defines = kind == kAtmoPlain   ? "#define OT_LAMPS false\n#define OT_SURF false\n#define OT_SKY 0\n"
                          : kind == kAtmoLamps ? "#define OT_LAMPS true\n#define OT_SURF false\n#define OT_SKY 0\n"
                          : kind == kAtmoSky   ? "#define OT_LAMPS false\n#define OT_SURF false\n#define OT_SKY u_sky_on\n"
                                               : "#define OT_LAMPS (u_lamps > 0)\n#define OT_SURF (u_surf != 0)\n#define OT_SKY u_sky_on\n";
    const char *body = strchr(kAtmosphereFragmentShader, '\n') + 1;   // past the #version line
    const size_t head = static_cast<size_t>(body - kAtmosphereFragmentShader);
    if (strlen(kAtmosphereFragmentShader) + strlen(defines) + 1 > sizeof(text)) {
        return kAtmosphereFragmentShader;   // too long: it does not compile without the defines, and the draws use the plain program
    }
    memcpy(text, kAtmosphereFragmentShader, head);
    strcpy(text + head, defines);
    strcat(text, body);
    return g_glow_programs ? glow_variant(text, kGlowMaskAtmosphere, with_glow, sizeof(with_glow)) : text;
}

bool build_atmosphere_kind(int kind) {
    AtmoProgram &made = g_atmo_programs[kind];
    made = AtmoProgram();
    made.name = make_program(kAtmosphereVertexShader, atmosphere_source(kind));
    if (made.name == 0) {
        fprintf(stderr, "video: atmosphere program %d: %s\n", kind, g_error);
        return false;
    }
    gl.glUseProgram(made.name);
    made.target = gl.glGetUniformLocation(made.name, "u_target");
    made.mode = gl.glGetUniformLocation(made.name, "u_mode");
    made.flat = gl.glGetUniformLocation(made.name, "u_flat");
    made.alpha_test = gl.glGetUniformLocation(made.name, "u_alpha_test");
    made.alpha_ref = gl.glGetUniformLocation(made.name, "u_alpha_ref");
    made.coverage = gl.glGetUniformLocation(made.name, "u_coverage");
    made.grade = gl.glGetUniformLocation(made.name, "u_grade");
    made.tone = gl.glGetUniformLocation(made.name, "u_tone");
    made.fog = gl.glGetUniformLocation(made.name, "u_fog");
    made.distance = gl.glGetUniformLocation(made.name, "u_distance");
    made.sky_on = gl.glGetUniformLocation(made.name, "u_sky_on");
    made.sky_h = gl.glGetUniformLocation(made.name, "u_sky_h");
    made.sky_z = gl.glGetUniformLocation(made.name, "u_sky_z");
    made.sky_band = gl.glGetUniformLocation(made.name, "u_sky_band");
    made.surf = gl.glGetUniformLocation(made.name, "u_surf");
    made.surface = gl.glGetUniformLocation(made.name, "u_surface");
    made.reflect = gl.glGetUniformLocation(made.name, "u_reflect");
    made.cover_at = gl.glGetUniformLocation(made.name, "u_cover_at");
    made.lit_kind = gl.glGetUniformLocation(made.name, "u_lit_kind");
    made.lamp_gain = gl.glGetUniformLocation(made.name, "u_lamp_gain");
    made.lit = gl.glGetUniformLocation(made.name, "u_lit");
    made.view_pos = gl.glGetUniformLocation(made.name, "u_view_pos");
    made.view_inv = gl.glGetUniformLocation(made.name, "u_view_inv");
    made.proj = gl.glGetUniformLocation(made.name, "u_proj");
    made.screen = gl.glGetUniformLocation(made.name, "u_screen");
    made.lamps = gl.glGetUniformLocation(made.name, "u_lamps");
    made.lamp_at = gl.glGetUniformLocation(made.name, "u_lamp_at");
    made.lamp_box = gl.glGetUniformLocation(made.name, "u_lamp_box");
    made.glow = gl.glGetUniformLocation(made.name, "u_glow");
    if (g_glow_programs) {
        gl.glUniform4f(made.glow, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    gl.glUniform1i(gl.glGetUniformLocation(made.name, "u_texture"), 0);
    gl.glUniform1i(gl.glGetUniformLocation(made.name, "u_cover"), 2);
    gl.glUniform1i(gl.glGetUniformLocation(made.name, "u_lamp_data"), 4);
    gl.glUniform1i(gl.glGetUniformLocation(made.name, "u_lamp_grid"), 5);
    gl.glUniform1i(made.surf, 0);
    made.look_sent = made.view_sent = made.lamps_sent = made.surface_sent = ~0u;
    made.class_set = -1;
    return true;
}

// The atmosphere's programs (kAtmosphereFragmentShader): built once, on the first grade; false when they could not be (the draws then use the plain program)
bool build_atmosphere_program() {
    if (g_atmo_built) {
        return true;
    }
    if (g_atmo_tried || g_program == 0) {
        return false;
    }
    g_atmo_tried = true;
    if (!build_atmosphere_kind(kAtmoFull)) {
        gl.glUseProgram(g_program);
        return false;
    }
    for (int kind = 0; kind < kAtmoFull && g_atmo_kinds != 0; ++kind) {
        if (!build_atmosphere_kind(kind)) {
            g_atmo_kinds = 0;
        }
    }
    g_atmo_built = true;
    if (g_lamp_data_texture == 0) {   // until the first lamp textures are made (lamp_grid_upload)
        gl.glActiveTexture(GL_TEXTURE4);
        gl.glBindTexture(GL_TEXTURE_2D, blank_texture());
        gl.glActiveTexture(GL_TEXTURE5);
        gl.glBindTexture(GL_TEXTURE_2D, blank_texture());
        gl.glActiveTexture(GL_TEXTURE0);
    }
    if (g_cover_texture == 0) {   // until the level's cover map is made (cover_upload binds it to unit 2)
        gl.glActiveTexture(GL_TEXTURE2);
        gl.glBindTexture(GL_TEXTURE_2D, blank_texture());
        gl.glActiveTexture(GL_TEXTURE0);
    }
    gl.glUseProgram(g_program);
    g_atmo_current = false;
    // the specular word's alpha is the fourth attribute (the vertex array is the one every draw uses)
    gl.glBindVertexArray(g_vertex_array);
    gl.glBindBuffer(GL_ARRAY_BUFFER, g_vertex_buffer);
    gl.glVertexAttribPointer(3, GL_BGRA, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(OtHalVertex), reinterpret_cast<void *>(20));
    gl.glEnableVertexAttribArray(3);
    printf("video: atmosphere program built\n");
    return true;
}

// The state a replay of the queued runs has set (flush_draws): a GL call is made only when its value changes. Unknown at the start of each replay, since other work
// between replays (the occlusion, the present, uploads, a clear, a program built) changes GL state. A blend factor, function or uniform of -1 / ~0u / kUnset is unknown.
const float kUnset = -1e30f;
struct ReplayState {
    GLuint texture;
    bool texture_known;
    GLuint sampler;        // bound to unit 0 (0 none)
    bool sampler_known;
    int blend, depth_test, depth_mask;
    GLenum blend_src, blend_dst, blend_eq, depth_func;
    float depth_offset;   // 2026-12-19: a lit face's pull toward the camera (0 none)
    int plain_mode, plain_perspective, plain_flat, plain_alpha_test;   // the plain program's uniforms
    float plain_alpha_ref;
    float plain_glow[2];   // E4's u_glow; the atmosphere's programs keep theirs (AtmoProgram::known_*)
};

void replay_reset(ReplayState &c) {
    c.texture = 0;
    c.texture_known = false;
    c.sampler = 0;
    c.sampler_known = false;
    c.blend = c.depth_test = c.depth_mask = -1;
    c.blend_src = c.blend_dst = c.blend_eq = c.depth_func = ~0u;
    c.depth_offset = 2.0f;   // unknown: the first run sets it
    c.plain_mode = c.plain_perspective = c.plain_flat = c.plain_alpha_test = -1;
    c.plain_alpha_ref = kUnset;
    c.plain_glow[0] = c.plain_glow[1] = kUnset;
    for (AtmoProgram &p : g_atmo_programs) {
        p.known_mode = p.known_perspective = p.known_flat = p.known_alpha_test = p.known_coverage = p.known_lamps = p.known_sky = p.known_surf = -1;
        p.known_alpha_ref = p.known_lamp_gain = kUnset;
        for (float &value : p.known_lit) {
            value = kUnset;
        }
        p.known_glow[0] = p.known_glow[1] = p.known_lit_kind[0] = p.known_lit_kind[1] = kUnset;
    }
}

// a uniform of the current program, set when it differs from what the replay last gave it
void uniform_int(GLint location, int value, int &known) {
    if (known != value) {
        known = value;
        gl.glUniform1i(location, value);
    }
}

void uniform_float(GLint location, float value, float &known) {
    if (known != value) {
        known = value;
        gl.glUniform1f(location, value);
    }
}

// Which of the shader's parts a draw uses: lamps lighting it (how many), the sky model's band (u_sky_on), the ground answering the weather
struct AtmoUse {
    int lamps, sky, surf;
};
AtmoUse atmosphere_use(const OtHalDrawState *state) {
    const int cls = static_cast<int>((state->flags & OT_HAL_DRAW_ATMOSPHERE_CLASS_MASK) >> OT_HAL_ATMOSPHERE_CLASS_SHIFT);
    const int lamps = (cls != OT_HAL_ATMOSPHERE_SKY && (state->flags & OT_HAL_DRAW_PERSPECTIVE) && g_atmo_look.projection[0] > 0.0f) ? g_lamps_shown : 0;
    const int sky = (cls == OT_HAL_ATMOSPHERE_SKY && g_atmo_look.sky_horizon[3] > 0.5f && g_atmo_look.projection[0] > 0.0f) ? (g_atmo_look.sky_horizon[3] > 1.5f ? 2 : 1) : 0;
    // W6: the ground answers the weather on a projected world draw that is not additive or subtractive (retail blends everything: opaque is ONE, ZERO, and a cut-out or the
    // paint's alpha bit is SRC_ALPHA, INV_SRC_ALPHA), with this level's cover map
    const bool glow = (state->flags & OT_HAL_DRAW_BLEND) && (state->dst_factor == OT_HAL_FACTOR_ONE || state->src_factor == OT_HAL_FACTOR_ZERO ||
                                                            state->dst_factor == OT_HAL_FACTOR_INV_SRC_COLOR || state->blend_op != OT_HAL_BLEND_OP_ADD);
    // snow does not settle on the sea (kWaterKeys); rain's look on it is the ground's
    const bool snowed_water = g_atmo_look.surface[1] > 0.0f && g_atmo_look.surface[0] <= 0.0f && state->texture != OT_HAL_INVALID_HANDLE &&
                              state->texture < kMaxTextures && g_textures[state->texture].water != 0;
    const int surf = (cls == OT_HAL_ATMOSPHERE_WORLD && (state->flags & OT_HAL_DRAW_PERSPECTIVE) && !glow && !snowed_water && g_atmo_look.projection[0] > 0.0f &&
                      g_cover_texture != 0 && g_cover_level == g_atmo_look.level && (g_atmo_look.surface[0] > 0.0f || g_atmo_look.surface[1] > 0.0f)) ? 1 : 0;
    AtmoUse use = {lamps, sky, surf};
    return use;
}

// The lit texture of this run and the lamps (W4). A lit texture is one on the list, drawn as a world draw of a level; its lights come on by the scene's `on` with a stagger from
// its key; the lamps are given to the world and the skater, and only to a draw that is projected (a pixel's place in the world needs its depth).
void set_atmosphere_lights(const OtHalDrawState *state, const AtmoUse &use) {
    const int cls = static_cast<int>((state->flags & OT_HAL_DRAW_ATMOSPHERE_CLASS_MASK) >> OT_HAL_ATMOSPHERE_CLASS_SHIFT);
    float lit[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float kind[2] = {0.0f, 0.45f};
    if (g_lit_watch && cls == OT_HAL_ATMOSPHERE_WORLD && state->texture != OT_HAL_INVALID_HANDLE && state->texture < kMaxTextures && g_textures[state->texture].lit) {
        const Texture &texture = g_textures[state->texture];
        const float stagger = static_cast<float>(texture.lit_offset) / 255.0f;
        float on = g_atmo_look.lit[0] * 1.6f - stagger * 0.6f;
        on = on < 0.0f ? 0.0f : (on > 1.0f ? 1.0f : on);
        float off = g_atmo_look.lit[1];
        // E4b: a steady light (a traffic light), and every light of an indoor level (daylight[2]), is on at every hour
        if (texture.lit_kind == 2 || g_atmo_look.daylight[2] > 0.5f) {
            on = 1.0f;
            off = 0.0f;
        }
        // 2026-12-20: every lit texture keeps the game's own art by day (was: a lamp's or window's bright texels dimmed 85%, a blended sign's whole colour, which went
        // black on New York's windows and signs; Marseille's bulbs were the first kept). With the lights off the draw is the art under the hour's grade.
        off = 0.0f;
        lit[0] = on;
        lit[1] = off;
        lit[2] = g_atmo_look.lit[2] > 0.0f || on < 1.0f ? g_atmo_look.lit[2] : 0.35f;
        lit[3] = (state->flags & OT_HAL_DRAW_BLEND) ? 2.0f : 1.0f;
        // a lamp or a window: warm, and dark by day (a sign keeps some of its paint)
        kind[0] = texture.lit_kind == 1 || texture.lit_kind == 3 ? 1.0f : 0.0f;
        kind[1] = texture.lit_kind == 1 ? 0.85f : texture.lit_kind == 3 ? 0.0f : 0.45f;   // a bulb keeps its paint by day (a lamp's glass goes dark)
    }
    if (kind[0] != g_atmo->known_lit_kind[0] || kind[1] != g_atmo->known_lit_kind[1]) {
        g_atmo->known_lit_kind[0] = kind[0];
        g_atmo->known_lit_kind[1] = kind[1];
        gl.glUniform4f(g_atmo->lit_kind, kind[0], kind[1], 0.0f, 0.0f);
    }
    // daylight indoors (2026-12-05): an additive world draw of a beam texture, or with the level's sun shafts any untextured one, fades out by the night
    if (cls == OT_HAL_ATMOSPHERE_WORLD && g_atmo_look.daylight[0] > 0.0f && (state->flags & OT_HAL_DRAW_BLEND) && state->dst_factor == OT_HAL_FACTOR_ONE &&
        state->blend_op == OT_HAL_BLEND_OP_ADD) {
        const bool textured = state->texture != OT_HAL_INVALID_HANDLE && state->texture < kMaxTextures;
        if ((textured && g_lit_watch && g_textures[state->texture].daylight == 2) || (!textured && g_atmo_look.daylight[1] > 0.5f)) {
            lit[0] = 0.0f;
            lit[1] = g_atmo_look.daylight[0];
            lit[2] = 0.0f;
            lit[3] = 3.0f;
        }
    }
    if (lit[0] != g_atmo->known_lit[0] || lit[1] != g_atmo->known_lit[1] || lit[2] != g_atmo->known_lit[2] || lit[3] != g_atmo->known_lit[3]) {
        memcpy(g_atmo->known_lit, lit, sizeof(lit));
        gl.glUniform4f(g_atmo->lit, lit[0], lit[1], lit[2], lit[3]);
    }
    const int lamps = use.lamps, sky = use.sky, surf = use.surf;
    uniform_int(g_atmo->lamps, lamps, g_atmo->known_lamps);
    uniform_int(g_atmo->sky_on, sky, g_atmo->known_sky);
    uniform_int(g_atmo->surf, surf, g_atmo->known_surf);
    g_stats.atmo_surface_draws += surf != 0 ? 1u : 0u;
    g_stats.atmo_lamp_draws += lamps > 0 ? 1u : 0u;
    g_stats.atmo_sky_draws += sky != 0 ? 1u : 0u;
    g_stats.lamps = static_cast<uint32_t>(g_lamp_count);
    g_stats.lamps_shown = static_cast<uint32_t>(g_lamps_shown);
    const int32_t target_w = g_target_width != 0 ? g_target_width : g_mode.width;
    const int32_t target_h = g_target_height != 0 ? g_target_height : g_mode.height;
    if ((lamps > 0 || sky || surf) && (g_atmo->view_sent != g_atmo_scene_serial || g_atmo->view_sent_target[0] != target_w || g_atmo->view_sent_target[1] != target_h)) {
        g_atmo->view_sent = g_atmo_scene_serial;
        g_atmo->view_sent_target[0] = target_w;
        g_atmo->view_sent_target[1] = target_h;
        gl.glUniform4f(g_atmo->view_pos, g_atmo_look.view_pos[0], g_atmo_look.view_pos[1], g_atmo_look.view_pos[2], 0.0f);
        gl.glUniform4fv(g_atmo->view_inv, 3, &g_atmo_look.view_inv[0][0]);
        gl.glUniform4f(g_atmo->proj, g_atmo_look.projection[0], g_atmo_look.projection[1], g_atmo_look.projection[2], g_atmo_look.projection[3]);
        gl.glUniform4f(g_atmo->screen, static_cast<float>(g_mode.width), static_cast<float>(g_mode.height), static_cast<float>(target_w), static_cast<float>(target_h));
    }
    if (sky) {   // a sky draw is a run of its own, and the band has grown since the last one
        gl.glUniform4fv(g_atmo->sky_h, 1, g_atmo_look.sky_horizon);
        gl.glUniform4fv(g_atmo->sky_z, 1, g_atmo_look.sky_zenith);
        gl.glUniform4fv(g_atmo->sky_band, kSkyBins / 2, g_sky_band);
    }
    if (surf && g_atmo->surface_sent != g_atmo_scene_serial) {
        g_atmo->surface_sent = g_atmo_scene_serial;
        gl.glUniform4fv(g_atmo->surface, 1, g_atmo_look.surface);
        gl.glUniform4fv(g_atmo->reflect, 1, g_atmo_look.reflect);
        gl.glUniform4fv(g_atmo->cover_at, 1, g_cover_at);
    }
    if (lamps > 0) {
        // the night's strength (a lamp's colour in the texture is without it)
        uniform_float(g_atmo->lamp_gain, 0.4f * g_atmo_look.lit[3] * (cls == OT_HAL_ATMOSPHERE_SKATER ? 0.6f : 1.0f), g_atmo->known_lamp_gain);
        if (g_atmo->lamps_sent != g_atmo_scene_serial) {
            g_atmo->lamps_sent = g_atmo_scene_serial;
            gl.glUniform4fv(g_atmo->lamp_at, 1, g_lamp_at);
            gl.glUniform4fv(g_atmo->lamp_box, 1, g_lamp_box);
        }
    }
}

// The run's state in the atmosphere program, which the caller made current. The grade and the fog are held by the program between draws and set again only when the
// scene's grade changed or the class did.
// `passes`: every pixel's alpha is 1, above any limit, so the alpha test may stay as the last run left it.
void set_atmosphere_uniforms(const OtHalDrawState *state, int mode, bool coverage, bool passes, const AtmoUse &use) {
    uniform_int(g_atmo->mode, mode, g_atmo->known_mode);
    set_atmosphere_lights(state, use);
    const int perspective = (state->flags & OT_HAL_DRAW_PERSPECTIVE) ? 1 : 0;
    if (g_atmo->known_perspective != perspective) {
        g_atmo->known_perspective = perspective;
        gl.glUniform4f(g_atmo->target, static_cast<float>(g_mode.width), static_cast<float>(g_mode.height), perspective ? 1.0f : 0.0f, 0.0f);
    }
    uniform_int(g_atmo->flat, (state->flags & OT_HAL_DRAW_FLAT) ? 1 : 0, g_atmo->known_flat);
    if (!passes || g_atmo->known_alpha_test < 0) {
        uniform_int(g_atmo->alpha_test, (state->flags & OT_HAL_DRAW_ALPHA_TEST) ? 1 : 0, g_atmo->known_alpha_test);
    }
    if (state->flags & OT_HAL_DRAW_ALPHA_TEST) {   // the limit means nothing without the test, and each change costs the driver a copy of the program's uniforms
        uniform_float(g_atmo->alpha_ref, state->alpha_ref / 255.0f, g_atmo->known_alpha_ref);
    }
    uniform_int(g_atmo->coverage, coverage ? 1 : 0, g_atmo->known_coverage);
    const int cls = static_cast<int>((state->flags & OT_HAL_DRAW_ATMOSPHERE_CLASS_MASK) >> OT_HAL_ATMOSPHERE_CLASS_SHIFT);
    int clamped = cls > 2 ? 0 : cls;
    // a pane (a window, a skylight, a painted view of the outside: 2026-12-05) is the world outside: the sky's grade
    if (clamped == OT_HAL_ATMOSPHERE_WORLD && g_lit_watch && state->texture != OT_HAL_INVALID_HANDLE && state->texture < kMaxTextures && g_textures[state->texture].daylight == 1) {
        clamped = OT_HAL_ATMOSPHERE_SKY;
    }
    if (g_atmo->look_sent != g_atmo_scene_serial || g_atmo->class_set != clamped) {
        const float *grade = g_atmo_look.grade[clamped];
        const float *tone = g_atmo_look.tone[clamped];
        gl.glUniform4f(g_atmo->grade, grade[0], grade[1], grade[2], grade[3]);
        gl.glUniform4f(g_atmo->tone, tone[0], tone[1], tone[2], tone[3]);
        // the sky and the distant scenery have no fog of their own and take none from the haze
        gl.glUniform4f(g_atmo->fog, g_atmo_look.fog[0], g_atmo_look.fog[1], g_atmo_look.fog[2], clamped == OT_HAL_ATMOSPHERE_SKY ? 0.0f : g_atmo_look.fog[3]);
        gl.glUniform1f(g_atmo->distance, g_atmo_look.distance);
        g_atmo->class_set = clamped;
        g_atmo->look_sent = g_atmo_scene_serial;
    }
}

// The band of the sky models (W3 follow-up): a point of a sky draw turned into the direction of the model it shows (R^-1 (x - cx, (y - cy) / stretch, f): the game stretched
// the models' camera y before the projection) widens the lowest and highest elevation of the bin of its azimuth. Those directions do not move with the camera's pitch.
void sky_band_point(float x, float y) {
    const float stretch = g_atmo_look.projection[3] > 0.0f ? g_atmo_look.projection[3] : 1.0f;   // the sky models' y stretch, undone: the model's own direction
    const float vx = x - g_atmo_look.projection[1], vy = (y - g_atmo_look.projection[2]) / stretch, vz = g_atmo_look.projection[0];
    float d[3];
    for (int row = 0; row < 3; ++row) {
        d[row] = g_atmo_look.view_inv[row][0] * vx + g_atmo_look.view_inv[row][1] * vy + g_atmo_look.view_inv[row][2] * vz;
    }
    const float n = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(n > 0.0f)) {
        return;
    }
    const float up = -d[1] / n;   // the sine of the elevation
    int bin = static_cast<int>((atan2f(d[2], d[0]) + 3.14159265f) / 6.2831853f * kSkyBins);
    bin = bin < 0 ? 0 : (bin >= kSkyBins ? kSkyBins - 1 : bin);
    if (up < g_sky_band[bin * 2]) {
        g_sky_band[bin * 2] = up;
    }
    if (up > g_sky_band[bin * 2 + 1]) {
        g_sky_band[bin * 2 + 1] = up;
    }
}

// The band of the sky models (W3 follow-up): points along the edges of each triangle of a sky draw (about 4 pixels apart: the highest and lowest direction of a triangle within
// a slice of azimuth are on its edges), each turned into the model's direction R^-1 (x - cx, (y - cy) / stretch, f), widen the lowest and highest elevation of the bin of its azimuth.
void sky_band_add(uint32_t topology, const OtHalVertex *vertices, uint32_t count) {
    if ((topology != OT_HAL_TRIANGLE_FAN && topology != OT_HAL_TRIANGLES) || count < 3) {
        return;
    }
    const uint32_t triangles = topology == OT_HAL_TRIANGLES ? count / 3 : count - 2;
    for (uint32_t tri = 0; tri < triangles; ++tri) {
        const OtHalVertex *corner[3];
        corner[0] = topology == OT_HAL_TRIANGLES ? &vertices[tri * 3] : &vertices[0];
        corner[1] = topology == OT_HAL_TRIANGLES ? &vertices[tri * 3 + 1] : &vertices[tri + 1];
        corner[2] = topology == OT_HAL_TRIANGLES ? &vertices[tri * 3 + 2] : &vertices[tri + 2];
        if (!(corner[0]->rhw > 0.0f) || !(corner[1]->rhw > 0.0f) || !(corner[2]->rhw > 0.0f)) {
            continue;
        }
        for (int edge = 0; edge < 3; ++edge) {
            const OtHalVertex &a = *corner[edge];
            const OtHalVertex &b = *corner[(edge + 1) % 3];
            const float dx = b.x - a.x, dy = b.y - a.y;
            int steps = static_cast<int>(sqrtf(dx * dx + dy * dy) / 4.0f) + 1;
            steps = steps > 1024 ? 1024 : steps;
            for (int k = 0; k < steps; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(steps);
                sky_band_point(a.x + dx * t, a.y + dy * t);
            }
        }
    }
}

// A point in the world from a vertex of a projected draw (the plan's W1 formula: the vertex's x, y are the game's pixels, rhw its reciprocal depth); false behind the camera
bool lit_unproject(const OtHalVertex &vertex, float out[3]) {
    if (!(vertex.rhw > 0.0f) || g_atmo_look.projection[0] <= 0.0f) {
        return false;
    }
    const float x = (vertex.x - g_atmo_look.projection[1]) / vertex.rhw;
    const float y = (vertex.y - g_atmo_look.projection[2]) / vertex.rhw;
    const float z = g_atmo_look.projection[0] / vertex.rhw;
    for (int row = 0; row < 3; ++row) {
        out[row] = g_atmo_look.view_pos[row] + g_atmo_look.view_inv[row][0] * x + g_atmo_look.view_inv[row][1] * y + g_atmo_look.view_inv[row][2] * z;
    }
    return true;
}

uint64_t g_lamp_trace_key = 0;   // L1 (temporary)
uint32_t g_lamp_trace_handle = 0;
void lit_add_lamp(const float pos[3], const float rgb[3], float reach) {
    const uint32_t now = g_atmo_scene_serial;
    const uint64_t now_ms = OT_SDL(SDL_GetTicksNS)() / 1000000u;
    for (int existing = 0; existing < g_lamp_count; ++existing) {
        Lamp &lamp = g_lamps[existing];
        const float dx = lamp.pos[0] - pos[0], dy = lamp.pos[1] - pos[1], dz = lamp.pos[2] - pos[2];
        if (dx * dx + dy * dy + dz * dz < 140.0f * 140.0f) {
            if (lamp.last != now) {
                if (!lamp.confirmed && now_ms - lamp.last_ms > kLampBreakMs) {
                    lamp.seen = 0;   // a break: whatever passed here before (a taxi on its last lap) does not count
                    lamp.first_ms = now_ms;
                }
                lamp.last = now;
                lamp.last_ms = now_ms;
                lamp.seen += lamp.seen < 0xffffu ? 1u : 0u;
                const bool was = lamp.confirmed;
                lamp.confirmed = lamp.confirmed || (lamp.seen >= kLampConfirm && now_ms - lamp.first_ms >= kLampConfirmMs);
                g_lamp_grid_dirty = g_lamp_grid_dirty || (!was && lamp.confirmed);
                static const bool trace = getenv("OT_LAMP_TRACE") != nullptr;   // enhancedlights.md L1 (temporary): the discovered lamps, to check the level's table against
                if (trace && !was && lamp.confirmed) {
                    printf("lamp-trace: level %d confirmed %.0f %.0f %.0f reach %.0f key %016llx hal %u\n", static_cast<int>(g_lamp_level), lamp.pos[0], lamp.pos[1], lamp.pos[2], lamp.reach, static_cast<unsigned long long>(g_lamp_trace_key), g_lamp_trace_handle);
                }
            }
            return;
        }
    }
    int slot = g_lamp_count;
    // full, or a candidate gone stale: reuse a lamp never confirmed that has not been drawn for a while
    for (int existing = 0; existing < g_lamp_count; ++existing) {
        if (!g_lamps[existing].confirmed && now - g_lamps[existing].last > kLampForget) {
            slot = existing;
            break;
        }
    }
    if (slot >= kMaxLamps) {
        return;
    }
    if (slot == g_lamp_count) {
        ++g_lamp_count;
        if (g_lamp_count == 1 || g_lamp_count == 8 || g_lamp_count == 32 || g_lamp_count == 128 || g_lamp_count == 512) {
            printf("video: lit lamps %d (level %d)\n", g_lamp_count, static_cast<int>(g_lamp_level));
        }
    }
    Lamp &lamp = g_lamps[slot];
    for (int c = 0; c < 3; ++c) {
        lamp.pos[c] = pos[c];
        lamp.rgb[c] = rgb[c];
    }
    lamp.seen = 1;
    lamp.reach = reach;
    lamp.last = now;
    lamp.first_ms = now_ms;
    lamp.last_ms = now_ms;
    lamp.confirmed = false;
}

// The faces of a lit texture drawn in a level are where its light is: a point on each, more on a face larger than a lamp's pool (a facade of windows is a row of them). Kept
// for the level; the nearest few to the camera light the ground at each scene.
void lit_harvest(const Texture &texture, uint32_t topology, const OtHalVertex *vertices, uint32_t count) {
    g_lamp_trace_key = texture.lit_key;
    if (g_atmo_look.lit[3] <= 0.0f || (topology != OT_HAL_TRIANGLE_FAN && topology != OT_HAL_TRIANGLES) || count < 3) {
        return;
    }
    float corner[4][3];
    uint32_t faces = topology == OT_HAL_TRIANGLES ? count / 3 : 1;
    for (uint32_t face = 0; face < faces; ++face) {
        const uint32_t corners = (topology == OT_HAL_TRIANGLE_FAN && count == 4) ? 4u : 3u;
        bool ok = true;
        for (uint32_t k = 0; k < corners; ++k) {
            ok = ok && lit_unproject(vertices[topology == OT_HAL_TRIANGLES ? face * 3 + k : k], corner[k]);
        }
        if (!ok) {
            continue;
        }
        // a quad: points on a grid of about 450 units; a triangle: its centre
        int nx = 1, ny = 1;
        if (corners == 4) {
            const float ex = sqrtf((corner[1][0] - corner[0][0]) * (corner[1][0] - corner[0][0]) + (corner[1][1] - corner[0][1]) * (corner[1][1] - corner[0][1]) + (corner[1][2] - corner[0][2]) * (corner[1][2] - corner[0][2]));
            const float ey = sqrtf((corner[3][0] - corner[0][0]) * (corner[3][0] - corner[0][0]) + (corner[3][1] - corner[0][1]) * (corner[3][1] - corner[0][1]) + (corner[3][2] - corner[0][2]) * (corner[3][2] - corner[0][2]));
            if (ex > 6000.0f || ey > 6000.0f) {
                continue;   // the scene's own walls, not a lamp
            }
            nx = static_cast<int>(ex / 450.0f) + 1;
            ny = static_cast<int>(ey / 450.0f) + 1;
            nx = nx > 4 ? 4 : nx;
            ny = ny > 4 ? 4 : ny;
        }
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                float point[3];
                if (corners == 4) {
                    const float s = (static_cast<float>(i) + 0.5f) / static_cast<float>(nx);
                    const float t = (static_cast<float>(j) + 0.5f) / static_cast<float>(ny);
                    for (int c = 0; c < 3; ++c) {
                        const float top = corner[0][c] + (corner[1][c] - corner[0][c]) * s;
                        const float bottom = corner[3][c] + (corner[2][c] - corner[3][c]) * s;
                        point[c] = top + (bottom - top) * t;
                    }
                } else {
                    for (int c = 0; c < 3; ++c) {
                        point[c] = (corner[0][c] + corner[1][c] + corner[2][c]) / 3.0f;
                    }
                }
                lit_add_lamp(point, texture.lit_rgb, texture.lit_kind == 3 ? (texture.flood ? kFloodReach : kBulbReach) : kLampReach);
            }
        }
    }
}

// Whether two queued draws are drawn with the same GL state (a run's state is its first draw's)
bool same_run(const DrawRun &a, const DrawRun &b) {
    return a.state.texture == b.state.texture && a.state.flags == b.state.flags && a.state.src_factor == b.state.src_factor && a.state.dst_factor == b.state.dst_factor &&
           a.state.blend_op == b.state.blend_op && a.state.alpha_ref == b.state.alpha_ref && a.state.fog_color == b.state.fog_color && a.topology == b.topology &&
           a.mode == b.mode && a.sampler == b.sampler && a.filter == b.filter && a.wrap == b.wrap && a.sharp_width == b.sharp_width && a.sharp_height == b.sharp_height &&
           a.textured == b.textured && a.coverage == b.coverage && a.atmosphere == b.atmosphere && a.glow[0] == b.glow[0] && a.glow[1] == b.glow[1];
}

// Room for `more` items in a growing array holding `used`; false when it could not be made
template <typename T>
bool grow(T *&items, uint32_t &room, uint32_t used, uint32_t more) {
    if (used + more <= room) {
        return true;
    }
    uint32_t wanted = room < 1024u ? 1024u : room * 2u;
    while (wanted < used + more) {
        wanted *= 2u;
    }
    T *grown = static_cast<T *>(OT_SDL(SDL_malloc)(static_cast<size_t>(wanted) * sizeof(T)));
    if (grown == 0) {
        return false;
    }
    if (used != 0) {
        memcpy(grown, items, static_cast<size_t>(used) * sizeof(T));
    }
    OT_SDL(SDL_free)(items);
    items = grown;
    room = wanted;
    return true;
}

// 2026-12-19: a lit face (a window) laid on a wall in the same plane wins the depth test, so its glow does not flicker with the wall's (a New York window)
float run_depth_offset(const DrawRun &run) {
    const OtHalDrawState *state = &run.state;
    if (run.atmosphere && g_lit_watch && (state->flags & OT_HAL_DRAW_DEPTH_TEST) && state->texture != OT_HAL_INVALID_HANDLE && state->texture < kMaxTextures &&
        g_textures[state->texture].lit &&
        static_cast<int>((state->flags & OT_HAL_DRAW_ATMOSPHERE_CLASS_MASK) >> OT_HAL_ATMOSPHERE_CLASS_SHIFT) == OT_HAL_ATMOSPHERE_WORLD) {
        return (state->flags & OT_HAL_DRAW_DEPTH_GREATER) ? 1.0f : -1.0f;
    }
    return 0.0f;
}

// The depth pre-pass (2026-12-25). The game draws its world far to near, so a pixel is shaded once for each face behind it (4.9 times over the Bullring's floor, each
// time through the floodlights' loop: 30 ms a frame on a laptop's Intel graphics). Before the queue is replayed, the depth of its solid faces is drawn alone, in as few
// calls as their vertices are ranges; the replay's own depth test then drops the hidden pixels before they are shaded. The picture cannot change: the test passes at equal
// depth, so the last solid face at the nearest depth still wins, and what another draw (a blended one, an untested one) puts on a pixel that a solid face covers later was
// always lost under it. That holds only if the solid face is really drawn there, so a triangle that a cut-out drawn before it may hide stays out: the cut-out's soft edge
// is blended over what came before it, which must then be there (a fence before a wall that comes later in the game's order; the first version lost some of those pixels).
// A run with the other depth test ends the stretch.
// Whether every pixel a run draws has alpha 1
bool run_alpha_one(const DrawRun &run) { return (run.opaque || run.mode == 1) && (!run.textured || g_textures[run.state.texture].solid != 0); }

// Whether every pixel a run draws replaces what is there. The game's walls are blended by their alpha like everything else: they cover when that alpha is 1 at every texel
// and every vertex.
bool run_covers(const DrawRun &run) {
    const uint32_t flags = run.state.flags;
    if (run.topology != OT_HAL_TRIANGLES || run.coverage || run.soft != 0.0f) {
        return false;
    }
    const bool alpha_one = run_alpha_one(run);
    if ((flags & OT_HAL_DRAW_ALPHA_TEST) && !(alpha_one && run.state.alpha_ref < 255u)) {
        return false;
    }
    if (flags & OT_HAL_DRAW_BLEND) {
        const bool replaces = run.state.src_factor == OT_HAL_FACTOR_ONE && run.state.dst_factor == OT_HAL_FACTOR_ZERO;
        const bool covers = alpha_one && run.state.src_factor == OT_HAL_FACTOR_SRC_ALPHA && run.state.dst_factor == OT_HAL_FACTOR_INV_SRC_ALPHA;
        return run.state.blend_op == OT_HAL_BLEND_OP_ADD && (replaces || covers);
    }
    return true;
}

// ---- a draw joins an earlier run -----------------------------------------------------------------------------------------------------------------------------------------
// Four breaks in five between runs are a change of texture, back and forth between the few a street is made of, and a run costs a laptop's driver 4 us of the processor.
// A draw goes to the end of an earlier run with its state when that cannot be seen: every run it is moved before either touches none of its tiles, or is solid as the draw
// is and lies wholly behind it there (then the depth test gives the pixel to the draw whichever comes first). Cut-outs, glows and the 2D layer keep the game's order
// wherever they share a tile. Two solid draws in one tile (neighbours on an edge, mostly) are asked again face by face: the order shows only where their depths tie, so
// only where they overlap in one plane (faces_tie).
struct DrawCover {
    SolidFace face;
    uint64_t columns;
    int top, bottom;
    float farthest, nearest;
    bool solid;
};

uint32_t run_key(const DrawRun &run) {
    uint32_t key = run.state.texture * 2654435761u;
    key ^= run.state.flags * 40503u;
    return key ^ (run.state.src_factor << 8) ^ (run.state.dst_factor << 14) ^ (static_cast<uint32_t>(run.mode) << 20);
}

uint32_t run_slot(uint32_t key) { return (key ^ (key >> 10) ^ (key >> 20)) % kRunSlots; }

// Whether every pixel of this draw replaces what is behind it, by the depth test and at its vertices' own depth
bool draw_covers(const DrawRun &run) {
    const uint32_t needed = OT_HAL_DRAW_DEPTH_TEST | OT_HAL_DRAW_DEPTH_WRITE | OT_HAL_DRAW_DEPTH_GREATER | OT_HAL_DRAW_PERSPECTIVE;
    return (run.state.flags & needed) == needed && !(run.textured && g_textures[run.state.texture].pending != 0) && run_covers(run) && run_depth_offset(run) == 0.0f;
}

// The plane of a face's depth through its first three corners, and whether the rest lie in it
void face_plane(SolidFace &face, const OtHalVertex *v, uint32_t count) {
    face.flat = 0;
    if (count < 3 || count > 12) {
        return;
    }
    const float ax = v[1].x - v[0].x, ay = v[1].y - v[0].y, az = v[1].z - v[0].z;
    const float bx = v[2].x - v[0].x, by = v[2].y - v[0].y, bz = v[2].z - v[0].z;
    const float area = ax * by - ay * bx;
    if (!(area > 4.0f || area < -4.0f)) {
        return;   // a sliver: its plane would be a guess
    }
    face.plane[0] = (az * by - ay * bz) / area;
    face.plane[1] = (ax * bz - az * bx) / area;
    face.plane[2] = v[0].z - face.plane[0] * v[0].x - face.plane[1] * v[0].y;
    const float slack = face.from[3] * 1e-4f;
    for (uint32_t k = 3; k < count; ++k) {
        const float off = face.plane[0] * v[k].x + face.plane[1] * v[k].y + face.plane[2] - v[k].z;
        if (!(off <= slack && off >= -slack)) {
            return;
        }
    }
    face.flat = 1;
}

// Whether two solid draws share no pixel, or one lies wholly behind the other
inline bool faces_apart(const SolidFace &a, const SolidFace &b) {
#if defined(__SSE2__)
    const __m128 met = _mm_and_ps(_mm_cmplt_ps(_mm_loadu_ps(a.from), _mm_loadu_ps(b.to)), _mm_cmplt_ps(_mm_loadu_ps(b.from), _mm_loadu_ps(a.to)));
    return (_mm_movemask_ps(met) & 7) != 7;
#else
    return !(a.from[0] < b.to[0] && b.from[0] < a.to[0] && a.from[1] < b.to[1] && b.from[1] < a.to[1] && a.from[2] < b.to[2] && b.from[2] < a.to[2]);
#endif
}

// Whether the picture may depend on which of two solid draws that are not apart comes first: `a`, with these vertices, or `b`, in the queue
bool faces_tie(SolidFace &a, const OtHalVertex *vertices, uint32_t count, SolidFace &b) {
    const float left = a.from[0] > b.from[0] ? a.from[0] : b.from[0], right = a.to[0] < b.to[0] ? a.to[0] : b.to[0];
    const float top = a.from[1] > b.from[1] ? a.from[1] : b.from[1], bottom = a.to[1] < b.to[1] ? a.to[1] : b.to[1];
    if (a.flat < 0) {
        face_plane(a, vertices, count);
    }
    if (b.flat < 0) {
        face_plane(b, g_queue + b.first, b.count);
    }
    if (a.flat == 0 || b.flat == 0) {
        return true;
    }
    // how far apart the two planes are at the corners of where both may be: near nothing at all four, and they may tie over an area
    const float x = a.plane[0] - b.plane[0], y = a.plane[1] - b.plane[1], one = a.plane[2] - b.plane[2];
    const float near_enough = (a.from[3] < b.from[3] ? a.from[3] : b.from[3]) * 1e-4f;
    const float at[4] = {x * left + y * top + one, x * right + y * top + one, x * left + y * bottom + one, x * right + y * bottom + one};
    for (int k = 0; k < 4; ++k) {
        if (at[k] > near_enough || at[k] < -near_enough) {
            return false;
        }
    }
    return true;
}

// The least and the greatest x, y, z (and rhw) of a draw's vertices; false when one of them says nothing of where it is (behind the eye, not a number)
bool vertex_bounds(const OtHalVertex *v, uint32_t count, float lo[4], float hi[4]) {
#if defined(__SSE2__)
    __m128 least = _mm_loadu_ps(&v[0].x), most = least, bad = _mm_setzero_ps();
    for (uint32_t k = 0; k < count; ++k) {
        const __m128 at = _mm_loadu_ps(&v[k].x);
        bad = _mm_or_ps(bad, _mm_cmpneq_ps(_mm_sub_ps(at, at), _mm_setzero_ps()));
        least = _mm_min_ps(at, least);
        most = _mm_max_ps(at, most);
    }
    _mm_storeu_ps(lo, least);
    _mm_storeu_ps(hi, most);
    return _mm_movemask_ps(bad) == 0 && lo[3] > 0.0f;
#else
    bool good = true;
    memcpy(lo, &v[0].x, 4 * sizeof(float));
    memcpy(hi, &v[0].x, 4 * sizeof(float));
    for (uint32_t k = 0; k < count; ++k) {
        const float at[4] = {v[k].x, v[k].y, v[k].z, v[k].rhw};
        for (int axis = 0; axis < 4; ++axis) {
            good = good && at[axis] - at[axis] == 0.0f;
            lo[axis] = at[axis] < lo[axis] ? at[axis] : lo[axis];
            hi[axis] = at[axis] > hi[axis] ? at[axis] : hi[axis];
        }
    }
    return good && lo[3] > 0.0f;
#endif
}

void draw_cover(const DrawRun &run, const OtHalVertex *v, uint32_t count, DrawCover *out) {
    float lo[4], hi[4];
    const bool whole = !vertex_bounds(v, count, lo, hi);   // then it may be anywhere
    out->farthest = lo[2];
    out->nearest = hi[2];
    out->solid = !whole && draw_covers(run);
    if (out->solid && g_face_test != 0) {
        SolidFace &face = out->face;
        face.from[0] = lo[0];
        face.from[1] = lo[1];
        face.from[2] = lo[2];
        face.from[3] = hi[2];
        face.to[0] = hi[0];
        face.to[1] = hi[1];
        face.to[2] = hi[2] * 1.0001f + 1e-30f;   // never the farthest depth itself: two draws at depth 0 are not apart
        face.to[3] = 0.0f;
        face.flat = -1;
    }
    int from[2] = {0, 0}, to[2] = {kRunTiles - 1, kRunTiles - 1};
    const float size[2] = {static_cast<float>(g_mode.width), static_cast<float>(g_mode.height)};
    for (int axis = 0; axis < 2 && !whole; ++axis) {   // a pixel wider each way: the vertices sit at the pixels' corners
        const float first = (lo[axis] - 1.0f) / size[axis] * kRunTiles, last = (hi[axis] + 2.0f) / size[axis] * kRunTiles;
        from[axis] = !(first > 0.0f) ? 0 : first >= kRunTiles ? kRunTiles : static_cast<int>(first);
        to[axis] = !(last > 0.0f) ? -1 : last >= kRunTiles ? kRunTiles - 1 : static_cast<int>(last);
    }
    if (from[0] > to[0] || from[1] > to[1]) {   // outside the picture
        out->columns = 0;
        out->top = 0;
        out->bottom = -1;
        return;
    }
    out->columns = (~static_cast<uint64_t>(0) >> (kRunTiles - 1 - (to[0] - from[0]))) << from[0];
    out->top = from[1];
    out->bottom = to[1];
}

const int kMostFaces = 32;   // a draw that has asked this many starts a run: the search must cost less than the call

// The run this draw joins, or -1: a new one
int find_run(const DrawRun &run, DrawCover &cover, const OtHalVertex *vertices, uint32_t count, uint32_t key) {
    if (!run.open || g_run_count == 0) {
        return -1;
    }
    const int last = static_cast<int>(g_run_count) - 1;
    const int end = last - g_reach < 0 ? 0 : last - g_reach;
    // the last run with its state first, then whether the draw may be moved before those after it
    int found = static_cast<int>(g_run_slots[run_slot(key)]) - 1;
    while (found >= end && !(g_briefs[found].key == key && g_runs[found].open && same_run(g_runs[found], run))) {
        found = static_cast<int>(g_briefs[found].before) - 1;
    }
    if (found < end) {
        return -1;
    }
    int asked = 0;   // faces compared so far
    for (int index = last; index > found; --index) {
        const RunBrief &brief = g_briefs[index];
        const int top = cover.top > brief.top ? cover.top : brief.top;
        const int bottom = cover.bottom < brief.bottom ? cover.bottom : brief.bottom;
        const bool by_depth = cover.solid & brief.solid;
        if (((brief.columns & cover.columns) == 0) | (top > bottom) | (by_depth & (cover.farthest > brief.nearest_of_all * 1.0001f))) {   // one branch for the three
            continue;
        }
        const RunCover &other = g_covers[index];
        for (int row = top; row <= bottom; ++row) {
            if ((other.rows[row] & cover.columns) != 0 && !(by_depth && cover.farthest > other.nearest[row] * 1.0001f)) {
                if (!by_depth || g_face_test == 0) {
                    return -1;
                }
                for (uint32_t face = other.faces; face != 0; face = g_faces[face - 1].next) {
                    if (++asked > kMostFaces || (!faces_apart(cover.face, g_faces[face - 1]) && faces_tie(cover.face, vertices, count, g_faces[face - 1]))) {
                        return -1;
                    }
                }
                break;   // none of the run's faces ties with it, in any row
            }
        }
    }
    return found;
}

void cover_add(RunCover &run, RunBrief &brief, const DrawCover &draw) {
    if (draw.top > draw.bottom) {
        return;
    }
    if (brief.top > brief.bottom) {
        brief.top = static_cast<int16_t>(draw.top);
        brief.bottom = static_cast<int16_t>(draw.top - 1);
        brief.columns = 0;
        brief.nearest_of_all = draw.nearest;
    }
    while (brief.top > draw.top) {
        --brief.top;
        run.rows[brief.top] = 0;
        run.nearest[brief.top] = 0.0f;
    }
    while (brief.bottom < draw.bottom) {
        ++brief.bottom;
        run.rows[brief.bottom] = 0;
        run.nearest[brief.bottom] = 0.0f;
    }
    brief.columns |= draw.columns;
    brief.nearest_of_all = draw.nearest > brief.nearest_of_all ? draw.nearest : brief.nearest_of_all;
    for (int row = draw.top; row <= draw.bottom; ++row) {
        run.rows[row] |= draw.columns;
        run.nearest[row] = draw.nearest > run.nearest[row] ? draw.nearest : run.nearest[row];
    }
}

void face_add(RunCover &run, const DrawCover &draw, uint32_t first, uint32_t count) {
    if (draw.solid && g_face_test != 0) {
        g_faces[g_face_count] = draw.face;
        g_faces[g_face_count].first = first;
        g_faces[g_face_count].count = count;
        g_faces[g_face_count].next = run.faces;
        run.faces = ++g_face_count;
    }
}

bool grow_ranges() {
    const uint32_t room = g_depth_room == 0 ? 1024u : g_depth_room * 2u;
    GLint *firsts = static_cast<GLint *>(OT_SDL(SDL_malloc)(room * sizeof(GLint)));
    GLsizei *counts = static_cast<GLsizei *>(OT_SDL(SDL_malloc)(room * sizeof(GLsizei)));
    if (firsts == 0 || counts == 0) {
        OT_SDL(SDL_free)(firsts);
        OT_SDL(SDL_free)(counts);
        return false;
    }
    if (g_depth_room != 0) {
        memcpy(firsts, g_depth_firsts, g_depth_room * sizeof(GLint));
        memcpy(counts, g_depth_counts, g_depth_room * sizeof(GLsizei));
    }
    OT_SDL(SDL_free)(g_depth_firsts);
    OT_SDL(SDL_free)(g_depth_counts);
    g_depth_firsts = firsts;
    g_depth_counts = counts;
    g_depth_room = room;
    return true;
}

// The nearest depth a cut-out drawn so far has in each tile of the picture (depth_first)
const int kCutoutTiles = 32;
struct CutoutTiles {
    float nearest[kCutoutTiles][kCutoutTiles];
    bool any;
};

// The tiles a triangle's box touches, and its farthest and nearest depth (reversed: the farthest is the smallest)
void triangle_tiles(const OtHalVertex *v, int box[4], float *farthest, float *nearest) {
    float lo[4], hi[4];
    vertex_bounds(v, 3, lo, hi);
    *farthest = lo[2];
    *nearest = hi[2];
    const float size[2] = {static_cast<float>(g_mode.width), static_cast<float>(g_mode.height)};
    for (int axis = 0; axis < 2; ++axis) {   // a pixel wider each way: the vertices sit at the pixels' corners
        const float from = (lo[axis] - 1.0f) / size[axis] * kCutoutTiles, to = (hi[axis] + 2.0f) / size[axis] * kCutoutTiles;
        box[axis] = !(from > 0.0f) ? 0 : from >= kCutoutTiles ? kCutoutTiles : static_cast<int>(from);
        box[2 + axis] = !(to > 0.0f) ? -1 : to >= kCutoutTiles ? kCutoutTiles - 1 : static_cast<int>(to);
    }
}

// Draws it; false when there was nothing to draw first
bool depth_first(uint32_t runs, uint32_t base) {
    if (runs < 2) {
        return false;
    }
    static CutoutTiles tiles;
    if (tiles.any) {
        memset(&tiles, 0, sizeof(tiles));
    }
    float nearest_cutout = 0.0f;   // of all the tiles
    uint32_t ranges = 0, solid = 0;
    const uint32_t needed = OT_HAL_DRAW_DEPTH_TEST | OT_HAL_DRAW_DEPTH_WRITE | OT_HAL_DRAW_DEPTH_GREATER | OT_HAL_DRAW_PERSPECTIVE;
    for (uint32_t index = 0; index < runs; ++index) {
        const DrawRun &run = g_runs[index];
        const uint32_t flags = run.state.flags;
        if ((flags & OT_HAL_DRAW_DEPTH_TEST) && !(flags & OT_HAL_DRAW_DEPTH_GREATER)) {
            break;
        }
        if (!(flags & OT_HAL_DRAW_DEPTH_TEST) || !(flags & OT_HAL_DRAW_DEPTH_WRITE)) {
            continue;   // it hides nothing that comes after it
        }
        if (!run.solid) {
            uint32_t piece = g_covers[index].head - 1, passed = 0;   // the queue is in the draws' order: the vertices of the run's pieces, one after another
            for (uint32_t k = 0; k < run.count; k += 3) {
                int box[4];
                float farthest, nearest;
                if (run.topology == OT_HAL_TRIANGLES) {
                    if (k - passed >= g_pieces[piece].count) {
                        passed += g_pieces[piece].count;
                        piece = g_pieces[piece].next - 1;
                    }
                    triangle_tiles(g_queue + g_pieces[piece].first + (k - passed), box, &farthest, &nearest);
                } else {   // a strip or lines: anywhere, at any depth
                    box[0] = box[1] = 0;
                    box[2] = box[3] = kCutoutTiles - 1;
                    nearest = 2.0f;
                    k = run.count;
                }
                nearest_cutout = nearest > nearest_cutout ? nearest : nearest_cutout;
                for (int y = box[1]; y <= box[3]; ++y) {
                    for (int x = box[0]; x <= box[2]; ++x) {
                        tiles.nearest[y][x] = nearest > tiles.nearest[y][x] ? nearest : tiles.nearest[y][x];
                    }
                }
                tiles.any = true;
            }
            continue;
        }
        if ((flags & needed) != needed || run_depth_offset(run) != 0.0f) {
            continue;   // it covers, but not at the depth the pre-pass would give it
        }
        uint32_t piece = g_covers[index].head - 1, passed = 0;
        for (uint32_t k = run.first; k + 2 < run.first + run.count; k += 3) {
            if (!tiles.any) {   // the whole run
                const uint32_t whole = run.count - run.count % 3u;
                solid += whole / 3u;
                if (ranges != 0 && static_cast<uint32_t>(g_depth_firsts[ranges - 1]) + static_cast<uint32_t>(g_depth_counts[ranges - 1]) == run.first) {
                    g_depth_counts[ranges - 1] += static_cast<GLsizei>(whole);
                    break;
                }
                if (ranges == g_depth_room && !grow_ranges()) {
                    return false;
                }
                g_depth_firsts[ranges] = static_cast<GLint>(run.first);
                g_depth_counts[ranges++] = static_cast<GLsizei>(whole);
                break;
            }
            if (k - run.first - passed >= g_pieces[piece].count) {
                passed += g_pieces[piece].count;
                piece = g_pieces[piece].next - 1;
            }
            const OtHalVertex *const corners = g_queue + g_pieces[piece].first + (k - run.first - passed);
            if (!(corners[0].z > nearest_cutout && corners[1].z > nearest_cutout && corners[2].z > nearest_cutout)) {   // nearer than every cut-out: none hides it
                int box[4];
                float farthest, nearest;
                triangle_tiles(corners, box, &farthest, &nearest);
                bool hidden = false;
                for (int y = box[1]; y <= box[3] && !hidden; ++y) {
                    for (int x = box[0]; x <= box[2] && !hidden; ++x) {
                        hidden = tiles.nearest[y][x] >= farthest && tiles.nearest[y][x] > 0.0f;
                    }
                }
                if (hidden) {
                    continue;
                }
            }
            ++solid;
            if (ranges != 0 && static_cast<uint32_t>(g_depth_firsts[ranges - 1]) + static_cast<uint32_t>(g_depth_counts[ranges - 1]) == k) {
                g_depth_counts[ranges - 1] += 3;
                continue;
            }
            if (ranges == g_depth_room && !grow_ranges()) {
                return false;
            }
            g_depth_firsts[ranges] = static_cast<GLint>(k);
            g_depth_counts[ranges++] = 3;
        }
    }
    if (solid < 2) {
        return false;
    }
    if (g_depth_program == 0) {
        if (g_depth_tried) {
            return false;
        }
        g_depth_tried = true;
        g_depth_program = make_program(kVertexShader, kDepthOnlyFragmentShader);
        if (g_depth_program == 0) {
            printf("video: no depth pre-pass: %s\n", g_error);
            return false;
        }
        g_depth_u_target = gl.glGetUniformLocation(g_depth_program, "u_target");
    }
    gl.glUseProgram(g_depth_program);
    gl.glUniform4f(g_depth_u_target, static_cast<float>(g_mode.width), static_cast<float>(g_mode.height), 1.0f, 0.0f);
    if (g_coverage_state == 1) {   // it would take the alpha of a colour that is not written
        g_coverage_state = 0;
        gl.glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    gl.glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_POLYGON_OFFSET_FILL);
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_GEQUAL);
    gl.glDepthMask(GL_TRUE);
    for (uint32_t range = 0; range < ranges; ++range) {
        g_depth_firsts[range] += static_cast<GLint>(base);
    }
    gl.glMultiDrawArrays(GL_TRIANGLES, g_depth_firsts, g_depth_counts, static_cast<GLsizei>(ranges));
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glUseProgram(g_atmo_current ? g_atmo->name : g_program);   // the replay sets every other state again (replay_reset)
    return true;
}

// One queued run's GL state, set where it differs from what the replay set last (the calls draw_impl made for every draw before the runs)
void apply_run(const DrawRun &run, ReplayState &c) {
    const OtHalDrawState *state = &run.state;
    if (run.textured) {
        Texture &texture = g_textures[state->texture];
        if (!c.texture_known || c.texture != texture.name) {
            c.texture_known = true;
            c.texture = texture.name;
            gl.glBindTexture(GL_TEXTURE_2D, texture.name);
        }
        if (run.sampler >= 0) {
            if (!samplers_current()) {
                ensure_samplers();
                c.sampler_known = false;
            }
            const GLuint sampler = g_samplers[run.sampler];
            if (!g_sampler_bound || !c.sampler_known || c.sampler != sampler) {
                gl.glBindSampler(0, sampler);
                g_sampler_bound = true;
                c.sampler_known = true;
                c.sampler = sampler;
            }
        } else {
            if (g_sampler_bound) {
                gl.glBindSampler(0, 0);
                g_sampler_bound = false;
                c.sampler_known = true;
                c.sampler = 0;
            }
            if (texture.set_filter != run.filter) {
                texture.set_filter = run.filter;
                gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, run.filter);
                gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, run.filter);
            }
            if (texture.set_wrap != run.wrap) {
                texture.set_wrap = run.wrap;
                gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, run.wrap);
                gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, run.wrap);
            }
        }
    } else if (!c.texture_known) {
        // an untextured run first in the replay: what unit 0 holds may be a texture deleted since (then 0); the placeholder keeps the declared sampler valid
        c.texture_known = true;
        c.texture = blank_texture();
        gl.glBindTexture(GL_TEXTURE_2D, c.texture);
    }
    // a run of the atmosphere (a level's world, graded per pixel) is drawn with its own program, which stays current over the runs of such draws; a plain run makes the
    // plain one current again and sets the plain one's uniforms (each program keeps its own)
    if (!run.atmosphere) {
        leave_atmosphere();
        if (g_options.sharp_2d && (run.sharp_width != g_sharp_width || run.sharp_height != g_sharp_height)) {
            g_sharp_width = run.sharp_width;
            g_sharp_height = run.sharp_height;
            gl.glUniform2f(g_uniform_sharp, run.sharp_width, run.sharp_height);
        }
        uniform_int(g_uniform_mode, run.mode, c.plain_mode);
        const int perspective = (state->flags & OT_HAL_DRAW_PERSPECTIVE) ? 1 : 0;
        if (c.plain_perspective != perspective) {
            c.plain_perspective = perspective;
            gl.glUniform4f(g_uniform_target, static_cast<float>(g_mode.width), static_cast<float>(g_mode.height), perspective ? 1.0f : 0.0f, 0.0f);
        }
        uniform_int(g_uniform_flat, (state->flags & OT_HAL_DRAW_FLAT) ? 1 : 0, c.plain_flat);
        uniform_int(g_uniform_alpha_test, (state->flags & OT_HAL_DRAW_ALPHA_TEST) ? 1 : 0, c.plain_alpha_test);
        if (state->flags & OT_HAL_DRAW_ALPHA_TEST) {
            uniform_float(g_uniform_alpha_ref, state->alpha_ref / 255.0f, c.plain_alpha_ref);
        }
        if (g_glow_programs && (run.glow[0] != c.plain_glow[0] || run.glow[1] != c.plain_glow[1])) {
            c.plain_glow[0] = run.glow[0];
            c.plain_glow[1] = run.glow[1];
            gl.glUniform4f(g_uniform_glow, run.glow[0], run.glow[1], 0.0f, 0.0f);
        }
        if (g_soft_programs && run.soft != g_soft_current) {
            g_soft_current = run.soft;
            gl.glUniform1f(g_uniform_soft, run.soft);
        }
    }
    if (g_options.alpha_to_coverage && g_samples != 0) {
        if (g_coverage_state != (run.coverage ? 1 : 0)) {
            g_coverage_state = run.coverage ? 1 : 0;
            if (run.coverage) {
                gl.glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
            } else {
                gl.glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
            }
        }
        if (!run.atmosphere && g_plain_coverage != g_coverage_state) {   // the atmosphere's program takes its u_coverage with its runs (set_atmosphere_uniforms)
            g_plain_coverage = g_coverage_state;
            gl.glUniform1i(g_uniform_coverage, g_plain_coverage);
        }
    }
    if ((state->flags & OT_HAL_DRAW_BLEND) && !run.coverage && !run.solid) {   // a run that covers replaces what is there: no blend to read it for
        if (c.blend != 1) {
            c.blend = 1;
            gl.glEnable(GL_BLEND);
        }
        const GLenum source = gl_factor(state->src_factor);
        const GLenum destination = gl_factor(state->dst_factor);
        if (c.blend_src != source || c.blend_dst != destination) {
            c.blend_src = source;
            c.blend_dst = destination;
            gl.glBlendFuncSeparate(source, destination, source, destination);
        }
        const GLenum equation = state->blend_op == OT_HAL_BLEND_OP_SUBTRACT       ? GL_FUNC_SUBTRACT
                                : state->blend_op == OT_HAL_BLEND_OP_REV_SUBTRACT ? GL_FUNC_REVERSE_SUBTRACT
                                                                                  : GL_FUNC_ADD;
        if (c.blend_eq != equation) {
            c.blend_eq = equation;
            gl.glBlendEquation(equation);
        }
    } else if (c.blend != 0) {
        c.blend = 0;
        gl.glDisable(GL_BLEND);
    }
    if (state->flags & OT_HAL_DRAW_DEPTH_TEST) {
        if (c.depth_test != 1) {
            c.depth_test = 1;
            gl.glEnable(GL_DEPTH_TEST);
        }
        const GLenum function = (state->flags & OT_HAL_DRAW_DEPTH_GREATER) ? GL_GEQUAL : GL_LEQUAL;
        if (c.depth_func != function) {
            c.depth_func = function;
            gl.glDepthFunc(function);
        }
    } else if (c.depth_test != 0) {
        c.depth_test = 0;
        gl.glDisable(GL_DEPTH_TEST);
    }
    const int depth_mask = (state->flags & OT_HAL_DRAW_DEPTH_WRITE) ? 1 : 0;
    if (c.depth_mask != depth_mask) {
        c.depth_mask = depth_mask;
        gl.glDepthMask(depth_mask ? GL_TRUE : GL_FALSE);
    }
    const float depth_offset = run_depth_offset(run);
    if (c.depth_offset != depth_offset) {
        c.depth_offset = depth_offset;
        if (depth_offset == 0.0f) {
            gl.glDisable(GL_POLYGON_OFFSET_FILL);
        } else {
            gl.glEnable(GL_POLYGON_OFFSET_FILL);
            gl.glPolygonOffset(depth_offset, depth_offset * 8.0f);
        }
    }
    if (run.atmosphere) {
        const AtmoUse use = atmosphere_use(state);
        const int kind = g_atmo_kinds == 0 || use.surf != 0 ? kAtmoFull : use.sky != 0 ? kAtmoSky : use.lamps > 0 ? kAtmoLamps : kAtmoPlain;
        if (!g_atmo_current || g_atmo != g_atmo_programs + kind) {
            g_atmo = g_atmo_programs + kind;
            gl.glUseProgram(g_atmo->name);
            g_atmo_current = true;
            ++g_stats.program_switches;
        }
        set_atmosphere_uniforms(state, run.mode, run.coverage, run.solid && g_atmo->known_alpha_ref < 1.0f && run_alpha_one(run), use);
        if (g_glow_programs && (run.glow[0] != g_atmo->known_glow[0] || run.glow[1] != g_atmo->known_glow[1])) {
            g_atmo->known_glow[0] = run.glow[0];
            g_atmo->known_glow[1] = run.glow[1];
            gl.glUniform4f(g_atmo->glow, run.glow[0], run.glow[1], 0.0f, 0.0f);
        }
    }
}

// The FPS log's "draw parts" line (2026-12-26): where the draws' own time goes, on the machine that has the problem. A draw is timed one time in kPartEvery, so that the
// clock is not what is measured; a flush always.
const uint32_t kPartEvery = 16;
struct PartClock {
    uint64_t at;        // 0: not timing
    uint64_t clock;     // what one reading of the clock costs
    uint32_t flushes;
    uint64_t spent[4];
};

uint64_t part_ns(uint64_t ticks) {
    static const uint64_t frequency = OT_SDL(SDL_GetPerformanceFrequency)();
    return static_cast<uint64_t>(static_cast<double>(ticks) * 1e9 / static_cast<double>(frequency));
}

void parts_start(PartClock &c) {
    c.at = 0;
    if (g_options.time_draws == 1 && g_stats.draws % kPartEvery == 0) {
        const uint64_t before = OT_SDL(SDL_GetPerformanceCounter)();
        c.at = OT_SDL(SDL_GetPerformanceCounter)();
        c.clock = c.at - before;
        c.flushes = g_flushes;
    }
}

void parts_mark(PartClock &c, int part) {
    if (c.at != 0) {
        const uint64_t now = OT_SDL(SDL_GetPerformanceCounter)();
        const uint64_t spent = now - c.at;
        c.spent[part] = spent > c.clock ? spent - c.clock : 0;
        c.at = now;
    }
}

void parts_end(PartClock &c) {
    parts_mark(c, OT_HAL_SDL_PART_QUEUE);
    if (c.at != 0 && c.flushes == g_flushes) {   // a flush within the draw is in its own parts
        for (int part = 0; part < 4; ++part) {
            g_stats.part_ns[part] += part_ns(c.spent[part]) * kPartEvery;
        }
        g_stats.part_ns[OT_HAL_SDL_PART_CLOCK] += part_ns(c.clock) * kPartEvery;
    }
}

void flush_mark(uint64_t &at, int part) {
    if (at != 0) {
        const uint64_t now = OT_SDL(SDL_GetPerformanceCounter)();
        g_stats.part_ns[part] += part_ns(now - at);
        at = now;
    }
}

// The queued runs to the GPU, in the order they came: their vertices in one upload, then each run's state (only what changed) and one call
void flush_draws() {
    if (g_run_count == 0) {
        return;
    }
    show_held();
    if (g_queued_pending) {
        g_queued_pending = false;
        for (uint32_t index = 0; index < g_run_count; ++index) {
            if (g_runs[index].textured && g_textures[g_runs[index].state.texture].pending != 0) {
                Texture &texture = g_textures[g_runs[index].state.texture];
                pack_settle(g_runs[index].state.texture, texture);
                if (g_options.anisotropy > 0 && texture.mips_dirty) {   // the pack's file was not for it: its own texels need their chain
                    gl.glBindTexture(GL_TEXTURE_2D, texture.name);
                    build_mips(texture);
                    texture.mips_dirty = 0;
                    ++g_stats.mip_builds;
                }
            }
        }
    }
    ++g_flushes;
    uint64_t clock = g_options.time_draws == 1 ? OT_SDL(SDL_GetPerformanceCounter)() : 0;
    const uint32_t runs = g_run_count;
    memset(g_run_slots, 0, sizeof(g_run_slots));
    if (g_moved) {
        uint32_t at = 0;
        for (uint32_t index = 0; index < runs; ++index) {
            g_runs[index].first = at;
            at += g_runs[index].count;
        }
    }
    g_run_count = 0;
    g_piece_count = 0;
    g_face_count = 0;
    flush_mark(clock, OT_HAL_SDL_PART_ORDER);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    gl.glActiveTexture(GL_TEXTURE0);
    uint32_t base = 0;
    const bool uploaded = upload_queue(runs, &base);
    g_moved = false;
    if (!uploaded) {
        set_error("video: no memory for the draw queue");
        g_queued = 0;
        return;
    }
    flush_mark(clock, OT_HAL_SDL_PART_UPLOAD);
    g_queued = 0;
    bool behind = false;   // the sky, drawn first and untested over a depth just cleared, need not be shaded where the pre-pass has put a wall
    if (g_depth_first != 0) {
        for (uint32_t index = 0; index < runs; ++index) {
            g_runs[index].solid = run_covers(g_runs[index]);
        }
        const bool clean = g_depth_cleared[2] > 0 && g_scissor[0] >= g_depth_cleared[0] && g_scissor[1] >= g_depth_cleared[1] &&
                           g_scissor[0] + g_scissor[2] <= g_depth_cleared[0] + g_depth_cleared[2] && g_scissor[1] + g_scissor[3] <= g_depth_cleared[1] + g_depth_cleared[3];
        behind = depth_first(runs, base) && clean;
    }
    flush_mark(clock, OT_HAL_SDL_PART_DEPTH);
    bool wrote = behind;
    ReplayState c;
    replay_reset(c);
    for (uint32_t index = 0; index < runs; ++index) {
        const DrawRun &run = g_runs[index];
        apply_run(run, c);
        wrote = wrote || (run.state.flags & OT_HAL_DRAW_DEPTH_WRITE) != 0;
        if (behind) {
            if (run.state.flags & (OT_HAL_DRAW_DEPTH_TEST | OT_HAL_DRAW_DEPTH_WRITE)) {
                behind = false;
                gl.glDepthRange(0.0, 1.0);
            } else {   // drawn at the far end: it passes where the depth is still the clear's
                gl.glEnable(GL_DEPTH_TEST);
                gl.glDepthFunc(GL_GEQUAL);
                gl.glDepthRange(0.0, 0.0);
                c.depth_test = 1;
                c.depth_func = GL_GEQUAL;
            }
        }
        gl.glDrawArrays(gl_topology(run.topology), static_cast<GLint>(base + run.first), static_cast<GLsizei>(run.count));
        ++g_stats.gl_draws;
    }
    if (behind) {
        gl.glDepthRange(0.0, 1.0);
    }
    g_depth_cleared[2] = wrote ? 0 : g_depth_cleared[2];
    g_world_depth_fresh = g_world_depth_fresh && !wrote;
    flush_mark(clock, OT_HAL_SDL_PART_REPLAY);
}

// A draw of the game: its CPU side now (the occlusion's bookkeeping, a paletted re-upload, a mip chain, the sky band, the lamps), its GL state worked out, and its vertices
// queued: onto the last run when the state is the same, else as a new run (see DrawRun)
void draw_impl(const OtHalDrawState *state, uint32_t topology, const OtHalVertex *vertices, uint32_t count) {
    if (count == 0) {
        return;
    }
    PartClock parts = {};
    parts_start(parts);
    bool glow_world = false;   // E4: a world draw (the world pass's own test below)
    if (g_world_ready) {
        // the world pass: the world is what has a reciprocal depth other than 1; its occlusion is made before the 2D layer (HUD, menus) is drawn over it
        // A draw laid out in screen pixels (every rhw exactly 1) that tests depth against a real depth is part of the world too: the shattering glass of a level's
        // start is made of such polygons, drawn between the world's own. The 2D layer's draws test no depth, or sit at depth 0 (a sprite's).
        bool world_draw = false;
        bool any_z = false;
        for (uint32_t k = 0; k < count && !world_draw; ++k) {
            world_draw = vertices[k].rhw != 1.0f;
            any_z = any_z || vertices[k].z != 0.0f;
        }
        const bool flat_in_world = !world_draw && (state->flags & OT_HAL_DRAW_DEPTH_TEST) && any_z;
        if (g_debug_ready && world_draw && vertices[0].rhw > 0.0f && vertices[0].z > 0.0f && vertices[0].z < 0.99f) {
            g_near_over_focal = vertices[0].z / vertices[0].rhw;   // the debug view's scale (not under the game's 0.99 cap)
        }
        world_draw = world_draw || flat_in_world;
        glow_world = world_draw;
        if (world_draw) {
            if (!g_world_pending) {
                g_world_pending = true;
                g_world_rect[0] = g_scissor[0];
                g_world_rect[1] = g_scissor[1];
                g_world_rect[2] = g_scissor[0] + g_scissor[2];
                g_world_rect[3] = g_scissor[1] + g_scissor[3];
                g_stats.ao_late += g_world_after_pass ? 1u : 0u;
            } else {
                g_world_rect[0] = g_scissor[0] < g_world_rect[0] ? g_scissor[0] : g_world_rect[0];
                g_world_rect[1] = g_scissor[1] < g_world_rect[1] ? g_scissor[1] : g_world_rect[1];
                g_world_rect[2] = g_scissor[0] + g_scissor[2] > g_world_rect[2] ? g_scissor[0] + g_scissor[2] : g_world_rect[2];
                g_world_rect[3] = g_scissor[1] + g_scissor[3] > g_world_rect[3] ? g_scissor[1] + g_scissor[3] : g_world_rect[3];
            }
        } else if (g_world_pending && !(state->flags & OT_HAL_DRAW_BACKGROUND)) {   // the host's sky comes between a level's distant scenery and its world: no 2D layer yet
            world_pass_apply();   // the queued world draws are flushed first
        }
    }
    if (const uint32_t widened = widen_lines(topology, vertices, count)) {
        topology = OT_HAL_TRIANGLES;
        vertices = g_line_quads;
        count = widened;
    }
    DrawRun run;
    memset(&run, 0, sizeof(run));
    run.state = *state;
    run.sampler = -1;
    if ((state->flags & OT_HAL_DRAW_SOFT) && g_soft_ready) {
        // E9: the depth the world has so far, copied for the draw to read (it tests the live one): what is queued is drawn first
        flush_draws();
        copy_depth();
        gl.glEnable(GL_SCISSOR_TEST);
        gl.glActiveTexture(GL_TEXTURE1);
        gl.glBindTexture(GL_TEXTURE_2D, g_world_depth);
        gl.glActiveTexture(GL_TEXTURE0);
        run.soft = kSoftRange;
    }
    if (state->texture != OT_HAL_INVALID_HANDLE && state->texture < kMaxTextures &&
        g_textures[state->texture].name != 0) {
        Texture &texture = g_textures[state->texture];
        if (texture.pending != 0) {
            // a load's picture still being decoded: never drawn without it
            bool plain = texture.pending_plain && !g_options.texture_pack_log;
            if (plain && g_options.sharp_2d) {
                plain = false;   // a sharp 2D draw needs the picture's size
                for (uint32_t k = 0; k < count && !plain; ++k) {
                    plain = vertices[k].rhw != 1.0f;
                }
            }
            if (plain) {
                texture.cutout = 2;
            } else {
                pack_settle(state->texture, texture);
            }
        }
        run.textured = true;
        if (texture.indices != 0 && texture.palette < kMaxPalettes &&
            g_palettes[texture.palette].version != texture.palette_version) {
            flush_draws();   // the queued draws of this texture are of its old texels
            upload_indexed(texture);
            ++g_stats.indexed_uploads;
        }
        const bool picture = texture.replaced || texture.pending != 0;
        if (picture || (g_options.texture_pack_log && texture.hashed)) {
            // a 2D draw (every reciprocal depth exactly 1) that uses a picture from the pack: the HUD and the menus are meant to stay original, so the stats line counts these
            bool flat = true;
            for (uint32_t k = 0; k < count && flat; ++k) {
                flat = vertices[k].rhw == 1.0f;
            }
            g_stats.pack_flat_draws += (picture && flat) ? 1u : 0u;
            // texture_pack_log: how each hashed texture is used, once per upload and kind of draw, the play-time census (keys as the dump names them)
            const uint8_t bit = flat ? 1u : 2u;
            if (g_options.texture_pack_log && texture.hashed && !(texture.logged & bit)) {
                texture.logged |= bit;
                printf("video: pack use: %08x%08x %dx%d %s %s\n", static_cast<unsigned>(texture.key >> 32), static_cast<unsigned>(texture.key & 0xffffffffu), texture.width,
                       texture.height, texture.replaced ? "replaced" : "missed", flat ? "2d" : "world");
            }
        }
        const GLint filter = g_options.texture_filter == OT_HAL_SDL_FILTER_NEAREST  ? GL_NEAREST
                             : g_options.texture_filter == OT_HAL_SDL_FILTER_LINEAR ? GL_LINEAR
                             : (state->flags & OT_HAL_DRAW_FILTER)                  ? GL_LINEAR
                                                                                    : GL_NEAREST;
        const GLint wrap = (state->flags & OT_HAL_DRAW_WRAP) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        bool world = false;
        if (g_options.anisotropy > 0 || g_options.alpha_to_coverage || g_options.sharp_2d) {
            for (uint32_t k = 0; k < count && !world; ++k) {
                world = vertices[k].rhw != 1.0f;
            }
        }
        if (g_options.anisotropy > 0) {
            // A world draw (a vertex with a reciprocal depth other than 1: the 2D layer is laid out in screen pixels with every one exactly 1) that filters
            // samples the mip chain, built when the texture is first drawn after a change; everything else keeps the draw's own nearest or linear.
            if (!samplers_current()) {
                flush_draws();   // the queued draws keep the samplers they were worked out with
            }
            ensure_samplers();
            const bool mipped = world && filter == GL_LINEAR;
            if (mipped && texture.mips_dirty && texture.pending == 0) {
                if (texture.queued_in == g_flushes) {
                    flush_draws();   // the queued draws of this texture sample its old chain
                }
                gl.glActiveTexture(GL_TEXTURE0);
                gl.glBindTexture(GL_TEXTURE_2D, texture.name);   // build_mips works on the bound texture
                const uint64_t start = OT_SDL(SDL_GetPerformanceCounter)();
                build_mips(texture);
                texture.mips_dirty = 0;
                ++g_stats.mip_builds;
                g_mip_ticks += OT_SDL(SDL_GetPerformanceCounter)() - start;
                g_stats.mip_us = g_mip_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
            }
            run.sampler = (mipped ? 4 : filter == GL_LINEAR ? 2 : 0) + (wrap == GL_REPEAT ? 1 : 0);
        } else {
            run.filter = filter;
            run.wrap = wrap;
        }
        // alpha-to-coverage: a cut-out drawn as a world draw with plain alpha blending (the game never uses the alpha test: a fence is blended from its alpha bit)
        // and untinted alpha becomes coverage instead, which the multisampling antialiases
        if (g_options.alpha_to_coverage && g_samples != 0 && world && (state->flags & OT_HAL_DRAW_BLEND) && state->src_factor == OT_HAL_FACTOR_SRC_ALPHA &&
            state->dst_factor == OT_HAL_FACTOR_INV_SRC_ALPHA && !(state->flags & OT_HAL_DRAW_ALPHA_TEST)) {
            if (texture.cutout == 0) {
                gl.glActiveTexture(GL_TEXTURE0);
                gl.glBindTexture(GL_TEXTURE_2D, texture.name);   // is_cutout reads the bound texture
            }
            if (is_cutout(texture)) {
                run.coverage = true;
                for (uint32_t k = 0; k < count && run.coverage; ++k) {
                    run.coverage = (vertices[k].color >> 24) == 0xffu;
                }
            }
        }
        // the world pass reads the depth (distance haze, ambient occlusion): a cut-out (a tree's leaves, a fence) is a blended draw that tests the depth but does not
        // write it, so the pass took the distance of what is behind it and hazed the sky over the leaves. Its solid texels write the depth (its clear ones are discarded;
        // with alpha-to-coverage the coverage decides). Only whole-alpha draws: a cut-out the fog fades stays as it was. Without the world pass nothing changes.
        if (g_world_ready && (state->flags & OT_HAL_DRAW_BLEND) && state->src_factor == OT_HAL_FACTOR_SRC_ALPHA && state->dst_factor == OT_HAL_FACTOR_INV_SRC_ALPHA &&
            (state->flags & OT_HAL_DRAW_DEPTH_TEST) && !(state->flags & (OT_HAL_DRAW_DEPTH_WRITE | OT_HAL_DRAW_ALPHA_TEST))) {
            bool solid_world = count != 0;
            for (uint32_t k = 0; k < count && solid_world; ++k) {
                solid_world = vertices[k].rhw != 1.0f && (vertices[k].color >> 24) == 0xffu;
            }
            if (solid_world) {
                if (texture.cutout == 0) {
                    gl.glActiveTexture(GL_TEXTURE0);
                    gl.glBindTexture(GL_TEXTURE_2D, texture.name);   // is_cutout reads the bound texture
                }
                if (is_cutout(texture)) {
                    run.state.flags |= OT_HAL_DRAW_DEPTH_WRITE;
                    if (!run.coverage) {
                        run.state.flags |= OT_HAL_DRAW_ALPHA_TEST;
                        run.state.alpha_ref = 127;   // discards alpha below one half
                    }
                }
            }
        }
        // sharp 2D: a 2D draw (every reciprocal depth exactly 1) that filters keeps whole texels, blending only the last output pixel at each texel edge
        // (a replaced texture keeps its picture's texels: with the logical size it would snap back to the original's and throw the upscale away)
        if (g_options.sharp_2d && !world && filter == GL_LINEAR && texture.width > 0 && texture.height > 0) {
            run.sharp_width = static_cast<float>(texture.replaced ? texture.real_width : texture.width);
            run.sharp_height = static_cast<float>(texture.replaced ? texture.real_height : texture.height);
        }
        run.mode = (state->flags & OT_HAL_DRAW_MODULATE) ? ((state->flags & OT_HAL_DRAW_MODULATE_2X) ? 3 : 2) : 1;
    }
    run.atmosphere = (state->flags & OT_HAL_DRAW_ATMOSPHERE) != 0 && g_atmo_built && g_atmo_look_valid;
    // E4: what in the world gives off light. An additive world draw glows whole (the game's glows, sparks, beams); a lit texture its bright texels
    if (g_glow_ready && glow_world) {
        const bool additive = (state->flags & OT_HAL_DRAW_BLEND) && state->dst_factor == OT_HAL_FACTOR_ONE && state->blend_op == OT_HAL_BLEND_OP_ADD;
        run.glow[0] = additive ? 1.0f : 0.0f;
        run.glow[1] = run.textured && g_textures[state->texture].lit ? 1.0f : 0.0f;
    }
    // E4b: the host's sun, moon and stars (the W3 sky's list) are lights; the clouds drawn over them write no light, so they hide it
    if (g_glow_ready && (state->flags & OT_HAL_DRAW_SKY_LIGHT)) {
        run.glow[0] = -kGlowSkyLight;   // negative: only its brightest parts (the discs and the stars), not the sky's gradient, which the same list draws
    }
    const int cls = static_cast<int>((state->flags & OT_HAL_DRAW_ATMOSPHERE_CLASS_MASK) >> OT_HAL_ATMOSPHERE_CLASS_SHIFT);
    // a sky draw widens the band its own uniform shows (each one sees the draws before it and itself): it is a run of its own, drawn at once
    const bool sky = run.atmosphere && cls == OT_HAL_ATMOSPHERE_SKY && g_atmo_look.sky_horizon[3] > 0.5f && g_atmo_look.sky_horizon[3] < 1.5f && g_atmo_look.projection[0] > 0.0f;
    // with OT_GL_BATCH=0 every draw is drawn as it came, in its own call, at once
    const bool listed = g_batching == 1 && (topology == OT_HAL_TRIANGLES || topology == OT_HAL_TRIANGLE_FAN);
    run.topology = listed ? static_cast<uint32_t>(OT_HAL_TRIANGLES) : topology;
    run.open = listed && !sky;
    if (sky) {
        sky_band_add(topology, vertices, count);
    }
    if (run.atmosphere) {
        ++g_stats.atmo_draws;
        if (g_lit_watch && cls == OT_HAL_ATMOSPHERE_WORLD && state->texture != OT_HAL_INVALID_HANDLE && state->texture < kMaxTextures && g_textures[state->texture].lit) {
            g_lamp_trace_handle = state->texture;
            lit_harvest(g_textures[state->texture], topology, vertices, count);
            ++g_stats.lit_harvests;
        }
    }
    ++g_stats.draws;
    g_stats.vertices += count;
    const uint32_t queued = !listed                      ? count
                            : topology == OT_HAL_TRIANGLES ? count - count % 3u
                                                           : (count >= 3u ? (count - 2u) * 3u : 0u);
    run.opaque = true;
    for (uint32_t k = 0; k < count && run.opaque; ++k) {
        run.opaque = (vertices[k].color >> 24) == 0xffu;
    }
    if (queued == 0) {
        return;   // a fan of fewer than three vertices draws nothing
    }
    parts_mark(parts, OT_HAL_SDL_PART_STATE);
    DrawCover cover;
    draw_cover(run, vertices, count, &cover);
    parts_mark(parts, OT_HAL_SDL_PART_COVER);
    const uint32_t key = run_key(run);
    const int joined = find_run(run, cover, vertices, count, key);
    parts_mark(parts, OT_HAL_SDL_PART_SEARCH);
    if (!grow(g_queue, g_queue_room, g_queued, queued) || !grow(g_pieces, g_piece_room, g_piece_count, 1u) ||
        !grow(g_faces, g_face_room, g_face_count, 1u) ||
        (joined < 0 && (!grow(g_runs, g_run_room, g_run_count, 1u) || !grow(g_covers, g_cover_room, g_run_count, 1u) || !grow(g_briefs, g_brief_room, g_run_count, 1u)))) {
        set_error("video: no memory for the draw queue");
        return;
    }
    OtHalVertex *out = g_queue + g_queued;
    if (listed && topology == OT_HAL_TRIANGLE_FAN) {
        // triangle i of the fan as (i + 1, i + 2, 0): under the first vertex convention vertex i + 1 gives a flat draw its colour, and this is the order the driver cuts a fan in
        for (uint32_t i = 0; i + 2u < count; ++i) {
            *out++ = vertices[i + 1u];
            *out++ = vertices[i + 2u];
            *out++ = vertices[0];
        }
    } else {
        memcpy(out, vertices, static_cast<size_t>(queued) * sizeof(OtHalVertex));
    }
    if (run.textured) {
        g_textures[state->texture].queued_in = g_flushes;
        g_queued_pending = g_queued_pending || g_textures[state->texture].pending != 0;
    }
    if (joined >= 0) {
        RunCover &to = g_covers[joined];
        RunPiece &tail = g_pieces[to.tail - 1];
        g_runs[joined].count += queued;
        g_runs[joined].opaque = g_runs[joined].opaque && run.opaque;
        if (tail.first + tail.count == g_queued) {
            tail.count += queued;
        } else {
            const RunPiece piece = {g_queued, queued, 0};
            g_pieces[g_piece_count++] = piece;
            tail.next = to.tail = g_piece_count;
            g_moved = true;
        }
        g_briefs[joined].solid = g_briefs[joined].solid && cover.solid;
        cover_add(to, g_briefs[joined], cover);
        face_add(to, cover, g_queued, queued);
    } else {
        const RunPiece piece = {g_queued, queued, 0};
        g_pieces[g_piece_count++] = piece;
        RunCover &to = g_covers[g_run_count];
        RunBrief &brief = g_briefs[g_run_count];
        brief.top = 0;
        brief.bottom = -1;
        brief.columns = 0;
        brief.nearest_of_all = 0.0f;
        brief.solid = cover.solid;
        brief.key = key;
        uint32_t &slot = g_run_slots[run_slot(key)];
        brief.before = slot;
        slot = g_run_count + 1;
        to.head = to.tail = g_piece_count;
        cover_add(to, brief, cover);
        to.faces = 0;
        face_add(to, cover, g_queued, queued);
        run.first = g_queued;
        run.count = queued;
        g_runs[g_run_count++] = run;
    }
    g_queued += queued;
    parts_end(parts);
    if (sky || g_batching == 0) {
        flush_draws();   // the next sky draw widens the band this one is drawn with
    }
}

void OT_HAL_CALL video_draw(const OtHalDrawState *state, uint32_t topology, const OtHalVertex *vertices, uint32_t count) {
    draw_impl(state, topology, vertices, count);
}

void OT_HAL_CALL video_draw_sprite(const OtHalDrawState *state, const OtHalRect *source, const OtHalRect *target,
    uint32_t color) {
    if (state->texture == OT_HAL_INVALID_HANDLE || state->texture >= kMaxTextures) {
        return;
    }
    const Texture &texture = g_textures[state->texture];
    const float u0 = static_cast<float>(source->x) / texture.width;
    const float v0 = static_cast<float>(source->y) / texture.height;
    const float u1 = static_cast<float>(source->x + source->w) / texture.width;
    const float v1 = static_cast<float>(source->y + source->h) / texture.height;
    const float x0 = static_cast<float>(target->x) - 0.5f;
    const float y0 = static_cast<float>(target->y) - 0.5f;
    const float x1 = x0 + static_cast<float>(target->w);
    const float y1 = y0 + static_cast<float>(target->h);
    OtHalVertex quad[4] = {
        {x0, y0, 0.0f, 1.0f, color, 0xff000000u, u0, v0},
        {x1, y0, 0.0f, 1.0f, color, 0xff000000u, u1, v0},
        {x1, y1, 0.0f, 1.0f, color, 0xff000000u, u1, v1},
        {x0, y1, 0.0f, 1.0f, color, 0xff000000u, u0, v1},
    };
    video_draw(state, OT_HAL_TRIANGLE_FAN, quad, 4);
}

// Reads the shown rectangle of the window's back buffer (just drawn by the present) into g_shown_pixels, top row first, opaque
void read_shown_rectangle(int left, int bottom, int shown_width, int shown_height) {
    g_shown_width = 0;
    g_shown_height = 0;
    if (shown_width <= 0 || shown_height <= 0) {
        return;
    }
    const size_t count = static_cast<size_t>(shown_width) * static_cast<size_t>(shown_height);
    if (count > g_shown_capacity) {
        if (g_shown_pixels != 0) {
            OT_SDL(SDL_free)(g_shown_pixels);
        }
        g_shown_pixels = static_cast<uint32_t *>(OT_SDL(SDL_malloc)(count * 4u));
        g_shown_capacity = g_shown_pixels != 0 ? count : 0;
    }
    if (g_shown_pixels == 0) {
        return;
    }
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    gl.glReadPixels(left, bottom, shown_width, shown_height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, g_shown_pixels);
    // bottom row first from GL: turn it over, and make every pixel opaque (the window's alpha is whatever the driver gave it)
    for (int y = 0; y < shown_height / 2; ++y) {
        uint32_t *top = g_shown_pixels + static_cast<size_t>(y) * shown_width;
        uint32_t *end = g_shown_pixels + static_cast<size_t>(shown_height - 1 - y) * shown_width;
        for (int x = 0; x < shown_width; ++x) {
            const uint32_t swap = top[x];
            top[x] = end[x];
            end[x] = swap;
        }
    }
    for (size_t i = 0; i < count; ++i) {
        g_shown_pixels[i] |= 0xff000000u;
    }
    g_shown_width = shown_width;
    g_shown_height = shown_height;
}

// The overlay on the window's own picture, at the present's end (the scissor test is on, the program g_program, the vertex array g_vertex_array)
void draw_overlay(int left, int right, int top, int window_height) {
    if (g_overlay.rgba == 0) {
        return;
    }
    if (!g_overlay_tried) {
        g_overlay_tried = true;
        g_overlay_program = make_program(kPresentVertexShader, kOverlayFragmentShader);
        if (g_overlay_program == 0) {
            printf("video: no overlay: %s\n", g_error);
        } else {
            gl.glUseProgram(g_overlay_program);
            gl.glUniform1i(gl.glGetUniformLocation(g_overlay_program, "u_image"), 0);
            g_overlay_right = gl.glGetUniformLocation(g_overlay_program, "u_right");
            gl.glUseProgram(g_program);
            ensure_present_array();
            gl.glGenTextures(1, &g_overlay_texture);
        }
    }
    if (g_overlay_program == 0) {
        return;
    }
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, g_overlay_texture);
    if (g_overlay_serial != g_overlay.serial) {
        g_overlay_serial = g_overlay.serial;
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g_overlay.width, g_overlay.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_overlay.rgba);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glEnable(GL_BLEND);
    gl.glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.glBlendEquation(GL_FUNC_ADD);
    gl.glViewport(left + g_overlay.x, window_height - top - g_overlay.y - g_overlay.height, g_overlay.width, g_overlay.height);
    gl.glUseProgram(g_overlay_program);
    gl.glUniform1f(g_overlay_right, static_cast<float>(right));
    gl.glBindVertexArray(g_present_array);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(g_vertex_array);
    gl.glUseProgram(g_program);
    gl.glDisable(GL_BLEND);
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glViewport(0, 0, g_target_width, g_target_height);
}

void OT_HAL_CALL video_present(void) {
    show_held();
    flush_draws();
    leave_atmosphere();
    SDL_Window *window = ot_hal_sdl_window_get();
    int width = 0;
    int height = 0;
    if (window == 0) {
        return;
    }
    const uint64_t present_from = g_options.time_draws ? OT_SDL(SDL_GetPerformanceCounter)() : 0;
    if (!OT_SDL(SDL_GetWindowSizeInPixels)(window, &width, &height)) {
        OT_SDL(SDL_GetWindowSize)(window, &width, &height);
    }
    // Scale to the window keeping the frame's aspect ratio; black bars.
    int left = 0;
    int bottom = 0;
    int shown_width = 0;
    int shown_height = 0;
    shown_rectangle(width, height, &left, &bottom, &shown_width, &shown_height);
    world_pass_apply(); // a frame with no 2D layer after the world (the HUD hidden)
    if (!g_capturing) {
        gpu_present_start();
    }
    // alpha-to-coverage is left on when the frame's last draw was a cut-out (a frame with no 2D layer after the world, e.g. the HUD hidden): the present's own draw
    // (downsample, sharp) would take its alpha as coverage and draw nothing, a black window
    if (g_coverage_state == 1) {
        g_coverage_state = 0;
        g_plain_coverage = 0;
        gl.glUniform1i(g_uniform_coverage, 0);
        gl.glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    // likewise the sampler object of a world draw with texture detail on: its mipmapped minification would read the resolve texture (one level) as incomplete, black
    if (g_sampler_bound) {
        gl.glBindSampler(0, 0);
        g_sampler_bound = false;
    }
    GLuint source = resolved_target();
    GLuint source_texture = g_resolve_texture != 0 ? g_resolve_texture : g_color_texture;
    if (g_dither_fbo != 0 && source_texture != 0) {
        // the PlayStation dither: the resolved picture into the dithered copy, which is then what the present scales
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_dither_fbo);
        gl.glViewport(0, 0, g_target_width, g_target_height);
        gl.glDisable(GL_SCISSOR_TEST);
        gl.glDisable(GL_BLEND);
        gl.glDisable(GL_DEPTH_TEST);
        gl.glDepthMask(GL_FALSE);
        gl.glUseProgram(g_dither_program);
        gl.glUniform2i(g_dither_size, g_target_width, g_target_height);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, source_texture);
        gl.glBindVertexArray(g_present_array);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        gl.glBindVertexArray(g_vertex_array);
        gl.glUseProgram(g_program);
        source = g_dither_fbo;
        source_texture = g_dither_texture;
    }
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl.glDisable(GL_SCISSOR_TEST);
    if (shown_width != width || shown_height != height) {
        gl.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        gl.glClear(GL_COLOR_BUFFER_BIT);
    }
    const float ratio_x = shown_width > 0 ? static_cast<float>(g_target_width) / static_cast<float>(shown_width) : 1.0f;
    const float ratio_y = shown_height > 0 ? static_cast<float>(g_target_height) / static_cast<float>(shown_height) : 1.0f;
    if ((ratio_x > 1.001f || ratio_y > 1.001f) && g_options.present_filter != OT_HAL_SDL_PRESENT_NEAREST && g_downsample_program != 0 && source_texture != 0 && shown_width > 0 &&
        shown_height > 0) {
        // a target larger than the picture's rectangle: a box filter over each output pixel's footprint (it takes the place of every scaling but nearest, so the
        // launcher sends smooth at Native, the only size that is as large as the window or larger: the pixel looks never meet it)
        float taps_x = static_cast<float>(ceil(ratio_x - 0.001f));
        float taps_y = static_cast<float>(ceil(ratio_y - 0.001f));
        taps_x = taps_x < 1.0f ? 1.0f : (taps_x > 6.0f ? 6.0f : taps_x);
        taps_y = taps_y < 1.0f ? 1.0f : (taps_y > 6.0f ? 6.0f : taps_y);
        gl.glViewport(left, bottom, shown_width, shown_height);
        gl.glDisable(GL_BLEND);
        gl.glDisable(GL_DEPTH_TEST);
        gl.glDepthMask(GL_FALSE);
        gl.glUseProgram(g_downsample_program);
        gl.glUniform2f(g_downsample_source, static_cast<float>(g_target_width), static_cast<float>(g_target_height));
        gl.glUniform2f(g_downsample_ratio, ratio_x, ratio_y);
        gl.glUniform2f(g_downsample_taps, taps_x, taps_y);
        set_curve(g_downsample_program, shown_width, shown_height);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, source_texture);
        gl.glBindVertexArray(g_present_array);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        gl.glBindVertexArray(g_vertex_array);
        gl.glUseProgram(g_program);
        gl.glViewport(0, 0, g_target_width, g_target_height);
    } else if (g_options.present_filter == OT_HAL_SDL_PRESENT_CRT && ensure_crt_program() && source_texture != 0 && shown_width > 0 && shown_height > 0) {
        const float scale_x = static_cast<float>(shown_width) / static_cast<float>(g_target_width);
        const float scale_y = static_cast<float>(shown_height) / static_cast<float>(g_target_height);
        gl.glViewport(left, bottom, shown_width, shown_height);
        gl.glDisable(GL_BLEND);
        gl.glDisable(GL_DEPTH_TEST);
        gl.glDepthMask(GL_FALSE);
        gl.glUseProgram(g_crt_program);
        gl.glUniform2f(g_crt_source, static_cast<float>(g_target_width), static_cast<float>(g_target_height));
        gl.glUniform2f(g_crt_scale, scale_x, scale_y);
        gl.glUniform1f(g_crt_mask, scale_x >= 4.0f ? 1.0f : 0.0f);
        set_curve(g_crt_program, shown_width, shown_height);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, source_texture);
        gl.glBindVertexArray(g_present_array);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        gl.glBindVertexArray(g_vertex_array);
        gl.glUseProgram(g_program);
        gl.glViewport(0, 0, g_target_width, g_target_height);
    } else if (g_options.present_filter == OT_HAL_SDL_PRESENT_SHARP && g_present_program != 0 && source_texture != 0 && shown_width > 0 && shown_height > 0) {
        gl.glViewport(left, bottom, shown_width, shown_height);
        gl.glDisable(GL_BLEND);
        gl.glDisable(GL_DEPTH_TEST);
        gl.glDepthMask(GL_FALSE);
        gl.glUseProgram(g_present_program);
        gl.glUniform2f(g_present_source, static_cast<float>(g_target_width), static_cast<float>(g_target_height));
        gl.glUniform2f(g_present_scale, static_cast<float>(shown_width) / static_cast<float>(g_target_width),
            static_cast<float>(shown_height) / static_cast<float>(g_target_height));
        set_curve(g_present_program, shown_width, shown_height);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, source_texture);
        gl.glBindVertexArray(g_present_array);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        gl.glBindVertexArray(g_vertex_array);
        gl.glUseProgram(g_program);
        gl.glViewport(0, 0, g_target_width, g_target_height);
    } else if (g_options.crt_curve != 0 && ensure_plain_program() && source_texture != 0 && shown_width > 0 && shown_height > 0) {
        // the curved screen over a linear or nearest scaling
        gl.glViewport(left, bottom, shown_width, shown_height);
        gl.glDisable(GL_BLEND);
        gl.glDisable(GL_DEPTH_TEST);
        gl.glDepthMask(GL_FALSE);
        gl.glUseProgram(g_plain_program);
        gl.glUniform2f(g_plain_source, static_cast<float>(g_target_width), static_cast<float>(g_target_height));
        gl.glUniform1f(g_plain_nearest, g_options.present_filter == OT_HAL_SDL_PRESENT_NEAREST ? 1.0f : 0.0f);
        set_curve(g_plain_program, shown_width, shown_height);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, source_texture);
        gl.glBindVertexArray(g_present_array);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        gl.glBindVertexArray(g_vertex_array);
        gl.glUseProgram(g_program);
        gl.glViewport(0, 0, g_target_width, g_target_height);
    } else {
        gl.glBlitFramebuffer(0, 0, g_target_width, g_target_height, left, bottom, left + shown_width, bottom + shown_height, GL_COLOR_BUFFER_BIT,
            g_options.present_filter == OT_HAL_SDL_PRESENT_NEAREST ? GL_NEAREST : GL_LINEAR);
    }
    gl.glEnable(GL_SCISSOR_TEST);
    if (g_capturing) {
        // a capture draws the present and keeps what it drew: no swap (the next real present draws the back buffer again)
        read_shown_rectangle(left, bottom, shown_width, shown_height);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
        return;
    }
    draw_overlay(left, left + shown_width, height - bottom - shown_height, height);
    if (g_overlay.rgba != 0 && g_overlay.capture != 0) {
        read_shown_rectangle(left, bottom, shown_width, shown_height);
    }
    g_overlay.rgba = 0;
    if (g_options.time_draws) {
        gpu_frame_end();
        const uint64_t start = OT_SDL(SDL_GetPerformanceCounter)();
        g_present_ticks += start - present_from;
        g_stats.present_us = g_present_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
    }
    const uint32_t draws = g_stats.draws - g_hold_draws;
    g_hold_draws = g_stats.draws;
    if (g_hold_mesa && g_hold_wanted && draws >= opentony::kSwapHoldDraws && g_frame_creates < kHoldCreates) {
        gl.glFlush();   // Mesa's threads record and submit the frame meanwhile
        g_held_window = window;
        g_hold.held();
    } else {
        swap_window(window);
    }
    if (g_frame_creates >= kLoadCreates) {
        gl.glFinish();   // a load: the driver catches up now, with the picture shown (kLoadCreates)
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
}

int OT_HAL_CALL video_read_back(OtHalImage *image) {
    show_held();
    flush_draws();
    leave_atmosphere();
    if (g_read_back == 0) {
        return 0;
    }
    world_pass_apply();
    const int32_t width = g_target_width;
    const int32_t height = g_target_height;
    uint32_t *flipped = g_read_back + static_cast<size_t>(width) * height;
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, resolved_target());
    gl.glReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, g_read_back);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_framebuffer);
    for (int32_t y = 0; y < height; ++y) {
        memcpy(flipped + static_cast<size_t>(y) * width, g_read_back + static_cast<size_t>(height - 1 - y) * width,
            static_cast<size_t>(width) * 4u);
    }
    image->width = width;
    image->height = height;
    image->pitch = width * 4;
    image->format = OT_HAL_PIXEL_ARGB8888;
    image->pixels = flipped;
    return 1;
}

} // namespace

// The frame as the window shows it, for a screenshot: the present's own pass (the CRT scanlines, the curved screen, the dither) run once more over the frame
// in the render target, with no swap, and the shown rectangle read back at the window's resolution. 0 when none of those looks is on (read_back is the
// picture then), when there is no window or no frame yet.
extern "C" int ot_hal_sdl_video_gl_capture_shown(OtHalImage *image) {
    if (g_read_back == 0 || (g_options.present_filter != OT_HAL_SDL_PRESENT_CRT && g_options.crt_curve == 0 && g_options.psx_dither == 0)) {
        return 0;
    }
    g_capturing = true;
    video_present();
    g_capturing = false;
    if (g_shown_pixels == 0 || g_shown_width <= 0 || g_shown_height <= 0) {
        return 0;
    }
    image->width = g_shown_width;
    image->height = g_shown_height;
    image->pitch = g_shown_width * 4;
    image->format = OT_HAL_PIXEL_ARGB8888;
    image->pixels = g_shown_pixels;
    return 1;
}

extern "C" void ot_hal_sdl_video_gl_hold_swaps(int on) {
    g_hold_wanted = on != 0;
}

extern "C" int ot_hal_sdl_video_gl_before_wait(uint32_t microseconds) {
    if (g_held_window == 0 || !g_hold.fits(microseconds)) {
        return 0;
    }
    SDL_Window *window = g_held_window;
    g_held_window = 0;
    g_hold.shown_early(swap_window(window));
    return 1;
}

extern "C" int ot_hal_sdl_video_gl_show_held(void) {
    const int held = g_held_window != 0;
    show_held();
    return held;
}

extern "C" void ot_hal_sdl_video_gl_overlay(const OtHalOverlay *overlay) {
    if (overlay != 0) {
        g_overlay = *overlay;
    } else {
        g_overlay.rgba = 0;
    }
}

extern "C" int ot_hal_sdl_video_gl_overlay_shown(OtHalImage *image) {
    if (g_shown_pixels == 0 || g_shown_width <= 0 || g_shown_height <= 0) {
        return 0;
    }
    image->width = g_shown_width;
    image->height = g_shown_height;
    image->pitch = g_shown_width * 4;
    image->format = OT_HAL_PIXEL_ARGB8888;
    image->pixels = g_shown_pixels;
    return 1;
}

extern "C" void ot_hal_sdl_video_gl_shown_size(int32_t *width, int32_t *height) {
    int full_width = 0, full_height = 0, left = 0, bottom = 0;
    *width = *height = 0;
    SDL_Window *window = ot_hal_sdl_window_get();
    if (window == 0) {
        return;
    }
    if (!OT_SDL(SDL_GetWindowSizeInPixels)(window, &full_width, &full_height)) {
        OT_SDL(SDL_GetWindowSize)(window, &full_width, &full_height);
    }
    shown_rectangle(full_width, full_height, &left, &bottom, width, height);
}

extern "C" const OtHalVideoBackend ot_hal_sdl_video_gl = {
    "sdl-gl33",
    video_init,
    video_shutdown,
    video_set_mode,
    video_enumerate_modes,
    video_texture_create,
    video_texture_update,
    video_texture_destroy,
    video_palette_create,
    video_palette_update,
    video_palette_destroy,
    video_begin_frame,
    video_clear,
    video_set_viewport,
    video_set_scissor,
    video_draw,
    video_draw_sprite,
    video_present,
    video_read_back,
};

// enhancedlights.md L3: the confirmed lamps into the lamp texture (unit 4) and the grid (unit 5). The grid covers the lamps' pools on x/z, cells square, at most
// kLampGridMax a side and at least 64 units; a cell lists every lamp whose reach (a sphere, so its x/z circle) touches the cell, the 24 strongest at its centre when more do.
// A lamp's colour is baked here: the light the texture's bright texels have, a third of the way to white, warmed, with its kind's gain; the night's strength is the
// program's u_lamp_gain. Unit 0 stays the active one.
// A lamp's colour (up to 2.5: a bulb's gain) in 10 bits a channel and which of the three reaches it has in the top two
uint32_t lamp_pack(const float rgb[3], float reach) {
    uint32_t word = reach > kBulbReach ? 2u : reach > kLampReach ? 1u : 0u;
    for (int c = 2; c >= 0; --c) {
        const float level = rgb[c] < 0.0f ? 0.0f : rgb[c] > 2.5f ? 2.5f : rgb[c];
        word = (word << 10) | static_cast<uint32_t>(level * (1023.0f / 2.5f) + 0.5f);
    }
    return word;
}
inline float lamp_min(float a, float b) { return a < b ? a : b; }   // the VC6 headers of the 32-bit build have no fminf
inline float lamp_max(float a, float b) { return a > b ? a : b; }
void lamp_grid_upload() {
    g_lamp_grid_dirty = false;
    for (AtmoProgram &program : g_atmo_programs) {
        program.lamps_sent = ~0u;
    }
    static int index[kMaxLamps];
    int count = 0;
    float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
    float low = 1e30f, high = -1e30f;   // the heights the pools reach
    for (int k = 0; k < g_lamp_count; ++k) {
        if (!g_lamps[k].confirmed) {
            continue;   // not yet seen in one place long enough (or a moving light)
        }
        index[count++] = k;
        const float x = g_lamps[k].pos[0], z = g_lamps[k].pos[2], r = g_lamps[k].reach;
        lo[0] = lamp_min(lo[0], x - r);
        lo[1] = lamp_min(lo[1], z - r);
        hi[0] = lamp_max(hi[0], x + r);
        hi[1] = lamp_max(hi[1], z + r);
        low = lamp_min(low, g_lamps[k].pos[1] - r);
        high = lamp_max(high, g_lamps[k].pos[1] + r);
    }
    g_lamp_grid_lamps = 0;
    if (count == 0) {
        return;
    }
    float cell = lamp_max(hi[0] - lo[0], hi[1] - lo[1]) / static_cast<float>(kLampGridMax);
    cell = cell < 64.0f ? 64.0f : cell * 1.001f;
    const int gw = static_cast<int>((hi[0] - lo[0]) / cell) + 1, gh = static_cast<int>((hi[1] - lo[1]) / cell) + 1;
    low -= 1.0f;
    const float slab = (high + 1.0f - low) / static_cast<float>(kLampSlabs);
    const float warm[3] = {1.0f, 0.88f, 0.7f};
    static uint32_t data[kMaxLamps * 4];
    static float strength[kMaxLamps];
    static uint32_t word[kMaxLamps];   // each lamp's kind, in the order of `index`: a cell's list is in that order, so lamps of one kind follow each other
    for (int i = 0; i < count; ++i) {
        const Lamp &lamp = g_lamps[index[i]];
        const float gain = lamp.reach > kBulbReach ? 1.5f : lamp.reach > kLampReach ? 2.4f : 1.0f;   // a floodlight, a bulb: brighter than a window
        float rgb[3];
        for (int c = 0; c < 3; ++c) {
            rgb[c] = (lamp.rgb[c] * 0.7f + 0.27f) * warm[c] * gain;
        }
        const uint32_t kind = lamp_pack(rgb, lamp.reach);
        const int from = index[i];
        int at = i;
        for (; at > 0 && word[at - 1] > kind; --at) {
            word[at] = word[at - 1];
            strength[at] = strength[at - 1];
            index[at] = index[at - 1];
        }
        word[at] = kind;
        strength[at] = rgb[0] + rgb[1] + rgb[2];
        index[at] = from;
    }
    for (int i = 0; i < count; ++i) {
        memcpy(&data[i * 4], g_lamps[index[i]].pos, 3 * sizeof(float));
        data[i * 4 + 3] = word[i];
    }
    const size_t cells = static_cast<size_t>(gw) * static_cast<size_t>(gh);
    uint16_t *grid = static_cast<uint16_t *>(calloc(cells * kLampCellTexels * 4, sizeof(uint16_t)));
    float *score = static_cast<float *>(malloc(cells * kLampCellLamps * sizeof(float)));
    uint8_t *spans = static_cast<uint8_t *>(calloc(cells, 2));   // each cell's slabs that a pool reaches: 15 - the first, the last
    if (grid == nullptr || score == nullptr || spans == nullptr) {
        free(grid);
        free(score);
        free(spans);
        return;
    }
    int crowded = 0, most = 0;
    for (int i = 0; i < count; ++i) {
        const Lamp &lamp = g_lamps[index[i]];
        const float x = lamp.pos[0], z = lamp.pos[2], r = lamp.reach;
        const float bright = strength[i];
        const int x0 = static_cast<int>((x - r - lo[0]) / cell), x1 = static_cast<int>((x + r - lo[0]) / cell);
        const int z0 = static_cast<int>((z - r - lo[1]) / cell), z1 = static_cast<int>((z + r - lo[1]) / cell);
        for (int cz = z0 < 0 ? 0 : z0; cz <= z1 && cz < gh; ++cz) {
            for (int cx = x0 < 0 ? 0 : x0; cx <= x1 && cx < gw; ++cx) {
                // the circle against the cell: the cell's nearest point to the lamp
                const float ax = lo[0] + cx * cell, az = lo[1] + cz * cell;
                const float nx = lamp_min(lamp_max(x, ax), ax + cell) - x, nz = lamp_min(lamp_max(z, az), az + cell) - z;
                const float across = r * r - nx * nx - nz * nz;
                if (across <= 0.0f) {
                    continue;
                }
                const float mx = ax + 0.5f * cell - x, mz = az + 0.5f * cell - z;
                float f = 1.0f - sqrtf(mx * mx + mz * mz) / r;
                f = f < 0.0f ? 0.0f : f;
                const float s = bright * (f * f + 0.01f);
                const size_t c = static_cast<size_t>(cz) * gw + cx;
                const float half = sqrtf(across) + 1.0f;   // how far up and down the pool goes at the cell's nearest point; a unit more for the pixel's rounding
                const int bottom = static_cast<int>((lamp.pos[1] - half - low) / slab), top = static_cast<int>((lamp.pos[1] + half - low) / slab);
                const uint8_t from_top = static_cast<uint8_t>(kLampSlabs - 1 - (bottom < 0 ? 0 : bottom)), upto = static_cast<uint8_t>(top >= kLampSlabs ? kLampSlabs - 1 : top);
                spans[c * 2] = from_top > spans[c * 2] ? from_top : spans[c * 2];
                spans[c * 2 + 1] = upto > spans[c * 2 + 1] ? upto : spans[c * 2 + 1];
                uint16_t *list = grid + c * kLampCellTexels * 4;
                float *scores = score + c * kLampCellLamps;
                int n = static_cast<int>(list[0]);
                int slot = n;
                if (n == kLampCellLamps) {   // full: the weakest there gives way to a stronger one
                    ++crowded;
                    slot = 0;
                    for (int k = 1; k < n; ++k) {
                        slot = scores[k] < scores[slot] ? k : slot;
                    }
                    if (scores[slot] >= s) {
                        continue;
                    }
                } else {
                    list[0] = static_cast<uint16_t>(++n);
                    most = n > most ? n : most;
                }
                list[1 + slot] = static_cast<uint16_t>(i);
                scores[slot] = s;
            }
        }
    }
    for (size_t c = 0; c < cells; ++c) {
        uint16_t &head = grid[c * kLampCellTexels * 4];
        head = static_cast<uint16_t>(head | ((kLampSlabs - 1 - spans[c * 2]) << 8) | (spans[c * 2 + 1] << 12));
    }
    free(spans);
    free(score);
    if (g_lamp_data_texture == 0) {
        gl.glGenTextures(1, &g_lamp_data_texture);
        gl.glGenTextures(1, &g_lamp_grid_texture);
    }
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    const GLuint textures[2] = {g_lamp_data_texture, g_lamp_grid_texture};
    for (int t = 0; t < 2; ++t) {
        gl.glActiveTexture(t == 0 ? GL_TEXTURE4 : GL_TEXTURE5);
        gl.glBindTexture(GL_TEXTURE_2D, textures[t]);
        if (t == 0) {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32UI, count, 1, 0, GL_RGBA_INTEGER, GL_UNSIGNED_INT, data);
        } else {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16UI, gw * kLampCellTexels, gh, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, grid);
        }
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.glActiveTexture(GL_TEXTURE0);
    free(grid);
    g_lamp_at[0] = lo[0];
    g_lamp_at[1] = lo[1];
    g_lamp_at[2] = 1.0f / cell;
    g_lamp_at[3] = 0.0f;
    g_lamp_box[0] = low;
    g_lamp_box[1] = 1.0f / slab;
    g_lamp_box[2] = static_cast<float>(gw);
    g_lamp_box[3] = static_cast<float>(gh);
    g_lamp_grid_lamps = count;
    printf("video: lamp grid of level %d: %d lamps, %dx%d cells of %.0f, at most %d a cell%s\n", static_cast<int>(g_lamp_level), count, gw, gh, cell, most,
           crowded > 0 ? " (some cells crowded: the strongest kept)" : "");
}

// The grade of the scene about to be drawn (video.h, OtHalAtmosphere): the first call builds the atmosphere program, which only draws that carry
// OT_HAL_DRAW_ATMOSPHERE use. Never called, the backend is what it was.
extern "C" void ot_hal_sdl_video_gl_atmosphere(const OtHalAtmosphere *look) {
    flush_draws();   // the queued draws are of the scene before
    leave_atmosphere();
    if (look == 0 || !build_atmosphere_program()) {
        return;
    }
    g_atmo_look = *look;
    ++g_atmo_scene_serial;   // a new camera and lamp lists: sent again at the next draw that uses them
    g_atmo_scene_serial = g_atmo_scene_serial == ~0u ? 0u : g_atmo_scene_serial;
    g_atmo_look_valid = true;
    if (look->level != g_sky_level) {
        g_sky_level = look->level;
        for (int bin = 0; bin < kSkyBins; ++bin) {
            g_sky_band[bin * 2] = 10.0f;      // not seen: lowest above highest
            g_sky_band[bin * 2 + 1] = -10.0f;
        }
    }
    if (!g_lit_watch) {
        g_lamps_shown = 0;
        return;
    }
    // the lamps of this level (a new level forgets the last one's); every confirmed one lights (L3: through the grid)
    if (look->level != g_lamp_level) {
        g_lamp_level = look->level;
        lamps_from_table();   // the level's table, if it came; else none yet
    }
    g_lamps_shown = 0;
    if (look->lit[3] <= 0.0f || look->projection[0] <= 0.0f) {
        return;
    }
    if (g_lamp_grid_dirty) {
        lamp_grid_upload();   // the draws before were flushed above
    }
    g_lamps_shown = g_lamp_grid_lamps;
}

// W6: the level's cover map (video.h, OtHalCover) into a float texture on unit 2 (the heights as they are; 32767 none), read by the atmosphere program with texelFetch. Unit 0
// stays the active one.
// The Graphical Enhancements' look of the view about to be drawn (video.h, OtHalLook): the world drawn so far is the view before, so its passes run first with its own look
extern "C" void ot_hal_sdl_video_gl_look(const OtHalLook *look) {
    if (look == 0) {
        return;
    }
    if (g_world_pending) {
        world_pass_apply();   // flushes the queued draws first
    }
    g_look = *look;
    g_look_valid = true;
}

extern "C" void ot_hal_sdl_video_gl_cover(const OtHalCover *cover) {
    if (cover == 0 || cover->top == 0 || cover->width <= 0 || cover->height <= 0 || !(cover->cell > 0.0f)) {
        return;
    }
    GLint largest = 0;
    gl.glGetIntegerv(GL_MAX_TEXTURE_SIZE, &largest);
    if (cover->width > largest || cover->height > largest) {
        fprintf(stderr, "video: cover map %dx%d is larger than the textures can be (%d): no wet ground or snow\n", static_cast<int>(cover->width), static_cast<int>(cover->height),
                static_cast<int>(largest));
        return;
    }
    flush_draws();   // the queued draws are of the map before
    const size_t count = static_cast<size_t>(cover->width) * static_cast<size_t>(cover->height);
    float *heights = static_cast<float *>(malloc(count * sizeof(float)));
    if (heights == 0) {
        return;
    }
    for (size_t k = 0; k < count; ++k) {
        heights[k] = static_cast<float>(cover->top[k]);
    }
    if (g_cover_texture == 0) {
        gl.glGenTextures(1, &g_cover_texture);
    }
    gl.glActiveTexture(GL_TEXTURE2);
    gl.glBindTexture(GL_TEXTURE_2D, g_cover_texture);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, cover->width, cover->height, 0, GL_RED, GL_FLOAT, heights);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glActiveTexture(GL_TEXTURE0);
    free(heights);
    g_cover_level = cover->level;
    g_cover_at[0] = cover->min_x;
    g_cover_at[1] = cover->min_z;
    g_cover_at[2] = 1.0f / cover->cell;
    g_cover_at[3] = kCoverRoof;
    for (AtmoProgram &program : g_atmo_programs) {
        program.surface_sent = ~0u;
    }
    printf("video: cover map of level %d, %dx%d cells of %.0f\n", static_cast<int>(cover->level), static_cast<int>(cover->width), static_cast<int>(cover->height), cover->cell);
}

// The list of lit textures is on (weather.md, W4): `overrides` is the text of the player's Config\Atmosphere\lit_textures.txt (`+<key>` or `-<key>` a line, `#` a comment; 0 = no file).
// Called before the first texture is uploaded; never called, no texture is looked at.
// enhancedlights.md L1: whether a texture is a lamp and what light it throws (the lit list's answer for the texels it was last uploaded with): 0 not lit, else
// 1 + its lit_kind; rgb_reach gets the light's colour and the reach of its pool. Only meaningful with the lit list on (ot_hal_sdl_video_gl_lit_textures).
extern "C" int ot_hal_sdl_video_gl_texture_lit(uint32_t handle, float *rgb_reach) {
    if (handle == 0 || handle >= kMaxTextures || g_textures[handle].name == 0 || !g_textures[handle].lit) {
        return 0;
    }
    const Texture &texture = g_textures[handle];
    for (int c = 0; c < 3; ++c) {
        rgb_reach[c] = texture.lit_rgb[c];
    }
    rgb_reach[3] = texture.lit_kind == 3 ? (texture.flood ? kFloodReach : kBulbReach) : kLampReach;
    return 1 + texture.lit_kind;
}

// enhancedlights.md L2: the level's lamp table (sdl_video.h)
extern "C" void ot_hal_sdl_video_gl_lamps(const OtHalLamps *lamps) {
    if (lamps == nullptr) {
        return;
    }
    const uint32_t count = lamps->lamp == nullptr ? 0u : lamps->count;
    g_lamp_table_count = count > static_cast<uint32_t>(kMaxTableLamps) ? kMaxTableLamps : static_cast<int>(count);
    for (int k = 0; k < g_lamp_table_count; ++k) {
        g_lamp_table[k] = lamps->lamp[k];
    }
    g_lamp_table_level = lamps->level;
    printf("video: lamp table of level %d: %u lamps%s\n", static_cast<int>(lamps->level), count, count > static_cast<uint32_t>(kMaxTableLamps) ? " (cut to the list's half)" : "");
    if (g_lamp_table_level == g_lamp_level) {
        lamps_from_table();   // the level is up already: what was found so far is found again where the table does not cover it
    }
}

extern "C" void ot_hal_sdl_video_gl_lit_textures(const char *overrides) {
    flush_draws();
    g_lit_watch = true;
    g_lit_override_count = 0;
    for (const char *at = overrides; at != 0 && *at != '\0';) {
        while (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n') {
            ++at;
        }
        if ((*at == '+' || *at == '-') && g_lit_override_count < kMaxLitOverrides) {
            const int8_t sign = *at == '+' ? 1 : -1;
            ++at;
            uint64_t key = 0;
            int digits = 0;
            while ((*at >= '0' && *at <= '9') || (*at >= 'a' && *at <= 'f') || (*at >= 'A' && *at <= 'F')) {
                const int d = *at <= '9' ? *at - '0' : (*at | 0x20) - 'a' + 10;
                key = (key << 4) | static_cast<uint64_t>(d);
                ++digits;
                ++at;
            }
            while (*at == ' ' || *at == '\t') {
                ++at;
            }
            const uint8_t kind = (strncmp(at, "pane", 4) == 0)     ? 1
                                 : (strncmp(at, "beam", 4) == 0)   ? 2
                                 : (strncmp(at, "lamp", 4) == 0)   ? 3   // E4b: a warm lamp or window
                                 : (strncmp(at, "steady", 6) == 0) ? 4   // E4b: on at every hour
                                 : (strncmp(at, "bulb", 4) == 0)   ? 5   // a street lamp's bulb: warm at night, its paint by day, a wider pool
                                                                   : 0;
            if (digits == 16) {
                g_lit_override_key[g_lit_override_count] = key;
                g_lit_override_sign[g_lit_override_count] = sign;
                g_lit_override_kind[g_lit_override_count] = kind;
                ++g_lit_override_count;
            }
        }
        while (*at != '\0' && *at != '\n') {
            ++at;
        }
    }
}

extern "C" void ot_hal_sdl_video_gl_hints(void) {
    OT_SDL(SDL_GL_SetAttribute)(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    OT_SDL(SDL_GL_SetAttribute)(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    OT_SDL(SDL_GL_SetAttribute)(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    OT_SDL(SDL_GL_SetAttribute)(SDL_GL_DOUBLEBUFFER, 1);
}

extern "C" void ot_hal_sdl_video_gl_options(const OtHalSdlVideoOptions *options) {
    flush_draws();   // the queued draws were worked out with the options before
    char pack[sizeof(g_pack_dir)];
    size_t used = 0;
    for (const char *from = options->texture_pack; from != 0 && *from != '\0' && used + 1 < sizeof(pack); ++from) {
        pack[used++] = *from;
    }
    pack[used] = '\0';
    if (strcmp(pack, g_pack_dir) != 0) {
        pack_worker_stop();   // pictures of the folder before
        memcpy(g_pack_dir, pack, sizeof(pack));
        g_pack_scanned = false; // a folder is read at the first upload that could use it
    }
    g_options = *options;
    g_options.texture_pack = g_pack_dir;
}

extern "C" void ot_hal_sdl_video_gl_target(int32_t *width, int32_t *height, int32_t *samples) {
    *width = g_target_width != 0 ? g_target_width : g_mode.width;
    *height = g_target_height != 0 ? g_target_height : g_mode.height;
    *samples = g_samples;
}

extern "C" int32_t ot_hal_sdl_video_gl_supersample(void) {
    return g_supersample_used;
}

extern "C" const char *ot_hal_sdl_video_error(void) {
    return g_error;
}

extern "C" const OtHalVideoStats *ot_hal_sdl_video_stats(void) {
    g_stats.shader_us = g_shader_ticks * 1000000u / OT_SDL(SDL_GetPerformanceFrequency)();
    return &g_stats;
}

extern "C" int ot_hal_sdl_video_gl_memory(int32_t *total_mb, int32_t *free_mb, int32_t *evictions, int32_t *evicted_mb) {
    *total_mb = *free_mb = *evictions = *evicted_mb = -1;
    if (g_context == 0 || g_memory_kind == 0) {
        return 0;
    }
    GLint kb[4] = {0, 0, 0, 0};
    if (g_memory_kind == 1) {
        gl.glGetIntegerv(0x9047 /* GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX */, kb);
        *total_mb = kb[0] / 1024;
        gl.glGetIntegerv(0x9049 /* GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX */, kb);
        *free_mb = kb[0] / 1024;
        gl.glGetIntegerv(0x904A /* GPU_MEMORY_INFO_EVICTION_COUNT_NVX */, kb);
        *evictions = kb[0];
        gl.glGetIntegerv(0x904B /* GPU_MEMORY_INFO_EVICTED_MEMORY_NVX */, kb);
        *evicted_mb = kb[0] / 1024;
    } else {
        gl.glGetIntegerv(0x87FC /* TEXTURE_FREE_MEMORY_ATI */, kb);
        *free_mb = kb[0] / 1024;
    }
    gl.glGetError();
    return g_memory_kind;
}

extern "C" int ot_hal_sdl_video_gl_driver_message(char *text, int capacity) {
    if (g_driver_lock == 0 || capacity <= 0) {
        return 0;
    }
    OT_SDL(SDL_LockMutex)(g_driver_lock);
    const int got = g_driver_queued > 0 ? 1 : 0;
    if (got) {
        int used = 0;
        text[0] = '\0';
        append_text(text, &used, capacity, g_driver_queue[0], -1);
        for (int k = 1; k < g_driver_queued; ++k) {
            memcpy(g_driver_queue[k - 1], g_driver_queue[k], kDriverText);
        }
        --g_driver_queued;
    }
    OT_SDL(SDL_UnlockMutex)(g_driver_lock);
    return got;
}
