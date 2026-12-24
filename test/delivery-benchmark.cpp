// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file delivery-benchmark.cpp
 * @brief Same-machine headless comparison with an immediate synthetic keyboard peer.
 */
#include "engine-fixture.h"
#include "kb-socket-listener.h"
#include "utf8.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>

namespace {
    constexpr size_t kSamples = 1000;
    using Clock               = std::chrono::steady_clock;

    bool measure(fcitx::LotusEngine& engine, const fcitx::InputMethodEntry& entry, TestInputContext& context, KbSocketListener& peer, bool smooth, bool study, int run) {
        std::array<int64_t, kSamples> elapsed{};
        for (auto& latency : elapsed) {
            std::u32string text;
            auto           seen     = context.commits().size();
            const auto     readText = [&] {
                while (seen < context.commits().size()) {
                    text += lotus::utf8::decode(context.commits()[seen++]);
                }
            };
            for (const auto key : {FcitxKey_a, FcitxKey_n, FcitxKey_g}) {
                if (!sendKey(engine, entry, context, key, false)) {
                    return false;
                }
                text += static_cast<char32_t>(key);
            }
            KbMsg      msg{};
            const auto start = Clock::now();
            if (!sendKey(engine, entry, context, FcitxKey_f, true) || !peer.receiveBackspace(msg, "one replacement")) {
                return false;
            }
            readText();
            if (!check("deletion count", msg.count == (smooth ? 4U : 3U) && msg.count == text.size())) {
                return false;
            }
            for (size_t i = 0; i < msg.count; ++i) {
                if (!sendKey(engine, entry, context, FcitxKey_BackSpace, false)) {
                    return false;
                }
                text.pop_back();
            }
            if (!sendKey(engine, entry, context, FcitxKey_Pause, true)) {
                return false;
            }
            latency = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
            readText();
            if (!check("one final replacement", text == U"àng" && !peer.tryReceive(msg)) || !sendKey(engine, entry, context, FcitxKey_Return, false)) {
                return false;
            }
        }
        std::ranges::sort(elapsed);
        std::printf("synthetic-uinput mode=%s study=%d run=%d n=%zu median_ns=%lld p95_ns=%lld mismatches=0\n", smooth ? "Smooth" : "SuperSmooth", static_cast<int>(study), run,
                    elapsed.size(), static_cast<long long>(elapsed[(kSamples / 2) - 1]), static_cast<long long>(elapsed[(95 * kSamples / 100) - 1]));
        return true;
    }
} // namespace

int main() {
    configureTestPaths("fcitx5-lotus-delivery-benchmark");
    KbSocketListener listener;
    if (!listener.valid()) {
        return 1;
    }
    TestInstance            fixture;
    fcitx::LotusEngine      engine(&fixture.instance);
    fcitx::InputMethodEntry entry("lotus", "Lotus", "vi", "lotus");
    for (bool study : {false, true}) {
        for (bool smooth : {false, true}) {
            fcitx::RawConfig config;
            config.setValueByPath("Mode", smooth ? "Uinput (Smooth)" : "Uinput (Super Smooth)");
            config.setValueByPath("InputMethod", "Telex");
            config.setValueByPath("PreferVirtualKeyboard", "False");
            config.setValueByPath("AutoMode", "False");
            config.setValueByPath("RememberAutoMode", "False");
            config.setValueByPath("StudyPostDelay", study ? "True" : "False");
            engine.setConfig(config);
            engine.diagnostics().clear();
            TestInputContext context(&fixture.instance);
            gainFocus(engine, entry, context);
            for (int run = 1; run <= 3; ++run) {
                if (!measure(engine, entry, context, listener, smooth, study, run)) {
                    return 1;
                }
            }
            const auto snapshot = engine.diagnostics().json();
            check("all replacements confirmed", snapshot.find(R"("replacements":3000,"completed":3000,)") != std::string::npos);
            check("shadow comparison does not change the route", (snapshot.find(R"("postDelayStudy":{"samples":3000,)") != std::string::npos) == study);
            loseFocus(engine, entry, context);
        }
    }
    return checkExitCode();
}
