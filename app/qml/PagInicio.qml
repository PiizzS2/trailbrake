import QtQuick
import "."

Item {
    id: raiz
    signal abrirJogos
    signal abrirPedais
    readonly property var e: ponte.estado

    Painel {
        id: esquerda
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: (parent.width - jogos.width - 28) * 0.52
        titulo: raiz.e.ligado ? raiz.e.nome : qsTr("Wheel")

        VolanteVivo {
            anchors { top: parent.top; left: parent.left; right: parent.right; bottom: leitura.top; bottomMargin: 10 }
            visible: raiz.e.ligado
        }
        Column {
            id: leitura
            visible: raiz.e.ligado
            anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
            Numero {
                anchors.horizontalCenter: parent.horizontalCenter
                valor: Math.round(Math.abs(ponte.posicao.graus)) + "°"
                tamanho: 46
            }
            Texto {
                anchors.horizontalCenter: parent.horizontalCenter
                color: Tema.suave
                text: Math.abs(ponte.posicao.graus) < 1 ? qsTr("centered") : ponte.posicao.graus < 0 ? qsTr("to the left") : qsTr("to the right")
            }
        }
        SemVolante {
            visible: !raiz.e.ligado
            width: parent.width
            anchors.centerIn: parent
        }
    }

    Painel {
        id: ajustes
        anchors { left: esquerda.right; leftMargin: 14; right: jogos.left; rightMargin: 14; top: parent.top }
        height: 366
        titulo: qsTr("Settings")
        acao: Texto { text: raiz.e.perfilNome; color: Tema.acento; font.weight: Font.Medium; width: Math.min(implicitWidth, 210); elide: Text.ElideRight }
        Ajustes { width: parent.width }
    }
    Painel {
        anchors { left: ajustes.left; right: ajustes.right; top: ajustes.bottom; topMargin: 14; bottom: parent.bottom }
        titulo: qsTr("Pedals")
        acao: Botao { visible: raiz.e.pedaisLigados; texto: raiz.e.porIdentificar !== "" ? qsTr("Identify") : qsTr("Calibrate"); onClicado: raiz.abrirPedais() }
        Column {
            id: barras
            anchors.fill: parent
            spacing: Math.max(6, Math.min(80, (height - 3 * 40) / 2.2))
            Repeater {
                model: ["embraiagem", "travao", "acelerador"]
                BarraPedal { required property string modelData; pedal: modelData; width: barras.width; height: 40 }
            }
        }
    }

    Item {
        id: jogos
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 214
        Texto { id: tj; x: 2; y: 16; text: qsTr("Games"); font.pixelSize: 18; font.weight: Font.DemiBold }
        Botao { anchors { right: parent.right; verticalCenter: tj.verticalCenter } texto: qsTr("See all"); onClicado: raiz.abrirJogos() }
        ListView {
            anchors { fill: parent; topMargin: 62 }
            spacing: 10
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: ponte.jogos.filter(j => j.corridas || j.perfil)
            delegate: CartaoJogo {
                required property var modelData
                jogo: modelData
                width: ListView.view.width
                height: 112
                onClicado: modelData.perfil ? ponte.ativar(modelData.ativo ? "geral" : modelData.id) : ponte.criarPerfil(modelData.id)
            }
            Texto {
                visible: parent.count === 0
                width: parent.width
                wrapMode: Text.Wrap
                color: Tema.suave
                lineHeight: 0.98
                text: qsTr("The racing games in your Steam library show up here, each with its own settings.")
            }
        }
    }
}
