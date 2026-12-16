import QtQuick
import "."

Item {
    id: raiz
    property string nome
    property string nota
    property string unidade: "%"
    property real valor: 0
    property real minimo: 0
    property real maximo: 100
    property int passo: 1
    signal escolhido(real valor)

    readonly property real fracao: Math.max(0, Math.min(1, (valor - minimo) / (maximo - minimo)))

    implicitHeight: nota !== "" ? 78 : 56
    opacity: enabled ? 1 : 0.4
    activeFocusOnTab: true

    Accessible.role: Accessible.Slider
    Accessible.name: nome + ", " + Math.round(valor) + unidade
    Accessible.onIncreaseAction: mudar(valor + passo)
    Accessible.onDecreaseAction: mudar(valor - passo)

    function mudar(v) {
        const novo = Math.max(minimo, Math.min(maximo, Math.round(v / passo) * passo))
        if (novo !== Math.round(valor))
            escolhido(novo)
    }
    Keys.onLeftPressed: mudar(valor - passo)
    Keys.onRightPressed: mudar(valor + passo)
    Keys.onDownPressed: mudar(valor - passo * 5)
    Keys.onUpPressed: mudar(valor + passo * 5)

    Texto { text: raiz.nome; font.pixelSize: 16 }
    Numero {
        anchors.right: parent.right
        y: -3
        valor: Math.round(raiz.valor) + raiz.unidade
        tamanho: 20
    }

    Item {
        id: calha
        y: 28
        width: parent.width
        height: 24
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width; height: 6; radius: 3
            color: Tema.relevoVivo
            Rectangle { width: pega.x + pega.width / 2; height: 6; radius: 3; color: Tema.acento }
        }
        Rectangle {
            id: pega
            x: raiz.fracao * (calha.width - width)
            anchors.verticalCenter: parent.verticalCenter
            width: 14; height: 22; radius: 3
            color: Tema.texto
            border { width: raiz.activeFocus && raiz.Window.active ? 3 : 0; color: Tema.acento }
        }
        MouseArea {
            anchors { fill: parent; margins: -4 }
            cursorShape: Qt.PointingHandCursor
            preventStealing: true
            function ir(x) { raiz.mudar(raiz.minimo + (x - 4 - pega.width / 2) / (calha.width - pega.width) * (raiz.maximo - raiz.minimo)) }
            onPressed: (m) => { raiz.forceActiveFocus(Qt.MouseFocusReason); ir(m.x) }
            onPositionChanged: (m) => ir(m.x)
            onWheel: (w) => raiz.mudar(raiz.valor + (w.angleDelta.y > 0 ? raiz.passo : -raiz.passo))
        }
    }
    Texto {
        y: 56
        width: parent.width
        visible: raiz.nota !== ""
        text: raiz.nota
        color: Tema.suave
        font.pixelSize: 13
        elide: Text.ElideRight
    }
}
