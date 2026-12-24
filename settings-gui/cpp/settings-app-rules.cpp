/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file settings-app-rules.cpp
 * @brief Discover desktop applications and manage staged per-application typing and delay rules.
 */

#include "settings_backend.h"

#include "lotus-mode.h"
#include "settings-backup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QTextStream>

#include <algorithm>
#include <utility>

using lotus::settings::kMaxDelayMs;

namespace {
    int normalizeAppMode(int mode) {
        return fcitx::modeToInt(fcitx::intToMode(mode));
    }

    void sortAppRules(QVariantList& rules) {
        std::ranges::sort(rules, [](const QVariant& a, const QVariant& b) {
            return a.toMap().value(QStringLiteral("app")).toString().toLower() < b.toMap().value(QStringLiteral("app")).toString().toLower();
        });
    }
} // namespace

QVariantList SettingsBackend::appRules() const {
    return appRules_;
}

QVariantList SettingsBackend::getAppModeOptions() const {
    QVariantList out;
    const auto   metaIt = metadata_.constFind(QStringLiteral("Mode"));
    if (metaIt == metadata_.cend()) {
        return out;
    }
    const QVariantMap enumMap  = metaIt->extra.value(QStringLiteral("Enum")).toMap();
    const QVariantMap enumI18n = metaIt->extra.value(QStringLiteral("EnumI18n")).toMap();
    QStringList       idxKeys  = enumMap.keys();
    std::ranges::sort(idxKeys, [](const QString& a, const QString& b) { return a.toInt() < b.toInt(); });
    for (const QString& idxKey : std::as_const(idxKeys)) {
        const auto mode = static_cast<fcitx::LotusMode>(idxKey.toInt());
        out.append(QVariantMap{
            {QStringLiteral("value"), fcitx::modeToInt(mode)},
            {QStringLiteral("label"), enumI18n.value(idxKey, enumMap.value(idxKey)).toString()},
        });
    }
    return out;
}

void SettingsBackend::loadAppRules(const QVariantList& items) {
    appRules_.clear();
    for (const QVariant& itemVar : items) {
        const QVariantMap item = itemVar.toMap();
        const QString     app  = item.value(QStringLiteral("App")).toString().trimmed();
        if (app.isEmpty()) {
            continue;
        }
        const int mode      = normalizeAppMode(asInt(item.value(QStringLiteral("Mode")), fcitx::modeToInt(fcitx::LotusMode::Smooth)));
        const int commit    = std::clamp(asInt(item.value(QStringLiteral("CommitInterval")), 0), 0, kMaxDelayMs);
        const int backspace = std::clamp(asInt(item.value(QStringLiteral("BackspaceInterval")), 0), 0, kMaxDelayMs);
        const int post      = std::clamp(asInt(item.value(QStringLiteral("PostDelay")), 0), 0, kMaxDelayMs);

        appRules_.append(QVariantMap{
            {QStringLiteral("app"), app},
            {QStringLiteral("displayName"), resolveAppDisplayName(app)},
            {QStringLiteral("iconName"), resolveAppIconName(app)},
            {QStringLiteral("mode"), mode},
            {QStringLiteral("commit"), commit},
            {QStringLiteral("backspace"), backspace},
            {QStringLiteral("post"), post},
        });
    }
    sortAppRules(appRules_);
    initialAppRules_ = appRules_;
}

