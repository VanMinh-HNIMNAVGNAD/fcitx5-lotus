// SPDX-License-Identifier: GPL-3.0-or-later
#include "lotus-engine.h"
#include "lotus-kb-sender.h"
#include "test-input-context.h"
#include "test-utils.h"

#include <fcitx-utils/log.h>
#include <sstream>

int main() {
    configureTestPaths("fcitx5-lotus-log-privacy");
    TestInstance       testInstance;
    std::ostringstream log;
    auto&              previous = fcitx::Log::logStream();
    fcitx::Log::setLogStream(log);
    fcitx::Log::setLogRule("lotus=5");
    {
        fcitx::LotusEngine engine(&testInstance.instance);
        fcitx::RawConfig   config;
        config.setValueByPath("Mode", "Preedit");
        config.setValueByPath("EnableMacro", "True");
        config.setValueByPath("CapitalizeMacro", "False");
        engine.setConfig(config);
        fcitx::RawConfig macros;
        macros.setValueByPath("Macro/0/Key", "xyz");
        macros.setValueByPath("Macro/0/Value", "SECRET_MARKER");
        engine.setSubConfig("lotus-macro", macros);
        TestInputContext context(&testInstance.instance);
        context.setCapabilityFlags(fcitx::CapabilityFlag::Preedit);
        context.focusIn();
        fcitx::InputMethodEntry  entry("lotus", "Lotus", "vi", "lotus");
        fcitx::InputContextEvent in(&context, fcitx::EventType::InputContextFocusIn);
        engine.activate(entry, in);
        for (auto key : std::string("xyz lotusmarker ")) {
            fcitx::KeyEvent event(&context, fcitx::Key(static_cast<fcitx::KeySym>(key)), false);
            engine.keyEvent(entry, event);
        }
        std::string text;
        for (const auto& part : context.commits()) {
            text += part;
        }
        check("macro expanded", text.find("SECRET_MARKER") != std::string::npos);
        KbSender missing("lotus-missing-test-server");
        check("simulate unavailable server", !missing.send(KbMsg{}));
    }
    fcitx::Log::setLogStream(previous);
    const auto lines = log.str();
    check("commit still observable", lines.find("Commit: characters=") != std::string::npos);
    check("failure still observable", lines.find("Cannot send key request") != std::string::npos);
    for (const auto* marker : {"SECRET_MARKER", "lotusmarker", "xyz", "keysym=", "keyVal="}) {
        check("log omits input", lines.find(marker) == std::string::npos);
    }
    return checkExitCode();
}
