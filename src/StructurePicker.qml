import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Chooses the structure a part of the story follows, in the manner of the
// note switcher: press a row to use it, "edit" to open its note, or name a
// new one. A structure is a plain note with one `##` heading per beat.
Popup {
    id: picker

    property var app
    property var project
    property int part: 0

    signal chosen(string name)
    signal editRequested(string name)
    signal createRequested(string name)

    readonly property var partInfo: {
        var parts = project ? project.parts : [];
        return part >= 0 && part < parts.length ? parts[part] : { name: "", structure: "" };
    }
    readonly property int rowHeight: app.scaledSize(36)

    modal: true
    dim: false
    focus: true
    padding: 8
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // The row the arrow keys are on, -1 for none: Down and Up walk the
    // list from the name field, and Enter on an empty name takes that row.
    property int marked: -1

    onAboutToShow: {
        newName.text = "";
        newName.focus = true;
        marked = -1;
    }
    // Typing names a new structure without a click first.
    onOpened: newName.forceActiveFocus()

    background: Rectangle {
        radius: 9
        color: picker.app.panelColor
    }

    contentItem: Column {
        spacing: 0

        Text {
            width: parent.width
            height: picker.app.scaledSize(30)
            leftPadding: picker.app.scaledSize(10)
            verticalAlignment: Text.AlignVCenter
            text: qsTr("Structure for %1").arg(picker.partInfo.name)
            color: picker.app.mutedColor
            font.family: "IBM Plex Mono"
            font.pixelSize: picker.app.scaledSize(11)
        }

        ListView {
            id: list
            objectName: "structureList"
            width: parent.width
            height: Math.min(contentHeight, picker.rowHeight * 9)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: picker.project ? picker.project.structures : []

            delegate: Item {
                id: entry
                required property var modelData
                required property int index
                readonly property bool current: modelData.name.toLowerCase() === picker.partInfo.structure.toLowerCase()

                width: list.width
                height: picker.rowHeight

                Rectangle {
                    anchors.fill: parent
                    radius: 5
                    color: backend.themeAccent
                    opacity: entryHover.hovered || entry.index === picker.marked ? 0.16 : 0
                }

                HoverHandler { id: entryHover; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    onTapped: function(point) {
                        // A press on "edit" is that word's alone: it opens
                        // the note and leaves the part on its structure.
                        var at = editWord.mapFromItem(entry, point.position);
                        if (editWord.visible && editWord.contains(at))
                            return;
                        picker.close();
                        picker.chosen(entry.modelData.name);
                    }
                }

                Text {
                    id: entryName
                    anchors.left: parent.left
                    anchors.leftMargin: picker.app.scaledSize(10)
                    anchors.verticalCenter: parent.verticalCenter
                    text: entry.modelData.name
                    color: picker.app.textColor
                    font.family: "IBM Plex Mono"
                    font.pixelSize: picker.app.scaledSize(13)
                    font.bold: entry.current
                }

                Text {
                    anchors.left: entryName.right
                    anchors.leftMargin: picker.app.scaledSize(12)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("%n beats", "", entry.modelData.beats)
                    color: picker.app.mutedColor
                    font.family: "IBM Plex Mono"
                    font.pixelSize: picker.app.scaledSize(11)
                }

                WordButton {
                    id: editWord
                    app: picker.app
                    anchors.right: parent.right
                    anchors.rightMargin: picker.app.scaledSize(4)
                    anchors.verticalCenter: parent.verticalCenter
                    visible: entryHover.hovered
                    text: qsTr("edit")
                    pixelSize: 11
                    onClicked: {
                        picker.close();
                        picker.editRequested(entry.modelData.name);
                    }
                }
            }
        }

        Rectangle {
            width: parent.width
            height: 1
            color: picker.app.mutedColor
            opacity: 0.2
        }

        Item {
            width: parent.width
            height: picker.rowHeight

            TextInput {
                id: newName
                objectName: "newStructureName"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: picker.app.scaledSize(10)
                anchors.rightMargin: picker.app.scaledSize(10)
                anchors.verticalCenter: parent.verticalCenter
                color: picker.app.textColor
                selectionColor: picker.app.selectionFill
                selectedTextColor: picker.app.selectionTextColor
                font.family: "IBM Plex Mono"
                font.pixelSize: picker.app.scaledSize(13)
                clip: true
                onAccepted: {
                    var name = text.trim();
                    if (name.length === 0) {
                        if (picker.marked >= 0 && picker.marked < list.count) {
                            var chosen = list.model[picker.marked].name;
                            picker.close();
                            picker.chosen(chosen);
                        }
                        return;
                    }
                    picker.close();
                    picker.createRequested(name);
                }
                Keys.onDownPressed: {
                    picker.marked = Math.min(list.count - 1, picker.marked + 1);
                    list.positionViewAtIndex(picker.marked, ListView.Contain);
                }
                Keys.onUpPressed: {
                    picker.marked = Math.max(-1, picker.marked - 1);
                    if (picker.marked >= 0)
                        list.positionViewAtIndex(picker.marked, ListView.Contain);
                }

                Text {
                    visible: newName.text.length === 0
                    text: qsTr("New structure: type its name, then Enter. ↓ walks the list.")
                    color: picker.app.mutedColor
                    font: newName.font
                }
            }
        }
    }
}
