/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file settings-backup.cpp
 * @brief Validate v2 snapshots and restore selected sections without discarding unrelated drafts.
 */

#include "settings-backup.h"

#include "i18n_bridge.h"
#include "settings-dictionary.h"
#include "settings_backend.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace lotus::settings {
    QString resolveLocalFilePath(const QString& fileUrlOrPath) {
        if (fileUrlOrPath.isEmpty()) {
            return {};
        }
        const QUrl url(fileUrlOrPath);
        if (url.isLocalFile()) {
            return url.toLocalFile();
        }
        return fileUrlOrPath;
    }

    bool writeRawTextAtomic(const QString& path, const QByteArray& utf8Content) {
        const QFileInfo fi(path);
        QDir().mkpath(fi.absolutePath());
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            return false;
        }
        if (file.write(utf8Content) != utf8Content.size()) {
            file.cancelWriting();
            return false;
        }
        return file.commit();
    }
} // namespace lotus::settings

using lotus::settings::BackupList;
using lotus::settings::globalDictPath;
using lotus::settings::kBackupLists;
using lotus::settings::kMaxDelayMs;
using lotus::settings::localDictPath;
using lotus::settings::readDictFile;
using lotus::settings::resolveLocalFilePath;
using lotus::settings::writeRawTextAtomic;

namespace {
    bool supportedBackup(const QJsonObject& obj) {
        if (!obj.contains(QStringLiteral("meta"))) {
            return obj.size() == 1 && obj.contains(QStringLiteral("dictionary"));
        }
        const auto meta = obj.value(QStringLiteral("meta")).toObject();
        return meta.value(QStringLiteral("version")).toInt() == 2 &&
            (!meta.contains(QStringLiteral("app")) || meta.value(QStringLiteral("app")).toString() == QLatin1String("fcitx5-lotus"));
    }

    bool decodeDictionary(const QJsonValue& value, QStringList& words) {
        if (!value.isArray() && !value.isString()) {
            return false;
        }
        const auto lines = value.isString() ? QJsonArray::fromStringList(value.toString().split(QLatin1Char('\n'))) : value.toArray();
        for (const auto& line : lines) {
            if (!line.isString()) {
                return false;
            }
            const auto word = line.toString().trimmed();
            if (word.isEmpty() || word.startsWith(QLatin1Char('#'))) {
                continue;
            }
            if (!SettingsBackend::isValidWord(word)) {
                return false;
            }
            words.append(word);
        }
        return true;
    }

    bool validList(const BackupList& section, const QJsonValue& value) {
        if (!value.isArray()) {
            return false;
        }
        const auto id   = QLatin1String(section.id);
        const auto rows = value.toArray();
        for (const auto& row : rows) {
            const auto fields = row.toObject();
            if (id == QLatin1String("rules")) {
                if (fields.value(QStringLiteral("App")).toString().trimmed().isEmpty() || !fields.contains(QStringLiteral("Mode"))) {
                    return false;
                }
                for (auto key : {"Mode", "CommitInterval", "BackspaceInterval", "PostDelay"}) {
                    const auto field = fields.value(QLatin1String(key));
                    if (field.isUndefined()) {
                        continue;
                    }
                    bool      ok     = false;
                    const int number = field.toVariant().toString().toInt(&ok);
                    if (!ok || number < 0 || number > (QLatin1String(key) == QLatin1String("Mode") ? 7 : kMaxDelayMs)) {
                        return false;
                    }
                }
            } else {
                if (id == QLatin1String("macros")) {
                    for (auto name : {"App", "Group"}) {
                        const auto field = fields.value(QLatin1String(name));
                        if (!field.isUndefined() && (!field.isString() || field.toString().trimmed() != field.toString())) {
                            return false;
                        }
                    }
                }
                const QString key = fields.value(QStringLiteral("Key")).toString();
                if (key.trimmed().isEmpty() || !fields.value(QStringLiteral("Value")).isString() || (id == QLatin1String("macros") && !SettingsBackend::isValidMacroKey(key))) {
                    return false;
                }
            }
        }
        return true;
    }
} // namespace

