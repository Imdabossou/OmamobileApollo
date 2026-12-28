// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import "."
// The equalizer for all sound (backends/equalizer.sh): seven levels, and presets under them where the thumb is. A slider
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
    signal levelsRead()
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
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "equalizer" && id === page.reqId) page.apply(r) } }
    Component.onCompleted: reqId = actions.run("equalizer", ["get"])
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
