/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "dbus_client.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>
#include <QMetaType>
#include <algorithm>

namespace {
    const QString kService        = QStringLiteral("org.fcitx.Fcitx5");
    const QString kObjectPath     = QStringLiteral("/controller");
    const QString kInterface      = QStringLiteral("org.fcitx.Fcitx.Controller1");
    const QString kAddonConfig    = QStringLiteral("fcitx://config/addon/lotus");
    constexpr int kIfaceTimeoutMs = 2000;

    QDBusMessage runtimeCall(const QString& method) {
        auto call = QDBusMessage::createMethodCall(QStringLiteral("org.fcitx.Fcitx5.Lotus"), QStringLiteral("/org/fcitx/Fcitx5/Lotus"),
                                                   QStringLiteral("org.fcitx.Fcitx5.Lotus1"), method);
        call.setAutoStartService(false);
        return call;
    }

    bool knownRoute(const QString& route) {
        static const QStringList kRoutes{QStringLiteral("none"), QStringLiteral("apphook"), QStringLiteral("wayland"),
                                         QStringLiteral("x11"), QStringLiteral("uinput"), QStringLiteral("surrounding")};
        return kRoutes.contains(route);
    }

    // Project the wire data onto numeric counters and fixed route names only. Never
    // forward arbitrary strings, unknown members or unparsed JSON to the preview.
    QString diagnosticPreview(const QString& input) {
        constexpr int kMaxSnapshot = 16384;
        if (input.size() > kMaxSnapshot) {
            return {};
        }
        const auto root   = QJsonDocument::fromJson(input.toUtf8()).object();
        const auto routes = root.value(QStringLiteral("routes"));
        if (root.value(QStringLiteral("version")).toInt() != 1 || !routes.isArray() || routes.toArray().size() > 6) {
            return {};
        }
        QJsonObject clean{{QStringLiteral("version"), 1}};
        for (const auto* key : {"replacements", "completed", "sentOnly", "timeouts", "missingAck", "uncertain", "rejected", "cancelled", "switches",
                                "droppedKeys", "overflows", "queuePeak"}) {
            const auto value = root.value(QLatin1String(key));
            if (value.toInteger(-1) < 0) {
                return {};
            }
            clean.insert(QLatin1String(key), value);
        }
        QJsonArray filtered;
        for (const auto& route : routes.toArray()) {
            const auto row     = route.toObject();
            const auto backend = row.value(QStringLiteral("backend")).toString();
            if (!knownRoute(backend)) {
                return {};
            }
            QJsonObject counters{{QStringLiteral("backend"), backend}};
            for (const auto* key : {"acks", "sentOnly", "timeouts", "rejected", "uncertain", "cancelled", "medianUs", "p95Us", "sendMedianUs", "sendP95Us"}) {
                const auto value = row.value(QLatin1String(key));
                if (value.toInteger(-1) < 0 && !(value.isNull() && QLatin1String(key).endsWith(QLatin1String("Us")))) {
                    return {};
                }
                counters.insert(QLatin1String(key), value);
            }
            filtered.append(counters);
        }
        clean.insert(QStringLiteral("routes"), filtered);
        // v1 addons can omit the study. A partial study would be misleading,
        // but must not invalidate the independent delivery counters above.
        const auto study = root.value(QStringLiteral("postDelayStudy")).toObject();
        if (!study.isEmpty()) {
            QJsonObject totals;
            for (const auto* key : {"samples", "postDelayMsTotal", "proposedMsTotal", "echoGapMsTotal", "backspaceIntervalMsTotal", "commitIntervalMsTotal",
                                    "completionUsTotal"}) {
                const auto value = study.value(QLatin1String(key));
                if (value.toInteger(-1) < 0) {
                    totals = {};
                    break;
                }
                totals.insert(QLatin1String(key), value);
            }
            if (!totals.isEmpty()) {
                clean.insert(QStringLiteral("postDelayStudy"), totals);
            }
        }
        return QString::fromUtf8(QJsonDocument(clean).toJson(QJsonDocument::Indented));
    }

    QVariant unwrapDbusValue(const QVariant& value);