bool SettingsBackend::exportBackup(const QString& fileUrl, const QVariantMap& components) {
    const QString path = resolveLocalFilePath(fileUrl);
    if (path.isEmpty()) {
        return false;
    }

    QJsonObject root;
    if (!captureBackup(components, root)) {
        return false;
    }
    const QByteArray jsonBytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (!writeRawTextAtomic(path, jsonBytes)) {
        emit toastRequested(translate("Failed to export backup."));
        return false;
    }

    emit toastRequested(translate("Backup exported"));
    return true;
}

bool SettingsBackend::captureBackup(const QVariantMap& components, QJsonObject& root) {
    const bool wantConfig = components.value(QStringLiteral("config"), false).toBool();
    const bool wantRules  = components.value(QStringLiteral("rules"), false).toBool();
    const bool wantMacros = components.value(QStringLiteral("macros"), false).toBool();
    const bool wantKeys   = components.value(QStringLiteral("keymaps"), false).toBool();
    const bool wantDict   = components.value(QStringLiteral("dictionary"), false).toBool();

    if (!wantConfig && !wantRules && !wantMacros && !wantKeys && !wantDict) {
        emit toastRequested(translate("Select at least one component to export"));
        return false;
    }

    const QString lPath = localDictPath();
    if (wantDict && !QFileInfo::exists(lPath) && !QFileInfo::exists(globalDictPath())) {
        emit toastRequested(translate("No custom dictionary file to export."));
        return false;
    }

    QJsonArray included;

    if (wantConfig) {
        const LotusDBusClient::ConfigData cfg = dbusClient_.getConfig();
        if (!cfg.ok || !validBackupConfig(cfg.values)) {
            fcitxOffline_ = !dbusClient_.isConnected();
            emit stateChanged();
            emit toastRequested(translate("Cannot read %1 (%2)").arg(translate("General & Typing"), cfg.ok ? translate("Invalid backup file") : cfg.error));
            return false;
        }
        root.insert(QStringLiteral("config"), QJsonObject::fromVariantMap(cfg.values));
        included.append(QStringLiteral("config"));
    }
    for (const auto& section : kBackupLists) {
        const auto id = QLatin1String(section.id);
        if (!components.value(id).toBool()) {
            continue;
        }
        const auto result = dbusClient_.getSubConfigList(QLatin1String(section.path), QLatin1String(section.root));
        const auto rows   = QJsonArray::fromVariantList(result.items);
        if (!result.ok || !validList(section, rows)) {
            fcitxOffline_ = !dbusClient_.isConnected();
            emit stateChanged();
            emit toastRequested(translate("Cannot read %1 (%2)").arg(translate(section.title), result.ok ? translate("Invalid backup file") : result.error));
            return false;
        }
        root.insert(id, rows);
        included.append(QString(id));
    }
    if (wantDict) {
        QStringList words;
        if (!readDictFile(QFileInfo::exists(lPath) ? lPath : globalDictPath(), words) || !std::ranges::all_of(words, isValidWord)) {
            emit toastRequested(translate("Export failed: cannot read custom dictionary."));
            return false;
        }
        QJsonArray arr;
        for (const QString& w : std::as_const(words)) {
            arr.append(w);
        }
        root.insert(QStringLiteral("dictionary"), arr);
        included.append(QStringLiteral("dictionary"));
    }

    QJsonObject meta;
    meta.insert(QStringLiteral("version"), 2);
    meta.insert(QStringLiteral("timestamp"), QDateTime::currentDateTime().toString(Qt::ISODate));
    meta.insert(QStringLiteral("app"), QStringLiteral("fcitx5-lotus"));
    meta.insert(QStringLiteral("components"), included);
    root.insert(QStringLiteral("meta"), meta);

    return true;
}

