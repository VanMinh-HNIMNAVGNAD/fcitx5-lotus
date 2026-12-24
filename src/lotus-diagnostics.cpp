// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-diagnostics.cpp
 * @brief Bounded latency histograms and counters. No text, key codes, app names or timestamps are exported.
 */
#include "lotus-diagnostics.h"

#include <algorithm>
#include <bit>
#include <utility>

namespace fcitx {
    void DeliveryDiagnostics::Histogram::add(uint64_t elapsedUs) {
        // Keep eight significant bits per bucket. Quantiles are upper bounds
        // accurate to one microsecond below 256 us and within 0.8% thereafter.
        const auto shift = std::max<int>(0, std::bit_width(elapsedUs) - 8);
        const auto upper = elapsedUs | ((uint64_t{1} << shift) - 1);
        ++buckets[upper];
        ++count;
    }

    std::string DeliveryDiagnostics::Histogram::percentile(uint64_t percent) const {
        uint64_t rank = (count * percent + 99) / 100;
        for (const auto& [upper, frequency] : buckets) {
            if (rank <= frequency) {
                return std::to_string(upper);
            }
            rank -= frequency;
        }
        return "null";
    }

    void DeliveryDiagnostics::enableDelayStudy(bool enabled) {
        study_.enable(enabled);
    }

    DeliverySample DeliveryDiagnostics::begin(uint64_t startedUs) {
        ++replacements_;
        return {.generation = generation_, .startedUs = startedUs, .delay = {.epoch = study_.epoch()}};
    }

    void DeliveryDiagnostics::route(DeliverySample& sample, DeliveryRoute route) {
        if (sample.generation != generation_) {
            return;
        }
        if (lastRoute_ != DeliveryRoute::None && lastRoute_ != route) {
            ++switches_;
        }
        if (sample.route != DeliveryRoute::None && sample.route != route) {
            sample.delay.epoch = 0;
        }
        lastRoute_   = route;
        sample.route = route;
    }

    void DeliveryDiagnostics::finish(DeliverySample& sample, DeliveryOutcome outcome, uint64_t nowUs) {
        const auto completed = std::exchange(sample, {});
        if (completed.generation != generation_) {
            return;
        }
        auto& stats = routes_[completed.route];
        switch (outcome) {
            case DeliveryOutcome::Acknowledged:
                ++completed_;
                if (nowUs >= completed.startedUs) {
                    stats.ack.add(nowUs - completed.startedUs);
                    if (completed.delay.epoch != 0 && completed.startedUs != 0) {
                        study_.acknowledged(completed.delay, nowUs - completed.startedUs);
                    }
                }
                break;
            case DeliveryOutcome::SentOnly:
                ++sentOnly_;
                if (nowUs >= completed.startedUs) {
                    stats.sent.add(nowUs - completed.startedUs);
                }
                break;
            case DeliveryOutcome::Rejected:
                ++rejected_;
                ++stats.rejected;
                break;
            case DeliveryOutcome::Uncertain:
                ++uncertain_;
                ++stats.uncertain;
                break;
            case DeliveryOutcome::TimedOut:
                ++timeouts_;
                ++stats.timeouts;
                break;
            case DeliveryOutcome::Cancelled:
                ++cancelled_;
                ++stats.cancelled;
                break;
        }
    }

    void DeliveryDiagnostics::queue(size_t depth, bool accepted) {
        queuePeak_ = std::max(queuePeak_, depth);
        if (!accepted) {
            ++overflows_;
            drop(1);
        }
    }

    void DeliveryDiagnostics::drop(size_t count) {
        droppedKeys_ += count;
    }

    std::string DeliveryDiagnostics::json() const {
        using std::to_string;
        std::string result = R"({"version":1,"replacements":)" + to_string(replacements_) + R"(,"completed":)" + to_string(completed_) + R"(,"sentOnly":)" + to_string(sentOnly_) +
            R"(,"timeouts":)" + to_string(timeouts_) + R"(,"missingAck":)" + to_string(timeouts_ + uncertain_) + R"(,"uncertain":)" + to_string(uncertain_) + R"(,"rejected":)" +
            to_string(rejected_) + R"(,"cancelled":)" + to_string(cancelled_) + R"(,"switches":)" + to_string(switches_) + R"(,"droppedKeys":)" + to_string(droppedKeys_) +
            R"(,"overflows":)" + to_string(overflows_) + R"(,"queuePeak":)" + to_string(queuePeak_) + R"(,"routes":[)";
        for (const auto& [route, stats] : routes_) {
            if (result.back() != '[') {
                result += ',';
            }
            result += R"({"backend":")";
            result += routeName(route);
            result += R"(","acks":)" + to_string(stats.ack.count) + R"(,"medianUs":)" + stats.ack.percentile(50) + R"(,"p95Us":)" + stats.ack.percentile(95) + R"(,"sentOnly":)" +
                to_string(stats.sent.count) + R"(,"sendMedianUs":)" + stats.sent.percentile(50) + R"(,"sendP95Us":)" + stats.sent.percentile(95) + R"(,"timeouts":)" +
                to_string(stats.timeouts) + R"(,"rejected":)" + to_string(stats.rejected) + R"(,"uncertain":)" + to_string(stats.uncertain) + R"(,"cancelled":)" +
                to_string(stats.cancelled) + "}";
        }
        result += ']';
        if (const auto study = study_.json(); !study.empty()) {
            result += R"(,"postDelayStudy":)" + study;
        }
        result += '}';
        return result;
    }

    void DeliveryDiagnostics::clear() {
        const auto next     = generation_ + 1;
        const bool studying = study_.epoch() != 0;
        *this               = DeliveryDiagnostics{};
        generation_         = next;
        study_.enable(studying);
    }
} // namespace fcitx
