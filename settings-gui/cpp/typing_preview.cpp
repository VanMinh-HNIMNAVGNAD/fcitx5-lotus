// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings_backend.h"

#include "dictionary.h"
#include "input_method.h"
#include "key_processor.h"
#include "macro_table.h"

#include <utility>

QVariantMap SettingsBackend::previewTyping(const QString& input, const QString& method) {
    return previewTypingForApp(input, method, {});
}

QVariantMap SettingsBackend::previewTypingForApp(const QString& input, const QString& method, const QString& app) {
    if (input.isEmpty()) {
        return {{QStringLiteral("committed"), QString()}, {QStringLiteral("preedit"), QString()}};
    }

    const auto          id = method == QLatin1String("VNI") ? lotus::InputMethodId::Vni : lotus::InputMethodId::Telex;
    lotus::KeyProcessor processor(lotus::cachedInputMethod(id), true);
    auto                enabled   = [this](const char* key, bool fallback = true) { return values_.value(QLatin1String(key), fallback).toBool(); };
    auto                transform = [this](const char* key, int fallback) {
        const QString value = values_.value(QLatin1String(key)).toString();
        if (value == QLatin1String("Everywhere")) {
            return 2;
        }
        if (value == QLatin1String("Non-Start")) {
            return 1;
        }
        return value == QLatin1String("Disabled") ? 0 : fallback;
    };
    lotus::Options options;
    options.autoNonVnRestore    = enabled("AutoNonVnRestore");
    options.ddFreeStyle         = enabled("DdFreeStyle");
    options.macroEnabled        = enabled("EnableMacro");
    options.macroPrefix         = enabled("EnableMacroPrefix", false);
    options.autoCapitalizeMacro = enabled("CapitalizeMacro");
    options.spellCheckWithDicts = enabled("SpellCheck");
    options.modernStyle         = enabled("ModernStyle");
    options.freeMarking         = enabled("FreeMarking");
    options.w2u                 = static_cast<lotus::W2uMode>(transform("W2U", 1));
    options.bracketTransform    = static_cast<lotus::BracketTransformMode>(transform("BracketTransform", 0));
    options.timeFormat          = values_.value(QStringLiteral("TimeFormat"), QStringLiteral("%H:%M")).toString().toStdString();
    options.dateFormat          = values_.value(QStringLiteral("DateFormat"), QStringLiteral("%d/%m/%Y")).toString().toStdString();
    const auto charsets         = getEnumOptions(QStringLiteral("OutputCharset"));
    for (qsizetype i = 0; i < charsets.size() && static_cast<size_t>(i) < lotus::kCharsetCount; ++i) {
        if (charsets.at(i).toMap().value(QStringLiteral("value")) == values_.value(QStringLiteral("OutputCharset"))) {
            options.outputCharset = static_cast<lotus::Charset>(i);
            break;
        }
    }
    options.developerMode =
        enabled("DeveloperMode", false) && lotus::developerAppMatches(values_.value(QStringLiteral("DeveloperApps")).toString().toStdString(), app.toStdString());
    if (options.developerMode) {
        processor.setDeveloperExceptions(lotus::developerExceptions(values_.value(QStringLiteral("DeveloperExceptions")).toString().toStdString()));
    }
    processor.setOptions(options);
    auto table = std::make_shared<lotus::MacroTable>();
    for (const auto& item : std::as_const(macros_)) {
        const auto macro = item.toMap();
        if (!macro.value(QStringLiteral("invalid")).toBool()) {
            table->setForApp(macro.value(QStringLiteral("app")).toString().toStdString(), macro.value(QStringLiteral("key")).toString().toStdString(),
                             macro.value(QStringLiteral("value")).toString().toStdString());
        }
    }
    processor.setMacroTable(std::move(table));
    if (enabled("EnableScopedMacros", false)) {
        processor.setMacroApplication(app.toStdString());
    }

    // Reuse the sorted dictionary across edits of the sample. Only the processor
    // holds composition state and it never outlives this call.
    const bool custom = enabled("EnableDictionary", false);
    if (!previewDictionary_ || previewCustom_ != custom) {
        auto        dictionary = std::make_shared<lotus::Dictionary>();
        const auto& words      = custom ? dictionaryWords_ : globalDictionaryWords_;
        dictionary->loadFromText(words.join(QLatin1Char('\n')).toStdString());
        previewDictionary_ = std::move(dictionary);
        previewCustom_     = custom;
    }
    processor.setDictionary(previewDictionary_);

    std::u32string committed;
    const auto     keys = input.toStdU32String();
    for (const auto key : keys) {
        const bool accepted = processor.processKey(key, {});
        committed += processor.takeCommit();
        if (!accepted) {
            committed += key;
        }
    }
    return {{QStringLiteral("committed"), QString::fromStdU32String(committed)}, {QStringLiteral("preedit"), QString::fromStdU32String(processor.preedit())}};
}
