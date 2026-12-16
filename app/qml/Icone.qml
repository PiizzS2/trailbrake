import QtQuick
import QtQuick.Shapes

Item {
    id: raiz
    property string nome
    property color cor: "white"
    property real traco: 1.8
    width: 24
    height: 24

    readonly property var desenhos: ({
        inicio: "M4 11 L12 4 L20 11 V20 H14.5 V14 H9.5 V20 H4 Z",
        volante: "M12 3 A9 9 0 1 1 11.99 3 M3.2 11 L9.5 11.5 M20.8 11 L14.5 11.5 M12 14.5 V21 M12 9.5 A2.5 2.5 0 1 1 11.99 9.5",
        pedais: "M4 5 H9 V13 H4 Z M6.5 13 V20 M14 3 H19 V14 H14 Z M16.5 14 V20 M3 20 H21",
        jogos: "M7 8 H17 A4.5 4.5 0 0 1 21.3 14 L20.6 16.6 A2.1 2.1 0 0 1 17 17.5 L15 15 H9 L7 17.5 A2.1 2.1 0 0 1 3.4 16.6 L2.7 14 A4.5 4.5 0 0 1 7 8 Z M8 10 V13 M6.5 11.5 H9.5 M15.5 11.5 H17.5",
        sistema: "M4 7 H13 M17 7 H20 M15 5 V9 M4 12 H7 M11 12 H20 M9 10 V14 M4 17 H14 M18 17 H20 M16 15 V19",
        certo: "M5 12.5 L10 17.5 L19 7",
        alerta: "M12 4 L21 19.5 H3 Z M12 10 V14.5 M12 16.6 V17",
        jogar: "M7 5 L19 12 L7 19 Z",
        cabo: "M9 3 V8 M15 3 V8 M6.5 8 H17.5 V12 A5.5 5.5 0 0 1 6.5 12 Z M12 17.5 V21"
    })

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: raiz.cor
            strokeWidth: raiz.traco
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            scale: Qt.size(raiz.width / 24, raiz.height / 24)
            PathSvg { path: raiz.desenhos[raiz.nome] || "" }
        }
    }
}
