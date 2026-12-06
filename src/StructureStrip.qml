import QtQuick
import QtQuick.Shapes

// The structure of the part being written, as one thin strip above the
// text: a segment per beat and a dashed bin for the pieces not placed yet.
// The open piece's beat stands taller. Nothing is labelled until the strip
// is pointed at, when a row of bare words under it names the part, the
// structure, the beat, and the pieces sitting there.
Item {
    id: strip

    property var app
    property var project
    property int kind: -1
    property int part: 0
    property string currentPath: ""
    property string currentTitle: ""
    // The beat the open piece sits on: -1 when unplaced, -2 when the piece
    // on screen cannot be moved (none is open, or its fields are showing).
    property int currentBeat: -2
    property color accent: "#00A2FF"
    // Until the first piece is placed, the words under the strip stay up
    // with a line saying what to do.
    property bool coach: false

    signal pieceRequested(string path)
    signal structureRequested()
    signal partRequested()
    signal moveRequested(int beat)
    signal newPieceRequested(string name, int beat)

    readonly property int revision: project ? project.revision : 0
    readonly property int partCount: {
        revision;
        return project ? project.parts.length : 0;
    }
    readonly property var partInfo: {
        revision;
        var parts = project ? project.parts : [];
        return part >= 0 && part < parts.length ? parts[part] : { name: "", structure: "" };
    }
    readonly property var beats: {
        revision;
        return project ? project.beats(partInfo.structure) : [];
    }
    readonly property var pieces: {
        revision;
        return project && kind >= 0 ? project.pieces(kind, part) : [];
    }

    // The open piece is where the writer just put it, even before the file
    // on disk says so.
    function beatFor(piece) {
        return piece.path === currentPath && currentBeat > -2 ? currentBeat : piece.beat;
    }

    function piecesOn(beat) {
        var found = [];
        for (var i = 0; i < pieces.length; ++i) {
            var at = beatFor(pieces[i]);
            if (at === beat || (beat === -1 && (at < 0 || at >= beats.length)))
                found.push(pieces[i]);
        }
        return found;
    }

    readonly property var counts: {
        var perBeat = [];
        for (var b = 0; b < beats.length; ++b)
            perBeat.push(0);
        var unplaced = 0;
        for (var i = 0; i < pieces.length; ++i) {
            var at = beatFor(pieces[i]);
            if (at >= 0 && at < perBeat.length)
                perBeat[at] += 1;
            else
                unplaced += 1;
        }
        return { beats: perBeat, unplaced: unplaced };
    }

    // The open piece's beat as the strip shows it.
    readonly property int shownBeat: {
        if (currentBeat > -2)
            return currentBeat;
        for (var i = 0; i < pieces.length; ++i) {
            if (pieces[i].path === currentPath)
                return pieces[i].beat;
        }
        return -2;
    }

    // The segment the words under the strip are about: the one pointed at,
    // or the open piece's. -1 is the bin, -2 none.
    property int pointed: -2
    readonly property int viewed: pointed > -2 ? pointed : shownBeat
    readonly property bool revealed: zone.hovered || nameField.activeFocus || coach || flashTimer.running
    property bool refShown: false
    property bool naming: false
    // Left of this, the line above the bar belongs to something else.
    property real tipClearX: -100000
    // The beat whose + was pressed: the pointer may wander while the name
    // is typed, and the piece still goes where it was asked for.
    property int namingBeat: -2
    // The name field is done with, one way or another: the keyboard goes
    // back to the text.
    signal namingDone()

    // Asked for from the keyboard: the name of a new piece for this beat.
    function startNaming(beat) {
        namingBeat = beat;
        naming = true;
        nameField.text = "";
        nameField.forceActiveFocus();
    }

    // The words under the strip, shown for a moment without the pointer:
    // after a key has moved the piece, they say where it is now.
    function flash() {
        flashTimer.restart();
    }

    Timer {
        id: flashTimer
        interval: 1800
    }

    function endNaming() {
        naming = false;
        nameField.text = "";
        nameField.focus = false;
        namingDone();
    }

    onRevealedChanged: {
        if (!revealed) {
            pointed = -2;
            naming = false;
        }
    }
    onPartChanged: pointed = -2
    onKindChanged: pointed = -2

    readonly property int barHeight: app.scaledSize(16)
    readonly property int restHeight: app.scaledSize(8)
    readonly property int gap: app.scaledSize(3)
    readonly property int binGap: app.scaledSize(9)
    readonly property int binWidth: app.scaledSize(34)
    readonly property real segmentWidth: beats.length > 0
        ? Math.max(2, (width - binWidth - binGap - gap * (beats.length - 1)) / beats.length)
        : 0
    readonly property int rowHeight: app.scaledSize(24)

    implicitHeight: barHeight + app.scaledSize(4) + rowHeight + app.scaledSize(18)

    function segmentCenter(index) {
        return index < 0 ? width - binWidth / 2 : index * (segmentWidth + gap) + segmentWidth / 2;
    }

    function label(index) {
        if (index === -1)
            return qsTr("Unplaced");
        return index >= 0 && index < beats.length ? beats[index].name : "";
    }

    HoverHandler { id: zone }

    Item {
        id: bar
        width: parent.width
        height: strip.barHeight

        HoverHandler { id: barHover }

        Repeater {
            model: strip.beats.length

            Item {
                id: segment
                required property int index
                readonly property bool current: index === strip.shownBeat
                readonly property int count: index < strip.counts.beats.length ? strip.counts.beats[index] : 0

                x: index * (strip.segmentWidth + strip.gap)
                width: strip.segmentWidth
                height: strip.barHeight

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: segment.current ? strip.barHeight : strip.restHeight
                    radius: strip.app.scaledSize(3)
                    color: segment.current || segment.count > 0 ? strip.accent : strip.app.panelColor
                    opacity: segment.current || segment.count === 0 ? 1 : 0.45

                    Behavior on height { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                }

                // The beat being looked at, when it is not the piece's own.
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: strip.restHeight
                    radius: strip.app.scaledSize(3)
                    color: "transparent"
                    border.width: strip.app.scaledSize(2)
                    border.color: strip.app.textColor
                    visible: strip.revealed && strip.viewed === segment.index && !segment.current
                }

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                    onHoveredChanged: if (hovered) strip.pointed = segment.index
                }
                TapHandler { onTapped: strip.pointed = segment.index }
            }
        }

        Item {
            id: bin
            readonly property bool current: strip.shownBeat === -1 && strip.currentPath.length > 0

            x: parent.width - width
            width: strip.binWidth
            height: strip.barHeight

            Shape {
                id: binShape
                readonly property real h: bin.current ? strip.barHeight : strip.restHeight
                readonly property real inset: strip.app.scaledSize(1) / 2
                anchors.bottom: parent.bottom
                width: parent.width
                height: h
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeWidth: strip.app.scaledSize(1)
                    strokeColor: strip.revealed && strip.viewed === -1 ? strip.app.textColor
                        : (strip.counts.unplaced > 0 || bin.current ? strip.accent : strip.app.mutedColor)
                    strokeStyle: ShapePath.DashLine
                    dashPattern: [3, 2]
                    fillColor: bin.current ? Qt.rgba(strip.accent.r, strip.accent.g, strip.accent.b, 0.25) : "transparent"
                    PathRectangle {
                        x: binShape.inset
                        y: binShape.inset
                        width: binShape.width - binShape.inset * 2
                        height: binShape.h - binShape.inset * 2
                        radius: strip.app.scaledSize(3)
                    }
                }
            }

            HoverHandler {
                cursorShape: Qt.PointingHandCursor
                onHoveredChanged: if (hovered) strip.pointed = -1
            }
            TapHandler { onTapped: strip.pointed = -1 }
        }

        HoverTip {
            id: beatTip
            app: strip.app
            // The row under the bar names the beat as well, so the label
            // gives way where it would cover something.
            shown: barHover.hovered && strip.pointed > -2 && x >= strip.tipClearX
            text: strip.label(strip.pointed)
            anchorX: strip.segmentCenter(strip.pointed)
            minX: 0
            maxX: bar.width
        }
    }

    Item {
        id: row
        y: strip.barHeight + strip.app.scaledSize(4)
        width: parent.width
        height: strip.rowHeight
        opacity: strip.revealed ? 1 : 0
        enabled: strip.revealed
        Behavior on opacity { NumberAnimation { duration: 120 } }

        Row {
            id: names
            height: parent.height

            WordButton {
                app: strip.app
                objectName: "stripPart"
                // In a narrow window the pieces of the beat need the room
                // more: the part's name goes first, then the structure's.
                // Both are on the dashboard and in the settings as well.
                visible: row.width >= strip.app.scaledSize(600)
                // Pressing it goes to the next part, when there is one.
                enabled: strip.partCount > 1
                anchors.verticalCenter: parent.verticalCenter
                maxWidth: Math.round(row.width * 0.16)
                text: strip.partInfo.name
                onClicked: strip.partRequested()
            }
            WordButton {
                app: strip.app
                objectName: "stripStructure"
                visible: row.width >= strip.app.scaledSize(520)
                anchors.verticalCenter: parent.verticalCenter
                maxWidth: Math.round(row.width * 0.18)
                text: strip.partInfo.structure
                underlined: true
                onClicked: strip.structureRequested()
            }
            WordButton {
                app: strip.app
                objectName: "stripBeat"
                anchors.verticalCenter: parent.verticalCenter
                visible: strip.viewed > -2
                maxWidth: Math.round(row.width * 0.22)
                text: strip.label(strip.viewed)
                strong: true
                active: true
                onClicked: strip.refShown = !strip.refShown
            }
            // A new piece starts on the beat being looked at. The + keeps
            // its place before the pieces, however many the beat holds.
            WordButton {
                app: strip.app
                objectName: "stripNew"
                anchors.verticalCenter: parent.verticalCenter
                visible: strip.viewed > -2 && !strip.naming
                text: "+"
                onClicked: {
                    strip.namingBeat = strip.viewed;
                    strip.naming = true;
                    nameField.text = "";
                    nameField.forceActiveFocus();
                }
            }
        }

        ListView {
            id: pieceList
            objectName: "stripPieces"
            x: names.width
            // What is left between the names and the words on the right.
            readonly property real room: Math.max(0, tail.x - x - strip.app.scaledSize(4))
            readonly property bool crowded: count > 0 && contentWidth > room + 1
            width: room
            height: parent.height
            // Every piece is made at once, so the width is the real one.
            cacheBuffer: 100000

            function scrollTo(x) {
                contentX = Math.max(0, Math.min(Math.max(0, contentWidth - width), x));
            }
            function page(direction) {
                scrollTo(contentX + direction * Math.max(width * 0.8, strip.app.scaledSize(60)));
            }
            onModelChanged: contentX = 0

            WheelHandler {
                enabled: pieceList.crowded
                onWheel: function(event) {
                    var step = event.angleDelta.x !== 0 ? event.angleDelta.x : event.angleDelta.y;
                    pieceList.scrollTo(pieceList.contentX - step);
                }
            }
            orientation: ListView.Horizontal
            clip: true
            visible: !strip.naming
            boundsBehavior: Flickable.StopAtBounds
            model: strip.viewed > -2 ? strip.piecesOn(strip.viewed) : []

            delegate: WordButton {
                required property var modelData
                app: strip.app
                height: pieceList.height
                maxWidth: strip.app.scaledSize(200)
                text: modelData.title
                active: modelData.path === strip.currentPath
                onClicked: strip.pieceRequested(modelData.path)
            }
        }

        // More pieces than fit: an arrow at the end that has more, drawn
        // over the list's edge so the row keeps its measure.
        Rectangle {
            visible: pieceList.visible && pieceList.crowded && pieceList.contentX > 0
            x: pieceList.x
            width: piecesBack.width
            height: parent.height
            color: strip.app.pageColor

            WordButton {
                id: piecesBack
                app: strip.app
                objectName: "stripPiecesBack"
                anchors.verticalCenter: parent.verticalCenter
                text: "‹"
                onClicked: pieceList.page(-1)
            }
        }
        Rectangle {
            visible: pieceList.visible && pieceList.crowded
                     && pieceList.contentX < pieceList.contentWidth - pieceList.width - 1
            x: pieceList.x + pieceList.width - width
            width: piecesOn.width
            height: parent.height
            color: strip.app.pageColor

            WordButton {
                id: piecesOn
                app: strip.app
                objectName: "stripPiecesOn"
                anchors.verticalCenter: parent.verticalCenter
                text: "›"
                onClicked: pieceList.page(1)
            }
        }

        // The new piece's name is typed where the pieces were listed.
        TextInput {
            id: nameField
            objectName: "stripNewName"
            visible: strip.naming
            x: pieceList.x + strip.app.scaledSize(6)
            width: Math.max(strip.app.scaledSize(60), Math.min(strip.app.scaledSize(220), row.width - x))
            anchors.verticalCenter: parent.verticalCenter
            color: strip.app.textColor
            selectionColor: strip.app.selectionFill
            selectedTextColor: strip.app.selectionTextColor
            font.family: "IBM Plex Mono"
            font.pixelSize: strip.app.scaledSize(12)
            clip: true
            onAccepted: {
                var name = text.trim();
                var beat = strip.namingBeat;
                strip.endNaming();
                if (name.length > 0)
                    strip.newPieceRequested(name, beat);
            }
            Keys.onEscapePressed: strip.endNaming()
            // Left some other way, by a click in the text: not kept waiting
            // out of sight for the next keys.
            onActiveFocusChanged: {
                if (activeFocus)
                    return;
                // Another window coming forward is not leaving the field.
                Qt.callLater(function() {
                    if (!nameField.activeFocus && strip.naming && strip.app.active)
                        strip.endNaming();
                });
            }

            Text {
                visible: nameField.text.length === 0
                text: qsTr("name, then Enter")
                color: strip.app.mutedColor
                opacity: 0.7
                font: nameField.font
            }
        }

        Row {
            id: tail
            anchors.right: parent.right
            height: parent.height

            WordButton {
                id: move
                app: strip.app
                objectName: "stripMove"
                anchors.verticalCenter: parent.verticalCenter
                visible: strip.currentBeat > -2 && strip.viewed > -2 && strip.viewed !== strip.currentBeat
                             && !strip.naming
                maxWidth: Math.min(strip.app.scaledSize(260), Math.round(row.width * 0.26))
                text: strip.viewed === -1 ? qsTr("take %1 off").arg(strip.currentTitle)
                                          : qsTr("move %1 here").arg(strip.currentTitle)
                onClicked: strip.moveRequested(strip.viewed)
            }
        }
    }

    // What belongs on the beat, from the structure's own note.
    Text {
        y: row.y + row.height
        x: strip.app.scaledSize(6)
        width: parent.width - x * 2
        visible: strip.revealed && text.length > 0
        text: strip.refShown && strip.viewed >= 0 && strip.viewed < strip.beats.length
            ? strip.beats[strip.viewed].ref
            : (!strip.coach ? ""
               : strip.currentBeat > -2 ? qsTr("Point at a beat, then press “move … here” to place this piece. + starts a new one there.")
                                        : qsTr("Point at a beat and press + to start a piece there."))
        elide: Text.ElideRight
        color: strip.app.mutedColor
        opacity: 0.8
        font.family: "IBM Plex Mono"
        font.pixelSize: strip.app.scaledSize(11)
    }
}
