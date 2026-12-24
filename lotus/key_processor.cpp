/*
 * SPDX-FileCopyrightText: 2018 Luong Thanh Lam <ltlam93@gmail.com>
 * SPDX-FileCopyrightText: 2022-2022 CSSlayer <wengxt@gmail.com>
 * SPDX-FileCopyrightText: 2026-2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file key_processor.cpp
 * @brief Key event wrapper around the engine, ported 1:1 from bamboo/fcitxbambooengine.go.
 */

#include "key_processor.h"

#include "case_map.h"
#include "engine_utils.h"
#include "rebuild.h"
#include "utf8.h"
#include "utils.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <utility>

namespace lotus {

    MacroCase determineMacroCase(std::u32string_view text) {
        bool hasLower = false;
        bool hasUpper = false;
        for (const char32_t codePoint : text) {
            if (case_map::isLower(codePoint)) {
                hasLower = true;
            } else if (case_map::isUpper(codePoint)) {
                hasUpper = true;
            }
            if (hasLower && hasUpper) {
                return MacroCase::NoChange;
            }
        }
        if (hasLower) {
            return MacroCase::AllSmall;
        }
        if (hasUpper) {
            return MacroCase::AllCapital;
        }
        return MacroCase::NoChange;
    }

    char32_t getLastRune(std::u32string_view text) {
        return text.empty() ? 0 : text.back();
    }

    bool inKeyList(const std::vector<char32_t>& list, char32_t key) {
        return std::ranges::find(list, key) != list.end();
    }

    KeyProcessor::KeyProcessor(InputMethod inputMethod, bool spellCheckWithDictsDefault) : engine_(std::move(inputMethod), kEstdFlags) {
        options_.spellCheckWithDicts = spellCheckWithDictsDefault;
    }

    void KeyProcessor::setOptions(const Options& options) {
        options_          = options;
        EngineFlags flags = kEstdFlags;
        if (options.modernStyle) {
            flags.remove(EngineFlag::StdToneStyle);
        } else {
            flags.add(EngineFlag::StdToneStyle);
        }
        if (options.freeMarking) {
            flags.add(EngineFlag::FreeToneMarking);
        } else {
            flags.remove(EngineFlag::FreeToneMarking);
        }
        // Go compared against 0: an unset (follow flags) mode enabled the flag, Disabled cleared it.
        if (!options.w2u.has_value() || *options.w2u != W2uMode::Disabled) {
            flags.add(EngineFlag::W2uEnabled);
        } else {
            flags.remove(EngineFlag::W2uEnabled);
        }
        if (!options.bracketTransform.has_value() || *options.bracketTransform != BracketTransformMode::Disabled) {
            flags.add(EngineFlag::BracketTransformEnabled);
        } else {
            flags.remove(EngineFlag::BracketTransformEnabled);
        }
        engine_.setFlag(flags);
        engine_.setW2uMode(options.w2u);
        engine_.setBracketTransformMode(options.bracketTransform);
    }

    Options& KeyProcessor::options() {
        return options_;
    }

    const Options& KeyProcessor::options() const {
        return options_;
    }

    void KeyProcessor::setMacroEnabled(bool enabled) {
        options_.macroEnabled = enabled;
    }

    void KeyProcessor::setShouldRestoreKeyStrokes(bool restore) {
        shouldRestoreKeyStrokes_ = restore;
    }

    bool KeyProcessor::shouldRestoreKeyStrokes() const {
        return shouldRestoreKeyStrokes_;
    }

    void KeyProcessor::setMacroTable(std::shared_ptr<const MacroTable> table) {
        macroTable_ = std::move(table);
    }

    void KeyProcessor::setMacroApplication(std::string_view app) {
        if (macroApp_ != app) {
            macroApp_ = app;
        }
    }

    void KeyProcessor::setDictionary(std::shared_ptr<const Dictionary> dictionary) {
        dictionary_ = std::move(dictionary);
    }

    void KeyProcessor::setDeveloperExceptions(std::shared_ptr<const Dictionary> exceptions) {
        developerExceptions_ = std::move(exceptions);
    }

