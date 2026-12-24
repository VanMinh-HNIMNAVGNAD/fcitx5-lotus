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
    table->set(";đc", "địa chỉ");
    table->set(";123", "numeric");
    table->set("plain", "short");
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
        // The direct-delivery path resets on every commit. A miss must not
        // produce a simultaneous commit and preedit, which loses the suffix.
        const auto resetAfterCommit = [&processor](std::u32string_view keys) {
            std::u32string output;
            for (const auto key : keys) {
                const bool handled = processor.processKey(key, {});
                const auto commit  = processor.takeCommit();
                if (!commit.empty()) {
                    check("single output per key", processor.preedit().empty());
                    output += commit;
                    processor.reset();
                } else if (!handled) {
                    output += key;
                }
            }
            return output;
        };
        check("short miss survives reset", resetAfterCommit(U";mx ") == U";mx ");
        check("converted miss survives reset", resetAfterCommit(U";mas ") == U";má ");
        check("ordinary macro after semicolon", resetAfterCommit(U";plain ") == U";short ");
        check("repeated semicolons", resetAfterCommit(U";; ") == U";; ");
        check("Unicode trigger", resetAfterCommit(U";đc ") == U"địa chỉ ");
        check("numeric trigger", resetAfterCommit(U";123 ") == U"numeric ");
        check("edit near miss", type(U";mx").empty() && processor.preedit() == U";mx");
        check("delete mismatch", processor.processKey(lotus::kFcitxBackSpace, {}) && processor.preedit() == U";m");
        check("back to delimiter", processor.processKey(lotus::kFcitxBackSpace, {}) && processor.preedit() == U";" && processor.takeCommit().empty());
        check("delete delimiter", processor.processKey(lotus::kFcitxBackSpace, {}) && processor.preedit().empty() && processor.takeCommit().empty());
        type(U";mx");
        processor.commitPreedit();
        check("explicit commit includes delimiter", processor.takeCommit() == U";mx");
        type(U";mx");
        processor.reset();
        check("reset drops the entire miss", type(U"mas ") == U"má ");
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
