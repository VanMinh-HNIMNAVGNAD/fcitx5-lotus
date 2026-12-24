// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-auto-mode.h
 * @brief Pure typing-mode policy. The mode selected by the user stays independent of the active mode.
 */
#ifndef _SRC_LOTUS_AUTO_MODE_H_
#define _SRC_LOTUS_AUTO_MODE_H_

#include "common-export.h"
#include "lotus-mode.h"

#include <optional>
#include <string_view>

namespace fcitx {
    /// @brief Input field and delivery capabilities observed for one decision.
    struct AutoCapabilities {
        bool clientPreedit   = false;
        bool editable        = false;
        bool surrounding     = false;
        bool delivery        = false;
        bool superSmooth     = false;
        bool panelPreedit    = false;
    };

    /// @brief Read-only policy input. Exclusions apply only to automatic choices.
    struct AutoInput {
        AutoCapabilities         capabilities;
        std::optional<LotusMode> manual;
        std::optional<LotusMode> stable;
        LotusMode                current        = LotusMode::Preedit;
        bool                     password       = false;
        bool                     busy           = false;
        bool                     deliveryFailed = false;
    };

    /// @brief A missing mode forwards the key. A password decision also requires a context reset.
    struct AutoDecision {
        std::optional<LotusMode> mode;
        std::string_view         reason;
        bool                     discard = false;

        /// @brief Compare complete decisions including the explanation.
        bool operator==(const AutoDecision&) const = default;
    };

    /**
     * @brief Select a mode in priority order without accessing the desktop or mutating configuration.
     * @param input Rule, capabilities, busy state and session observations.
     * @return Mode and stable reason code for the status interface.
     */
    LOTUS_EXPORT AutoDecision chooseAutoMode(const AutoInput& input);
} // namespace fcitx

#endif // _SRC_LOTUS_AUTO_MODE_H_
