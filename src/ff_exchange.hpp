#pragma once
#include "identity.hpp"

namespace crew {
// Voluntary, ordered transfer over the existing authenticated crew connection.
// The receiver only exposes opaque bytes for a separate, local review/save action.
// No path, command or aircraft operation is carried by this protocol.
struct FFExchange {
    enum Stage { Idle, Offered, Transferring, Ready, Saved };
    enum Kind : uint8_t { Offer = 9, Accept, Chunk, Received, Stored, Cancel };
    static constexpr size_t maxBytes = 2 * 1024 * 1024, chunkBytes = 3072;
    Stage stage = Idle;
    size_t total = 0, progress = 0;
    Bytes id;
    uint32_t serial = 0;

  private:
    Bytes payload;
    crypto_blake2b_ctx hash{};
    uint32_t pendingCancel = 0;
    uint8_t pending = 0;
    double deadline = 0, expires = 0;

    void clear() {
        wipe(payload);
        wipe(id);
        crypto_wipe(&hash, sizeof hash);
        stage = Idle;
        total = progress = 0;
        pending = 0;
        deadline = expires = 0;
    }
    void transfer(double t) {
        stage = Transferring;
        deadline = t + 5;
        expires = t + 120;
    }
    void ready(double t) {
        stage = Ready;
        deadline = expires = t + 90;
    }
    void saved(double t) {
        wipe(payload);
        stage = Saved;
        deadline = expires = t + 30;
    }

  public:
    ~FFExchange() { clear(); }
    void reset() {
        clear();
        pendingCancel = serial = 0;
    }
    bool valid(double t) const { return stage != Idle && t < deadline && t < expires; }
    void cancel() {
        // Retain only the serial to discard packets already in flight. A proposal
        // which never left this seat is unknown to the other seat.
        if (stage != Idle && pending != Offer)
            pendingCancel = serial;
        clear();
    }
    void guard(bool permitted, double t) {
        if (stage == Idle)
            return;
        if (!permitted || !valid(t)) {
            if (stage == Saved && permitted)
                clear();
            else
                cancel();
        }
    }
    void offer(Bytes data, double t) {
        check((stage == Idle || stage == Saved) && serial != UINT32_MAX, "Cancel the previous offer first");
        check(!data.empty() && data.size() <= maxBytes, "Invalid FF state size");
        clear();
        id = fingerprint(data);
        payload = std::move(data);
        total = payload.size();
        ++serial;
        stage = Offered;
        pending = Offer;
        deadline = expires = t + 60;
    }
    void accept(double t) {
        check(stage == Offered && valid(t), "No current FF state offer");
        payload.reserve(total);
        crypto_blake2b_init(&hash, 32);
        transfer(t);
        pending = Accept;
    }
    const Bytes &received(double t) const {
        check(stage == Ready && valid(t) && payload.size() == total, "FF state unavailable");
        return payload;
    }
    void confirmSaved(double t) {
        received(t);
        saved(t);
        pending = Stored;
    }
    Bytes next(bool host, double t) {
        if (pendingCancel) {
            Writer w;
            w.u8(Cancel);
            w.u32(pendingCancel);
            pendingCancel = 0;
            return std::move(w.b);
        }
        if (!pending && !(host && stage == Transferring && progress < total))
            return {};
        check(valid(t));
        Writer w;
        w.u8(pending ? pending : uint8_t(Chunk));
        w.u32(serial);
        if (pending) {
            if (pending == Offer)
                w.u32(uint32_t(total));
            w.b += id;
            pending = 0;
        } else {
            const size_t count = std::min(chunkBytes, total - progress);
            w.u32(uint32_t(progress));
            w.b.append(payload, progress, count);
            progress += count;
            deadline = t + 5;
            if (progress == total)
                wipe(payload);
        }
        return std::move(w.b);
    }
    void receive(unsigned kind, Reader &r, bool host, bool permitted, double t) {
        guard(permitted, t);
        const auto seq = r.u32();
        check(seq && kind >= Offer && kind <= Cancel);
        check(kind == Cancel || host == (kind == Accept || kind == Received || kind == Stored),
              "Wrong FF state sender");
        if (kind == Offer) {
            const size_t size = r.u32();
            auto digest = r.bytes(32);
            r.end();
            check(size && size <= maxBytes && seq > serial && (stage == Idle || stage == Saved),
                  "Invalid FF state offer");
            clear();
            serial = seq;
            if (!permitted) {
                pendingCancel = seq;
                return;
            }
            stage = Offered;
            total = size;
            id = std::move(digest);
            deadline = expires = t + 60;
            return;
        }
        check(seq <= serial, "Unknown FF state offer");
        const bool stale = seq != serial || stage == Idle;
        if (kind == Cancel) {
            r.end();
            if (seq == pendingCancel)
                pendingCancel = 0;
            if (!stale)
                clear();
            return;
        }
        if (kind == Chunk) {
            const size_t offset = r.u32(), count = r.b.size() - r.pos;
            check(offset < maxBytes && offset % chunkBytes == 0 && count &&
                  count <= std::min(chunkBytes, maxBytes - offset));
            const auto *data = r.b.data() + r.pos;
            r.pos += count;
            r.end();
            if (stale)
                return;
            check(stage == Transferring && !pending && offset == progress &&
                      count == std::min(chunkBytes, total - progress),
                  "Unexpected FF state data");
            payload.append(data, count);
            crypto_blake2b_update(&hash, reinterpret_cast<const uint8_t *>(data), count);
            progress += count;
            deadline = t + 5;
            if (progress == total) {
                Bytes digest(32, 0);
                crypto_blake2b_final(&hash, reinterpret_cast<uint8_t *>(digest.data()));
                if (id != digest) {
                    cancel();
                    throw std::runtime_error("FF state checksum mismatch");
                }
                ready(t);
                pending = Received;
            }
            return;
        }
        auto digest = r.bytes(32);
        r.end();
        if (stale)
            return;
        check(!pending && digest == id, "Unexpected FF state response");
        if (kind == Accept) {
            check(stage == Offered);
            transfer(t);
        } else {
            // A quick local save may supersede the queued receipt in the same tick.
            check(progress == total && (stage == Transferring || (kind == Stored && stage == Ready)));
            if (kind == Received)
                ready(t);
            else
                saved(t);
        }
    }
};
} // namespace crew
