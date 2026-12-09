// TEMPORARY pixel probe (not for commit): OT_PIXEL_PROBE="x,y;x,y" OT_PIXEL_PROBE_FRAMES="a-b"
int g_probe_state = -1; int g_probe_n = 0; float g_probe_xy[16][2]; uint32_t g_probe_from = 0, g_probe_to = 0, g_probe_frame = 0;
void probe_init() {
    g_probe_state = 0;
    const char *p = getenv("OT_PIXEL_PROBE"); if (!p) return;
    while (*p && g_probe_n < 16) { float x, y; int used = 0; if (sscanf(p, "%f,%f%n", &x, &y, &used) != 2) break; g_probe_xy[g_probe_n][0] = x; g_probe_xy[g_probe_n][1] = y; ++g_probe_n; p += used; while (*p == ';') ++p; }
    const char *f = getenv("OT_PIXEL_PROBE_FRAMES"); unsigned a = 0, b = 0xffffffffu; if (f) sscanf(f, "%u-%u", &a, &b); g_probe_from = a; g_probe_to = b;
    g_probe_state = g_probe_n > 0 ? 1 : 0;
}
static bool probe_in(const OtHalVertex &a, const OtHalVertex &b, const OtHalVertex &c, float x, float y) {
    float d1 = (x - b.x) * (a.y - b.y) - (a.x - b.x) * (y - b.y);
    float d2 = (x - c.x) * (b.y - c.y) - (b.x - c.x) * (y - c.y);
    float d3 = (x - a.x) * (c.y - a.y) - (c.x - a.x) * (y - a.y);
    bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}
void probe_draw(const OtHalDrawState *state, uint32_t topology, const OtHalVertex *v, uint32_t count) {
    if (g_probe_state < 0) probe_init();
    if (g_probe_state != 1 || g_probe_frame < g_probe_from || g_probe_frame > g_probe_to || count < 3) return;
    for (int i = 0; i < g_probe_n; ++i) {
        const float x = g_probe_xy[i][0], y = g_probe_xy[i][1];
        bool hit = false;
        for (uint32_t t = 0; t + 2 < count && !hit; ++t) {
            if (topology == OT_HAL_TRIANGLE_FAN) { hit = probe_in(v[0], v[t + 1], v[t + 2], x, y); }
            else if (topology == OT_HAL_TRIANGLES) { if (t % 3 == 0) hit = probe_in(v[t], v[t + 1], v[t + 2], x, y); }
            else if (topology == OT_HAL_TRIANGLE_STRIP) { hit = probe_in(v[t], v[t + 1], v[t + 2], x, y); }
        }
        if (!hit) continue;
        unsigned long long key = 0; int lit = 0;
        if (state->texture != OT_HAL_INVALID_HANDLE && state->texture < kMaxTextures) { key = g_textures[state->texture].key; lit = g_textures[state->texture].lit; }
        printf("probe f=%u p=%d key=%016llx tex=%d flags=%08x blend=%d/%d/%d z=%.4f c=%08x lit=%d\n", g_probe_frame, i, key, (int)(state->texture == OT_HAL_INVALID_HANDLE ? -1 : (int)state->texture), state->flags, state->src_factor, state->dst_factor, state->blend_op, v[0].z, v[0].color, lit);
    }
}
