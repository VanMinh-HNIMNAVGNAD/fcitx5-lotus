// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-runtime.h
 * @brief Versioned session status exported by the running addon.
 */
#ifndef _SRC_LOTUS_RUNTIME_H_
#define _SRC_LOTUS_RUNTIME_H_

#include "lotus-dbus.h"
#include "lotus-mode.h"

#include <cstdint>
#include <functional>
#include <string>

namespace fcitx {
    /// @brief Routes actually used for text replacement.
    enum class DeliveryRoute : std::uint8_t {
        None,
        AppHook,
        Wayland,
        X11,
        Uinput,
        Surrounding,
    };

    /// @brief Stable names for the status and diagnostic interfaces.
    LOTUS_EXPORT const char* routeName(DeliveryRoute route);

    /// @brief Read-only snapshot. Never expose context identifiers or input text.
    struct RuntimeStatus {
        LotusMode     selectedMode    = LotusMode::Preedit;
        LotusMode     activeMode      = LotusMode::Preedit;
        DeliveryRoute backend         = DeliveryRoute::None;
        bool          uinputAvailable = false;
        bool          autoMode        = false;
        std::string   reason;
    };

    /// @brief Answers to the D-Bus methods, called on the owning thread. An empty one leaves its method unknown.
    struct RuntimeHandlers {
        std::function<RuntimeStatus()> status;           ///< Snapshot at call time.
        std::function<std::string()>   readDiagnostics;  ///< Session diagnostics, computed only on request.
        std::function<void()>          clearDiagnostics; ///< Clears the aggregate statistics.
    };

    /// @brief Private session-bus connection dispatched on the Fcitx main loop.
    class LOTUS_EXPORT LotusRuntime {
      public:
        static constexpr auto kService   = "org.fcitx.Fcitx5.Lotus";
        static constexpr auto kPath      = "/org/fcitx/Fcitx5/Lotus";
        static constexpr auto kInterface = "org.fcitx.Fcitx5.Lotus1";

        /// @brief Acquire the name without replacing an existing owner. Return the poll descriptor, or -1.
        int open();

        /// @brief Respond to pending calls without waiting. Return false on disconnect.
        bool process();

        /// @brief Build a reply to a method call. Ignore non-method messages.
        [[nodiscard]] DbusMessagePtr replyTo(DBusMessage* request) const;

        /// @brief Replaces the answers to all methods.
        void setHandlers(RuntimeHandlers handlers);

      private:
        DbusConnectionPtr connection_;
        RuntimeHandlers   handlers_;
    };
} // namespace fcitx

#endif // _SRC_LOTUS_RUNTIME_H_