void SettingsBackend::scanDesktopEntries() {
    desktopIconCache_.clear();
    desktopApps_.clear();

    QStringList searchPaths = {
        QDir::home().filePath(QStringLiteral(".local/share/applications")),
        QDir::home().filePath(QStringLiteral(".local/share/flatpak/exports/share/applications")),
        QStringLiteral("/usr/share/applications"),
        QStringLiteral("/var/lib/flatpak/exports/share/applications"),
        QStringLiteral("/var/lib/snapd/desktop/applications"),
    };
    const QStringList xdgDirs = qEnvironmentVariable("XDG_DATA_DIRS").split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString& dir : xdgDirs) {
        const QString appPath = QDir(dir).filePath(QStringLiteral("applications"));
        if (!searchPaths.contains(appPath)) {
            searchPaths.append(appPath);
        }
    }

    struct ParsedEntry {
        QStringList keys;
        QString     name;
        QString     icon;
    };
    QList<ParsedEntry> visibleEntries;
    QList<ParsedEntry> hiddenEntries;

    for (const QString& folder : std::as_const(searchPaths)) {
        const QDir dir(folder);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList({QStringLiteral("*.desktop")}, QDir::Files, QDir::Name);
        for (const QString& filename : files) {
            QFile file(dir.filePath(filename));
            if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            const QString desktopId = filename.chopped(8);
            QString       name      = desktopId;
            QString       icon;
            QString       wmClass;
            QString       execLine;
            bool          isHidden = false;
            bool          inEntry  = false;

            QTextStream   in(&file);
            while (!in.atEnd()) {
                const QString line = in.readLine().trimmed();
                if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
                    continue;
                }
                if (line.startsWith(QLatin1Char('['))) {
                    if (line == QLatin1String("[Desktop Entry]")) {
                        inEntry = true;
                        continue;
                    }
                    if (inEntry) {
                        break;
                    }
                    continue;
                }
                if (!inEntry) {
                    continue;
                }
                if (line.startsWith(QLatin1String("Icon="))) {
                    icon = line.mid(5).trimmed();
                } else if (line.startsWith(QLatin1String("Name="))) {
                    name = line.mid(5).trimmed();
                } else if (line.startsWith(QLatin1String("StartupWMClass="))) {
                    wmClass = line.mid(15).trimmed().toLower();
                } else if (line.startsWith(QLatin1String("Exec="))) {
                    execLine = line.mid(5).trimmed();
                } else if (line.compare(QLatin1String("NoDisplay=true"), Qt::CaseInsensitive) == 0 || line.compare(QLatin1String("Hidden=true"), Qt::CaseInsensitive) == 0) {
                    isHidden = true;
                }
            }

            QStringList keys = {desktopId.toLower()};
            if (desktopId.contains(QLatin1Char('.'))) {
                keys.append(desktopId.section(QLatin1Char('.'), -1).toLower());
            }
            if (!name.isEmpty()) {
                keys.append(name.toLower());
            }
            if (!wmClass.isEmpty()) {
                keys.append(wmClass);
            }
            if (!execLine.isEmpty()) {
                QString binPath;
                if (execLine.startsWith(QLatin1Char('"'))) {
                    binPath = execLine.mid(1).section(QLatin1Char('"'), 0, 0);
                } else {
                    binPath = execLine.section(QLatin1Char(' '), 0, 0);
                }
                const QString binName = QFileInfo(binPath).fileName().toLower();
                if (!binName.isEmpty()) {
                    keys.append(binName);
                }
                if (binName == QLatin1String("flatpak") && execLine.contains(QLatin1String(" --command="))) {
                    const QString cmdPart = execLine.section(QLatin1String("--command="), 1).section(QLatin1Char(' '), 0, 0).trimmed().toLower();
                    if (!cmdPart.isEmpty()) {
                        keys.append(cmdPart);
                    }
                }
            }

            ParsedEntry entry{.keys = keys, .name = name, .icon = icon};
            if (isHidden) {
                hiddenEntries.append(entry);
            } else {
                visibleEntries.append(entry);
            }
        }
    }

    auto indexEntries = [this](const QList<ParsedEntry>& entries) {
        for (const ParsedEntry& entry : entries) {
            for (const QString& k : entry.keys) {
                if (!entry.icon.isEmpty() && !desktopIconCache_.contains(k)) {
                    desktopIconCache_.insert(k, entry.icon);
                }
                if (!desktopApps_.contains(k)) {
                    desktopApps_.insert(k, DesktopAppEntry{.name = entry.name, .icon = entry.icon});
                }
            }
        }
    };
    indexEntries(visibleEntries);
    indexEntries(hiddenEntries);

    static const QHash<QString, QString> kFallbackIcons = {
        {QStringLiteral("discord"), QStringLiteral("discord")},
        {QStringLiteral("upnote"), QStringLiteral("upnote")},
        {QStringLiteral("antigravity"), QStringLiteral("preferences-desktop-accessibility")},
    };
    for (auto it = kFallbackIcons.cbegin(); it != kFallbackIcons.cend(); ++it) {
        if (!desktopIconCache_.contains(it.key())) {
            desktopIconCache_.insert(it.key(), it.value());
        }
    }
}

QString SettingsBackend::resolveAppDisplayName(const QString& appId) const {
    const QString lower = appId.toLower();
    if (desktopApps_.contains(lower)) {
        return desktopApps_.value(lower).name;
    }
    const QString base = QFileInfo(appId).fileName().toLower();
    if (desktopApps_.contains(base)) {
        return desktopApps_.value(base).name;
    }
    if (base.contains(QLatin1Char('.'))) {
        const QString shortName = base.section(QLatin1Char('.'), -1);
        if (desktopApps_.contains(shortName)) {
            return desktopApps_.value(shortName).name;
        }
    }
    return appId;
}

