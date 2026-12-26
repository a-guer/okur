import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Defter'de açılır kapanır başlık satırı: ▸ kapalı / ▾ açık, başlık (en çok 3 satır), sağda "Kitapta göster ↗" (satırın üstüne
// gelince, açıkken ya da klavye odağında). Başlık yanına sığmayacak kadar uzunsa bağlantı açık satırda başlığın altına iner,
// kapalıyken üstüne gelince ilk satırın sonunu örter. Boşluk / Enter açar kapatır.
AbstractButton {
    id: satir
    objectName: "defterBolumu"

    property bool acik: false
    property bool gosterilir: true     // "Kitapta göster" var mı (Yer imleri başlığında yok)
    property var palet: Tema.okuyucu

    signal kitaptaGoster()

    readonly property bool yanYana: olcu.implicitWidth + goster.width + 8 <= width - 20
    readonly property bool altta: gosterilir && acik && !yanYana

    implicitHeight: Math.max(40, baslik.height + 18) + (altta ? goster.height : 0)
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.description: acik ? "Açık, kapatmak için bas" : "Kapalı, açmak için bas"
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: 10
        x: -8
        width: satir.width + 16
        color: satir.palet.murekkep
        opacity: satir.down ? 0.08 : satir.hovered ? 0.045 : 0
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }
    Rectangle {   // klavye odağı
        x: -8
        width: satir.width + 16
        height: satir.height
        radius: 10
        color: "transparent"
        border.width: 2
        border.color: satir.palet.vurgu
        visible: satir.visualFocus
    }

    contentItem: Item {
        Simge {
            id: ok
            x: -2
            y: Math.round(baslik.y + 10 - height / 2)
            ad: "ileri"
            boyut: 14
            renk: satir.palet.soluk
            rotation: satir.acik ? 90 : 0
            Behavior on rotation { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        }
        Yazi {
            id: baslik
            objectName: "defterBolumBasligi"
            x: 20
            y: Math.round((Math.max(40, height + 18) - height) / 2)
            width: parent.width - x
            text: satir.text
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            punto: 14
            agirlik: 600
            satirAraligi: 1.4
            color: satir.palet.murekkep
        }
        Yazi { id: olcu; visible: false; text: satir.text; punto: 14; agirlik: 600 }
        Rectangle {   // uzun başlığın üstünde: harfler karışmasın
            visible: goster.visible && !satir.yanYana && !satir.altta && goster.opacity > 0
            opacity: goster.opacity
            anchors.fill: goster
            anchors.leftMargin: -10
            color: satir.palet.yuzey
        }
        GosterBaglantisi {
            id: goster
            objectName: "kitaptaGoster"
            visible: satir.gosterilir
            palet: satir.palet
            x: satir.altta ? baslik.x : parent.width - width
            y: satir.altta ? baslik.y + baslik.height + 2 : baslik.y + 10 - height / 2
            gorunur: satir.hovered || hovered || satir.acik || visualFocus || satir.visualFocus
            Accessible.description: satir.text
            onClicked: satir.kitaptaGoster()
        }
    }
}
