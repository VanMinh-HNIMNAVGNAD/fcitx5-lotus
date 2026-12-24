// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file restore-word.cpp
 * @brief Restore only the current locally typed, uncommitted word.
 */
#include "input_method.h"
#include "key_processor.h"
#include "test-utils.h"

namespace {
    void type(lotus::KeyProcessor& processor, std::u32string_view keys) {
        for (const auto ch : keys) {
            processor.processKey(ch, {});
        }
    }
} // namespace

int run_restore_word() {
    for (const bool developer : {false, true}) {
        for (const auto method : {lotus::InputMethodId::Telex, lotus::InputMethodId::Vni}) {
            const auto* const   keys = method == lotus::InputMethodId::Telex ? U"tieengs" : U"tie61ng";
            lotus::KeyProcessor processor(lotus::cachedInputMethod(method), true);
            lotus::Options      options;
            options.developerMode    = developer;
            options.autoNonVnRestore = false;
            processor.setOptions(options);
            check("nothing to restore", !processor.restoreCurrentWord());
            type(processor, keys);
            check("preedit before restore", processor.preedit() == U"tiếng");
            check("restore raw spelling", processor.restoreCurrentWord() && processor.preedit() == keys);
            check("no deletion or commit", processor.takeCommit().empty());
            check("no toggle on repeat", !processor.restoreCurrentWord() && processor.preedit() == keys);
            processor.commitPreedit();
            check("closed word", !processor.restoreCurrentWord() && processor.takeCommit() == keys);
            type(processor, keys);
            processor.reset();
            check("reset invalidates local preedit", !processor.restoreCurrentWord() && processor.preedit().empty());
            processor.rebuildFromText(U"tiếng");
            const auto rebuilt = processor.preedit();
            check("external text is never restored", !processor.restoreCurrentWord() && processor.preedit() == rebuilt);
            processor.reset();
            type(processor, U"Lotus");
            processor.commitPreedit();
            check("no changes after commit", !processor.restoreCurrentWord());
        }
    }
    return checkExitCode("restore current word: all checks passed");
}
