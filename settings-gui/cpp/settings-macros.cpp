/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file settings-macros.cpp
 * @brief Stage, validate and persist global and application-specific macro records.
 */

#include "settings_backend.h"

#include <algorithm>
#include <utility>

namespace {
    void sortMacros(QVariantList& macros) {
        std::ranges::sort(macros, [](const QVariant& a, const QVariant& b) {
            const QString ka  = a.toMap().value(QStringLiteral("key")).toString();
            const QString kb  = b.toMap().value(QStringLiteral("key")).toString();
            const int     cmp = QString::compare(ka, kb, Qt::CaseInsensitive);
            if (cmp != 0 || ka != kb) {
                return cmp != 0 ? cmp < 0 : ka < kb;
            }
            return a.toMap().value(QStringLiteral("app")).toString() < b.toMap().value(QStringLiteral("app")).toString();
        });
    }
} // namespace

QVariantList SettingsBackend::macros() const {
    return macros_;
}

void SettingsBackend::loadMacros(const QVariantList& items) {
    macros_.clear();
    for (const QVariant& itemVar : items) {
        const QVariantMap item = itemVar.toMap();
        const QString     key  = item.value(QStringLiteral("Key")).toString().trimmed();
        const QString     val  = item.value(QStringLiteral("Value")).toString();
        if (key.isEmpty()) {
            continue;
        }
        macros_.append(QVariantMap{
            {QStringLiteral("key"), key},
            {QStringLiteral("value"), val},
            {QStringLiteral("invalid"), !isValidMacroKey(key)},
            {QStringLiteral("app"), item.value(QStringLiteral("App")).toString()},
            {QStringLiteral("group"), item.value(QStringLiteral("Group")).toString()},
        });
    }
    sortMacros(macros_);
    initialMacros_ = macros_;
}

bool SettingsBackend::isValidMacroKey(const QString& key) {
    if (key.isEmpty()) {
        return false;
    }
    const bool prefixed = key.startsWith(QLatin1Char(';'));
    if (prefixed && key.size() == 1) {
        return false;
    }
    const auto ucs4 = (prefixed ? key.mid(1) : key).toUcs4();
    return std::ranges::all_of(ucs4, [](uint cp) { return QChar::isLetterOrNumber(cp); });
}

void SettingsBackend::upsertMacro(const QString& oldKey, const QString& newKey, const QString& val) {
    upsertScopedMacro(oldKey, {}, newKey, val.trimmed(), {}, {});
}

void SettingsBackend::upsertScopedMacro(const QString& oldKey, const QString& oldApp, const QString& key, const QString& value, const QString& group, const QString& app) {
    const auto name  = key.trimmed();
    const auto scope = app.trimmed();
    if (name.isEmpty() || value.trimmed().isEmpty()) {
        return;
    }
    for (qsizetype i = macros_.size(); i > 0; --i) {
        const auto row      = macros_.at(i - 1).toMap();
        const auto rowKey   = row.value(QStringLiteral("key")).toString();
        const auto rowScope = row.value(QStringLiteral("app")).toString();
        if ((!oldKey.isEmpty() && rowKey == oldKey && rowScope == oldApp) || (rowKey == name && rowScope == scope)) {
            macros_.removeAt(i - 1);
        }
    }
    macros_.append(QVariantMap{
        {QStringLiteral("key"), name},
        {QStringLiteral("value"), value},
        {QStringLiteral("group"), group.trimmed()},
        {QStringLiteral("app"), scope},
        {QStringLiteral("invalid"), !isValidMacroKey(name)},
    });
    sortMacros(macros_);
    recomputeDerivedState();
    emit stateChanged();
}

void SettingsBackend::removeMacro(const QString& key) {
    removeScopedMacro(key, {});
}

void SettingsBackend::removeScopedMacro(const QString& key, const QString& app) {
    for (qsizetype i = 0; i < macros_.size(); ++i) {
        const auto row = macros_.at(i).toMap();
        if (row.value(QStringLiteral("key")).toString() == key && row.value(QStringLiteral("app")).toString() == app) {
            macros_.removeAt(i);
            recomputeDerivedState();
            emit stateChanged();
            return;
        }
    }
}

bool SettingsBackend::applyMacroImport() {
    if (!macroImportReady_ || macroImportBase_ != macros_) {
        cancelMacroImport();
        emit toastRequested(translate("Macros changed. Preview the import again."));
        return false;
    }
    macros_ = std::move(macroImportDraft_);
    cancelMacroImport();
    sortMacros(macros_);
    recomputeDerivedState();
    emit stateChanged();
    return true;
}

bool SettingsBackend::saveMacros(QStringList& savedSections) {
    if (macros_ != initialMacros_) {
        QVariantList payload;
        payload.reserve(macros_.size());
        for (const QVariant& itemVar : std::as_const(macros_)) {
            const QVariantMap m = itemVar.toMap();
            QVariantMap       row{
                      {QStringLiteral("Key"), m.value(QStringLiteral("key")).toString()},
                      {QStringLiteral("Value"), m.value(QStringLiteral("value")).toString()},
            };
            if (metadata_.contains(QStringLiteral("EnableScopedMacros"))) {
                row.insert(QStringLiteral("App"), m.value(QStringLiteral("app")).toString());
                row.insert(QStringLiteral("Group"), m.value(QStringLiteral("group")).toString());
            } else if (!m.value(QStringLiteral("app")).toString().isEmpty() || !m.value(QStringLiteral("group")).toString().isEmpty()) {
                emit toastRequested(translate("This addon cannot save application macros."));
                return false;
            }
            payload.append(row);
        }
        if (!dbusClient_.setSubConfigList(QStringLiteral("lotus-macro"), QStringLiteral("Macro"), payload)) {
            fcitxOffline_ = !dbusClient_.isConnected();
            emit stateChanged();
            emit toastRequested(translate("Failed to save Macros. Saved: %1").arg(savedSections.isEmpty() ? translate("None") : savedSections.join(QStringLiteral(", "))));
            return false;
        }
        savedSections.append(translate("Macros"));
        initialMacros_ = macros_;
    }
    return true;
}
