// VDP1 can still be reading the lower rows when the SH-2 uploads a new texture.
// Interpolated host pictures use a local cursor and finish drawing immediately.
#define TERRA_RASTER_ROWS 1
struct QuadRows {
    Cmd command{};
    Edge left{}, right{};
    TexStep texture_rows{};
    int first_texel = 0, last_texel = 0, remaining = 0;

    void draw_row() {
        Vtx start = left.vertex(), end = right.vertex();
        start.t = first_texel;
        end.t = last_texel;
        const int row = command.textured ? texture_rows.prestep() : 0;
        raster_line(command, start, end, true, row, remaining == 1);
        left.step();
        right.step();
        --remaining;
        if (g_draw_steps >= kDrawSteps) remaining = 0;
    }
};

QuadRows pending_quad;
bool defer_sprite_rows = false;

void save_edge(State& state, Edge& edge) {
    state(edge.d_error), state(edge.d_error_inc), state(edge.d_error_adj), state(edge.d_error_cmp);
    state(edge.x), state(edge.x_inc), state(edge.x_error), state(edge.x_error_inc);
    state(edge.x_error_adj), state(edge.x_error_cmp);
    state(edge.y), state(edge.y_inc), state(edge.y_error), state(edge.y_error_inc);
    state(edge.y_error_adj), state(edge.y_error_cmp);
    state(edge.gouraud);
    if (edge.gouraud) {
        Shade& shade = edge.g;
        state(shade.g), state(shade.intinc), state(shade.ginc);
        state(shade.error), state(shade.error_inc), state(shade.error_adj);
    }
}

void quad_state(State& state) {
    if (state.loading && state.pos == state.data.size()) {
        pending_quad.remaining = 0;
        return;
    }
    QuadRows& quad = pending_quad;
    state(quad.remaining);
    if (quad.remaining < 0 || quad.remaining > 4096) state_fail("invalid VDP1 row count");
    if (!quad.remaining) return;
    // The lookup table and Gouraud colours were latched when the command started.
    Cmd& cmd = quad.command;
    state(cmd.ctrl), state(cmd.pmod), state(cmd.colr), state(cmd.srca);
    state(cmd.w), state(cmd.h), state(cmd.cmode), state(cmd.ccb);
    state(cmd.textured), state(cmd.spd), state(cmd.ecd), state(cmd.mesh);
    state(cmd.clip), state(cmd.outside), state(cmd.mon), state(cmd.gouraud);
    state(cmd.hflip), state(cmd.vflip), state(cmd.lut);
    for (Rgb& colour : cmd.g) {
        state(colour.r), state(colour.g), state(colour.b);
    }
    state(quad.first_texel), state(quad.last_texel);
    save_edge(state, quad.left);
    save_edge(state, quad.right);
    TexStep& rows = quad.texture_rows;
    state(rows.t), state(rows.tinc), state(rows.error), state(rows.error_inc), state(rows.error_adj);
}
