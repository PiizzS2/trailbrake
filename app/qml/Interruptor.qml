import QtQuick
import "."

Item {
    id: raiz
    property string nome
    property string nota
    property bool ligado
    signal mudado(bool valor)

    implicitHeight: textos.height + 8
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: nome
    Accessible.checked: ligado
    Accessible.onToggleAction: mudado(!ligado)
    Keys.onSpacePressed: mudado(!ligado)

    Column {
        id: textos
        anchors { left: parent.left; right: botao.left; rightMargin: 20; verticalCenter: parent.verticalCenter }
        Texto { text: raiz.nome; font.pixelSize: 16; width: parent.width; wrapMode: Text.Wrap }
        Texto { text: raiz.nota; visible: text !== ""; color: Tema.suave; font.pixelSize: 13; width: parent.width; wrapMode: Text.Wrap }
    }
    Rectangle {
        id: botao
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 46; height: 24; radius: 4
        color: raiz.ligado ? Tema.acento : Tema.relevoVivo
        border { width: raiz.activeFocus && raiz.Window.active ? 2 : 0; color: Tema.texto }
        Rectangle {
            width: 20; height: 18; radius: 2; y: 3
            x: raiz.ligado ? 23 : 3
            color: raiz.ligado ? Tema.acentoTexto : Tema.texto
            Behavior on x { NumberAnimation { duration: 110 } }
        }
    }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.mudado(!raiz.ligado) }
}
