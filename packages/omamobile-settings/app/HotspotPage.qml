// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import "."
// The Wi-Fi hotspot (backends/hotspot.sh): on or off, its name and password, and a code another phone's camera joins it
// with. The password and the code, which holds it, show only when asked for.
ColumnLayout {
    id: page
    spacing: 10
    property bool available: false
    property bool on: false
    property string name: ""      // what the phone holds
    property string password: ""
    property var qr: []
    property string status: qsTr("Reading the hotspot...")
    property bool busy: false
    property int reqId: -1
    property bool showCode: false
    readonly property bool changed: nameField.text !== name || passwordField.text !== password
    readonly property bool fits: nameField.text.trim() !== "" && passwordField.text.length >= 8
    function apply(r) {
        // what is being typed stays; a field that wasn't touched follows the phone
        const nameKept = nameField.text === name, passwordKept = passwordField.text === password
        busy = false
        if (r.available !== undefined) available = r.available === true
        if (available) {
            on = r.on === true
            name = r.name || ""
            password = r.password || ""
            qr = r.qr || []
            if (nameKept) nameField.text = name
            if (passwordKept) passwordField.text = password
        }
        toggle.checked = on
        status = r.error ? r.error : available ? "" : qsTr("This phone's Wi-Fi can't be a hotspot.")
    }
    function ask(verb, input, say) {
        if (busy) return
        busy = true
        status = say
        reqId = actions.run("hotspot", [verb], input)
    }
    function save() {
        if (changed && fits) ask("set", JSON.stringify({ name: nameField.text, password: passwordField.text }), qsTr("Saving..."))
    }
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "hotspot" && id === page.reqId) page.apply(r) } }
    // The quick settings tile switches it too
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive && page.available) page.ask("get", "", page.status) } }
    Component.onCompleted: ask("get", "", status)
    RowLayout {
        visible: page.available
        Layout.fillWidth: true; spacing: 12
        SettingsLabel { text: qsTr("Hotspot"); font.weight: Font.DemiBold; color: backend.foreground; wrapMode: Text.Wrap; Layout.fillWidth: true }
        SettingsSwitch {
            id: toggle
            objectName: "hotspotSwitch"
            Accessible.name: qsTr("Wi-Fi hotspot")
            enabled: !page.busy
            onToggled: page.ask(checked ? "on" : "off", "", checked ? qsTr("Starting...") : qsTr("Stopping..."))
        }
    }
    SettingsLabel {
        visible: page.available
        text: qsTr("Other devices use this phone's mobile data. The phone leaves its own Wi-Fi network while the hotspot is on.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    SettingsLabel { visible: page.available; text: qsTr("Name"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8 }
    SettingsTextField {
        id: nameField
        objectName: "hotspotName"
        visible: page.available
        Layout.fillWidth: true
        maximumLength: 32
        Accessible.name: qsTr("Hotspot name")
        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        onAccepted: page.save()
    }
    SettingsLabel { visible: page.available; text: qsTr("Password"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8 }
    RowLayout {
        visible: page.available
        Layout.fillWidth: true; spacing: 8
        SettingsTextField {
            id: passwordField
            objectName: "hotspotPassword"
            Layout.fillWidth: true
            maximumLength: 63
            echoMode: reveal.shown ? TextInput.Normal : TextInput.Password
            Accessible.name: qsTr("Hotspot password")
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhSensitiveData
            onAccepted: page.save()
        }
        SettingsButton {
            id: reveal
            objectName: "hotspotReveal"
            property bool shown: false
            text: shown ? qsTr("Hide") : qsTr("Show")
            Accessible.name: shown ? qsTr("Hide the password") : qsTr("Show the password")
            onClicked: shown = !shown
        }
    }
    SettingsLabel {
        visible: page.available && passwordField.text.length < 8
        text: qsTr("At least 8 characters.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    GridLayout {
        visible: page.available
        Layout.fillWidth: true; Layout.topMargin: 8
        columns: 2; columnSpacing: 8; uniformCellWidths: true
        SettingsButton {
            objectName: "hotspotSave"
            Layout.fillWidth: true
            text: qsTr("Save")
            enabled: !page.busy && page.changed && page.fits
            onClicked: page.save()
        }
        SettingsButton {
            objectName: "hotspotCode"
            Layout.fillWidth: true
            text: page.showCode ? qsTr("Hide QR code") : qsTr("Show QR code")
            enabled: page.qr.length > 0
            onClicked: page.showCode = !page.showCode
        }
    }
    SettingsLabel { visible: page.status !== ""; text: page.status; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    // Dark on white in every theme: some cameras read no other. Four modules of white around it are part of the code.
    Rectangle {
        objectName: "hotspotQr"
        visible: page.available && page.showCode && page.qr.length > 0
        Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 8
        readonly property int modules: page.qr.length + 8
        readonly property int unit: Math.max(2, Math.floor(Math.min(page.width, 320) / modules))
        implicitWidth: unit * modules; implicitHeight: unit * modules
        color: "white"
        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("QR code to join the hotspot")
        Canvas {
            anchors.fill: parent
            property var rows: page.qr
            onRowsChanged: requestPaint()
            onVisibleChanged: if (visible) requestPaint()
            onPaint: {
                const c = getContext("2d"), u = parent.unit
                c.reset()
                c.fillStyle = "black"
                rows.forEach((row, y) => { for (let x = 0; x < row.length; x++) if (row[x] === "1") c.fillRect((x + 4) * u, (y + 4) * u, u, u) })
            }
        }
    }
    SettingsLabel {
        visible: page.available && page.showCode && page.qr.length > 0
        text: page.changed ? qsTr("The code is for the name and password last saved.") : qsTr("Scan it with another phone's camera to join.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    Item { Layout.fillHeight: true }
}
