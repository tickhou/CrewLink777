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
    const Identity aircraftExample{"B77W", "020618", 12};
    a->info = aircraftExample.panelLabel();
    a->addresses = {"192.168.1.24"};
    auto render = [&](int page, string file) {
        a->page = page;
        a->fitPanel();
        auto sheet = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (W + 40) * 2, (a->panelHeight() + 40) * 2);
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
    const Identity exampleGeneric{"B742", "G4-0123456789ABCDEF", 12};
    a->info = exampleGeneric.panelLabel();
    render(0, "generic-pair");
    a->info = aircraftExample.panelLabel();
    a->tail = {true, "100.84.10.22", 17999};
    a->addresses = {a->tail.ip};
    render(0, "tail");
    a->addresses = {"192.168.1.24"};
    a->tail = {};
    a->bugPage = true;
    render(0, "bugs");
    a->bugPage = false;
    a->captain = false;
    render(0, "join");
    a->manual = true;
    render(0, "manual");
    a->captain = s.host = true;
    s.me = aircraftExample;
    s.nav = { "2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp") };
    s.profile = s.me;
    s.peer = s.me;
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
    a->navigate(0,true);
    render(0,"tools");
    a->navigate();
    render(11,"activity");
    a->navigate();
    s.other.mass = 241200;
    render(0,"review");
    s.other.mass = s.motion.mass;
    s.pf.requestedUntil=now()+12;
    render(0,"handoff");
    s.pf.requestedUntil=0;
    s.host=a->captain=false;
    render(0,"fo-home");
    s.host=a->captain=true;
    auto &left = s.motion.extra, &right = s.other.extra;
    left.bp = {TugState::Present, 0, 904};
    right.bp = {uint8_t(TugState::Present | TugState::Slave | TugState::Armed), 0, 904};
    left.consent = right.consent = a->sim.training.consent = ExtraSystems::Tow;
    a->sim.bp.message = "Ready / CAPT starts BetterPushback";
    a->groundTab = 0;
    render(10, "pushback");
    left.bp = right.bp = {};
    left.consent = right.consent = a->sim.training.consent = 0;
    left.bridge = right.bridge = {BridgeState::Ready, 0, true, true, false};
    a->sim.jetways.enabled = true;
    data["opensam/api/jw/state"] = {xplmType_Int, 4, ""};
    data["opensam/jetway/status"] = {xplmType_Int, 1, ""};
    for (auto p : {"openSAM/dock_jwy", "openSAM/undock_jwy", "openSAM/activate"})
        cmds[p] = {};
    a->sim.jetways.bind(s.me);
    a->sim.jetways.enabled = true;
    s.motion.systems.n1 = s.other.systems.n1 = {0, 0};
    a->groundTab = 1;
    render(10, "jetways");
    for (size_t i = 0; i < Ramp::count; ++i) {
        left.positions.set(i, 0);
        right.positions.set(i, 0);
        left.ramp.mark(i, false);
        right.ramp.mark(i, false);
    }
    right.positions.meshes = 0x7fffffffu;
    for (auto p : {&left, &right}) {
        p->consent = ExtraSystems::Visual;
        p->ramp.mark(18, true);
        p->ramp.mark(22, true);
        p->ramp.mark(23, true);
        p->positions.set(22, p == &left ? .85 : .54);
        p->positions.set(23, 1);
    }
    a->sim.training.consent = ExtraSystems::Visual;
    a->groundTab = 2;
    a->groundList = 3;
    render(10, "ramp");
    a->groundList = 0;
    a->groundTab = 3;
    for (size_t i = 0; i < Overhead::count; ++i) {
        left.overhead.mark(i, i == 0);
        right.overhead.mark(i, i == 0 || i == 2);
    }
    render(10, "systems");
    a->groundTab = 4;
    const double example[] = {115, 80, 115, 62, 26.4, 2.4};
    for (size_t i = 0; i < 6; ++i) {
        left.readings.observe(i, example[i]);
        right.readings.observe(i, i == 0 ? 102 : example[i]);
    }
    for (int i = 0; i < 13; ++i)
        a->sim.readingMonitor.update(left.readings, right.readings, i * .2, true);
    render(10, "gauges");
    a->groundTab = 5;
    left.webPort = 18387;
    left.consent = right.consent = ExtraSystems::Efb;
    render(10, "efb");
    a->webList = true;
    render(10, "devices");
    a->webList = false;
    left.webPort = 0;
    left.consent = right.consent = 0;
    // Synthetic examples for the four live detail views. No external devices,
    // xPilot connection or aircraft files participate in this renderer.
    auto detail = [&](int page, const char *name) {
        a->page = page;
        a->click(151);
        assert(a->detail == page);
        render(page, name);
        a->click(150);
        assert(!a->detail);
    };
    left.fmc.cdu[0] = right.fmc.cdu[0] = {9, 5, 3, 14, 7, 42, 19};
    left.fmc.cdu[1] = {3, 2, 1, 6, 1, 31, 0};
    left.fmc.xp = right.fmc.xp = {32, 7, 9, 17};
    detail(2, "route-coverage");
    {
        // Exercise the actual opt-in, privacy filter and packet decoder using mock data.
        a->captain = s.host = false;
        a->click(App::ResultsOpen);
        s.clock.last = now();
        a->click(App::ResultsLeft);
        assert(a->mirrorOpen && s.mirror.selected() == 0);
        FmcMirror source;
        source.select(0);
        const double t = now() - .005;
        auto transfer = [](FmcMirror &dest, const Bytes &wire, bool host, double stamp) {
            Reader r{wire};
            assert(r.u8() == 16);
            dest.receive(r,host,stamp);
        };
        transfer(source,s.mirror.next(false,t-.12),true,t-.1);
        string sample(336,' ');
        int colors[336]{}, sizes[336]{};
        auto row = [&](int y,const string &left,const string &right, int color=1) {
            assert(left.size()+right.size() <= 24);
            sample.replace(y*24,left.size(),left);
            sample.replace((y+1)*24-right.size(),right.size(),right);
            std::fill_n(colors+y*24,24,color);
            std::fill_n(sizes+y*24,24,y%2 ? 2 : 1);
        };
        row(0,"       PROGRESS","1/3");
        row(1,"LAST    ALT","ATA  FUEL");
        row(2,"DOLAN  FL350","1422Z  36.4");
        row(3,"TO       DTG","ETA  FUEL");
        row(4,"RAVEN     78","1438Z  34.5",2);
        row(6,"LUCAS    197","1453Z  32.4");
        row(8,"KSEA     583","1541Z  26.2");
        row(9," WIND","TAS");
        row(10," 285/042","486KT",3);
        row(11," FUEL QTY","T/D");
        row(12," 35.1","1520Z/419NM");
        source.capture(0,t-.08,sample.data(),colors,sizes);
        source.capture(0,t-.01,sample.data(),colors,sizes);
        transfer(s.mirror,source.next(true,t),false,t);
        sample.replace(9*24-4,4,"26.5");
        s.mirror.compare(0,t,sample.data());
        assert(s.mirror.differences(t) == (1<<8));
        render(2,"live-results");
        // Exchange the actual key consent and frame reference, without issuing any aircraft command.
        SharedFmc controller;
        auto grant = [&](SharedFmc &dest, const Bytes &b, bool host, double when) {
            Reader r{b};
            assert(r.u8()==17);
            dest.receive(r,host,when,s.mirror.view(when),123);
        };
        const double start=now();
        s.clock.last=start;
        assert(s.sharedFlight(start));
        a->click(App::SharedKeysStart);
        assert(s.shared.selected()==0);
        controller.select(0);
        grant(s.shared,controller.next(true,start,s.mirror.view(start),123,true),false,start);
        grant(controller,s.shared.next(false,start,s.mirror.view(start)),true,start);
        grant(s.shared,controller.next(true,start,s.mirror.view(start),123,true),false,start);
        s.guardKeys(start);
        assert(s.pairedKeys && s.shared.ready(start,s.mirror.view(start)));
        render(2,"shared-fmc");
        a->click(App::SharedKeysEnd);
        s.shared.reset();
        a->click(150);
        s.mirror.reset();
        a->captain = s.host = true;
    }
    left.fmc = right.fmc = {};
    s.pilot.mode = 1;
    s.otherPilot.mode = 2;
    s.voice.mine = {127, 104, 1, 124850, 1, 0};
    s.voice.other = {127, 104, 1, 124850, 1, 1};
    s.voice.heardUntil = now() + 15;
    detail(3, "voice-check");
    s.pilot = s.otherPilot = {};
    s.voice.reset();
    s.liveFaults.common = 122;
    detail(7, "ff-indications");
    a->click(157);
    assert(a->enginePage);
    render(7, "engine");
    a->click(150);
    s.liveFaults.reset();
    detail(10, "efb-touch");
    left.readings = right.readings = {};
    a->sim.readingMonitor = {};
    a->sharedState = true;
    render(7, "checkpoint");
    a->sharedState = false;
    a->timing = true;
    render(7, "timers");
    a->showKeys = true;
    render(1, "keys");
    a->modePage = 0;
    render(1, "modes");
    a->captain = s.host = false;
    render(7, "fo-timers");
    a->sharedState = true;
    s.exchange.stage = FFExchange::Offered;
    s.exchange.total = 137435;
    render(7, "fo-checkpoint");
    s.exchange.stage = FFExchange::Ready;
    a->checkpoint = FFCheckpointJob{};
    auto &summary = a->checkpoint.summary;
    summary.scope = FFCheckpoint::Both;
    summary.fmcDiffers = true;
    summary.changedValues = 4;
    summary.changedTimers = 6;
    render(7, "fo-review");
    a->disconnect();
    a->captain = s.host = true;
    s.selectProfile(exampleGeneric);
    s.me = s.peer = exampleGeneric;
    s.nav = {"", "", "2501", {}, fingerprint("xp"), fingerprint("cifp")};
    s.motion = s.other = {};
    s.common.assign(s.specs.size() + s.buttons.size(), 1);
    s.active = true;
    s.clock.rtt = .048;
    s.other.thrust = {.32f, .33f, .35f, .31f};
    s.other.stick = {.09f, -.06f, .02f};
    s.pf.fo = true;
    s.acknowledged = s.pf.epoch;
    s.note("FO has control", now() - 21);
    s.note("FO / AP HDG +", now() - 5);
    a->navigate();
    render(0, "generic");
    render(11, "generic-axes");
    render(1, "generic-controls");
    render(9, "generic-route");
    cairo_surface_destroy(atlas);
    XPluginStop();
}
