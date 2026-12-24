// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file delay-study.cpp
 * @brief Fixed-mode timings, bounded proposals, in-flight reset and exclusions for the shadow study.
 */
#include "lotus-diagnostics.h"
#include "test-utils.h"

#include <array>
#include <limits>
#include <string>

int main() {
    using namespace fcitx;
    DeliveryDiagnostics stats;
    const auto          start = [&stats](LotusAppRuleSetting rule = {}) {
        auto sample = stats.begin(100);
        stats.route(sample, DeliveryRoute::Uinput);
        sample.delay.configure(rule, 10, 5, 20);
        sample.delay.echo(123);
        sample.delay.echo(129);
        sample.delay.echo(134);
        return sample;
    };
    const auto report = [&stats] {
        const auto json = stats.json();
        const auto at   = json.find("\"postDelayStudy\":");
        return at == std::string::npos ? std::string{} : json.substr(at);
    };
    auto pending = start();
    check("disabled by default", report().empty());
    stats.enableDelayStudy(true);
    const auto empty = report();
    stats.finish(pending, DeliveryOutcome::Acknowledged, 200);
    check("old sample excluded", report() == empty);
    for (const auto outcome : {DeliveryOutcome::Cancelled, DeliveryOutcome::Uncertain, DeliveryOutcome::TimedOut, DeliveryOutcome::SentOnly, DeliveryOutcome::Rejected}) {
        pending = start();
        stats.finish(pending, outcome, 200);
        check("missing confirmation", report() == empty);
    }
    for (const auto rule : {LotusAppRuleSetting{.postDelay = 7}, LotusAppRuleSetting{.backspaceInterval = 3}, LotusAppRuleSetting{.commitInterval = 1}}) {
        pending = start(rule);
        stats.finish(pending, DeliveryOutcome::Acknowledged, 200);
        check("per-app delays untouched", report() == empty);
    }
    pending = start();
    stats.route(pending, DeliveryRoute::Wayland);
    stats.finish(pending, DeliveryOutcome::Acknowledged, 200);
    check("route change excluded", report() == empty);
    pending             = start();
    pending.delay.epoch = 0;
    stats.finish(pending, DeliveryOutcome::Acknowledged, 200);
    check("focus bounce excluded", report() == empty);
    pending = start();
    pending.delay.echo(122);
    stats.finish(pending, DeliveryOutcome::Acknowledged, 200);
    check("clock reversal excluded", report() == empty);
    pending = stats.begin(100);
    pending.delay.configure({}, 10, 5, 20);
    pending.delay.echo(500);
    stats.finish(pending, DeliveryOutcome::Acknowledged, 700);
    check("one echo provides no interval", report() == empty);
    for (int i = 0; i < 3000; ++i) {
        pending = start();
        stats.finish(pending, DeliveryOutcome::Acknowledged, 35100);
        stats.finish(pending, DeliveryOutcome::Acknowledged, 99999);
    }
    check(
        "compare actual and proposed, separate both intervals",
        report() ==
            R"("postDelayStudy":{"samples":3000,"postDelayMsTotal":30000,"proposedMsTotal":27000,"echoGapMsTotal":18000,"backspaceIntervalMsTotal":15000,"commitIntervalMsTotal":60000,"completionUsTotal":105000000}})");
    pending = start();
    stats.clear();
    stats.finish(pending, DeliveryOutcome::Acknowledged, 50000);
    check("clear rejects late response, keeps opt-in", report() == empty);
    pending = start();
    stats.enableDelayStudy(false);
    check("disabling removes study", report().empty());
    stats.enableDelayStudy(true);
    stats.finish(pending, DeliveryOutcome::Acknowledged, 50000);
    check("reactivation invalidates old measurements", report() == empty);
    for (int used = 1; used <= 1000; ++used) {
        for (int64_t gap : std::array<int64_t, 6>{-1, 0, 4, 40, 5000, std::numeric_limits<int64_t>::max()}) {
            const auto proposal = DelayStudy::propose(used, 5, gap);
            check("bounded", proposal >= 1 && proposal <= 1000 && proposal >= used - 2 && proposal <= used + 2);
        }
    }
    return checkExitCode("Delay study: 3000 fixed samples, 6000 bounds, overrides, exclusions, reset and stale completions passed");
}
