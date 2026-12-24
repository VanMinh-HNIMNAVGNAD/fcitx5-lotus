// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file profiles.cpp
 * @brief Local settings profiles using v2 snapshots and a durable recovery copy.
 */
#include "settings_backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>

#include <optional>
#include <utility>

namespace {
    QString directory() {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath(QStringLiteral("fcitx5/lotus"));
    }

    QString catalogPath() {
        return directory() + QStringLiteral("/profiles.json");
    }

    QString recoveryPath() {
        return directory() + QStringLiteral("/profile-recovery.json");
    }

    std::optional<QJsonObject> readObject(const QString& path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            return std::nullopt;
        }
        const auto document = QJsonDocument::fromJson(file.readAll());
        if (file.error() != QFileDevice::NoError || !document.isObject()) {
            return std::nullopt;
        }
        return document.object();
    }

    std::optional<QJsonObject> readCatalog() {
        if (!QFileInfo::exists(catalogPath())) {
            return QJsonObject{};
        }
        const auto catalog = readObject(catalogPath());
        if (!catalog || catalog->value(QStringLiteral("version")).toInt() != 1 || !catalog->value(QStringLiteral("profiles")).isObject()) {
            return std::nullopt;
        }
        return catalog->value(QStringLiteral("profiles")).toObject();
    }

    bool writeObject(const QString& path, const QJsonObject& obj) {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
            return false;
        }
        const auto bytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        return file.write(bytes) == bytes.size() && file.commit();
    }

    QJsonObject readTarget(const QString& name) {
        if (name.isEmpty()) {
            return readObject(recoveryPath()).value_or(QJsonObject{});
        }
        return readCatalog().value_or(QJsonObject{}).value(name).toObject();
    }

    QVariantMap profileParts(const QJsonObject& obj) {
        QVariantMap parts{{QStringLiteral("config"), true}, {QStringLiteral("rules"), true}};
        for (const auto* key : {"macros", "dictionary", "keymaps"}) {
            if (obj.contains(QLatin1String(key))) {
                parts.insert(QLatin1String(key), true);
            }
        }
        return parts;
    }

    bool sameSnapshot(QJsonObject a, QJsonObject b) {
        a.remove(QStringLiteral("meta"));
        b.remove(QStringLiteral("meta"));
        return a == b;
    }
} // namespace

QStringList SettingsBackend::profileNames() const { // NOLINT(readability-convert-member-functions-to-static) Q_PROPERTY getter must stay on the instance
    return readCatalog().value_or(QJsonObject{}).keys();
}

bool SettingsBackend::profileRecoveryPending() const { // NOLINT(readability-convert-member-functions-to-static) Q_PROPERTY getter must stay on the instance
    return QFileInfo::exists(recoveryPath());
}

bool SettingsBackend::captureProfile(const QVariantMap& parts, QJsonObject& snapshot) {
    if (!captureBackup(parts, snapshot)) {
        return false;
    }
    // Some controllers omit default values. Make them explicit so switching
    // back can restore a field that was initially absent, without changing v2 import.
    auto config = snapshot.value(QStringLiteral("config")).toObject();
    for (auto it = metadata_.cbegin(); it != metadata_.cend(); ++it) {
        const auto& type = it->type;
        if (!config.contains(it.key()) &&
            (type == QLatin1String("Boolean") || type == QLatin1String("Integer") || type == QLatin1String("Enum") || type == QLatin1String("String") ||
             type == QLatin1String("Key") || type.startsWith(QLatin1String("List|Key")))) {
            config.insert(it.key(), QJsonValue::fromVariant(toWireValue(it.key(), defaultTypedValue(it.key()))));
        }
    }
    snapshot.insert(QStringLiteral("config"), config);
    return validBackupConfig(config.toVariantMap());
}

