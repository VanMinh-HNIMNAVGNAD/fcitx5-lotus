// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file prefix-macros.cpp
 * @brief Semicolon prefixes are opt-in and preserve punctuation on misses.
 */
#include "input_method.h"
#include "key_processor.h"
#include "test-utils.h"

#include <memory>

int run_prefix_macros() {
    auto table = std::make_shared<lotus::MacroTable>();
    table->set(";mail", "email@example.org");
    table->setForApp("editor", ";mail", "editor@example.org");
    table->set(";tieengstest", "long");
    for (const bool developer : {false, true}) {
        lotus::KeyProcessor processor(lotus::cachedInputMethod(lotus::InputMethodId::Telex), true);
        lotus::Options      options;
        options.macroEnabled     = true;
        options.developerMode    = developer;
        options.autoNonVnRestore = false;
        processor.setMacroTable(table);
        processor.setOptions(options);
        const auto type = [&processor](std::u32string_view keys) {
            std::u32string output;
            for (const auto key : keys) {
                const bool handled = processor.processKey(key, {});
                output += processor.takeCommit();
                if (!handled) {
                    output += key;
                }
            }
            return output;
        };
        check("disabled prefix", type(U";mail ") == U";mail ");
        options.macroPrefix = true;
        processor.setOptions(options);
        check("prefix on space", type(U";mail ") == U"email@example.org ");
        check("prefix on comma", type(U";mail,") == U"email@example.org,");
        check("fallback Vietnamese", type(U";tieengs ") == U";tiếng ");
        check("miss before punctuation", type(U";ma; ") == U";ma; ");
        check("ordinary semicolons", type(U"tieengs; ; ;; ") == U"tiếng; ; ;; ");
        processor.setMacroApplication("editor");
        check("partial trigger", type(U";mai").empty() && processor.preedit() == U";mai");
        check("edit prefix", processor.processKey(lotus::kFcitxBackSpace, {}) && processor.preedit() == U";ma");
        check("complete", type(U"il").empty() && processor.canProcessKey(lotus::kFcitxTab));
        check("scoped tab", processor.processKey(lotus::kFcitxTab, {}) && processor.takeCommit() == U"editor@example.org");
        processor.setMacroEnabled(false);
        check("macro skip", type(U";mail ") == U";mail ");
        processor.setMacroEnabled(true);
        type(U";mai");
        processor.reset();
        check("reset clears prefix", type(U"l ") == U"l ");
        type(U";");
        processor.commitPreedit();
        check("standalone semicolon", processor.takeCommit() == U";");
    }
    return checkExitCode("macro prefix: all checks passed");
}
