import QtQuick

// The Scaletta mark, a staircase of four steps climbing to the right. It is
// the app's one animation: play() draws the steps one after the other.
Item {
    id: mark

    property color color: "#111314"
    // How long each step takes to rise.
    property int stepDuration: 90
    // 0 to 4: how many steps are standing, the last one possibly part way.
    property real drawn: 4
    readonly property bool playing: draw.running

    function play() {
        draw.restart();
    }

    implicitWidth: 16
    implicitHeight: 16

    NumberAnimation {
        id: draw
        target: mark
        property: "drawn"
        from: 0
        to: 4
        duration: mark.stepDuration * 4
    }

    Repeater {
        model: 4

        Rectangle {
            required property int index
            readonly property real grown: Math.max(0, Math.min(1, mark.drawn - index))

            // Whole pixels, so the silhouette has no seams between steps.
            x: Math.round(mark.width * index / 4)
            width: Math.round(mark.width * (index + 1) / 4) - x
            height: Math.round(mark.height * (index + 1) / 4 * grown)
            y: mark.height - height
            color: mark.color
        }
    }
}
