import QtQuick
import "."

Rectangle {
    id: raiz
    property string texto
    property string icone
    property bool principal: false
    property bool ligado: false     // escolhido, num grupo
    signal clicado

    implicitWidth: linha.implicitWidth + 28
    implicitHeight: 36
    radius: 4
    opacity: enabled ? 1 : 0.4
    activeFocusOnTab: true
    color: principal || ligado ? (rato.containsMouse ? Qt.lighter(Tema.acento, 1.12) : Tema.acento)
                               : (rato.containsMouse ? Tema.relevoVivo : Tema.relevo)
    scale: rato.pressed ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: 80 } }

    Accessible.role: Accessible.Button
    Accessible.name: texto
    Accessible.onPressAction: raiz.clicado()
    Keys.onReturnPressed: clicado()
    Keys.onSpacePressed: clicado()

    Rectangle {
        anchors { fill: parent; margins: -3 }
        radius: 6
        color: "transparent"
        border { width: 2; color: Tema.texto }
        visible: raiz.activeFocus && raiz.Window.active
    }
    Row {
        id: linha
        anchors.centerIn: parent
        spacing: 8
        Icone {
            visible: raiz.icone !== ""
            nome: raiz.icone
            width: 16; height: 16
            anchors.verticalCenter: parent.verticalCenter
            cor: legenda.color
        }
        Texto {
            id: legenda
            text: raiz.texto
            font.weight: Font.Medium
            color: raiz.principal || raiz.ligado ? Tema.acentoTexto : Tema.texto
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
