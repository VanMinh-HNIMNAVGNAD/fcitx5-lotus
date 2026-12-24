// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file scoped-macros.cpp
 * @brief Test fallback and isolation across two applications using a shared macro table.
 */
#include "input_method.h"
#include "key_processor.h"
#include "test-utils.h"

#include <memory>

int run_scoped_macros() {
    auto table = std::make_shared<lotus::MacroTable>();
    table->setForApp("editor", "123", "Editor, Việt\nNam");
    table->setForApp("browser", "123", "Browser");
    table->setForApp("browser", "private", "Private");
    check("scope does not expose unrelated prefixes", table->emptyForApp("terminal") && !table->hasPrefixForApp("editor", U"pri") && table->hasPrefixForApp("browser", U"PRI"));
    table->set("123", "Global");
    table->set("456", "Fallback");
    table->setForApp("editor", "dt", "$DATE $TIME");

    lotus::KeyProcessor processor(lotus::cachedInputMethod(lotus::InputMethodId::Telex), true);
    lotus::Options      options;
    options.macroEnabled        = true;
    options.autoCapitalizeMacro = true;
    options.dateFormat          = "date";
    options.timeFormat          = "time";
    processor.setOptions(options);
    processor.setMacroTable(table);
    const auto expand = [&processor](std::string_view app, std::u32string_view keys, uint32_t end = lotus::kFcitxTab) {
        processor.setMacroApplication(app);
        for (const auto ch : keys) {
            processor.processKey(ch, {});
        }
        processor.processKey(end, {});
        return processor.takeCommit();
    };
    check("editor override preserves case and newlines", expand("editor", U"123") == U"Editor, Việt\nNam");
    check("browser override at space", expand("browser", U"123", U' ') == U"Browser ");
    check("fallback to global", expand("terminal", U"123") == U"Global" && expand("browser", U"456") == U"Fallback");
    check("empty scope disables overrides", expand({}, U"123") == U"Global");
    check("date and time use original expansion", expand("editor", U"dt") == U"date time");
    processor.setMacroEnabled(false);
    check("skip next word", expand("editor", U"dt", U' ') == U"dt ");
    processor.setMacroEnabled(true);
    check("re-enable after skip", expand("editor", U"123") == U"Editor, Việt\nNam");
    return checkExitCode("scoped macros: all checks passed");
}
