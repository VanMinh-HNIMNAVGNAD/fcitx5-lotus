// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-diagnostics.h
 * @brief Aggregate, session-only delivery counters owned by the Fcitx main loop.
 */
#ifndef _SRC_LOTUS_DIAGNOSTICS_H_
#define _SRC_LOTUS_DIAGNOSTICS_H_

#include "lotus-runtime.h"
#include "lotus-delay-study.h"

#include <cstdint>
#include <map>
#include <string>

namespace fcitx {
    /// @brief Terminal outcomes. Only the first two have a valid duration.
    enum class DeliveryOutcome : std::uint8_t {
        Acknowledged,
        SentOnly,
        Rejected,
        Uncertain,
        TimedOut,
        Cancelled,
    };

    /// @brief Opaque to callers except the route, never stores user input.
    struct DeliverySample {
        uint64_t      generation = 0;
        uint64_t      startedUs  = 0;
        DeliveryRoute route      = DeliveryRoute::None;
        DelayProbe    delay{};
    };

    /// @brief Main-thread counters. A cleared session cannot be repopulated by a late callback.
    class LOTUS_EXPORT DeliveryDiagnostics {
      public:
        /// @brief Enable or clear the independent timing study. No change to regular counters.
        void enableDelayStudy(bool enabled);

        /// @brief Start a replacement at the triggering key's monotonic timestamp.
        [[nodiscard]] DeliverySample begin(uint64_t startedUs);

        /// @brief Record a route change without counting a fallback as a second replacement.
        void route(DeliverySample& sample, DeliveryRoute route);

        /// @brief Finalize a sample at most once. Ignore stale, cleared or duplicate completions.
        void finish(DeliverySample& sample, DeliveryOutcome outcome, uint64_t nowUs);

        /// @brief Observe a queue insertion attempt, including overflow.
        void queue(size_t depth, bool accepted);

        /// @brief Count keys discarded on reset or skipped because they are not replayable.
        void drop(size_t count);

        /// @brief Return a versioned JSON snapshot with separate acknowledgement and send times.
        [[nodiscard]] std::string json() const;

        /// @brief Discard all measurements and invalidate outstanding samples.
        void clear();

      private:
        struct Histogram {
            std::map<uint64_t, uint64_t> buckets;
            uint64_t                     count = 0;
            void                         add(uint64_t elapsedUs);
            [[nodiscard]] std::string    percentile(uint64_t percent) const;
        };

        struct RouteStats {
            Histogram ack;
            Histogram sent;
            uint64_t  timeouts  = 0;
            uint64_t  rejected  = 0;
            uint64_t  uncertain = 0;
            uint64_t  cancelled = 0;
        };

        DelayStudy                          study_;
        uint64_t                            generation_   = 1;
        uint64_t                            replacements_ = 0;
        uint64_t                            completed_    = 0;
        uint64_t                            sentOnly_     = 0;
        uint64_t                            timeouts_     = 0;
        uint64_t                            uncertain_    = 0;
        uint64_t                            rejected_     = 0;
        uint64_t                            cancelled_    = 0;
        uint64_t                            switches_     = 0;
        uint64_t                            droppedKeys_  = 0;
        uint64_t                            overflows_    = 0;
        size_t                              queuePeak_    = 0;
        DeliveryRoute                       lastRoute_    = DeliveryRoute::None;
        std::map<DeliveryRoute, RouteStats> routes_;
    };
} // namespace fcitx

#endif // _SRC_LOTUS_DIAGNOSTICS_H_
