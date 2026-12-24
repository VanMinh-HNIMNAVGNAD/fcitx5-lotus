// SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import DCommon.Common
import DCommon.Widgets
import "../components"

SettingsPage {
    id: root

    function boolVal(key, fallback) {
        const v = Backend.values[key];
        if (v === undefined || v === null)
            return fallback;
        if (typeof v === "boolean")
            return v;
        return String(v).toLowerCase() === "true";
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Style.spacingS

        SectionHeader {
            title: I18n.tr("Typing test")
            sectionId: ""
        }

        DCard {
            Layout.fillWidth: true
            pad: Style.spacingM

            ColumnLayout {
                width: parent.width
                spacing: Style.spacingS
                readonly property var preview: {
                    const draft = Backend.values
                    return Backend.previewTypingForApp(sample.text, method.currentValue, sampleApp.text)
                }

                StyledText {
                    Layout.fillWidth: true
                    text: I18n.tr("Preview the typing algorithm with your current settings. No keys are sent to other applications.")
                    color: Style.onSurfaceVariant
                    font.pixelSize: Style.fontSizeSmall
                }

                RowLayout {
                    Layout.fillWidth: true
                    DDropdown {
                        id: method
                        options: ["Telex", "VNI"]
                        dropdownWidth: 118
                        currentValue: Backend.values.InputMethod === "VNI" ? "VNI" : "Telex"
                        onValueChanged: value => currentValue = value
                    }
                    DButton {
                        text: I18n.tr("Clear")
                        variant: "text"
                        enabled: sample.text.length > 0
                        onClicked: sample.clear()
                    }
                }

                DTextField {
                    id: sampleApp
                    Layout.fillWidth: true
                    placeholderText: I18n.tr("Application ID for preview (optional)")
                    maximumLength: 256
                }

                DTextField {
                    id: sample
                    Layout.fillWidth: true
                    maximumLength: 256
                    placeholderText: I18n.tr("Enter raw keys or paste a sample")
                }

                StyledText {
                    Layout.fillWidth: true
                    text: I18n.tr("Composing") + "  " + (parent.preview.preedit || "—")
                    color: Style.primary
                    wrapMode: Text.Wrap
                }
                StyledText {
                    Layout.fillWidth: true
                    text: I18n.tr("Committed") + "  " + (parent.preview.committed || "—")
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: Backend.values.DeveloperMode !== undefined
        spacing: Style.spacingS

        SectionHeader {
            title: I18n.tr("Developer Mode")
            sectionId: "developer"
        }

        DCard {
            Layout.fillWidth: true
            pad: Style.spacingM
            ColumnLayout {
                width: parent.width
                spacing: Style.spacingS

                SettingRow {
                    title: I18n.tr("Preserve code and addresses")
                    subtitle: I18n.tr("Keep URLs, email addresses, paths and identifiers intact while typing Vietnamese comments.")
                    DToggle {
                        hideText: true
                        checked: root.boolVal("DeveloperMode", false)
                        onToggled: val => Backend.setValue("DeveloperMode", val)
                    }
                }

                DTextField {
                    Layout.fillWidth: true
                    labelText: I18n.tr("Application IDs")
                    supportingText: I18n.tr("Separate IDs with commas. Leave blank for all applications.")
                    placeholderText: "code, org.kde.konsole"
                    text: Backend.values.DeveloperApps || ""
                    onTextEdited: Backend.setValue("DeveloperApps", text)
                }

                DTextField {
                    Layout.fillWidth: true
                    labelText: I18n.tr("Words to keep unchanged")
                    supportingText: I18n.tr("Separate words with commas. Letter case is preserved.")
                    text: Backend.values.DeveloperExceptions || ""
                    onTextEdited: Backend.setValue("DeveloperExceptions", text)
                }
            }
        }
    }

    // Spelling
    ColumnLayout {
        Layout.fillWidth: true
        spacing: Style.spacingS

        SectionHeader {
            title: I18n.tr("Spelling")
            sectionId: "spelling"
        }

        DCard {
            Layout.fillWidth: true
            pad: Style.spacingXS

            ColumnLayout {
                width: parent.width
                spacing: Style.spacingXXS

                SettingRow {
                    title: Backend.optionTitle("SpellCheck")
                    showSeparator: true

                    DToggle {
                        hideText: true
                        checked: root.boolVal("SpellCheck", Boolean(Backend.optionDefault("SpellCheck")))
                        onToggled: val => Backend.setValue("SpellCheck", val)
                    }
                }

                SettingRow {
                    title: Backend.optionTitle("AutoNonVnRestore")
                    tooltipText: I18n.tr("Automatically revert the typed sequence if the resulting word is not in the dictionary.\nThis helps prevent accidental Vietnamese transformations on English words or mixed text.")
                    showSeparator: true

                    DToggle {
                        hideText: true
                        checked: root.boolVal("AutoNonVnRestore", Boolean(Backend.optionDefault("AutoNonVnRestore")))
                        onToggled: val => Backend.setValue("AutoNonVnRestore", val)
                    }
                }

                SettingRow {
                    title: Backend.optionTitle("DdFreeStyle")
                    tooltipText: I18n.tr("Allow dd to produce đ when Auto Restore Invalid Words is enabled.")

                    DToggle {
                        hideText: true
                        checked: root.boolVal("DdFreeStyle", Boolean(Backend.optionDefault("DdFreeStyle")))
                        onToggled: val => Backend.setValue("DdFreeStyle", val)
                    }
                }
            }
        }
    }

    // Tone & Punctuation
    ColumnLayout {
        Layout.fillWidth: true
        spacing: Style.spacingS

        SectionHeader {
            title: I18n.tr("Tone & Punctuation")
            sectionId: "tone_punctuation"
        }

        DCard {
            Layout.fillWidth: true
            pad: Style.spacingXS

            ColumnLayout {
                width: parent.width
                spacing: Style.spacingXXS

                SettingRow {
                    title: Backend.optionTitle("ModernStyle")
                    tooltipText: I18n.tr("Place tone marks on newer vowel positions (oà, uý instead of òa, úy).")
                    showSeparator: true

                    DToggle {
                        hideText: true
                        checked: root.boolVal("ModernStyle", Boolean(Backend.optionDefault("ModernStyle")))
                        onToggled: val => Backend.setValue("ModernStyle", val)
                    }
                }

                SettingRow {
                    title: Backend.optionTitle("FreeMarking")
                    tooltipText: I18n.tr("You can type tone marks at the end of the word or anywhere inside.")
                    showSeparator: true

                    DToggle {
                        hideText: true
                        checked: root.boolVal("FreeMarking", Boolean(Backend.optionDefault("FreeMarking")))
                        onToggled: val => Backend.setValue("FreeMarking", val)
                    }
                }

                SettingRow {
                    title: Backend.optionTitle("AutoCapitalizeAfterPunctuation")
                    tooltipText: I18n.tr("Capitalize the next word after sentence-ending punctuation (. ! ? Enter).")
                    showSeparator: true

                    DToggle {
                        hideText: true
                        checked: root.boolVal("AutoCapitalizeAfterPunctuation", Boolean(Backend.optionDefault("AutoCapitalizeAfterPunctuation")))
                        onToggled: val => Backend.setValue("AutoCapitalizeAfterPunctuation", val)
                    }
                }

                SettingRow {
                    title: Backend.optionTitle("DoubleSpaceToPeriod")
                    tooltipText: I18n.tr("Insert a period followed by a space when pressing Space twice.")
                    showSeparator: true

                    DToggle {
                        hideText: true
                        checked: root.boolVal("DoubleSpaceToPeriod", Boolean(Backend.optionDefault("DoubleSpaceToPeriod")))
                        onToggled: val => Backend.setValue("DoubleSpaceToPeriod", val)
                    }
                }

                SettingRow {
                    title: Backend.optionTitle("DoubleHyphenToEmDash")
                    tooltipText: I18n.tr("Transform -- into an em-dash (—).")

                    DToggle {
                        hideText: true
                        checked: root.boolVal("DoubleHyphenToEmDash", Boolean(Backend.optionDefault("DoubleHyphenToEmDash")))
                        onToggled: val => Backend.setValue("DoubleHyphenToEmDash", val)
                    }
                }
            }
        }
    }
}
