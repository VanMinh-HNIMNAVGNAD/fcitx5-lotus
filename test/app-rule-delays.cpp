// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file app-rule-delays.cpp
 * @brief Headless test: per-app rules parse the mode plus the three delay
 *        overrides (commit/backspace/post) from lotus-app-rules.conf, treat
 *        omitted fields as "use defaults", keep the legacy mode id 2 working,
 *        and skip malformed lines without breaking the load.
 */

#include "lotus-engine.h"
#include "test-input-context.h"
#include "test-utils.h"

#include <csignal>
#include <sys/resource.h>
#include <filesystem>
#include <fstream>
#include <source_location>
#include <string>

namespace {

    std::string settingText(const fcitx::LotusAppRuleSetting& setting) {
        return "mode=" + std::to_string(static_cast<int>(setting.mode)) + " commit=" + std::to_string(setting.commitInterval) +
            " backspace=" + std::to_string(setting.backspaceInterval) + " post=" + std::to_string(setting.postDelay);
    }

    bool expectSetting(const fcitx::LotusEngine& engine, const std::string& app, const fcitx::LotusAppRuleSetting& expected, const std::string& meaning,
                       const std::source_location& location = std::source_location::current()) {
        const auto actual = engine.getAppRuleSetting(app);
        const bool ok     = actual.mode == expected.mode && actual.commitInterval == expected.commitInterval && actual.backspaceInterval == expected.backspaceInterval &&
            actual.postDelay == expected.postDelay;
        return ::check(ok, "app rule for " + app, settingText(expected), settingText(actual), meaning, location);
    }

} // namespace

int main() {
    const char* testName = "fcitx5-lotus-app-rule-delays";
    configureTestPaths(testName);

    const auto rulesFile = std::filesystem::temp_directory_path() / testName / "config/fcitx5/conf/lotus-app-rules.conf";
    {
        std::filesystem::create_directories(rulesFile.parent_path());
        std::ofstream file(rulesFile);
        if (!file.is_open()) {
            reportFailure("write app rules file", "file open", rulesFile.string(), "the test needs the app rule fixtures on disk");
            return 1;
        }
        file << "# comment\n";
        file << "test=1,40,20,25\n";
        file << "legacy=2\n";
        file << "partial=3,15\n";
        file << "bare=5\n";
        file << "malformed=abc\n";
    }

    TestInstance       testInstance;
    fcitx::LotusEngine engine(&testInstance.instance);

    fcitx::RawConfig   config;
    config.setValueByPath("Mode", "Preedit");
    config.setValueByPath("InputMethod", "Telex");
    engine.setConfig(config);

    expectSetting(engine, "test", {.mode = fcitx::LotusMode::Smooth, .commitInterval = 40, .backspaceInterval = 20, .postDelay = 25},
                  "app=mode,commit,backspace,post must be parsed field by field");
    expectSetting(engine, "legacy", {.mode = fcitx::LotusMode::Smooth}, "legacy mode id 2 must resolve to Smooth");
    expectSetting(engine, "partial", {.mode = fcitx::LotusMode::SuperSmooth, .commitInterval = 15}, "omitted trailing delay fields must stay zero");
    expectSetting(engine, "bare", {.mode = fcitx::LotusMode::Preedit}, "a mode-only rule must keep the parsed mode");
    expectSetting(engine, "malformed", {.mode = fcitx::LotusMode::Preedit}, "a malformed line must be skipped");
    expectSetting(engine, "khong-co-rule", {.mode = fcitx::LotusMode::Preedit}, "an app without a rule must inherit the global mode");
    fcitx::RawConfig rules;
    rules.setValueByPath("Rules/0/App", "editor");
    rules.setValueByPath("Rules/0/Mode", "5");
    engine.setSubConfig("app_rules", rules);
    auto readRules = [&] {
        std::ifstream stream(rulesFile);
        return std::string(std::istreambuf_iterator<char>(stream), {});
    };
    const auto before = readRules();
    check("rules written to the configured location", before.find("editor=5") != std::string::npos);

    // Force a short write to the temporary file in this test process.
    struct rlimit original{};
    if (check("read file size limit", getrlimit(RLIMIT_FSIZE, &original) == 0)) {
        auto limited     = original;
        limited.rlim_cur = 16;
        auto previous    = std::signal(SIGXFSZ, SIG_IGN);
        if (check("limit file writes", setrlimit(RLIMIT_FSIZE, &limited) == 0)) {
            rules.setValueByPath("Rules/0/Mode", "1");
            engine.setSubConfig("app_rules", rules);
            check("restore file size limit", setrlimit(RLIMIT_FSIZE, &original) == 0);
            check("short write preserves previous rules", readRules() == before);
        }
        std::signal(SIGXFSZ, previous);
    }
    return checkExitCode("lotus app rule delays: all checks passed");
}
