import QtQuick
import KelamOkur

// Bağlantı/eşitleme durum simgesi (tasarım §7.11; okuma ekranının üst çubuğundaki göstergeler, Defter, Ayarlar › Anytype):
// uygulamanın çizgi simge kümesinden, aynı çizgi kalınlığı ve optik boy. `durum`:
//   "esitli"      yeşil tik (Tema.bagli)          "bagliDegil" kırmızı ünlem (Tema.hata; öne çıkan tek durum)
//   "esitleniyor" dönen eşitleme okları, soluk     "kurulmadi"  soluk artı
//   "cevrimdisi"  üstü çizili bulut, soluk          "bekliyor"   saat, soluk (Anytype'a yazılamıyor, bekliyor; A2-36)
// Geçişte simgeler kısa solmayla (150 ms) yer değiştirir; kutu sabittir, yanındaki yazı kaymaz. Oklar 1,2 sn'de bir tur
// döner; hareket azaltma açıksa (Yardimci.hareketAzalt) durur, simge kalır. Anlamı yanındaki yazı ya da erişilebilir ad taşır.
Item {
    id: kok
    objectName: "durumSimgesi"

    property string durum: "kurulmadi"
    property real boyut: 16
    property real kalinlik: 2.25   // 24'lük kutuda: 16 px'te 1,5 px çizgi
    property bool hareketAzalt: Yardimci.hareketAzalt
    property color solukRenk: Tema.soluk
    property color bagliRenk: Tema.bagli
    property color hataRenk: Tema.hata
    readonly property bool donuyor: donme.running

    implicitWidth: boyut
    implicitHeight: boyut
    Accessible.ignored: true

    component DurumCizgisi: Simge {
        required property string durumAdi
        anchors.centerIn: parent
        objectName: "durumSimgesi_" + durumAdi
        boyut: kok.boyut
        kalinlik: kok.kalinlik
        opacity: kok.durum === durumAdi ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
    }

    DurumCizgisi { durumAdi: "esitli"; ad: "durumTik"; renk: kok.bagliRenk }
    DurumCizgisi {
        id: oklar
        durumAdi: "esitleniyor"
        ad: "durumOklar"
        renk: kok.solukRenk
        NumberAnimation on rotation {
            id: donme
            running: kok.durum === "esitleniyor" && !kok.hareketAzalt && kok.visible
            from: 0
            to: 360
            duration: 1200
            loops: Animation.Infinite
            onRunningChanged: if (!running) oklar.rotation = 0
        }
    }
    DurumCizgisi { durumAdi: "cevrimdisi"; ad: "durumBulutYok"; renk: kok.solukRenk }
    DurumCizgisi { durumAdi: "bagliDegil"; ad: "durumUnlem"; renk: kok.hataRenk }
    DurumCizgisi { durumAdi: "kurulmadi"; ad: "durumArti"; renk: kok.solukRenk }
    DurumCizgisi { durumAdi: "bekliyor"; ad: "durumSaat"; renk: kok.solukRenk }
}