QVariantMap SettingsBackend::inspectBackup(const QString& fileUrl) const {
    QVariantMap result{
        {QStringLiteral("valid"), false},         {QStringLiteral("error"), QString()},           {QStringLiteral("version"), 0},
        {QStringLiteral("timestamp"), QString()}, {QStringLiteral("components"), QVariantList()}, {QStringLiteral("hasConfig"), false},
        {QStringLiteral("hasRules"), false},      {QStringLiteral("hasMacros"), false},           {QStringLiteral("hasKeymaps"), false},
        {QStringLiteral("hasDictionary"), false},
    };

    const QString path = resolveLocalFilePath(fileUrl);
    if (path.isEmpty()) {
        result.insert(QStringLiteral("error"), translate("Invalid backup file"));
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.insert(QStringLiteral("error"), translate("Failed to read backup: %1").arg(file.errorString()));
        return result;
    }

    QJsonParseError     parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        result.insert(QStringLiteral("error"), translate("Invalid backup file"));
        return result;
    }

    const QJsonObject obj = doc.object();
    if (!supportedBackup(obj)) {
        result.insert(QStringLiteral("error"), translate("Invalid backup file"));
        return result;
    }
    const QJsonObject meta = obj.value(QStringLiteral("meta")).toObject();
    result.insert(QStringLiteral("version"), meta.value(QStringLiteral("version")).toInt(0));
    result.insert(QStringLiteral("timestamp"), meta.value(QStringLiteral("timestamp")).toString());

    // Reject malformed top-level sections before the UI filters the selection.
    for (const auto& section : kBackupLists) {
        const auto rows = obj.value(QLatin1String(section.id));
        if (!rows.isUndefined() && !rows.isArray()) {
            result.insert(QStringLiteral("error"), translate("Invalid backup file"));
            return result;
        }
    }
    const auto dict = obj.value(QStringLiteral("dictionary"));
    if ((!dict.isUndefined() && !dict.isString() && !dict.isArray()) || (obj.contains(QStringLiteral("config")) && !obj.value(QStringLiteral("config")).isObject())) {
        result.insert(QStringLiteral("error"), translate("Invalid backup file"));
        return result;
    }
    const bool   hasConfig = obj.value(QStringLiteral("config")).isObject();
    const bool   hasRules  = obj.value(QStringLiteral("rules")).isArray();
    const bool   hasMacros = obj.value(QStringLiteral("macros")).isArray();
    const bool   hasKeys   = obj.value(QStringLiteral("keymaps")).isArray();
    const bool   hasDict   = obj.value(QStringLiteral("dictionary")).isArray() || obj.value(QStringLiteral("dictionary")).isString();

    QVariantList found;
    if (hasConfig)
        found.append(QStringLiteral("config"));
    if (hasRules)
        found.append(QStringLiteral("rules"));
    if (hasMacros)
        found.append(QStringLiteral("macros"));
    if (hasKeys)
        found.append(QStringLiteral("keymaps"));
    if (hasDict)
        found.append(QStringLiteral("dictionary"));

    result.insert(QStringLiteral("hasConfig"), hasConfig);
    result.insert(QStringLiteral("hasRules"), hasRules);
    result.insert(QStringLiteral("hasMacros"), hasMacros);
    result.insert(QStringLiteral("hasKeymaps"), hasKeys);
    result.insert(QStringLiteral("hasDictionary"), hasDict);
    result.insert(QStringLiteral("components"), found);
    result.insert(QStringLiteral("valid"), !found.isEmpty());
    if (found.isEmpty()) {
        result.insert(QStringLiteral("error"), translate("No matching components found in backup"));
    }
    return result;
}

