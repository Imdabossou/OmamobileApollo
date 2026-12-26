// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import "."
// Swipe typing (backends/keyboard.sh): on or off, the English spelling it gives, and whether it learns words. The
// values shown are the ones read back after each change. The root row shows only where the keyboard can swipe.
ColumnLayout {
    id: page
    spacing: 14
    property bool available: false
    property bool swipe: false
    property bool learns: false
    property string spelling: ""       // "any", "british", "american", or "" before the first read
    property string status: qsTr("Reading keyboard settings...")
    property bool busy: true
    property int reqId: -1
    function apply(r) {
        busy = false
        if (r.available !== undefined) {
            available = r.available === true
            swipe = available && r.swipe === true
            learns = available && r.learns === true
            spelling = available && typeof r.spelling === "string" ? r.spelling : ""
        }
        // a tap on a switch broke its binding; the answer puts it back, so it shows what the keyboard does
        swipeSwitch.checked = Qt.binding(() => page.swipe)
        learnsSwitch.checked = Qt.binding(() => page.learns)
        status = r.error ? r.error : available ? "" : qsTr("This keyboard has no swipe typing.")
    }
    function set(key, value) {
        if (busy) return
        busy = true
        reqId = actions.run("keyboard", ["set", key, value])
    }
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "keyboard" && id === page.reqId) page.apply(r) } }
    Component.onCompleted: reqId = actions.run("keyboard", ["get"])
    SettingsLabel { visible: page.status !== ""; text: page.status; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }

    RowLayout {
        visible: page.available
        Layout.fillWidth: true; spacing: 12
        SettingsLabel { text: qsTr("Swipe typing"); font.weight: Font.DemiBold; color: backend.foreground; wrapMode: Text.Wrap; Layout.fillWidth: true }
        SettingsSwitch {
            id: swipeSwitch
            objectName: "swipeSwitch"
            Accessible.name: qsTr("Swipe typing")
            checked: page.swipe; enabled: !page.busy
            onToggled: page.set("swipe", checked ? "on" : "off")
        }
    }
    SettingsLabel {
        visible: page.available
        text: qsTr("Hold the first letter, slide across the others and lift. Tapping works as before.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }

    RowLayout {
        visible: page.available
        Layout.fillWidth: true; spacing: 12; Layout.topMargin: 8
        SettingsLabel { text: qsTr("Learn my words"); font.weight: Font.DemiBold; color: page.swipe ? backend.foreground : backend.muted; wrapMode: Text.Wrap; Layout.fillWidth: true }
        SettingsSwitch {
            id: learnsSwitch
            objectName: "learnsSwitch"
            Accessible.name: qsTr("Learn my words")
            checked: page.learns; enabled: page.swipe && !page.busy
            onToggled: page.set("learns", checked ? "on" : "off")
        }
    }
    SettingsLabel {
        visible: page.available
        text: qsTr("A word you type twice letter by letter can be swiped from then on. The words stay on this phone, and passwords are never kept.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }

    SettingsLabel { visible: page.available; text: qsTr("English spelling"); font.weight: Font.DemiBold; color: page.swipe ? backend.foreground : backend.muted; Layout.fillWidth: true; Layout.topMargin: 8 }
    Flow {
        visible: page.available
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: [{ v: "any", t: qsTr("Any") }, { v: "british", t: qsTr("British") }, { v: "american", t: qsTr("American") }]
            delegate: SettingsButton {
                required property var modelData
                objectName: "spelling-" + modelData.v
                text: modelData.t; highlighted: page.spelling === modelData.v; enabled: page.swipe && !page.busy
                onClicked: if (page.spelling !== modelData.v) page.set("spelling", modelData.v)
            }
        }
    }
    Item { Layout.fillHeight: true }
}
