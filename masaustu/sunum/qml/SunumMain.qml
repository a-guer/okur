import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Okur Sunum'un penceresi: Okur'un kabuğuyla aynı zemin, geçişler ve bildirim (KelamOkur Main.qml), ama hesap, Anytype ve
// bekleyen metin yok. Kapı: bağlantı dosyası ya da sunum anahtarı yoksa kurulum ekranı, ikisi de varsa kitaplık. Kayıtlı
// anahtar okunurken (anahtar zinciri gecikebilir) yalnız zemin, uzarsa sakin bir yazı görünür.
ApplicationWindow {
    id: pencere
    objectName: "sunumPenceresi"

    readonly property real camPayi: 80
    property alias arkaPlan: arkaPlanOgesi   // CamPanel zemini buradan bulur

    width: 1440
    height: 900
    minimumWidth: 960
    minimumHeight: 640
    visible: true
    title: "Okur Sunum"
    color: Tema.zemin
    font.family: Tema.arayuzAilesi
    font.pixelSize: 16

    function sistemKipiniUygula() {
        Tema.sistemKoyuAyarla(Qt.styleHints.colorScheme === Qt.ColorScheme.Dark)
    }
    function kapiyiUygula() {
        if (!SunumKurulumu.belli)
            return
        const ekran = yigin.currentItem
        const kurulumda = ekran !== null && ekran.objectName === "sunumKurulumEkrani"
        if (kurulumda && ekran.duzenleme)
            return   // kitaplıktan açıldı: işi bitince kendi döner
        if (!SunumKurulumu.hazir) {
            if (!kurulumda)
                Gezgin.kok(Qt.resolvedUrl("SunumKurulum.qml"))
        } else if (ekran === null || kurulumda) {
            Gezgin.kok(Qt.resolvedUrl("SunumKitapligi.qml"))
        }
    }

    Component.onCompleted: {
        sistemKipiniUygula()
        Gezgin.yigin = yigin
        Bildirim.parent = bildirimKatmani
        kapiyiUygula()
    }

    Connections {
        target: SunumKurulumu
        function onDegisti() { pencere.kapiyiUygula() }
        function onAnahtarKaydedildi(yalnizOturum) {
            Bildirim.goster(yalnizOturum
                            ? "Anahtar zinciri izin vermedi. Anahtar yalnız program kapanana kadar hatırlanır."
                            : "Sunum anahtarı kaydedildi", yalnizOturum ? 6000 : 0)
        }
    }
    Connections {
        target: Qt.styleHints
        function onColorSchemeChanged() { pencere.sistemKipiniUygula() }
    }

    ArkaPlan {
        id: arkaPlanOgesi
        x: -tasma
        y: -tasma
        width: pencere.width + 2 * tasma
        height: pencere.height + 2 * tasma
        tasma: pencere.camPayi
        okumaTemasi: Gezgin.okumaUstte ? Tema.okumaTemasi : -1
    }

    StackView {
        id: yigin
        objectName: "yigin"
        anchors.fill: parent
        pushEnter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 } }
        pushExit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 140 } }
        popEnter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 } }
        popExit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 140 } }
        replaceEnter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 } }
        replaceExit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 140 } }
    }

    Timer {
        id: beklemeSaati
        property bool gecti: false
        interval: 1500
        running: !SunumKurulumu.belli
        onTriggered: gecti = true
    }
    Yazi {
        objectName: "beklemeYazisi"
        anchors.centerIn: parent
        visible: beklemeSaati.gecti && !SunumKurulumu.belli
        text: "Sunum anahtarı okunuyor…"
        punto: 18
        agirlik: 600
        color: Tema.soluk
    }

    Item {
        id: bildirimKatmani
        objectName: "bildirimKatmani"
        anchors.fill: parent
        z: 100
    }
}
