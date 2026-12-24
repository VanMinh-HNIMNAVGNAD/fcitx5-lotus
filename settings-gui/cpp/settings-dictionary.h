/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file settings-dictionary.h
 * @brief Dictionary file access shared by staged edits and v2 backups.
 */

#ifndef _SETTINGS_GUI_SETTINGS_DICTIONARY_H_
#define _SETTINGS_GUI_SETTINGS_DICTIONARY_H_

#include <QString>
#include <QStringList>

namespace lotus::settings {
    /** @brief Return the per-user dictionary path under the XDG data directory. */
    [[nodiscard]] QString localDictPath();

    /** @brief Find the packaged default dictionary, falling back to the installation path. */
    [[nodiscard]] QString globalDictPath();

    /**
     * @brief Read words from a UTF-8 dictionary, skipping empty lines and comments.
     * @param path Local file name.
     * @param outWords Replaced with the decoded words, or cleared on failure.
     * @return True if the complete file was read and decoded.
     */
    bool readDictFile(const QString& path, QStringList& outWords);
} // namespace lotus::settings

#endif // _SETTINGS_GUI_SETTINGS_DICTIONARY_H_
