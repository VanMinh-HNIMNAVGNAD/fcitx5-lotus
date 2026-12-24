// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file replacement-recovery.cpp
 * @brief Simulates the visible text at each interruption point, including an NFD suffix.
 */
#include "lotus-recovery.h"
#include "test-utils.h"

#include <string>

int main() {
    for (bool smooth : {false, true}) {
        const size_t total = smooth ? 4 : 3;
        for (size_t echoes = 0; echoes <= total; ++echoes) {
            const bool     anchor = smooth && echoes != 0;
            std::u32string text   = U"ang";
            if (anchor) {
                text += U'\u202F';
            }
            text.resize(text.size() - echoes);
            text += fcitx::recoverDeletion({.expected = total, .echoed = echoes, .anchor = anchor}, U"ang", U"àng", U'f');
            check(smooth ? "Smooth disconnect" : "SuperSmooth disconnect", text == (echoes == total ? U"àng" : U"angf"),
                  "restore only the forwarded suffix, or complete once after all backspaces");
        }
    }
    check("combining marks", fcitx::recoverDeletion({.expected = 2, .echoed = 1}, U"be\u0302\u0301", U"bề", U'f') == U"e\u0302\u0301f");
    check("no trigger", fcitx::recoverDeletion({}, U"abc", U"xyz", 0).empty());
    return checkExitCode("replacement recovery: both modes and every interruption point passed");
}
