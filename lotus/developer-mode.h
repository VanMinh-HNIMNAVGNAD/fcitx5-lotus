// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file developer-mode.h
 * @brief Token-local exceptions for bilingual typing.
 */
#ifndef _LOTUS_DEVELOPER_MODE_H_
#define _LOTUS_DEVELOPER_MODE_H_

#include "dictionary.h"

#include <cstdint>
#include <memory>
#include <string_view>

namespace lotus {
    /** @brief Match an exact application id. A blank list allows all applications. */
    [[nodiscard]] bool developerAppMatches(std::string_view apps, std::string_view app);

    /** @brief Parse comma-separated words into a case-insensitive exception dictionary. */
    [[nodiscard]] std::shared_ptr<const Dictionary> developerExceptions(std::string_view words);

    /** @brief Strong signals take effect immediately. Weak ones apply only to whole words. */
    enum class DeveloperToken : std::uint8_t {
        Text,
        Identifier,
        Address
    };

    /** @brief Classify printable keys in a single uncommitted token. */
    [[nodiscard]] DeveloperToken developerToken(std::u32string_view keys);

    /** @brief Check a complete word against a small set of case-sensitive programming keywords. */
    [[nodiscard]] bool developerKeyword(std::u32string_view word);

    /** @brief Determine whether a character continues an already recognized token. */
    [[nodiscard]] bool continuesToken(DeveloperToken token, char32_t key);
} // namespace lotus
#endif
