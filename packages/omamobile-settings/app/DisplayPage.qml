// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import "."
ColumnLayout {
    id: page
    spacing: 14
    property int brightness: -1
    property int refresh: -1
    property var rates: []
    property string doubleTap: ""     // "on", "off", or "" where the phone can't do it
    property string auto: ""          // the same, for automatic brightness
    property string light: ""         // and for the notification light
    property string saver: ""         // and for the backlight saving
    property string fit: ""           // and for windows that need more than the screen
    property string status: qsTr("Reading the display...")
    property bool busy: true
    property int reqId: -1
    readonly property var levels: [10, 25, 50, 75, 100]
    function apply(r) {
        busy = false
        if (r.error) { status = r.error; return }
        if (r.brightness === undefined || r.refresh === undefined) { status = qsTr("The display backend gave no values."); return }
        brightness = r.brightness; refresh = r.refresh; rates = r.rates || []
        doubleTap = typeof r.doubletap === "boolean" ? (r.doubletap ? "on" : "off") : ""
        auto = typeof r.auto === "boolean" ? (r.auto ? "on" : "off") : ""
        light = typeof r.light === "boolean" ? (r.light ? "on" : "off") : ""
        saver = typeof r.saver === "boolean" ? (r.saver ? "on" : "off") : ""
        fit = typeof r.fit === "boolean" ? (r.fit ? "on" : "off") : ""
        status = rates.length > 1 ? qsTr("Tap a value; it applies at once. The refresh rate lasts until the phone is turned or the session restarts.")
                                  : qsTr("Tap a value; it applies at once.")
    }
    Connections { target: actions; function onFinished(tool, r, id) { if (tool === "display" && id === page.reqId) page.apply(r) } }
    Component.onCompleted: reqId = actions.run("display", ["get"])
    SettingsLabel { text: qsTr("Brightness"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true }
    Flow {
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: page.levels
            delegate: SettingsButton {
                required property int modelData
                text: modelData + "%"; highlighted: page.brightness === modelData; enabled: !page.busy
                onClicked: { page.busy = true; page.reqId = actions.run("display", ["set", "brightness", String(modelData)]) }
            }
        }
    }
    SettingsLabel {
        visible: page.auto !== ""
        text: qsTr("Automatic brightness"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8
    }
    Flow {
        visible: page.auto !== ""
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: [{ v: "on", t: qsTr("On") }, { v: "off", t: qsTr("Off") }]
            delegate: SettingsButton {
                required property var modelData
                text: modelData.t; highlighted: page.auto === modelData.v; enabled: !page.busy
                onClicked: if (page.auto !== modelData.v) { page.busy = true; page.reqId = actions.run("display", ["set", "auto", modelData.v]) }
            }
        }
    }
    SettingsLabel {
        visible: page.auto === "on"
        text: qsTr("Follows the light around you. Move the brightness slider whenever it's not right, and it learns how bright you like it.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    SettingsLabel {
        visible: page.rates.length > 1
        text: qsTr("Refresh rate"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8
    }
    Flow {
        visible: page.rates.length > 1
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: page.rates
            delegate: SettingsButton {
                required property int modelData
                text: modelData + " Hz"; highlighted: page.refresh === modelData; enabled: !page.busy
                onClicked: { page.busy = true; page.reqId = actions.run("display", ["set", "refresh", String(modelData)]) }
            }
        }
    }
    SettingsLabel {
        visible: page.doubleTap !== ""
        text: qsTr("Double tap to wake"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8
    }
    Flow {
        visible: page.doubleTap !== ""
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: [{ v: "on", t: qsTr("On") }, { v: "off", t: qsTr("Off") }]
            delegate: SettingsButton {
                required property var modelData
                text: modelData.t; highlighted: page.doubleTap === modelData.v; enabled: !page.busy
                onClicked: if (page.doubleTap !== modelData.v) { page.busy = true; page.reqId = actions.run("display", ["set", "doubletap", modelData.v]) }
            }
        }
    }
    SettingsLabel {
        visible: page.saver !== ""
        text: qsTr("Backlight saving"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8
    }
    Flow {
        visible: page.saver !== ""
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: [{ v: "on", t: qsTr("On") }, { v: "off", t: qsTr("Off") }]
            delegate: SettingsButton {
                required property var modelData
                text: modelData.t; highlighted: page.saver === modelData.v; enabled: !page.busy
                onClicked: if (page.saver !== modelData.v) { page.busy = true; page.reqId = actions.run("display", ["set", "saver", modelData.v]) }
            }
        }
    }
    SettingsLabel {
        visible: page.light !== ""
        text: qsTr("Notification light"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8
    }
    Flow {
        visible: page.light !== ""
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: [{ v: "on", t: qsTr("On") }, { v: "off", t: qsTr("Off") }]
            delegate: SettingsButton {
                required property var modelData
                text: modelData.t; highlighted: page.light === modelData.v; enabled: !page.busy
                onClicked: if (page.light !== modelData.v) { page.busy = true; page.reqId = actions.run("display", ["set", "light", modelData.v]) }
            }
        }
    }
    SettingsLabel {
        visible: page.fit !== ""
        text: qsTr("Fit windows to the screen"); font.weight: Font.DemiBold; color: backend.foreground; Layout.fillWidth: true; Layout.topMargin: 8
    }
    Flow {
        visible: page.fit !== ""
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: [{ v: "on", t: qsTr("On") }, { v: "off", t: qsTr("Off") }]
            delegate: SettingsButton {
                required property var modelData
                text: modelData.t; highlighted: page.fit === modelData.v; enabled: !page.busy
                onClicked: if (page.fit !== modelData.v) { page.busy = true; page.reqId = actions.run("display", ["set", "fit", modelData.v]) }
            }
        }
    }
    SettingsLabel {
        visible: page.fit !== ""
        text: qsTr("A desktop app that needs more than the screen is drawn smaller, so that all of it is there.")
        color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true
    }
    SettingsLabel { text: page.status; color: backend.muted; font.pixelSize: SettingsStyle.fontPx(13); wrapMode: Text.Wrap; Layout.fillWidth: true }
    Item { Layout.fillHeight: true }
}
