import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Okuma ekranının üst çubuğundaki durum göstergesi (tasarım §7.11, P32; Sözlük ve Anytype): üst çubuk düğmeleriyle aynı hap
// (yükseklik, köşe, 13 px yazı ve rengi, taban çizgisi) ama daha sessiz: dolgusuz; yalnız hata simgesi öne çıkar.
// İçerik: DurumSimgesi (16 px) + `etiket` ("Anytype", "Sözlük"). Durumu simge söyler, yazı yalnız adıdır; erişilebilir ad
// `baslik` ("Anytype bağlı, eşitli"), açıklaması `aciklama`. Yer daralınca (`yaziGorunur` false) yalnız simge kalır, ipucu
// kalır. İpucu uygulamanın kendi kutusu (başlık + tek cümle): üzerine gelince ve klavye odağında. `tiklanabilir`: basınca
// clicked (Anytype: Ayarlar › Anytype); değilse düğme gibi davranmaz, yalnız odaklanır.
// `sayi` > 0 iken simgenin sol üstünde küçük rozet (gönderilmeyi bekleyen değişiklik; A2-31 R1): mürekkep dolgu, zemin rengi
// yazı (≥7:1), çevresinde çubuğun renginde halka; yerleşimi kaydırmaz (yazı yerinde kalır). Sayı erişilebilir açıklamada da var.
Button {
    id: gosterge
    objectName: "durumGostergesi"

    property string durum: "kurulmadi"
    property string etiket
    property string baslik
    property string aciklama
    property int sayi: 0
    property bool yaziGorunur: true
    property bool tiklanabilir: false
    property real yukseklik: 40
    property real punto: 13
    property alias hareketAzalt: simgeOgesi.hareketAzalt
    readonly property alias simgeOgesi: simgeOgesi
    readonly property alias ipucu: ipucuOgesi
    readonly property alias rozet: rozetOgesi
    readonly property bool ipucuAcik: ipucuOgesi.visible
    // Yazılı ve yazısız genişlik (üst çubuk hangisinin sığdığına bunlarla karar verir; yaziGorunur'a bağlı değil).
    readonly property real etiketliGenislik: Math.ceil(14 + simgeOgesi.boyut + 8 + olcu.advanceWidth + 14)
    readonly property real darGenislik: 44

    implicitHeight: yukseklik
    implicitWidth: yaziGorunur ? etiketliGenislik : darGenislik
    padding: 0
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    Accessible.role: tiklanabilir ? Accessible.Button : Accessible.StaticText
    Accessible.name: baslik
    Accessible.description: aciklama
    Keys.onPressed: (olay) => {
        if (olay.key !== Qt.Key_Space && olay.key !== Qt.Key_Return && olay.key !== Qt.Key_Enter)
            return
        // Yalnız bilgi veren gösterge düğme gibi basılmaz; basılabilen Enter ile de basılır (Boşluk'u Button işler).
        if (tiklanabilir && olay.key !== Qt.Key_Space)
            gosterge.click()
        olay.accepted = olay.key !== Qt.Key_Space || !tiklanabilir
    }

    TextMetrics {
        id: olcu
        text: gosterge.etiket
        font.family: etiketYazisi.font.family
        font.pixelSize: gosterge.punto
        font.weight: etiketYazisi.font.weight
    }

    contentItem: Item {
        implicitWidth: satir.implicitWidth
        implicitHeight: satir.implicitHeight
        Row {
            id: satir
            anchors.centerIn: parent
            spacing: 8
            DurumSimgesi {
                id: simgeOgesi
                objectName: "gostergeSimgesi"
                anchors.verticalCenter: parent.verticalCenter
                durum: gosterge.durum
            }
            Yazi {
                id: etiketYazisi
                objectName: "gostergeYazisi"
                anchors.verticalCenter: parent.verticalCenter
                visible: gosterge.yaziGorunur
                text: gosterge.etiket
                punto: gosterge.punto
                // Öbür düğmelerle aynı renk (P37): soluk yazı uygulamada "basılamaz" demek. Durumu yalnız simgenin rengi söyler.
                color: Tema.murekkep
            }
        }
        // Rozet simgenin sol üst köşesinde: simgenin yalnız köşesini örter (durumu simge söyler), yazıdan uzak kalır. Sağ kenarı
        // simgenin 7 px içinde, alt kenarı simgenin 7 px içinde; sayı büyüdükçe sola uzar, düğmenin kenarına 2 px kala sağa
        // kayar. Halka (zemin rengi) rozeti simgeden ayırır.
        Rectangle {
            id: rozetOgesi
            objectName: "gostergeRozeti"
            readonly property string metin: gosterge.sayi > 99 ? "99+" : String(gosterge.sayi)
            readonly property alias dolgu: rozetIci.color
            readonly property alias yaziRengi: rozetYazisi.color
            visible: gosterge.sayi > 0
            height: 17
            width: Math.max(height, Math.ceil(rozetYazisi.implicitWidth) + 9)
            radius: height / 2
            color: Tema.zemin   // çubuğun camı (Tema.ust) zeminin yarı saydamıdır: halka onun opak hâli
            x: Math.max(satir.x + simgeOgesi.x + 7 - width, 2 - gosterge.leftPadding)
            y: Math.max(satir.y + simgeOgesi.y + 7 - height, 1 - gosterge.topPadding)
            antialiasing: true
            Accessible.ignored: true
            Rectangle {
                id: rozetIci
                anchors.fill: parent
                anchors.margins: 1.5
                radius: height / 2
                color: Tema.murekkep
                antialiasing: true
            }
            Yazi {
                id: rozetYazisi
                objectName: "gostergeRozetYazisi"
                anchors.centerIn: parent
                text: rozetOgesi.metin
                punto: 10
                agirlik: 700
                color: Tema.zemin
                Accessible.ignored: true
            }
        }
    }

    background: Item {
        implicitHeight: gosterge.yukseklik
        Rectangle {   // üstüne gelme / basma (yalnız basılabilen gösterge)
            anchors.fill: parent
            radius: Tema.yaricap
            color: Tema.murekkep
            opacity: !gosterge.tiklanabilir ? 0 : gosterge.down ? 0.10 : gosterge.hovered ? 0.05 : 0
            antialiasing: true
            Behavior on opacity { NumberAnimation { duration: 120 } }
        }
        Rectangle {
            anchors.fill: parent
            radius: Tema.yaricap
            color: "transparent"
            border.width: Tema.kalin
            border.color: Tema.cizgi
            antialiasing: true
        }
        Rectangle {   // klavye odağı (düğmelerle aynı)
            anchors.fill: parent
            anchors.margins: -3
            radius: Tema.yaricap + 3
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: gosterge.visualFocus
            antialiasing: true
        }
    }

    ToolTip {
        id: ipucuOgesi
        objectName: "gostergeIpucu"
        visible: gosterge.baslik.length > 0 && gosterge.visible && (gosterge.hovered || gosterge.visualFocus)
        delay: gosterge.visualFocus ? 0 : 500
        y: gosterge.height + 14   // üst çubuğun altına; yandaki düğmeleri örtmez
        x: Math.round((gosterge.width - width) / 2)
        margins: 12
        leftPadding: 14
        rightPadding: 14
        topPadding: 9
        bottomPadding: 10
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90 } }
        contentItem: Column {
            spacing: 3
            Yazi {
                objectName: "gostergeIpucuBasligi"
                text: gosterge.baslik
                punto: 13
                agirlik: 600
                color: Tema.zemin
            }
            Yazi {
                objectName: "gostergeIpucuMetni"
                visible: text.length > 0
                // Satırlar dengeli kırılır (son satırda tek sözcük kalmasın); en çok 360 px.
                readonly property int satirSayisi: Math.ceil(implicitWidth / 360)
                width: satirSayisi <= 1 ? implicitWidth : Math.min(360, Math.ceil(implicitWidth / satirSayisi) + 24)
                text: gosterge.aciklama
                punto: 13
                satirAraligi: 1.35
                color: Tema.zemin
                opacity: 0.86
                wrapMode: Text.Wrap
            }
        }
        background: Rectangle {
            radius: Math.min(Tema.yaricap, 10)
            color: Tema.murekkep
        }
    }
}
