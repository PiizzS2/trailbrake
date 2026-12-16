import QtQuick
import "."

Item {
    id: raiz
    property string escolhido: ""
    property bool todos: false
    readonly property var e: ponte.estado
    readonly property var lista: ponte.jogos.filter(j => todos || j.corridas || j.perfil)
    readonly property var jogo: ponte.jogos.find(j => j.id === escolhido) || null

    Painel {
        id: esq
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; right: dir.left; rightMargin: 14 }
        titulo: raiz.todos ? qsTr("All Steam games") : qsTr("Racing games")
        acao: Row {
            spacing: 8
            Botao { texto: raiz.todos ? qsTr("Racing only") : qsTr("Show all"); onClicado: raiz.todos = !raiz.todos }
            Botao { texto: qsTr("Search again"); onClicado: ponte.lerJogos() }
        }
        GridView {
            id: grelha
            anchors.fill: parent
            anchors.rightMargin: -12
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            readonly property int colunas: Math.max(2, Math.floor(width / 230))
            cellWidth: width / colunas
            cellHeight: (cellWidth - 12) * 0.5 + 12 + 10
            model: raiz.lista
            delegate: Item {
                id: celula
                required property var modelData
                width: grelha.cellWidth; height: grelha.cellHeight
                CartaoJogo {
                    anchors { fill: parent; rightMargin: 12; bottomMargin: 12 }
                    jogo: celula.modelData
                    escolhido: raiz.escolhido === celula.modelData.id
                    onClicado: raiz.escolhido = celula.modelData.id
                }
            }
            Texto {
                visible: grelha.count === 0
                width: Math.min(440, parent.width)
                wrapMode: Text.Wrap
                color: Tema.suave
                lineHeight: 0.98
                text: qsTr("No racing games found on Steam. Install one, or press “Show all” to pick another game.")
            }
        }
    }
    Painel {
        id: dir
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 330
        titulo: raiz.jogo ? "" : qsTr("General profile")

        Column {
            width: parent.width
            spacing: 14
            Texto {
                visible: raiz.jogo !== null
                width: parent.width
                text: raiz.jogo ? raiz.jogo.nome : ""
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Texto {
                width: parent.width
                wrapMode: Text.Wrap
                color: Tema.suave
                lineHeight: 0.98
                text: !raiz.jogo ? qsTr("Used for everything without its own profile. Pick a game to give it settings of its own.")
                    : raiz.jogo.perfil ? (raiz.jogo.ativo ? qsTr("Active profile. Change the settings here; they are saved.") : qsTr("It has its own profile: %1").arg(raiz.jogo.ajustes))
                    : qsTr("It uses the general profile. Create one to have angle and strength just for this game.")
            }
            Botao {
                visible: raiz.jogo !== null && !raiz.jogo.perfil
                width: parent.width; principal: true; texto: qsTr("Create profile")
                onClicado: ponte.criarPerfil(raiz.escolhido)
            }
            Botao {
                visible: raiz.jogo === null ? raiz.e.perfil !== "geral" : raiz.jogo.perfil && !raiz.jogo.ativo
                width: parent.width; principal: true; texto: qsTr("Use this profile")
                onClicado: ponte.ativar(raiz.jogo === null ? "geral" : raiz.escolhido)
            }
            Ajustes {
                width: parent.width
                visible: raiz.jogo === null ? raiz.e.perfil === "geral" : raiz.jogo.ativo
            }
        }
        Column {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            spacing: 8
            visible: raiz.jogo !== null
            Botao {
                visible: raiz.jogo !== null && !raiz.jogo.ausente
                width: parent.width; icone: "jogar"; texto: qsTr("Play")
                onClicado: ponte.jogar(raiz.escolhido)
            }
            Botao {
                visible: raiz.jogo !== null && raiz.jogo.perfil
                width: parent.width; texto: qsTr("Delete profile")
                onClicado: ponte.apagarPerfil(raiz.escolhido)
            }
            Botao { width: parent.width; texto: qsTr("Back to the general profile"); onClicado: { raiz.escolhido = ""; ponte.ativar("geral") } }
        }
    }
}