QString SettingsBackend::resolveAppIconName(const QString& appId) const {
    const QString lower    = appId.toLower();
    QString       iconName = desktopIconCache_.value(lower);
    if (iconName.isEmpty()) {
        const QString base = QFileInfo(appId).fileName().toLower();
        iconName           = desktopIconCache_.value(base);
        if (iconName.isEmpty() && base.contains(QLatin1Char('.'))) {
            iconName = desktopIconCache_.value(base.section(QLatin1Char('.'), -1));
        }
    }
    if (iconName.isEmpty()) {
        iconName = lower;
    }
    if (iconName == QLatin1String("application-x-executable")) {
        return {};
    }
    if (QFileInfo::exists(iconName) || QIcon::hasThemeIcon(iconName)) {
        return iconName;
    }
    return {};
}

void SettingsBackend::addAppRule(const QString& appId) {
    const QString cleaned = appId.trimmed();
    if (cleaned.isEmpty()) {
        return;
    }
    for (const QVariant& itemVar : std::as_const(appRules_)) {
        if (itemVar.toMap().value(QStringLiteral("app")).toString() == cleaned) {
            return;
        }
    }
    appRules_.append(QVariantMap{
        {QStringLiteral("app"), cleaned},
        {QStringLiteral("displayName"), resolveAppDisplayName(cleaned)},
        {QStringLiteral("iconName"), resolveAppIconName(cleaned)},
        {QStringLiteral("mode"), fcitx::modeToInt(fcitx::LotusMode::Smooth)},
        {QStringLiteral("commit"), 0},
        {QStringLiteral("backspace"), 0},
        {QStringLiteral("post"), 0},
    });
    sortAppRules(appRules_);
    recomputeDerivedState();
    emit stateChanged();
}

void SettingsBackend::updateAppRule(const QString& appId, int mode, int commit, int backspace, int post) {
    const int normMode      = normalizeAppMode(mode);
    const int normCommit    = std::clamp(commit, 0, kMaxDelayMs);
    const int normBackspace = std::clamp(backspace, 0, kMaxDelayMs);
    const int normPost      = std::clamp(post, 0, kMaxDelayMs);

    for (auto& appRule : appRules_) {
        QVariantMap rule = appRule.toMap();
        if (rule.value(QStringLiteral("app")).toString() == appId) {
            rule.insert(QStringLiteral("mode"), normMode);
            rule.insert(QStringLiteral("commit"), normCommit);
            rule.insert(QStringLiteral("backspace"), normBackspace);
            rule.insert(QStringLiteral("post"), normPost);
            appRule = rule;
            recomputeDerivedState();
            emit stateChanged();
            return;
        }
    }
}

void SettingsBackend::removeAppRule(const QString& appId) {
    for (int i = 0; i < appRules_.size(); ++i) {
        if (appRules_.at(i).toMap().value(QStringLiteral("app")).toString() == appId) {
            appRules_.removeAt(i);
            recomputeDerivedState();
            emit stateChanged();
            return;
        }
    }
}

bool SettingsBackend::saveAppRules(QStringList& savedSections) {
    if (appRules_ != initialAppRules_) {
        QVariantList payload;
        payload.reserve(appRules_.size());
        for (const QVariant& itemVar : std::as_const(appRules_)) {
            const QVariantMap rule = itemVar.toMap();
            payload.append(QVariantMap{
                {QStringLiteral("App"), rule.value(QStringLiteral("app")).toString()},
                {QStringLiteral("Mode"), QString::number(rule.value(QStringLiteral("mode")).toInt())},
                {QStringLiteral("CommitInterval"), QString::number(rule.value(QStringLiteral("commit")).toInt())},
                {QStringLiteral("BackspaceInterval"), QString::number(rule.value(QStringLiteral("backspace")).toInt())},
                {QStringLiteral("PostDelay"), QString::number(rule.value(QStringLiteral("post")).toInt())},
            });
        }
        if (!dbusClient_.setSubConfigList(QStringLiteral("app_rules"), QStringLiteral("Rules"), payload)) {
            fcitxOffline_ = !dbusClient_.isConnected();
            emit stateChanged();
            emit toastRequested(
                translate("Failed to save Application Rules. Saved: %1").arg(savedSections.isEmpty() ? translate("None") : savedSections.join(QStringLiteral(", "))));
            return false;
        }
        savedSections.append(translate("Application Rules"));
        initialAppRules_ = appRules_;
    }
    return true;
}
