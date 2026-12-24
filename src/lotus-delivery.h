// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-delivery.h
 * @brief Delivery decisions common to the keyboard backends. A transport error is not proof of rejection.
 */
#ifndef _SRC_LOTUS_DELIVERY_H_
#define _SRC_LOTUS_DELIVERY_H_

#include "lotus-recovery.h"

#include <cerrno>

namespace fcitx {
    /// @brief After the first tap, even a failed flush can leave visible changes.
    constexpr DeliveryResult burstResult(bool accepted, bool issuedKeys) {
        if (accepted) {
            return DeliveryResult::Pending;
        }
        return issuedKeys ? DeliveryResult::Uncertain : DeliveryResult::Rejected;
    }

    /// @brief The hook protocol marks partial application as EINPROGRESS. Unknown failures must not cause deletion replay.
    constexpr DeliveryResult hookResult(int status) {
        switch (status) {
            case 0: return DeliveryResult::Pending;
            case -ENOTCONN:
            case -EINVAL:
            case -EAGAIN:
            case -ENOENT:
            case -EPIPE:
            case -ECONNRESET: return DeliveryResult::Rejected;
            default: return DeliveryResult::Uncertain;
        }
    }

    /// @brief A stale reply, a cancellation or any visible progress overrides even an explicit rejection.
    constexpr bool mayRetryDelivery(DeliveryResult result, bool current, size_t echoes) {
        return current && echoes == 0 && result == DeliveryResult::Rejected;
    }
} // namespace fcitx

#endif // _SRC_LOTUS_DELIVERY_H_
