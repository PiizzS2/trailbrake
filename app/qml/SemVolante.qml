import QtQuick
import "."

// Diz o que se passa e o que fazer, em vez de mostrar um painel morto.
Column {
    id: raiz
    readonly property var e: ponte.estado
    // 1: falta o driver desse volante; 2: o nosso está parado; 3: instalado mas ainda não pegou
    readonly property int caso: e.driverFalta !== "" ? 1 : !e.modulos ? 2 : e.motivo === "sem_driver" ? 3 : 0
    spacing: 14

    Texto {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        font.pixelSize: 24
        font.weight: Font.DemiBold
        text: raiz.caso === 1 ? raiz.e.nomeFalta
            : raiz.caso === 2 ? qsTr("The driver is not working")
            : raiz.caso === 3 ? qsTr("Unplug the USB cable and plug it in again")
            : raiz.e.motivo === "arranque" ? qsTr("The wheel is starting up") : qsTr("Plug in the wheel")
    }
    Texto {
        width: Math.min(parent.width, 420)
        anchors.horizontalCenter: parent.horizontalCenter
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: Tema.suave
        lineHeight: 0.98
        text: raiz.caso === 1 ? qsTr("This wheel needs the %1 driver, which comes with Trailbrake. Installing it takes about a minute and asks for your password.").arg(raiz.e.driverFalta)
            : raiz.caso === 2 ? qsTr("This usually happens after a kernel update. Repairing builds it again and asks for your password.")
            : raiz.caso === 3 ? qsTr("The %1 is plugged in, but the driver has not picked it up yet. If it stays like this, repair the driver.").arg(raiz.e.nomeFalta)
            : raiz.e.motivo === "arranque" ? qsTr("It takes a few seconds. If it stays here, unplug the USB cable, wait a little and plug it in again.")
            : qsTr("Connect the USB cable and the power. It shows up here by itself.")
    }
    Botao {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: raiz.caso > 0
        enabled: !raiz.e.reparar
        principal: true
        texto: raiz.e.reparar ? qsTr("Working on it…") : raiz.caso === 1 ? qsTr("Install driver") : qsTr("Repair driver")
        onClicado: raiz.caso === 1 ? ponte.driver(raiz.e.driverFalta, true) : ponte.reparar()
    }
}
