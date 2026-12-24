// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file developer-addon.cpp
 * @brief Developer Mode and the restore shortcut must reach the addon, and stay inert while switched off.
 */
#include "engine-fixture.h"

#include <fcitx/inputpanel.h>

#include <initializer_list>
#include <string>
#include <string_view>

namespace {
    struct Setup {
        const char* developer  = "False";
        const char* apps       = "";
        const char* exceptions = "";
        const char* restore    = "False";
    };

    class Typist {
      public:
        Typist(TestInstance& fixture, fcitx::LotusEngine& engine, const Setup& setup) : engine_(engine), context_(&fixture.instance, "editor") {
            fcitx::RawConfig config;
            config.setValueByPath("Mode", "Preedit");
            config.setValueByPath("InputMethod", "Telex");
            // No dictionary is installed here, so every word would be restored to its raw keys at the space.
            config.setValueByPath("AutoNonVnRestore", "False");
            config.setValueByPath("DeveloperMode", setup.developer);
            config.setValueByPath("DeveloperApps", setup.apps);
            config.setValueByPath("DeveloperExceptions", setup.exceptions);
            config.setValueByPath("EnableRestoreWord", setup.restore);
            config.setValueByPath("RestoreWordKey/0", "Control+grave");
            engine_.setConfig(config);
            gainFocus(engine_, entry_, context_);
        }

        bool press(const fcitx::Key& key) {
            fcitx::KeyEvent event(&context_, key, false);
            engine_.keyEvent(entry_, event);
            return event.accepted();
        }

        void type(std::string_view text) {
            for (const char ch : text) {
                const auto symbol   = fcitx::Key::keySymFromUnicode(static_cast<unsigned char>(ch));
                const bool accepted = press(fcitx::Key(symbol));
                for (; seen_ < context_.commits().size(); ++seen_) {
                    text_ += context_.commits()[seen_];
                }
                if (!accepted) {
                    text_ += ch;
                }
            }
        }

        /// @brief Presses the shortcut the way a keyboard does: the modifier arrives as its own key first.
        bool pressRestore() {
            press(fcitx::Key(FcitxKey_Control_L));
            return press(fcitx::Key(FcitxKey_grave, fcitx::KeyState::Ctrl));
        }

        [[nodiscard]] std::string preedit() {
            return context_.inputPanel().clientPreedit().toString() + context_.inputPanel().preedit().toString();
        }

        /// @brief Text in the application followed by the word still being composed.
        [[nodiscard]] std::string screen() {
            return text_ + preedit();
        }

        [[nodiscard]] bool committedNothing() {
            return context_.commits().empty();
        }

        void leave() {
            loseFocus(engine_, entry_, context_);
        }

      private:
        fcitx::LotusEngine&     engine_;
        fcitx::InputMethodEntry entry_{"lotus", "Lotus", "vi", "lotus"};
        TestInputContext        context_;
        std::string             text_;
        std::size_t             seen_ = 0;
    };

    void expectText(const char* step, const std::string& expected, const std::string& actual) {
        if (actual != expected) {
            reportFailure(step, expected, actual, "the switch in Settings must have the documented effect in the addon");
        }
    }
} // namespace

int main() {
    configureTestPaths("fcitx5-lotus-developer-addon");
    TestInstance       fixture;
    fcitx::LotusEngine engine(&fixture.instance);

    const auto         typed = [&](const Setup& setup, std::string_view keys) {
        Typist typist(fixture, engine, setup);
        typist.type(keys);
        auto text = typist.screen();
        typist.leave();
        return text;
    };
    // The identifier is only recognised at its underscore, after the word has been composed.
    expectText("identifier with Developer Mode off", "tiếng_id", typed({}, "tieengs_id"));
    expectText("identifier with Developer Mode on", "tieengs_id", typed({.developer = "True"}, "tieengs_id"));
    expectText("Vietnamese with Developer Mode on", "tiếng ", typed({.developer = "True"}, "tieengs "));
    expectText("identifier in a listed application", "tieengs_id", typed({.developer = "True", .apps = "other, editor"}, "tieengs_id"));
    expectText("identifier in an unlisted application", "tiếng_id", typed({.developer = "True", .apps = "other"}, "tieengs_id"));
    expectText("exception list", "tieengs ", typed({.developer = "True", .exceptions = "tieengs"}, "tieengs "));
    expectText("exception list with Developer Mode off", "tiếng ", typed({.exceptions = "tieengs"}, "tieengs "));

    {
        Typist typist(fixture, engine, {.restore = "True"});
        check("shortcut without a word reaches the application", !typist.pressRestore());
        typist.type("tieengs");
        expectText("word before the shortcut", "tiếng", typist.preedit());
        check("shortcut is consumed while composing", typist.pressRestore());
        expectText("restored word", "tieengs", typist.preedit());
        check("second press does not reach the application", typist.pressRestore());
        expectText("restored word stays", "tieengs", typist.preedit());
        check("nothing was committed", typist.committedNothing());
        typist.leave();
    }
    {
        Typist typist(fixture, engine, {.restore = "True"});
        typist.type("tieengs");
        check("lone modifier reaches the application", !typist.press(fcitx::Key(FcitxKey_Control_L)));
        expectText("lone modifier keeps the word", "tiếng", typist.preedit());
        check("another shortcut reaches the application", !typist.press(fcitx::Key(FcitxKey_c, fcitx::KeyState::Ctrl)));
        check("another shortcut still ends the word", typist.preedit().empty() && !typist.committedNothing());
        typist.leave();
    }
    {
        Typist typist(fixture, engine, {});
        typist.type("tieengs");
        check("switched off shortcut reaches the application", !typist.pressRestore());
        typist.leave();
    }
    return checkExitCode("developer addon: identifiers, applications, exceptions and the restore shortcut passed");
}
