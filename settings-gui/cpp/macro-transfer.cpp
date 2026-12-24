// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file macro-transfer.cpp
 * @brief Preview complete CSV or JSON imports against the current staged macro table.
 */
#include "settings_backend.h"

#include "macro-file.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace {
    using lotus::settings::MacroCsv;
    using lotus::settings::MacroRecord;

    QString localPath(const QString& input) {
        const QUrl url(input);
        if (url.isLocalFile()) {
            return url.toLocalFile();
        }
        return url.scheme().isEmpty() ? input : QString();
    }

    MacroCsv readJson(const QByteArray& bytes) {
        QJsonParseError error;
        const auto      doc = QJsonDocument::fromJson(bytes, &error);
        if (!doc.isArray()) {
            const auto line = bytes.left(error.offset).count('\n') + 1;
            return {.rows = {}, .errorLine = static_cast<std::size_t>(line)};
        }
        const auto lines = lotus::settings::jsonItemLines(bytes.toStdString());
        if (lines.size() != static_cast<std::size_t>(doc.array().size())) {
            return {.rows = {}, .errorLine = 1};
        }
        MacroCsv parsed;
        for (const auto& value : doc.array()) {
            const auto row  = value.toObject();
            const auto line = lines.at(parsed.rows.size());
            if (!row.value(QStringLiteral("key")).isString() || !row.value(QStringLiteral("value")).isString() ||
                (row.contains(QStringLiteral("app")) && !row.value(QStringLiteral("app")).isString()) ||
                (row.contains(QStringLiteral("group")) && !row.value(QStringLiteral("group")).isString())) {
                return {.rows = {}, .errorLine = line};
            }
            parsed.rows.push_back({row.value(QStringLiteral("key")).toString().toStdString(), row.value(QStringLiteral("value")).toString().toStdString(),
                                   row.value(QStringLiteral("group")).toString().toStdString(), row.value(QStringLiteral("app")).toString().toStdString(), line});
        }
        return parsed;
    }

    QString identity(const QString& app, const QString& key) {
        return app + QChar(QChar::Null) + key.toCaseFolded();
    }
} // namespace

bool SettingsBackend::exportMacros(const QString& fileUrl) {
    const auto path   = localPath(fileUrl);
    const auto suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("csv") && suffix != QLatin1String("json")) {
        emit toastRequested(translate("Choose a .csv or .json file."));
        return false;
    }
    QJsonArray               json;
    std::vector<MacroRecord> csv;
    for (const auto& entry : std::as_const(macros_)) {
        const auto row   = entry.toMap();
        const auto key   = row.value(QStringLiteral("key")).toString();
        const auto value = row.value(QStringLiteral("value")).toString();
        const auto group = row.value(QStringLiteral("group")).toString();
        const auto app   = row.value(QStringLiteral("app")).toString();
        if (!isValidMacroKey(key) || value.trimmed().isEmpty()) {
            emit toastRequested(translate("Correct invalid macros before exporting."));
            return false;
        }
        if (suffix == QLatin1String("json")) {
            json.append(QJsonObject{{QStringLiteral("key"), key}, {QStringLiteral("value"), value}, {QStringLiteral("group"), group}, {QStringLiteral("app"), app}});
        } else {
            csv.push_back({key.toStdString(), value.toStdString(), group.toStdString(), app.toStdString()});
        }
    }
    const auto bytes = suffix == QLatin1String("json") ? QJsonDocument(json).toJson() : QByteArray::fromStdString(lotus::settings::writeMacroCsv(csv));
    QSaveFile  file(path);
    const bool ok = file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
    emit       toastRequested(ok ? translate("Macros exported.") : translate("Could not save macros."));
    return ok;
}

