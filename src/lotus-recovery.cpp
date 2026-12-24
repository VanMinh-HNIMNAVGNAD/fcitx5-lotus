// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-recovery.cpp
 * @brief Never repeat a deletion when its outcome is uncertain.
 */
#include "lotus-recovery.h"
#include "lotus-utils.h"

namespace fcitx {
    std::u32string recoverDeletion(DeletionProgress progress, std::u32string_view removed, std::u32string_view added, char32_t trigger) {
        if (progress.expected > 0 && progress.echoed == progress.expected) {
            return std::u32string(added);
        }

        // The first Smooth backspace removes the anchor, not user text. Restore
        // only clusters whose backspaces actually passed through this context.
        auto remaining = progress.echoed;
        if (progress.anchor && remaining > 0) {
            --remaining;
        }
        size_t offset = removed.size();
        while (remaining > 0 && offset > 0) {
            --offset;
            while (offset > 0 && isCombiningMark(removed[offset])) {
                --offset;
            }
            --remaining;
        }
        std::u32string result(removed.substr(offset));
        if (trigger != 0) {
            result.push_back(trigger);
        }
        return result;
    }
} // namespace fcitx
