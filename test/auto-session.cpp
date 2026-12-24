// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file auto-session.cpp
 * @brief Disconnection, repeated failures, retry, stable choices and manual pins in an isolated session.
 */
#include "lotus-auto-mode.h"
#include "lotus-auto-session.h"
#include "test-utils.h"

#include <array>

int main() {
    using namespace fcitx;
    AutoSession          session;
    const AutoSessionKey editor{.program = "editor", .frontend = "dbus", .display = "display", .wayland = "wayland-1", .x11 = ":0"};
    const AutoSessionKey temp{.program = "ctx_1", .frontend = "dbus", .display = "display", .wayland = "wayland-1", .x11 = ":0"};
    constexpr auto       all    = static_cast<DeliveryRoutes>(15);
    const auto           decide = [&](DeliveryRoutes connected, std::optional<LotusMode> pin = {}) {
        const auto history = session.observe(editor, connected);
        AutoInput  input{};
        input.capabilities.delivery     = connected != 0;
        input.capabilities.panelPreedit = true;
        input.capabilities.superSmooth  = (history.verifiedSuper & connected) != 0;
        input.manual                    = pin;
        input.stable                    = history.stable;
        input.deliveryFailed            = (connected & ~history.blocked) == 0;
        return chooseAutoMode(input);
    };
    constexpr auto uinput = deliveryBit(DeliveryRoute::Uinput);
    check("start with a verified connection", decide(uinput).mode == LotusMode::Smooth);
    session.success(editor, LotusMode::Smooth, DeliveryRoute::Uinput);
    check("reuse", decide(uinput).reason == "stable");
    for (const auto member : {&AutoSessionKey::program, &AutoSessionKey::frontend, &AutoSessionKey::display, &AutoSessionKey::wayland, &AutoSessionKey::x11}) {
        auto other = editor;
        (other.*member) += "-other";
        check("different application, frontend or display", !session.observe(other, uinput).stable);
    }
    session.failure(editor, DeliveryRoute::Uinput);
    check("one failure does not flap", decide(uinput).reason == "stable");
    session.success(editor, LotusMode::Smooth, DeliveryRoute::Uinput);
    session.failure(editor, DeliveryRoute::Uinput);
    check("success clears one failure", decide(uinput).reason == "stable");
    session.failure(editor, DeliveryRoute::Uinput);
    check("exclude after two", decide(uinput).reason == "panel-preedit");
    check("manual choice respected", decide(uinput, LotusMode::SuperSmooth).reason == "manual");
    check("missing manual route reported", decide(0, LotusMode::Smooth).reason == "unavailable");
    check("fall back at disconnect", decide(0).mode == LotusMode::Preedit);
    session.success(editor, LotusMode::Preedit, DeliveryRoute::None);
    for (int i = 0; i < 256; ++i) {
        check("stable after reconnect", decide(i % 2 == 0 ? uinput : 0).mode == LotusMode::Preedit);
    }
    session.retry(editor.program);
    check("remove pin and retry", decide(uinput).mode == LotusMode::Smooth);
    session.success(editor, LotusMode::SuperSmooth, DeliveryRoute::Uinput);
    check("SuperSmooth confirmed", decide(uinput).mode == LotusMode::SuperSmooth);
    check("new connection needs fresh verification", decide(deliveryBit(DeliveryRoute::Wayland)).mode == LotusMode::Smooth);
    constexpr std::array routes{DeliveryRoute::AppHook, DeliveryRoute::Wayland, DeliveryRoute::X11, DeliveryRoute::Uinput};
    for (const auto route : routes) {
        const auto bit = deliveryBit(route);
        session.retry(editor.program);
        static_cast<void>(session.observe(editor, all));
        session.failure(editor, route);
        session.failure(editor, route);
        check("block only affected backend", session.observe(editor, all).blocked == bit);
        check("other connection changing is insufficient", session.observe(editor, bit).blocked == bit);
        check("retry individual backend on reconnect", session.observe(editor, 0).blocked == 0 && session.observe(editor, all).blocked == 0);
        session.failure(editor, route);
        session.failure(editor, route);
        session.retry(editor.program);
        check("explicit retry", session.observe(editor, all).blocked == 0);
    }
    static_cast<void>(session.observe(temp, all));
    session.success(temp, LotusMode::Smooth, DeliveryRoute::AppHook);
    session.clear();
    session.success(temp, LotusMode::Smooth, DeliveryRoute::AppHook);
    check("clear ignores late success", !session.observe(temp, all).stable);
    AutoSession restarted;
    check("temporary key absent in a fresh session", !restarted.observe(temp, all).stable);
    return checkExitCode("Auto session: reconnect, pins, isolation, four backend exclusions, retry and restart passed");
}
