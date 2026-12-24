// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file replacement-disconnect.cpp
 * @brief Drop the keyboard peer before send, mid-burst and before Pause on both uinput modes.
 */
#include "engine-fixture.h"
#include "kb-socket-listener.h"
#include "utf8.h"

#include <cstdint>
#include <memory>
#include <string>

namespace {
    enum class Cut : std::uint8_t {
        BeforeSend,
        DuringDeletion,
        BeforePause,
    };

    void waitWithoutTyping(TestInstance& fixture) {
        auto&      loop = fixture.instance.eventLoop();
        const auto stop = loop.addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + 500000, 0, [&loop](fcitx::EventSourceTime*, uint64_t) {
            loop.exit();
            return false;
        });
        loop.exec();
    }

    bool runCase(TestInstance& fixture, fcitx::LotusEngine& engine, bool smooth, Cut cut, bool switchField) {
        engine.kbSender().close();
        auto listener = std::make_unique<KbSocketListener>();
        if (!listener->valid()) {
            return false;
        }
        fcitx::RawConfig config;
        config.setValueByPath("Mode", smooth ? "Uinput (Smooth)" : "Uinput (Super Smooth)");
        config.setValueByPath("InputMethod", "Telex");
        config.setValueByPath("DefaultPostDelay", "1");
        config.setValueByPath("DefaultBackspaceInterval", "1");
        config.setValueByPath("PreferVirtualKeyboard", "False");
        engine.setConfig(config);
        fcitx::InputMethodEntry entry("lotus", "Lotus", "vi", "lotus");
        TestInputContext        first(&fixture.instance, "first");
        TestInputContext        second(&fixture.instance, "second");
        gainFocus(engine, entry, first);
        for (const auto key : {FcitxKey_a, FcitxKey_n, FcitxKey_g}) {
            if (!sendKey(engine, entry, first, key, false)) {
                return false;
            }
        }
        if (cut == Cut::BeforeSend) {
            // Keep the sender's descriptor stale until the actual write.
            listener.reset();
        }
        if (!sendKey(engine, entry, first, FcitxKey_f, true)) {
            return false;
        }
        std::u32string text        = U"ang";
        size_t         seen        = 0;
        auto           readCommits = [&] {
            while (seen < first.commits().size()) {
                text += lotus::utf8::decode(first.commits()[seen++]);
            }
        };
        readCommits();
        if (listener) {
            KbMsg request{};
            if (!listener->receiveBackspace(request, "one deletion request") || !check("deletion count", request.count == (smooth ? 4U : 3U))) {
                return false;
            }
            const auto echoes = cut == Cut::DuringDeletion ? 1U + static_cast<size_t>(smooth) : request.count;
            for (size_t i = 0; i < echoes; ++i) {
                if (!sendKey(engine, entry, first, FcitxKey_BackSpace, false) || !check("old text exists", !text.empty())) {
                    return false;
                }
                text.pop_back();
            }
            check("no repeated deletion", !listener->tryReceive(request));
            listener.reset();
            if (!sendKey(engine, entry, first, FcitxKey_q, true)) {
                return false;
            }
        } else {
            check("failed write keeps trigger and no anchor", text == U"angf");
            if (!sendKey(engine, entry, first, FcitxKey_q, false)) {
                return false;
            }
            text += U'q';
        }

        if (switchField) {
            loseFocus(engine, entry, first);
            gainFocus(engine, entry, second);
        }
        waitWithoutTyping(fixture);
        if (switchField) {
            check("no commit to either field after focus loss", first.commits().size() == seen && second.commits().empty());
            return sendKey(engine, entry, second, FcitxKey_z, false);
        }
        readCommits();
        check("final text before another key", text == (cut == Cut::BeforePause ? U"àngq" : U"angfq"));
        const bool released = sendKey(engine, entry, first, FcitxKey_z, false);
        check("no second completion", first.commits().size() == seen);
        return released;
    }
} // namespace

int main() {
    configureTestPaths("fcitx5-lotus-disconnect");
    for (bool smooth : {false, true}) {
        for (auto cut : {Cut::BeforeSend, Cut::DuringDeletion, Cut::BeforePause}) {
            for (bool switchField : {false, true}) {
                TestInstance       fixture;
                fcitx::LotusEngine engine(&fixture.instance);
                if (!runCase(fixture, engine, smooth, cut, switchField)) {
                    return 1;
                }
            }
        }
    }
    return checkExitCode("replacement disconnect: six idle cases and six focus handoffs passed");
}
