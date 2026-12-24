// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file macro-file.h
 * @brief UTF-8 macro CSV interchange with physical line information.
 */
#ifndef _SETTINGS_GUI_MACRO_FILE_H_
#define _SETTINGS_GUI_MACRO_FILE_H_

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lotus::settings {
    /** @brief A complete macro record. Group and application are optional. */
    struct MacroRecord {
        std::string key;
        std::string value;
        std::string group;
        std::string app;
        std::size_t line = 0;
    };

    /** @brief No partial rows are returned on a syntax error. */
    struct MacroCsv {
        std::vector<MacroRecord> rows;
        std::size_t              errorLine = 0;
    };

    /** @brief Read key,value[,group,app] CSV with quoted multiline records. */
    [[nodiscard]] MacroCsv readMacroCsv(std::string_view bytes);

    /** @brief Quote all fields and preserve embedded quotes, newlines and spaces verbatim. */
    [[nodiscard]] std::string writeMacroCsv(std::span<const MacroRecord> rows);

    /** @brief Locate each top-level array element in already parsed JSON for validation errors. */
    [[nodiscard]] std::vector<std::size_t> jsonItemLines(std::string_view bytes);
} // namespace lotus::settings
#endif
