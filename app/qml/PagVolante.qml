import QtQuick
import "."

Item {
    id: raiz
    readonly property var e: ponte.estado
    readonly property bool pode: e.ligado && e.jogo === ""

    component Teste: Botao {
        property string teste
        property string efeito
        enabled: raiz.pode && raiz.e.temTeste[efeito] === true
        ligado: raiz.e.teste === teste
        texto: ligado ? qsTr("Stop") : qsTr("Test")
        onClicado: ligado ? ponte.pararTeste() : ponte.testar(teste)
    }

    Painel {
        id: ajustes
        anchors { left: parent.left; top: parent.top }
        width: (parent.width - 14) / 2
        height: 440
        titulo: qsTr("Settings")
        acao: Row {
            spacing: 14
            Texto { text: raiz.e.perfilNome; color: Tema.acento; font.weight: Font.Medium; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, 200); elide: Text.ElideRight }
            Botao { texto: raiz.e.aCentrar ? qsTr("Centering…") : qsTr("Center now"); enabled: raiz.pode && !raiz.e.aCentrar; onClicado: ponte.centrar() }
        }
        Ajustes { width: parent.width; comNotas: true; spacing: 18 }
    }
    Painel {
        anchors { left: parent.left; right: ajustes.right; top: ajustes.bottom; topMargin: 14; bottom: parent.bottom }
        titulo: qsTr("Combine pedals")
        Row {
            id: combinar
            width: parent.width
            spacing: 8
            enabled: raiz.e.temCombinar
            Repeater {
                model: [qsTr("Separate"), qsTr("Throttle and brake"), qsTr("Throttle and clutch")]
                Botao {
                    required property int index
                    required property string modelData
                    width: (combinar.width - 16) * [0.22, 0.36, 0.42][index]
                    texto: modelData
                    ligado: raiz.e.combinar === index
                    onClicado: ponte.ajustar("combinar", index)
                }
            }
        }
        Texto {
            anchors { left: parent.left; right: parent.right; top: combinar.bottom; topMargin: 10 }
            wrapMode: Text.Wrap
            color: Tema.suave
            font.pixelSize: 13
            lineHeight: 0.98
            text: raiz.e.temCombinar ? qsTr("Only for old games, which read both pedals on a single axis.") : qsTr("This wheel's driver cannot combine pedals.")
        }
    }

    Painel {
        id: efeitos
        anchors { left: ajustes.right; leftMargin: 14; right: parent.right; top: parent.top }
        height: 440
        titulo: qsTr("Strength per effect")
        Column {
            width: parent.width
            spacing: 12
            Texto {
                width: parent.width
                wrapMode: Text.Wrap
                color: Tema.suave
                font.pixelSize: 13
                text: raiz.e.jogo !== "" ? qsTr("You can change these during a game. To test them, close it first.")
                    : qsTr("Hold the wheel while testing. For the last three, turn it by hand to feel them.")
            }
            Repeater {
                model: [["constante", qsTr("Constant")], ["vibracao", qsTr("Vibration")], ["mola", qsTr("Spring")], ["amortecedor", qsTr("Damper")], ["atrito", qsTr("Friction")]]
                Item {
                    id: linha
                    required property var modelData
                    width: parent.width
                    height: 54
                    Cursor {
                        anchors { left: parent.left; right: botoes.left; rightMargin: 20 }
                        enabled: raiz.e.temEfeito[linha.modelData[0]]
                        nome: linha.modelData[1]
                        valor: raiz.e[linha.modelData[0]]
                        passo: 5
                        onEscolhido: (v) => ponte.ajustar(linha.modelData[0], v)
                    }
                    Item {
                        id: botoes
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        width: 176; height: 36
                        Row {
                            visible: linha.modelData[0] === "constante"
                            spacing: 8
                            Teste { width: 84; teste: "esquerda"; efeito: "constante"; texto: ligado ? qsTr("Stop") : qsTr("Left") }
                            Teste { width: 84; teste: "direita"; efeito: "constante"; texto: ligado ? qsTr("Stop") : qsTr("Right") }
                        }
                        Teste {
                            visible: linha.modelData[0] !== "constante"
                            width: parent.width
                            efeito: linha.modelData[0]
                            teste: linha.modelData[0] === "vibracao" ? "vibrar" : linha.modelData[0]
                        }
                    }
                }
            }
        }
    }
    Painel {
        anchors { left: efeitos.left; right: parent.right; top: efeitos.bottom; topMargin: 14; bottom: parent.bottom }
        titulo: qsTr("Buttons")
        Grid {
            id: grelha
            readonly property bool muitos: raiz.e.nBotoes > 14
            columns: muitos ? 10 : 7
            spacing: muitos ? 4 : 6
            Repeater {
                model: raiz.e.nBotoes
                Rectangle {
                    id: bt
                    required property int index
                    readonly property bool premido: raiz.e.ligado && ponte.posicao.botoes[index] === true
                    width: grelha.muitos ? 30 : 42; height: grelha.muitos ? 26 : 38; radius: 4
                    color: premido ? Tema.acento : Tema.relevo
                    Texto { anchors.centerIn: parent; text: bt.index + 1; font.pixelSize: grelha.muitos ? 13 : 15; font.weight: Font.DemiBold; color: bt.premido ? Tema.acentoTexto : Tema.suave }
                }
            }
        }
        Item {
            anchors { left: grelha.right; leftMargin: 30; verticalCenter: grelha.verticalCenter }
            width: 82; height: 82
            Repeater {
                model: [[0, -1], [1, 0], [0, 1], [-1, 0]]
                Rectangle {
                    required property var modelData
                    x: 28 + modelData[0] * 28; y: 28 + modelData[1] * 28
                    width: 26; height: 26; radius: 3
                    color: raiz.e.ligado && (modelData[0] !== 0 ? ponte.posicao.hatX === modelData[0] : ponte.posicao.hatY === modelData[1]) ? Tema.acento : Tema.relevo
                }
            }
        }
    }
}