bool SettingsBackend::saveProfile(const QString& name, const QString& source, bool rename, const QJsonObject& snapshot) {
    const auto id = name.trimmed();
    if (id.isEmpty() || id.contains(QChar(QChar::Null)) || !QDir().mkpath(directory())) {
        emit toastRequested(translate("Enter a profile name and check the configuration folder."));
        return false;
    }
    QLockFile lock(catalogPath() + QStringLiteral(".lock"));
    if (!lock.tryLock()) {
        emit toastRequested(translate("Another profile operation is in progress."));
        return false;
    }
    auto entries = readCatalog();
    if (!entries || (!source.isEmpty() && !entries->value(source).isObject()) || (source.isEmpty() && snapshot.isEmpty())) {
        emit toastRequested(translate("Cannot read the profile catalog."));
        return false;
    }
    if (entries->contains(id)) {
        emit toastRequested(translate("A profile with this name already exists."));
        return false;
    }
    entries->insert(id, source.isEmpty() ? snapshot : entries->value(source).toObject());
    if (rename) {
        entries->remove(source);
    }
    if (!writeObject(catalogPath(), {{QStringLiteral("version"), 1}, {QStringLiteral("profiles"), *entries}})) {
        emit toastRequested(translate("Could not save the profile."));
        return false;
    }
    lock.unlock();
    cancelProfile();
    emit profilesChanged();
    return true;
}

bool SettingsBackend::createProfile(const QString& name, const QVariantMap& optional) {
    QVariantMap parts{{QStringLiteral("config"), true}, {QStringLiteral("rules"), true}};
    for (const auto* key : {"macros", "dictionary", "keymaps"}) {
        if (optional.value(QLatin1String(key)).toBool()) {
            parts.insert(QLatin1String(key), true);
        }
    }
    if (!backupDrafts(parts).isEmpty() || dictSyncPending_ || profileRecoveryPending()) {
        emit toastRequested(translate("Resolve pending changes before saving a profile."));
        return false;
    }
    QJsonObject snapshot;
    return captureProfile(parts, snapshot) && saveProfile(name, {}, false, snapshot);
}

bool SettingsBackend::cloneProfile(const QString& source, const QString& name) {
    return saveProfile(name, source, false, {});
}

bool SettingsBackend::renameProfile(const QString& source, const QString& name) {
    return saveProfile(name, source, true, {});
}

QStringList SettingsBackend::profileDifferences(const QJsonObject& before, const QJsonObject& after) const {
    QStringList changes;
    const auto  oldConfig = before.value(QStringLiteral("config")).toObject();
    const auto  newConfig = after.value(QStringLiteral("config")).toObject();
    for (auto it = newConfig.constBegin(); it != newConfig.constEnd(); ++it) {
        if (oldConfig.value(it.key()) != it.value()) {
            const auto oldValue = normalizeConfigValue(it.key(), oldConfig.value(it.key()).toVariant());
            const auto newValue = normalizeConfigValue(it.key(), it.value().toVariant());
            changes.append(QStringLiteral("%1  ·  %2 → %3").arg(optionTitle(it.key()), formatDisplayValue(it.key(), oldValue), formatDisplayValue(it.key(), newValue)));
        }
    }
    const auto lists = {
        std::pair{"rules", "Application Rules"},
        std::pair{"macros", "Macros"},
        std::pair{"dictionary", "Custom Dictionary"},
        std::pair{"keymaps", "Custom Keymap"},
    };
    for (const auto& [key, label] : lists) {
        const auto oldRows = before.value(QLatin1String(key)).toArray();
        const auto newRows = after.value(QLatin1String(key)).toArray();
        if (oldRows == newRows) {
            continue;
        }
        changes.append(translate("%1 changed (%2 → %3 entries)").arg(translate(label)).arg(oldRows.size()).arg(newRows.size()));
        // Count identical records, including duplicate keys in legacy files.
        // Do not render macro bodies or an entire personal dictionary.
        if (QLatin1String(key) == QLatin1String("dictionary")) {
            continue;
        }
        const auto difference = [&](const QJsonArray& from, const QJsonArray& to, const QString& sign) {
            QHash<QByteArray, qsizetype> remaining;
            for (const auto& row : from) {
                ++remaining[QJsonDocument(row.toObject()).toJson(QJsonDocument::Compact)];
            }
            qsizetype count = 0;
            for (const auto& row : to) {
                const auto fields = row.toObject();
                if (--remaining[QJsonDocument(fields).toJson(QJsonDocument::Compact)] < 0) {
                    if (++count <= 20) {
                        const auto name = (fields.value(QStringLiteral("App")).toString() + QLatin1Char(' ') + fields.value(QStringLiteral("Key")).toString()).trimmed();
                        changes.append(sign + name);
                    }
                }
            }
            if (count > 20) {
                changes.append(sign + translate("%1 more entries").arg(count - 20));
            }
        };
        difference(oldRows, newRows, QStringLiteral("+ "));
        difference(newRows, oldRows, QStringLiteral("− "));
    }
    return changes;
}

