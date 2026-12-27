// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import "."
// The on-screen keyboard (backends/keyboard.sh): its height, with a field to try it, and where it has swipe typing,
// that on or off, the English spelling it gives and whether it learns words. The values shown are the ones read back
// after each change.
ColumnLayout {
    id: page
    spacing: 14
    property bool available: false
    property bool swipes: false        // the keyboard has swipe typing
    property int tall: 100             // its height in percent, held upright
    property int wide: 100             // and on its side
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
            swipes = available && r.swipes === true
            if (available && r.tall > 0) tall = r.tall
            if (available && r.wide > 0) wide = r.wide
            swipe = available && r.swipe === true
            learns = available && r.learns === true
            spelling = available && typeof r.spelling === "string" ? r.spelling : ""
        }
        // a tap on a switch broke its binding; the answer puts it back, so it shows what the keyboard does
        swipeSwitch.checked = Qt.binding(() => page.swipe)
        learnsSwitch.checked = Qt.binding(() => page.learns)
        tallSize.show(tall)
        wideSize.show(wide)
        status = r.error ? r.error : available ? "" : qsTr("Settings cannot change this keyboard.")
    }
    function set(key, value) {
        if (busy) return
        busy = true
        reqId = actions.run("keyboard", ["set", key, value])
    }
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "keyboard" && id === page.reqId) page.apply(r) } }
    Component.onCompleted: reqId = actions.run("keyboard", ["get"])
    SettingsLabel { visible: page.status !== ""; text: page.status; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }

    // One height: the slider applies when it is let go (or moved with the keys).
    component SizeRow: ColumnLayout {
        id: row
        property string key: ""
        property string title: ""
        property int held: 100
        function show(v) { slider.value = v }
        function commit(value) {
            const v = Math.min(200, Math.max(80, Math.round(value / 10) * 10))
            if (page.busy || v === held) { slider.value = held; return }
            page.set(key, String(v))
        }
        visible: page.available
        Layout.fillWidth: true; spacing: 4
        RowLayout {
            Layout.fillWidth: true; spacing: 12
            SettingsLabel { text: row.title; font.weight: Font.DemiBold; color: backend.foreground; wrapMode: Text.Wrap; Layout.fillWidth: true }
            SettingsLabel { objectName: row.key + "Value"; text: Math.round(slider.value) + "\u00a0%"; color: backend.foreground }
        }
        SettingsSlider {
            id: slider
            objectName: row.key + "Slider"
            Layout.fillWidth: true
            Accessible.name: row.title
            from: 80; to: 200; stepSize: 10; snapMode: T.Slider.SnapAlways
            value: 100
            enabled: !page.busy
            onPressedChanged: if (!pressed) row.commit(value)
            onMoved: if (!pressed) row.commit(value) // the arrow keys
        }
    }
    SizeRow { id: tallSize; objectName: "tallSize"; key: "tall"; title: qsTr("Height, held upright"); held: page.tall }
    SizeRow { id: wideSize; objectName: "wideSize"; key: "wide"; title: qsTr("Height, on its side"); held: page.wide }
    SettingsTextField {
        objectName: "tryField"
        visible: page.available
        Layout.fillWidth: true
        placeholderText: qsTr("Tap here to try it")
    }
    SettingsLabel {
        visible: page.available
        text: qsTr("The keyboard never takes more than two thirds of the screen.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }

    RowLayout {
        visible: page.swipes
        Layout.fillWidth: true; spacing: 12; Layout.topMargin: 8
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
        visible: page.swipes
        text: qsTr("Hold the first letter, slide across the others and lift. Tapping works as before.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }

    RowLayout {
        visible: page.swipes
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
        visible: page.swipes
        text: qsTr("A word you type twice letter by letter can be swiped from then on. The words stay on this phone, and passwords are never kept.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }

    SettingsLabel { visible: page.swipes; text: qsTr("English spelling"); font.weight: Font.DemiBold; color: page.swipe ? backend.foreground : backend.muted; Layout.fillWidth: true; Layout.topMargin: 8 }
    Flow {
        visible: page.swipes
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
