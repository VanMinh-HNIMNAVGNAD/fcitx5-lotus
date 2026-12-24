// SPDX-License-Identifier: GPL-3.0-or-later
/** @file ProfilesPage.qml
 *  @brief Local profile snapshots, comparison and interrupted-switch recovery.
 */
import QtQuick
import QtQuick.Layouts
import DCommon.Common
import DCommon.Widgets
import "../components"

Item {
    id: root
    property string sourceName: ""
    property string operation: "create"
    property var review: ({})

    function edit(action, name) {
        operation = action
        sourceName = name
        profileName.text = action === "rename" ? name : ""
        macros.checked = false
        dictionary.checked = false
        keymaps.checked = false
        editor.open()
        profileName.forceActiveFocus()
    }

    function compare(name) {
        sourceName = name
        review = Backend.previewProfile(name)
        comparison.open()
    }

    SettingsPage {
        DCard {
            Layout.fillWidth: true
            visible: Backend.profileRecoveryPending
            SettingRow {
                width: parent.width
                title: I18n.tr("Unfinished profile switch")
                subtitle: I18n.tr("Review the previous settings before restoring them.")
                DButton {
                    text: I18n.tr("Review")
                    onClicked: root.compare("")
                }
            }
        }

        SectionHeader {
            title: I18n.tr("Saved profiles")
            DButton {
                text: I18n.tr("Create profile")
                variant: "tonal"
                enabled: !Backend.profileRecoveryPending && !Backend.fcitxOffline
                onClicked: root.edit("create", "")
            }
        }

        StyledText {
            Layout.fillWidth: true
            text: I18n.tr("Profiles store saved settings and application rules. Include macros, the dictionary or the keymap only when needed.")
            wrapMode: Text.Wrap
            color: Style.surfaceVariantText
        }

        Repeater {
            model: Backend.profileNames
            delegate: DCard {
                id: card
                required property string modelData
                Layout.fillWidth: true
                ColumnLayout {
                    width: parent.width
                    spacing: Style.spacingS
                    StyledText {
                        Layout.fillWidth: true
                        text: card.modelData
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        font.weight: Style.fontWeightMedium
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Style.spacingXS
                        DButton {
                            text: I18n.tr("Compare")
                            enabled: !Backend.profileRecoveryPending && !Backend.fcitxOffline
                            onClicked: root.compare(card.modelData)
                        }
                        DButton {
                            text: I18n.tr("Duplicate")
                            variant: "tonal"
                            onClicked: root.edit("clone", card.modelData)
                        }
                        DButton {
                            text: I18n.tr("Rename")
                            variant: "text"
                            onClicked: root.edit("rename", card.modelData)
                        }
                    }
                }
            }
        }
    }

    OverlayDialog {
        id: editor
        title: root.operation === "create" ? I18n.tr("Create profile")
               : root.operation === "clone" ? I18n.tr("Duplicate") : I18n.tr("Rename")
        maximumWidth: 480
        maximumHeight: 540
        acceptEnabled: false
        DTextField {
            id: profileName
            width: parent.width
            labelText: I18n.tr("Profile name")
            placeholderText: I18n.tr("Writing or Programming")
        }
        ColumnLayout {
            width: parent.width
            visible: root.operation === "create"
            SettingRow {
                title: I18n.tr("Macros")
                DToggle { id: macros; hideText: true; onToggled: val => checked = val }
            }
            SettingRow {
                title: I18n.tr("Custom Dictionary")
                DToggle { id: dictionary; hideText: true; onToggled: val => checked = val }
            }
            SettingRow {
                title: I18n.tr("Custom Keymap")
                DToggle { id: keymaps; hideText: true; onToggled: val => checked = val }
            }
        }
        actions: [
            DButton {
                text: I18n.tr("Cancel")
                variant: "text"
                onClicked: editor.close()
            },
            DButton {
                text: I18n.tr("Save")
                enabled: profileName.text.trim().length > 0
                onClicked: {
                    const name = profileName.text.trim()
                    const options = { macros: macros.checked, dictionary: dictionary.checked, keymaps: keymaps.checked }
                    const ok = root.operation === "create" ? Backend.createProfile(name, options)
                             : root.operation === "rename" ? Backend.renameProfile(root.sourceName, name)
                             : Backend.cloneProfile(root.sourceName, name)
                    if (ok)
                        editor.close()
                }
            }
        ]
    }

    OverlayDialog {
        id: comparison
        title: I18n.tr("Review changes")
        maximumWidth: 580
        maximumHeight: 560
        acceptEnabled: false
        onOpenedChanged: {
            if (!opened) {
                Backend.cancelProfile()
                root.review = ({})
            }
        }
        StyledText {
            width: parent.width
            text: root.sourceName || I18n.tr("Restore previous settings")
            textFormat: Text.PlainText
            font.weight: Style.fontWeightMedium
            wrapMode: Text.Wrap
        }
        StyledText {
            width: parent.width
            textFormat: Text.PlainText
            text: root.review.error || (root.review.changes || []).join("\n") || I18n.tr("No differences")
            wrapMode: Text.Wrap
        }
        actions: [
            DButton {
                text: I18n.tr("Cancel")
                variant: "text"
                onClicked: comparison.close()
            },
            DButton {
                text: root.sourceName ? I18n.tr("Apply profile") : I18n.tr("Restore previous settings")
                enabled: !!root.review.valid
                onClicked: {
                    Backend.applyProfile()
                    comparison.close()
                }
            }
        ]
    }
}