QStringList SettingsBackend::backupDrafts(const QVariantMap& components) const {
    QStringList drafts;
    if (components.value(QStringLiteral("config")).toBool() && values_ != initialValues_) {
        drafts.append(translate("General & Typing"));
    }
    if (components.value(QStringLiteral("rules")).toBool() && appRules_ != initialAppRules_) {
        drafts.append(translate("Application Rules"));
    }
    if (components.value(QStringLiteral("macros")).toBool() && macros_ != initialMacros_) {
        drafts.append(translate("Macros"));
    }
    if (components.value(QStringLiteral("keymaps")).toBool() && keymapBindings_ != initialKeymapBindings_) {
        drafts.append(translate("Custom Keymap"));
    }
    if (components.value(QStringLiteral("dictionary")).toBool() && dictDirtyInitial_) {
        drafts.append(translate("Custom Dictionary"));
    }
    return drafts;
}

bool SettingsBackend::validBackupConfig(const QVariantMap& config) const {
    for (auto it = config.cbegin(); it != config.cend(); ++it) {
        const auto  type  = metadata_.value(it.key()).type;
        const auto& value = it.value();
        if (type.startsWith(QLatin1String("List|Key")) || type == QLatin1String("Key")) {
            if (value.metaType() == QMetaType::fromType<QString>()) {
                continue;
            }
            if (value.metaType() == QMetaType::fromType<QVariantList>()) {
                if (!std::ranges::all_of(value.toList(), [](const QVariant& key) { return key.metaType() == QMetaType::fromType<QString>(); })) {
                    return false;
                }
                continue;
            }
            if (value.metaType() != QMetaType::fromType<QVariantMap>()) {
                return false;
            }
            const auto keys = value.toMap();
            for (qsizetype i = 0; i < keys.size(); ++i) {
                if (keys.value(QString::number(i)).metaType() != QMetaType::fromType<QString>()) {
                    return false;
                }
            }
        } else if (type == QLatin1String("Boolean")) {
            const auto text = value.toString().toLower();
            if (text != QLatin1String("true") && text != QLatin1String("false")) {
                return false;
            }
        } else if (type == QLatin1String("Integer")) {
            bool      ok = false;
            const int n  = value.toString().toInt(&ok);
            if (!ok || n < 0 || n > kMaxDelayMs) {
                return false;
            }
        } else if (value.metaType() != QMetaType::fromType<QString>()) {
            return false;
        } else if (type == QLatin1String("Enum")) {
            const auto choices = getEnumOptions(it.key());
            if (!choices.isEmpty() && std::ranges::none_of(choices, [&](const QVariant& item) { return item.toMap().value(QStringLiteral("value")) == value; })) {
                return false;
            }
        }
    }
    return true;
}

bool SettingsBackend::importBackup(const QString& fileUrl, const QVariantMap& components) {
    const QString path = resolveLocalFilePath(fileUrl);
    if (path.isEmpty()) {
        emit toastRequested(translate("Invalid backup file"));
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit toastRequested(translate("Failed to read backup: %1").arg(file.errorString()));
        return false;
    }

    QJsonParseError     parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        emit toastRequested(translate("Invalid backup file"));
        return false;
    }

    return restoreBackup(doc.object(), components);
}

bool SettingsBackend::validateBackup(const QJsonObject& obj, const QVariantMap& components, QStringList& words, QStringList& pending) {
    const bool        wantConfig = components.value(QStringLiteral("config")).toBool();
    const bool        wantDict   = components.value(QStringLiteral("dictionary")).toBool();
    const auto        config     = obj.value(QStringLiteral("config"));
    if (!supportedBackup(obj) || (wantConfig && (!config.isObject() || !validBackupConfig(config.toObject().toVariantMap()))) ||
        (wantDict && !decodeDictionary(obj.value(QStringLiteral("dictionary")), words))) {
        emit toastRequested(translate("Invalid backup file"));
        return false;
    }

    // Validate every selected section before the first disk or D-Bus write.
    if (wantDict) {
        pending.append(translate("Custom Dictionary"));
    }
    if (wantConfig) {
        pending.append(translate("General & Typing"));
    }
    for (const auto& section : kBackupLists) {
        const auto id = QLatin1String(section.id);
        if (components.value(id).toBool()) {
            if (id == QLatin1String("macros") && !metadata_.contains(QStringLiteral("EnableScopedMacros"))) {
                for (const auto& row : obj.value(id).toArray()) {
                    const auto fields = row.toObject();
                    if (!fields.value(QStringLiteral("App")).toString().isEmpty() || !fields.value(QStringLiteral("Group")).toString().isEmpty()) {
                        emit toastRequested(translate("This addon cannot save application macros."));
                        return false;
                    }
                }
            }
            if (!validList(section, obj.value(id))) {
                emit toastRequested(translate("Invalid backup file") + QStringLiteral(" - ") + translate(section.title));
                return false;
            }
            pending.append(translate(section.title));
        }
    }
    if (pending.isEmpty()) {
        emit toastRequested(translate("No matching components found in backup"));
        return false;
    }

    return true;
}

