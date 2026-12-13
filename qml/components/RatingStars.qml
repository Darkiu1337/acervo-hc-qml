import QtQuick
import "../theme"
import "ui"

Row {
    id: stars
    property real rating: 0.0
    property bool userRated: false
    property int starSize: 12
    property bool interactive: false
    signal rated(int halfStars)

    spacing: 2

    Repeater {
        model: 5
        delegate: Item {
            width: stars.starSize
            height: stars.starSize
            readonly property real threshold: index + 1
            readonly property string iconKind: stars.rating >= threshold - 0.2
                                               ? "star-full"
                                               : (stars.rating >= threshold - 0.75 ? "star-half" : "star-empty")
            readonly property color fillCol: iconKind === "star-empty"
                                             ? Theme.muted
                                             : (stars.userRated ? Theme.cyan : Theme.accent)

            AppIcon {
                anchors.fill: parent
                name: parent.iconKind
                size: stars.starSize
                color: parent.fillCol
                strokeWidth: 1.6
            }

            MouseArea {
                enabled: stars.interactive
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: function(mouse) {
                    var half = mouse.x < width / 2 ? (index * 2 + 1) : (index * 2 + 2)
                    stars.rated(half)
                }
            }
        }
    }
}
