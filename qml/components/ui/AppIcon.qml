import QtQuick
import "../../theme"

// DPR-aware cached vector icon backed by C++ SvgIconProvider.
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
        const ch = (v) => Math.max(0, Math.min(255, Math.round(v * 255))).toString(16).padStart(2, "0")
        return ch(ico.color.r) + ch(ico.color.g) + ch(ico.color.b)
    }

    readonly property int renderPx: Math.max(16, Math.round(ico.size * (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)))

    Image {
        anchors.fill: parent
        sourceSize: Qt.size(ico.renderPx, ico.renderPx)
        fillMode: Image.PreserveAspectFit
        mipmap: true
        smooth: true
        cache: true
        opacity: ico.color.a
        source: ico.name.length > 0
                ? ("image://icon/" + ico.name + "/" + ico.hexNoHash + "/" + ico.renderPx + "/" + Math.round(ico.strokeWidth * 10))
                : ""
    }
}
