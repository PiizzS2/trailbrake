import QtQuick
import "."

Item {
    id: raiz
    readonly property var e: ponte.estado

    Painel {
        id: topo
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 132
        titulo: qsTr("Calibrate the pedals")
        Texto {
            width: parent.width
            wrapMode: Text.Wrap
            lineHeight: 0.98
            color: raiz.e.porIdentificar !== "" && raiz.e.observa === "" ? Tema.texto : Tema.suave
            text: !raiz.e.pedaisLigados ? qsTr("Plug in the wheel or the pedals to see and calibrate them.")
                : raiz.e.observa === "identificar" ? qsTr("Press the pedal you chose now and let go. Leave the others alone.")
                : raiz.e.observa === "calibrar" ? qsTr("Press as hard as you want 100% to be, and let go.")
                : raiz.e.porIdentificar !== "" ? qsTr("Found these pedals: %1. Click “Identify” in each column and press the right pedal.").arg(raiz.e.porIdentificar)
                : qsTr("Click “Calibrate”, press once and let go. On a load cell brake, press as hard as you brake, not as hard as you can: that becomes 100%. It applies to games you open from now on.")
        }
    }
    Row {
        id: colunas
        anchors { left: parent.left; right: parent.right; top: topo.bottom; topMargin: 14; bottom: parent.bottom }
        spacing: 14
        Repeater {
            model: ["embraiagem", "travao", "acelerador"]
            Painel {
                id: cartao
                required property string modelData
                readonly property bool existe: raiz.e.pedais[modelData] === true
                readonly property real curso: existe ? ponte.posicao[modelData] : 0
                readonly property real pico: existe ? ponte.posicao.picos[modelData] : 0
                readonly property bool aObservar: raiz.e.observaPedal === modelData
                width: (colunas.width - 28) / 3
                height: colunas.height
                titulo: Tema.nomePedal[modelData]
                acao: Texto {
                    color: Tema.suave
                    font.pixelSize: 13
                    width: Math.min(implicitWidth, cartao.width - 170)
                    elide: Text.ElideRight
                    text: !cartao.existe ? qsTr("Not found") : raiz.e.fontes[cartao.modelData]
                }

                Rectangle {
                    id: tubo
                    anchors { left: parent.left; top: parent.top; bottom: accoes.top; bottomMargin: 18 }
                    width: 74
                    radius: 4
                    color: Tema.relevo
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width; radius: 4
                        height: cartao.curso > 0.002 ? Math.max(6, parent.height * cartao.curso) : 0
                        color: Tema.corPedal[cartao.modelData]
                    }
                    Rectangle {
                        visible: cartao.pico > 0.02
                        width: parent.width; height: 3
                        y: Math.max(0, parent.height * (1 - Math.min(1, cartao.pico)) - 1)
                        color: Tema.texto
                    }
                }
                Repeater {
                    model: [100, 75, 50, 25, 0]
                    Row {
                        required property int modelData
                        anchors.left: tubo.right
                        anchors.leftMargin: 8
                        y: tubo.y + tubo.height * (1 - modelData / 100) - 9
                        spacing: 6
                        Rectangle { width: 8; height: 1; color: Tema.suave; anchors.verticalCenter: parent.verticalCenter }
                        Texto { text: parent.modelData; color: Tema.suave; font.pixelSize: 13; height: 18; verticalAlignment: Text.AlignVCenter }
                    }
                }
                Column {
                    anchors { right: parent.right; verticalCenter: tubo.verticalCenter }
                    Numero {
                        anchors.right: parent.right
                        valor: Math.round(cartao.curso * 100) + "%"
                        tamanho: 42
                    }
                    Texto {
                        anchors.right: parent.right
                        visible: cartao.pico > 0.02
                        color: Tema.suave
                        text: qsTr("peak %1%").arg(Math.round(cartao.pico * 100))
                    }
                    Texto {
                        anchors.right: parent.right
                        color: Tema.suave
                        font.pixelSize: 13
                        text: raiz.e.calibrados[cartao.modelData] ? qsTr("calibrated") : cartao.existe ? qsTr("factory") : ""
                    }
                }
                Column {
                    id: accoes
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    spacing: 8
                    Cursor {
                        width: parent.width
                        enabled: raiz.e.livres[cartao.modelData] === true && raiz.e.observa === ""
                        nome: qsTr("Resting foot margin")
                        maximo: 30
                        valor: raiz.e.folgas[cartao.modelData]
                        onEscolhido: (v) => ponte.folga(cartao.modelData, v)
                    }
                    Botao {
                        width: parent.width
                        enabled: raiz.e.livres[cartao.modelData] === true && (raiz.e.observa === "" || (cartao.aObservar && raiz.e.observa === "calibrar"))
                        principal: cartao.existe
                        texto: cartao.aObservar && raiz.e.observa === "calibrar" ? qsTr("Press, let go…") : qsTr("Calibrate")
                        onClicado: ponte.observar("calibrar", cartao.modelData)
                    }
                    Row {
                        width: parent.width
                        spacing: 8
                        Botao {
                            width: (parent.width - 8) / 2
                            enabled: raiz.e.observa === "" || ligado
                            ligado: cartao.aObservar && raiz.e.observa === "identificar"
                            texto: ligado ? qsTr("Press, let go…") : qsTr("Identify")
                            onClicado: ponte.observar("identificar", cartao.modelData)
                        }
                        Botao {
                            width: (parent.width - 8) / 2
                            enabled: cartao.existe && raiz.e.observa === ""
                            texto: qsTr("Reset")
                            onClicado: ponte.reporPedal(cartao.modelData)
                        }
                    }
                }
            }
        }
    }
}
