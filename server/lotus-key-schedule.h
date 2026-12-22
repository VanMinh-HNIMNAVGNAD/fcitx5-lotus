// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "common-protocol.h"

#include <algorithm>
#include <chrono>
#include <limits>

/// One keyboard client owns the pending burst. Mouse events never reset its deadline.
class KeySchedule {
  public:
    using Clock = std::chrono::steady_clock;
    enum class Tap {
        None,
        Backspace,
        Pause
    };

    void cancel() {
        remaining_ = 0;
        pending_   = false;
    }

    bool receive(const KbMsg& msg, Clock::time_point now) {
        if (msg.op == KbOp::Cancel) {
            cancel();
            return true;
        }
        if (msg.op != KbOp::Backspace || msg.count == 0 || msg.count > std::numeric_limits<size_t>::max() - remaining_) {
            return false;
        }
        // As before, overlapping requests share one final Pause.
        remaining_ += msg.count;
        pending_  = true;
        interval_ = std::chrono::milliseconds(msg.interval > 0 ? std::min<uint32_t>(msg.interval, 1000) : 5);
        post_     = std::chrono::milliseconds(msg.postDelay);
        due_      = now + std::chrono::milliseconds(msg.preDelay);
        return true;
    }

    [[nodiscard]] int timeout(Clock::time_point now) const {
        if (!pending_) {
            return -1;
        }
        const auto ms = std::chrono::ceil<std::chrono::milliseconds>(due_ - now).count();
        return static_cast<int>(std::clamp<std::chrono::milliseconds::rep>(ms, 0, std::numeric_limits<int>::max()));
    }

    Tap takeDue(Clock::time_point now) {
        if (!pending_ || now < due_) {
            return Tap::None;
        }
        if (remaining_ == 0) {
            pending_ = false;
            return Tap::Pause;
        }
        --remaining_;
        due_ = now + interval_;
        if (remaining_ == 0) {
            due_ += post_;
        }
        return Tap::Backspace;
    }

  private:
    bool                      pending_   = false;
    size_t                    remaining_ = 0;
    Clock::time_point         due_{};
    std::chrono::milliseconds interval_{};
    std::chrono::milliseconds post_{};
};
