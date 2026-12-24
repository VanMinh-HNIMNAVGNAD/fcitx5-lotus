// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file developer-mode.cpp
 * @brief Bilingual typing with late code markers and ordinary word boundaries.
 */
#include "input_method.h"
#include "key_processor.h"
#include "test-utils.h"

#include <memory>

namespace {
    std::u32string type(lotus::KeyProcessor& processor, std::u32string_view keys) {
        std::u32string output;
        for (const auto key : keys) {
            const bool handled = processor.processKey(key, {});
            output += processor.takeCommit();
            if (!handled) {
                output += key;
            }
        }
        return output;
    }
} // namespace

int run_developer_mode() {
    lotus::KeyProcessor processor(lotus::cachedInputMethod(lotus::InputMethodId::Telex), true);
    lotus::Options      options;
    options.autoNonVnRestore = false;
    options.developerMode    = true;
    options.w2u              = lotus::W2uMode::NonStart;
    options.bracketTransform = lotus::BracketTransformMode::Disabled;
    processor.setOptions(options);
    check("comments", type(processor, U"// tieengs vieetj ") == U"// tiếng việt ");
    check("tight comment", type(processor, U"//tieengs /*vieetj ") == U"//tiếng /*việt ");
    const auto address = U"https://example.org/" + std::u32string(600, U'a') + U"/tieengs ";
    check("long address", type(processor, address) == address);
    check("ambiguous", type(processor, U"mas ma ") == U"má ma ");
    for (const auto* text : {U"const user_id = useEffect ", U"git checkout ", U"https://example.org/docs ", U"minh@example.org ", U"/home/minh/project ",
                             U"tieengs_id ", U"tieengsID ", U"tieengs@example.org ", U"www.tieengs.vn ", U"~/tieengs/mas ", U"C:\\mas\\tieengs ",
                             U"https://example.org/mas?q=tieengs&x=1 ", U"_tieengs ", U"MAS_ID "}) {
        check("preserve raw spelling", type(processor, text) == text);
    }
    check("punctuation", type(processor, U"tieengs_id,mas;tieengs ") == U"tieengs_id,má;tiếng ");
    check("no uncommitted prefix leak", type(processor, U"tieengs_").empty() && processor.preedit() == U"tieengs_");
    check("backspace restores original composition", processor.processKey(lotus::kFcitxBackSpace, {}) && processor.preedit() == U"tiếng");
    check("marker after correction", type(processor, U"ID ") == U"tieengsID ");
    type(processor, U"tieengs_");
    check("shortcuts pass through", !processor.processKey(U'c', lotus::KeyStates{lotus::KeyState::Ctrl}) && processor.takeCommit() == U"tieengs_");
    check("shortcut ends token", type(processor, U"mas ") == U"má ");
    type(processor, U"tieengs_");
    processor.reset();
    check("reset forgets literal state", type(processor, U"mas ") == U"má ");
    check("exact app scope", lotus::developerAppMatches(" code, terminal ", "code") && !lotus::developerAppMatches("code, terminal", "code-insiders"));
    check("unknown app", !lotus::developerAppMatches("code, ", "") && lotus::developerAppMatches("", ""));
    processor.setDeveloperExceptions(lotus::developerExceptions(" test, MAS , "));
    check("whole word exception", type(processor, U"mas tieengs ") == U"mas tiếng ");
    check("case preserved", type(processor, U"Mas ") == U"Mas ");
    auto macros = std::make_shared<lotus::MacroTable>();
    macros->set("git", "version control");
    macros->set("123", "Mixed Case");
    processor.setMacroTable(macros);
    processor.setMacroEnabled(true);
    check("macros win over keywords", type(processor, U"git 123 ") == U"version control Mixed Case ");
    check("no expansion inside address", type(processor, U"/git/123 ") == U"/git/123 ");
    processor.setMacroEnabled(false);
    check("macro skip", type(processor, U"git ") == U"git ");
    options.developerMode = false;
    processor.setOptions(options);
    check("off retains preferences without applying exceptions", type(processor, U"mas ") == U"má ");
    return checkExitCode("developer mode: all checks passed");
}
