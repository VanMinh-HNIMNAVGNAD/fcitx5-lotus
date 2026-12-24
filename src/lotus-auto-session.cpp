// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-auto-session.cpp
 * @brief Per-application delivery history without input text or persistent context IDs.
 */
#include "lotus-auto-session.h"

namespace fcitx {
    AutoHistory AutoSession::observe(const AutoSessionKey& key, std::optional<DeliveryRoutes> connected) {
        constexpr size_t maxEntries = 256;
        if (entries_.size() >= maxEntries && !entries_.contains(key)) {
            entries_.erase(entries_.begin());
        }
        auto& entry = entries_[key];
        if (!connected) {
            return entry.history;
        }
        // A reconnect on one route is not evidence that another route recovered.
        const auto changed = static_cast<DeliveryRoutes>(*connected ^ entry.connected);
        entry.connected    = *connected;
        entry.failed &= ~changed;
        entry.history.blocked &= ~changed;
        entry.history.verifiedSuper &= ~changed;
        return entry.history;
    }

    void AutoSession::success(const AutoSessionKey& key, LotusMode mode, DeliveryRoute route) {
        const auto it = entries_.find(key);
        if (it == entries_.end() || mode == LotusMode::Off || mode == LotusMode::Emoji) {
            return;
        }
        auto&      entry = it->second;
        const auto bit   = deliveryBit(route);
        if ((mode == LotusMode::Smooth || mode == LotusMode::SuperSmooth) && (entry.connected & bit) == 0) {
            return;
        }
        entry.failed &= ~bit;
        entry.history.blocked &= ~bit;
        if (mode == LotusMode::SuperSmooth) {
            entry.history.verifiedSuper |= bit;
        }
        entry.history.stable = mode;
    }

    void AutoSession::failure(const AutoSessionKey& key, DeliveryRoute route) {
        const auto it  = entries_.find(key);
        const auto bit = deliveryBit(route);
        if (it == entries_.end() || (it->second.connected & bit) == 0) {
            return;
        }
        auto& entry = it->second;
        if ((entry.failed & bit) != 0) {
            entry.history.blocked |= bit;
            entry.history.verifiedSuper &= ~bit;
        }
        entry.failed |= bit;
    }

    void AutoSession::retry(const std::string& program) {
        std::erase_if(entries_, [&program](const auto& pair) { return pair.first.program == program; });
    }

    void AutoSession::clear() {
        entries_.clear();
    }
} // namespace fcitx
