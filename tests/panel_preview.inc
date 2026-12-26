// Offline renderer for the same geometry and 2x text atlas as the Mac plugin.
#include <cairo/cairo.h>
static cairo_t *ctx;
static cairo_surface_t *atlas;
static unsigned mode, points;
static double u, v, firstX, firstY;
static bool textured;
void XPLMGenerateTextureNumbers(int *ids, int count) {
    assert(count == 1);
    *ids = 1;
}
void XPLMBindTexture2d(int, int) {
}
void glTexParameteri(GLenum, GLenum, GLint) {
}
void glTexImage2D(GLenum, GLint, GLint, GLsizei w, GLsizei h, GLint, GLenum, GLenum, const void *data) {
    atlas = cairo_image_surface_create(CAIRO_FORMAT_A8, w, h);
    std::memcpy(cairo_image_surface_get_data(atlas), data, size_t(w * h));
    cairo_surface_mark_dirty(atlas);
}
void glTexCoord2f(GLfloat x, GLfloat y) {
    if (points == 0) {
        u = x * 1024;
        v = y * 2048;
    }
    textured = true;
}
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat alpha) {
    cairo_set_source_rgba(ctx, r, g, b, alpha);
}
void glBegin(GLenum shape) {
    mode = shape;
    points = 0;
    textured = false;
    cairo_new_path(ctx);
}
void glVertex2f(GLfloat x, GLfloat y) {
    x -= a->left;
    y = a->top - y;
    if (points == 0) {
        firstX = x;
        firstY = y;
        cairo_move_to(ctx, x, y);
    } else if (!textured)
        cairo_line_to(ctx, x, y);
    ++points;
    if (mode == GL_QUADS && points == 4) {
        if (textured) {
            cairo_save(ctx);
            cairo_rectangle(ctx, firstX, firstY, 32, 32);
            cairo_clip(ctx);
            cairo_translate(ctx, firstX, firstY);
            cairo_scale(ctx, .5, .5);
            cairo_mask_surface(ctx, atlas, -u, -v);
            cairo_restore(ctx);
        } else
            cairo_fill(ctx);
        points = 0;
    }
}
void glVertex2i(GLint x, GLint y) {
    glVertex2f(float(x), float(y));
}
void glEnd() {
    if (!textured)
        cairo_fill(ctx);
}
int main() {
    char name[256]{}, sig[256]{}, desc[256]{};
    assert(XPluginStart(name, sig, desc));
    auto &s = a->s;
    a->captain = true;
    a->until = 0;
    a->info = "B77W    /    XP 12    /    FlightFactor 2.6.13";
    a->addresses = {"192.168.1.24"};
    auto render = [&](int page, string file) {
        auto sheet = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (W + 40) * 2, (H + 40) * 2);
        ctx = cairo_create(sheet);
        cairo_scale(ctx, 2, 2);
        cairo_translate(ctx, 20, 20);
        cairo_set_source_rgb(ctx, .82, .87, .93);
        cairo_paint(ctx);
        a->page = page;
        s.clock.last = now();
        a->draw();
        assert(a->font.texture == 1);
        file = "dist/preview-" + file + ".png";
        assert(cairo_surface_write_to_png(sheet, file.c_str()) == CAIRO_STATUS_SUCCESS);
        cairo_destroy(ctx);
        cairo_surface_destroy(sheet);
    };
    render(0, "connection");
    a->captain = false;
    render(0, "join");
    a->manual = true;
    render(0, "manual");
    a->captain = s.host = true;
    s.me = {"B77W", "020613", 12};
    s.profile = s.me;
    a->sim.values.resize(s.specs.size());
    s.active = true;
    s.common = Bytes(s.specs.size() + s.buttons.size(), 1);
    s.clock.rtt = .079;
    s.clock.jitter = .012;
    for (auto *m : {&s.motion, &s.other}) {
        m->load.valid = true;
        m->load.empty = 150000;
        m->load.cg = .35;
        m->load.mac = 27;
        m->load.tanks = {18000, 24000, 18000};
        m->systems.fuel = 60000;
        m->load.payload = 30000;
        m->mass = 240000;
        m->ground = m->extra.parked = true;
        m->deck.windows = {1, 1, 1, 0, 0};
        m->deck.modes.fill(0);
        m->deck.lamps.fill(0);
        m->dials = {284, 10000, 250, 1200};
        m->deck.dials = 15;
        m->stick = {.25f, -.2f, .04f};
        m->thrust = {.18f, .18f};
        for (size_t i = 0; i < Breakers::count; ++i)
            m->extra.breakers.mark(i, false);
    }
    s.scenario.local.id = s.scenario.peer.id = fingerprint("same");
    s.snapshot.local.id = s.snapshot.peer.id = fingerprint("same");
    s.snapshot.local.states = s.snapshot.peer.states = Bytes(1225, 0);
    s.scenario.sent = s.scenario.received = s.snapshot.sent = s.snapshot.received = now();
    s.note("Captain flying", now() - 23);
    s.note("FO / CDU R LEGS", now() - 15);
    s.note("FO / MCP Alt +", now() - 6);
    for (int i = 0; i < 10; ++i)
        render(i, std::to_string(i));
    a->timing = true;
    render(7, "timers");
    a->showKeys = true;
    render(1, "keys");
    a->modePage = 0;
    render(1, "modes");
    a->captain = s.host = false;
    render(7, "fo-timers");
    cairo_surface_destroy(atlas);
    XPluginStop();
}
