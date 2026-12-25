import QtQuick
import QtQuick.Shapes

// The arrow of a manoeuvre: left, right, straight, arrive. One it does not know draws nothing.
Item {
    id: sign
    property string turn: ""
    property color color: Autumn.lit
    implicitWidth: 48; implicitHeight: 48
    Shape {
        width: 48; height: 48
        anchors.centerIn: parent
        scale: Math.min(sign.width, sign.height) / 48
        preferredRendererType: Shape.CurveRenderer
        transform: Scale { origin.x: 24; xScale: sign.turn === "left" ? -1 : 1 }
        ShapePath {
            strokeColor: sign.color; strokeWidth: 6; fillColor: "transparent"
            capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: sign.turn === "left" || sign.turn === "right" ? "M14 42 V24 Q14 17 21 17 H38 M29 7 L39 17 L29 27"
                    : sign.turn === "straight" ? "M24 42 V8 M13 19 L24 8 L35 19"
                    : sign.turn === "arrive" ? "M24 43 C24 43 38 29 38 19 A14 14 0 1 0 10 19 C10 29 24 43 24 43 Z M24 19 L24 19.1" : ""
            }
        }
    }
}
