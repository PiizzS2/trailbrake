import QtQuick
import "."

// Os três ajustes do perfil ativo. Aparecem no Início e no Volante.
Column {
    id: raiz
    property bool comNotas: false
    readonly property var e: ponte.estado
    spacing: 14

    Cursor {
        width: parent.width
        nome: qsTr("Rotation angle")
        nota: !raiz.comNotas ? "" : !raiz.e.temAngulo ? qsTr("This wheel changes its angle with its own buttons or in the brand's software.")
            : qsTr("From lock to lock. Use the same value in your games.")
        enabled: raiz.e.temAngulo
        unidade: "°"
        minimo: raiz.e.min
        maximo: raiz.e.max
        passo: 10
        valor: raiz.e.angulo
        onEscolhido: (v) => ponte.ajustar("angulo", v)
    }
    Row {
        id: atalhos
        enabled: raiz.e.temAngulo
        opacity: enabled ? 1 : 0.4
        width: parent.width
        spacing: 8
        readonly property var lista: [270, 360, 540, 720, 900, 1080].filter(a => a >= raiz.e.min && a <= raiz.e.max)
        Repeater {
            model: atalhos.lista
            Botao {
                required property int modelData
                width: (atalhos.width - 8 * (atalhos.lista.length - 1)) / atalhos.lista.length
                texto: modelData + "°"
                ligado: raiz.e.angulo === modelData
                onClicado: ponte.ajustar("angulo", modelData)
            }
        }
    }
    Item { width: 1; height: 4 }
    Cursor {
        width: parent.width
        nome: qsTr("Strength")
        nota: raiz.comNotas ? qsTr("The most that games can use. Lower it if the wheel gets very hot.") : ""
        valor: raiz.e.forca
        onEscolhido: (v) => ponte.ajustar("forca", v)
    }
    Cursor {
        width: parent.width
        nome: qsTr("Centering")
        nota: raiz.comNotas ? qsTr("A spring that pulls to the center. Leave it at 0% in games with force feedback.") : ""
        valor: raiz.e.centragem
        onEscolhido: (v) => ponte.ajustar("centragem", v)
    }
}
