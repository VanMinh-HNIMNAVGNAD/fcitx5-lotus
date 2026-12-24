// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file delivery-matrix.cpp
 * @brief The same success, rejection, partial, cancellation and late-reply cases on all delivery routes.
 */
#include "lotus-delivery.h"
#include "lotus-runtime.h"
#include "test-utils.h"

#include <array>
#include <string>

namespace {
    using fcitx::DeliveryResult;
    using fcitx::DeliveryRoute;

    enum class Scenario : std::uint8_t {
        Success,
        Rejected,
        Partial,
        Cancelled,
        Late
    };

    /// @brief A three-key device with configurable progress. Applied keys are counted independently of echoes.
    class SimulatedDelivery {
      public:
        explicit SimulatedDelivery(DeliveryRoute route) : route_(route) {}

        void run(Scenario scenario) {
            ++attempts_;
            const bool accepted = scenario == Scenario::Success || scenario == Scenario::Late;
            if (scenario == Scenario::Cancelled || scenario == Scenario::Late) {
                active_ = false;
            }
            if (scenario == Scenario::Success) {
                applied_ = 3;
            } else if (scenario == Scenario::Partial) {
                applied_ = 1;
            }
            // A direct Wayland client and an XTest worker may apply a tap without echoing it.
            const bool echo = route_ == DeliveryRoute::Uinput || route_ == DeliveryRoute::AppHook;
            echoes_         = echo ? applied_ : 0;
            if (route_ == DeliveryRoute::AppHook) {
                const int failure = applied_ != 0 ? -EINPROGRESS : -EAGAIN;
                observe(fcitx::hookResult(accepted ? 0 : failure));
            } else {
                observe(fcitx::burstResult(accepted, applied_ != 0));
            }
            if (scenario == Scenario::Late || scenario == Scenario::Cancelled) {
                observe(DeliveryResult::Rejected);
                observe(DeliveryResult::Pending);
            }
        }

        [[nodiscard]] bool matches(Scenario scenario) const {
            switch (scenario) {
                case Scenario::Success: return attempts_ == 1 && applied_ == 3 && completed_ == 1;
                case Scenario::Rejected: return attempts_ == 2 && applied_ == 3 && completed_ == 1;
                case Scenario::Partial: return attempts_ == 1 && applied_ == 1 && completed_ == 0;
                case Scenario::Cancelled:
                case Scenario::Late: return attempts_ == 1 && applied_ == 0 && completed_ == 0;
            }
            return false;
        }

      private:
        void observe(DeliveryResult result) {
            if (fcitx::mayRetryDelivery(result, active_, echoes_)) {
                ++attempts_;
                applied_ += 3;
                ++completed_;
            } else if (active_ && result == DeliveryResult::Pending) {
                ++completed_;
            }
            active_ = false;
        }

        DeliveryRoute route_;
        bool          active_    = true;
        size_t        attempts_  = 0;
        size_t        completed_ = 0;
        size_t        applied_   = 0;
        size_t        echoes_    = 0;
    };
} // namespace

int main() {
    constexpr std::array routes{DeliveryRoute::AppHook, DeliveryRoute::Wayland, DeliveryRoute::X11, DeliveryRoute::Uinput};
    for (const auto route : routes) {
        for (const auto scenario : {Scenario::Success, Scenario::Rejected, Scenario::Partial, Scenario::Cancelled, Scenario::Late}) {
            SimulatedDelivery device(route);
            device.run(scenario);
            check(std::string(fcitx::routeName(route)) + " case " + std::to_string(static_cast<unsigned>(scenario)), device.matches(scenario));
        }
    }
    for (int status : {-EINPROGRESS, -EIO, -ECANCELED, -ETIMEDOUT, -9999}) {
        check("uncertain hook completion must not fall back", !fcitx::mayRetryDelivery(fcitx::hookResult(status), true, 0));
    }
    check("rejection after an observed key", !fcitx::mayRetryDelivery(DeliveryResult::Rejected, true, 1));
    check("failed flush after tap", fcitx::burstResult(false, true) == DeliveryResult::Uncertain);
    check("failed keymap before first tap", fcitx::burstResult(false, false) == DeliveryResult::Rejected);
    return checkExitCode("Delivery matrix: four simulated backends x five outcomes, hook errors and failed flush passed");
}