QVariantMap SettingsBackend::previewMacroImport(const QString& fileUrl, const QString& policy) {
    cancelMacroImport();
    const auto fail    = [](const QString& error) { return QVariantMap{{QStringLiteral("valid"), false}, {QStringLiteral("error"), error}}; };
    const auto badLine = [&](std::size_t line) { return fail(translate("Invalid macro data on line %1.").arg(static_cast<qulonglong>(line))); };
    if (policy != QLatin1String("skip") && policy != QLatin1String("keep") && policy != QLatin1String("replace")) {
        return fail(translate("Choose how to handle duplicate keys."));
    }
    QFile      file(localPath(fileUrl));
    const auto suffix = QFileInfo(file).suffix().toLower();
    if (suffix != QLatin1String("csv") && suffix != QLatin1String("json")) {
        return fail(translate("Choose a .csv or .json file."));
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(file.errorString());
    }
    auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        return fail(file.errorString());
    }
    if (bytes.startsWith("\xef\xbb\xbf")) {
        bytes.remove(0, 3);
    }
    if (QString::fromUtf8(bytes).toUtf8() != bytes || bytes.contains('\0')) {
        std::size_t line = 1;
        for (const auto& text : bytes.split('\n')) {
            if (QString::fromUtf8(text).toUtf8() != text || text.contains('\0')) {
                return badLine(line);
            }
            ++line;
        }
        return badLine(1);
    }
    const auto parsed = suffix == QLatin1String("json") ? readJson(bytes) : lotus::settings::readMacroCsv(bytes.toStdString());
    if (parsed.errorLine != 0) {
        return badLine(parsed.errorLine);
    }
    QVariantList              merged = macros_;
    QVariantList              changes;
    QHash<QString, qsizetype> positions;
    for (qsizetype index = 0; index < merged.size(); ++index) {
        const auto row = merged.at(index).toMap();
        positions.insert(identity(row.value(QStringLiteral("app")).toString(), row.value(QStringLiteral("key")).toString()), index);
    }
    QHash<QString, int> nextSuffix;
    for (const auto& record : parsed.rows) {
        auto       key   = QString::fromStdString(record.key);
        const auto value = QString::fromStdString(record.value);
        const auto app   = QString::fromStdString(record.app);
        const auto group = QString::fromStdString(record.group);
        if (!isValidMacroKey(key) || value.trimmed().isEmpty() || app.trimmed() != app || group.trimmed() != group || value.contains(QChar(QChar::Null)) ||
            app.contains(QChar(QChar::Null)) || group.contains(QChar(QChar::Null))) {
            return badLine(record.line);
        }
        if ((!app.isEmpty() || !group.isEmpty()) && !metadata_.contains(QStringLiteral("EnableScopedMacros"))) {
            return fail(translate("This addon cannot save application macros."));
        }
        auto       id       = identity(app, key);
        const auto index    = positions.value(id, -1);
        const auto previous = index < 0 ? QVariantMap{} : merged.at(index).toMap();
        QString    action   = index < 0 ? QStringLiteral("add") : policy;
        if (action == QLatin1String("keep")) {
            int&       serial = nextSuffix[id];
            const auto base   = key;
            while (positions.contains(id)) {
                key = base + QString::number(++serial + 1);
                id  = identity(app, key);
            }
        }
        const QVariantMap row{
            {QStringLiteral("key"), key}, {QStringLiteral("value"), value}, {QStringLiteral("group"), group}, {QStringLiteral("app"), app}, {QStringLiteral("invalid"), false},
        };
        if (action == QLatin1String("replace")) {
            merged[index] = row;
        } else if (action != QLatin1String("skip")) {
            positions.insert(id, merged.size());
            merged.append(row);
        }
        changes.append(QVariantMap{{QStringLiteral("action"), action}, {QStringLiteral("before"), previous}, {QStringLiteral("after"), row}});
    }
    macroImportBase_  = macros_;
    macroImportDraft_ = std::move(merged);
    macroImportReady_ = true;
    return {{QStringLiteral("valid"), true}, {QStringLiteral("changes"), changes}};
}

void SettingsBackend::cancelMacroImport() {
    macroImportReady_ = false;
    macroImportDraft_.clear();
    macroImportBase_.clear();
}
