// SPDX-License-Identifier: GPL-3.0-or-later
/** @file OverviewPage.qml
 *  @brief Read-only session and delivery information.
 */

import QtQuick
import QtQuick.Layouts
import DCommon.Common
import DCommon.Widgets
import "../components"

SettingsPage {
    id: root
    readonly property var status: Backend.runtimeStatus
    readonly property string unknown: I18n.tr("No data yet")
    readonly property string unavailable: I18n.tr("Unavailable")
    readonly property string available: I18n.tr("Available")

    function modeLabel(mode) {
        const options = Backend.getAppModeOptions();
        for (const option of options) {
            if (option.value === mode)
                return option.label;
        }
        return unknown;
    }

    function reasonLabel(value) {
        switch (value) {
        case "manual": return I18n.tr("Manual selection")
        case "unavailable": return I18n.tr("The requested input method is unavailable.")
        case "deferred": return I18n.tr("Waiting for the current word or replacement to finish.")
        case "stable": return I18n.tr("Previously stable in this session")
        case "client-preedit": return I18n.tr("The application supports preedit.")
        case "surrounding": return I18n.tr("The application supports surrounding text.")
        case "verified": return I18n.tr("Verified delivery method")
        case "panel-preedit": return I18n.tr("Preedit in the input panel")
        case "passthrough": return I18n.tr("Keys pass through unchanged.")
        default: return ""
        }
    }

    function deliveryLabel(value) {
        switch (value) {
        case "uinput": return "uinput";
        case "apphook": return "AppHook";
        case "wayland": return "Wayland";
        case "x11": return "X11";
        case "surrounding": return I18n.tr("Surrounding Text");
        default: return unknown;
        }
    }

    Timer {
        interval: 3000
        repeat: true
        triggeredOnStart: true
        running: root.visible && !Backend.fcitxOffline
        onTriggered: Backend.pollStatus()
    }

    SectionHeader {
        title: I18n.tr("Session")
        DButton {
            text: I18n.tr("Refresh")
            iconName: "refresh"
            variant: "tonal"
            buttonHeight: Style.buttonHeightXS
            onClicked: Backend.refreshStatus()
        }
    }

    DCard {
        Layout.fillWidth: true
        pad: Style.spacingXS
        ColumnLayout {
            width: parent.width
            spacing: Style.spacingXXS
            SettingRow {
                title: "Fcitx5"
                subtitle: root.status.fcitx === undefined ? root.unknown
                          : root.status.fcitx ? I18n.tr("Running") : I18n.tr("Stopped")
                showSeparator: true
            }
            SettingRow {
                title: I18n.tr("Lotus addon")
                subtitle: Backend.fcitxOffline ? root.unavailable : root.available
                showSeparator: true
            }
            SettingRow {
                title: I18n.tr("Display session")
                subtitle: root.status.session || root.unknown
            }
        }
    }

    SectionHeader { title: I18n.tr("Text replacement") }

    DCard {
        Layout.fillWidth: true
        pad: Style.spacingXS
        ColumnLayout {
            width: parent.width
            spacing: Style.spacingXXS
            SettingRow {
                title: I18n.tr("Selected mode")
                subtitle: root.status.autoMode === true ? I18n.tr("Automatic")
                          : root.status.selectedMode !== undefined ? root.modeLabel(root.status.selectedMode)
                          : !Backend.fcitxOffline && root.status.savedMode ? root.status.savedMode : root.unknown
                showSeparator: true
            }
            SettingRow {
                title: I18n.tr("Active mode")
                subtitle: root.modeLabel(root.status.activeMode)
                showSeparator: true
            }
            SettingRow {
                title: I18n.tr("Mode selection reason")
                subtitle: root.reasonLabel(root.status.reason)
                visible: subtitle.length > 0
                showSeparator: true
            }
            SettingRow {
                title: I18n.tr("Last replacement method")
                subtitle: root.deliveryLabel(root.status.backend)
                showSeparator: true
            }
            SettingRow {
                title: "uinput"
                subtitle: root.status.uinputAvailable === undefined ? root.unknown
                          : !root.status.uinputAvailable ? root.unavailable
                          : root.status.backend === "uinput" ? I18n.tr("Used for the last replacement") : root.available
            }
        }
    }
}
