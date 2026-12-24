// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import DCommon.Common
import DCommon.Widgets

DCard {
    id: panel
    objectName: "deliveryDiagnostics"
    Layout.fillWidth: true
    pad: Style.spacingM

    readonly property var client: typeof Backend !== "undefined" ? Backend : null
    readonly property bool supported: !!client && typeof client.readDiagnostics === "function"
                                      && typeof client.clearDiagnostics === "function"
                                      && typeof client.exportDiagnostics === "function"
    property string preview: ""
    property var snapshot: null
    property string notice: ""
    property bool failed: false

    function refresh() {
        panel.preview = ""
        panel.snapshot = null
        panel.failed = true
        panel.notice = I18n.tr("Session statistics are unavailable.")
        if (!panel.supported)
            return
        const text = panel.client.readDiagnostics()
        if (!text)
            return
        try {
            const data = JSON.parse(text)
            if (data.version !== 1 || !Array.isArray(data.routes))
                return
            panel.snapshot = data
            panel.preview = text
            panel.notice = ""
            panel.failed = false
        } catch (error) {
            panel.snapshot = null
        }
    }

    function clearSession() {
        panel.failed = !panel.supported || !panel.client.clearDiagnostics()
        if (!panel.failed) {
            panel.preview = ""
            panel.snapshot = null
        }
        panel.notice = panel.failed ? I18n.tr("Could not clear session statistics.") : I18n.tr("Session statistics cleared.")
    }

    function savePreview(url) {
        panel.failed = !panel.supported || !panel.preview || !panel.client.exportDiagnostics(url, panel.preview)
        panel.notice = panel.failed ? I18n.tr("Could not save the preview.") : I18n.tr("Preview saved.")
    }

    FileDialog {
        id: saveDialog
        title: I18n.tr("Save session statistics")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["JSON (*.json)", I18n.tr("All Files (*)")]
        onAccepted: panel.savePreview(selectedFile.toString())
    }

    ColumnLayout {
        width: parent.width
        spacing: Style.spacingS

        StyledText {
            Layout.fillWidth: true
            text: I18n.tr("Text replacement statistics")
            font.pixelSize: Style.fontSizeMedium
            font.weight: Style.fontWeightMedium
        }

        StyledText {
            Layout.fillWidth: true
            text: panel.supported ? I18n.tr("Only session totals and timings are collected. The exported file contains exactly the JSON shown below.")
                                  : I18n.tr("Session statistics are unavailable.")
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
            wrapMode: Text.WordWrap
        }

        StyledText {
            Layout.fillWidth: true
            visible: panel.snapshot !== null
            text: panel.snapshot ? I18n.tr("%1 replacements · %2 missing replies · %3 dropped keys")
                                      .arg(panel.snapshot.replacements).arg(panel.snapshot.missingAck).arg(panel.snapshot.droppedKeys) : ""
            wrapMode: Text.WordWrap
            color: Style.surfaceText
        }

        DTextEdit {
            objectName: "deliveryPreview"
            Layout.fillWidth: true
            Layout.preferredHeight: 190
            visible: panel.preview.length > 0
            readOnly: true
            text: panel.preview
            font.family: Style.fontFor("mono")
            font.pixelSize: Style.fontSizeSmall
        }

        Flow {
            Layout.fillWidth: true
            visible: panel.supported
            spacing: Style.spacingS

            DButton {
                text: I18n.tr("Preview statistics")
                variant: "tonal"
                onClicked: panel.refresh()
            }
            DButton {
                text: I18n.tr("Export…")
                iconName: "save"
                enabled: panel.preview.length > 0
                onClicked: saveDialog.open()
            }
            DButton {
                text: I18n.tr("Clear")
                variant: "outlined"
                danger: true
                enabled: panel.preview.length > 0
                onClicked: panel.clearSession()
            }
        }

        StyledText {
            Layout.fillWidth: true
            visible: panel.notice.length > 0
            text: panel.notice
            font.pixelSize: Style.fontSizeSmall
            color: panel.failed ? Style.error : Style.primary
            wrapMode: Text.WordWrap
        }
    }
}
