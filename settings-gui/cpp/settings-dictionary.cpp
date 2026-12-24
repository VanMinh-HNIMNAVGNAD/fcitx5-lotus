/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file settings-dictionary.cpp
 * @brief Stage custom dictionary edits, cache word lists and persist them atomically.
 */

#include "settings-dictionary.h"

#include "settings_backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>

#include <algorithm>
#include <utility>

#ifndef DICTIONARY_PATH
#define DICTIONARY_PATH "/usr/share/fcitx5/lotus/vietnamese.cm.dict"
#endif

namespace lotus::settings {
    QString localDictPath() {
        QString xdgDataHome = qEnvironmentVariable("XDG_DATA_HOME");
        if (xdgDataHome.isEmpty()) {
            xdgDataHome = QDir::home().filePath(QStringLiteral(".local/share"));
        }
        return QDir(xdgDataHome).filePath(QStringLiteral("fcitx5/lotus/vietnamese.cm.dict"));
    }

    QString globalDictPath() {
        const QStringList candidates = {
            QStringLiteral(DICTIONARY_PATH),
            QStringLiteral("/usr/share/fcitx5/lotus/vietnamese.cm.dict"),
            QStringLiteral("/usr/local/share/fcitx5/lotus/vietnamese.cm.dict"),
        };
        for (const QString& path : candidates) {
            if (QFileInfo::exists(path)) {
                return path;
            }
        }
        return candidates.constFirst();
    }

    bool readDictFile(const QString& path, QStringList& outWords) {
        outWords.clear();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return false;
        }
        const QByteArray raw = file.readAll();
        QStringDecoder   decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
        const QString    decoded = decoder.decode(raw);
        if (file.error() != QFileDevice::NoError || decoder.hasError()) {
            return false;
        }
        const QStringList lines = decoded.split(QLatin1Char('\n'));
        for (const QString& line : lines) {
            const QString word = line.trimmed();
            if (!word.isEmpty() && !word.startsWith(QLatin1Char('#'))) {
                outWords.append(word);
            }
        }
        return true;
    }
} // namespace lotus::settings

namespace {
    bool writeDictFileAtomic(const QString& path, const QStringList& words) {
        const QFileInfo fi(path);
        QDir().mkpath(fi.absolutePath());
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            return false;
        }
        for (const QString& raw : words) {
            const QString w = raw.trimmed();
            if (!w.isEmpty()) {
                const QByteArray line = w.toUtf8() + '\n';
                if (file.write(line) != line.size()) {
                    return false;
                }
            }
        }
        return file.commit();
    }

    QStringList sortedWordCopy(QStringList list) {
        std::ranges::sort(list);
        return list;
    }
} // namespace

using lotus::settings::globalDictPath;
using lotus::settings::localDictPath;
using lotus::settings::readDictFile;

QVariantList SettingsBackend::dictionaryWords() const {
    return cachedDictionaryWords_;
}

int SettingsBackend::totalWordCount() const {
    return static_cast<int>(dictionaryWords_.size());
}

void SettingsBackend::loadDictionary() {
    dictResetPending_ = false;
    dictLoadFailed_   = false;
    globalDictionaryWords_.clear();
    const QString gPath = globalDictPath();
    if (QFileInfo::exists(gPath)) {
        readDictFile(gPath, globalDictionaryWords_);
    }

    dictionaryWords_.clear();
    const QString lPath      = localDictPath();
    const QString pathToRead = QFileInfo::exists(lPath) ? lPath : gPath;
    if (QFileInfo::exists(pathToRead) && !readDictFile(pathToRead, dictionaryWords_)) {
        dictLoadFailed_ = true;
        dictionaryWords_.clear();
    }

    initialDictionaryWords_ = dictionaryWords_;
    rebuildCachedDictionaryWords();
}

void SettingsBackend::updateDictionaryState() {
    previewDictionary_.reset();
    const auto sorted   = sortedWordCopy(dictionaryWords_);
    dictDirtyInitial_   = dictResetPending_ || sorted != sortedWordCopy(initialDictionaryWords_);
    dictDirtyDefault_   = QFileInfo::exists(localDictPath()) || (sorted != sortedWordCopy(globalDictionaryWords_));
    dictHasInvalidWord_ = std::ranges::any_of(dictionaryWords_, [](const QString& w) { return !isValidWord(w); });
}

// The addon reads this file synchronously inside SetConfig. Track the disk
// baseline separately from acknowledgement so a retry need not rewrite it.
bool SettingsBackend::saveDictionary(const QStringList& words) {
    if (!std::ranges::all_of(words, isValidWord)) {
        return false;
    }
    const QString path = localDictPath();
    if (sortedWordCopy(words) == sortedWordCopy(globalDictionaryWords_)) {
        if (QFileInfo::exists(path) && !QFile::remove(path)) {
            return false;
        }
    } else if (!writeDictFileAtomic(path, words)) {
        return false;
    }
    dictionaryWords_        = words;
    initialDictionaryWords_ = words;
    dictResetPending_       = false;
    dictLoadFailed_         = false;
    dictSyncPending_        = true;
    rebuildCachedDictionaryWords();
    return true;
}

void SettingsBackend::rebuildCachedDictionaryWords() {
    updateDictionaryState();
    cachedDictionaryWords_.clear();
    cachedDictionaryWords_.reserve(dictionaryWords_.size());
    for (const QString& w : std::as_const(dictionaryWords_)) {
        cachedDictionaryWords_.append(w);
    }
}

bool SettingsBackend::isDictionaryModifiedFromDefault() const {
    return dictDirtyDefault_;
}

bool SettingsBackend::isDictionaryModifiedFromInitial() const {
    return dictDirtyInitial_;
}

bool SettingsBackend::isValidWord(const QString& word) {
    const QString trimmed = word.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    return std::ranges::none_of(trimmed, [](QChar ch) { return ch.isSpace(); });
}

void SettingsBackend::addWord(const QString& word) {
    const QString trimmed = word.trimmed();
    if (!isValidWord(trimmed) || dictionaryWords_.contains(trimmed)) {
        return;
    }
    dictionaryWords_.prepend(trimmed);
    cachedDictionaryWords_.prepend(trimmed);
    updateDictionaryState();
    recomputeDerivedState();
    emit stateChanged();
}

void SettingsBackend::removeWord(const QString& word) {
    const qsizetype idx = dictionaryWords_.indexOf(word);
    if (idx < 0) {
        return;
    }
    dictionaryWords_.removeAt(idx);
    cachedDictionaryWords_.removeAt(idx);
    updateDictionaryState();
    recomputeDerivedState();
    emit stateChanged();
}

QVariantList SettingsBackend::filterWords(const QString& query, int limit) const {
    const QString q = query.trimmed().toLower();
    QVariantList  out;
    for (const QString& word : std::as_const(dictionaryWords_)) {
        if (q.isEmpty() || word.toLower().contains(q)) {
            out.append(word);
            if (limit > 0 && out.size() >= limit) {
                break;
            }
        }
    }
    return out;
}

int SettingsBackend::countMatchingWords(const QString& query) const {
    const QString q = query.trimmed().toLower();
    if (q.isEmpty()) {
        return static_cast<int>(dictionaryWords_.size());
    }
    int count = 0;
    for (const QString& word : std::as_const(dictionaryWords_)) {
        if (word.toLower().contains(q)) {
            ++count;
        }
    }
    return count;
}
