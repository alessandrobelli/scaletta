import QtQuick

// What stands above a piece's text: its title, and under it the project's
// checklists as toggles. The toggles only show while the header is pointed
// at, or walked with the keyboard; away from it, the ticked ones stay as
// faint words and the rest go.
Item {
    id: header

    property var app
    property var project
    property string title

    readonly property bool hovered: hover.hovered
    // Walked with the keyboard: the toggles show as when pointed at, and
    // one of them is the one the keys act on.
    readonly property bool walking: walker.activeFocus
    readonly property bool shown: hover.hovered || walking
    property int current: 0
    // Done walking: the keyboard goes back to the text.
    signal walked()
    readonly property var lists: {
        project.revision;
        return project.checklists;
    }

    function ticked(key, item) {
        backend.pieceRevision;
        var values = backend.pieceList(key);
        for (var i = 0; i < values.length; ++i) {
            if (values[i].toLowerCase() === item.toLowerCase())
                return true;
        }
        return false;
    }

    // Every item of every checklist, in reading order.
    readonly property var flat: {
        var all = [];
        for (var l = 0; l < lists.length; ++l) {
            for (var i = 0; i < lists[l].items.length; ++i)
                all.push({ list: l, key: lists[l].key, item: lists[l].items[i] });
        }
        return all;
    }

    function firstOf(list) {
        for (var i = 0; i < flat.length; ++i) {
            if (flat[i].list === list)
                return i;
        }
        return 0;
    }

    // False when there is nothing to walk.
    function walk() {
        if (!backend.pieceMode || flat.length === 0)
            return false;
        current = Math.max(0, Math.min(current, flat.length - 1));
        walker.forceActiveFocus();
        return true;
    }

    Item {
        id: walker
        objectName: "checklistWalker"
        Keys.onPressed: function(event) {
            var count = header.flat.length;
            if (count === 0) {
                header.walked();
                return;
            }
            var at = Math.min(header.current, count - 1);
            if (event.key === Qt.Key_Right)
                header.current = (at + 1) % count;
            else if (event.key === Qt.Key_Left)
                header.current = (at + count - 1) % count;
            else if (event.key === Qt.Key_Down)
                header.current = header.firstOf((header.flat[at].list + 1) % header.lists.length);
            else if (event.key === Qt.Key_Up)
                header.current = header.firstOf((header.flat[at].list + header.lists.length - 1) % header.lists.length);
            else if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                header.toggle(header.flat[at].key, header.flat[at].item);
            else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Tab)
                header.walked();
            // Nothing else is passed on: a letter typed here is not text.
            event.accepted = true;
        }
    }

    function toggle(key, item) {
        var values = backend.pieceList(key);
        var kept = [];
        var found = false;
        for (var i = 0; i < values.length; ++i) {
            if (values[i].toLowerCase() === item.toLowerCase())
                found = true;
            else
                kept.push(values[i]);
        }
        if (!found)
            kept.push(item);
        backend.setPieceList(key, kept);
    }

    implicitHeight: column.implicitHeight + app.scaledSize(14)

    HoverHandler { id: hover }

    Column {
        id: column
        width: parent.width
        spacing: header.app.scaledSize(4)

        Item {
            width: parent.width
            height: titleText.implicitHeight

            Text {
                id: titleMark
                text: "# "
                color: header.app.mutedColor
                font: titleText.font
            }

            Text {
                id: titleText
                objectName: "pieceTitle"
                anchors.left: titleMark.right
                anchors.right: fields.left
                text: header.title
                elide: Text.ElideRight
                color: header.app.textColor
                font.family: backend.editorFont
                font.pixelSize: header.app.editorFontPixelSize
                font.bold: true
            }

            // The piece's own fields are kept in its frontmatter, out of
            // the way; this shows them as text to edit.
            WordButton {
                id: fields
                app: header.app
                objectName: "fieldsToggle"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                opacity: header.shown || backend.showFields ? 1 : 0
                active: backend.showFields
                text: qsTr("fields")
                pixelSize: 11
                onClicked: backend.showFields = !backend.showFields
            }
        }

        Repeater {
            model: backend.pieceMode ? header.lists : []

            Flow {
                id: listRow
                required property var modelData
                required property int index

                width: column.width
                spacing: header.app.scaledSize(14)

                Repeater {
                    model: listRow.modelData.items

                    Item {
                        id: toggleItem
                        required property string modelData
                        required property int index
                        readonly property bool on: header.ticked(listRow.modelData.key, modelData)
                        readonly property bool walkedTo: header.walking
                            && header.current === header.firstOf(listRow.index) + index

                        width: box.implicitWidth + word.implicitWidth
                        height: word.implicitHeight + header.app.scaledSize(4)
                        opacity: header.shown ? 1 : (on ? 0.55 : 0)
                        Behavior on opacity { NumberAnimation { duration: 120 } }

                        // The one the keys act on, lit as a pressed word is.
                        Rectangle {
                            visible: toggleItem.walkedTo
                            anchors.fill: parent
                            anchors.leftMargin: -header.app.scaledSize(5)
                            anchors.rightMargin: -header.app.scaledSize(5)
                            radius: header.app.scaledSize(4)
                            color: header.app.panelColor
                        }

                        Text {
                            id: box
                            anchors.verticalCenter: parent.verticalCenter
                            text: toggleItem.on ? "[x] " : "[ ] "
                            // Away from the header only the word is left.
                            opacity: header.shown ? 1 : 0
                            color: toggleItem.on ? header.app.textColor : header.app.mutedColor
                            font: word.font
                        }

                        Text {
                            id: word
                            anchors.left: box.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: toggleItem.modelData
                            color: toggleItem.on || toggleHover.hovered || toggleItem.walkedTo
                                ? header.app.textColor : header.app.mutedColor
                            font.family: "IBM Plex Mono"
                            font.pixelSize: header.app.scaledSize(12)
                        }

                        HoverHandler { id: toggleHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler {
                            enabled: hover.hovered
                            onTapped: header.toggle(listRow.modelData.key, toggleItem.modelData)
                        }
                    }
                }
            }
        }
    }
}