    std::optional<bool> KeyProcessor::processDeveloperKey(uint32_t keyVal, KeyStates states) {
        const auto key = static_cast<char32_t>(keyVal);
        // A rebuilt preedit has no trustworthy original keys. Leave that word alone.
        if (rawKeys_.empty() && !preedit_.empty()) {
            return std::nullopt;
        }
        if (!isValidState(states)) {
            if (!preedit_.empty()) {
                commitPreedit();
            }
            return false;
        }
        if (keyVal == kFcitxBackSpace) {
            if (token_ == DeveloperToken::Text) {
                return std::nullopt;
            }
            rawKeys_.pop_back();
            token_ = developerToken(rawKeys_);
            if (token_ == DeveloperToken::Text) {
                // Removing the marker should restore the same preedit as typing just the prefix.
                const auto prefix = std::exchange(rawKeys_, {});
                engine_.reset();
                preedit_.clear();
                for (const auto ch : prefix) {
                    processWordKey(ch, {});
                }
            } else {
                updatePreedit(rawKeys_);
            }
            return true;
        }
        const bool printable = key >= U'!' && key <= U'~';
        if (printable && (token_ == DeveloperToken::Text || continuesToken(token_, key) || key == U'@' || key == U'/' || key == U'\\')) {
            // A long URL or identifier should not grow the candidate window without bound.
            constexpr std::size_t kMaxToken = 256;
            if (rawKeys_.size() >= kMaxToken) {
                commit_ = withDelimiter(rawKeys_);
                rawKeys_.clear();
                delimited_ = false;
                token_     = token_ == DeveloperToken::Text ? DeveloperToken::Identifier : token_;
                engine_.reset();
            }
            rawKeys_.push_back(key);
            if (rawKeys_ == U"//" || rawKeys_ == U"/*") {
                // A leading comment marker does not make the following prose a path.
                commitPreeditAndReset(rawKeys_);
                return true;
            }
            if (token_ != DeveloperToken::Address) {
                token_ = std::max(token_, developerToken(rawKeys_));
            }
            if (token_ != DeveloperToken::Text) {
                engine_.reset();
                updatePreedit(rawKeys_);
                return true;
            }
            if (engine_.canProcessKey(key) || (options_.macroEnabled && key >= U'0' && key <= U'9')) {
                return std::nullopt;
            }
            rawKeys_.pop_back();
        }
        if (rawKeys_.empty()) {
            return std::nullopt;
        }
        return finishDeveloperWord(key);
    }

    std::optional<bool> KeyProcessor::finishDeveloperWord(char32_t key) {
        const bool explicitRaw = developerExceptions_ && developerExceptions_->hasWord(case_map::toLower(rawKeys_));
        if (token_ == DeveloperToken::Text && !explicitRaw && !developerKeyword(rawKeys_)) {
            return std::nullopt;
        }
        std::u32string text      = rawKeys_;
        const bool     wordBreak = utils::isWordBreakSymbol(key);
        bool           expanded  = false;
        if ((wordBreak || key == kFcitxTab) && options_.macroEnabled && !macroTableEmpty() && token_ != DeveloperToken::Address) {
            if (const auto value = macroTable_->getForApp(macroApp_, text)) {
                text     = expandMacro(text, *value);
                expanded = true;
            }
        }
        if (!expanded && token_ == DeveloperToken::Text && !explicitRaw) {
            const auto vn = getProcessedString(toMask(Mode::VietnameseMode) | toMask(Mode::LowerCase));
            if (dictionary_ && dictionary_->hasWord(vn)) {
                return std::nullopt;
            }
        }
        if (wordBreak) {
            text.push_back(key);
        }
        commitPreeditAndReset(std::move(text));
        return wordBreak || expanded;
    }

