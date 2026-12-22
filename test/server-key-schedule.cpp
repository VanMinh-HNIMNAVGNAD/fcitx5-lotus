// SPDX-License-Identifier: GPL-3.0-or-later
#include "lotus-key-schedule.h"
#include "test-utils.h"

int main() {
    using namespace std::chrono_literals;
    using Tap = KeySchedule::Tap;
    const KeySchedule::Clock::time_point start{};
    const KbMsg                          burst{.op = KbOp::Backspace, .count = 2, .preDelay = 12, .interval = 12, .postDelay = 6};
    KeySchedule                          keys;
    check("idle poll", keys.timeout(start) == -1);
    keys.receive(burst, start);
    check("round up fractional ms", keys.timeout(start + 500us) == 12);
    for (int ms = 3; ms <= 42; ms += 3) {
        const auto now      = start + std::chrono::milliseconds(ms);
        const auto expected = (ms == 12 || ms == 24) ? Tap::Backspace : ms == 42 ? Tap::Pause : Tap::None;
        check("mouse wakeup does not postpone taps", keys.takeDue(now) == expected);
    }
    check("anchor sent once", keys.timeout(start + 45ms) == -1);
    for (const auto delay : {3ms, 15ms, 39ms, 42ms}) {
        keys.receive(burst, start);
        for (auto t = 0ms; t < delay; t += 3ms) {
            keys.takeDue(start + t);
        }
        KbMsg cancel{};
        cancel.op = KbOp::Cancel;
        keys.receive(cancel, start + delay);
        check("cancel before next tap", keys.takeDue(start + 1s) == Tap::None && keys.timeout(start + 1s) == -1);
    }
    keys.receive(burst, start);
    check("no catch-up burst on late wakeup", keys.takeDue(start + 100ms) == Tap::Backspace && keys.timeout(start + 100ms) == 12);
    keys.cancel();
    check("disconnect clears old request", keys.takeDue(start + 1s) == Tap::None);
    return checkExitCode();
}
