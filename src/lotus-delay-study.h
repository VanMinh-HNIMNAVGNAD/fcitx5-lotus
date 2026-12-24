// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-delay-study.h
 * @brief Bounded post-delay comparison. This module cannot change the timing of a request.
 */
#ifndef _SRC_LOTUS_DELAY_STUDY_H_
#define _SRC_LOTUS_DELAY_STUDY_H_

#include "common-export.h"
#include "lotus-mode.h"

#include <cstdint>
#include <string>

namespace fcitx {
    /// @brief Timing data for one uninterrupted burst. Contains no keys, text or client identifiers.
    struct LOTUS_EXPORT DelayProbe {
        uint64_t epoch          = 0;
        int      postMs         = 0;
        int      backspaceMs    = 0;
        int      commitMs       = 0;
        int64_t  previousEchoMs = -1;
        int64_t  gapMs          = -1;

        /// @brief Exclude any per-app timing override from the study.
        void configure(const LotusAppRuleSetting& rule, int postDelay, int backspaceInterval, int commitInterval);

        /// @brief Observe spacing between two echoes, excluding the initial commit barrier.
        void echo(int64_t nowMs);
    };

    /// @brief Aggregate only confirmed observations. Disabling or clearing invalidates all in-flight probes.
    class LOTUS_EXPORT DelayStudy {
      public:
        /// @brief Enable or disable shadow mode. Never change live settings.
        void enable(bool enabled);

        /// @brief Remove accumulated values, keeping the current opt-in.
        void clear();

        /// @brief Return a snapshot of the current epoch, or zero for a disabled study.
        [[nodiscard]] uint64_t epoch() const;

        /// @brief Suggest a change of at most two milliseconds within the existing delay range.
        [[nodiscard]] static int propose(int usedMs, int backspaceMs, int64_t echoGapMs);

        /// @brief Add one acknowledged, uninterrupted sample with measured completion time in microseconds.
        void acknowledged(const DelayProbe& probe, uint64_t completionUs);

        /// @brief Return an optional field value for the version 1 diagnostics payload.
        [[nodiscard]] std::string json() const;

      private:
        bool     enabled_         = false;
        uint64_t generation_      = 1;
        uint64_t samples_         = 0;
        uint64_t postTotal_       = 0;
        uint64_t proposedTotal_   = 0;
        uint64_t gapTotal_        = 0;
        uint64_t backspaceTotal_  = 0;
        uint64_t commitTotal_     = 0;
        uint64_t completionTotal_ = 0;
    };
} // namespace fcitx

#endif // _SRC_LOTUS_DELAY_STUDY_H_
