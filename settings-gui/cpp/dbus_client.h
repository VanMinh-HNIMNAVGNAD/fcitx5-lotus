/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LOTUS_SETTINGS_DBUS_CLIENT_H
#define LOTUS_SETTINGS_DBUS_CLIENT_H

#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

/**
 * @brief Native Qt6 D-Bus client for org.fcitx.Fcitx5 Controller1 configuration calls.
 */
class LotusDBusClient {
  public:
    struct ConfigData {
        bool         ok = false;
        QVariantMap  values;
        QVariantList metadata;
        QString      error;
    };

    struct ListData {
        bool         ok = false;
        QVariantList items;
        QString      error;
    };

    LotusDBusClient();

    /** @brief Monitor controller ownership without activating Fcitx. */
    static void watchController(QDBusServiceWatcher& watcher);
    /** @brief Return an invalid value when the bus itself is unavailable. */
    [[nodiscard]] static QVariant controllerRunning();
    /** @brief Request v1 status asynchronously without starting an inactive service. */
    [[nodiscard]] static QDBusPendingCall requestStatus();
    /** @brief Return only recognized fields with their exact v1 wire types. */
    [[nodiscard]] static QVariantMap decodeStatus(const QDBusPendingCall& call);

    /** @brief Return sanitized v1 counters or an empty string on failure. */
    [[nodiscard]] static QString readDiagnostics();
    /** @brief Clear the current service session's counters. */
    [[nodiscard]] static bool clearDiagnostics();

    [[nodiscard]] bool        isConnected() const;
    bool                      reconnect();

    ConfigData                getConfig();
    bool                      setConfig(const QVariantMap& values);
    bool                      saveValues(const QVariantMap& updates);
    ListData                  getSubConfigList(const QString& subPath, const QString& rootKey);
    bool                      setSubConfigList(const QString& subPath, const QString& rootKey, const QVariantList& items);

  private:
    ConfigData                      fetchRawConfig(const QString& uri);
    bool                            sendRawConfig(const QString& uri, const QVariantMap& payload);
    void                            markDisconnectedIfServiceLost(const QDBusError& err);

    std::unique_ptr<QDBusInterface> iface_;
    bool                            connected_ = false;
};

#endif // LOTUS_SETTINGS_DBUS_CLIENT_H