    QVariant      readDbusElement(const QDBusArgument& arg) {
        switch (arg.currentType()) {
            case QDBusArgument::BasicType: return arg.asVariant();
            case QDBusArgument::VariantType: {
                QDBusVariant inner;
                arg >> inner;
                return unwrapDbusValue(inner.variant());
            }
            case QDBusArgument::MapType: {
                QVariantMap map;
                arg.beginMap();
                while (!arg.atEnd()) {
                    arg.beginMapEntry();
                    const QVariant k = readDbusElement(arg);
                    const QVariant v = readDbusElement(arg);
                    arg.endMapEntry();
                    map.insert(k.toString(), v);
                }
                arg.endMap();
                return map;
            }
            case QDBusArgument::ArrayType: {
                QVariantList list;
                arg.beginArray();
                while (!arg.atEnd()) {
                    list.append(readDbusElement(arg));
                }
                arg.endArray();
                return list;
            }
            case QDBusArgument::StructureType: {
                QVariantList fields;
                arg.beginStructure();
                while (!arg.atEnd()) {
                    fields.append(readDbusElement(arg));
                }
                arg.endStructure();
                return fields;
            }
            default: return {};
        }
    }

    QVariant unwrapDbusValue(const QVariant& value) {
        if (value.metaType() == QMetaType::fromType<QDBusVariant>()) {
            return unwrapDbusValue(value.value<QDBusVariant>().variant());
        }
        if (value.metaType() == QMetaType::fromType<QDBusArgument>()) {
            const auto arg = value.value<QDBusArgument>();
            return readDbusElement(arg);
        }
        if (value.metaType() == QMetaType::fromType<QVariantMap>()) {
            const QVariantMap raw = value.toMap();
            QVariantMap       clean;
            for (auto it = raw.cbegin(); it != raw.cend(); ++it) {
                clean.insert(it.key(), unwrapDbusValue(it.value()));
            }
            return clean;
        }
        if (value.metaType() == QMetaType::fromType<QVariantList>()) {
            const QVariantList raw = value.toList();
            QVariantList       clean;
            clean.reserve(raw.size());
            for (const QVariant& item : raw) {
                clean.append(unwrapDbusValue(item));
            }
            return clean;
        }
        return value;
    }

    QVariant prepareDbusValue(const QVariant& value) {
        const QMetaType type = value.metaType();
        if (type == QMetaType::fromType<QVariantMap>()) {
            const QVariantMap raw = value.toMap();
            QVariantMap       out;
            for (auto it = raw.cbegin(); it != raw.cend(); ++it) {
                out.insert(it.key(), prepareDbusValue(it.value()));
            }
            return out;
        }
        if (type == QMetaType::fromType<QVariantList>()) {
            const QVariantList raw = value.toList();
            QVariantList       out;
            out.reserve(raw.size());
            for (const QVariant& item : raw) {
                out.append(prepareDbusValue(item));
            }
            return out;
        }
        if (type == QMetaType::fromType<QStringList>()) {
            const QStringList raw = value.toStringList();
            QVariantList      out;
            out.reserve(raw.size());
            for (const QString& item : raw) {
                out.append(item);
            }
            return out;
        }
        if (type == QMetaType::fromType<bool>()) {
            return value.toBool();
        }
        if (type == QMetaType::fromType<int>() || type == QMetaType::fromType<long long>() || type == QMetaType::fromType<unsigned int>() ||
            type == QMetaType::fromType<unsigned long long>()) {
            return static_cast<int>(value.toLongLong());
        }
        if (type == QMetaType::fromType<double>() || type == QMetaType::fromType<float>()) {
            return value.toDouble();
        }
        if (!value.isValid() || value.isNull()) {
            return QString();
        }
        return value.toString();
    }
} // namespace

LotusDBusClient::LotusDBusClient() {
    reconnect();
}

bool LotusDBusClient::isConnected() const {
    return connected_ && iface_ && iface_->isValid();
}

void LotusDBusClient::watchController(QDBusServiceWatcher& watcher) {
    watcher.setConnection(QDBusConnection::sessionBus());
    watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    watcher.addWatchedService(kService);
}

