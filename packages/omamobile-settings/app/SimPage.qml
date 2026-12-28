// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import "."
// Which SIM slot the phone uses (backends/sim.sh). The modem starts anew on the other one, some ten seconds without a
// modem: the page says so and looks until it is back. On a phone that runs both SIMs at once the choice is which one has
// mobile data, and, with both in, which one new calls and texts use.
ColumnLayout {
    id: page
    spacing: 10
    property var slots: []
    property bool both: false        // the phone runs both slots at once
    property string texts: ""        // the slot for new calls and texts, "" with one SIM in
    readonly property int cards: slots.filter(s => s.card !== "").length
    property string status: qsTr("Reading the SIM slots...")
    property bool busy: false
    property int reqId: -1
    property string wanted: ""       // the slot being changed to
    property int patience: 0         // reads left before giving up on it
    readonly property bool switching: wanted !== ""
    function apply(r) {
        busy = false
        if (r.slots !== undefined && JSON.stringify(r.slots) !== JSON.stringify(slots)) slots = r.slots
        if (r.slots !== undefined) {
            both = r.both === true
            // The second SIM is away while the modem starts: its row stays
            if (!switching) texts = r.texts || ""
        }
        if (r.error) { wanted = ""; status = r.error; return }
        if (switching) {
            // The answer to the choice itself is what was asked for, not yet a modem that runs on it.
            const there = !choosing && r.slots !== undefined && r.slots.some(s => s.on && s.id === wanted)
            choosing = false
            if (!there && patience-- > 0) return
            wanted = ""
            status = there ? "" : qsTr("The modem hasn't come back yet. Restart the phone if it stays away.")
            return
        }
        if (r.available === true) status = ""
        else if (slots.length === 0) status = qsTr("There is no modem to ask.")
    }
    property bool choosing: false
    function refresh() {
        if (busy) return
        busy = true
        reqId = actions.run("sim", ["get"])
    }
    function use(id) {
        if (busy || switching) return
        busy = true; choosing = true; wanted = id; patience = 25
        status = qsTr("Changing to SIM %1. This takes up to a minute.").arg(id)
        reqId = actions.run("sim", ["set", id])
    }
    function useForTexts(id) {
        if (busy || switching) return
        busy = true
        reqId = actions.run("sim", ["texts", id])
    }
    Timer { interval: 3000; repeat: true; running: page.visible && Qt.application.state === Qt.ApplicationActive; onTriggered: page.refresh() }
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "sim" && id === page.reqId) page.apply(r) } }
    Component.onCompleted: refresh()
    SettingsLabel { visible: page.slots.length > 0; text: page.both ? qsTr("Use for mobile data") : qsTr("Use for calls, texts and mobile data"); font.weight: Font.DemiBold; color: backend.foreground; wrapMode: Text.Wrap; Layout.fillWidth: true }
    GridLayout {
        Layout.fillWidth: true
        columns: 2; columnSpacing: 8; rowSpacing: 8; uniformCellWidths: true
        Repeater {
            model: page.slots
            ColumnLayout {
                id: slot
                required property var modelData
                Layout.fillWidth: true; spacing: 4
                SettingsButton {
                    objectName: "sim-" + slot.modelData.id
                    Layout.fillWidth: true
                    text: qsTr("SIM %1").arg(slot.modelData.id)
                    highlighted: slot.modelData.on
                    enabled: !page.switching && (!page.both || slot.modelData.card !== "")
                    Accessible.checkable: true; Accessible.checked: highlighted
                    onClicked: if (!highlighted) page.use(slot.modelData.id)
                }
                SettingsLabel {
                    text: slot.modelData.card || qsTr("No card found")
                    color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true
                }
            }
        }
    }
    SettingsLabel { visible: page.texts !== ""; text: qsTr("Use for new calls and texts"); font.weight: Font.DemiBold; color: backend.foreground; wrapMode: Text.Wrap; Layout.fillWidth: true; Layout.topMargin: 8 }
    GridLayout {
        visible: page.texts !== ""
        Layout.fillWidth: true
        columns: 2; columnSpacing: 8; rowSpacing: 8; uniformCellWidths: true
        Repeater {
            model: page.slots
            SettingsButton {
                required property var modelData
                objectName: "texts-" + modelData.id
                Layout.fillWidth: true
                text: qsTr("SIM %1").arg(modelData.id)
                highlighted: modelData.id === page.texts
                enabled: !page.switching
                Accessible.checkable: true; Accessible.checked: highlighted
                onClicked: if (!highlighted) page.useForTexts(modelData.id)
            }
        }
    }
    SettingsLabel { visible: page.status !== ""; text: page.status; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    SettingsLabel {
        visible: page.slots.length > 0
        text: !page.both ? qsTr("One SIM works at a time. Calls and texts to the other one don't arrive.")
            : page.cards > 1 ? qsTr("Both SIMs are on. A reply goes out on the SIM its conversation is on. Calls on the SIM without mobile data need a 2G or 3G network for now.")
            : qsTr("With a second SIM in, calls and texts arrive on both.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    Item { Layout.fillHeight: true }
}
