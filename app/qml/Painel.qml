import QtQuick
import "."

Rectangle {
    id: raiz
    property string titulo
    property alias acao: cantoDireito.data
    default property alias conteudo: corpo.data

    color: Tema.painel
    radius: 6

    Texto {
        id: cabeca
        x: 22; y: 16
        text: raiz.titulo
        visible: text !== ""
        font.pixelSize: 18
        font.weight: Font.DemiBold
    }
    Item {
        id: cantoDireito
        anchors { right: parent.right; rightMargin: 18; verticalCenter: cabeca.verticalCenter }
        width: childrenRect.width
        height: childrenRect.height
    }
    Item {
        id: corpo
        anchors {
            fill: parent
            leftMargin: 22; rightMargin: 22; bottomMargin: 20
            topMargin: raiz.titulo !== "" ? 62 : 20
        }
    }
}