QVariantMap SettingsBackend::previewProfile(const QString& name) {
    cancelProfile();
    const auto fail = [](const QString& message) { return QVariantMap{{QStringLiteral("valid"), false}, {QStringLiteral("error"), message}}; };
    if (profileRecoveryPending() && !name.isEmpty()) {
        return fail(translate("Restore the interrupted profile switch first."));
    }
    const auto  target = readTarget(name);
    const auto  parts  = profileParts(target);
    QStringList words;
    QStringList pending;
    if (target.isEmpty() || !validateBackup(target, parts, words, pending)) {
        return fail(translate("Invalid profile."));
    }
    if (!backupDrafts(parts).isEmpty() || (!name.isEmpty() && dictSyncPending_)) {
        return fail(translate("Resolve pending changes before switching profiles."));
    }
    QJsonObject current;
    if (!captureProfile(parts, current)) {
        return fail(translate("Cannot read the current settings."));
    }
    previewProfileName_   = name;
    previewProfileBefore_ = current;
    previewProfileTarget_ = target;
    return {{QStringLiteral("valid"), true}, {QStringLiteral("changes"), profileDifferences(current, target)}};
}

void SettingsBackend::cancelProfile() {
    previewProfileName_.clear();
    previewProfileBefore_ = {};
    previewProfileTarget_ = {};
}

bool SettingsBackend::applyProfile() {
    if (previewProfileTarget_.isEmpty()) {
        return false;
    }
    const auto name   = previewProfileName_;
    const auto before = previewProfileBefore_;
    const auto target = previewProfileTarget_;
    const auto parts  = profileParts(target);
    cancelProfile();

    QLockFile lock(catalogPath() + QStringLiteral(".lock"));
    if (!lock.tryLock()) {
        emit toastRequested(translate("Another profile operation is in progress."));
        return false;
    }
    QJsonObject current;
    const bool  recovery = name.isEmpty();
    if (readTarget(name) != target || recovery != profileRecoveryPending() || !backupDrafts(parts).isEmpty() || (!recovery && dictSyncPending_) ||
        !captureProfile(parts, current) || !sameSnapshot(current, before)) {
        emit toastRequested(translate("Settings changed. Preview the profile again."));
        return false;
    }
    if (!recovery && !writeObject(recoveryPath(), before)) {
        emit toastRequested(translate("Cannot save a recovery copy. No changes were made."));
        return false;
    }

    // Keep the checkpoint on disk through crashes and service loss. Only drop
    // it once the live values can be read back and match a complete snapshot.
    const auto matches = [&](const QJsonObject& expected) {
        QJsonObject actual;
        return !dictSyncPending_ && captureProfile(parts, actual) && sameSnapshot(expected, actual);
    };
    // A profile from a previous version may lack newly introduced options.
    // Import overlays the saved fields on top of the live configuration.
    auto       expected = target;
    auto       config   = current.value(QStringLiteral("config")).toObject();
    const auto saved    = target.value(QStringLiteral("config")).toObject();
    for (auto it = saved.constBegin(); it != saved.constEnd(); ++it) {
        config.insert(it.key(), it.value());
    }
    expected.insert(QStringLiteral("config"), config);
    const bool applied  = restoreBackup(target, parts, false) && matches(expected);
    bool       restored = false;
    if (!applied && !recovery) {
        if (!matches(before)) {
            restoreBackup(before, parts, false);
        }
        restored = matches(before);
    }
    const bool finished = (applied || restored) && QFile::remove(recoveryPath());
    lock.unlock();
    emit profilesChanged();
    if (!finished) {
        emit toastRequested(translate("The recovery copy was kept. Retry recovery when Lotus is available."));
    } else if (restored) {
        emit toastRequested(translate("Profile switch failed. Previous settings restored."));
    } else {
        emit toastRequested(translate("Profile applied."));
    }
    return applied && finished;
}
