// SPDX-License-Identifier: GPL-3.0-or-later
#include "dictionary.h"
#include "golden-reader.h"
#include "input_method.h"
#include "key_processor.h"
#include "test-utils.h"
#include "utf8.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <span>

int main(int argc, char** argv) {
    const std::span args(argv, static_cast<std::size_t>(argc));
    if (args.size() != 4 && (args.size() != 5 || std::string_view(args[4]) != "--developer")) {
        return 1;
    }
    const auto    rows  = readGolden(args[1]);
    const bool    telex = std::string_view(args[2]) == "Telex";
    std::ifstream file(args[3]);
    if (!check("fixtures available", file.is_open() && !rows.empty())) {
        return 1;
    }
    auto dictionary = std::make_shared<lotus::Dictionary>();
    dictionary->loadFromText(std::string(std::istreambuf_iterator<char>(file), {}));
    for (const auto& row : rows) {
        const auto& fields = row.fields;
        if (!check("valid bilingual fixture", fields.size() == 5 && (fields[1] == "yes" || fields[1] == "no"))) {
            continue;
        }
        const auto&         input = fields[telex ? 2 : 3];
        lotus::KeyProcessor processor(lotus::cachedInputMethod(telex ? lotus::InputMethodId::Telex : lotus::InputMethodId::Vni), true);
        processor.setDictionary(dictionary);
        lotus::Options options;
        options.developerMode    = argc == 5;
        options.autoNonVnRestore = fields[1] == "yes";
        options.w2u              = lotus::W2uMode::NonStart;
        options.bracketTransform = lotus::BracketTransformMode::Disabled;
        processor.setOptions(options);
        std::u32string output;
        // Add a word boundary to exercise restoration on the final word too.
        for (const auto key : lotus::utf8::decode(input + " ")) {
            const bool handled = processor.processKey(key, {});
            output += processor.takeCommit();
            if (!handled) {
                output += key;
            }
        }
        const auto actual   = lotus::utf8::encode(output);
        const auto expected = fields[4] + " ";
        check(actual == expected, fields[0] + ": " + input, expected, actual, args[2]);
    }
    return checkExitCode();
}