    std::optional<bool> KeyProcessor::processMacroPrefix(uint32_t keyVal, KeyStates states) {
        const auto key     = static_cast<char32_t>(keyVal);
        const bool enabled = options_.macroPrefix && options_.macroEnabled && !macroTableEmpty();
        if (prefixedKeys_.empty()) {
            if (!enabled || key != U';' || !preedit_.empty() || !isValidState(states) || !macroTable_->hasPrefixForApp(macroApp_, U";")) {
                return std::nullopt;
            }
            prefixedKeys_ = U";";
            updatePreedit(prefixedKeys_);
            return true;
        }
        if (!isValidState(states)) {
            commitPreedit();
            return false;
        }
        if (keyVal == kFcitxBackSpace) {
            prefixedKeys_.pop_back();
            updatePreedit(prefixedKeys_);
            return true;
        }
        const bool letterOrDigit = utils::isAlpha(key) || (key >= U'0' && key <= U'9');
        if (enabled && letterOrDigit) {
            prefixedKeys_.push_back(key);
            if (macroTable_->hasPrefixForApp(macroApp_, prefixedKeys_)) {
                updatePreedit(prefixedKeys_);
                return true;
            }
            prefixedKeys_.pop_back();
        } else if (enabled && (utils::isWordBreakSymbol(key) || keyVal == kFcitxTab)) {
            if (const auto value = macroTable_->getForApp(macroApp_, prefixedKeys_)) {
                auto text = expandMacro(prefixedKeys_, *value);
                if (keyVal != kFcitxTab) {
                    text.push_back(key);
                }
                commitPreeditAndReset(std::move(text));
                return true;
            }
        }

        // A near miss is an ordinary word that starts with a semicolon. Keep the
        // delimiter in the preedit: committing it while the suffix is still being
        // composed loses the suffix on delivery paths that reset after a commit.
        const auto suffix  = prefixedKeys_.substr(1);
        const bool restore = std::exchange(shouldRestoreKeyStrokes_, false);
        reset();
        delimited_ = true;
        std::u32string committed;
        const auto     feed = [&](uint32_t nextKey, KeyStates nextStates) {
            const bool handled = processWordKey(nextKey, nextStates);
            if (preedit_.empty() && std::exchange(delimited_, false)) {
                // The key was rejected without a commit, so nothing emitted the delimiter.
                commit_.insert(0, 1, U';');
            }
            committed += std::exchange(commit_, {});
            return handled;
        };
        for (const auto ch : suffix) {
            if (!feed(ch, {})) {
                committed.push_back(ch);
            }
        }
        shouldRestoreKeyStrokes_ = restore && !suffix.empty();
        const bool handled       = feed(keyVal, states);
        commit_                  = std::move(committed);
        return handled;
    }

    std::u32string KeyProcessor::withDelimiter(std::u32string_view text) const {
        std::u32string out(delimited_ ? U";" : U"");
        out += text;
        return out;
    }

