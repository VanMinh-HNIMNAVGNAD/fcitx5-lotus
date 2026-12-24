// SPDX-License-Identifier: GPL-3.0-or-later
/** @file MacroTransferDialog.qml
 *  @brief Preview every incoming macro before replacing the staged list.
 */
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import DCommon.Common
import DCommon.Widgets
import "../components"

OverlayDialog {
    id: root
    maximumWidth: 600
    maximumHeight: 570
    title: I18n.tr("Import macros")
    acceptEnabled: false
    property string policy: "skip"
    property string sourceFile: ""
    property var preview: ({})
    readonly property var formats: ["JSON (*.json)", "CSV (*.csv)"]

    function chooseImport() { source.open() }
    function chooseExport() { destination.open() }

    function describe(row) {
        if (!row || !row.key)
            return ""
        return [row.app || I18n.tr("All applications"), row.group, row.key].filter(Boolean).join(" · ") + "\n" + row.value
    }

    function actionLabel(action) {
        switch (action) {
        case "add": return I18n.tr("Add")
        case "keep": return I18n.tr("Keep both")
        case "replace": return I18n.tr("Replace")
        default: return I18n.tr("Skip")
        }
    }

    onOpenedChanged: {
        if (!opened) {
            Backend.cancelMacroImport()
            preview = ({})
        }
    }

    FileDialog {
        id: source
        title: root.title
        fileMode: FileDialog.OpenFile
        nameFilters: root.formats
        onAccepted: {
            root.policy = "skip"
            root.sourceFile = selectedFile.toString()
            root.preview = Backend.previewMacroImport(root.sourceFile, root.policy)
            root.open()
        }
    }

    FileDialog {
        id: destination
        title: I18n.tr("Export macros")
        fileMode: FileDialog.SaveFile
        nameFilters: root.formats
        defaultSuffix: selectedNameFilter.index === 1 ? "csv" : "json"
        onAccepted: Backend.exportMacros(selectedFile.toString())
    }

    ColumnLayout {
        width: parent.width
        spacing: Style.spacingS

        StyledText {
            Layout.fillWidth: true
            text: root.preview.valid ? I18n.tr("Duplicate keys in the same application") : String(root.preview.error || "")
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }

        DDropdown {
            visible: !!root.preview.valid
            options: [I18n.tr("Skip incoming duplicates"), I18n.tr("Keep both with a numeric suffix"), I18n.tr("Replace existing macros")]
            optionValues: ["skip", "keep", "replace"]
            currentValue: root.policy
            dropdownWidth: Math.min(340, parent.width)
            onValueChanged: value => {
                root.policy = value
                root.preview = Backend.previewMacroImport(root.sourceFile, value)
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(300, contentHeight)
            clip: true
            spacing: Style.spacingS
            model: root.preview.changes || []
            delegate: ColumnLayout {
                required property var modelData
                width: ListView.view.width
                spacing: Style.spacingXS
                StyledText {
                    Layout.fillWidth: true
                    text: root.actionLabel(parent.modelData.action)
                    color: Style.primary
                }
                StyledText {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: root.describe(parent.modelData.before)
                    color: Style.surfaceVariantText
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                StyledText {
                    Layout.fillWidth: true
                    text: root.describe(parent.modelData.after)
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    actions: [
        DButton {
            text: I18n.tr("Cancel")
            variant: "text"
            onClicked: root.close()
        },
        DButton {
            text: I18n.tr("Add to draft")
            enabled: !!root.preview.valid && root.preview.changes.length > 0
            onClicked: {
                Backend.applyMacroImport()
                root.close()
            }
        }
    ]
}
