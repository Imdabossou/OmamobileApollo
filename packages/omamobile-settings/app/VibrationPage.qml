// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import "."
// How strong the vibration motor plays (backends/vibration.sh): 0 % is off, 100 % as the phone comes. The slider applies
// when it is let go (or moved with the keys), and the phone answers with a tick at the new strength.
ColumnLayout {
    id: page
    spacing: 14
    property bool available: false
    property int strength: -1 // what the phone holds; -1 before the first read
    property int chosen: 100  // the slider's value
    property string plug: ""  // on, off, or "" where the shell plays nothing for a cable
    property string status: qsTr("Reading the vibration setting...")
    property bool busy: true
    property int reqId: -1
    readonly property int step: 10
    function apply(r) {
        busy = false
        if (r.available !== undefined) available = r.available === true
        if (available && r.strength !== undefined) strength = r.strength
        if (available) plug = typeof r.plug === "boolean" ? (r.plug ? "on" : "off") : ""
        plugSwitch.checked = plug === "on"
        // back to what the phone holds, also after a set that failed
        if (strength >= 0) { chosen = strength; slider.value = Qt.binding(() => page.chosen) }
        status = r.error ? r.error : available ? "" : qsTr("Settings cannot set the vibration strength on this phone.")
    }
    // The slider, once let go: snapped to a step
    function commit(value) {
        const v = Math.min(100, Math.max(0, Math.round(value / step) * step))
        chosen = v
        if (busy || v === strength) return
        busy = true
        reqId = actions.run("vibration", ["set", "strength", String(v)])
    }
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "vibration" && id === page.reqId) page.apply(r) } }
    Component.onCompleted: reqId = actions.run("vibration", ["get"])
    RowLayout {
        visible: page.available
        Layout.fillWidth: true; spacing: 12
        SettingsLabel { text: qsTr("Strength"); font.weight: Font.DemiBold; color: backend.foreground; wrapMode: Text.Wrap; Layout.fillWidth: true }
        SettingsLabel {
            objectName: "vibrationValue"
            text: slider.value > 0 ? Math.round(slider.value) + "\u00a0%" : qsTr("Off")
            color: backend.foreground
        }
    }
    SettingsSlider {
        id: slider
        objectName: "vibrationSlider"
        visible: page.available
        Layout.fillWidth: true
        Accessible.name: qsTr("Vibration strength")
        from: 0; to: 100; stepSize: page.step; snapMode: T.Slider.SnapAlways
        value: page.chosen
        enabled: !page.busy
        onPressedChanged: if (!pressed) page.commit(value)
        onMoved: if (!pressed) page.commit(value) // the arrow keys
    }
    SettingsLabel {
        visible: page.available
        text: qsTr("For keys, gestures, calls and notifications. Let go of the slider to feel it.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    RowLayout {
        visible: page.available && page.plug !== ""
        Layout.fillWidth: true; Layout.topMargin: 8; spacing: 12
        SettingsLabel { text: qsTr("When a cable is plugged in"); font.weight: Font.DemiBold; color: backend.foreground; wrapMode: Text.Wrap; Layout.fillWidth: true }
        SettingsSwitch {
            id: plugSwitch
            objectName: "vibrationPlug"
            Accessible.name: qsTr("Vibrate when a cable is plugged in")
            enabled: !page.busy
            onToggled: { page.busy = true; page.reqId = actions.run("vibration", ["set", "plug", checked ? "on" : "off"]) }
        }
    }
    SettingsLabel { visible: page.status !== ""; text: page.status; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    Item { Layout.fillHeight: true }
}
