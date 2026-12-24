/*
 * SPDX-FileCopyrightText: 2018 Luong Thanh Lam <ltlam93@gmail.com>
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file macro_table.cpp
 * @brief Implementation of the text macro expansion table.
 */
#include "macro_table.h"

#include "case_map.h"
#include "utf8.h"

#include <algorithm>

namespace lotus {

    bool MacroTable::empty() const {
        return table_.empty();
    }

    bool MacroTable::emptyForApp(std::string_view app) const {
        return empty() && !scoped_.contains(app);
    }

    std::optional<std::u32string_view> MacroTable::get(std::u32string_view key) const {
        return getForApp({}, key);
    }

    std::optional<std::u32string_view> MacroTable::getForApp(std::string_view app, std::u32string_view key) const {
        if (key.empty() || emptyForApp(app)) {
            return std::nullopt;
        }
        const auto lowered = case_map::toLower(key);
        if (const auto local = scoped_.find(app); local != scoped_.end()) {
            if (const auto entry = local->second.find(lowered); entry != local->second.end()) {
                return entry->second;
            }
        }
        if (const auto found = table_.find(lowered); found != table_.end()) {
            return found->second;
        }
        return std::nullopt;
    }

    bool MacroTable::hasPrefix(std::u32string_view prefix) const {
        return hasPrefixForApp({}, prefix);
    }

    bool MacroTable::hasPrefixForApp(std::string_view app, std::u32string_view prefix) const {
        if (prefix.empty() || emptyForApp(app)) {
            return false;
        }
        const auto lowered = case_map::toLower(prefix);
        const auto matches = [&lowered](const auto& entry) { return entry.first.starts_with(lowered); };
        const auto local   = scoped_.find(app);
        return (local != scoped_.end() && std::ranges::any_of(local->second, matches)) || std::ranges::any_of(table_, matches);
    }

    void MacroTable::set(std::string_view keyUtf8, std::string_view valueUtf8) {
        table_.insert_or_assign(utf8::decode(keyUtf8), utf8::decode(valueUtf8));
    }

    void MacroTable::setForApp(std::string_view app, std::string_view keyUtf8, std::string_view valueUtf8) {
        if (app.empty()) {
            set(keyUtf8, valueUtf8);
        } else {
            scoped_[std::string(app)].insert_or_assign(case_map::toLower(utf8::decode(keyUtf8)), utf8::decode(valueUtf8));
        }
    }

} // namespace lotus
