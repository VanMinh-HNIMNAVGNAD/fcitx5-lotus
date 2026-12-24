// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-auto-session.h
 * @brief Short-lived automatic mode history scoped to a program, Fcitx frontend and display.
 */
#ifndef _SRC_LOTUS_AUTO_SESSION_H_
#define _SRC_LOTUS_AUTO_SESSION_H_

#include "lotus-runtime.h"

#include <compare>
#include <map>
#include <optional>
#include <string>

namespace fcitx {
    /// @brief Session keys are never serialized or included in diagnostic snapshots.
    struct AutoSessionKey {
        std::string program;
        std::string frontend;
        std::string display;
        std::string wayland;
        std::string x11;

        /// @brief Compare each component separately to avoid ambiguous composite strings.
        auto operator<=>(const AutoSessionKey&) const = default;
    };

    using DeliveryRoutes = std::uint8_t;

    /// @brief One bit for each device that can deliver a replacement burst.
    constexpr DeliveryRoutes deliveryBit(DeliveryRoute route) {
        switch (route) {
            case DeliveryRoute::AppHook: return 1U;
            case DeliveryRoute::Wayland: return 2U;
            case DeliveryRoute::X11: return 4U;
            case DeliveryRoute::Uinput: return 8U;
            default: return 0U;
        }
    }

    /// @brief A stable mode is a preference, never a pin or a substitute for capability checks.
    struct AutoHistory {
        std::optional<LotusMode> stable;
        DeliveryRoutes           blocked       = 0;
        DeliveryRoutes           verifiedSuper = 0;
    };

    /// @brief Bound the number of remembered contexts and keep all failure state in memory.
    class LOTUS_EXPORT AutoSession {
      public:
        /// @brief Observe backend connection changes and return the current preference and exclusions.
        [[nodiscard]] AutoHistory observe(const AutoSessionKey& key, std::optional<DeliveryRoutes> connected = std::nullopt);

        /// @brief Record a completed composition or a delivery with an actual response.
        void success(const AutoSessionKey& key, LotusMode mode, DeliveryRoute route);

        /// @brief Exclude a route after two failures without a successful response between them.
        void failure(const AutoSessionKey& key, DeliveryRoute route);

        /// @brief Allow a new attempt after the user removes an application pin or chooses Default Typing.
        void retry(const std::string& program);

        /// @brief Forget all session state when the feature is disabled.
        void clear();

      private:
        struct Entry {
            AutoHistory    history;
            DeliveryRoutes connected = 0;
            DeliveryRoutes failed    = 0;
        };
        std::map<AutoSessionKey, Entry> entries_;
    };
} // namespace fcitx

#endif // _SRC_LOTUS_AUTO_SESSION_H_
