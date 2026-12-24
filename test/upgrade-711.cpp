// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file upgrade-711.cpp
 * @brief Round-trip a synthetic c01bc56 v2 backup on the private Settings bus.
 */

#include "settings_backend.h"
#include "test-utils.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

namespace {
    QJsonObject readBackup(const QString& path) {
        QFile file(path);
        if (!check("read upgrade copy", file.open(QIODevice::ReadOnly))) {
            return {};
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }

    void compareUpgrade(SettingsBackend& backend, const QJsonObject& expected, const QString& path, const QVariantMap& parts) {
        if (!check("export upgraded settings", backend.exportBackup(QUrl::fromLocalFile(path).toString(), parts))) {
            return;
        }
        const auto actual = readBackup(path);
        for (const auto* part : {"dictionary", "rules", "macros", "keymaps"}) {
            const auto key = QLatin1String(part);
            check(part, expected.value(key).isArray() && expected.value(key) == actual.value(key));
        }
        const auto config = expected.value(QStringLiteral("config")).toObject();
        for (auto it = config.begin(); it != config.end(); ++it) {
            check("preserved config", backend.values().value(it.key()).toString().toLower() == it.value().toString().toLower());
        }
        const auto output = backend.previewTyping(QStringLiteral("tieengs vieetj 123 btw "), QStringLiteral("Telex"));
        check("preserved text", output.value(QStringLiteral("committed")).toString() == QStringLiteral("tiếng việt Lotus Việt dòng một, \"hai\"\ndòng ba "));
        check("dictionary applied", backend.previewTyping(QStringLiteral("ddcu"), QStringLiteral("Telex")).value(QStringLiteral("preedit")) == QStringLiteral("đcu"));
    }
} // namespace

/** @brief Exercise save, reopen and restore on disposable configuration only. */
void testUpgrade711(I18nBridge& i18n, const QString& dir) {
    const auto copy = dir + QStringLiteral("/original.json");
    if (!check("copy 7.1.1 fixture", QFile::copy(QStringLiteral(LOTUS_UPGRADE_FIXTURE), copy))) {
        return;
    }
    const auto  expected = readBackup(copy);
    QVariantMap parts;
    for (const auto& id : expected.value(QStringLiteral("meta")).toObject().value(QStringLiteral("components")).toArray()) {
        parts.insert(id.toString(), true);
    }
    const auto original = QUrl::fromLocalFile(copy).toString();
    const auto saved    = dir + QStringLiteral("/saved.json");
    {
        SettingsBackend first(&i18n);
        if (!check("load 7.1.1 copy", parts.size() == 5 && first.importBackup(original, parts))) {
            return;
        }
    }
    {
        SettingsBackend reopened(&i18n);
        reopened.setValue(QStringLiteral("ModernStyle"), true);
        check("save temporary change", reopened.applyAll());
        reopened.setValue(QStringLiteral("ModernStyle"), false);
        check("save original settings", reopened.applyAll());
        compareUpgrade(reopened, expected, saved, parts);
        reopened.removeMacro(QStringLiteral("123"));
        reopened.removeAppRule(QStringLiteral("lotus-test-editor"));
        reopened.removeKeymap(QStringLiteral("e"));
        reopened.removeWord(QStringLiteral("đcu"));
        reopened.setValue(QStringLiteral("EnableMacro"), false);
        check("modify all groups", reopened.applyAll());
        check("restore saved copy", reopened.importBackup(QUrl::fromLocalFile(saved).toString(), parts));
    }
    SettingsBackend restored(&i18n);
    compareUpgrade(restored, expected, dir + QStringLiteral("/restored.json"), parts);
    check("original unchanged", readBackup(copy) == expected);
}
