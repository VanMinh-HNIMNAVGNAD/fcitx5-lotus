// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file macro-file.cpp
 * @brief Lossless CSV parsing and row location for Settings imports.
 */
#include "macro-file.h"

#include <algorithm>
#include <array>
#include <utility>

namespace lotus::settings {
    namespace {
        bool validHeader(const std::array<std::string, 4>& fields, std::size_t count) {
            constexpr std::array<std::string_view, 4> kNames{"key", "value", "group", "app"};
            if (count != 2 && count != 4) {
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (!std::ranges::equal(fields.at(i), kNames.at(i), [](char ch, char lower) { return (ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch) == lower; })) {
                    return false;
                }
            }
            return true;
        }
    } // namespace

    MacroCsv readMacroCsv(std::string_view bytes) {
        if (bytes.starts_with("\xef\xbb\xbf")) {
            bytes.remove_prefix(3);
        }
        MacroCsv    result;
        std::size_t line    = 1;
        std::size_t columns = 0;
        std::size_t pos     = 0;
        while (pos < bytes.size()) {
            const auto                 start = line;
            std::array<std::string, 4> fields;
            std::size_t                count = 0;
            for (;;) {
                if (count == fields.size()) {
                    return {.rows = {}, .errorLine = line};
                }
                auto& field = fields.at(count++);
                if (pos < bytes.size() && bytes[pos] == '"') {
                    ++pos;
                    bool closed = false;
                    while (pos < bytes.size()) {
                        const char ch = bytes[pos++];
                        if (ch == '"') {
                            if (pos == bytes.size() || bytes[pos] != '"') {
                                closed = true;
                                break;
                            }
                            ++pos;
                        } else if (ch == '\n' || (ch == '\r' && (pos == bytes.size() || bytes[pos] != '\n'))) {
                            ++line;
                        }
                        field += ch;
                    }
                    if (!closed) {
                        return {.rows = {}, .errorLine = start};
                    }
                } else {
                    while (pos < bytes.size() && bytes[pos] != ',' && bytes[pos] != '\n' && bytes[pos] != '\r') {
                        if (bytes[pos] == '"') {
                            return {.rows = {}, .errorLine = line};
                        }
                        field += bytes[pos++];
                    }
                }
                if (pos == bytes.size()) {
                    break;
                }
                const char delimiter = bytes[pos++];
                if (delimiter == ',') {
                    continue;
                }
                if (delimiter != '\r' && delimiter != '\n') {
                    return {.rows = {}, .errorLine = line};
                }
                if (delimiter == '\r' && pos < bytes.size() && bytes[pos] == '\n') {
                    ++pos;
                }
                ++line;
                break;
            }
            if (columns == 0) {
                if (!validHeader(fields, count)) {
                    return {.rows = {}, .errorLine = start};
                }
                columns = count;
            } else if (columns != count) {
                return {.rows = {}, .errorLine = start};
            } else {
                result.rows.push_back({std::move(fields[0]), std::move(fields[1]), std::move(fields[2]), std::move(fields[3]), start});
            }
        }
        if (columns == 0) {
            result.errorLine = 1;
        }
        return result;
    }

    std::string writeMacroCsv(std::span<const MacroRecord> rows) {
        std::string bytes = "key,value,group,app\r\n";
        for (const auto& row : rows) {
            const std::array<std::string_view, 4> fields{row.key, row.value, row.group, row.app};
            for (const auto field : fields) {
                bytes += '"';
                for (const auto ch : field) {
                    if (ch == '"') {
                        bytes += '"';
                    }
                    bytes += ch;
                }
                bytes += "\",";
            }
            bytes.back() = '\r';
            bytes += '\n';
        }
        return bytes;
    }

    std::vector<std::size_t> jsonItemLines(std::string_view bytes) {
        std::vector<std::size_t> lines;
        std::size_t              line    = 1;
        int                      depth   = 0;
        bool                     quoted  = false;
        bool                     escaped = false;
        bool                     next    = false;
        for (const auto ch : bytes) {
            if (ch == '\n') {
                ++line;
            }
            if (quoted) {
                if (!escaped && ch == '"') {
                    quoted = false;
                }
                escaped = !escaped && ch == '\\';
                continue;
            }
            if (next && ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n' && ch != ']') {
                lines.push_back(line);
                next = false;
            }
            if (ch == '"') {
                quoted = true;
            } else if (ch == '[' || ch == '{') {
                ++depth;
                next = depth == 1;
            } else if (ch == ']' || ch == '}') {
                --depth;
            } else if (ch == ',' && depth == 1) {
                next = true;
            }
        }
        return lines;
    }
} // namespace lotus::settings
