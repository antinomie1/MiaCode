pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import MiaCode.UI

AppDialog {
    id: panel
    objectName: "alphaEffectDialog"

    required property Item editorArea
    readonly property int columnWidth: 112
    readonly property var groups: {
        const groups = {
            speed: ["SV", "HS", "SPAWN", "SPAWNMODE", "DESTROY", "BOUNCE", "FAKE"],
            color: ["COLOR", "COLORV", "SIZE", "SIZEV", "ALPHA", "ALPHAV", "ANGLE", "ANGLEV", "JLINE", "TINT", "HUE"],
            light: ["INNERBRIGHTNESS", "OUTERBRIGHTNESS", "BRIGHTNESS", "VIGNETTE", "FLASH", "FADE", "BLOOM"],
            camera: ["ZOOM", "ROTATE", "MOVE", "SHAKE", "FLIP", "LENSDISTORT"],
            filters: [],
            captions: ["TEXT", "JUDGELINE", "JUDGELINEEXPAND", "SHOWJUDGETEXT", "SHOWJUDGEINFO",
                       "SHOWCOMBOINFO", "COMBODISPLAY"],
            media: ["PVOVERLAY", "AUDIO"]
        }
        for (const name of draft.names) {
            if (!Object.keys(groups).some(key => groups[key].includes(name)))
                groups.filters.push(name)
        }
        return groups
    }
    readonly property string group: Object.keys(groups).find(key => groups[key].includes(draft.name)) || "speed"
    readonly property real centerX: {
        const viewport = parent.width
        const left = editorArea.mapToItem(parent, 0, 0).x
        const right = left + editorArea.width
        // Borrow space from the sidebar before covering the preview.
        return right < viewport - margins ? Math.min(left + editorArea.width / 2, right - width / 2)
                                         : left + editorArea.width / 2
    }

    function begin(source, preview) {
        timer.stop()
        draft.begin(source, preview)
        open()
    }

    function choices(keys) {
        return keys.map(key => ({ value: key, label: qsTrId("effect." + key) }))
    }

    function choiceLabel(key, field) {
        if (!key) return qsTrId("effect.global")
        if (field === "progression") return qsTrId("effect." + key)
        switch (key) {
        case "True": return qsTrId("preferences.on")
        case "False": return qsTrId("preferences.off")
        case "Default": return qsTrId("dialog.preferences.theme.default")
        case "Center": return qsTrId("dialog.preferences.background.position.center")
        case "TopLeft": return qsTrId("dialog.preferences.background.position.left_top")
        case "Instant": case "Rewind": case "Once": case "CW": case "CCW":
        case "Fade": case "Typewriter": case "NULL":
            return qsTrId("effect.option." + key)
        default: return key
        }
    }

    anchors.centerIn: null
    x: Math.round(Math.max(margins, Math.min(centerX - width / 2, parent.width - width - margins)))
    y: Math.round((parent.height - height) / 2)
    dim: false
    preferredWidth: 436
    preferredHeight: Math.max(240, implicitHeight)
    title: (draft.editing ? qsTrId("effect.edit") : qsTrId("effect.insert"))
        + (draft.available ? "  ·  " + qsTrId("effect.beat").arg(draft.second.toFixed(3)) : "")
    onAboutToHide: {
        timer.stop()
        draft.cancel()
    }

    EffectDraft {
        id: draft
        objectName: "alphaEffectDraft"
        onInvalidated: panel.close()
        onCommandChanged: {
            if (raw.text !== draft.command && !raw.inputMethodComposing) {
                raw.text = draft.command
                if (!raw.activeFocus) raw.cursorPosition = 0
            }
        }
    }

    // Preview motion without changing the transport or starting the audio.
    Timer {
        id: timer
        property double startTime: 0
        interval: 16
        repeat: true
        onTriggered: draft.offset = (Date.now() - startTime) % 3000 / 1000 - 1
    }

    component FieldLabel: Text {
        Layout.preferredWidth: panel.columnWidth
        color: Theme.colors.text.secondary
        font.family: Theme.uiFont
        font.pixelSize: Theme.uiFontSize
        wrapMode: Text.WordWrap
    }

    body: ColumnLayout {
        spacing: Theme.settingsRowSpacing

        LabeledCombo {
            label: qsTrId("effect.category")
            labelWidth: panel.columnWidth
            comboObjectName: "effectCategory"
            enabled: draft.available
            options: panel.choices(Object.keys(panel.groups).filter(key => key !== "media" || panel.group === "media"))
            currentValue: panel.group
            onPicked: key => {
                if (key !== panel.group) draft.choose(panel.groups[key][0])
            }
        }

        LabeledCombo {
            label: qsTrId("effect.effect")
            labelWidth: panel.columnWidth
            comboObjectName: "effectCommandPicker"
            enabled: draft.available
            options: panel.groups[panel.group].map(key => ({
                value: key, label: qsTrId("effect." + key) + "  ·  " + key
            }))
            currentValue: draft.name
            onPicked: name => {
                if (name !== draft.name || draft.error.length) draft.choose(name)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: draft.available
            FieldLabel { text: qsTrId("effect.command") }
            AppTextField {
                id: raw
                objectName: "effectCommand"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                selectByMouse: true
                Accessible.name: qsTrId("effect.command")
                onTextEdited: if (!inputMethodComposing) draft.setCommand(text)
            }
        }

        Text {
            objectName: "effectDiagnostic"
            Layout.fillWidth: true
            visible: text.length > 0
            color: Theme.colors.danger.primary
            text: draft.error
            wrapMode: Text.Wrap
            font.family: Theme.uiFont
            font.pixelSize: Theme.uiFontSize
        }

        RowLayout {
            visible: draft.available
            Layout.fillWidth: true
            LabeledSlider {
                objectName: "effectOffset"
                label: qsTrId("effect.time")
                labelWidth: panel.columnWidth
                from: -1
                to: 2
                stepSize: 0.01
                value: draft.offset
                decimals: 2
                suffix: " s"
                onMoved: value => {
                    timer.stop()
                    draft.offset = value
                }
            }
            IconButton {
                objectName: "effectLoop"
                iconSource: Qt.resolvedUrl("icons/repeat.svg")
                tooltip: qsTrId("effect.loop")
                active: timer.running
                onClicked: {
                    if (timer.running) {
                        timer.stop()
                    } else {
                        timer.startTime = Date.now() - (draft.offset + 1) * 1000
                        timer.start()
                    }
                }
            }
            IconButton {
                objectName: "effectResetTime"
                iconSource: Qt.resolvedUrl("icons/undo.svg")
                tooltip: qsTrId("effect.return")
                onClicked: {
                    timer.stop()
                    draft.offset = 0
                }
            }
        }

        Rectangle {
            visible: editorFields.count > 0
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.colors.border.control
        }

        Repeater {
            id: editorFields
            model: draft.fields
            delegate: Loader {
                id: row
                required property int index
                required property var modelData
                readonly property string label: (modelData.target.length ? modelData.target + " · " : "")
                    + qsTrId("effect." + modelData.label)
                readonly property string value: draft.values[index] || ""
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                sourceComponent: modelData.control === "slider" ? slider
                    : modelData.control === "color" ? colorField
                    : modelData.control === "choice" ? choice : textField

                Component {
                    id: slider
                    LabeledSlider {
                        objectName: "effectSlider" + row.index
                        label: row.label
                        labelWidth: panel.columnWidth
                        from: row.modelData.minimum
                        to: row.modelData.maximum
                        stepSize: row.modelData.step
                        decimals: stepSize >= 1 ? 0 : 2
                        suffix: ""
                        value: Number(row.value)
                        onMoved: v => draft.setValue(row.index, String(Number(v.toFixed(decimals))))
                    }
                }
                Component {
                    id: choice
                    LabeledCombo {
                        comboObjectName: "effectChoice" + row.index
                        label: row.label
                        labelWidth: panel.columnWidth
                        options: row.modelData.choices.map(key => ({
                            value: key, label: panel.choiceLabel(key, row.modelData.label)
                        }))
                        currentValue: row.modelData.choices.find(key => key.toLowerCase() === row.value.toLowerCase())
                        onPicked: v => draft.setValue(row.index, v)
                    }
                }
                Component {
                    id: colorField
                    RowLayout {
                        FieldLabel { text: row.label }
                        AppColorField {
                            objectName: "effectColor" + row.index
                            color: /^[a-fA-F0-9]{6}$/.test(row.value) ? "#" + row.value : "#FFFFFF"
                            onEdited: color => draft.setValue(row.index, color)
                        }
                    }
                }
                Component {
                    id: textField
                    RowLayout {
                        FieldLabel { text: row.label }
                        AppTextField {
                            objectName: "effectText" + row.index
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: row.value
                            Accessible.name: row.label
                            onTextEdited: if (!inputMethodComposing) draft.setValue(row.index, text)
                        }
                    }
                }
            }
        }
    }

    footer: DialogFooter {
        acceptText: draft.editing ? qsTrId("effect.apply") : qsTrId("effect.add")
        cancelText: qsTrId("action.cancel")
        acceptEnabled: draft.available && !draft.error.length && !raw.inputMethodComposing
        onAccepted: if (draft.apply()) panel.accept()
        onRejected: panel.reject()
    }
}
