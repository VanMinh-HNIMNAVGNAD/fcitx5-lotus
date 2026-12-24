// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file developer-mode.h
 * @brief Token-local exceptions for bilingual typing.
 */
#ifndef _LOTUS_DEVELOPER_MODE_H_
#define _LOTUS_DEVELOPER_MODE_H_

#include <string_view>

namespace lotus {
    /** @brief Strong signals take effect immediately. Weak ones apply only to whole words. */
    enum class DeveloperToken { Text, Identifier, Address };

    /** @brief Classify printable keys in a single uncommitted token. */
    [[nodiscard]] DeveloperToken developerToken(std::u32string_view keys);

    /** @brief Check a complete word against a small set of case-sensitive programming keywords. */
    [[nodiscard]] bool developerKeyword(std::u32string_view word);

    /** @brief Determine whether a character continues an already recognized token. */
    [[nodiscard]] bool continuesToken(DeveloperToken token, char32_t key);
} // namespace lotus
#endif
