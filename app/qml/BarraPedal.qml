import QtQuick
import "."

Item {
    id: raiz
    property string pedal
    readonly property real curso: ponte.estado.pedais[pedal] ? ponte.posicao[pedal] : 0

    Accessible.role: Accessible.ProgressBar
    Accessible.name: Tema.nomePedal[pedal] + " " + Math.round(curso * 100) + "%"

    Texto { text: Tema.nomePedal[raiz.pedal]; font.pixelSize: 15 }
    Numero { anchors.right: parent.right; valor: Math.round(raiz.curso * 100) + "%"; tamanho: 16 }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 12; radius: 3
        color: Tema.relevo
        Rectangle {
            width: raiz.curso > 0.002 ? Math.max(4, parent.width * raiz.curso) : 0
            height: parent.height; radius: 3
            color: Tema.corPedal[raiz.pedal]
        }
    }
}
