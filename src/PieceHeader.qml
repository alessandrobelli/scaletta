import QtQuick

// What stands above a piece's text: its title, and under it the project's
// checklists as toggles. The toggles only show while the header is pointed
// at; away from it, the ticked ones stay as faint words and the rest go.
Item {
    id: header

    property var app
    property var project
    property string title

    readonly property bool hovered: hover.hovered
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
                opacity: hover.hovered || backend.showFields ? 1 : 0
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

                width: column.width
                spacing: header.app.scaledSize(14)

                Repeater {
                    model: listRow.modelData.items

                    Item {
                        id: toggleItem
                        required property string modelData
                        readonly property bool on: header.ticked(listRow.modelData.key, modelData)

                        width: box.implicitWidth + word.implicitWidth
                        height: word.implicitHeight + header.app.scaledSize(4)
                        opacity: hover.hovered ? 1 : (on ? 0.55 : 0)
                        Behavior on opacity { NumberAnimation { duration: 120 } }

                        Text {
                            id: box
                            anchors.verticalCenter: parent.verticalCenter
                            text: toggleItem.on ? "[x] " : "[ ] "
                            // Away from the header only the word is left.
                            opacity: hover.hovered ? 1 : 0
                            color: toggleItem.on ? header.app.textColor : header.app.mutedColor
                            font: word.font
                        }

                        Text {
                            id: word
                            anchors.left: box.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: toggleItem.modelData
                            color: toggleItem.on || toggleHover.hovered ? header.app.textColor : header.app.mutedColor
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
