// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file settings-status.cpp
 * @brief Exercise the optional status API on the isolated Settings test bus.
 */
#include "settings_backend.h"
#include "test-utils.h"

#include <QDBusConnection>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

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

        QJsonObject study;
        bool        cleared = false;

      public Q_SLOTS:
        [[nodiscard]] QString GetDiagnostics() const {
            const auto base = QByteArrayLiteral(R"({"version":1,"replacements":0,"completed":0,"sentOnly":0,"timeouts":0,"missingAck":0,"uncertain":0,"rejected":0,)"
                                                R"("cancelled":0,"switches":0,"droppedKeys":0,"overflows":0,"queuePeak":0,"untrusted":"SECRET_MARKER",)"
                                                R"("routes":[{"backend":"uinput","acks":0,"sentOnly":0,"timeouts":0,"rejected":0,"uncertain":0,"cancelled":0,)"
                                                R"("medianUs":null,"p95Us":null,"sendMedianUs":null,"sendP95Us":null,"extra":"SECRET_MARKER"}]})");
            if (study.isEmpty()) {
                return QString::fromUtf8(base);
            }
            auto root = QJsonDocument::fromJson(base).object();
            root.insert(QStringLiteral("postDelayStudy"), study);
            return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
        }
        bool ClearDiagnostics() {
            cleared = true;
            return true;
        }
        [[nodiscard]] QVariantMap GetStatus() const {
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
    const QTemporaryDir directory;
    if (!check("diagnostics test directory", directory.isValid())) {
        return;
    }
    const auto onBus   = [&controller](auto fn) { return QMetaObject::invokeMethod(&controller, fn, Qt::BlockingQueuedConnection); };
    const auto busName = QStringLiteral("mock-fcitx-conn");
    auto       bus     = QDBusConnection(busName);
    const auto flag    = QStringLiteral("uinputAvailable");
    poll(backend);
    check("legacy addon still configurable", !backend.fcitxOffline() && !backend.runtimeStatus().contains(flag));

    check("no diagnostics on legacy addon", backend.readDiagnostics().isEmpty() && !backend.clearDiagnostics());
    std::unique_ptr<MockStatus> status;
    bool                        registered = false;
    onBus([&] {
        status     = std::make_unique<MockStatus>();
        registered = bus.registerObject(kPath, status.get(), QDBusConnection::ExportAllSlots) && bus.registerService(kService);
    });
    check("mock status service", registered);
    backend.setValue(QStringLiteral("ModernStyle"), false);
    poll(backend);
    const auto snapshot = backend.runtimeStatus();
    check("false and off are known",
          snapshot.contains(flag) && !snapshot.value(flag).toBool() && snapshot.contains(QStringLiteral("activeMode")) &&
              snapshot.value(QStringLiteral("activeMode")).toInt() == 0 && snapshot.value(QStringLiteral("selectedMode")).toInt() == 5 &&
              snapshot.contains(QStringLiteral("autoMode")));
    const auto preview = backend.readDiagnostics();
    const auto path    = directory.path() + QStringLiteral("/diagnostics.json");
    const auto url     = QUrl::fromLocalFile(path).toString();
    check("filtered counters", preview.contains(QLatin1String("uinput")) && !preview.contains(QLatin1String("SECRET_MARKER")));
    check("reject altered preview", !backend.exportDiagnostics(url, preview + QStringLiteral("SECRET_MARKER")));
    check("export preview", backend.exportDiagnostics(url, preview));
    QFile file(path);
    check("export matches preview", file.open(QIODevice::ReadOnly) && file.readAll() == preview.toUtf8());
    check("clear diagnostics", backend.clearDiagnostics() && !backend.exportDiagnostics(url, preview));
    const auto studyKey = QStringLiteral("postDelayStudy");
    check("study omitted on older versions", !preview.contains(studyKey));
    const QJsonObject totals{
        {QStringLiteral("samples"), 0},
        {QStringLiteral("postDelayMsTotal"), 12},
        {QStringLiteral("proposedMsTotal"), 10},
        {QStringLiteral("echoGapMsTotal"), 8},
        {QStringLiteral("backspaceIntervalMsTotal"), 6},
        {QStringLiteral("commitIntervalMsTotal"), 4},
        {QStringLiteral("completionUsTotal"), 9000},
    };
    onBus([&] {
        status->study = totals;
        status->study.insert(QStringLiteral("extra"), QStringLiteral("SECRET_MARKER"));
    });
    const auto withStudy = backend.readDiagnostics();
    check("only seven study counters",
          !withStudy.contains(QLatin1String("SECRET_MARKER")) && QJsonDocument::fromJson(withStudy.toUtf8()).object().value(studyKey).toObject() == totals);
    for (const auto& key : totals.keys()) {
        onBus([&] {
            status->study = totals;
            status->study.remove(key);
        });
        check("missing study counter preserves base preview", backend.readDiagnostics() == preview);
    }
    for (const auto& invalid : {QJsonValue(-1), QJsonValue(0.5), QJsonValue(false), QJsonValue(QStringLiteral("1")), QJsonValue(QJsonValue::Null)}) {
        onBus([&] {
            status->study = totals;
            status->study.insert(QStringLiteral("samples"), invalid);
        });
        check("malformed study preserves base preview", backend.readDiagnostics() == preview);
    }
    onBus([&] {
        check("clear reached service", status->cleared);
        status->fields.remove(flag);
        status->fields.insert(QStringLiteral("backend"), QStringLiteral("uinput"));
        status->fields.insert(QStringLiteral("activeMode"), QStringLiteral("5"));
        status->fields.insert(QStringLiteral("reason"), QStringLiteral("reject"));
        status->fields.insert(QStringLiteral("secret"), QStringLiteral("reject"));
    });
    poll(backend);
    check("unknown reason hidden", !backend.runtimeStatus().contains(QStringLiteral("reason")));
    check("missing field does not retain stale false", !backend.runtimeStatus().contains(flag));
    check("wrong types and unknown fields are ignored",
          !backend.runtimeStatus().contains(QStringLiteral("activeMode")) && !backend.runtimeStatus().contains(QStringLiteral("secret")) &&
              backend.runtimeStatus().value(QStringLiteral("backend")).toString() == QLatin1String("uinput"));
    onBus([&] { status->fields.insert(QStringLiteral("version"), 2U); });
    poll(backend);
    check("unsupported version", !backend.runtimeStatus().contains(QStringLiteral("backend")));
    onBus([&] {
        status->fields.insert(QStringLiteral("version"), 1U);
        status->fields.insert(flag, true);
        status->fields.insert(QStringLiteral("reason"), QStringLiteral("deferred"));
    });
    poll(backend);
    check("recovered status", backend.runtimeStatus().value(flag).toBool() && backend.runtimeStatus().value(QStringLiteral("reason")).toString() == QLatin1String("deferred"));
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
