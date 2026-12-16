import QtQuick
import "."

Window {
    id: raiz
    width: 1260
    height: 790
    minimumWidth: 1120
    minimumHeight: 720
    color: Tema.fundo
    title: "Trailbrake"
    property int pagina: 0
    readonly property var e: ponte.estado
    readonly property var paginas: [["inicio", qsTr("Home")], ["volante", qsTr("Wheel")], ["pedais", qsTr("Pedals")], ["jogos", qsTr("Games")], ["sistema", qsTr("System")]]

    Rectangle {
        id: topo
        width: parent.width
        height: 58
        color: Tema.barra
        Row {
            x: 22
            anchors.verticalCenter: parent.verticalCenter
            spacing: 12
            Image { source: arte + "trailbrake.svg"; width: 32; height: 32; sourceSize: Qt.size(96, 96); mipmap: true }
            Texto { text: "Trailbrake"; font.pixelSize: 22; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
        }
        Row {
            anchors { right: parent.right; rightMargin: 22; verticalCenter: parent.verticalCenter }
            spacing: 28
            Row {
                spacing: 8
                visible: raiz.e.jogo !== ""
                Icone { nome: "jogar"; cor: Tema.verde; width: 18; height: 18; anchors.verticalCenter: parent.verticalCenter }
                Texto { text: raiz.e.jogoNome; color: Tema.verde; font.weight: Font.Medium; width: Math.min(implicitWidth, 260); elide: Text.ElideRight }
            }
            Row {
                spacing: 8
                Texto { text: qsTr("Profile"); color: Tema.suave }
                Texto { text: raiz.e.perfilNome; font.weight: Font.DemiBold; width: Math.min(implicitWidth, 260); elide: Text.ElideRight }
            }
            Row {
                spacing: 8
                Icone { nome: "cabo"; cor: raiz.e.ligado ? Tema.verde : Tema.amarelo; width: 18; height: 18; anchors.verticalCenter: parent.verticalCenter }
                Texto { text: raiz.e.ligado ? raiz.e.nome : qsTr("No wheel") }
            }
        }
    }

    Rectangle {
        id: lado
        anchors { top: topo.bottom; bottom: parent.bottom; left: parent.left }
        width: 96
        color: Tema.barra
        Column {
            y: 14
            Repeater {
                model: raiz.paginas
                Item {
                    id: item
                    required property int index
                    required property var modelData
                    readonly property bool atual: raiz.pagina === index
                    width: 96; height: 78
                    activeFocusOnTab: true
                    Accessible.role: Accessible.PageTab
                    Accessible.name: modelData[1]
                    Accessible.onPressAction: raiz.pagina = index
                    Keys.onReturnPressed: raiz.pagina = index
                    Keys.onSpacePressed: raiz.pagina = index

                    Rectangle {
                        anchors { fill: parent; leftMargin: 10; rightMargin: 10; topMargin: 4; bottomMargin: 4 }
                        radius: 5
                        color: item.atual ? Tema.acento : zona.containsMouse ? Tema.relevo : "transparent"
                        border { width: item.activeFocus && raiz.active ? 2 : 0; color: Tema.texto }
                    }
                    Icone {
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 15 }
                        width: 26; height: 26
                        nome: item.modelData[0]
                        cor: item.atual ? Tema.acentoTexto : Tema.texto
                    }
                    Texto {
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 11 }
                        text: item.modelData[1]
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        color: item.atual ? Tema.acentoTexto : Tema.suave
                    }
                    MouseArea { id: zona; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: raiz.pagina = item.index }
                }
            }
        }
    }

    Rectangle {
        id: faixa
        anchors { top: topo.bottom; left: lado.right; right: parent.right; margins: 14 }
        visible: raiz.e.ligado && !raiz.e.permissao
        height: visible ? 52 : 0
        radius: 5
        color: "#3a2f14"
        Texto { anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: 18 } text: qsTr("The system does not let me change the wheel's settings. Unplug the USB cable and plug it in again."); color: Tema.amarelo }
    }

    Item {
        anchors { top: faixa.visible ? faixa.bottom : topo.bottom; left: lado.right; right: parent.right; bottom: parent.bottom; margins: 14 }
        PagInicio { anchors.fill: parent; visible: raiz.pagina === 0; onAbrirJogos: raiz.pagina = 3; onAbrirPedais: raiz.pagina = 2 }
        PagVolante { anchors.fill: parent; visible: raiz.pagina === 1 }
        PagPedais { anchors.fill: parent; visible: raiz.pagina === 2 }
        PagJogos { anchors.fill: parent; visible: raiz.pagina === 3 }
        PagSistema { anchors.fill: parent; visible: raiz.pagina === 4 }
    }

    Rectangle {
        id: recado
        property bool erro
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: aberto ? 26 : -height - 4 }
        property bool aberto: false
        Behavior on anchors.bottomMargin { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        width: Math.min(raiz.width - 160, textoRecado.implicitWidth + 80)
        height: textoRecado.height + 28
        radius: 5
        color: Tema.texto
        Accessible.role: Accessible.AlertMessage
        Accessible.name: textoRecado.text
        Icone { x: 18; anchors.verticalCenter: parent.verticalCenter; nome: recado.erro ? "alerta" : "certo"; cor: recado.erro ? "#b3261e" : "#1b6b3d"; width: 20; height: 20; traco: 2.2 }
        Texto { id: textoRecado; x: 50; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, recado.parent.width - 240); wrapMode: Text.Wrap; color: Tema.fundo; font.weight: Font.Medium }
        Timer { id: esconder; interval: 6000; onTriggered: recado.aberto = false }
        MouseArea { anchors.fill: parent; onClicked: recado.aberto = false }
    }
    Connections {
        target: ponte
        function onAviso(texto, erro) { textoRecado.text = texto; recado.erro = erro; recado.aberto = true; esconder.restart() }
    }
}
