import QtQuick
import "."

// O volante roda com o verdadeiro. Os segmentos por cima acendem do centro para
// fora, como luzes de mudança, e ficam brancos no batente.
Item {
    id: raiz
    property bool ligado: ponte.estado.ligado
    readonly property real graus: ponte.posicao.graus
    readonly property real curso: Math.max(-1, Math.min(1, graus / ponte.posicao.metade))
    readonly property real lado: Math.min(width, height + 12, 760)

    Repeater {
        model: 31
        Item {
            id: segmento
            required property int index
            readonly property int n: index - 15
            readonly property bool aceso: raiz.ligado && (n === 0 || (n > 0 ? raiz.curso * 15 > n - 0.5 : raiz.curso * 15 < n + 0.5))
            anchors.centerIn: imagem
            width: 10
            height: raiz.lado
            rotation: n * 4.1
            Rectangle {
                width: segmento.n === 0 ? 8 : 10
                height: segmento.n === 0 ? 16 : 10
                anchors.horizontalCenter: parent.horizontalCenter
                y: segmento.n === 0 ? -2 : 1
                radius: 2
                color: !segmento.aceso ? Tema.relevoVivo : Math.abs(segmento.n) === 15 ? Tema.texto : Tema.acento
            }
        }
    }
    Image {
        id: imagem
        source: arte + "volante.svg"
        width: raiz.lado - 46
        height: width
        anchors { centerIn: parent; verticalCenterOffset: 6 }
        sourceSize: Qt.size(1200, 1200)
        smooth: true
        mipmap: true
        rotation: raiz.ligado ? raiz.graus : 0
        opacity: raiz.ligado ? 1 : 0.35
    }
}
