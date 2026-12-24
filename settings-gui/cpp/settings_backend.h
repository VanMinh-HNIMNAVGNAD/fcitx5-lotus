/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LOTUS_SETTINGS_BACKEND_H
#define LOTUS_SETTINGS_BACKEND_H

#include "dbus_client.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <memory>
#include <mutex>

class I18nBridge;
namespace lotus {
    class Dictionary;
}

/**
 * @brief Central staged state manager and QML backend for Lotus settings.
 */
class SettingsBackend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap runtimeStatus READ runtimeStatus NOTIFY runtimeStatusChanged)
    Q_PROPERTY(QStringList profileNames READ profileNames NOTIFY profilesChanged)
    Q_PROPERTY(bool profileRecoveryPending READ profileRecoveryPending NOTIFY profilesChanged)
    Q_PROPERTY(bool fcitxOffline READ fcitxOffline NOTIFY stateChanged)
    Q_PROPERTY(bool hasUnsavedChanges READ hasUnsavedChanges NOTIFY stateChanged)
    Q_PROPERTY(bool hasValidationErrors READ hasValidationErrors NOTIFY stateChanged)
    Q_PROPERTY(QString validationMessage READ validationMessage NOTIFY stateChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QVariantMap values READ values NOTIFY stateChanged)
    Q_PROPERTY(QVariantList modeList READ modeList NOTIFY stateChanged)
    Q_PROPERTY(QVariantList appRules READ appRules NOTIFY stateChanged)
    Q_PROPERTY(QVariantList macros READ macros NOTIFY stateChanged)
    Q_PROPERTY(QVariantList dictionaryWords READ dictionaryWords NOTIFY stateChanged)
    Q_PROPERTY(int totalWordCount READ totalWordCount NOTIFY stateChanged)
    Q_PROPERTY(QVariantList keymapBindings READ keymapBindings NOTIFY stateChanged)
    Q_PROPERTY(QVariantList keymapPresets READ keymapPresets NOTIFY stateChanged)
    Q_PROPERTY(QVariantList bambooActions READ bambooActions NOTIFY stateChanged)

  public:
    Q_DISABLE_COPY_MOVE(SettingsBackend)
    explicit SettingsBackend(I18nBridge* i18n = nullptr, QObject* parent = nullptr);
    ~SettingsBackend() override;

    /** @brief Snapshot of observed state, separate from unsaved settings. */
    [[nodiscard]] QVariantMap runtimeStatus() const;
    /** @brief Recheck service availability without injecting keystrokes. */
    Q_INVOKABLE void refreshStatus();
    /** @brief Refresh delivery information only. Does not load settings or edit drafts. */
    Q_INVOKABLE void pollStatus();
    /** @brief Fetch and remember the filtered preview until another read or clear. */
    Q_INVOKABLE QString readDiagnostics();
    /** @brief Clear delivery statistics and invalidate stale previews. */
    Q_INVOKABLE bool clearDiagnostics();
    /** @brief Atomically write only the exact inspected diagnostics to a local path. */
    Q_INVOKABLE bool exportDiagnostics(const QString& fileUrl, const QString& text) const;

    [[nodiscard]] bool                           fcitxOffline() const;
    [[nodiscard]] bool                           hasUnsavedChanges() const;
    [[nodiscard]] bool                           hasValidationErrors() const;
    [[nodiscard]] QString                        validationMessage() const;
    [[nodiscard]] static QString                 appVersion();
    [[nodiscard]] QVariantMap                    values() const;
    [[nodiscard]] QVariantList                   modeList() const;
    [[nodiscard]] QVariantList                   appRules() const;
    [[nodiscard]] QVariantList                   macros() const;
    [[nodiscard]] QVariantList                   dictionaryWords() const;
    [[nodiscard]] int                            totalWordCount() const;
    [[nodiscard]] QVariantList                   keymapBindings() const;
    [[nodiscard]] QVariantList                   keymapPresets() const;
    [[nodiscard]] QVariantList                   bambooActions() const;

    /** @brief Run an isolated preview using the selected application scope. */
    Q_INVOKABLE QVariantMap                      previewTypingForApp(const QString& input, const QString& method, const QString& app);
    Q_INVOKABLE QVariantMap                      previewTyping(const QString& input, const QString& method);
    Q_INVOKABLE void                             retryConnection();
    Q_INVOKABLE void                             setValue(const QString& key, const QVariant& val);
    Q_INVOKABLE [[nodiscard]] QVariantList       getEnumOptions(const QString& key) const;
    Q_INVOKABLE [[nodiscard]] QVariantList       getAppModeOptions() const;
    Q_INVOKABLE [[nodiscard]] QString            optionTitle(const QString& key) const;
    Q_INVOKABLE [[nodiscard]] QString            optionDescription(const QString& key) const;
    Q_INVOKABLE [[nodiscard]] QVariant           optionDefault(const QString& key) const;
    Q_INVOKABLE bool                             applyAll();
    Q_INVOKABLE void                             cancelAll();

    Q_INVOKABLE [[nodiscard]] bool               isSectionModifiedFromDefault(const QString& sectionId) const;
    Q_INVOKABLE [[nodiscard]] QVariantList       getSectionResetChanges(const QString& sectionId) const;
    Q_INVOKABLE bool                             resetSection(const QString& sectionId);

    Q_INVOKABLE void                             reorderModes(int fromIdx, int toIdx);
    Q_INVOKABLE void                             setModeVisible(const QString& name, bool vis);
    Q_INVOKABLE void                             setModeShortcut(const QString& name, const QString& key);

    Q_INVOKABLE void                             addAppRule(const QString& appId);
    Q_INVOKABLE void                             updateAppRule(const QString& appId, int mode, int commit, int backspace, int post);
    Q_INVOKABLE void                             removeAppRule(const QString& appId);

    Q_INVOKABLE void                             upsertMacro(const QString& oldKey, const QString& newKey, const QString& val);
    Q_INVOKABLE void                             removeMacro(const QString& key);
    /** @brief Edit one macro identified by (application, key). Group names do not affect lookup. */
    Q_INVOKABLE void upsertScopedMacro(const QString& oldKey, const QString& oldApp, const QString& key, const QString& value, const QString& group, const QString& app);
    /** @brief Remove only the specified application override or global macro. */
    Q_INVOKABLE void removeScopedMacro(const QString& key, const QString& app);
    Q_INVOKABLE [[nodiscard]] static bool        isValidMacroKey(const QString& key);

    /** @brief Export all staged macros to CSV or JSON. */
    Q_INVOKABLE bool exportMacros(const QString& fileUrl);
    /** @brief Validate and preview without modifying the draft. */
    Q_INVOKABLE QVariantMap previewMacroImport(const QString& fileUrl, const QString& policy);
    /** @brief Stage the exact preview only if the macro draft is unchanged. */
    Q_INVOKABLE bool applyMacroImport();
    /** @brief Discard the temporary import without touching any edits. */
    Q_INVOKABLE void cancelMacroImport();

    Q_INVOKABLE void                             addWord(const QString& word);
    Q_INVOKABLE void                             removeWord(const QString& word);
    Q_INVOKABLE [[nodiscard]] QVariantList       filterWords(const QString& query, int limit) const;
    Q_INVOKABLE [[nodiscard]] int                countMatchingWords(const QString& query) const;
    Q_INVOKABLE [[nodiscard]] static bool        isValidWord(const QString& word);

    Q_INVOKABLE void                             applyKeymapPreset(const QString& presetName);
    Q_INVOKABLE void                             upsertKeymap(const QString& key, const QString& actionCode);
    Q_INVOKABLE void                             removeKeymap(const QString& key);

    /** @brief List saved local profiles. */
    [[nodiscard]] QStringList profileNames() const;
    /** @brief Check for an unfinished profile switch across restarts. */
    [[nodiscard]] bool profileRecoveryPending() const;
    /** @brief Save current settings and rules with explicitly selected optional sections. */
    Q_INVOKABLE bool createProfile(const QString& name, const QVariantMap& optional);
    /** @brief Duplicate a saved profile without querying the live addon. */
    Q_INVOKABLE bool cloneProfile(const QString& source, const QString& name);
    /** @brief Atomically rename a saved profile without overwriting another profile. */
    Q_INVOKABLE bool renameProfile(const QString& source, const QString& name);
    /** @brief Compare an existing profile with live settings. Empty name selects interrupted recovery. */
    Q_INVOKABLE QVariantMap previewProfile(const QString& name);
    /** @brief Apply only the last reviewed snapshot and roll back partial writes. */
    Q_INVOKABLE bool applyProfile();
    /** @brief Invalidate a pending preview without applying changes. */
    Q_INVOKABLE void cancelProfile();

    Q_INVOKABLE QStringList                      backupDrafts(const QVariantMap& components) const;
    Q_INVOKABLE bool                             exportBackup(const QString& fileUrl, const QVariantMap& components);
    Q_INVOKABLE [[nodiscard]] QVariantMap        inspectBackup(const QString& fileUrl) const;
    Q_INVOKABLE bool                             importBackup(const QString& fileUrl, const QVariantMap& components);
    Q_INVOKABLE void                             exportDebugInfo(const QString& fileUrl);

    Q_INVOKABLE [[nodiscard]] static QString     formatKeyEvent(int qtKey, int qtModifiers, const QString& text, bool allowSingleKey, bool singleKeyOnly = false);
    Q_INVOKABLE [[nodiscard]] static QStringList prettyHotkeyParts(const QString& hotkeyStr);

  signals:
    void runtimeStatusChanged();
    void statusPollFinished();
    void profilesChanged();
    void stateChanged();
    void toastRequested(const QString& message);
    void interfaceLanguageChanged(bool vietnamese);
    void debugExportFinished(bool ok, const QString& message);

  private:
    struct MetadataItem {
        QString     type;
        QString     title;
        QVariant    defaultValue;
        QVariantMap extra;
    };

    struct DesktopAppEntry {
        QString name;
        QString icon;
    };

    static int                               asInt(const QVariant& val, int fallback = 0);
    QString                                  translate(const char* text) const;
    [[nodiscard]] QString                    translate(const QString& text) const;

    bool                                     saveAppRules(QStringList& savedSections);
    bool                                     saveMacros(QStringList& savedSections);
    bool                                     saveDictionary(const QStringList& words);
    bool                                     syncConfig(const QVariantMap& config);
    void                                     updateDictionaryState();
    void                                     applyLoadedConfig(const LotusDBusClient::ConfigData& cfg);
    void                                     parseMetadata(const QVariantList& rawMetadata);
    void                                     populateValuesFromConfig(const QVariantMap& rawValues);
    void                                     loadAppRules(const QVariantList& items);
    void                                     loadMacros(const QVariantList& items);
    bool                                     captureBackup(const QVariantMap& components, QJsonObject& root);
    bool                                     validateBackup(const QJsonObject& obj, const QVariantMap& components, QStringList& words, QStringList& pending);
    bool                                     restoreBackup(const QJsonObject& obj, const QVariantMap& components, bool report = true);
    bool                                     captureProfile(const QVariantMap& parts, QJsonObject& snapshot);
    bool                                     saveProfile(const QString& name, const QString& source, bool rename, const QJsonObject& snapshot);
    QStringList                              profileDifferences(const QJsonObject& before, const QJsonObject& after) const;
    bool                                     validBackupConfig(const QVariantMap& config) const;
    void                                     loadDictionary();
    void                                     loadKeymaps(const QVariantList& items);

    void                                     scanDesktopEntries();
    [[nodiscard]] QString                    resolveAppDisplayName(const QString& appId) const;
    [[nodiscard]] QString                    resolveAppIconName(const QString& appId) const;

    void                                     rebuildCachedDictionaryWords();
    void                                     rebuildModeList();
    [[nodiscard]] QStringList                modeNames() const;
    [[nodiscard]] QString                    modeTitle(const QString& suffix) const;
    void                                     rebuildKeymapCatalog();
    void                                     recomputeDerivedState();

    [[nodiscard]] QVariant                   defaultTypedValue(const QString& key) const;
    [[nodiscard]] QVariant                   normalizeConfigValue(const QString& key, const QVariant& raw) const;
    [[nodiscard]] QVariant                   toWireValue(const QString& key, const QVariant& typedVal) const;
    [[nodiscard]] QVariantMap                buildWireConfigPayload(const QVariantMap& baseValues, const QStringList& keysToUpdate) const;

    [[nodiscard]] QString                    formatDisplayValue(const QString& key, const QVariant& val) const;
    [[nodiscard]] QString                    formatShortcutDisplay(const QString& shortcut) const;
    [[nodiscard]] QString                    sectionDisplayTitle(const QString& sectionId) const;
    [[nodiscard]] QStringList                sectionConfigKeys(const QString& sectionId) const;

    [[nodiscard]] bool                       isConfigKeyModifiedFromDefault(const QString& key) const;
    [[nodiscard]] bool                       isModeOrderModifiedFromDefault() const;
    [[nodiscard]] bool                       isModeMenuModifiedFromDefault() const;
    [[nodiscard]] bool                       isDictionaryModifiedFromDefault() const;
    [[nodiscard]] bool                       isDictionaryModifiedFromInitial() const;

    I18nBridge*                              i18n_ = nullptr;
    LotusDBusClient                          dbusClient_;
    QDBusServiceWatcher                      controllerWatcher_;
    QVariant                                 controllerRunning_;
    QVariantMap                              deliveryStatus_;
    QString                                  diagnosticPreview_;
    std::unique_ptr<QDBusPendingCallWatcher> statusRequest_;

    bool                                     fcitxOffline_        = true;
    bool                                     hasUnsavedChanges_   = false;
    bool                                     hasValidationErrors_ = false;
    bool                                     dictResetPending_    = false;
    bool                                     dictSyncPending_     = false;
    bool                                     dictLoadFailed_      = false;
    bool                                     dictDirtyInitial_    = false;
    bool                                     dictDirtyDefault_    = false;
    bool                                     dictHasInvalidWord_  = false;
    QString                                  validationMessage_;

    QHash<QString, MetadataItem>             metadata_;

    QVariantMap                              values_;
    QVariantMap                              initialValues_;
    QString                                  previewProfileName_;
    QJsonObject                              previewProfileBefore_;
    QJsonObject                              previewProfileTarget_;

    QVariantList                             modeList_;
    QVariantList                             appRules_;
    QVariantList                             initialAppRules_;
    QVariantList                             macros_;
    QVariantList                             initialMacros_;
    QVariantList                             macroImportBase_;
    QVariantList                             macroImportDraft_;
    bool                                     macroImportReady_ = false;

    std::shared_ptr<const lotus::Dictionary> previewDictionary_;
    bool                                     previewCustom_ = false;
    QStringList                              dictionaryWords_;
    QStringList                              initialDictionaryWords_;
    QStringList                              globalDictionaryWords_;
    QVariantList                             cachedDictionaryWords_;

    QVariantList                             keymapBindings_;
    QVariantList                             initialKeymapBindings_;

    QVariantList                             keymapPresets_;
    QVariantList                             bambooActions_;

    struct AliveGuard {
        std::mutex mutex;
        bool       alive = true;
    };
    std::shared_ptr<AliveGuard>     aliveGuard_ = std::make_shared<AliveGuard>();

    QHash<QString, QString>         desktopIconCache_;
    QHash<QString, DesktopAppEntry> desktopApps_;
};

#endif // LOTUS_SETTINGS_BACKEND_H
