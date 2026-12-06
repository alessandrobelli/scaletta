import QtQuick

// The project's settings, laid out as a note and typed in place: the parts
// of the story and their structures, the kinds of piece, the checklists,
// and how the app looks. They are kept in the project folder as the note
// Scaletta.md, so they travel with the writing.
Flickable {
    id: settings

    property var app
    property var project

    signal folderRequested()
    signal folderOffRequested()
    signal structureRequested(int part)
    signal fontRequested()
    signal guideRequested()

    readonly property var swatches: [
        { name: qsTr("Blue"), color: "#00A2FF" },
        { name: qsTr("Turquoise"), color: "#16E7CF" },
        { name: qsTr("Green"), color: "#61D836" },
        { name: qsTr("Yellow"), color: "#FAE232" },
        { name: qsTr("Orange"), color: "#FF644E" },
        { name: qsTr("Pink"), color: "#EF5FA7" }
    ]

    readonly property int revision: project ? project.revision : 0
    readonly property var parts: { revision; return project.parts; }
    readonly property var kinds: { revision; return project.kinds; }
    readonly property var lists: { revision; return project.checklists; }
    readonly property int nameWidth: Math.min(app.scaledSize(190), Math.round(app.editorWidth * 0.3))
    readonly property int valueSize: Math.round(app.editorFontPixelSize * 0.85)

    contentWidth: width
    contentHeight: page.y + page.height + app.scaledSize(80)
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    // Adding or removing a row rebuilds the rows, so it is done once the
    // press is over, and after whatever was being typed has been kept.
    function later(change) {
        settings.forceActiveFocus();
        Qt.callLater(change);
    }

    component Heading: Item {
        property string text
        property string mark: "##"
        width: page.width
        height: headingText.implicitHeight + settings.app.scaledSize(20)

        Text {
            id: headingMark
            anchors.bottom: parent.bottom
            text: parent.mark + " "
            color: settings.app.mutedColor
            font: headingText.font
        }
        Text {
            id: headingText
            anchors.left: headingMark.right
            anchors.bottom: parent.bottom
            text: parent.text
            color: settings.app.textColor
            font.family: backend.editorFont
            font.pixelSize: settings.app.editorFontPixelSize
            font.bold: true
        }
    }

    // Read-only: what the section above it is for.
    component Help: Text {
        width: page.width
        bottomPadding: settings.app.scaledSize(6)
        wrapMode: Text.Wrap
        color: settings.app.mutedColor
        opacity: 0.85
        font.family: "IBM Plex Mono"
        font.pixelSize: settings.app.scaledSize(12)
        lineHeight: 1.25
    }

    // A value typed where it stands, kept when Enter is pressed or the
    // field is left.
    component Field: TextInput {
        id: field
        property string value
        property string placeholder
        signal edited(string text)

        text: value
        // Tab goes on to the next field.
        activeFocusOnTab: true
        // Back to what is saved, and following it again: assigning the
        // value would stop the field following the project.
        function reset() {
            text = Qt.binding(function() { return field.value; });
        }
        anchors.verticalCenter: parent.verticalCenter
        // A long value shows from its start, not from where typing would go on.
        onTextChanged: if (!activeFocus) cursorPosition = 0
        color: settings.app.textColor
        selectionColor: settings.app.selectionFill
        selectedTextColor: settings.app.selectionTextColor
        selectByMouse: true
        clip: true
        font.family: backend.editorFont
        font.pixelSize: settings.valueSize
        onEditingFinished: {
            var typed = text.trim();
            if (typed.length > 0 && typed !== value)
                edited(typed);
            // Emptied, or refused by the project (which says why): the
            // field shows what is saved, not what was asked for.
            if (text !== value)
                reset();
        }
        // Escape is this field's while it is typed in, not the window's
        // way out of the page, which would keep the text instead.
        Keys.onShortcutOverride: function(event) {
            if (event.key === Qt.Key_Escape)
                event.accepted = true;
        }
        Keys.onEscapePressed: function(event) {
            reset();
            focus = false;
            event.accepted = true;
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.bottom
            height: 1
            color: settings.app.mutedColor
            opacity: field.activeFocus ? 0.7 : (fieldHover.hovered ? 0.35 : 0)
        }
        HoverHandler { id: fieldHover; cursorShape: Qt.IBeamCursor }

        Text {
            visible: field.text.length === 0 && !field.activeFocus
            text: field.placeholder
            color: settings.app.mutedColor
            opacity: 0.6
            font: field.font
        }
    }

    component Line: Item {
        id: line
        default property alias content: lineRow.data
        property bool removable: true
        signal removeRequested()

        width: page.width
        height: settings.valueSize + settings.app.scaledSize(16)

        HoverHandler { id: lineHover }

        Row {
            id: lineRow
            anchors.verticalCenter: parent.verticalCenter
            spacing: settings.app.scaledSize(16)
        }

        WordButton {
            app: settings.app
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: line.removable
            opacity: lineHover.hovered ? 1 : 0
            text: "×"
            pixelSize: 15
            onClicked: line.removeRequested()
        }
    }

    component Caption: Text {
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        color: settings.app.mutedColor
        font.family: "IBM Plex Mono"
        font.pixelSize: settings.app.scaledSize(12)
    }

    Column {
        id: page
        x: Math.round((settings.width - width) / 2)
        y: Math.max(app.scaledSize(20), Math.round(app.height * 0.05) - app.footerHeight)
        width: app.editorWidth

        // Without a folder there is no project, only how the app looks.
        Heading {
            mark: "#"
            visible: !settings.project.enabled
            text: "Scaletta"
        }
        Help {
            visible: !settings.project.enabled
            text: qsTr("Choose the folder your project lives in. Its settings are kept there as a note called Scaletta.md, and Ctrl+O finds any note in it.")
        }
        WordButton {
            app: settings.app
            objectName: "chooseFolder"
            visible: !settings.project.enabled
            x: -settings.app.scaledSize(6)
            text: qsTr("+ choose a folder")
            pixelSize: 13
            onClicked: settings.folderRequested()
        }
        WordButton {
            app: settings.app
            visible: !settings.project.enabled
            x: -settings.app.scaledSize(6)
            text: qsTr("guide")
            pixelSize: 13
            onClicked: settings.guideRequested()
        }

        Item {
            visible: settings.project.enabled
            width: page.width
            height: nameField.implicitHeight + settings.app.scaledSize(8)

            Text {
                id: nameMark
                anchors.verticalCenter: parent.verticalCenter
                text: "# "
                color: settings.app.mutedColor
                font: nameField.font
            }
            Field {
                id: nameField
                objectName: "projectName"
                anchors.left: nameMark.right
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                value: settings.project.name
                font.pixelSize: settings.app.editorFontPixelSize
                font.bold: true
                onEdited: function(text) { settings.project.name = text; }
            }
        }
        Row {
            visible: settings.project.enabled
            x: -settings.app.scaledSize(6)

            WordButton {
                app: settings.app
                objectName: "projectFolder"
                text: settings.project.folder
                maxWidth: page.width - settings.app.scaledSize(90)
                onClicked: settings.folderRequested()
            }
            WordButton {
                app: settings.app
                text: qsTr("close")
                onClicked: settings.folderOffRequested()
            }
            WordButton {
                app: settings.app
                objectName: "openGuide"
                text: qsTr("guide")
                onClicked: settings.guideRequested()
            }
        }

        Column {
            width: page.width
            visible: settings.project.enabled

            Heading { text: qsTr("Parts") }
            Help {
                text: qsTr("A part is a stretch of the story. Each part follows one structure, and that structure's beats are the strip above the text.")
            }
            Repeater {
                // By count, so a row lives through a change to another row
                // and the field clicked into next keeps the keyboard.
                model: settings.parts.length

                Line {
                    id: partLine
                    required property int index
                    readonly property var modelData: settings.parts[index] || ({ name: "", structure: "" })
                    removable: settings.parts.length > 1
                    onRemoveRequested: {
                        var row = partLine.index;
                        settings.later(function() { settings.project.removePart(row); });
                    }

                    Field {
                        objectName: "partName"
                        width: settings.nameWidth
                        value: partLine.modelData.name
                        onEdited: function(text) { settings.project.setPartName(partLine.index, text); }
                    }
                    WordButton {
                        app: settings.app
                        objectName: "partStructure"
                        anchors.verticalCenter: parent.verticalCenter
                        text: partLine.modelData.structure
                        underlined: true
                        active: true
                        family: backend.editorFont
                        pixelSize: Math.round(settings.valueSize / settings.app.textScale)
                        onClicked: settings.structureRequested(partLine.index)
                    }
                }
            }
            WordButton {
                app: settings.app
                objectName: "addPart"
                x: -settings.app.scaledSize(6)
                text: qsTr("+ part")
                pixelSize: 13
                onClicked: settings.later(function() { settings.project.addPart(); })
            }

            Heading { text: qsTr("Pieces") }
            Help {
                text: qsTr("Each kind of piece gets its own tab and reads one folder. Every file in that folder is a piece you can place on a beat.")
            }
            Repeater {
                model: settings.kinds.length

                Line {
                    id: kindLine
                    required property int index
                    readonly property var modelData: settings.kinds[index] || ({ name: "", folder: "" })
                    onRemoveRequested: {
                        var row = kindLine.index;
                        settings.later(function() { settings.project.removeKind(row); });
                    }

                    Field {
                        objectName: "kindName"
                        width: settings.nameWidth
                        value: kindLine.modelData.name
                        onEdited: function(text) { settings.project.setKindName(kindLine.index, text); }
                    }
                    Caption { text: qsTr("folder") }
                    Field {
                        objectName: "kindFolder"
                        width: page.width - settings.nameWidth - settings.app.scaledSize(150)
                        value: kindLine.modelData.folder
                        onEdited: function(text) { settings.project.setKindFolder(kindLine.index, text); }
                    }
                }
            }
            WordButton {
                app: settings.app
                objectName: "addKind"
                x: -settings.app.scaledSize(6)
                text: qsTr("+ piece")
                pixelSize: 13
                onClicked: settings.later(function() { settings.project.addKind(); })
            }

            Heading { text: qsTr("Checklists") }
            Help {
                text: qsTr("Each checklist shows as toggles under a piece's title. Items are separated by commas. Respell one item and the pieces that have it ticked follow.")
            }
            Repeater {
                model: settings.lists.length

                Line {
                    id: listLine
                    required property int index
                    readonly property var modelData: settings.lists[index] || ({ name: "", itemsText: "" })
                    onRemoveRequested: {
                        var row = listLine.index;
                        settings.later(function() { settings.project.removeChecklist(row); });
                    }

                    Field {
                        objectName: "checklistName"
                        width: settings.nameWidth
                        value: listLine.modelData.name
                        onEdited: function(text) { settings.project.setChecklistName(listLine.index, text); }
                    }
                    Field {
                        objectName: "checklistItems"
                        width: page.width - settings.nameWidth - settings.app.scaledSize(60)
                        value: listLine.modelData.itemsText
                        onEdited: function(text) { settings.project.setChecklistItems(listLine.index, text); }
                    }
                }
            }
            WordButton {
                app: settings.app
                objectName: "addChecklist"
                x: -settings.app.scaledSize(6)
                text: qsTr("+ checklist")
                pixelSize: 13
                onClicked: settings.later(function() { settings.project.addChecklist(); })
            }

            Heading { text: qsTr("Dashboard") }
            Help {
                text: qsTr("Nothing to set here. The dashboard builds itself from the three sections above.")
            }
            Help {
                textFormat: Text.StyledText
                text: "<b>" + qsTr("Structure") + "</b> "
                    + qsTr("counts the pieces placed on each beat of the part, one row per kind of piece.")
                    + "<br><b>" + qsTr("One panel per checklist") + "</b> "
                    + qsTr("counts how many pieces have each item ticked.")
                    + "<br><b>" + qsTr("Words") + "</b> "
                    + qsTr("counts the words in each piece's text.")
            }
        }

        Heading { text: qsTr("Style") }
        Help {
            text: qsTr("How the app looks: the writing font, its size, and the colour of the structure strip.")
        }
        Line {
            removable: false
            Caption { width: settings.app.scaledSize(70); text: qsTr("Font") }
            WordButton {
                app: settings.app
                objectName: "styleFont"
                anchors.verticalCenter: parent.verticalCenter
                text: backend.editorFont
                family: backend.editorFont
                pixelSize: Math.round(settings.valueSize / settings.app.textScale)
                restOpacity: 0.9
                active: true
                onClicked: settings.fontRequested()
            }
        }
        Line {
            removable: false
            Caption { width: settings.app.scaledSize(70); text: qsTr("Size") }
            WordButton {
                app: settings.app
                objectName: "sizeDown"
                anchors.verticalCenter: parent.verticalCenter
                text: "−"
                pixelSize: 15
                onClicked: backend.decreaseTextSize()
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("%1 px").arg(settings.app.editorFontPixelSize)
                color: settings.app.textColor
                font.family: backend.editorFont
                font.pixelSize: settings.valueSize
            }
            WordButton {
                app: settings.app
                objectName: "sizeUp"
                anchors.verticalCenter: parent.verticalCenter
                text: "+"
                pixelSize: 15
                onClicked: backend.increaseTextSize()
            }
        }
        Line {
            removable: false
            Caption { width: settings.app.scaledSize(70); text: qsTr("Colour") }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: settings.app.scaledSize(4)

                Repeater {
                    model: settings.swatches

                    Item {
                        id: swatch
                        required property var modelData
                        readonly property bool chosen: backend.stripColor.toUpperCase() === modelData.color.toUpperCase()

                        objectName: "swatch"
                        width: settings.app.scaledSize(30)
                        height: settings.app.scaledSize(30)

                        Rectangle {
                            anchors.centerIn: parent
                            width: settings.app.scaledSize(swatch.chosen ? 26 : 22)
                            height: width
                            radius: width / 2
                            color: "transparent"
                            border.width: settings.app.scaledSize(2)
                            border.color: settings.app.textColor
                            visible: swatch.chosen || swatchHover.hovered
                            opacity: swatch.chosen ? 1 : 0.4
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: settings.app.scaledSize(14)
                            height: width
                            radius: width / 2
                            color: swatch.modelData.color
                        }
                        HoverHandler { id: swatchHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: backend.stripColor = swatch.modelData.color }
                        HoverTip {
                            app: settings.app
                            shown: swatchHover.hovered
                            text: swatch.modelData.name
                        }
                    }
                }
            }
        }
    }
}
