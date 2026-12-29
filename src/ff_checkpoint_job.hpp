#pragma once
#include "ff_checkpoint.hpp"
#include "session.hpp"
#include <future>

namespace crew {
// XPLM is only accessed by the caller on the simulator thread. Workers own
// their copies of every argument. A stale worker can never publish a save.
struct FFCheckpointJob {
    using Path = FFCheckpoint::Path;
    using Summary = FFCheckpoint::Summary;
    enum Action { Offer, Review, Save, CompareFmc };
    struct Result {
        Bytes offer;
        Summary summary;
        std::unique_ptr<FFCheckpoint::Pending> pending;
    };
    unsigned scope = FFCheckpoint::Both;
    Summary summary;
    string message;

  private:
    std::future<Result> task;
    Action action = Offer;
    uint32_t serial = 0;
    Bytes id;
    Path root;
    bool discarded = false;

  public:
    bool busy() const { return task.valid(); }
    bool complete() const {
        return busy() && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
    bool matches(const Session &s) const {
        return !discarded && s.exchange.serial == serial && s.exchange.id == id;
    }
    bool reviewed(const Session &s) const {
        return !s.host && s.exchange.stage == FFExchange::Ready && summary.scope && matches(s);
    }
    void reset() {
        discarded = true;
        summary = {};
        message.clear();
        id.clear();
        root.clear();
    }
    void cancel(Session &s) {
        reset();
        s.cancelState();
    }
    void compareFmc(Session &s, const Path &folder, double t) {
        check(!busy() && s.exchangeWindow(t) && s.exchange.stage == FFExchange::Idle,
              "Park offline and finish any state transfer");
        check(t - s.savedFmc.sent >= 1, "Wait before checking FMC again");
        s.savedFmc.local = {};
        s.savedFmc.pending = false;
        reset();
        action = CompareFmc;
        serial = s.exchange.serial;
        id = s.exchange.id;
        root = folder;
        discarded = false;
        task = std::async(std::launch::async, [folder, plane = s.me] {
            Result out;
            auto saved = FFCheckpoint::capture(folder, plane, FFCheckpoint::Fmc);
            out.offer = fingerprint(saved);
            wipe(saved);
            return out;
        });
    }
    void begin(Session &s, const Path &folder, double t) {
        check(!busy() && s.exchangeWindow(t), "Park offline with matching XP and FF versions");
        if (!s.host && s.exchange.stage == FFExchange::Offered) {
            reset();
            s.acceptState(t);
            return;
        }
        const auto plane = s.me;
        const auto choice = scope;
        if (s.host) {
            check(s.exchange.stage == FFExchange::Idle, "Cancel the previous offer first");
            action = Offer;
        } else {
            s.receivedState(t);
            action = reviewed(s) && root == folder ? Save : Review;
        }
        serial = s.exchange.serial;
        id = s.exchange.id;
        root = folder;
        discarded = false;
        message.clear();
        if (action != Save)
            summary = {};
        Bytes data = s.host ? Bytes{} : s.receivedState(t);
        task = std::async(std::launch::async,
                          [folder, plane, choice, work = action, prior = summary.reviewedSource,
                           data = std::move(data)]() mutable {
                              Result out;
                              if (work == Offer)
                                  out.offer = FFCheckpoint::capture(folder, plane, choice);
                              else if (work == Review)
                                  out.summary = FFCheckpoint::review(folder, plane, data);
                              else
                                  out.pending = FFCheckpoint::stage(folder, plane, data, prior);
                              wipe(data);
                              return out;
                          });
    }
    void guard(const Session &s, double t) {
        if (!discarded && (!matches(s) || !s.exchangeWindow(t)))
            reset();
    }
    // After disconnect, drain cancelled work without blocking the next frame.
    void discardFinished() {
        if (discarded && complete())
            task = {};
    }
    void finish(Session &s, const Path &folder, double t) {
        guard(s, t);
        discardFinished();
        if (!complete())
            return;
        check(folder == root, "Aircraft folder changed");
        Result out = task.get();
        if (action == CompareFmc) {
            check(s.exchange.stage == FFExchange::Idle && out.offer.size() == 32, "FMC check expired");
            FFCheck saved;
            saved.id = std::move(out.offer);
            s.savedFmc.share(std::move(saved), t);
        } else if (action == Offer) {
            check(s.host && s.exchange.stage == FFExchange::Idle, "FF offer expired");
            s.offerState(std::move(out.offer), t);
            serial = s.exchange.serial;
            id = s.exchange.id;
        } else if (action == Review) {
            s.receivedState(t);
            summary = std::move(out.summary);
        } else {
            check(reviewed(s) && out.pending, "Review this FF state first");
            s.receivedState(t);
            out.pending->publish();
            s.confirmStateSaved(t);
            summary = {};
        }
    }
};
} // namespace crew
