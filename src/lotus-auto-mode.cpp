// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-auto-mode.cpp
 * @brief Deterministic mode selection without changing legacy mode identifiers.
 */
#include "lotus-auto-mode.h"

namespace fcitx {
    namespace {
        bool available(LotusMode mode, const AutoInput& input, bool manual) {
            const auto& caps = input.capabilities;
            switch (mode) {
                case LotusMode::Off:
                case LotusMode::Emoji: return manual;
                case LotusMode::Preedit: return caps.clientPreedit || caps.panelPreedit;
                case LotusMode::SurroundingText: return caps.editable && caps.surrounding;
                case LotusMode::Smooth: return caps.delivery && (manual || !input.deliveryFailed);
                case LotusMode::SuperSmooth: return caps.delivery && (manual || (caps.superSmooth && !input.deliveryFailed));
            }
            return false;
        }
    } // namespace

    AutoDecision chooseAutoMode(const AutoInput& input) {
        if (input.password) {
            return {std::nullopt, "password", true};
        }
        if (input.manual) {
            return {input.manual, available(*input.manual, input, true) ? "manual" : "unavailable"};
        }
        if (input.busy) {
            return {input.current, "deferred"};
        }
        if (input.stable && available(*input.stable, input, false)) {
            return {input.stable, "stable"};
        }
        if (input.capabilities.clientPreedit) {
            return {LotusMode::Preedit, "client-preedit"};
        }
        if (available(LotusMode::SurroundingText, input, false)) {
            return {LotusMode::SurroundingText, "surrounding"};
        }
        if (available(LotusMode::Smooth, input, false)) {
            return {input.capabilities.superSmooth ? LotusMode::SuperSmooth : LotusMode::Smooth, "verified"};
        }
        if (input.capabilities.panelPreedit) {
            return {LotusMode::Preedit, "panel-preedit"};
        }
        return {std::nullopt, "passthrough"};
    }
} // namespace fcitx
