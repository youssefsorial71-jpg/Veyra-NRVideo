// Keyboard and mouse as the Xbox controller: what the console is being sent right now (Ctrl+Alt+Shift+D
// during an Xbox stream). Both sticks, both triggers, every button, the active profile layer and the
// mouse speed, so a binding or the mouse tuning can be checked without guessing from the game.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: kbm
    objectName: "xbox-kbm-overlay"
    readonly property var xb: veyra.xbox
    readonly property bool streaming: !!xb && xb.state.streaming === true
    readonly property var info: veyra.xboxKbm || ({})
    readonly property var live: veyra.xboxKbmLive || ({})
    readonly property var pressed: live.buttons || []
    readonly property bool shown: streaming && veyra.xboxKbmOverlay
    // Cut out of the native video window like the stream statistics, so it is readable over the picture.
    readonly property bool videoCover: shown
    property real coverRadius: 10

    visible: shown
    width: col.implicitWidth + 28
    height: col.implicitHeight + 24
    radius: 10
    color: Qt.rgba(0.04, 0.04, 0.05, 0.88)
    border.width: 1
    border.color: Theme.stroke2

    component Stick: Item {
        id: stick
        property string name: ""
        property real sx: 0
        property real sy: 0
        implicitWidth: 76
        implicitHeight: 92
        Rectangle {
            id: ring
            width: 76; height: 76
            radius: 38
            color: "transparent"
            border.width: 1
            border.color: Theme.stroke2
            Rectangle { anchors.centerIn: parent; width: 1; height: parent.height - 8; color: Theme.stroke }
            Rectangle { anchors.centerIn: parent; height: 1; width: parent.width - 8; color: Theme.stroke }
            Rectangle {
                readonly property bool moved: Math.abs(stick.sx) > 0.001 || Math.abs(stick.sy) > 0.001
                width: 12; height: 12; radius: 6
                color: moved ? Theme.accent : Theme.t3
                x: ring.width / 2 - width / 2 + stick.sx * (ring.width / 2 - 6)
                y: ring.height / 2 - height / 2 + stick.sy * (ring.height / 2 - 6)
            }
        }
        Text {
            anchors.horizontalCenter: ring.horizontalCenter
            anchors.top: ring.bottom
            anchors.topMargin: 2
            text: stick.name + "  " + stick.sx.toFixed(2) + ", " + (-stick.sy).toFixed(2)
            color: Theme.t2
            font.family: Theme.fontMono
            font.pixelSize: 10
        }
    }
    component Trigger: ColumnLayout {
        id: trig
        property string name: ""
        property real amount: 0
        spacing: 2
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            width: 14; height: 64; radius: 4
            color: "transparent"
            border.width: 1
            border.color: Theme.stroke2
            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 2
                height: Math.max(0, (parent.height - 4) * trig.amount)
                radius: 2
                color: Theme.accent
            }
        }
        Text { Layout.alignment: Qt.AlignHCenter; text: trig.name; color: Theme.t2; font.family: Theme.fontMono; font.pixelSize: 10 }
    }

    ColumnLayout {
        id: col
        anchors.centerIn: parent
        spacing: 8
        Text {
            text: qsTr("键鼠 → 手柄") + " · " + (kbm.info.profileName || "") + " · " + qsTr("层：%1").arg(kbm.live.layer || kbm.info.layer || "")
            color: Theme.t1
            font.family: Theme.fontUi
            font.pixelSize: 12
            font.weight: Font.DemiBold; font.variableAxes: Theme.axesDemiBold
        }
        RowLayout {
            spacing: 14
            Trigger { name: "LT"; amount: kbm.live.lt || 0 }
            Stick { name: "L"; sx: kbm.live.lx || 0; sy: kbm.live.ly || 0 }
            Stick { name: "R"; sx: kbm.live.rx || 0; sy: kbm.live.ry || 0 }
            Trigger { name: "RT"; amount: kbm.live.rt || 0 }
        }
        Flow {
            Layout.preferredWidth: 300
            spacing: 4
            Repeater {
                model: ["A", "B", "X", "Y", "LB", "RB", "LS", "RS", "View", "Menu", "Xbox", "D-Up", "D-Down", "D-Left", "D-Right"]
                delegate: Rectangle {
                    required property string modelData
                    readonly property bool on: kbm.pressed.indexOf(modelData) >= 0
                    width: label.implicitWidth + 12
                    height: 20
                    radius: 5
                    color: on ? Theme.accent : "transparent"
                    border.width: 1
                    border.color: on ? Theme.accent : Theme.stroke2
                    Text {
                        id: label
                        anchors.centerIn: parent
                        text: parent.modelData
                        color: parent.on ? Theme.bgOuter : Theme.t2
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                }
            }
        }
        Text {
            text: qsTr("鼠标速度 %1, %2 点/秒").arg(Math.round(kbm.live.mouseX || 0)).arg(Math.round(kbm.live.mouseY || 0))
            color: Theme.t2
            font.family: Theme.fontMono
            font.pixelSize: 11
        }
        Text {
            visible: (kbm.info.error || "").length > 0
            Layout.preferredWidth: 300
            wrapMode: Text.Wrap
            text: kbm.info.error || ""
            color: Theme.warn
            font.family: Theme.fontUi
            font.pixelSize: 11
        }
        Text {
            Layout.preferredWidth: 300
            wrapMode: Text.Wrap
            text: !kbm.info.enabled ? qsTr("本次串流未开启键盘鼠标")
                : kbm.info.captured ? qsTr("已捕获 · Ctrl+Alt+Shift+Z 释放 · +C 按键设置 · +H 按键提示 · +D 隐藏")
                : qsTr("未捕获 · 点击画面捕获 · Ctrl+Alt+Shift+D 隐藏")
            color: kbm.info.captured ? Theme.ok : Theme.t3
            font.family: Theme.fontUi
            font.pixelSize: 11
        }
    }
}
