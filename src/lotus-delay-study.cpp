// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-delay-study.cpp
 * @brief Compare the scheduled post-delay with a bounded proposal, retaining only sums.
 */
#include "lotus-delay-study.h"

#include <algorithm>

namespace fcitx {
    void DelayProbe::configure(const LotusAppRuleSetting& rule, int postDelay, int backspaceInterval, int commitInterval) {
        if (rule.postDelay > 0 || rule.backspaceInterval > 0 || rule.commitInterval > 0) {
            epoch = 0;
            return;
        }
        postMs      = postDelay;
        backspaceMs = backspaceInterval;
        commitMs    = commitInterval;
    }

    void DelayProbe::echo(int64_t nowMs) {
        if (nowMs < 0 || nowMs < previousEchoMs) {
            epoch = 0;
            return;
        }
        if (previousEchoMs >= 0) {
            gapMs = std::max(gapMs, nowMs - previousEchoMs);
        }
        previousEchoMs = nowMs;
    }

    void DelayStudy::enable(bool enabled) {
        if (enabled_ != enabled) {
            enabled_ = enabled;
            clear();
        }
    }

    void DelayStudy::clear() {
        const auto next   = generation_ + 1;
        const bool active = enabled_;
        *this             = DelayStudy{};
        generation_       = next;
        enabled_          = active;
    }

    uint64_t DelayStudy::epoch() const {
        return enabled_ ? generation_ : 0;
    }

    int DelayStudy::propose(int usedMs, int backspaceMs, int64_t echoGapMs) {
        // Compare a smaller settle window against the actual configured or adaptive
        // delay. Compensate for echo jitter without charging for deliberate pacing.
        constexpr int stepMs      = 2;
        constexpr int windowMs    = 8;
        constexpr int maxJitterMs = 32;
        const int     base        = std::clamp(usedMs, 1, 1000);
        const auto    jitter      = std::clamp<int64_t>(std::max<int64_t>(echoGapMs, 0) - std::clamp(backspaceMs, 1, 1000), 0, maxJitterMs);
        return std::clamp(windowMs + static_cast<int>(jitter), std::max(1, base - stepMs), std::min(1000, base + stepMs));
    }

    void DelayStudy::acknowledged(const DelayProbe& probe, uint64_t completionUs) {
        if (!enabled_ || probe.epoch != generation_ || probe.gapMs < 0 || probe.postMs <= 0 || probe.backspaceMs <= 0 || probe.commitMs <= 0) {
            return;
        }
        ++samples_;
        postTotal_ += static_cast<uint64_t>(probe.postMs);
        proposedTotal_ += static_cast<uint64_t>(propose(probe.postMs, probe.backspaceMs, probe.gapMs));
        gapTotal_ += static_cast<uint64_t>(probe.gapMs);
        backspaceTotal_ += static_cast<uint64_t>(probe.backspaceMs);
        commitTotal_ += static_cast<uint64_t>(probe.commitMs);
        completionTotal_ += completionUs;
    }

    std::string DelayStudy::json() const {
        if (!enabled_) {
            return {};
        }
        using std::to_string;
        return R"({"samples":)" + to_string(samples_) + R"(,"postDelayMsTotal":)" + to_string(postTotal_) + R"(,"proposedMsTotal":)" + to_string(proposedTotal_) +
            R"(,"echoGapMsTotal":)" + to_string(gapTotal_) + R"(,"backspaceIntervalMsTotal":)" + to_string(backspaceTotal_) + R"(,"commitIntervalMsTotal":)" +
            to_string(commitTotal_) + R"(,"completionUsTotal":)" + to_string(completionTotal_) + "}";
    }
} // namespace fcitx
