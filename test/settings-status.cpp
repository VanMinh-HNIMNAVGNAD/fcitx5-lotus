// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file settings-status.cpp
 * @brief Exercise the optional status API on the isolated Settings test bus.
 */
#include "settings_backend.h"
#include "test-utils.h"

#include <QDBusConnection>
#include <QEventLoop>
#include <QTimer>

namespace {
    const auto kService = QStringLiteral("org.fcitx.Fcitx5.Lotus");
    const auto kPath    = QStringLiteral("/org/fcitx/Fcitx5/Lotus");

    class MockStatus final : public QObject {
        Q_OBJECT
        Q_CLASSINFO("D-Bus Interface", "org.fcitx.Fcitx5.Lotus1")
      public:
        QVariantMap fields{
            {QStringLiteral("version"), 1U},
            {QStringLiteral("selectedMode"), 5},
            {QStringLiteral("activeMode"), 0},
            {QStringLiteral("backend"), QStringLiteral("none")},
            {QStringLiteral("uinputAvailable"), false},
            {QStringLiteral("reason"), QStringLiteral("unavailable")},
            {QStringLiteral("autoMode"), false},
        };

      public Q_SLOTS:
        QVariantMap GetStatus() const {
            return fields;
        }
    };

    void poll(SettingsBackend& backend) {
        QEventLoop loop;
        QObject::connect(&backend, &SettingsBackend::statusPollFinished, &loop, &QEventLoop::quit);
        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        timeout.start(3000);
        backend.pollStatus();
        loop.exec();
        check("status poll completed", timeout.isActive());
    }
} // namespace

/** @brief Register a transient mock in the test controller thread, then remove it. */
void testSettingsStatus(SettingsBackend& backend, QObject& controller) {
    const auto onBus = [&controller](auto fn) { return QMetaObject::invokeMethod(&controller, fn, Qt::BlockingQueuedConnection); };
    const auto busName = QStringLiteral("mock-fcitx-conn");
    auto       bus     = QDBusConnection(busName);
    const auto flag    = QStringLiteral("uinputAvailable");
    poll(backend);
    check("legacy addon still configurable", !backend.fcitxOffline() && !backend.runtimeStatus().contains(flag));

    std::unique_ptr<MockStatus> status;
    bool registered = false;
    onBus([&] {
        status     = std::make_unique<MockStatus>();
        registered = bus.registerObject(kPath, status.get(), QDBusConnection::ExportAllSlots) && bus.registerService(kService);
    });
    check("mock status service", registered);
    backend.setValue(QStringLiteral("ModernStyle"), false);
    poll(backend);
    const auto snapshot = backend.runtimeStatus();
    check("false and off are known", snapshot.contains(flag) && !snapshot.value(flag).toBool() && snapshot.contains(QStringLiteral("activeMode")) && snapshot.value(QStringLiteral("activeMode")).toInt() == 0 &&
              snapshot.value(QStringLiteral("selectedMode")).toInt() == 5 && snapshot.contains(QStringLiteral("autoMode")));
    onBus([&] {
        status->fields.remove(flag);
        status->fields.insert(QStringLiteral("backend"), QStringLiteral("uinput"));
        status->fields.insert(QStringLiteral("activeMode"), QStringLiteral("5"));
        status->fields.insert(QStringLiteral("secret"), QStringLiteral("reject"));
    });
    poll(backend);
    check("missing field does not retain stale false", !backend.runtimeStatus().contains(flag));
    check("wrong types and unknown fields are ignored", !backend.runtimeStatus().contains(QStringLiteral("activeMode")) &&
              !backend.runtimeStatus().contains(QStringLiteral("secret")) && backend.runtimeStatus().value(QStringLiteral("backend")).toString() == QLatin1String("uinput"));
    onBus([&] { status->fields.insert(QStringLiteral("version"), 2U); });
    poll(backend);
    check("unsupported version", !backend.runtimeStatus().contains(QStringLiteral("backend")));
    onBus([&] {
        status->fields.insert(QStringLiteral("version"), 1U);
        status->fields.insert(flag, true);
    });
    poll(backend);
    check("recovered status", backend.runtimeStatus().value(flag).toBool());
    onBus([&] {
        bus.unregisterService(kService);
        bus.unregisterObject(kPath);
        status.reset();
    });
    poll(backend);
    check("stopped service clears status", !backend.runtimeStatus().contains(flag));
    check("polling preserves drafts", backend.hasUnsavedChanges() && !backend.values().value(QStringLiteral("ModernStyle")).toBool());
    backend.cancelAll();
}

#include "settings-status.moc"
