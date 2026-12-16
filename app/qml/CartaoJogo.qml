import QtQuick
import "."

Rectangle {
    id: raiz
    property var jogo
    property bool escolhido: false
    signal clicado

    radius: 5
    color: Tema.relevo
    clip: true
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: jogo.nome
    Accessible.onPressAction: clicado()
    Keys.onReturnPressed: clicado()
    Keys.onSpacePressed: clicado()

    Image {
        id: capa
        anchors { fill: parent; margins: 3 }
        source: raiz.jogo.capa
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        opacity: rato.containsMouse || raiz.escolhido || raiz.jogo.ativo ? 1 : 0.75
    }
    Texto {
        visible: capa.status !== Image.Ready
        anchors { fill: parent; margins: 12; bottomMargin: 34 }
        text: raiz.jogo.nome
        font.pixelSize: 17
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
        elide: Text.ElideRight
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 3 }
        height: 27
        color: "#e6121316"
        Texto {
            anchors { left: parent.left; right: parent.right; leftMargin: 9; rightMargin: 9; verticalCenter: parent.verticalCenter }
            text: raiz.jogo.aCorrer ? qsTr("Running") : raiz.jogo.ausente ? qsTr("Uninstalled") : raiz.jogo.perfil ? raiz.jogo.ajustes : qsTr("No profile")
            color: raiz.jogo.aCorrer ? Tema.verde : raiz.jogo.perfil ? Tema.texto : Tema.suave
            font.pixelSize: 13
            elide: Text.ElideRight
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: 5
        color: "transparent"
        border {
            width: raiz.escolhido || raiz.jogo.ativo || raiz.activeFocus ? 3 : 0
            color: raiz.activeFocus && raiz.Window.active ? Tema.texto : Tema.acento
        }
    }
    MouseArea {
        id: rato
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: raiz.clicado()
    }
}
