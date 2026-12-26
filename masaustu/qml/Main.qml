import QtQuick
import QtQuick.Controls.Basic

// Uygulama kabuğu: ArkaPlan (pencereden `camPayi` kadar taşar; cam paneller kenarda da dolu bölge bulanıklaştırır)
// + ekran yığını (Gezgin) + bildirim katmanı. Tema sistemin açık/koyu kipini izler.
ApplicationWindow {
    id: pencere

    readonly property real camPayi: 80
    property alias arkaPlan: arkaPlanOgesi
    // Bağlan akışı ve kapı (Task 11). Ayarlar'ın "Çıkış yap"ı (Task 12) VeriVekili.cikisYap()'ı çağırır; kapı
    // VeriVekili.hesapDegisti ile "baglan"a döner ve bu nesne Bağlan ekranını açar.
    readonly property BaglanDenetleyici baglanti: baglantiNesnesi

    width: 1440
    height: 900
    minimumWidth: 960
    minimumHeight: 640
    visible: true
    title: "Okur"
    color: Tema.zemin
    font.family: Tema.arayuzAilesi
    font.pixelSize: 16

    function sistemKipiniUygula() {
        Tema.sistemKoyuAyarla(Qt.styleHints.colorScheme === Qt.ColorScheme.Dark)
    }

    // Anytype kurulum ekranı açık mı (kapının ikinci katmanı).
    // Açılış sürerken (push tamamlanmadan) currentItem henüz güncel olmayabilir: açılan ekran ayrıca izlenir.
    property var anytypeKurulumEkrani: null
    readonly property bool anytypeKurulumda: anytypeKurulumEkrani !== null
                                             || (yigin.currentItem !== null && yigin.currentItem.objectName === "anytypeKurulum")
    // Kapı açılırken ekranda olan hedef ({ekran, ozellikler}; ekranın `anytypeHedefi` özelliği): kurulum bitince oraya
    // dönülür, yoksa kütüphaneye.
    property var anytypeOncekiHedef: null
    // Anytype kurulumunun belli olması bu kadar ms'den uzun sürerse boş pencere yerine sakin bir bekleme yazısı.
    property int anytypeBeklemeMs: 10000
    readonly property bool anytypeBekleniyor: baglanti.kapi === "uygulama" && AnytypeVekili.kapiAcik
                                              && !AnytypeVekili.kuruluBelli && !AnytypeVekili.acilamiyor && anytypeBeklemeSaati.gecti

    // Kapı: kimlik yoksa (ya da 401/Çıkış'ta) Bağlan ekranı; Okur kapısı geçildiyse ikinci kapı Anytype: hesap
    // girilmemişse ya da yeni hesabın kelimeleri onaylanmamışsa (AnytypeVekili.kurulu, ifadeOnaylandi) kurulum
    // ekranı, yoksa kütüphane. Kapılar henüz belli değilken (veri iş parçacığı hesabı, sır deposu Anytype ifadesini
    // okuyor) yalnız arka plan (10 sn'den uzunsa bekleme yazısı) görünür. KELAM_ANYTYPE_KAPI=0 ikinci kapıyı kapatır
    // (yalnız sınamalar). Kurulum ekranı hesap kurulur kurulmaz kapanmaz (12 kelime ekranda olabilir): kendi
    // `tamamlandi`sıyla önceki hedefe (yoksa kütüphaneye) geçer.
    function kurulumdanDon() {
        const h = anytypeOncekiHedef
        anytypeOncekiHedef = null
        anytypeKurulumEkrani = null   // sonraki kapı (ör. Ayarlar › Hesaptan çık) yeniden açılabilsin
        if (h && h.ekran)
            Gezgin.kok(h.ekran, h.ozellikler || {})
        else
            Gezgin.kok("Kutuphane")
    }
    function kapiyiUygula() {
        if (baglanti.kapi === "baglan") {
            Gezgin.kok("Baglan", { denetleyici: baglanti })
        } else if (baglanti.kapi === "uygulama") {
            // Uygulamaya henüz girilmediyse (ilk açılış ya da Bağlan'dan geliş) kütüphane açılır; sonradan gelen
            // kurulu değişiklikleri kullanıcının bulunduğu ekranı bozmaz.
            const ad = yigin.currentItem ? yigin.currentItem.objectName : ""
            const uygulamayaGiris = ad === "" || ad === "baglanEkrani"
            if (!AnytypeVekili.kapiAcik) {
                if (uygulamayaGiris)
                    Gezgin.kok("Kutuphane")
            } else if (AnytypeVekili.kuruluBelli) {
                if (!AnytypeVekili.kurulu || !AnytypeVekili.ifadeOnaylandi) {
                    if (!anytypeKurulumda) {
                        const simdiki = yigin.currentItem
                        anytypeOncekiHedef = simdiki && simdiki.anytypeHedefi !== undefined ? simdiki.anytypeHedefi : null
                        const ekran = Gezgin.kok("AnytypeKurulum")
                        if (ekran) {
                            anytypeKurulumEkrani = ekran
                            ekran.yokOluyor.connect(() => { if (pencere && pencere.anytypeKurulumEkrani === ekran) pencere.anytypeKurulumEkrani = null })
                            ekran.tamamlandi.connect(() => pencere.kurulumdanDon())
                        }
                    }
                } else if (uygulamayaGiris) {
                    Gezgin.kok("Kutuphane")
                }
            } else if (AnytypeVekili.acilamiyor && uygulamayaGiris) {
                // Anytype şu an açılamıyor, yeniden deneniyor: okuma beklemez; nedeni Ayarlar ve gösterge söyler.
                Gezgin.kok("Kutuphane")
            }
        }
    }

    Timer {
        id: anytypeBeklemeSaati
        property bool gecti: false
        interval: pencere.anytypeBeklemeMs
        running: !AnytypeVekili.kuruluBelli
        onTriggered: gecti = true
    }

    Component.onCompleted: {
        sistemKipiniUygula()
        Gezgin.yigin = yigin
        Bildirim.parent = bildirimKatmani
        SureIzleyici.pencereyiIzle(pencere)
        kapiyiUygula()
    }

    BaglanDenetleyici {
        id: baglantiNesnesi
        onKapiChanged: pencere.kapiyiUygula()
    }

    Connections {
        target: AnytypeVekili
        function onKuruluDegisti() { pencere.kapiyiUygula() }
        function onIfadeOnayiDegisti() { pencere.kapiyiUygula() }
    }

    // Tek cihazda açık (§5.5): bu cihazdan kapanması istenince 10 sn'lik uyarı; sürenin sonunda (bekleyen yazımlar
    // bitti, oturum bırakıldı) pencere kapanır: Okuma ekranı son konumu ve oturumu kendi onClosing'inde yazar.
    // Kaydedilmemiş metin varken pencere kapatılmak istenirse kullanıcıya söylenir: Defter'in bekleyen metinleri bu
    // bilgisayarda saklanır (birleşme k5 Ö-1), yalnız yerel depoya gidemeyenler kapanınca yitirilir; kelime notları
    // (KelimeTaslaklari) bu bilgisayarda saklanır, kaydetmeye dönünce yazılır (Görev 9 düzeltme 2); hiç yazılamayacak
    // olanlar ayrı söylenir (düzeltme 3). Onay ya da 10 sn uyarısı bu bayrağı kurar.
    property bool kapanisOnaylandi: false
    // Kapanış kararı tek yerde: ekranların kendi onClosing'leri (Okuma: oturumu ve konumu yazıp kitabı bırakır) de
    // buna sorar; `closing` sinyalinde accepted=false öteki işleyicileri durdurmaz, sıraları da güvence değildir.
    function kapanisSerbest() {
        if (kapanisOnaylandi)
            return true
        // Odaktaki alanların yazılmamış metni önce bekleyenlere alınır (sayı doğru olsun). Yazım eşit metinde etkisiz.
        const ekran = yigin.currentItem
        if (ekran && typeof ekran.notlariYaz === "function")
            ekran.notlariYaz()
        return KelimeTaslaklari.sayi === 0
    }
    onClosing: (kapanis) => {
        if (kapanisOnaylandi)
            return
        // Ekran kapanışı kendi sorusuyla durdurabilir (Bağlantıdan ekle panelinde atılacak düzenlemeler); yanıt
        // olumluysa kapanış yeniden istenir.
        const ekran = yigin.currentItem
        if (ekran && typeof ekran.kapanisiDurdur === "function" && ekran.kapanisiDurdur(() => pencere.close())) {
            kapanis.accepted = false
            return
        }
        if (kapanisSerbest())
            return
        kapanis.accepted = false
        if (!bekleyenMetinPenceresi.visible)
            bekleyenMetinPenceresi.open()
    }
    IletiPenceresi {
        id: bekleyenMetinPenceresi
        objectName: "bekleyenMetinPenceresi"
        baslik: "Kaydedilmemiş metin var"
        Yazi {
            objectName: "bekleyenMetinYazisi"
            width: parent.width
            text: pencere.bekleyenMetinAciklamasi(KelimeTaslaklari.yitecekSayi, KelimeTaslaklari.bekleyenSayisi,
                                                  KelimeTaslaklari.yazilamayanSayisi, AnytypeVekili.kaydediyor)
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
        dugmeler: [
            IkinciDugme {
                objectName: "bekleyenMetinVazgecDugmesi"
                text: "Vazgeç"
                punto: 14
                onClicked: bekleyenMetinPenceresi.close()
            },
            Dugme {
                objectName: "bekleyenMetinKapatDugmesi"
                text: KelimeTaslaklari.yitecekSayi > 0 ? "Yine de kapat" : "Kapat"
                punto: 14
                onClicked: {
                    bekleyenMetinPenceresi.close()
                    pencere.kapanisOnaylandi = true
                    pencere.close()
                }
            }
        ]
    }

    // Kapanış penceresinin metni, dört sınıf ayrı söylenir: yitecek (yerel depoya gidemeyen Defter metni, bellekte; parametre),
    // saklanan Defter notu (bu bilgisayarda; DefterBekleyenleri.saklanan'dan okunur), saklanan kelime notu (yazılabilecek
    // olanlar: kaydetmeyen kipte kaydetmeye dönünce, kaydeden kipte kelimeye yeniden bakılınca yazılır; parametre) ve hiç
    // yazılamayacak kelime notu (kelimesi sözlükte yok, kaydı silinmiş; Görev 9 düzeltme 3, Y1).
    function bekleyenMetinAciklamasi(yitecek, saklanan, yazilamayan, kaydediyor) {
        const l = []
        if (yitecek > 0)
            l.push("Kaydedilemeyen " + yitecek + " Defter metni bellekte duruyor. Uygulamayı kapatırsan yitirilir.")
        // Birleşme k5 (Ö-1): Defter'in bekleyen metni artık bu bilgisayarda da saklanır (DefterBekleyenleri.saklanan); yalnız
        // yerel depo açık değilken yazılan yitirilir (yitecek: KelimeTaslaklari.yitecekSayi = DefterBekleyenleri.yitecek).
        // Kaydederken bekleyen (yazımı düşmüş) metin açılışta yeniden yazılır.
        if (DefterBekleyenleri.saklanan > 0)
            l.push("Kaydedilmemiş " + DefterBekleyenleri.saklanan + " Defter notu bu bilgisayarda saklanıyor; "
                   + (kaydediyor ? "Okur yeniden açılınca yazılır." : "Okur kaydetmeye dönünce yazılır."))
        if (saklanan > 0)
            l.push("Kaydedilmemiş " + saklanan + " kelime notu bu bilgisayarda saklanıyor; "
                   + (!kaydediyor ? "Okur kaydetmeye dönünce yazılır."
                      // N2: sözlük kapalıyken yeniden bakış yazmaz.
                      : SozlukVekili.agKapali ? "sözlüğü açınca yazılır." : "kelimeye yeniden bakılınca yazılır."))
        if (yazilamayan > 0)
            l.push(KelimeTaslaklari.yazilamayanMetni(yazilamayan))
        return l.join(" ")
    }

    function kapatiliyorUyarisiniUygula() {
        if (AnytypeVekili.oturumDurumu === "kapatiliyor") {
            if (!kapatiliyorUyarisi.visible)
                kapatiliyorUyarisi.open()
        } else if (kapatiliyorUyarisi.visible) {
            kapatiliyorUyarisi.close()
        }
    }
    Connections {
        target: AnytypeVekili
        function onOturumDegisti() { pencere.kapatiliyorUyarisiniUygula() }
        function onKapanisHazir() {
            pencere.kapanisOnaylandi = true   // 10 sn uyarısı zaten bekleyen metni söyledi: ikinci soru yok
            pencere.close()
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

    // Sözlüksüz 0.1.0'la bağlanmış kurulumda bir kerelik sözlük bildirimi (onaylanmadan sözlük ağa çıkmaz).
    SozlukOnayPenceresi {
        etkin: pencere.baglanti.kapi === "uygulama" && !pencere.anytypeKurulumda
    }

    // Güncel onay metninden önce bağlanmış kurulumda bir kerelik hesap bildirimi (Takip raporu; canlı paylaşım
    // sorusu; Takip raporu yanıtı bekler, plan sorgusu beklemez); sözlük bildirimi beklerken onun ardından açılır.
    HesapOnayPenceresi {
        denetleyici: pencere.baglanti
        etkin: pencere.baglanti.kapi === "uygulama" && !pencere.anytypeKurulumda && !SozlukVekili.onayBekliyor
    }

    // Okuma süreleri ve hata özetleri izni: bağlı hesap başına, öbür bildirimlerin ardından; okurken açılmaz.
    KayitOnayPenceresi {
        etkin: pencere.baglanti.kapi === "uygulama" && !pencere.anytypeKurulumda && !SozlukVekili.onayBekliyor
               && !pencere.baglanti.hesapBildirimiBekliyor && !Gezgin.okumaUstte && !kapatiliyorUyarisi.visible
    }

    KapatiliyorUyarisi {
        id: kapatiliyorUyarisi
        cihazAdi: AnytypeVekili.baskaCihazAdi
        sureMs: AnytypeVekili.kapanisUyariMs
    }

    // Anytype kurulumu belli olana dek (yavaş sır deposu): boş pencere yerine sakin bir yazı.
    Yazi {
        objectName: "anytypeBeklemeYazisi"
        anchors.centerIn: parent
        visible: pencere.anytypeBekleniyor
        text: "Anytype hazırlanıyor…"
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
