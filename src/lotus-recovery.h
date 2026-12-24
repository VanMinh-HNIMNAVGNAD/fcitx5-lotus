// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-recovery.h
 * @brief Recovery after a rejected request or missing deletion acknowledgements.
 */
#ifndef _SRC_LOTUS_RECOVERY_H_
#define _SRC_LOTUS_RECOVERY_H_

#include "common-export.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace fcitx {

    /// @brief A packet accepted by the socket still needs a frontend acknowledgement.
    enum class DeliveryResult : std::uint8_t {
        Rejected,
        Pending,
        Uncertain,
    };

    /// @brief Frontend observations for the current request, excluding the final trigger.
    struct DeletionProgress {
        size_t expected = 0;
        size_t echoed   = 0;
        bool   anchor   = false;
    };

    /**
     * @brief Recovers a timed out burst without issuing any additional deletion.
     * @param progress Backspaces forwarded to the original field.
     * @param removed Original suffix before editing, excluding the Smooth anchor.
     * @param added Composed suffix to use only after all deletions were observed.
     * @param trigger Original printable key, zero if none.
     * @return Text safe to append in the same uninterrupted input context.
     */
    LOTUS_EXPORT std::u32string recoverDeletion(DeletionProgress progress, std::u32string_view removed, std::u32string_view added, char32_t trigger);
} // namespace fcitx

#endif // _SRC_LOTUS_RECOVERY_H_