QVariant LotusDBusClient::controllerRunning() {
    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()) {
        return {};
    }
    const auto reply = bus.interface()->isServiceRegistered(kService);
    return reply.isValid() ? QVariant(reply.value()) : QVariant();
}

QDBusPendingCall LotusDBusClient::requestStatus() {
    return QDBusConnection::sessionBus().asyncCall(runtimeCall(QStringLiteral("GetStatus")), kIfaceTimeoutMs);
}

QVariantMap LotusDBusClient::decodeStatus(const QDBusPendingCall& call) {
    const QDBusPendingReply<QVariantMap> reply(call);
    if (reply.isError()) {
        return {};
    }
    const auto fields  = reply.value();
    const auto version = fields.value(QStringLiteral("version"));
    if (version.metaType() != QMetaType::fromType<unsigned int>() || version.toUInt() != 1U) {
        return {};
    }
    QVariantMap result;
    result.insert(QStringLiteral("version"), version);
    for (const auto* name : {"selectedMode", "activeMode"}) {
        const auto field = fields.value(QLatin1String(name));
        if (field.metaType() == QMetaType::fromType<int>() && field.toInt() >= 0 && field.toInt() <= 7) {
            result.insert(QLatin1String(name), field);
        }
    }
    for (const auto* name : {"uinputAvailable", "autoMode"}) {
        const auto field = fields.value(QLatin1String(name));
        if (field.metaType() == QMetaType::fromType<bool>()) {
            result.insert(QLatin1String(name), field);
        }
    }
    const auto backend = fields.value(QStringLiteral("backend"));
    if (backend.metaType() == QMetaType::fromType<QString>() && knownRoute(backend.toString())) {
        result.insert(QStringLiteral("backend"), backend);
    }
    const auto reason = fields.value(QStringLiteral("reason"));
    static const QStringList kReasons{
        QString(), QStringLiteral("manual"), QStringLiteral("unavailable"), QStringLiteral("deferred"), QStringLiteral("stable"), QStringLiteral("client-preedit"),
        QStringLiteral("surrounding"), QStringLiteral("verified"), QStringLiteral("panel-preedit"), QStringLiteral("passthrough"),
    };
    if (reason.metaType() == QMetaType::fromType<QString>() && kReasons.contains(reason.toString())) {
        result.insert(QStringLiteral("reason"), reason);
    }
    return result;
}

QString LotusDBusClient::readDiagnostics() {
    const QDBusReply<QString> reply = QDBusConnection::sessionBus().call(runtimeCall(QStringLiteral("GetDiagnostics")), QDBus::Block, kIfaceTimeoutMs);
    return reply.isValid() ? diagnosticPreview(reply.value()) : QString();
}

bool LotusDBusClient::clearDiagnostics() {
    const QDBusReply<bool> reply = QDBusConnection::sessionBus().call(runtimeCall(QStringLiteral("ClearDiagnostics")), QDBus::Block, kIfaceTimeoutMs);
    return reply.isValid() && reply.value();
}

bool LotusDBusClient::reconnect() {
    iface_.reset();
    connected_ = false;

    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return false;
    }
    const QDBusConnectionInterface* busIface = bus.interface();
    if ((busIface == nullptr) || !busIface->isServiceRegistered(kService).value()) {
        return false;
    }

    auto iface = std::make_unique<QDBusInterface>(kService, kObjectPath, kInterface, bus);
    if (!iface->isValid()) {
        return false;
    }
    iface->setTimeout(kIfaceTimeoutMs);
    iface_     = std::move(iface);
    connected_ = true;
    return true;
}

void LotusDBusClient::markDisconnectedIfServiceLost(const QDBusError& err) {
    switch (err.type()) {
        case QDBusError::ServiceUnknown:
        case QDBusError::Disconnected:
        case QDBusError::UnknownObject:
        case QDBusError::UnknownInterface:
        case QDBusError::NoReply:
        case QDBusError::Timeout:
            connected_ = false;
            iface_.reset();
            break;
        default: break;
    }
}

