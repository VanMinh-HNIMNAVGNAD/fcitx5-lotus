// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file delivery-diagnostics.cpp
 * @brief Verify counts, nearest-rank percentiles, reset races and the export payload.
 */
#include "lotus-diagnostics.h"
#include "test-utils.h"

#include <string>

int main() {
    using fcitx::DeliveryOutcome;
    using fcitx::DeliveryRoute;
    fcitx::DeliveryDiagnostics stats;
    const auto                 empty   = stats.json();
    auto                       measure = [&stats](DeliveryRoute route, DeliveryOutcome outcome, uint64_t duration) {
        auto sample = stats.begin(100);
        stats.route(sample, route);
        stats.finish(sample, outcome, 100 + duration);
        stats.finish(sample, outcome, 999999);
    };
    for (uint64_t t = 1; t <= 100; ++t) {
        measure(DeliveryRoute::Uinput, DeliveryOutcome::Acknowledged, t);
    }
    measure(DeliveryRoute::Uinput, DeliveryOutcome::TimedOut, 500000);
    measure(DeliveryRoute::Uinput, DeliveryOutcome::Uncertain, 3000);
    measure(DeliveryRoute::Wayland, DeliveryOutcome::SentOnly, 42);
    measure(DeliveryRoute::X11, DeliveryOutcome::Cancelled, 500);
    measure(DeliveryRoute::X11, DeliveryOutcome::Rejected, 600);
    auto fallback = stats.begin(1);
    stats.route(fallback, DeliveryRoute::AppHook);
    stats.route(fallback, DeliveryRoute::Uinput);
    stats.finish(fallback, DeliveryOutcome::TimedOut, 1001);
    stats.queue(1, true);
    stats.queue(50, true);
    stats.queue(50, false);
    stats.drop(2);
    const auto report = stats.json();
    check("aggregates",
          report.starts_with(R"({"version":1,"replacements":106,"completed":100,"sentOnly":1,"timeouts":2,"missingAck":3,"uncertain":1,"rejected":1,"cancelled":1,)"));
    check("buffer and routes", report.find(R"("switches":4,"droppedKeys":3,"overflows":1,"queuePeak":50)") != std::string::npos);
    check("ack latency excludes missing responses", report.find(R"("backend":"uinput","acks":100,"medianUs":50,"p95Us":95)") != std::string::npos);
    check("sent-only latency is separate",
          report.find(R"("backend":"wayland","acks":0,"medianUs":null,"p95Us":null,"sentOnly":1,"sendMedianUs":42,"sendP95Us":42)") != std::string::npos);
    auto pending = stats.begin(0);
    stats.clear();
    stats.route(pending, DeliveryRoute::X11);
    stats.finish(pending, DeliveryOutcome::Acknowledged, 5000);
    check("late completion cannot undo clear", stats.json() == empty);
    return checkExitCode("diagnostics: 106 artificial replacements and clear passed");
}
