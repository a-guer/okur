import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kütüphane'nin başındaki "Sözlüğe sor" alanı (tasarım 2027-01-02): arama alanı görünüşünde düğme; basınca SozlukAramaKutusu açılır,
// yazı orada yazılır. Kitap aramasından (üst çubuk) ayrıdır.
AbstractButton {
    id: alan
    objectName: "sozlugeSorAlani"
    implicitHeight: 52 + 2 * Tema.kalin
    text: "Sözlüğe sor"
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    Accessible.description: "Ctrl+K"
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    HoverHandler { cursorShape: Qt.IBeamCursor }

    background: CamPanel {
        golgeli: false
        kenarRengi: alan.visualFocus ? Tema.vurgu : Tema.cizgi
        Rectangle {
            anchors.fill: parent
            radius: Tema.yaricap
            color: Tema.murekkep
            opacity: alan.down ? 0.08 : alan.hovered ? 0.04 : 0
        }
    }
    contentItem: Item {
        Simge {
            id: buyutec
            x: 18
            anchors.verticalCenter: parent.verticalCenter
            ad: "ara"
            boyut: 20
            renk: Tema.vurgu
        }
        Yazi {
            x: buyutec.x + buyutec.width + 12
            anchors.verticalCenter: parent.verticalCenter
            width: tus.x - x - 12
            text: alan.text
            punto: 17
            color: Tema.soluk
            elide: Text.ElideRight
        }
        Rectangle {
            id: tus
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            width: tusYazisi.implicitWidth + 16
            height: 24
            radius: 7
            color: "transparent"
            border.width: Tema.kalin
            border.color: Tema.cizgi
            Yazi {
                id: tusYazisi
                anchors.centerIn: parent
                text: "Ctrl+K"
                punto: 12
                color: Tema.soluk
            }
        }
    }
}
