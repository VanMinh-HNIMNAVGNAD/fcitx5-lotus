// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file auto-mode.cpp
 * @brief Every branch, all capability combinations, legacy mode IDs and privacy precedence.
 */
#include "lotus-auto-mode.h"
#include "test-utils.h"

#include <array>
#include <optional>

int main() {
    using fcitx::AutoDecision;
    using fcitx::LotusMode;
    fcitx::AutoInput input{};
    const auto       expect = [&input](AutoDecision decision) {
        const auto actual = fcitx::chooseAutoMode(input);
        check(decision.reason, actual == decision && actual == fcitx::chooseAutoMode(input));
    };
    input.password = true;
    input.busy     = true;
    input.manual   = LotusMode::SuperSmooth;
    expect({.mode = std::nullopt, .reason = "password", .discard = true});
    input.password = false;
    expect({.mode = LotusMode::SuperSmooth, .reason = "unavailable"});
    input.capabilities.delivery = true;
    expect({.mode = LotusMode::SuperSmooth, .reason = "manual"});
    input.manual.reset();
    input.current = LotusMode::SurroundingText;
    input.stable  = LotusMode::Smooth;
    expect({.mode = LotusMode::SurroundingText, .reason = "deferred"});
    input.busy                       = false;
    input.capabilities.clientPreedit = true;
    expect({.mode = LotusMode::Smooth, .reason = "stable"});
    input.stable = LotusMode::SuperSmooth;
    expect({.mode = LotusMode::Preedit, .reason = "client-preedit"});
    input.capabilities.clientPreedit = false;
    input.capabilities.editable      = true;
    input.capabilities.surrounding   = true;
    expect({.mode = LotusMode::SurroundingText, .reason = "surrounding"});
    input.capabilities.surrounding = false;
    expect({.mode = LotusMode::Smooth, .reason = "verified"});
    input.stable.reset();
    input.capabilities.superSmooth = true;
    expect({.mode = LotusMode::SuperSmooth, .reason = "verified"});
    input.deliveryFailed            = true;
    input.capabilities.panelPreedit = true;
    expect({.mode = LotusMode::Preedit, .reason = "panel-preedit"});
    input.capabilities.panelPreedit = false;
    expect({.mode = std::nullopt, .reason = "passthrough"});

    constexpr std::array modes{LotusMode::Off,     LotusMode::Smooth, LotusMode::Smooth, LotusMode::SuperSmooth, LotusMode::SurroundingText,
                               LotusMode::Preedit, LotusMode::Emoji,  LotusMode::Smooth};
    int                  id = 0;
    for (const auto mode : modes) {
        check("legacy mode ID", fcitx::intToMode(id++) == mode);
        check("manual round-trip", fcitx::intToMode(fcitx::modeToInt(mode)) == mode);
    }
    for (unsigned mask = 0; mask < 128; ++mask) {
        input.capabilities   = {.clientPreedit = (mask & 1U) != 0,
                                .editable      = (mask & 2U) != 0,
                                .surrounding   = (mask & 4U) != 0,
                                .delivery      = (mask & 8U) != 0,
                                .superSmooth   = (mask & 16U) != 0,
                                .panelPreedit  = (mask & 32U) != 0};
        input.deliveryFailed = (mask & 64U) != 0;
        for (const auto mode : modes) {
            input.stable = mode;
            input.manual.reset();
            const auto decision = fcitx::chooseAutoMode(input);
            check("automatic never disables typing or opens emoji", decision.mode != LotusMode::Off && decision.mode != LotusMode::Emoji);
            check("verified SuperSmooth only", decision.mode != LotusMode::SuperSmooth || (input.capabilities.delivery && input.capabilities.superSmooth && !input.deliveryFailed));
            input.manual = mode;
            check("respect manual mode", fcitx::chooseAutoMode(input).mode == mode);
        }
    }
    return checkExitCode("Auto: eight decision branches, legacy IDs and 1024 combinations passed");
}
