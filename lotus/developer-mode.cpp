// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file developer-mode.cpp
 * @brief Conservative ASCII rules that do not use application names or surrounding text.
 */
#include "developer-mode.h"

#include "utils.h"

#include <algorithm>
#include <array>

namespace lotus {
    namespace {
        std::string_view nextItem(std::string_view& list) {
            const auto comma = list.find(',');
            const auto item  = list.substr(0, comma);
            list.remove_prefix(comma == std::string_view::npos ? list.size() : comma + 1);
            const auto first = item.find_first_not_of(" \t\r\n");
            return first == std::string_view::npos ? std::string_view{} : item.substr(first, item.find_last_not_of(" \t\r\n") + 1 - first);
        }
    } // namespace

    bool developerAppMatches(std::string_view apps, std::string_view app) {
        if (apps.find_first_not_of(" \t\r\n") == std::string_view::npos) {
            return true;
        }
        while (!apps.empty()) {
            if (const auto id = nextItem(apps); !id.empty() && id == app) {
                return true;
            }
        }
        return false;
    }

    std::shared_ptr<const Dictionary> developerExceptions(std::string_view words) {
        std::string lines;
        while (!words.empty()) {
            if (const auto word = nextItem(words); !word.empty()) {
                lines.append(word).push_back('\n');
            }
        }
        if (lines.empty()) {
            return {};
        }
        auto exceptions = std::make_shared<Dictionary>();
        exceptions->loadFromText(lines);
        return exceptions;
    }

    DeveloperToken developerToken(std::u32string_view keys) {
        if (keys.find_first_of(U"/\\") != std::u32string_view::npos || keys.starts_with(U"www.") || keys.starts_with(U"http:") || keys.starts_with(U"https:") ||
            keys.starts_with(U"ftp:") || (keys.size() > 1 && keys.find(U'@', 1) != std::u32string_view::npos)) {
            return DeveloperToken::Address;
        }
        if (keys.find(U'_') != std::u32string_view::npos) {
            return DeveloperToken::Identifier;
        }
        for (std::size_t i = 1; i < keys.size(); ++i) {
            if (keys[i - 1] >= U'a' && keys[i - 1] <= U'z' && keys[i] >= U'A' && keys[i] <= U'Z') {
                return DeveloperToken::Identifier;
            }
        }
        return DeveloperToken::Text;
    }

    bool developerKeyword(std::u32string_view word) {
        static constexpr auto kKeywords = std::to_array<std::u32string_view>({
            U"async",   U"await",  U"bool",   U"break",  U"case",   U"catch",    U"checkout", U"class", U"const",  U"continue", U"def", U"else", U"enum",
            U"export",  U"false",  U"float",  U"for",    U"from",   U"function", U"git",      U"if",    U"import", U"int",      U"let", U"new",  U"null",
            U"private", U"public", U"return", U"static", U"struct", U"switch",   U"this",     U"throw", U"true",   U"try",      U"var", U"void", U"while",
        });
        return std::ranges::find(kKeywords, word) != kKeywords.end();
    }

    bool continuesToken(DeveloperToken token, char32_t key) {
        if (token == DeveloperToken::Address) {
            return key > U' ' && key <= U'~' && std::u32string_view(U"<>\"'()[]{},;").find(key) == std::u32string_view::npos;
        }
        return utils::isAlpha(key) || (key >= U'0' && key <= U'9') || key == U'_';
    }
} // namespace lotus
