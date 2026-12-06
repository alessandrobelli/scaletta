import QtQuick

// The project in numbers, built from the files alone: where the pieces sit
// on the structure, what is ticked on them, and how much is written. Each
// panel is one number and one chart; what it counts is said only when the
// panel is pointed at.
Flickable {
    id: dash

    property var app
    property var project
    property int part: 0
    property color accent: "#00A2FF"

    signal partRequested()
    signal structureRequested()

    // One colour per panel, so no panel needs a legend.
    readonly property var listColors: ["#00AB8E", "#FF644E"]
    readonly property color wordsColor: "#EF5FA7"

    // Read only while the page is up: every save moves the revision on, and
    // a page nobody is looking at has no reason to count the project again.
    readonly property int revision: visible && project ? project.revision : -1
    readonly property var partInfo: {
        revision;
        var parts = project ? project.parts : [];
        return part >= 0 && part < parts.length ? parts[part] : { name: "", structure: "" };
    }
    readonly property int partCount: revision < 0 ? 0 : project.parts.length
    readonly property var beats: revision < 0 ? [] : project.beats(partInfo.structure)
    readonly property var rows: revision < 0 ? [] : project.beatCounts(part)
    readonly property var placed: revision < 0 ? ({ placed: 0, total: 0 }) : project.placedCount(part)
    readonly property var lists: revision < 0 ? [] : project.checklistCounts()
    readonly property var words: revision < 0 ? [] : project.wordCounts()
    readonly property int totalWords: {
        var sum = 0;
        for (var i = 0; i < words.length; ++i)
            sum += words[i].words;
        return sum;
    }
    readonly property int mostOnABeat: {
        var most = 1;
        for (var r = 0; r < rows.length; ++r) {
            for (var c = 0; c < rows[r].counts.length; ++c)
                most = Math.max(most, rows[r].counts[c]);
        }
        return most;
    }
    readonly property int mostWords: {
        var most = 1;
        for (var i = 0; i < words.length; ++i)
            most = Math.max(most, words[i].words);
        return most;
    }

    readonly property int pad: app.scaledSize(22)
    readonly property int gutter: app.scaledSize(20)
    readonly property real pageWidth: Math.min(width - 96, app.scaledSize(940))
    readonly property real halfWidth: pageWidth >= app.scaledSize(620) ? (pageWidth - gutter) / 2 : pageWidth

    contentWidth: width
    contentHeight: page.y + page.height + app.scaledSize(60)
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    component Panel: Rectangle {
        id: panel
        property string label
        property string hint
        property string figure
        property string caption
        default property alias content: body.data
        readonly property bool hovered: panelHover.hovered

        height: body.y + body.height + dash.pad
        radius: dash.app.scaledSize(8)
        color: Qt.rgba(dash.app.panelColor.r, dash.app.panelColor.g, dash.app.panelColor.b, 0.45)

        HoverHandler { id: panelHover }

        Text {
            id: panelLabel
            x: dash.pad
            y: dash.pad - dash.app.scaledSize(4)
            text: panel.label
            color: dash.app.mutedColor
            font.family: "IBM Plex Mono"
            font.pixelSize: dash.app.scaledSize(11)
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 1
        }
        Text {
            anchors.left: panelLabel.right
            anchors.leftMargin: dash.app.scaledSize(8)
            anchors.right: parent.right
            anchors.rightMargin: dash.pad
            anchors.baseline: panelLabel.baseline
            text: "· " + panel.hint
            elide: Text.ElideRight
            color: dash.app.mutedColor
            opacity: panelHover.hovered ? 0.8 : 0
            Behavior on opacity { NumberAnimation { duration: 120 } }
            font.family: "IBM Plex Mono"
            font.pixelSize: dash.app.scaledSize(11)
        }

        Text {
            id: panelFigure
            x: dash.pad
            anchors.top: panelLabel.bottom
            anchors.topMargin: dash.app.scaledSize(6)
            text: panel.figure
            color: dash.app.textColor
            font.family: backend.editorFont
            font.pixelSize: dash.app.scaledSize(34)
        }
        Text {
            anchors.left: panelFigure.right
            anchors.leftMargin: dash.app.scaledSize(10)
            anchors.baseline: panelFigure.baseline
            text: panel.caption
            color: dash.app.mutedColor
            font.family: "IBM Plex Mono"
            font.pixelSize: dash.app.scaledSize(12)
        }

        Item {
            id: body
            x: dash.pad
            anchors.top: panelFigure.bottom
            anchors.topMargin: dash.app.scaledSize(16)
            width: parent.width - dash.pad * 2
            height: childrenRect.height
        }
    }

    Column {
        id: page
        x: Math.round((dash.width - width) / 2)
        y: dash.app.scaledSize(26)
        width: dash.pageWidth
        spacing: dash.gutter

        Row {
            WordButton {
                app: dash.app
                objectName: "dashPart"
                text: dash.partInfo.name
                active: true
                // A word to press only when there is another part to go to.
                enabled: dash.partCount > 1
                pixelSize: 13
                onClicked: dash.partRequested()
            }
            WordButton {
                app: dash.app
                objectName: "dashStructure"
                text: dash.partInfo.structure
                underlined: true
                pixelSize: 13
                onClicked: dash.structureRequested()
            }
        }

        Panel {
            id: structurePanel
            objectName: "structurePanel"
            width: parent.width
            label: qsTr("Structure")
            hint: qsTr("pieces placed on each beat of this part")
            figure: dash.placed.placed !== undefined ? dash.placed.placed : "0"
            caption: qsTr("of %1 placed").arg(dash.placed.total !== undefined ? dash.placed.total : 0)

            Column {
                id: chart
                width: parent.width
                spacing: dash.app.scaledSize(10)

                readonly property int labelWidth: dash.app.scaledSize(84)
                readonly property real cell: dash.beats.length > 0 ? (width - labelWidth) / dash.beats.length : 0
                readonly property int barMax: dash.app.scaledSize(46)

                Text {
                    visible: dash.rows.length === 0
                    text: qsTr("No kinds of piece yet. Add one in Settings.")
                    color: dash.app.mutedColor
                    font.family: "IBM Plex Mono"
                    font.pixelSize: dash.app.scaledSize(12)
                }

                Text {
                    // A structure whose note has no "##" headings, or that
                    // is no longer there: say so instead of empty rows.
                    visible: dash.rows.length > 0 && dash.beats.length === 0
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: qsTr("“%1” has no beats to place pieces on. Press its name above to choose another structure or to edit this one.").arg(dash.partInfo.structure)
                    color: dash.app.mutedColor
                    font.family: "IBM Plex Mono"
                    font.pixelSize: dash.app.scaledSize(12)
                }

                Repeater {
                    model: dash.beats.length > 0 ? dash.rows : []

                    Item {
                        id: kindRow
                        required property var modelData
                        width: chart.width
                        height: chart.barMax + dash.app.scaledSize(16)

                        Text {
                            width: chart.labelWidth - dash.app.scaledSize(10)
                            anchors.bottom: parent.bottom
                            text: kindRow.modelData.name
                            elide: Text.ElideRight
                            color: dash.app.mutedColor
                            font.family: "IBM Plex Mono"
                            font.pixelSize: dash.app.scaledSize(11)
                        }

                        Repeater {
                            model: kindRow.modelData.counts

                            Item {
                                id: column
                                required property int index
                                required property var modelData
                                readonly property int count: modelData

                                x: chart.labelWidth + index * chart.cell
                                width: chart.cell
                                height: kindRow.height
                                z: columnHover.hovered ? 10 : 0

                                Rectangle {
                                    id: columnBar
                                    anchors.bottom: parent.bottom
                                    x: 1
                                    width: Math.max(2, parent.width - 2)
                                    height: column.count > 0
                                        ? Math.max(dash.app.scaledSize(6), chart.barMax * column.count / dash.mostOnABeat)
                                        : dash.app.scaledSize(2)
                                    radius: column.count > 0 ? dash.app.scaledSize(4) : 0
                                    color: column.count > 0 ? dash.accent : dash.app.mutedColor
                                    opacity: column.count > 0 ? (columnHover.hovered ? 1 : 0.85) : 0.3
                                }
                                // Square at the baseline, round at the top.
                                Rectangle {
                                    visible: column.count > 0
                                    anchors.bottom: parent.bottom
                                    x: columnBar.x
                                    width: columnBar.width
                                    height: Math.min(columnBar.height, columnBar.radius)
                                    color: columnBar.color
                                    opacity: columnBar.opacity
                                }
                                Text {
                                    visible: column.count > 0
                                    anchors.horizontalCenter: columnBar.horizontalCenter
                                    anchors.bottom: columnBar.top
                                    anchors.bottomMargin: dash.app.scaledSize(2)
                                    text: column.count
                                    color: dash.app.textColor
                                    font.family: "IBM Plex Mono"
                                    font.pixelSize: dash.app.scaledSize(10)
                                }

                                HoverHandler { id: columnHover }
                                HoverTip {
                                    app: dash.app
                                    shown: columnHover.hovered
                                    y: columnBar.y - height - dash.app.scaledSize(18)
                                    text: (column.index < dash.beats.length ? dash.beats[column.index].name : "")
                                              + " · " + column.count
                                    minX: -column.x
                                    maxX: chart.width - column.x
                                }
                            }
                        }
                    }
                }

                // Beat names fit under the columns only when there are few.
                Item {
                    width: chart.width
                    height: beatNames.visible ? dash.app.scaledSize(16) : 0

                    Row {
                        id: beatNames
                        x: chart.labelWidth
                        visible: dash.rows.length > 0 && chart.cell >= dash.app.scaledSize(64)

                        Repeater {
                            model: dash.beats
                            Text {
                                required property var modelData
                                width: chart.cell
                                horizontalAlignment: Text.AlignHCenter
                                text: modelData.name
                                elide: Text.ElideRight
                                color: dash.app.mutedColor
                                opacity: 0.8
                                font.family: "IBM Plex Mono"
                                font.pixelSize: dash.app.scaledSize(10)
                            }
                        }
                    }
                }
            }
        }

        Flow {
            width: parent.width
            spacing: dash.gutter

            Repeater {
                model: dash.lists

                Panel {
                    id: listPanel
                    required property var modelData
                    required property int index
                    readonly property color tone: dash.listColors[index % dash.listColors.length]
                    readonly property int most: {
                        var most = 1;
                        for (var i = 0; i < modelData.items.length; ++i)
                            most = Math.max(most, modelData.items[i].count);
                        return most;
                    }

                    objectName: "checklistPanel"
                    width: dash.halfWidth
                    label: modelData.name
                    hint: qsTr("pieces with each item ticked")
                    figure: modelData.ticked
                    caption: qsTr("of %1 ticked").arg(modelData.total)

                    Column {
                        id: bars
                        width: parent.width
                        spacing: dash.app.scaledSize(7)
                        readonly property int nameWidth: dash.app.scaledSize(130)
                        readonly property int countWidth: dash.app.scaledSize(30)

                        Repeater {
                            model: listPanel.modelData.items

                            Item {
                                id: bar
                                required property var modelData
                                width: bars.width
                                height: dash.app.scaledSize(16)

                                Text {
                                    width: bars.nameWidth - dash.app.scaledSize(10)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: bar.modelData.name
                                    elide: Text.ElideRight
                                    color: dash.app.mutedColor
                                    font.family: "IBM Plex Mono"
                                    font.pixelSize: dash.app.scaledSize(11)
                                }
                                Rectangle {
                                    id: fill
                                    x: bars.nameWidth
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: dash.app.scaledSize(10)
                                    width: bar.modelData.count > 0
                                        ? Math.max(dash.app.scaledSize(6),
                                                   (bars.width - bars.nameWidth - bars.countWidth) * bar.modelData.count / listPanel.most)
                                        : 0
                                    radius: dash.app.scaledSize(4)
                                    color: listPanel.tone
                                    opacity: 0.9
                                }
                                Text {
                                    anchors.left: fill.right
                                    anchors.leftMargin: bar.modelData.count > 0 ? dash.app.scaledSize(8) : 0
                                    opacity: bar.modelData.count > 0 ? 1 : 0.6
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: bar.modelData.count
                                    color: bar.modelData.count > 0 ? dash.app.textColor : dash.app.mutedColor
                                    font.family: "IBM Plex Mono"
                                    font.pixelSize: dash.app.scaledSize(11)
                                }
                            }
                        }
                    }
                }
            }

            Panel {
                id: wordsPanel
                objectName: "wordsPanel"
                width: dash.pageWidth
                label: qsTr("Words")
                hint: qsTr("words in each piece's text")
                figure: dash.totalWords.toLocaleString(Qt.locale(), "f", 0)
                caption: qsTr("in %n pieces", "", dash.words.length)

                Item {
                    id: wordChart
                    width: parent.width
                    height: dash.app.scaledSize(84)
                    readonly property real cell: dash.words.length > 0
                        ? Math.min(dash.app.scaledSize(26), width / dash.words.length) : 0

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: dash.app.mutedColor
                        opacity: 0.3
                    }

                    Repeater {
                        model: dash.words

                        Item {
                            id: wordColumn
                            required property int index
                            required property var modelData

                            x: index * wordChart.cell
                            width: wordChart.cell
                            height: wordChart.height
                            z: wordHover.hovered ? 10 : 0

                            Rectangle {
                                id: wordBar
                                anchors.bottom: parent.bottom
                                x: 1
                                width: Math.max(2, parent.width - 2)
                                height: wordColumn.modelData.words > 0
                                    ? Math.max(dash.app.scaledSize(3),
                                               (wordChart.height - dash.app.scaledSize(4)) * wordColumn.modelData.words / dash.mostWords)
                                    : 0
                                color: dash.wordsColor
                                opacity: wordHover.hovered ? 1 : 0.85
                            }

                            HoverHandler { id: wordHover }
                            HoverTip {
                                app: dash.app
                                shown: wordHover.hovered
                                y: wordBar.y - height - dash.app.scaledSize(5)
                                text: wordColumn.modelData.title + " · "
                                          + qsTr("%n Words", "", wordColumn.modelData.words)
                                minX: -wordColumn.x
                                maxX: wordChart.width - wordColumn.x
                            }
                        }
                    }
                }
            }
        }
    }
}
