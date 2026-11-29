// Key reminder during an Xbox stream with keyboard and mouse (Ctrl+Alt+Shift+H): what each key does in
// the active layer, from the profile's labels. The game's own prompts still show controller buttons.
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: legend
    objectName: "xbox-kbm-legend"
    readonly property var xb: veyra.xbox
    readonly property bool streaming: !!xb && xb.state.streaming === true
    readonly property var rows: veyra.xboxKbmLegend || []
    readonly property bool shown: streaming && veyra.xboxKbm.enabled === true && veyra.xboxKbmLegendVisible && rows.length > 0
    // Cut out of the native video window like the stream statistics, so it is readable over the picture.
    readonly property bool videoCover: shown
    property real coverRadius: 10
    readonly property var keyNames: ({
        "LShift": "Shift", "RShift": "R-Shift", "LCtrl": "Ctrl", "RCtrl": "R-Ctrl", "LAlt": "Alt", "RAlt": "R-Alt",
        "MouseLeft": "LMB", "MouseRight": "RMB", "MouseMiddle": "MMB", "MouseBack": "M4", "MouseForward": "M5",
        "WheelUp": "Wheel↑", "WheelDown": "Wheel↓", "CapsLock": "Caps", "Escape": "Esc", "Up": "↑", "Down": "↓", "Left": "←", "Right": "→"
    })
    function label(r) {
        if (r.label && r.label.length > 0) return r.label
        if (r.output === "SetLayer") return qsTr("切换到“%1”").arg(r.layer)
        if (r.output === "ToggleLayer") return qsTr("开关“%1”").arg(r.layer)
        if (r.output === "HoldLayer") return qsTr("按住时使用“%1”").arg(r.layer)
        return r.output
    }

    visible: shown
    width: grid.implicitWidth + 24
    height: col.implicitHeight + 18
    radius: 10
    color: Qt.rgba(0.04, 0.04, 0.05, 0.82)
    border.width: 1
    border.color: Theme.stroke2

    ColumnLayout {
        id: col
        x: 12
        y: 9
        spacing: 6
        Text {
            text: qsTr("按键 · %1").arg(veyra.xboxKbm.layer || "") + "   ·   Ctrl+Alt+Shift+H " + qsTr("隐藏") + " · C " + qsTr("设置")
            color: Theme.t2
            font.family: Theme.fontUi
            font.pixelSize: 11
        }
        GridLayout {
            id: grid
            columns: 2
            columnSpacing: 10
            rowSpacing: 2
            Repeater {
                model: legend.rows
                delegate: Item {
                    required property var modelData
                    implicitWidth: 230
                    implicitHeight: 17
                    Text {
                        id: what
                        width: 132
                        elide: Text.ElideRight
                        text: legend.label(parent.modelData)
                        color: Theme.t1
                        font.family: Theme.fontUi
                        font.pixelSize: 11
                    }
                    Text {
                        x: 136
                        width: 94
                        elide: Text.ElideRight
                        text: parent.modelData.keys.map(k => legend.keyNames[k] || k).join(" / ")
                        color: Theme.accent
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}
