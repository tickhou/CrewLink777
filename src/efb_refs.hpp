#pragma once
#include "session.hpp"
#include "efb_touch.hpp"
#include <XPLMDataAccess.h>

namespace crew {
// Stable refcons for the lifetime of both registrations. Disabled/expired
// sessions still describe a 12-element array, with no usable contents.
class TouchRefs {
    using Row = EfbTouch::Row;
    static constexpr int width = int(std::tuple_size<Row>::value);
    static_assert(width == 12);
    struct Side {
        TouchRefs *owner;
        unsigned index;
        XPLMDataRef handle = nullptr;
    };
    std::array<Side, 2> sides{{{this, 0}, {this, 1}}};
    Session *session = nullptr;

    static int read(void *context, int *out, int offset, int limit) noexcept {
        if (!out)
            return width;
        if (offset < 0 || offset >= width || limit <= 0)
            return 0;
        const auto &side = *static_cast<Side *>(context);
        auto *s = side.owner->session;
        double t = now();
        Row row{};
        if (s && s->touchWindow(t) && s->touch.enabled(t))
            row = s->touch.get(side.index, t);
        const int n = std::min(width - offset, limit);
        std::copy_n(row.data() + offset, n, out);
        return n;
    }
    static void write(void *context, int *values, int offset, int count) noexcept {
        if (!values || offset != 0 || count != width)
            return;
        const auto &side = *static_cast<Side *>(context);
        auto *s = side.owner->session;
        double t = now();
        if (!s || !s->touchWindow(t) || !s->touch.enabled(t))
            return;
        Row row{};
        std::copy_n(values, width, row.begin());
        s->touch.set(side.index, row, t);
    }

  public:
    TouchRefs() = default;
    TouchRefs(const TouchRefs &) = delete;
    TouchRefs &operator=(const TouchRefs &) = delete;
    ~TouchRefs() { stop(); }

    bool available() const { return session != nullptr; }
    bool start(Session &s) {
        if (session == &s)
            return true;
        stop();
        constexpr const char *names[] = {"crewlink777/efb/left", "crewlink777/efb/right"};
        for (auto &side : sides) {
            side.handle = XPLMRegisterDataAccessor(names[side.index], xplmType_IntArray, 1,
                                                   nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                                   read, write, nullptr, nullptr, nullptr, nullptr, &side, &side);
            if (!side.handle) {
                stop();
                return false;
            }
        }
        session = &s;
        return true;
    }
    void stop() {
        session = nullptr;
        for (auto &side : sides)
            if (side.handle) {
                XPLMUnregisterDataAccessor(side.handle);
                side.handle = nullptr;
            }
    }
};
} // namespace crew
