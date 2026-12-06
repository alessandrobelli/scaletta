import QtQuick

// A bare word to press, as everything around the text is: muted until
// pointed at, when it lights up on a small pill.
Item {
    id: control

    property var app
    property string text
    // Drawn in the text colour, as the tab or piece that is showing.
    property bool active: false
    property bool strong: false
    property bool underlined: false
    // At text scale 1.
    property int pixelSize: 12
    property string family: "IBM Plex Mono"
    property real restOpacity: 0.7
    // Longer words are cut short with an ellipsis; 0 for no limit.
    property real maxWidth: 0
    readonly property bool hovered: hover.hovered
    // Lit as when pointed at: by the pointer, or by Tab having come to it.
    readonly property bool lit: (hover.hovered || activeFocus) && enabled

    signal clicked()

    // Reached with Tab and pressed with Enter or Space, as well as clicked.
    activeFocusOnTab: true
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onSpacePressed: clicked()

    implicitWidth: label.width + app.scaledSize(12)
    implicitHeight: label.implicitHeight + app.scaledSize(6)

    Rectangle {
        anchors.fill: parent
        radius: control.app.scaledSize(4)
        color: control.app.panelColor
        visible: control.lit
    }

    Text {
        id: label
        anchors.centerIn: parent
        width: control.maxWidth > 0 ? Math.min(implicitWidth, control.maxWidth) : implicitWidth
        text: control.text
        elide: Text.ElideRight
        color: control.active || control.lit ? control.app.textColor : control.app.mutedColor
        opacity: control.active || control.lit ? 0.95 : control.restOpacity
        font.family: control.family
        font.pixelSize: control.app.scaledSize(control.pixelSize)
        font.bold: control.strong
        font.underline: control.underlined
    }

    HoverHandler {
        id: hover
        cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    TapHandler {
        enabled: control.enabled
        onTapped: control.clicked()
    }
}
