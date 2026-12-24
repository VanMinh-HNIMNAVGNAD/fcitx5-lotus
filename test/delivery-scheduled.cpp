// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file delivery-scheduled.cpp
 * @brief Cancel delayed device work, then reuse the same worker without reviving a previous burst.
 */
#include "lotus-delayed-task-runner.h"
#include "test-utils.h"

#include <atomic>
#include <chrono>
#include <future>

int main() {
    using namespace std::chrono_literals;
    fcitx::LotusDelayedTaskRunner runner;
    std::atomic<int>              stale = 0;
    for (int i = 0; i < 40; ++i) {
        std::promise<void> completed;
        auto               signal = completed.get_future();
        runner.runAfter(60000, [&stale] { ++stale; });
        // Grow the queue while its worker may be sleeping on the first deadline.
        for (int j = 0; j < 128; ++j) {
            runner.runAfter(61000 + j, [&stale] { ++stale; });
        }
        runner.runAfter(0, [&completed] { completed.set_value(); });
        const bool ready = signal.wait_for(3s) == std::future_status::ready;
        runner.cancelPendingTasks();
        if (!check("new earlier task ran before cancellation", ready)) {
            return 1;
        }
    }
    check("no cancelled work ran on a new owner", stale == 0);
    return checkExitCode("Scheduled delivery: 40 worker restarts, 5160 stale tasks suppressed");
}
