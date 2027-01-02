import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// "Sunumda görünsün" izni (Okur Sunum tasarımı §3): açarken metnin tamamı, görünecek ad ve "Aç"; izin açıkken yalnız ad
// ("Adı değiştir…"). İstek ancak düğmeyle gider; sonuç (eylemler.sunumSonucu) gelene dek pencere meşguldür. Hata pencerenin
// içinde söylenir, yazılan ad durur. Açmanın sonucu öğrenilemediyse (izin.belirsiz) izin sunucuda açık olabilir: pencere açılmadan
// kapanırsa (Vazgeç, Esc, dışarı basma) kapatma istenir.
IletiPenceresi {
    id: pencere
    objectName: "sunumPenceresi"

    required property var eylemler   // VeriVekili (sınamada sahtesi)
    readonly property var metinler: VeriVekili.metinler.sunum
    property var izin: ({})   // VeriVekili.sunum
    property bool yalnizAd: false
    // Bu pencere açıkken belirsizdi. Sonradan gelen "kapalı" silmez: istek ondan sonra da ulaşmış olabilir.
    property bool belirsizKaldi: false
    readonly property bool izinBelirsiz: izin.belirsiz === true
    readonly property bool acildi: !yalnizAd && izin.acik === true
    property bool mesgul: false
    property string hata: ""
    readonly property bool adVar: adAlani.metin.trim().length > 0

    function ac(adDegisir, ad) {
        yalnizAd = adDegisir
        belirsizKaldi = izinBelirsiz
        mesgul = false
        hata = ""
        adAlani.kur(ad)
        open()
    }
    function gonder() {
        if (mesgul || !opened || !adVar)
            return
        hata = ""
        mesgul = true   // sonuç bu çağrının içinde de gelebilir (veri servisi durmuş): önce işaretlenir
        if (yalnizAd)
            eylemler.sunumAdiniDegistir(adAlani.metin)
        else
            eylemler.sunumAc(adAlani.metin)
    }

    kapatilabilir: !mesgul
    baslik: yalnizAd ? metinler.adDegistirBaslik : metinler.anahtar
    onOpened: adAlani.odaklan()
    onIzinBelirsizChanged: if (izinBelirsiz) belirsizKaldi = true
    onAcildiChanged: if (acildi && !mesgul) close()   // belirsiz açmanın açıldığı öğrenildi
    onClosed: if (!yalnizAd && belirsizKaldi && !acildi) eylemler.sunumKapat()

    Connections {
        target: pencere.eylemler
        ignoreUnknownSignals: true
        function onSunumSonucu(basarili, ileti) {
            if (!pencere.mesgul)
                return
            pencere.mesgul = false
            if (basarili)
                pencere.close()
            else
                pencere.hata = ileti
        }
    }

    // Metin pencereye sığmazsa yalnız o kayar; ad alanı ve düğmeler hep görünür (PaylasPenceresi'ndeki yol).
    Flickable {
        id: kaydirici
        objectName: "sunumMetniKaydirici"
        readonly property real digerleri: adEtiketi.height + adAlani.height
                                          + (hataYazisi.visible ? hataYazisi.height + 12 : 0) + 3 * 12
        readonly property real enCok: pencere.parent
            ? pencere.parent.height - 32 - pencere.cerceveYuksekligi - digerleri : izinMetni.implicitHeight
        readonly property bool kayar: izinMetni.implicitHeight > height + 0.5
        visible: !pencere.yalnizAd
        width: parent.width + 22   // çubuk sağ iç boşlukta
        height: Math.min(izinMetni.implicitHeight, Math.max(72, enCok))
        contentWidth: width
        contentHeight: izinMetni.implicitHeight
        clip: kayar
        interactive: kayar
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: kaydirici.kayar ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }
        Yazi {
            id: izinMetni
            objectName: "sunumMetni"
            width: kaydirici.width - 22
            text: pencere.metinler.metin
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
    }
    KenarSolmasi {
        hedef: kaydirici
        pay: 40
    }

    Yazi {
        id: adEtiketi
        objectName: "sunumAdEtiketi"
        width: parent.width
        text: pencere.metinler.adAlani
        punto: 13
        agirlik: 600
        wrapMode: Text.Wrap
    }
    AdAlani {
        id: adAlani
        width: parent.width
        onEk: "sunum"
        etiket: pencere.metinler.adAlani
        mesgul: pencere.mesgul
        onDuzenlendi: pencere.hata = ""
        onKabul: pencere.gonder()
    }
    Yazi {
        id: hataYazisi
        objectName: "sunumPencereHatasi"
        width: parent.width
        visible: pencere.hata.length > 0
        text: pencere.hata
        punto: 13
        satirAraligi: 1.4
        color: Tema.hata
        wrapMode: Text.Wrap
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }

    dugmeler: [
        IkinciDugme {
            objectName: "sunumVazgecDugmesi"
            text: pencere.metinler.vazgec
            punto: 14
            kapali: pencere.mesgul
            onClicked: pencere.close()
        },
        Dugme {
            objectName: "sunumOnayDugmesi"
            text: pencere.yalnizAd ? pencere.metinler.kaydet : pencere.metinler.ac
            punto: 14
            kapali: pencere.mesgul || !pencere.adVar
            onClicked: pencere.gonder()
        }
    ]
}
