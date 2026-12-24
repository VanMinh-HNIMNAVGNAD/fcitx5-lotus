// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file diagnostics-addon.cpp
 * @brief Drive the real addon with a simulated uinput peer, then verify the aggregate session.
 */
#include "engine-fixture.h"
#include "kb-socket-listener.h"

#include <string>

int main() {
    configureTestPaths("fcitx5-lotus-diagnostics-addon");
    TestInstance       fixture;
    fcitx::LotusEngine engine(&fixture.instance);
    KbSocketListener   listener;
    if (!listener.valid()) {
        return 1;
    }
    fcitx::RawConfig config;
    config.setValueByPath("Mode", "Uinput (Super Smooth)");
    config.setValueByPath("InputMethod", "Telex");
    config.setValueByPath("PreferVirtualKeyboard", "False");
    engine.setConfig(config);
    fcitx::InputMethodEntry entry("lotus", "Lotus", "vi", "lotus");
    TestInputContext        context(&fixture.instance, "synthetic-private-app");
    gainFocus(engine, entry, context);
    auto& stats = engine.diagnostics();
    auto  empty = stats.json();
    if (!sendKey(engine, entry, context, FcitxKey_a, false) || !sendKey(engine, entry, context, FcitxKey_s, true)) {
        return 1;
    }
    KbMsg msg{};
    if (!listener.receiveBackspace(msg, "measure actual wire request") || !sendKey(engine, entry, context, FcitxKey_n, true)) {
        return 1;
    }
    for (size_t i = 0; i < msg.count; ++i) {
        if (!sendKey(engine, entry, context, FcitxKey_BackSpace, false)) {
            return 1;
        }
    }
    if (!sendKey(engine, entry, context, FcitxKey_Pause, true)) {
        return 1;
    }
    const auto result = stats.json();
    check("one completed request", result.find(R"("replacements":1,"completed":1)") != std::string::npos);
    check("queue peak", result.find(R"("queuePeak":1)") != std::string::npos);
    check("backend", result.find(R"("backend":"uinput","acks":1)") != std::string::npos);
    check("no content or program name", result.find("synthetic-private-app") == std::string::npos && result.find("á") == std::string::npos);
    stats.clear();
    context.setCapabilityFlags(fcitx::CapabilityFlag::Password);
    if (!sendKey(engine, entry, context, FcitxKey_a, false) || !sendKey(engine, entry, context, FcitxKey_s, false)) {
        return 1;
    }
    check("password field stays out of statistics", stats.json() == empty && !listener.tryReceive(msg));
    return checkExitCode("addon diagnostics: one acknowledgement, buffer, privacy and reset passed");
}
