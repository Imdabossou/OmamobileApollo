// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import "."
// The volumes (backends/volume.sh), where a slider applies while it moves. Where sound plays and which microphone records (backends/audio.sh); devices that come and go are followed while the
// page is up. How good Bluetooth headphones with LDAC sound (backends/btquality.sh). Then the equalizer for all sound (backends/equalizer.sh): seven levels, and presets under them where the thumb is. A slider
// applies when it is let go (or moved with the keys) and makes the preset "Custom", which keeps the levels set by hand.
ColumnLayout {
    id: page
    spacing: 10
    property bool available: false
    property var levels: [0, 0, 0, 0, 0, 0, 0] // what plays, in dB
    property string preset: ""
    property var presets: []
    property string status: qsTr("Reading the equalizer...")
    property bool busy: true
    property int reqId: -1
    readonly property var bands: [qsTr("Under 75 Hz"), qsTr("75–175 Hz"), qsTr("175–350 Hz"), qsTr("350–900 Hz"), qsTr("900–1750 Hz"), qsTr("1.75–3.5 kHz"), qsTr("Over 3.5 kHz")]
    readonly property var names: ({ flat: qsTr("Default"), rock: qsTr("Rock"), jazz: qsTr("Jazz"), pop: qsTr("Pop"), classical: qsTr("Classical"), hiphop: qsTr("Hip Hop"), blues: qsTr("Blues"), electronic: qsTr("Electronic"), country: qsTr("Country"), dance: qsTr("Dance"), metal: qsTr("Metal"), custom: qsTr("Custom") })
    property var outputs: []
    property var inputs: []
    property string deviceStatus: ""
    property bool deviceBusy: false
    property int deviceReq: -1
    signal levelsRead()
    property var volumes: ({}) // per cent, by kind
    property bool volumesRead: false
    property bool volumeBusy: false
    property bool volumeReading: false
    property int volumeReq: -1
    property var volumeNext: null // let go while another was on its way
    property string volumeStatus: ""
    signal volumesCame()
    property string btQuality: "" // "" until read, and where it can't be chosen
    property string btStatus: ""
    property bool btBusy: false
    property int btReq: -1
    function applyBt(r) {
        btBusy = false
        if (r.available !== undefined) btQuality = r.available === true ? r.quality : ""
        btStatus = r.error || ""
    }
    function chooseBt(id) {
        if (btBusy) return
        btBusy = true
        btReq = actions.run("btquality", ["set", id])
    }
    function applyVolumes(r) {
        volumeBusy = false
        volumesRead = true
        if (volumeNext) { const n = volumeNext; volumeNext = null; setVolume(n.kind, n.value, true); return }
        if (r.available === true) volumes = r
        volumeStatus = r.error ? r.error : ""
        volumesCame()
    }
    function setVolume(kind, value, last) {
        const v = Math.min(100, Math.max(0, Math.round(value)))
        if (volumeBusy && !volumeReading) { if (last) volumeNext = { kind: kind, value: v }; return }
        volumeBusy = true; volumeReading = false
        volumeReq = actions.run("volume", ["set", kind, String(v)])
    }
    function refreshVolumes() {
        if (volumeBusy) return
        volumeBusy = true; volumeReading = true
        volumeReq = actions.run("volume", ["get"])
    }
    function applyDevices(r) {
        deviceBusy = false
        // only on a change, or the buttons are made anew under a finger
        if (r.outputs !== undefined && JSON.stringify(r.outputs) !== JSON.stringify(outputs)) outputs = r.outputs
        if (r.inputs !== undefined && JSON.stringify(r.inputs) !== JSON.stringify(inputs)) inputs = r.inputs
        if (r.error || !refreshing) deviceStatus = r.error || ""
        refreshing = false
    }
    property bool refreshing: false
    function refresh() {
        if (deviceBusy) return
        deviceBusy = true; refreshing = true
        deviceReq = actions.run("audio", ["get"])
    }
    function use(kind, id) {
        // a choice goes before a reading under way, whose answer is then dropped
        if (deviceBusy && !refreshing) return
        deviceBusy = true; refreshing = false
        deviceReq = actions.run("audio", ["set", kind, id])
    }
    Timer { interval: 3000; repeat: true; running: page.visible && Qt.application.state === Qt.ApplicationActive; onTriggered: { page.refresh(); page.refreshVolumes() } }
    function apply(r) {
        busy = false
        if (r.available !== undefined) available = r.available === true
        if (r.levels !== undefined && r.levels.length === 7) levels = r.levels
        if (r.presets !== undefined) presets = r.presets
        if (r.preset !== undefined) preset = r.preset
        levelsRead() // the sliders go back to what plays, also after a set that failed
        status = r.error ? r.error : available ? "" : qsTr("Settings cannot change the sound on this phone.")
    }
    function choose(id) {
        if (busy) return
        busy = true
        reqId = actions.run("equalizer", ["set", "preset", id])
    }
    function commit(band, value) {
        const v = Math.min(10, Math.max(-10, Math.round(value * 2) / 2))
        if (busy || v === levels[band]) { levelsRead(); return }
        busy = true
        let word = ""
        for (let i = 0; i < 7; i++) word += String(Math.round((i === band ? v : levels[i]) * 2 + 20)).padStart(2, "0")
        reqId = actions.run("equalizer", ["set", "levels", word])
    }
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "equalizer" && id === page.reqId) page.apply(r); if (tool === "audio" && id === page.deviceReq) page.applyDevices(r); if (tool === "volume" && id === page.volumeReq) page.applyVolumes(r); if (tool === "btquality" && id === page.btReq) page.applyBt(r) } }
    Component.onCompleted: { refresh(); refreshVolumes(); btReq = actions.run("btquality", ["get"]); reqId = actions.run("equalizer", ["get"]) }
    component Devices: ColumnLayout {
        id: group
        property string title
        property string kind
        property var devices
        visible: devices.length > 0
        Layout.fillWidth: true; Layout.bottomMargin: 6; spacing: 10
        SettingsLabel { text: group.title; font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true }
        GridLayout {
            Layout.fillWidth: true
            columns: 2; columnSpacing: 8; rowSpacing: 8; uniformCellWidths: true
            Repeater {
                model: group.devices
                SettingsButton {
                    required property var modelData
                    objectName: group.kind + "-" + modelData.id
                    Layout.fillWidth: true
                    text: modelData.name
                    highlighted: modelData.on
                    Accessible.checkable: true; Accessible.checked: highlighted
                    onClicked: if (!highlighted) page.use(group.kind, modelData.id)
                }
            }
            Item { visible: group.devices.length === 1; Layout.fillWidth: true } // one device: half the width, as with two
        }
    }
    SettingsLabel { text: qsTr("Volume"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true }
    Repeater {
        model: [{ kind: "media", name: qsTr("Media") }, { kind: "ring", name: qsTr("Ringtone") }, { kind: "alarm", name: qsTr("Alarms") }]
        RowLayout {
            id: volumeRow
            required property var modelData
            readonly property bool known: page.volumes[modelData.kind] !== undefined
            visible: known || !page.volumesRead // there from the start, so that nothing moves
            Layout.fillWidth: true; spacing: 10
            SettingsLabel { text: volumeRow.modelData.name; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.preferredWidth: SettingsStyle.fontPx(92) }
            SettingsSlider {
                id: volumeSlider
                objectName: "volumeSlider-" + volumeRow.modelData.kind
                Layout.fillWidth: true
                Accessible.name: volumeRow.modelData.name
                from: 0; to: 100; stepSize: 1; snapMode: T.Slider.SnapAlways
                enabled: volumeRow.known
                onPressedChanged: if (!pressed) page.setVolume(volumeRow.modelData.kind, value, true)
                onMoved: page.setVolume(volumeRow.modelData.kind, value, !pressed)
                Connections { target: page; function onVolumesCame() { if (!volumeSlider.pressed && volumeRow.known) volumeSlider.value = page.volumes[volumeRow.modelData.kind] } }
            }
            SettingsLabel {
                text: volumeRow.known ? qsTr("%1 %").arg(Math.round(volumeSlider.value)) : ""
                color: backend.foreground; horizontalAlignment: Text.AlignRight
                font.pixelSize: SettingsStyle.fontPx(13); Layout.preferredWidth: SettingsStyle.fontPx(38)
            }
        }
    }
    SettingsLabel {
        visible: page.volumes.ring !== undefined || !page.volumesRead
        text: qsTr("Notifications use the ringtone's volume. The volume keys change what is sounding: media, or the ringtone or alarm while it rings. A call has its own volume, which they change during the call.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    SettingsLabel { visible: page.volumeStatus !== ""; text: page.volumeStatus; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    Devices { title: qsTr("Play on"); kind: "output"; devices: page.outputs }
    Devices { title: qsTr("Microphone"); kind: "input"; devices: page.inputs }
    SettingsLabel {
        visible: page.inputs.length > 1
        text: qsTr("A Bluetooth headset's microphone lowers its sound to call quality while it records.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    SettingsLabel { visible: page.deviceStatus !== ""; text: page.deviceStatus; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    ColumnLayout {
        visible: page.btQuality !== ""
        Layout.fillWidth: true; Layout.bottomMargin: 6; spacing: 10
        SettingsLabel { text: qsTr("Bluetooth quality"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true }
        GridLayout {
            Layout.fillWidth: true
            columns: 3; columnSpacing: 8; rowSpacing: 8; uniformCellWidths: true
            Repeater {
                model: [{ id: "auto", name: qsTr("Adaptive") }, { id: "hq", name: qsTr("Highest") }, { id: "mq", name: qsTr("Far reach") }]
                SettingsButton {
                    required property var modelData
                    objectName: "btquality-" + modelData.id
                    Layout.fillWidth: true
                    text: modelData.name
                    highlighted: page.btQuality === modelData.id
                    Accessible.checkable: true; Accessible.checked: highlighted
                    onClicked: if (!highlighted) page.chooseBt(modelData.id)
                }
            }
        }
        SettingsLabel {
            text: qsTr("For headphones with LDAC. Adaptive follows the connection. Highest is always 990 kbit/s and cuts out sooner. Far reach is always 330 kbit/s.")
            color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
        }
        SettingsLabel { visible: page.btStatus !== ""; text: page.btStatus; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    }
    SettingsLabel { visible: page.available; text: qsTr("Equalizer"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true }
    Repeater {
        model: page.available ? page.bands : []
        RowLayout {
            id: row
            required property int index
            required property string modelData
            Layout.fillWidth: true; spacing: 10
            SettingsLabel { text: row.modelData; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); Layout.preferredWidth: SettingsStyle.fontPx(92) }
            SettingsSlider {
                id: slider
                objectName: "equalizerSlider" + row.index
                Layout.fillWidth: true
                Accessible.name: row.modelData
                from: -10; to: 10; stepSize: 0.5; snapMode: T.Slider.SnapAlways
                value: page.levels[row.index]
                enabled: !page.busy
                onPressedChanged: if (!pressed) page.commit(row.index, value)
                onMoved: if (!pressed) page.commit(row.index, value) // the arrow keys
                Connections { target: page; function onLevelsRead() { slider.value = page.levels[row.index] } }
            }
            SettingsLabel {
                objectName: "equalizerValue" + row.index
                text: (slider.value > 0 ? "+" : "") + slider.value.toFixed(1).replace("-", "\u2212")
                color: backend.foreground; horizontalAlignment: Text.AlignRight
                font.pixelSize: SettingsStyle.fontPx(13); Layout.preferredWidth: SettingsStyle.fontPx(38)
            }
        }
    }
    GridLayout {
        visible: page.available
        Layout.fillWidth: true; Layout.topMargin: 6
        columns: 3; columnSpacing: 8; rowSpacing: 8; uniformCellWidths: true
        Repeater {
            model: page.available ? page.presets.concat(["custom"]) : []
            SettingsButton {
                required property string modelData
                objectName: "preset-" + modelData
                Layout.fillWidth: true
                text: page.names[modelData] || modelData
                highlighted: page.preset === modelData
                Accessible.checkable: true; Accessible.checked: highlighted
                onClicked: page.choose(modelData)
            }
        }
    }
    SettingsLabel {
        visible: page.available
        text: qsTr("For everything the phone plays, also on headphones. A raised band makes the rest a little quieter, so nothing distorts.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    SettingsLabel { visible: page.status !== ""; text: page.status; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    Item { Layout.fillHeight: true }
}
