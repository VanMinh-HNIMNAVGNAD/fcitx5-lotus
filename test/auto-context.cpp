// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file auto-context.cpp
 * @brief Upgrade from a legacy configuration, respect app pins, and isolate fields and passwords.
 */
#include "engine-fixture.h"
#include "lotus-utils.h"

#include <filesystem>
#include <fstream>

int main() {
    constexpr auto name = "fcitx5-lotus-auto-context";
    configureTestPaths(name);
    {
        std::ofstream rules(std::filesystem::temp_directory_path() / name / "config/fcitx5/conf/lotus-app-rules.conf");
        rules << "pinned=0\nctx_stale=1\n";
        if (!rules) {
            return 1;
        }
    }
    TestInstance       fixture;
    fcitx::LotusEngine engine(&fixture.instance);
    fcitx::RawConfig   config;
    config.setValueByPath("Mode", "Surrounding Text");
    engine.setConfig(config);
    fcitx::InputMethodEntry entry("lotus", "Lotus", "vi", "lotus");
    TestInputContext        first(&fixture.instance, "editor");
    TestInputContext        second(&fixture.instance, "pinned");
    first.setCapabilityFlags(fcitx::CapabilityFlag::Preedit);
    second.setCapabilityFlags(fcitx::CapabilityFlag::Preedit);
    gainFocus(engine, entry, first);
    check("upgrade keeps configured mode", !*engine.config().autoMode && currentMode() == fcitx::LotusMode::SurroundingText);
    check("ignore stale transient rule", engine.getAppRuleSetting("ctx_stale").mode == fcitx::LotusMode::SurroundingText);
    config.setValueByPath("AutoMode", "True");
    config.setValueByPath("RememberAutoMode", "True");
    engine.setConfig(config);
    check("prefer client preedit without rewriting mode", currentMode() == fcitx::LotusMode::Preedit && *engine.config().mode == fcitx::LotusMode::SurroundingText);
    if (!sendKey(engine, entry, first, FcitxKey_a, true)) {
        return 1;
    }
    first.setCapabilityFlags(fcitx::CapabilityFlag::Password);
    if (!sendKey(engine, entry, first, FcitxKey_s, false)) {
        return 1;
    }
    check("password clears pending text", first.commits().empty() && first.inputPanel().clientPreedit().toString().empty());
    first.setCapabilityFlags(fcitx::CapabilityFlag::Preedit);
    loseFocus(engine, entry, first);
    gainFocus(engine, entry, second);
    check("manual pin wins", currentMode() == fcitx::LotusMode::Off && second.commits().empty());
    loseFocus(engine, entry, second);
    gainFocus(engine, entry, first);
    check("return to original app without old word", currentMode() == fcitx::LotusMode::Preedit && first.inputPanel().clientPreedit().toString().empty());
    fcitx::RawConfig pins;
    pins.setValueByPath("Rules/0/App", "editor");
    pins.setValueByPath("Rules/0/Mode", "0");
    engine.setSubConfig("app_rules", pins);
    check("pin overrides active mode", currentMode() == fcitx::LotusMode::Off);
    pins.setValueByPath("Rules/0/App", "other");
    engine.setSubConfig("app_rules", pins);
    check("unpin resumes Auto", currentMode() == fcitx::LotusMode::Preedit);
    config.setValueByPath("AutoMode", "False");
    engine.setConfig(config);
    check("disable restores manual default", currentMode() == fcitx::LotusMode::SurroundingText);
    return checkExitCode("automatic mode: legacy, password, switch, manual pin and reset passed");
}
