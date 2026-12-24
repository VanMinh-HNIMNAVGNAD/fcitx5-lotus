// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file macro-file.cpp
 * @brief Exercise physical lines and round-trip all macro fields.
 */
#include "../settings-gui/cpp/macro-file.h"
#include "test-utils.h"

#include <array>

int run_macro_file() {
    using namespace lotus::settings;
    const std::array rows{
        MacroRecord{.key = ";mail", .value = " Một, \"hai\"\r\nba\nbốn ", .group = "Nhóm, A", .app = "code"},
        MacroRecord{.key = "123", .value = "😀", .group = "", .app = ""},
    };
    const auto parsed = readMacroCsv(writeMacroCsv(rows));
    if (check("CSV rows", parsed.errorLine == 0 && parsed.rows.size() == rows.size())) {
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto& actual   = parsed.rows.at(i);
            const auto& expected = rows.at(i);
            check("CSV round trip", actual.key == expected.key && actual.value == expected.value && actual.group == expected.group && actual.app == expected.app);
        }
        check("CSV physical lines", parsed.rows.at(0).line == 2 && parsed.rows.at(1).line == 5);
    }
    const auto pair = readMacroCsv("\xef\xbb\xbfKey,Value\na,\"x,y\"");
    check("legacy pair with BOM", pair.errorLine == 0 && pair.rows.size() == 1 && pair.rows.at(0).value == "x,y");
    for (const auto* bad : {"", "value,key", "a,b,c,d,e"}) {
        check("bad header", readMacroCsv(bad).errorLine == 1);
    }
    for (const auto* bad : {"\"x", "a,\"b\"c", "a,mal\"formed", "a", "a,b,c", "a,b,c,d,e"}) {
        const auto error = readMacroCsv(std::string("key,value\r\na,\"b\nc\"\r\n") + bad);
        check("no partial import", error.rows.empty() && error.errorLine == 4);
    }
    const auto lines = jsonItemLines(R"([
        {"value":"}, \" {", "key":"a"},
        {"nested":[1,2]},
        null
    ])");
    check("JSON physical lines", lines == std::vector<std::size_t>{2, 3, 4});
    return checkExitCode("macro files: all checks passed");
}
