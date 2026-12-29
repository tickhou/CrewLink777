// Exercise the 12-second handoff window without a simulator, SDK or network.
#include "../src/model.hpp"
#include <iostream>
#include <stdexcept>

using crew::Authority;

static void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

static void expectDenied(Authority &seat, double when, const char *message) {
    const auto owner = seat.fo;
    const auto epoch = seat.epoch;
    try {
        seat.transfer(true, when);
    } catch (const std::runtime_error &) {
        require(seat.fo == owner && seat.epoch == epoch, "a denied request changed control");
        return;
    }
    throw std::runtime_error(message);
}

int main() {
    try {
        constexpr double start = 100.0;
        Authority before;
        before.request(start);
        before.transfer(true, start + 11.999);
        require(before.fo && before.epoch == 1, "expected the FO to gain control before expiry");
        std::cout << "11.999 s   accepted     FO flying\n";

        Authority edge;
        edge.request(start);
        expectDenied(edge, start + 12.0, "the request must expire at exactly 12 seconds");
        std::cout << "12.000 s   expired      captain flying\n";
        expectDenied(edge, start + 12.001, "late approval must fail");
        std::cout << "12.001 s   expired      captain flying\n";

        edge.request(start + 13.0);
        edge.transfer(true, start + 13.1);
        require(edge.fo && edge.epoch == 1 && edge.requestedUntil == 0, "fresh request must work once");
        edge.transfer(false, start + 13.2);
        expectDenied(edge, start + 13.3, "consumed request reused after takeover");
        require(!edge.fo && edge.epoch == 2, "captain takeover lost");
        std::cout << "New request accepted. Captain recovered control. Old request rejected.\n";
    } catch (const std::exception &error) {
        std::cerr << "Handoff test failed: " << error.what() << '\n';
        return 1;
    }
}