bool SettingsBackend::restoreBackup(const QJsonObject& obj, const QVariantMap& components, bool report) {
    QStringList words;
    QStringList pending;
    if (!validateBackup(obj, components, words, pending)) {
        return false;
    }
    const bool wantConfig = components.value(QStringLiteral("config")).toBool();
    const bool wantDict   = components.value(QStringLiteral("dictionary")).toBool();
    const auto config     = obj.value(QStringLiteral("config"));

    QStringList saved;
    auto        finish = [&](bool ok) {
        rebuildModeList();
        recomputeDerivedState();
        emit stateChanged();
        if (!report) {
            return ok;
        }
        if (ok) {
            emit toastRequested(translate("Backup restored"));
        } else {
            const auto failed  = pending.takeFirst();
            auto       message = translate("Saved: %1. Failed: %2. Not attempted: %3.")
                               .arg(saved.isEmpty() ? translate("None") : saved.join(QStringLiteral(", ")), failed,
                                    pending.isEmpty() ? translate("None") : pending.join(QStringLiteral(", ")));
            if (dictSyncPending_ && wantDict) {
                message += QLatin1Char(' ') + translate("Dictionary saved. Apply again to reload it in Fcitx5.");
            }
            emit toastRequested(message);
        }
        return ok;
    };

    if (wantDict || wantConfig) {
        auto current = dbusClient_.getConfig();
        // A standalone dictionary can still be restored offline.
        if (!current.ok && (wantConfig || pending.size() > 1)) {
            fcitxOffline_ = true;
            return finish(false);
        }
        if (wantDict && !saveDictionary(words)) {
            return finish(false);
        }
        if (wantConfig) {
            current.values.insert(config.toObject().toVariantMap());
        }
        if (!current.ok || !syncConfig(current.values)) {
            if (wantDict && wantConfig) {
                saved.append(pending.takeFirst());
            }
            fcitxOffline_ = !dbusClient_.isConnected();
            return finish(false);
        }
        if (wantDict) {
            saved.append(pending.takeFirst());
        }
        if (wantConfig) {
            const bool previousLanguage = interfaceLanguageIsVietnamese(values_);
            populateValuesFromConfig(current.values);
            if (previousLanguage != interfaceLanguageIsVietnamese(values_)) {
                emit interfaceLanguageChanged(interfaceLanguageIsVietnamese(values_));
            }
            saved.append(pending.takeFirst());
        }
    }
    for (const auto& section : kBackupLists) {
        const auto id = QLatin1String(section.id);
        if (!components.value(id).toBool()) {
            continue;
        }
        const auto items = obj.value(id).toArray().toVariantList();
        if (!dbusClient_.setSubConfigList(QLatin1String(section.path), QLatin1String(section.root), items)) {
            fcitxOffline_ = !dbusClient_.isConnected();
            return finish(false);
        }
        if (id == QLatin1String("rules")) {
            loadAppRules(items);
        } else if (id == QLatin1String("macros")) {
            loadMacros(items);
        } else {
            loadKeymaps(items);
        }
        saved.append(pending.takeFirst());
    }
    return finish(true);
}
