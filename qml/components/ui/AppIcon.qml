import QtQuick
import "../../theme"

Item {
    id: ico
    property string name: ""
    property int size: 16
    property color color: Theme.fg
    property real strokeWidth: 1.8

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    readonly property string hexNoHash: {
        var s = String(color)
        if (s.charAt(0) === "#") s = s.substring(1)
        if (s.length === 8) s = s.substring(2) // strip alpha prefix from #aarrggbb for SVG stroke
        return s
    }

    Image {
        anchors.fill: parent
        sourceSize: Qt.size(ico.size * 2, ico.size * 2)
        fillMode: Image.PreserveAspectFit
        smooth: true
        cache: true
        source: ico.name.length > 0
                ? ("image://icon/" + ico.name + "/" + ico.hexNoHash + "/" + (ico.size * 2) + "/" + Math.round(ico.strokeWidth * 10))
                : ""
    }
}
