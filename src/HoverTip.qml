import QtQuick

// The app's own label for what is pointed at, in place of the system
// tooltip: a small panel that sits above its parent.
Rectangle {
    id: tip

    property var app
    property string text
    property bool shown: false
    // Where on the parent the label is centred.
    property real anchorX: parent ? parent.width / 2 : 0
    // The label never runs past these, in the parent's coordinates.
    property real minX: -100000
    property real maxX: 100000

    visible: shown && text.length > 0
    z: 50
    width: tipText.implicitWidth + app.scaledSize(14)
    height: tipText.implicitHeight + app.scaledSize(8)
    x: Math.round(Math.max(minX, Math.min(maxX - width, anchorX - width / 2)))
    y: -height - app.scaledSize(5)
    radius: app.scaledSize(4)
    color: app.panelColor

    Text {
        id: tipText
        anchors.centerIn: parent
        text: tip.text
        color: tip.app.textColor
        font.family: "IBM Plex Mono"
        font.pixelSize: tip.app.scaledSize(11)
    }
}
