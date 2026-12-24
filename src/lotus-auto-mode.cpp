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
            return {.mode = std::nullopt, .reason = "password", .discard = true};
        }
        if (input.manual) {
            return {.mode = input.manual, .reason = available(*input.manual, input, true) ? "manual" : "unavailable"};
        }
        if (input.busy) {
            return {.mode = input.current, .reason = "deferred"};
        }
        if (input.stable && available(*input.stable, input, false)) {
            return {.mode = input.stable, .reason = "stable"};
        }
        if (input.capabilities.clientPreedit) {
            return {.mode = LotusMode::Preedit, .reason = "client-preedit"};
        }
        if (available(LotusMode::SurroundingText, input, false)) {
            return {.mode = LotusMode::SurroundingText, .reason = "surrounding"};
        }
        if (available(LotusMode::Smooth, input, false)) {
            return {.mode = input.capabilities.superSmooth ? LotusMode::SuperSmooth : LotusMode::Smooth, .reason = "verified"};
        }
        if (input.capabilities.panelPreedit) {
            return {.mode = LotusMode::Preedit, .reason = "panel-preedit"};
        }
        return {.mode = std::nullopt, .reason = "passthrough"};
    }
} // namespace fcitx
