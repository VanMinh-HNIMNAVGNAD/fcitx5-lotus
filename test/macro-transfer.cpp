// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file macro-transfer.cpp
 * @brief Check both interchange formats and all conflict policies without writing through D-Bus.
 */
#include "settings_backend.h"
#include "test-utils.h"

#include <QFile>
#include <QUrl>

void testMacroTransfer(SettingsBackend& backend, const QString& directory) {
    const auto key   = QStringLiteral(";mail");
    const auto text  = QStringLiteral(" Việt, \"Nam\"\nDòng hai 😀 ");
    const auto app   = QStringLiteral("test-editor");
    const auto group = QStringLiteral("Nhóm, \"A\"");
    for (const auto* suffix : {"csv", "json"}) {
        const auto path = directory + QStringLiteral("/macros.") + QLatin1String(suffix);
        const auto url  = QUrl::fromLocalFile(path).toString();
        backend.upsertScopedMacro({}, {}, key, text, group, app);
        backend.upsertMacro({}, key, QStringLiteral("Global"));
        const auto original = backend.macros();
        check("export staged macros", backend.exportMacros(url));
        backend.cancelAll();
        const auto base = backend.macros();
        check("preview before staging", backend.previewMacroImport(url, QStringLiteral("skip")).value(QStringLiteral("valid")).toBool() && backend.macros() == base);
        check("exact round trip", backend.applyMacroImport() && backend.macros() == original);
        backend.upsertScopedMacro(key, app, key, QStringLiteral("Old"), {}, app);
        const auto old = backend.macros();
        for (const auto& policy : {QStringLiteral("skip"), QStringLiteral("replace"), QStringLiteral("keep")}) {
            backend.cancelAll();
            backend.upsertMacro({}, key, QStringLiteral("Global"));
            backend.upsertScopedMacro({}, {}, key, QStringLiteral("Old"), {}, app);
            const auto preview = backend.previewMacroImport(url, policy);
            check("preview does not change draft", preview.value(QStringLiteral("changes")).toList().size() == 2 && backend.macros() == old);
            check("apply preview", backend.applyMacroImport());
            if (policy == QLatin1String("keep")) {
                check("keep both scopes", backend.macros().size() == 4 && backend.macros().last().toMap().value(QStringLiteral("key")).toString() == QLatin1String(";mail2"));
            } else {
                check("skip or replace", backend.macros() == (policy == QLatin1String("skip") ? old : original));
            }
        }
        backend.previewMacroImport(url, QStringLiteral("replace"));
        backend.cancelMacroImport();
        check("cancel prevents apply", !backend.applyMacroImport());
        backend.previewMacroImport(url, QStringLiteral("replace"));
        backend.upsertMacro({}, QStringLiteral("changed"), QStringLiteral("stale"));
        check("reject stale preview", !backend.applyMacroImport());
        const auto before = backend.macros();
        QFile      file(path);
        const auto bad = QLatin1String(suffix) == QLatin1String("csv") ? QByteArray("key,value\na,one\nb,\"open") : QByteArray("[\n{\"key\":\"a\",\"value\":\"one\"},\n{}]");
        check("write invalid fixture", file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bad) == bad.size());
        file.close();
        const auto result = backend.previewMacroImport(url, QStringLiteral("replace"));
        check("invalid row reported", !result.value(QStringLiteral("valid")).toBool() && result.value(QStringLiteral("error")).toString().contains(QLatin1Char('3')));
        check("invalid data is atomic", !backend.applyMacroImport() && backend.macros() == before);
        backend.cancelAll();
    }
}
