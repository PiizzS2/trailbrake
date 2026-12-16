pragma Singleton
import QtQuick

// As cores são as dos ecrãs de tempos: roxo é o melhor setor, e os pedais
// seguem a telemetria (verde acelera, vermelho trava, amarelo embraia).
QtObject {
    readonly property color fundo: "#0f1012"
    readonly property color barra: "#15171a"
    readonly property color painel: "#1b1d21"
    readonly property color relevo: "#25282e"
    readonly property color relevoVivo: "#30343c"
    readonly property color linha: "#2b2e35"
    readonly property color texto: "#eceef2"
    readonly property color suave: "#a3a9b5"
    readonly property color acento: "#b06cff"
    readonly property color acentoTexto: "#160627"
    readonly property color verde: "#4bd787"
    readonly property color vermelho: "#ff5a52"
    readonly property color amarelo: "#ffc24a"
    readonly property string letra: "Trailbrake Sans"

    readonly property var corPedal: ({ embraiagem: amarelo, travao: vermelho, acelerador: verde })
    readonly property var nomePedal: ({ embraiagem: qsTr("Clutch"), travao: qsTr("Brake"), acelerador: qsTr("Throttle") })
}
