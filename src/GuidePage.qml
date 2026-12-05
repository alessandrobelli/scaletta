import QtQuick

// The way in. A new window with no project opens here, and it reads like a
// note: either just write, or set up a story in three answers, each one
// pressed where it stands and saved at once. A project that already has
// folders of notes is shown them, so setting it up is choosing, not typing.
Flickable {
    id: guide

    property var app
    property var project

    signal writeRequested()
    signal folderRequested()
    // The kind's tab to open, or -1 for plain writing.
    signal finished(int kind)

    // Kinds of piece to start from when the folder has none to offer.
    readonly property var starterKinds: ["Quests", "Chapters", "Scenes", "Characters", "Notes"]
    readonly property var starterLists: [
        { name: qsTr("Senses"), items: qsTr("sight, sound, touch, smell, taste"),
          why: qsTr("which senses a piece speaks to") },
        { name: qsTr("Stage"), items: qsTr("idea, draft, revised, done"),
          why: qsTr("how far along a piece is") }
    ]

    readonly property int revision: project ? project.revision : 0
    readonly property var kinds: { revision; return project.kinds; }
    readonly property var lists: { revision; return project.checklists; }
    readonly property var found: { revision; return project.folders(); }
    readonly property var structures: { revision; return project.structures; }
    readonly property string structure: {
        revision;
        var parts = project.parts;
        return parts.length > 0 ? parts[0].structure : "";
    }
    // Folders offered to start in: the usual ones the project does not have.
    readonly property var starters: {
        var offered = [];
        for (var i = 0; i < starterKinds.length; ++i) {
            var taken = false;
            for (var f = 0; f < found.length; ++f) {
                // "30 Notes" already is the Notes this would offer.
                if (tabName(found[f].name).toLowerCase() === starterKinds[i].toLowerCase())
                    taken = true;
            }
            if (!taken)
                offered.push(starterKinds[i]);
        }
        return offered;
    }

    function kindFor(folder) {
        for (var i = 0; i < kinds.length; ++i) {
            if (kinds[i].folder.toLowerCase() === folder.toLowerCase())
                return i;
        }
        return -1;
    }

    // "30 Notes" is a fine folder and a poor tab: the tab is "Notes".
    function tabName(folder) {
        var name = folder.replace(/^[\d.\s_-]+/, "").trim();
        return name.length > 0 ? name : folder;
    }

    function toggleKind(folder) {
        var index = kindFor(folder);
        if (index >= 0) {
            project.removeKind(index);
            return;
        }
        project.addKind();
        var added = project.kinds.length - 1;
        project.setKindFolder(added, folder);
        project.setKindName(added, tabName(folder));
    }

    function listFor(name) {
        for (var i = 0; i < lists.length; ++i) {
            if (lists[i].name.toLowerCase() === name.toLowerCase())
                return i;
        }
        return -1;
    }

    function toggleList(starter) {
        var index = listFor(starter.name);
        if (index >= 0) {
            project.removeChecklist(index);
            return;
        }
        project.addChecklist();
        var added = project.checklists.length - 1;
        project.setChecklistItems(added, starter.items);
        project.setChecklistName(added, starter.name);
    }

    contentWidth: width
    contentHeight: page.y + page.height + app.scaledSize(80)
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    component Heading: Item {
        property string text
        property string mark: "##"
        width: page.width
        height: headingText.implicitHeight + guide.app.scaledSize(22)

        Text {
            id: headingMark
            anchors.bottom: parent.bottom
            text: parent.mark + " "
            color: guide.app.mutedColor
            font: headingText.font
        }
        Text {
            id: headingText
            anchors.left: headingMark.right
            anchors.bottom: parent.bottom
            text: parent.text
            color: guide.app.textColor
            font.family: backend.editorFont
            font.pixelSize: guide.app.editorFontPixelSize
            font.bold: true
        }
    }

    component Say: Text {
        width: page.width
        topPadding: guide.app.scaledSize(2)
        bottomPadding: guide.app.scaledSize(8)
        wrapMode: Text.Wrap
        color: guide.app.mutedColor
        opacity: 0.9
        font.family: "IBM Plex Mono"
        font.pixelSize: guide.app.scaledSize(12)
        lineHeight: 1.3
    }

    // One answer: a box, a name, and a few words about it.
    component Choice: Item {
        id: choice
        property bool on: false
        // One of several, as a structure is, rather than any number.
        property bool single: false
        property string name
        property string note
        signal toggled()

        width: page.width
        height: guide.app.scaledSize(30)

        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: -guide.app.scaledSize(8)
            anchors.rightMargin: -guide.app.scaledSize(8)
            radius: guide.app.scaledSize(4)
            color: guide.app.panelColor
            visible: choiceHover.hovered
        }
        Text {
            id: choiceBox
            anchors.verticalCenter: parent.verticalCenter
            text: choice.single ? (choice.on ? "(•) " : "( ) ") : (choice.on ? "[x] " : "[ ] ")
            color: choice.on ? guide.app.textColor : guide.app.mutedColor
            font.family: "IBM Plex Mono"
            font.pixelSize: guide.app.scaledSize(13)
        }
        Text {
            id: choiceName
            anchors.left: choiceBox.right
            anchors.verticalCenter: parent.verticalCenter
            text: choice.name
            color: choice.on || choiceHover.hovered ? guide.app.textColor : guide.app.mutedColor
            font.family: "IBM Plex Mono"
            font.pixelSize: guide.app.scaledSize(13)
            font.bold: choice.on
        }
        Text {
            anchors.left: choiceName.right
            anchors.leftMargin: guide.app.scaledSize(14)
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: choice.note
            elide: Text.ElideRight
            color: guide.app.mutedColor
            opacity: 0.8
            font.family: "IBM Plex Mono"
            font.pixelSize: guide.app.scaledSize(11)
        }
        HoverHandler { id: choiceHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: choice.toggled() }
    }

    Column {
        id: page
        x: Math.round((guide.width - width) / 2)
        y: Math.max(app.scaledSize(20), Math.round(app.height * 0.05) - app.footerHeight)
        width: app.editorWidth

        Row {
            height: guide.app.scaledSize(40)
            spacing: guide.app.scaledSize(14)

            StepsMark {
                id: mark
                anchors.verticalCenter: parent.verticalCenter
                width: guide.app.scaledSize(26)
                height: guide.app.scaledSize(26)
                color: guide.app.textColor
                stepDuration: 110
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "Scaletta"
                color: guide.app.textColor
                font.family: backend.editorFont
                font.pixelSize: Math.round(guide.app.editorFontPixelSize * 1.25)
                font.bold: true
            }
        }
        Say {
            text: qsTr("A quiet page to write on, and a way to know where each piece of a story sits.")
        }

        // Before a folder is chosen: the two ways to begin.
        Column {
            width: page.width
            visible: !guide.project.enabled

            Heading { text: qsTr("Just write") }
            Say { text: qsTr("Nothing to set up. An empty page, saved where you choose.") }
            WordButton {
                app: guide.app
                objectName: "guideWrite"
                x: -guide.app.scaledSize(6)
                text: qsTr("→ start writing")
                active: true
                pixelSize: 13
                onClicked: guide.writeRequested()
            }

            Heading { text: qsTr("Or set up a story") }
            Say {
                text: qsTr("A story is a folder of Markdown notes: quests, chapters, scenes, whatever you call your pieces. Choose that folder, new or already full, and Scaletta asks three short questions. Its answers are kept in the folder as a note, Scaletta.md, and nothing else in it is touched.")
            }
            WordButton {
                app: guide.app
                objectName: "guideFolder"
                x: -guide.app.scaledSize(6)
                text: qsTr("→ choose the story's folder")
                active: true
                pixelSize: 13
                onClicked: guide.folderRequested()
            }
        }

        // With a folder: three answers, each kept as it is pressed.
        Column {
            width: page.width
            visible: guide.project.enabled

            Say {
                text: qsTr("Setting up %1. Press an answer to choose it; everything here can be changed later in Settings.").arg(guide.project.name)
            }

            Heading { text: qsTr("1 · What are your pieces?") }
            Say {
                text: guide.found.length > 0
                    ? qsTr("Each kind of piece gets its own tab. These folders already hold notes: tick the ones whose notes are pieces of the story.")
                    : qsTr("Each kind of piece gets its own tab and its own folder. Tick the kinds you write; the folder is made with the first piece.")
            }
            Repeater {
                model: guide.found
                Choice {
                    required property var modelData
                    objectName: "guideFolderChoice"
                    on: guide.kindFor(modelData.name) >= 0
                    name: modelData.name
                    note: qsTr("%n notes", "", modelData.notes)
                    onToggled: {
                        var folder = modelData.name;
                        Qt.callLater(function() { guide.toggleKind(folder); });
                    }
                }
            }
            Repeater {
                model: guide.starters
                Choice {
                    required property string modelData
                    objectName: "guideStarterChoice"
                    on: guide.kindFor(modelData) >= 0
                    name: modelData
                    note: qsTr("new folder")
                    onToggled: {
                        var folder = modelData;
                        Qt.callLater(function() { guide.toggleKind(folder); });
                    }
                }
            }

            Heading { text: qsTr("2 · What shape does the story have?") }
            Say {
                text: qsTr("A structure is a list of beats to place your pieces on. It shows as a thin strip above the text and never writes anything for you. Start with one; a story in several parts, each with its own structure, is set in Settings.")
            }
            Repeater {
                model: guide.structures
                Choice {
                    required property var modelData
                    objectName: "guideStructureChoice"
                    single: true
                    on: modelData.name.toLowerCase() === guide.structure.toLowerCase()
                    name: modelData.name
                    note: qsTr("%n beats", "", modelData.beats) + (modelData.about.length > 0 ? " · " + modelData.about : "")
                    onToggled: {
                        var name = modelData.name;
                        Qt.callLater(function() { guide.project.setPartStructure(0, name); });
                    }
                }
            }

            Heading { text: qsTr("3 · Anything to watch in every piece?") }
            Say {
                text: qsTr("Optional. A checklist shows as toggles under a piece's title, and the dashboard counts them.")
            }
            Repeater {
                model: guide.starterLists
                Choice {
                    required property var modelData
                    objectName: "guideListChoice"
                    on: guide.listFor(modelData.name) >= 0
                    name: modelData.name
                    note: modelData.items + " · " + modelData.why
                    onToggled: {
                        var starter = modelData;
                        Qt.callLater(function() { guide.toggleList(starter); });
                    }
                }
            }
            Repeater {
                // Lists the project already has that are not starters.
                model: guide.lists.filter(function(list) {
                    for (var i = 0; i < guide.starterLists.length; ++i) {
                        if (guide.starterLists[i].name.toLowerCase() === list.name.toLowerCase())
                            return false;
                    }
                    return true;
                })
                Choice {
                    required property var modelData
                    on: true
                    name: modelData.name
                    note: modelData.itemsText
                    onToggled: {
                        var name = modelData.name;
                        Qt.callLater(function() { guide.project.removeChecklist(guide.listFor(name)); });
                    }
                }
            }

            Heading { text: qsTr("Then") }
            Say {
                textFormat: Text.StyledText
                text: guide.kinds.length > 0
                    ? qsTr("Open a tab, point at the strip, and press <b>+</b> on a beat to start a piece there. On a piece that exists, point at a beat and press <b>move … here</b>.")
                    : qsTr("Tick at least one kind of piece above to get its tab, or just write for now.")
            }
            WordButton {
                app: guide.app
                objectName: "guideDone"
                x: -guide.app.scaledSize(6)
                text: guide.kinds.length > 0 ? qsTr("→ open %1").arg(guide.kinds[0].name) : qsTr("→ start writing")
                active: true
                pixelSize: 13
                onClicked: guide.finished(guide.kinds.length > 0 ? 0 : -1)
            }
        }
    }

    onVisibleChanged: if (visible) mark.play()
}