LotusDBusClient::ConfigData LotusDBusClient::fetchRawConfig(const QString& uri) {
    ConfigData result;
    result.error = QStringLiteral("Not connected");
    if (!isConnected()) {
        return result;
    }

    const QDBusMessage reply = iface_->call(QStringLiteral("GetConfig"), uri);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        const QDBusError err(reply);
        result.error = err.name();
        qWarning() << "Fcitx5 GetConfig error for" << uri << ":" << err.name();
        markDisconnectedIfServiceLost(err);
        return result;
    }
    result.error = QStringLiteral("Invalid GetConfig reply");
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return result;
    }

    const QVariant values = unwrapDbusValue(reply.arguments().at(0));
    if (values.metaType() != QMetaType::fromType<QVariantMap>()) {
        return result;
    }
    result.values = values.toMap();
    result.error.clear();
    if (reply.arguments().size() >= 2) {
        result.metadata = unwrapDbusValue(reply.arguments().at(1)).toList();
    }
    result.ok = true;
    return result;
}

bool LotusDBusClient::sendRawConfig(const QString& uri, const QVariantMap& payload) {
    if (!isConnected()) {
        return false;
    }

    const QVariant     prepared = prepareDbusValue(payload);
    const QDBusVariant wrapped(prepared);
    const QDBusMessage reply = iface_->call(QStringLiteral("SetConfig"), uri, QVariant::fromValue(wrapped));
    if (reply.type() == QDBusMessage::ErrorMessage) {
        const QDBusError err(reply);
        qWarning() << "Fcitx5 SetConfig error for" << uri << ":" << err.name();
        markDisconnectedIfServiceLost(err);
        return false;
    }
    return reply.type() == QDBusMessage::ReplyMessage;
}

LotusDBusClient::ConfigData LotusDBusClient::getConfig() {
    return fetchRawConfig(kAddonConfig);
}

bool LotusDBusClient::setConfig(const QVariantMap& values) {
    return sendRawConfig(kAddonConfig, values);
}

bool LotusDBusClient::saveValues(const QVariantMap& updates) {
    ConfigData current = getConfig();
    if (!current.ok) {
        return false;
    }
    for (auto it = updates.cbegin(); it != updates.cend(); ++it) {
        current.values.insert(it.key(), it.value());
    }
    return setConfig(current.values);
}

LotusDBusClient::ListData LotusDBusClient::getSubConfigList(const QString& subPath, const QString& rootKey) {
    const ConfigData data = fetchRawConfig(kAddonConfig + QLatin1Char('/') + subPath);
    if (!data.ok) {
        return {false, {}, data.error};
    }
    // Fcitx may omit the root key for an empty subconfiguration.
    if (data.values.isEmpty()) {
        return {true, {}, {}};
    }
    const QVariant root = data.values.value(rootKey);
    QVariantList   items;
    // Empty RawConfig leaves can also arrive as an empty string.
    if (root.metaType() == QMetaType::fromType<QString>() && root.toString().isEmpty()) {
        return {true, {}, {}};
    }
    if (root.metaType() == QMetaType::fromType<QVariantList>()) {
        items = root.toList();
    } else if (root.metaType() == QMetaType::fromType<QVariantMap>()) {
        const QVariantMap indexed = root.toMap();
        for (qsizetype i = 0; i < indexed.size(); ++i) {
            items.append(indexed.value(QString::number(i)));
        }
    } else {
        return {false, {}, QStringLiteral("Invalid list")};
    }
    for (const QVariant& item : std::as_const(items)) {
        const auto fields = item.toMap();
        const bool rule   = rootKey == QLatin1String("Rules");
        if (fields.value(rule ? QStringLiteral("App") : QStringLiteral("Key")).toString().trimmed().isEmpty() ||
            !fields.contains(rule ? QStringLiteral("Mode") : QStringLiteral("Value"))) {
            return {false, {}, QStringLiteral("Invalid list entry")};
        }
    }
    return {true, items, {}};
}

bool LotusDBusClient::setSubConfigList(const QString& subPath, const QString& rootKey, const QVariantList& items) {
    QVariantMap indexed;
    for (int i = 0; i < items.size(); ++i) {
        indexed.insert(QString::number(i), items.at(i));
    }
    QVariantMap payload;
    payload.insert(rootKey, indexed);
    return sendRawConfig(kAddonConfig + QLatin1Char('/') + subPath, payload);
}
