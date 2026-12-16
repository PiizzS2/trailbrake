import QtQuick
import "."

// A letra não tem algarismos da mesma largura: cada um vai na sua caixa, para o
// valor não tremer enquanto o volante roda.
Row {
    id: raiz
    property string valor
    property int tamanho: 20
    property int peso: Font.DemiBold
    property color cor: Tema.texto

    Accessible.role: Accessible.StaticText
    Accessible.name: valor

    Repeater {
        model: raiz.valor.length
        Texto {
            required property int index
            readonly property string letra: raiz.valor.charAt(index)
            text: letra
            color: raiz.cor
            font.pixelSize: raiz.tamanho
            font.weight: raiz.peso
            width: letra >= "0" && letra <= "9" ? Math.ceil(raiz.tamanho * 0.6) : implicitWidth
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
