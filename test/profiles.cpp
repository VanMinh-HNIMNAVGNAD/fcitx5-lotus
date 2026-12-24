// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file profiles.cpp
 * @brief Apply, cancel, fail and recover local profiles on the private Settings bus.
 */
#include "settings_backend.h"
#include "test-utils.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <functional>

/** @brief The caller seeds a 7.1.1 snapshot and controls mock write failures. */
void testProfiles(I18nBridge& i18n, const std::function<void(const QString&)>& failWrite) {
    const auto      first  = QStringLiteral("Viết văn bản");
    const auto      second = QStringLiteral("Lập trình");
    const auto      copy   = QStringLiteral("Bản sao");
    const auto      extras = QVariantMap{{QStringLiteral("macros"), true}, {QStringLiteral("dictionary"), true}, {QStringLiteral("keymaps"), true}};
    SettingsBackend backend(&i18n);
    const auto      initialValues = backend.values();
    const auto      initialRules  = backend.appRules();
    const auto      initialMacros = backend.macros();
    const auto      initialWords  = backend.dictionaryWords();
    const auto      initialKeys   = backend.keymapBindings();
    const auto      original      = [&] {
        return initialValues == backend.values() && initialRules == backend.appRules() && initialMacros == backend.macros() && initialWords == backend.dictionaryWords() &&
            initialKeys == backend.keymapBindings();
    };
    const auto preview = [&](const QString& name) { return backend.previewProfile(name).value(QStringLiteral("valid")).toBool(); };
    if (!check("save full profile", backend.createProfile(first, extras))) {
        return;
    }
    check("clone and rename", backend.cloneProfile(first, copy) && backend.renameProfile(copy, QStringLiteral("Clone")));
    check("avoid overwriting an existing name", !backend.cloneProfile(first, first));
    check("save minimal profile", backend.createProfile(QStringLiteral("Base"), {}));
    QFile catalog(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/fcitx5/lotus/profiles.json"));
    check("read profile catalog", catalog.open(QIODevice::ReadOnly));
    const auto base = QJsonDocument::fromJson(catalog.readAll()).object().value(QStringLiteral("profiles")).toObject().value(QStringLiteral("Base")).toObject();
    check("default opt-in sections absent",
          base.size() == 3 && base.contains(QStringLiteral("config")) && base.contains(QStringLiteral("rules")) && base.contains(QStringLiteral("meta")));
    catalog.close();

    backend.setValue(QStringLiteral("ModernStyle"), !initialValues.value(QStringLiteral("ModernStyle")).toBool());
    backend.addAppRule(QStringLiteral("profile-editor"));
    backend.upsertMacro({}, QStringLiteral("work"), QStringLiteral("Lập trình"));
    backend.addWord(QStringLiteral("lotusprofile"));
    backend.applyKeymapPreset(QStringLiteral("VNI"));
    check("protect existing drafts", !preview(first) && !backend.createProfile(second, extras));
    check("save B", backend.applyAll() && backend.createProfile(second, extras));
    const auto secondValues = backend.values();
    const auto review       = backend.previewProfile(first);
    check("review A", review.value(QStringLiteral("valid")).toBool() && !review.value(QStringLiteral("changes")).toStringList().isEmpty());
    backend.cancelProfile();
    check("cancel before write", !backend.applyProfile() && backend.values() == secondValues);
    check("review A before a new draft", preview(first));
    backend.addAppRule(QStringLiteral("unsaved"));
    check("do not overwrite new draft", !backend.applyProfile() && backend.appRules().size() > initialRules.size());
    backend.cancelAll();
    check("review A before external update", preview(first));
    {
        SettingsBackend other(&i18n);
        other.addAppRule(QStringLiteral("another-editor"));
        check("concurrent settings change", other.applyAll());
    }
    check("reject stale preview", !backend.applyProfile() && !backend.profileRecoveryPending());
    const auto otherWords = backend.dictionaryWords();
    const auto otherKeys  = backend.keymapBindings();
    backend.upsertMacro({}, QStringLiteral("draft"), QStringLiteral("Pending macro"));
    const auto draft = backend.macros();
    check("minimal profile preserves unselected changes",
          preview(QStringLiteral("Base")) && backend.applyProfile() && backend.macros() == draft && backend.dictionaryWords() == otherWords &&
              backend.keymapBindings() == otherKeys);
    backend.cancelAll();
    check("B to A", preview(first) && backend.applyProfile() && original());
    check("A to B", preview(second) && backend.applyProfile() && backend.values() == secondValues);
    check("back to A", preview(first) && backend.applyProfile() && original());

    check("preview B before failure", preview(second));
    failWrite(QStringLiteral("fcitx://config/addon/lotus/lotus-macro"));
    check("rollback partial write", !backend.applyProfile() && original() && !backend.profileRecoveryPending());
    failWrite({});
    check("preview B before controller loss", preview(second));
    failWrite(QStringLiteral("fcitx://config/addon/lotus"));
    check("retain recovery across service failure", !backend.applyProfile() && backend.profileRecoveryPending());
    failWrite({});
    SettingsBackend reopened(&i18n);
    check("recover across restart",
          reopened.profileRecoveryPending() && reopened.previewProfile({}).value(QStringLiteral("valid")).toBool() && reopened.applyProfile() &&
              !reopened.profileRecoveryPending() && reopened.values() == initialValues && reopened.appRules() == initialRules && reopened.macros() == initialMacros &&
              reopened.keymapBindings() == initialKeys && reopened.dictionaryWords() == initialWords);
}
