#include "../src/route.hpp"
#include <iostream>

using namespace crew;

static Route sample(unsigned cycle) {
    string text = "I\n1100 Version\nCYCLE " + std::to_string(cycle) +
                  "\nADEP KJFK\nADES EGLL\nNUMENR 62\n1 KJFK ADEP 12 40 -73\n";
    for (int i = 0; i < 60; ++i)
        text += "28 P" + std::to_string(i) + " DRCT 35000 52 -" + std::to_string(61 - i) + "\n";
    return Route::parse(text + "1 EGLL ADES 80 51 0\n");
}

static void deliver(Transfer &host, Transfer &fo, double arrival) {
    unsigned records = 0;
    while (host.sending) {
        const auto message = host.next(true);
        Reader r{message};
        fo.receive(r.u8(), r, false, arrival + .034 * records++);
        r.end();
    }
    check(records > 1 && !fo.total && !fo.confirmed && fo.plan.text == host.plan.text,
          "incorrect or automatically accepted route");
}

static void exercise() {
    Transfer host, fo;
    // A slow first delivery followed by a faster second delivery must not
    // disconnect two pilots who respected the full interval at the sender.
    for (int i = 0; i < 40; ++i) {
        const double send = 10 + 4 * i;
        host.offer(sample(2501 + i % 12), send);
        deliver(host, fo, send + (i % 2 ? .065 : .125));
    }
    std::cout << "40 consecutive multi-record routes with variable delivery times passed\n";

    // Every arrival a little too early must eventually hit the budget.
    Transfer sender, recipient;
    bool limited = false;
    for (int i = 0; i < 10; ++i) {
        sender.offer(sample(2501), 10 + 4 * i);
        try {
            deliver(sender, recipient, 10 + 3.8 * i);
        } catch (const std::runtime_error &e) {
            limited = string(e.what()) == "Route rate exceeded";
            break;
        }
    }
    check(limited, "jitter allowance accumulated across transfers");
    auto folder = fs::temp_directory_path() / ("crewlink-route-" + newCode());
    check(fs::create_directory(folder), "create isolated fixture");
    auto first = sample(2501), second = sample(2502);
    Transfer captain, officer;
    captain.offer(first, 10);
    deliver(captain, officer, 10.1);
    bool refused = false;
    try {
        captain.offer(second, 13.9, folder);
    } catch (const std::runtime_error &) {
        refused = true;
    }
    check(refused && fs::is_empty(folder) && captain.plan.id == first.id, "blocked share wrote a file");
    const auto name = folder / (second.id + ".fms");
    std::ofstream(name) << "unrelated";
    refused = false;
    try {
        captain.offer(second, 14, folder);
    } catch (const std::runtime_error &) {
        refused = true;
    }
    check(refused && fs::file_size(name) == 9 && !captain.sending && captain.plan.id == first.id,
          "save collision changed transfer state");
    fs::remove(name);
    captain.offer(second, 14, folder);
    check(captain.sending && Route::read(name).text == second.text, "accepted share not saved");
    fs::remove(name);
    fs::remove(folder);
    std::cout << "Rate limit, no side effects on refusal, file collision and retry passed\n";
}

int main() {
    try {
        exercise();
    } catch (const std::exception &e) {
        std::cerr << "Route timing failure: " << e.what() << '\n';
        return 1;
    }
}
