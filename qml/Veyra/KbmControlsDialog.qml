// Keyboard-and-mouse controls for Xbox streaming: pick an action, press the key you want; mouse feel
// with sliders. Edits a profile file in %LOCALAPPDATA%\Veyra\xbox\kbm through XboxModel, which checks
// it exactly as the stream loads it before saving. Saving during a stream applies it at once.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

DialogLayer {
    id: kc
    objectName: "xbox-controls-dialog"
    key: "xbox-controls"
    glyph: "gamepad"
    title: qsTr("键鼠按键设置")
    sub: qsTr("点“+”再按下想用的键或鼠标键；保存后串流中立即生效")
    dialogWidth: 780
    readonly property var xb: veyra.xbox
    readonly property var st: xb ? xb.state : ({})
    property string profileId: ""
    property var doc: null
    property bool dirty: false
    property string loadError: ""
    property bool hasOriginal: false
    property int tab: 0               // a layer index; layers().length is the mouse tab
    property string listenFor: ""     // the controller input waiting for a key
    property string status: ""
    property bool statusError: false
    property int revision: 0

    actions: [
        { label: kc.dirty ? qsTr("放弃修改") : qsTr("关闭") },
        { label: qsTr("保存"), primary: true }
    ]
    onActionTriggered: label => {
        if (label === qsTr("保存")) { kc.save(); return }
        kc.stopListen()
        dialogHost.close()
    }
    onShownChanged: {
        if (shown && xb) { xb.load(); load(st.kbmProfile || "gta6.json") }
        if (!shown) stopListen()
    }
    Connections {
        target: veyra
        function onXboxKbmKeyHeard(name) { if (kc.listenFor.length > 0) kc.assign(kc.listenFor, name) }
    }

    // --- the profile as an object ---------------------------------------------------------------
    function clone(o) { return JSON.parse(JSON.stringify(o)) }
    function touch() { revision++; dirty = true }
    function load(id) {
        stopListen()
        profileId = id
        const r = xb.readKbmProfile(id)
        loadError = r.ok ? "" : (r.error || "")
        doc = r.ok ? clone(r.doc) : null
        hasOriginal = r.ok && r.hasOriginal === true
        dirty = false
        tab = 0
        status = ""
        revision++
    }
    function layers() { return doc && doc.layers ? doc.layers : [] }
    function bindings(l) {
        const ls = layers()
        if (!ls[l]) return {}
        if (!ls[l].bindings) ls[l].bindings = {}
        return ls[l].bindings
    }
    function targets(v) { return v === null ? ["None"] : (Array.isArray(v) ? v : [v]) }
    // Controller input names as the file may spell them, folded to one spelling.
    readonly property var aliases: ({
        "lb": "LB", "leftbumper": "LB", "rb": "RB", "rightbumper": "RB",
        "ls": "LS", "leftstickclick": "LS", "l3": "LS", "rs": "RS", "rightstickclick": "RS", "r3": "RS",
        "view": "View", "back": "View", "menu": "Menu", "start": "Menu", "nexus": "Xbox", "guide": "Xbox", "xbox": "Xbox",
        "lt": "LT", "lefttrigger": "LT", "rt": "RT", "righttrigger": "RT"
    })
    function canon(t) {
        const s = String(t)
        const c = s.indexOf(":")
        if (c > 0) return s.substring(0, c).toLowerCase() + ":" + s.substring(c + 1).toLowerCase()
        return aliases[s.toLowerCase()] || s
    }
    function drives(v, out) {
        const want = canon(out)
        return targets(v).some(t => canon(t).toLowerCase() === want.toLowerCase())
    }
    function keysFor(l, out) {
        const b = bindings(l), keys = []
        for (const k in b) if (k[0] !== "_" && drives(b[k], out)) keys.push(k)
        return keys
    }
    // In a higher layer, base keys it does not rebind still work there.
    function inheritedFor(l, out) {
        if (l === 0) return []
        const own = bindings(l)
        return keysFor(0, out).filter(k => !Object.keys(own).some(o => o.toLowerCase() === k.toLowerCase()))
    }
    function labelFor(l, out) {
        const ls = layers()
        for (const i of [l, 0]) {
            const labels = ls[i] && ls[i].labels
            if (labels && labels[out]) return labels[out]
        }
        return ""
    }
    function rowsFor() {
        const r = [
            "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "LS", "RS", "View", "Menu",
            "DpadUp", "DpadDown", "DpadLeft", "DpadRight",
            "LeftStickUp", "LeftStickDown", "LeftStickLeft", "LeftStickRight",
            "RightStickUp", "RightStickDown", "RightStickLeft", "RightStickRight", "Walk"
        ]
        const ls = layers()
        for (let i = 0; i < ls.length; ++i) {
            r.push("SetLayer:" + ls[i].name)
            if (i > 0) { r.push("ToggleLayer:" + ls[i].name); r.push("HoldLayer:" + ls[i].name) }
        }
        return r
    }
    function chip(out) {
        const n = ({ "DpadUp": "D↑", "DpadDown": "D↓", "DpadLeft": "D←", "DpadRight": "D→",
                     "LeftStickUp": "L↑", "LeftStickDown": "L↓", "LeftStickLeft": "L←", "LeftStickRight": "L→",
                     "RightStickUp": "R↑", "RightStickDown": "R↓", "RightStickLeft": "R←", "RightStickRight": "R→",
                     "Walk": "L½" })[out]
        if (n) return n
        return out.indexOf(":") > 0 ? "⇄" : out
    }
    function fallbackLabel(out) {
        const c = out.indexOf(":")
        if (c > 0) {
            const verb = out.substring(0, c), layer = out.substring(c + 1)
            if (verb === "SetLayer") return qsTr("切换到“%1”").arg(layer)
            if (verb === "ToggleLayer") return qsTr("开关“%1”").arg(layer)
            return qsTr("按住时使用“%1”").arg(layer)
        }
        if (out === "Walk") return qsTr("慢走（左摇杆减半）")
        if (out.indexOf("LeftStick") === 0) return qsTr("左摇杆 %1").arg(chip(out).substring(1))
        if (out.indexOf("RightStick") === 0) return qsTr("右摇杆 %1").arg(chip(out).substring(1))
        return qsTr("%1 键").arg(chip(out))
    }
    readonly property var keyNames: ({
        "LShift": "Left Shift", "RShift": "Right Shift", "LCtrl": "Left Ctrl", "RCtrl": "Right Ctrl",
        "LAlt": "Left Alt", "RAlt": "Right Alt", "MouseLeft": "Left mouse", "MouseRight": "Right mouse",
        "MouseMiddle": "Middle mouse", "MouseBack": "Mouse back", "MouseForward": "Mouse forward",
        "WheelUp": "Wheel up", "WheelDown": "Wheel down", "WheelLeft": "Wheel left", "WheelRight": "Wheel right",
        "CapsLock": "Caps Lock", "PageUp": "Page Up", "PageDown": "Page Down", "Escape": "Esc", "Grave": "`",
        "Minus": "-", "Equals": "=", "LBracket": "[", "RBracket": "]", "Backslash": "\\", "Semicolon": ";",
        "Quote": "'", "Comma": ",", "Period": ".", "Slash": "/"
    })
    function keyLabel(k) { return keyNames[k] || k }

    // One key, one job per layer: assigning a key takes it from whatever it did in this layer.
    function assign(out, keyName) {
        const l = tab, b = bindings(l)
        let existing = null
        for (const k in b) if (k.toLowerCase() === keyName.toLowerCase()) existing = k
        let note = ""
        if (existing !== null) {
            const was = targets(b[existing]).filter(t => t !== "None" && canon(t).toLowerCase() !== canon(out).toLowerCase())
            if (was.length > 0) note = qsTr("%1 原来是“%2”，已改为这个操作").arg(keyLabel(keyName)).arg(labelFor(l, was[0]) || fallbackLabel(was[0]))
            delete b[existing]
        }
        b[keyName] = out
        stopListen()
        status = note
        statusError = false
        touch()
    }
    function removeKey(out, keyName, inherited) {
        const l = tab, b = bindings(l)
        if (inherited) {
            b[keyName] = null   // this layer only: the key does nothing here
        } else {
            const left = targets(b[keyName]).filter(t => canon(t).toLowerCase() !== canon(out).toLowerCase())
            if (left.length === 0) delete b[keyName]
            else b[keyName] = left.length === 1 ? left[0] : left
        }
        status = ""
        touch()
    }
    function startListen(out) {
        listenFor = out
        status = ""
        veyra.xboxKbmListen(true)
    }
    function stopListen() {
        if (listenFor.length > 0) veyra.xboxKbmListen(false)
        listenFor = ""
    }
    function mouseValue(k, d) {
        if (!doc) return d
        const m = doc.mouse || {}
        if (m[k] !== undefined) return m[k]
        if ((k === "sensitivityX" || k === "sensitivityY") && m.sensitivity !== undefined) return m.sensitivity
        return d
    }
    function setMouse(k, v) {
        if (!doc.mouse) doc.mouse = {}
        doc.mouse[k] = v
        touch()
    }
    function keyboardValue(k, d) { return doc && doc.keyboard && doc.keyboard[k] !== undefined ? doc.keyboard[k] : d }
    function setKeyboard(k, v) {
        if (!doc.keyboard) doc.keyboard = {}
        doc.keyboard[k] = v
        touch()
    }
    function save() {
        if (!doc) return
        stopListen()
        const err = xb.saveKbmProfile(profileId, doc)
        if (err.length === 0) load(profileId)
        statusError = err.length > 0
        status = err.length > 0 ? qsTr("没有保存：%1").arg(err) : qsTr("已保存")
    }
    function saveAsCopy() {
        if (!doc) return
        const name = (doc.name || "Profile") + " " + qsTr("副本")
        const copy = clone(doc)
        copy.name = name
        const id = xb.copyKbmProfile(profileId, name)
        if (id.length === 0) { statusError = true; status = qsTr("无法创建副本"); return }
        const err = xb.saveKbmProfile(id, copy)
        load(id)
        statusError = err.length > 0
        status = err.length > 0 ? qsTr("没有保存：%1").arg(err) : qsTr("已另存为 %1 并设为当前方案").arg(id)
    }

    // --- profile ---------------------------------------------------------------------------------
    DialogGroup {
        VRow {
            label: qsTr("按键方案")
            hint: kc.dirty ? qsTr("有未保存的修改") : qsTr("切换方案会同时设为 Xbox 串流使用的方案")
            hintColor: kc.dirty ? Theme.warn : Theme.t3
            VSelect {
                objectName: "kbm-controls-profile"
                implicitWidth: 300
                title: qsTr("按键方案")
                options: kc.st.kbmProfiles || []
                value: {
                    const p = (kc.st.kbmProfiles || []).find(x => x.id === kc.profileId)
                    return p ? p.label : kc.profileId
                }
                onPicked: id => { kc.xb.set("kbmProfile", id); kc.load(id) }
            }
        }
        VRow {
            label: qsTr("方案操作")
            RowLayout {
                spacing: 8
                VButton { text: qsTr("另存为副本"); ghost: true; enabled: kc.doc !== null; onClicked: kc.saveAsCopy() }
                VButton {
                    text: qsTr("恢复原始方案"); ghost: true; visible: kc.hasOriginal
                    onClicked: {
                        const err = kc.xb.restoreKbmProfile(kc.profileId)
                        kc.load(kc.profileId)
                        kc.statusError = err.length > 0
                        kc.status = err.length > 0 ? err : qsTr("已恢复原始方案")
                    }
                }
                VButton { text: qsTr("打开文件夹"); ghost: true; onClicked: kc.xb.openKbmFolder() }
            }
        }
    }
    DialogNote {
        visible: kc.loadError.length > 0
        text: kc.loadError
    }
    Text {
        visible: kc.status.length > 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: kc.status
        color: kc.statusError ? Theme.warn : Theme.ok
        font.family: Theme.fontUi
        font.pixelSize: 12
    }

    // --- tabs: one per layer, then the mouse -------------------------------------------------------
    Flow {
        visible: kc.doc !== null
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: kc.revision >= 0 ? kc.layers().length + 1 : 0
            delegate: VButton {
                required property int index
                text: index < kc.layers().length ? (kc.layers()[index].name || qsTr("层 %1").arg(index + 1)) : qsTr("鼠标与灵敏度")
                ghost: kc.tab !== index
                primary: kc.tab === index
                onClicked: { kc.stopListen(); kc.tab = index }
            }
        }
    }
    DialogNote {
        visible: kc.doc !== null && kc.tab > 0 && kc.tab < kc.layers().length
        text: qsTr("这一层只改它列出的键；灰色的键来自第一层，在这一层照常起作用。点灰色键上的 × 让它在这一层不起作用。")
    }

    // --- bindings of the selected layer ------------------------------------------------------------
    ColumnLayout {
        visible: kc.doc !== null && kc.tab < kc.layers().length
        Layout.fillWidth: true
        spacing: 2
        Repeater {
            model: kc.doc !== null && kc.tab < kc.layers().length && kc.revision >= 0 ? kc.rowsFor() : []
            delegate: Rectangle {
                id: row
                required property string modelData
                readonly property var own: kc.revision >= 0 ? kc.keysFor(kc.tab, modelData) : []
                readonly property var inherited: kc.revision >= 0 ? kc.inheritedFor(kc.tab, modelData) : []
                readonly property bool listening: kc.listenFor === modelData
                Layout.fillWidth: true
                implicitHeight: Math.max(34, keys.implicitHeight + 10)
                radius: 6
                color: listening ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 10
                    Rectangle {
                        Layout.preferredWidth: 46
                        Layout.preferredHeight: 22
                        radius: 5
                        color: "transparent"
                        border.width: 1
                        border.color: Theme.stroke2
                        Text { anchors.centerIn: parent; text: kc.chip(row.modelData); color: Theme.t1; font.family: Theme.fontMono; font.pixelSize: 11 }
                    }
                    Text {
                        Layout.preferredWidth: 220
                        elide: Text.ElideRight
                        text: kc.labelFor(kc.tab, row.modelData) || kc.fallbackLabel(row.modelData)
                        color: Theme.t1
                        font.family: Theme.fontUi
                        font.pixelSize: 12
                    }
                    Flow {
                        id: keys
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: row.own.map(k => ({ k: k, inh: false })).concat(row.inherited.map(k => ({ k: k, inh: true })))
                            delegate: Rectangle {
                                required property var modelData
                                width: keyText.implicitWidth + 26
                                height: 22
                                radius: 5
                                color: modelData.inh ? "transparent" : Qt.rgba(1, 1, 1, 0.08)
                                border.width: 1
                                border.color: modelData.inh ? Theme.stroke : Theme.stroke2
                                Text {
                                    id: keyText
                                    x: 7
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: kc.keyLabel(parent.modelData.k)
                                    color: parent.modelData.inh ? Theme.t3 : Theme.t1
                                    font.family: Theme.fontUi
                                    font.pixelSize: 11
                                    font.italic: parent.modelData.inh
                                }
                                Text {
                                    anchors.right: parent.right
                                    anchors.rightMargin: 6
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "×"
                                    color: Theme.t3
                                    font.pixelSize: 12
                                    MouseArea {
                                        anchors.fill: parent
                                        anchors.margins: -4
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: kc.removeKey(row.modelData, parent.parent.modelData.k, parent.parent.modelData.inh)
                                    }
                                }
                            }
                        }
                        Text {
                            visible: row.own.length === 0 && row.inherited.length === 0 && !row.listening
                            text: qsTr("未设置")
                            color: Theme.t3
                            font.family: Theme.fontUi
                            font.pixelSize: 11
                            height: 22
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    // Listening: keys arrive from the native filter; mouse buttons and the wheel are
                    // read in this box (so clicking elsewhere, like Cancel, is not taken as a binding).
                    Rectangle {
                        visible: row.listening
                        Layout.preferredWidth: 230
                        Layout.preferredHeight: 26
                        radius: 5
                        color: Qt.rgba(0.3, 0.6, 1, 0.12)
                        border.width: 1
                        border.color: Theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: qsTr("按下键，或在这里点/滚鼠标")
                            color: Theme.t1
                            font.family: Theme.fontUi
                            font.pixelSize: 11
                        }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.AllButtons
                            onPressed: mouse => {
                                const b = mouse.button
                                const name = b === Qt.LeftButton ? "MouseLeft" : b === Qt.RightButton ? "MouseRight"
                                    : b === Qt.MiddleButton ? "MouseMiddle" : b === Qt.BackButton ? "MouseBack"
                                    : b === Qt.ForwardButton ? "MouseForward" : ""
                                if (name.length > 0) kc.assign(row.modelData, name)
                            }
                            onWheel: wheel => {
                                const d = wheel.angleDelta
                                if (Math.abs(d.y) >= Math.abs(d.x) && d.y !== 0) kc.assign(row.modelData, d.y > 0 ? "WheelUp" : "WheelDown")
                                else if (d.x !== 0) kc.assign(row.modelData, d.x > 0 ? "WheelRight" : "WheelLeft")
                            }
                        }
                    }
                    VButton {
                        text: row.listening ? qsTr("取消") : "+"
                        ghost: true
                        tip: qsTr("添加按键")
                        onClicked: row.listening ? kc.stopListen() : kc.startListen(row.modelData)
                    }
                }
            }
        }
    }

    // --- mouse and feel -----------------------------------------------------------------------------
    DialogGroup {
        visible: kc.doc !== null && kc.tab >= kc.layers().length
        VRow {
            label: qsTr("左右灵敏度")
            hint: qsTr("越大转得越快。也可以同时调游戏里的视角灵敏度")
            value: Number(kc.revision >= 0 ? kc.mouseValue("sensitivityX", 1) : 1).toFixed(2)
            VSlider { implicitWidth: 200; from: 0.1; to: 5; stepSize: 0.05; value: kc.revision >= 0 ? kc.mouseValue("sensitivityX", 1) : 1; onMoved: v => kc.setMouse("sensitivityX", Math.round(v * 100) / 100) }
        }
        VRow {
            label: qsTr("上下灵敏度")
            value: Number(kc.revision >= 0 ? kc.mouseValue("sensitivityY", 1) : 1).toFixed(2)
            VSlider { implicitWidth: 200; from: 0.1; to: 5; stepSize: 0.05; value: kc.revision >= 0 ? kc.mouseValue("sensitivityY", 1) : 1; onMoved: v => kc.setMouse("sensitivityY", Math.round(v * 100) / 100) }
        }
        VRow {
            label: qsTr("微动起步")
            hint: qsTr("慢慢移动鼠标镜头不动时调高；镜头自己飘或细微移动跳太多时调低")
            value: Number(kc.revision >= 0 ? kc.mouseValue("antiDeadzone", 0.18) : 0.18).toFixed(2)
            VSlider { implicitWidth: 200; from: 0; to: 0.5; stepSize: 0.01; value: kc.revision >= 0 ? kc.mouseValue("antiDeadzone", 0.18) : 0.18; onMoved: v => kc.setMouse("antiDeadzone", Math.round(v * 100) / 100) }
        }
        VRow {
            label: qsTr("响应时间")
            hint: qsTr("越小越跟手（延迟更低），越大越平滑。低回报率鼠标会自动放宽，不会抖")
            value: Math.round(kc.revision >= 0 ? kc.mouseValue("windowMs", 8) : 8) + " ms"
            VSlider { implicitWidth: 200; from: 2; to: 30; stepSize: 1; value: kc.revision >= 0 ? kc.mouseValue("windowMs", 8) : 8; onMoved: v => kc.setMouse("windowMs", Math.round(v)) }
        }
        VRow {
            label: qsTr("加速曲线")
            hint: qsTr("1 为线性；小于 1 慢速更灵敏，大于 1 慢速更精细")
            value: Number(kc.revision >= 0 ? kc.mouseValue("curve", 1) : 1).toFixed(2)
            VSlider { implicitWidth: 200; from: 0.5; to: 2; stepSize: 0.05; value: kc.revision >= 0 ? kc.mouseValue("curve", 1) : 1; onMoved: v => kc.setMouse("curve", Math.round(v * 100) / 100) }
        }
        VRow {
            label: qsTr("满速鼠标速度")
            hint: qsTr("鼠标移动多快时摇杆推满（点/秒）。高 DPI 鼠标调大")
            value: Math.round(kc.revision >= 0 ? kc.mouseValue("countsPerSecondAtFull", 4000) : 4000)
            VSlider { implicitWidth: 200; from: 1000; to: 16000; stepSize: 250; value: kc.revision >= 0 ? kc.mouseValue("countsPerSecondAtFull", 4000) : 4000; onMoved: v => kc.setMouse("countsPerSecondAtFull", Math.round(v / 250) * 250) }
        }
        VRow {
            label: qsTr("上下反转")
            VSwitch { checked: kc.revision >= 0 && kc.mouseValue("invertY", false) === true; onToggled: checked => kc.setMouse("invertY", checked) }
        }
        VRow {
            label: qsTr("慢走力度")
            hint: qsTr("按住慢走键时左摇杆推多少")
            value: Math.round((kc.revision >= 0 ? kc.keyboardValue("walkScale", 0.5) : 0.5) * 100) + "%"
            VSlider { implicitWidth: 200; from: 0.1; to: 1; stepSize: 0.05; value: kc.revision >= 0 ? kc.keyboardValue("walkScale", 0.5) : 0.5; onMoved: v => kc.setKeyboard("walkScale", Math.round(v * 100) / 100) }
        }
        VRow {
            label: qsTr("相反方向键后按优先")
            hint: qsTr("同时按住 A 和 D 时，后按的生效；关闭则互相抵消")
            VSwitch { checked: kc.revision >= 0 && kc.keyboardValue("lastPressedWins", true) !== false; onToggled: checked => kc.setKeyboard("lastPressedWins", checked) }
        }
    }
}