    std::optional<std::u32string> KeyProcessor::getDelimitedMacroText() const {
        if (!delimited_ || !options_.macroPrefix || !options_.macroEnabled || macroTableEmpty()) {
            return std::nullopt;
        }
        // Raw keys first, like the live match. The composed text covers triggers with Vietnamese letters.
        const auto raw = token_ != DeveloperToken::Text ? rawKeys_ : getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::FullText));
        for (const auto& word : {raw, getProcessedString(toMask(Mode::PunctuationMode))}) {
            const auto trigger = withDelimiter(word);
            if (const auto value = macroTable_->getForApp(macroApp_, trigger)) {
                return expandMacro(trigger, *value);
            }
        }
        return std::nullopt;
    }

    bool KeyProcessor::processDelimitedKey(uint32_t keyVal, KeyStates states) {
        const auto key      = static_cast<char32_t>(keyVal);
        const bool digit    = key >= U'0' && key <= U'9';
        const bool boundary = keyVal == kFcitxTab || (utils::isWordBreakSymbol(key) && !digit);
        if (boundary && isValidState(states) && !shouldRestoreKeyStrokes_) {
            if (auto text = getDelimitedMacroText()) {
                if (keyVal != kFcitxTab) {
                    text->push_back(key);
                }
                // The trigger includes the delimiter, so the expansion replaces it.
                delimited_ = false;
                commitPreeditAndReset(std::move(*text));
                return true;
            }
        }
        const bool handled = processWordKey(keyVal, states);
        if (preedit_.empty() && commit_.empty()) {
            // Backspace removed the last letter. Only the delimiter is left, so a trigger can start again.
            delimited_    = false;
            prefixedKeys_ = U";";
            updatePreedit(prefixedKeys_);
        }
        return handled;
    }

    bool KeyProcessor::processKey(uint32_t keyVal, KeyStates states) {
        if (delimited_) {
            return processDelimitedKey(keyVal, states);
        }
        if (!prefixedKeys_.empty() || (options_.macroPrefix && keyVal == U';' && !shouldRestoreKeyStrokes_)) {
            if (const auto result = processMacroPrefix(keyVal, states)) {
                updateLastKeyWithShift(keyVal, states);
                return *result;
            }
        }
        return processWordKey(keyVal, states);
    }

    bool KeyProcessor::processWordKey(uint32_t keyVal, KeyStates states) {
        if ((options_.developerMode || token_ != DeveloperToken::Text) && !shouldRestoreKeyStrokes_) {
            if (const auto result = processDeveloperKey(keyVal, states)) {
                updateLastKeyWithShift(keyVal, states);
                return *result;
            }
        }
        // Go defers updateLastKeyWithShift, so the bookkeeping runs on every return path.
        const bool accepted = preeditProcessKeyEvent(keyVal, states);
        if (options_.developerMode && !rawKeys_.empty() && keyVal == kFcitxBackSpace) {
            rawKeys_ = getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::FullText));
        }
        updateLastKeyWithShift(keyVal, states);
        return accepted;
    }

    bool KeyProcessor::preeditProcessKeyEvent(uint32_t keyVal, KeyStates states) {
        const auto keyRune    = static_cast<char32_t>(keyVal);
        const bool hasPreedit = !preedit_.empty();

        // workaround for chrome's address bar and Google SpreadSheets
        if (!shouldRestoreKeyStrokes_ && (!isValidState(states) || !canProcessKey(keyVal) || (!options_.macroEnabled && !hasPreedit && !engine_.canProcessKey(keyRune)))) {
            if (hasPreedit) {
                commitPreeditAndReset(getPreeditString());
            }
            return false;
        }

        if (keyVal == kFcitxBackSpace) {
            if (!hasPreedit) {
                return false;
            }
            if (runeCount() == 1) {
                commitPreeditAndReset(U"");
                return true;
            }
            engine_.removeLastChar(true);
            updatePreedit(getPreeditString());
            return true;
        }

        const std::u32string oldText = getPreeditString();
        if (keyVal == kFcitxTab) {
            std::optional<std::u32string> macroText = getMacroText();
            if (macroText.has_value()) {
                commitPreeditAndReset(std::move(*macroText));
            } else {
                commitPreeditAndReset(getComposedString(oldText));
                return false;
            }
            return true;
        }

        auto [newText, isWordBreakRune] = getCommitText(keyVal, states, oldText);
        if (isWordBreakRune) {
            commitPreeditAndReset(std::move(newText));
            return true;
        }
        updatePreedit(newText);
        return true;
    }

    std::pair<std::u32string, bool> KeyProcessor::getCommitText(uint32_t keyVal, KeyStates states, std::u32string_view oldText) {
        auto keyRune = static_cast<char32_t>(keyVal);
        // restore key strokes by pressing Shift + Space
        if (shouldRestoreKeyStrokes_) {
            shouldRestoreKeyStrokes_ = false;
            engine_.restoreLastWord(!utils::hasAnyVietnameseRune(oldText));
            return {getPreeditString(), false};
        }
        const bool canProcess = engine_.canProcessKey(keyRune);
        if (canProcess || (options_.macroEnabled && keyRune >= U'0' && keyRune <= U'9')) {
            if (!canProcess && shouldRestoreBeforeDigit(keyRune)) {
                engine_.restoreLastWord(false);
            }
            if (states.has(KeyState::Lock)) {
                keyRune = toUpper(keyRune);
            }
            engine_.processKey(keyRune, getBambooInputMode());
            if (inKeyList(engine_.inputMethod().appendingKeys, keyRune)) {
                const std::u32string fullSeq = getProcessedString(toMask(Mode::VietnameseMode));
                std::u32string       newText;
                if (shouldFallbackToEnglish(true)) {
                    newText = getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::FullText));
                } else {
                    newText = fullSeq;
                }
                if (!fullSeq.empty() && getLastRune(fullSeq) == keyRune) {
                    // [[ => [
                    const std::u32string ret             = getPreeditString();
                    const char32_t       lastRune        = getLastRune(ret);
                    const bool           isWordBreakRune = utils::isWordBreakSymbol(lastRune);
                    // Go calls this hacking: the word break rune left behind by the doubled key is
                    // re-typed as a space in English mode.
                    if (isWordBreakRune) {
                        engine_.removeLastChar(false);
                        engine_.processKey(U' ', toMask(Mode::EnglishMode));
                    }
                    return {ret, isWordBreakRune};
                }
                if (!newText.empty() && getLastRune(newText) == keyRune) {
                    // f] => f]
                    const bool isWordBreakRune = utils::isWordBreakSymbol(keyRune);
                    if (isWordBreakRune) {
                        engine_.removeLastChar(false);
                        engine_.processKey(U' ', toMask(Mode::EnglishMode));
                    }
                    std::u32string text(oldText);
                    text.push_back(keyRune);
                    return {std::move(text), isWordBreakRune};
                }
                // ] => o?
                return {getPreeditString(), false};
            }
            return {getPreeditString(), false};
        }
        if (utils::isWordBreakSymbol(keyRune)) {
            if (options_.macroEnabled && macroTable_ != nullptr) {
                if (const auto macroVal = macroTable_->getForApp(macroApp_, oldText)) {
                    engine_.reset();
                    std::u32string text = expandMacro(oldText, *macroVal);
                    text.push_back(keyRune);
                    return {std::move(text), true};
                }
            }
            if (utils::hasAnyVietnameseRune(oldText) && mustFallbackToEnglish()) {
                engine_.restoreLastWord(false);
                std::u32string newText = getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::FullText));
                newText.push_back(keyRune);
                engine_.processKey(keyRune, toMask(Mode::EnglishMode));
                return {std::move(newText), true};
            }
            engine_.processKey(keyRune, toMask(Mode::EnglishMode));
            std::u32string text(oldText);
            text.push_back(keyRune);
            return {std::move(text), true};
        }
        return {std::u32string{}, true};
    }

    std::u32string KeyProcessor::encodeText(std::u32string_view text) const {
        // Go keeps the encoded bytes in a string; the boundary of the port is UTF-32, so the bytes
        // are decoded back to code points. The Unicode charset is the identity apart from the code
        // points a UTF-8 round trip cannot carry, which utf8::sanitize replaces the same way, so the
        // round trip is skipped.
        if (options_.outputCharset == Charset::Unicode) {
            return utf8::sanitize(text);
        }
        return utf8::decode(encode(options_.outputCharset, text));
    }

    std::optional<std::u32string> KeyProcessor::getMacroText() const {
        if (!options_.macroEnabled || macroTableEmpty()) {
            return std::nullopt;
        }
        const std::u32string text     = getProcessedString(toMask(Mode::PunctuationMode));
        const auto           macroVal = macroTable_->getForApp(macroApp_, text);
        if (!macroVal.has_value()) {
            return std::nullopt;
        }
        return expandMacro(text, *macroVal);
    }

    std::u32string KeyProcessor::getProcessedString(ModeSet mode) const {
        return engine_.processedString(mode);
    }

    std::u32string KeyProcessor::getPreeditString() const {
        if (!prefixedKeys_.empty()) {
            return prefixedKeys_;
        }
        if (token_ != DeveloperToken::Text) {
            return rawKeys_;
        }
        if (shouldFallbackToEnglish(true)) {
            return getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::FullText));
        }
        return getProcessedString(toMask(Mode::PunctuationMode) | toMask(Mode::FullText));
    }

    std::u32string KeyProcessor::getComposedString(std::u32string_view oldText) const {
        if (utils::hasAnyVietnameseRune(oldText) && mustFallbackToEnglish()) {
            return getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::FullText));
        }
        return std::u32string(oldText);
    }

    std::size_t KeyProcessor::runeCount() const {
        return getPreeditString().size();
    }

    ModeSet KeyProcessor::getBambooInputMode() const {
        if (shouldFallbackToEnglish(false)) {
            return toMask(Mode::EnglishMode);
        }
        return toMask(Mode::VietnameseMode);
    }

    void KeyProcessor::updateLastKeyWithShift(uint32_t keyVal, KeyStates states) {
        if (engine_.canProcessKey(static_cast<char32_t>(keyVal))) {
            lastKeyWithShift_ = states.has(KeyState::Shift);
        } else {
            lastKeyWithShift_ = false;
        }
    }

    bool KeyProcessor::macroTableEmpty() const {
        return macroTable_ == nullptr || macroTable_->emptyForApp(macroApp_);
    }

    bool KeyProcessor::shouldRestoreBeforeDigit(char32_t digitRune) const {
        if (shouldFallbackToEnglish(true)) {
            return true;
        }
        const std::u32string lastWord = getProcessedString(toMask(Mode::VietnameseMode));
        if (!utils::hasAnyVietnameseRune(lastWord) || !mustFallbackToEnglish()) {
            return false;
        }
        if (options_.macroEnabled && !macroTableEmpty()) {
            std::u32string candidate = getProcessedString(toMask(Mode::PunctuationMode));
            candidate.push_back(digitRune);
            if (macroTable_->hasPrefixForApp(macroApp_, candidate)) {
                return false;
            }
        }
        return true;
    }

    std::u32string KeyProcessor::replaceAllText(std::u32string_view text, std::u32string_view needle, std::u32string_view replacement) {
        if (needle.empty()) {
            return std::u32string(text);
        }
        std::u32string out;
        out.reserve(text.size());
        std::size_t index = 0;
        while (index < text.size()) {
            if (text.compare(index, needle.size(), needle) == 0) {
                out.append(replacement);
                index += needle.size();
                continue;
            }
            out.push_back(text[index]);
            ++index;
        }
        return out;
    }

    std::string KeyProcessor::goTimeLayout(std::string_view format) {
        // Go: strftimeReplacer, applied left to right (no pattern is a prefix of another one).
        static constexpr std::array<std::pair<std::string_view, std::string_view>, 18> kReplacements = {
            {
                {"%H", "15"},
                {"%I", "03"},
                {"%M", "04"},
                {"%S", "05"},
                {"%p", "PM"},
                {"%P", "pm"},
                {"%d", "02"},
                {"%m", "01"},
                {"%Y", "2006"},
                {"%y", "06"},
                {"%b", "Jan"},
                {"%B", "January"},
                {"%a", "Mon"},
                {"%A", "Monday"},
                {"%D", "01/02/06"},
                {"%F", "2006-01-02"},
                {"%T", "15:04:05"},
                {"%R", "15:04"},
            },
        };
        std::string out;
        out.reserve(format.size());
        std::size_t index = 0;
        while (index < format.size()) {
            bool matched = false;
            for (const auto& [from, to] : kReplacements) {
                if (format.compare(index, from.size(), from) == 0) {
                    out.append(to);
                    index += from.size();
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                out.push_back(format[index]);
                ++index;
            }
        }
        return out;
    }

    std::string KeyProcessor::strftimePattern(std::string_view layout) {
        // Longest token first so that "2006" wins over "06" and "January" over "Jan".
        static constexpr std::array<std::pair<std::string_view, std::string_view>, 14> kTokens = {
            {
                {"2006", "%Y"},
                {"January", "%B"},
                {"Jan", "%b"},
                {"Monday", "%A"},
                {"Mon", "%a"},
                {"15", "%H"},
                {"03", "%I"},
                {"04", "%M"},
                {"05", "%S"},
                {"02", "%d"},
                {"01", "%m"},
                {"06", "%y"},
                {"PM", "%p"},
                {"pm", "%P"},
            },
        };
        std::string out;
        out.reserve(layout.size());
        std::size_t index = 0;
        while (index < layout.size()) {
            bool matched = false;
            for (const auto& [token, specifier] : kTokens) {
                if (layout.compare(index, token.size(), token) == 0) {
                    out.append(specifier);
                    index += token.size();
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                out.push_back(layout[index]);
                ++index;
            }
        }
        return out;
    }

    std::string KeyProcessor::formatTime(std::string_view format) {
        if (format.empty()) {
            return "";
        }
        const std::string layout = goTimeLayout(format);
        if (layout.empty()) {
            return "";
        }
        // Go renders the reference layout "15:04:05 02/01/2006" when the format still holds a '%'
        // that the replacer did not know.
        constexpr std::string_view kFallbackLayout = "15:04:05 02/01/2006";
        const std::string pattern = (std::string_view(layout) == format && format.find('%') != std::string_view::npos) ? strftimePattern(kFallbackLayout) : strftimePattern(layout);

        const std::time_t now = std::time(nullptr);
        std::tm           localTime{};
        if (::localtime_r(&now, &localTime) == nullptr) {
            return "";
        }
        std::array<char, 256> buffer{};
        const std::size_t     written = std::strftime(buffer.data(), buffer.size(), pattern.c_str(), &localTime);
        if (written == 0) {
            return "";
        }
        return {buffer.data(), written};
    }

    std::u32string KeyProcessor::expandMacro(std::u32string_view str, std::u32string_view macroText) const {
        constexpr std::u32string_view kTimeMacro = U"$TIME";
        constexpr std::u32string_view kDateMacro = U"$DATE";
        std::u32string                text(macroText);
        if (!options_.timeFormat.empty() && text.find(kTimeMacro) != std::u32string::npos) {
            text = replaceAllText(text, kTimeMacro, utf8::decode(formatTime(options_.timeFormat)));
        }
        if (!options_.dateFormat.empty() && text.find(kDateMacro) != std::u32string::npos) {
            text = replaceAllText(text, kDateMacro, utf8::decode(formatTime(options_.dateFormat)));
        }
        if (options_.autoCapitalizeMacro) {
            switch (determineMacroCase(str)) {
                case MacroCase::AllSmall: return case_map::toLower(text);
                case MacroCase::AllCapital: return case_map::toUpper(text);
                case MacroCase::NoChange: break;
            }
        }
        return text;
    }

    void KeyProcessor::updatePreedit(std::u32string_view processedStr) {
        std::u32string encodedStr = encodeText(withDelimiter(processedStr));
        if (encodedStr.empty()) {
            preedit_.clear();
            commit_.clear();
            return;
        }
        preedit_ = std::move(encodedStr);
    }

    void KeyProcessor::commitPreeditAndReset(std::u32string text) {
        rebuiltPreedit_ = false;
        rawKeys_.clear();
        prefixedKeys_.clear();
        token_     = DeveloperToken::Text;
        commit_    = text.empty() ? std::move(text) : withDelimiter(text);
        delimited_ = false;
        preedit_.clear();
        engine_.reset();
    }

    bool KeyProcessor::isHornElongatedWord(std::u32string_view vnSeq) const {
        if (vnSeq.size() < 4U) {
            return false;
        }
        const char32_t tailChar = vnSeq.back();
        if (tailChar != U'a' && tailChar != U'e') {
            return false;
        }

        const std::size_t tailCount = utils::countTrailingRepeat(vnSeq, tailChar);
        if (tailCount < 3U || tailCount >= vnSeq.size()) {
            return false;
        }
        const std::u32string_view head = vnSeq.substr(0U, vnSeq.size() - tailCount);
        const char32_t            bare = utils::addToneToChar(head.back(), Tone::None);
        if (bare != U'ư' && bare != U'ơ') {
            return false;
        }
        const std::u32string rawSeq = getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::LowerCase));

        if (!rawSeq.empty() && rawSeq.front() == U'w') {
            return false;
        }
        if (options_.spellCheckWithDicts) {
            return dictionary_ != nullptr && dictionary_->hasWordOrPrefix(head);
        }
        if (lotus::isValid(processWordToComposition(head, !options_.modernStyle), true)) {
            return true;
        }
        if (tailChar == U'a') {
            std::u32string withA(head);
            withA.push_back(U'a');
            return lotus::isValid(processWordToComposition(withA, !options_.modernStyle), true);
        }
        return false;
    }

    bool KeyProcessor::mustFallbackToEnglish() const {
        if (!options_.autoNonVnRestore) {
            return false;
        }
        const std::u32string vnSeq = getProcessedString(toMask(Mode::VietnameseMode) | toMask(Mode::LowerCase));
        if (vnSeq.empty()) {
            return false;
        }
        // dd is allowed even in a non-Vietnamese sequence because it is a common abbreviation.
        if (options_.ddFreeStyle && vnSeq.find(U'đ') != std::u32string::npos) {
            return false;
        }
        if (isHornElongatedWord(vnSeq)) {
            return false;
        }
        if (options_.spellCheckWithDicts) {
            return dictionary_ == nullptr || !dictionary_->hasWord(vnSeq);
        }
        return !engine_.isValid(true);
    }

    bool KeyProcessor::shouldFallbackToEnglish(bool checkVnRune) const {
        if (!options_.autoNonVnRestore) {
            return false;
        }
        const std::u32string vnSeq = getProcessedString(toMask(Mode::VietnameseMode) | toMask(Mode::LowerCase));
        if (vnSeq.empty()) {
            return false;
        }
        if (options_.macroEnabled && !macroTableEmpty()) {
            if (macroTable_->getForApp(macroApp_, getProcessedString(toMask(Mode::PunctuationMode))).has_value()) {
                return false;
            }
        }
        // dd is allowed even in a non-Vietnamese sequence because it is a common abbreviation.
        if (options_.ddFreeStyle && !utils::hasAnyVietnameseVower(vnSeq) && (vnSeq.back() == U'd' || vnSeq.find(U'đ') != std::u32string::npos)) {
            return false;
        }
        if (checkVnRune && !utils::hasAnyVietnameseRune(vnSeq)) {
            return false;
        }
        if (isHornElongatedWord(vnSeq)) {
            return false;
        }
        // A dictionary word (or the beginning of one) must not be restored to the raw key strokes
        // while it is still being typed; an incomplete word is still rejected at the word break by
        // mustFallbackToEnglish.
        if (options_.spellCheckWithDicts && dictionary_ != nullptr && dictionary_->hasWordOrPrefix(vnSeq)) {
            return false;
        }
        return !engine_.isValid(false);
    }

    bool KeyProcessor::canProcessKey(uint32_t keyVal) const {
        const auto keyRune = static_cast<char32_t>(keyVal);
        if (!prefixedKeys_.empty() && keyVal == kFcitxTab && options_.macroEnabled && !macroTableEmpty()) {
            return macroTable_->getForApp(macroApp_, prefixedKeys_).has_value();
        }
        if (keyVal == kFcitxTab && getDelimitedMacroText().has_value()) {
            return true;
        }
        if (token_ != DeveloperToken::Text && continuesToken(token_, keyRune)) {
            return true;
        }
        if (keyVal == kFcitxSpace || keyVal == kFcitxBackSpace || utils::isWordBreakSymbol(keyRune)) {
            return true;
        }
        if (keyVal == kFcitxTab && options_.macroEnabled && !macroTableEmpty() && !preedit_.empty()) {
            if (macroTable_->getForApp(macroApp_, getProcessedString(toMask(Mode::PunctuationMode))).has_value()) {
                return true;
            }
        }
        return engine_.canProcessKey(keyRune);
    }

    bool KeyProcessor::isValidState(KeyStates states) {
        return !states.intersects(kInvalidStates);
    }

    char32_t KeyProcessor::toUpper(char32_t keyRune) const {
        switch (keyRune) {
            case U'[':
                if (engine_.canProcessKey(keyRune)) {
                    return U'{';
                }
                break;
            case U']':
                if (engine_.canProcessKey(keyRune)) {
                    return U'}';
                }
                break;
            case U'{':
                if (engine_.canProcessKey(keyRune)) {
                    return U'[';
                }
                break;
            case U'}':
                if (engine_.canProcessKey(keyRune)) {
                    return U']';
                }
                break;
            default: break;
        }
        return keyRune;
    }

    const std::u32string& KeyProcessor::preedit() const {
        return preedit_;
    }

    std::u32string KeyProcessor::takeCommit() {
        // Go copies commitText, clears the field and then encodes the copy (EnginePullCommit).
        return encodeText(std::exchange(commit_, std::u32string{}));
    }

    bool KeyProcessor::restoreCurrentWord() {
        if (preedit_.empty() || !prefixedKeys_.empty() || rebuiltPreedit_ || token_ != DeveloperToken::Text || !commit_.empty()) {
            return false;
        }
        const auto raw = getProcessedString(toMask(Mode::EnglishMode) | toMask(Mode::FullText));
        if (raw.empty() || encodeText(withDelimiter(raw)) == preedit_) {
            return false;
        }
        engine_.restoreLastWord(false);
        const auto before = preedit_;
        updatePreedit(getPreeditString());
        return before != preedit_;
    }

    void KeyProcessor::commitPreedit() {
        commitPreeditAndReset(getPreeditString());
    }

    void KeyProcessor::reset() {
        commitPreeditAndReset(U"");
    }

    void KeyProcessor::rebuildFromText(std::u32string_view text) {
        rawKeys_.clear();
        prefixedKeys_.clear();
        delimited_      = false;
        token_          = DeveloperToken::Text;
        rebuiltPreedit_ = !text.empty();
        engine_.rebuildFromText(text);
        // Go stores the raw rendering here (EngineRebuildFromText does not encode it), unlike
        // updatePreedit which stores the charset encoded text.
        preedit_ = getPreeditString();
        commit_.clear();
    }

    Engine& KeyProcessor::engine() {
        return engine_;
    }

} // namespace lotus
