/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
/**
 * @file settings-backup.h
 * @brief Saved settings schema and local file access shared by Settings exporters.
 */

#ifndef _SETTINGS_GUI_SETTINGS_BACKUP_H_
#define _SETTINGS_GUI_SETTINGS_BACKUP_H_

#include <QByteArray>
#include <QString>

#include <array>

namespace lotus::settings {
    /** @brief Upper bound on timing values in configuration, application rules and backups. */
    inline constexpr int kMaxDelayMs = 1000;

    /** @brief A list section of the v2 backup format. */
    struct BackupList {
        const char* id;
        const char* path;
        const char* root;
        const char* title;
    };
    /** @brief List order, D-Bus paths, payload keys and titles shared by reload and backup. */
    inline constexpr std::array kBackupLists{
        BackupList{"rules", "app_rules", "Rules", "Application Rules"},
        BackupList{"macros", "lotus-macro", "Macro", "Macros"},
        BackupList{"keymaps", "custom_keymap", "CustomKeymap", "Custom Keymap"},
    };

    /**
     * @brief Resolve file URLs from the native picker or a plain path.
     * @param fileUrlOrPath File name supplied by the caller.
     * @return Local file name for a file URL, otherwise the original input.
     */
    [[nodiscard]] QString resolveLocalFilePath(const QString& fileUrlOrPath);

    /**
     * @brief Atomically write a local export, creating any missing parent directory.
     * @param path Local destination file.
     * @param utf8Content Complete encoded payload.
     * @return True only after committing all bytes.
     */
    [[nodiscard]] bool writeRawTextAtomic(const QString& path, const QByteArray& utf8Content);
} // namespace lotus::settings

#endif // _SETTINGS_GUI_SETTINGS_BACKUP_H_
