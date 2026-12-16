import QtQuick
import "."

Item {
    id: raiz
    readonly property var e: ponte.estado

    Painel {
        id: esq
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: (parent.width - 14) * 0.45
        titulo: qsTr("Status")
        Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: [
                    ["Trailbrake", raiz.e.modulos ? qsTr("Working") : qsTr("Stopped"), raiz.e.modulos],
                    [qsTr("Wheel"), raiz.e.ligado ? raiz.e.nome : raiz.e.motivo === "arranque" ? qsTr("Starting up") : raiz.e.nomeFalta !== "" ? qsTr("%1, no driver").arg(raiz.e.nomeFalta) : qsTr("Unplugged"), raiz.e.ligado],
                    [qsTr("Wheel driver"), raiz.e.driver || "—", true],
                    [qsTr("Permissions"), !raiz.e.ligado ? "—" : raiz.e.permissao ? qsTr("Fine") : qsTr("No access to the settings"), !raiz.e.ligado || raiz.e.permissao],
                    [qsTr("Wheel firmware"), raiz.e.firmware || "—", true],
                    ["Kernel", raiz.e.kernel, true],
                    [qsTr("Trailbrake version"), raiz.e.versao, true]
                ]
                Item {
                    id: linha
                    required property var modelData
                    width: parent.width; height: 44
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tema.linha }
                    Texto { id: rotulo; anchors.verticalCenter: parent.verticalCenter; text: linha.modelData[0]; color: Tema.suave }
                    Row {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        spacing: 8
                        Icone { visible: !linha.modelData[2]; nome: "alerta"; cor: Tema.amarelo; width: 18; height: 18; anchors.verticalCenter: parent.verticalCenter }
                        Texto { text: linha.modelData[1]; font.weight: Font.Medium; elide: Text.ElideRight; width: Math.min(implicitWidth, linha.width - rotulo.width - 50) }
                    }
                }
            }
            Item {
                width: parent.width; height: 52
                Texto { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Language"); color: Tema.suave }
                Row {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    spacing: 8
                    Repeater {
                        model: raiz.e.linguas
                        Botao {
                            required property var modelData
                            implicitHeight: 34
                            texto: modelData.nome
                            ligado: raiz.e.lingua === modelData.codigo
                            onClicado: ponte.mudarLingua(modelData.codigo)
                        }
                    }
                }
            }
        }
        Column {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            spacing: 14
            Row {
                spacing: 10
                Botao { texto: raiz.e.reparar ? qsTr("Working on it…") : qsTr("Repair driver"); enabled: !raiz.e.reparar; principal: !raiz.e.modulos; onClicado: ponte.reparar() }
                Botao { texto: qsTr("Copy diagnostics"); onClicado: ponte.copiarDiagnostico() }
            }
            Texto {
                width: parent.width
                wrapMode: Text.Wrap
                color: Tema.suave
                font.pixelSize: 13
                lineHeight: 0.98
                text: qsTr("Free software, not affiliated with any wheel brand. Source and credits at %1").arg("github.com/PiizzS2/trailbrake")
            }
        }
    }
    Painel {
        id: comp
        anchors { left: esq.right; leftMargin: 14; right: parent.right; top: parent.top }
        height: 240
        titulo: qsTr("Behavior")
        Column {
            width: parent.width
            spacing: 10
            Interruptor {
                width: parent.width
                nome: qsTr("Switch profile when I open a game")
                nota: qsTr("Steam games with their own profile, while Trailbrake is open or in the tray.")
                ligado: raiz.e.auto
                onMudado: (v) => ponte.opcao("auto", v)
            }
            Interruptor {
                width: parent.width
                nome: qsTr("Stay in the tray when the window is closed")
                ligado: raiz.e.tabuleiro
                onMudado: (v) => ponte.opcao("tabuleiro", v)
            }
            Interruptor {
                width: parent.width
                nome: qsTr("Start with the computer, in the tray")
                ligado: raiz.e.arranque
                onMudado: (v) => ponte.opcao("arranque", v)
            }
        }
    }
    Painel {
        anchors { left: comp.left; right: parent.right; top: comp.bottom; topMargin: 14; bottom: parent.bottom }
        titulo: qsTr("Drivers for other wheels")
        ListView {
            id: lista
            anchors.fill: parent
            anchors.bottomMargin: -10
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: ponte.drivers
            delegate: Item {
                id: drv
                required property var modelData
                readonly property bool sugerido: raiz.e.driverFalta === modelData.chave || raiz.e.sugerido === modelData.chave
                width: lista.width; height: 50
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tema.linha }
                Column {
                    anchors { left: parent.left; right: acao.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    Texto { width: parent.width; text: drv.modelData.volantes; elide: Text.ElideRight }
                    Texto {
                        width: parent.width; elide: Text.ElideRight
                        color: drv.sugerido ? Tema.acento : Tema.suave
                        font.pixelSize: 13
                        text: drv.modelData.chave + (drv.sugerido ? qsTr(" · for the wheel you have plugged in") : drv.modelData.melhora ? qsTr(" · optional, with more effects") : "")
                    }
                }
                Botao {
                    id: acao
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    width: 96; implicitHeight: 34
                    enabled: !raiz.e.reparar
                    principal: drv.sugerido && !drv.modelData.instalado
                    texto: drv.modelData.instalado ? qsTr("Remove") : qsTr("Install")
                    onClicado: ponte.driver(drv.modelData.chave, !drv.modelData.instalado)
                }
            }
        }
    }
}
