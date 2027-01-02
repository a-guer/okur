import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Tek cihazda açık (tasarım §5.5): kaydetmeyen kip şeridi (metin, düğmeler, üç durum), soluk Not al / Vurgula / yer imi
// düğmeleri ve açıklama, "kapatılıyor" uyarısının 10 sn'lik geri sayımı. Gerçek okuma ekranı ve gerçek veri iş parçacığı
// (qml_veri_main.cpp); oturum durumu Sinama.oturumSur() ile sürülür (motor yok).
TestCase {
    id: sinama
    name: "KaydetmeyenKip"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"

    StackView {
        id: yigin
        anchors.fill: parent
    }

    function init() {
        Ayarlar.punto = 20
        Ayarlar.satir = 1.8
        Ayarlar.kitapYazisi = 0
        Ayarlar.ciftSayfa = false
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        Sinama.oturumSur("serbest", "")
        Sinama.istekleriKaydet(true)
        verify(Sinama.sifirla())
    }

    function cleanup() {
        yigin.clear()
        Sinama.istekleriKaydet(false)
        Sinama.oturumSur("serbest", "")
    }

    function okumaAc() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.kok("Okuma", { kitap: sozler })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir, 10000)
        tryVerify(() => !yigin.busy)
        return ekran
    }

    function test_serbestken_serit_yok() {
        const ekran = okumaAc()
        const serit = findChild(ekran, "kaydetmeyenKipSeridi")
        verify(serit)
        verify(!serit.visible)
        compare(AnytypeVekili.kaydediyor, true)
        const d = findChild(ekran, "yerImiDugmesi")
        compare(d.opacity, 1)
    }

    function test_kaydetmiyor_seridi_metin_ve_dugme() {
        const ekran = okumaAc()
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        const serit = findChild(ekran, "kaydetmeyenKipSeridi")
        tryVerify(() => serit.visible)
        compare(findChild(serit, "seritYazisi").text, "Bu oturum kaydedilmiyor — Okur Ofis Mac cihazında açık.")
        const d = findChild(serit, "seritDugmesi")
        verify(d.visible)
        compare(d.text, "O cihazı kapat")
        verify(serit.height <= 28)
        // Şerit üst çubuğun altında, kâğıdın üstünde değil: kâğıt çubuğun altındaki boşlukta başlar.
        const kagit = findChild(ekran, "tekSayfa")
        verify(kagit)
        verify(serit.mapToItem(ekran, 0, serit.height).y <= kagit.mapToItem(ekran, 0, 0).y)
        // Düğme servise kapatma isteği gönderir (kancayla kaydedilir).
        compare(Sinama.istekler().length, 0)
        tryVerify(() => d.x > 0)   // yerleşim bitsin
        mouseClick(d)
        compare(Sinama.istekler(), ["kapatmaIste"])
    }

    function test_bekleniyor_ve_yanit_yok() {
        const ekran = okumaAc()
        const serit = findChild(ekran, "kaydetmeyenKipSeridi")
        Sinama.oturumSur("bekleniyor", "Ofis Mac")
        tryVerify(() => serit.visible)
        compare(findChild(serit, "seritYazisi").text, "Ofis Mac kapatılıyor…")
        verify(!findChild(serit, "seritDugmesi").visible)

        Sinama.oturumSur("yanitYok", "Ofis Mac")
        compare(findChild(serit, "seritYazisi").text, "Ofis Mac yanıt vermiyor (uykuda ya da çevrimdışı olabilir).")
        const d = findChild(serit, "seritDugmesi")
        verify(d.visible)
        compare(d.text, "Yine de burada kaydet")
        tryVerify(() => d.x > 0)
        mouseClick(d)
        compare(Sinama.istekler(), ["yineDeKaydet"])
    }

    function test_soluk_yer_imi_aciklama_verir_yazmaz() {
        const ekran = okumaAc()
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        const d = findChild(ekran, "yerImiDugmesi")
        tryCompare(d, "opacity", 0.45)
        mouseClick(d)
        compare(Bildirim.metin, "Bu oturum kaydedilmiyor — Okur Ofis Mac cihazında açık.")
        verify(Bildirim.acik)
        compare(ekran.okuyucu.yerImi.length, 0)
        keyClick(Qt.Key_D, Qt.ControlModifier)
        compare(ekran.okuyucu.yerImi.length, 0)

        // Kaydetmeye dönünce düğme normal çalışır.
        Sinama.oturumSur("serbest", "")
        tryCompare(d, "opacity", 1)
        mouseClick(d)
        compare(Bildirim.metin, "Yer imi eklendi")
        verify(ekran.okuyucu.yerImi.length > 0)
    }

    // Sayfaya not (düğme ve N): soluk, basınca kipin açıklaması; Defter açılmaz.
    function test_sayfaya_not_soluk_ve_aciklama() {
        const ekran = okumaAc()
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        const d = findChild(ekran, "sayfaNotuDugmesi")
        tryCompare(d, "opacity", 0.45)
        mouseClick(d)
        compare(Bildirim.metin, "Bu oturum kaydedilmiyor — Okur Ofis Mac cihazında açık.")
        verify(!ekran.defterAcik)
        Bildirim.acik = false
        keyClick(Qt.Key_N)
        verify(Bildirim.acik)
        verify(!ekran.defterAcik)
        Sinama.oturumSur("serbest", "")
        tryCompare(d, "opacity", 1)
    }

    function test_secim_cubugu_soluk_ve_aciklama() {
        const ekran = okumaAc()
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        const cubuk = findChild(ekran, "secimCubugu")
        verify(cubuk)
        compare(cubuk.kaydetmiyor, true)
        cubuk.ac("secim", Qt.rect(300, 300, 200, 24), "")
        tryVerify(() => cubuk.acik)
        const vurgula = findChild(cubuk, "cubukVurgula")
        verify(vurgula)
        compare(vurgula.opacity, 0.5)
        mouseClick(vurgula)
        compare(Bildirim.metin, "Bu oturum kaydedilmiyor — Okur Ofis Mac cihazında açık.")
        compare(cubuk.kip, "secim")   // renk kipine geçmedi
        const notDugmesi = findChild(cubuk, "cubukNot")
        compare(notDugmesi.opacity, 0.5)
        Bildirim.acik = false
        mouseClick(notDugmesi)
        verify(Bildirim.acik)
        verify(!ekran.defterGorunur)   // Not al Defter'i açmadı
    }

    // Düzeltme turu 1, Mi-3: Notlar'ın düzenleyicisinde silme sorusu açıkken kaydetmeyen kipe geçildi: Evet silmez, pencere
    // açık kalır, nedeni söylenir.
    function test_notlar_silme_kaydetmeyen_kipte_soylenir() {
        const ekran = okumaAc()
        const duz = Qt.createQmlObject("import KelamOkur; NotDuzenleyici {}", ekran)
        let silinen = 0
        duz.silinsin.connect(() => ++silinen)
        duz.ac("alıntı", "eski not", "anahtar-1")
        tryVerify(() => duz.opened)
        const alan = findChild(duz.contentItem, "defterNotAlani")
        alan.text = ""
        const soru = findChild(duz.contentItem, "silmeSorusu")
        tryVerify(() => soru.visible, 3000)
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        Bildirim.acik = false
        mouseClick(findChild(soru, "notuSil"))
        compare(silinen, 0)
        verify(duz.visible)
        verify(Bildirim.acik)
        compare(Bildirim.metin, "Bu oturum kaydedilmiyor — Okur Ofis Mac cihazında açık.")
        Sinama.oturumSur("serbest", "")
        duz.close()
        tryVerify(() => !duz.visible)
        duz.destroy()
    }

    // Notlar'ın not düzenleyicisi kaydetmeye açıkken açıldı, yazılırken kaydetmeyen kipe geçildi: metin yitmez, pencere
    // açık kalır, Kaydet engellenir ve neden yanında yazar; kaydetmeye dönünce Kaydet açılır.
    function test_not_duzenleyici_kaydetmeye_donene_dek_metni_tutar() {
        const ekran = okumaAc()
        const duz = Qt.createQmlObject("import KelamOkur; NotDuzenleyici {}", ekran)
        verify(duz)
        duz.ac("alıntı", "", "")
        tryVerify(() => duz.visible)
        const alan = findChild(duz.contentItem, "defterNotAlani")
        alan.text = "yazdığım not"
        const kaydet = findChild(duz.contentItem, "notKaydet")
        const aciklama = findChild(duz.contentItem, "notKaydetmiyorAciklamasi")
        verify(!aciklama.visible)
        verify(!kaydet.kapali)
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        tryVerify(() => aciklama.visible)
        verify(aciklama.text.indexOf("Bu oturum kaydedilmiyor — Okur Ofis Mac cihazında açık.") === 0)
        verify(kaydet.kapali)
        let kaydedilenler = 0
        duz.kaydet.connect(() => ++kaydedilenler)
        duz.kaydetVeKapat()   // Ctrl+Enter yolu
        mouseClick(kaydet)
        compare(kaydedilenler, 0)
        verify(duz.visible)
        compare(alan.text, "yazdığım not")
        Sinama.oturumSur("serbest", "")
        tryVerify(() => !aciklama.visible)
        verify(!kaydet.kapali)
        duz.close()
        tryVerify(() => !duz.visible)
        duz.destroy()
    }

    function test_kapatiliyor_uyarisi_10_sn_sayar() {
        // Uyarı Main.qml'de; burada gerçek Main oluşturulur.
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            const uyari = findChild(pencere.contentItem, "kapatiliyorUyarisi") || findChild(pencere, "kapatiliyorUyarisi")
            verify(uyari)
            verify(!uyari.visible)
            compare(AnytypeVekili.kapanisUyariMs, 10000)
            Sinama.oturumSur("kapatiliyor", "Ofis Mac")
            tryVerify(() => uyari.visible, 5000)
            compare(uyari.sureMs, 10000)
            const yazi = findChild(uyari, "uyariMetni")
            compare(yazi.text, "Okur başka bir cihazda (Ofis Mac) açıldı. Notların kaydedildi; burada kapatılıyor.")
            compare(findChild(uyari, "geriSayimYazisi").text, "10 sn içinde kapanacak")
            // Süre akar: 1.5 sn sonra en çok 8 sn kalmış (aşağı yuvarlanır), yazı çubukla uyumlu, çubuk daralmış.
            wait(1500)
            const kalan = uyari.kalanSaniye
            verify(kalan <= 8 && kalan >= 7, "kalan " + kalan)
            compare(kalan, Math.floor(uyari.kalan * 10))
            compare(findChild(uyari, "geriSayimYazisi").text, kalan + " sn içinde kapanacak")
            verify(uyari.kalan < 0.95 && uyari.kalan > 0.7)
            // Kapatılamaz (Esc, dışarı basma).
            keyClick(Qt.Key_Escape)
            verify(uyari.visible)
            // Durum değişirse (ör. iptal) uyarı kalkar.
            Sinama.oturumSur("serbest", "")
            tryVerify(() => !uyari.visible, 3000)
        } finally { pencere.destroy() }
    }

    // Kaydetmeyen kipte bekleyen kelime notu 10 sn uyarısında doğru söylenir. Görev 9 düzeltme 2: kelime notları artık bu
    // bilgisayarda saklanır (uygulama kapanınca yitmez); uyarı "yitirilecek" demez, "kaydedildi" de demez (P25). Yitirilen
    // yalnız Defter'in bellekteki metnidir (test_defter_ve_kelime_bekleyenleri_ayri_soylenir). Düzeltme 3 (Y1): bekleyen
    // yazılabilecek bir nottur (sözcüğü henüz bilinmeyen kelimenin notu: yeniden bakılınca yazılır); sözcüğü olmayan düzenleme
    // hiç yazılamaz, o ayrı söylenir (test_defter_ve_kelime_bekleyenleri_ayri_soylenir).
    function test_kapatiliyor_uyarisi_bekleyen_metni_soyler() {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            KelimeTaslaklari.aramaKoy("kelime", "yazılmamış not", { kelime: "kelime" })
            Sinama.oturumSur("kapatiliyor", "Ofis Mac")
            const uyari = findChild(pencere, "kapatiliyorUyarisi")
            tryVerify(() => uyari.visible, 5000)
            const metin = findChild(uyari, "uyariMetni").text
            compare(metin, "Okur başka bir cihazda (Ofis Mac) açıldı; burada kapatılıyor. Kaydedilmemiş kelime notların bu"
                           + " bilgisayarda saklanıyor; Okur burada kaydetmeye dönünce yazılır.")
            verify(metin.indexOf("yitiril") < 0, metin)
            verify(metin.indexOf("kaydedildi") < 0, metin)   // P25: doğruyu söyler
            KelimeTaslaklari.temizle()
            compare(findChild(uyari, "uyariMetni").text,
                    "Okur başka bir cihazda (Ofis Mac) açıldı. Notların kaydedildi; burada kapatılıyor.")
        } finally {
            KelimeTaslaklari.temizle()
            pencere.destroy()
        }
    }

    // P25 I3: Defter'de yazılamamış not metni de bekleyen sayılır (kapanışta sorulur, uyarı söyler).
    function test_defterin_bekleyen_metni_sayilir() {
        Varlik.kulliyatGerek(sinama)
        const not_ = Sinama.isaretYaz(sozler, 2, 200, 240, "highlight", "Masada")
        const m = Qt.createQmlObject("import KelamOkur; DefterModeli {}", sinama)
        try {
            m.kitapAyarla(sozler)
            tryVerify(() => m.hazir && m.notaKay(not_) >= 0, 20000)
            Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
            compare(KelimeTaslaklari.sayi, 0)
            m.notYaz(not_, "Masada yazılmamış")
            compare(m.bekleyenYazim, 1)
            compare(DefterBekleyenleri.sayi, 1)
            compare(KelimeTaslaklari.sayi, 1)
            Sinama.oturumSur("serbest", "")
            tryCompare(KelimeTaslaklari, "sayi", 0, 5000)
        } finally { m.destroy() }
    }

    // Bekleyen metin varken pencere kapatılmak istenirse kapanmaz, uyarı çıkar; "Yine de kapat" kapatır.
    function test_pencere_kapatma_bekleyen_metinde_uyarir() {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            const ileti = findChild(pencere, "bekleyenMetinPenceresi")
            verify(ileti)
            // Bekleyen metin yok: uyarı çıkmaz (kapanış engellenmez).
            verify(!ileti.visible)
            // Kaydın yokluğu ancak sözlük özeti gelince bilinir (Sinama.sifirla'dan sonra eşzamansız).
            tryVerify(() => SozlukVekili.ozetHazir, 5000)
            KelimeTaslaklari.taslakKoy("kelime", "yazılmamış taslak")
            pencere.close()
            tryVerify(() => ileti.visible, 3000)
            verify(pencere.visible)
            // Kip açıkken yazım düştüyse de doğru: nedeni söylemez. Düzeltme 2: kelime notu bu bilgisayarda saklanır, kapanınca
            // yitmez; pencere bunu söyler, düğme "Yine de kapat" değil "Kapat". Düzeltme 3 (Y1): bu taslağın sözcüğünün kaydı
            // yok: not hiç yazılamaz ("kaydetmeye dönünce yazılır" denmez; bu cihaz zaten kaydediyor).
            compare(findChild(ileti, "bekleyenMetinYazisi").text,
                    "1 kelime notu yazılamıyor (kelimesi sözlükte yok ya da kaydı silinmiş); bu bilgisayarda saklanıyor."
                    + " Kelimeler'deki Yazılamayan notlar'dan kopyalayabilir ya da silebilirsin.")
            compare(findChild(ileti, "bekleyenMetinKapatDugmesi").text, "Kapat")
            // Vazgeç: pencere açık kalır, metin yerinde.
            findChild(ileti, "bekleyenMetinVazgecDugmesi").clicked()
            tryVerify(() => !ileti.visible, 3000)
            verify(pencere.visible)
            compare(KelimeTaslaklari.sayi, 1)
            // Yine de kapat.
            pencere.close()
            tryVerify(() => ileti.visible, 3000)
            findChild(ileti, "bekleyenMetinKapatDugmesi").clicked()
            tryVerify(() => !pencere.visible, 3000)
        } finally {
            KelimeTaslaklari.temizle()
            pencere.destroy()
        }
    }

    // Görev 9 düzeltme 3 (Y1): kaydeden kipte yazılabilecek bekleyen kelime notu (sözcüğü henüz bilinmeyen kelimenin notu)
    // kapanışta "kaydetmeye dönünce yazılır" diye anlatılmaz (bu cihaz zaten kaydediyor): kelimeye yeniden bakılınca yazılır.
    function test_kaydederken_bekleyen_kelime_notu_kaydetmeye_donunce_denmez() {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            KelimeTaslaklari.aramaKoy("kelime", "yazılmamış not", { kelime: "kelime" })
            compare(KelimeTaslaklari.yazilamayanSayisi, 0)
            const ileti = findChild(pencere, "bekleyenMetinPenceresi")
            pencere.close()
            tryVerify(() => ileti.visible, 3000)
            compare(findChild(ileti, "bekleyenMetinYazisi").text,
                    "Kaydedilmemiş 1 kelime notu bu bilgisayarda saklanıyor; kelimeye yeniden bakılınca yazılır.")
            compare(findChild(ileti, "bekleyenMetinKapatDugmesi").text, "Kapat")
            findChild(ileti, "bekleyenMetinVazgecDugmesi").clicked()
            tryVerify(() => !ileti.visible, 3000)
        } finally {
            KelimeTaslaklari.temizle()
            pencere.destroy()
        }
    }

    // Kapanış vetosu okuma ekranını korur: Okuma açıkken bekleyen metin varsa ve "Vazgeç" denirse kitap açık kalır
    // (oturum/konum yazılıp kitap bırakılmaz); "Yine de kapat" kitabı kapatır.
    function test_kapanis_vetosu_okuma_ekranini_korur() {
        Varlik.kulliyatGerek(sinama)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            // Main'in açılış kapısı yerleşsin (sınamada bağlantı dosyası yok: Bağlan ekranı), sonra okuma.
            tryVerify(() => Gezgin.yigin.currentItem && Gezgin.yigin.currentItem.objectName === "baglanEkrani"
                      && !Gezgin.yigin.busy, 5000)
            Gezgin.kok("Okuma", { kitap: sozler })
            tryVerify(() => Gezgin.yigin.currentItem && Gezgin.yigin.currentItem.objectName === "okumaEkrani", 5000)
            const oku = Gezgin.yigin.currentItem.okuyucu
            tryVerify(() => oku.hazir, 10000)
            compare(oku.kitap, sozler)
            const ileti = findChild(pencere, "bekleyenMetinPenceresi")
            KelimeTaslaklari.taslakKoy("kelime", "yazılmamış taslak")
            pencere.close()
            tryVerify(() => ileti.visible, 3000)
            findChild(ileti, "bekleyenMetinVazgecDugmesi").clicked()
            tryVerify(() => !ileti.visible, 3000)
            verify(pencere.visible)
            compare(oku.kitap, sozler)
            verify(oku.hazir)
            // Yine de kapat: kitap kapanır (oturum ve konum yazılır).
            pencere.close()
            tryVerify(() => ileti.visible, 3000)
            findChild(ileti, "bekleyenMetinKapatDugmesi").clicked()
            tryVerify(() => !pencere.visible, 3000)
            compare(oku.kitap, "")
        } finally {
            KelimeTaslaklari.temizle()
            pencere.destroy()
            Gezgin.yigin = yigin
        }
    }

    // Bağlantıdan ekle (Görev 7 düzeltme 1, I1): açık ekran kapanışı durdurabilir (kapanisiDurdur); sürdürülünce
    // pencere kapanır.
    Component {
        id: durdurucuBileseni
        Item {
            property var devam: null
            property bool birak: false
            function kapanisiDurdur(d) {
                if (birak)
                    return false
                devam = d
                return true
            }
        }
    }
    function test_pencere_kapatma_ekran_durdurur() {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        const durdurucu = durdurucuBileseni.createObject(null)
        try {
            Gezgin.yigin.push(durdurucu, {}, StackView.Immediate)
            compare(Gezgin.yigin.currentItem, durdurucu)
            pencere.close()
            wait(100)
            verify(pencere.visible, "ekran durdurdu")
            verify(typeof durdurucu.devam === "function")
            durdurucu.birak = true
            durdurucu.devam()
            tryVerify(() => !pencere.visible, 3000)
        } finally {
            pencere.destroy()
            durdurucu.destroy()
            Gezgin.yigin = yigin
        }
    }

    // Görev 9 düzeltme 2 (I1, sınıf satırı "uygulama kapanışı"): Defter'in ve kelime notlarının bekleyen metni kapanış
    // penceresinde ve 10 sn uyarısında ayrı ayrı, doğru söylenir. Birleşme k5 (Ö-1): Defter'in bekleyen metni de artık bu
    // bilgisayarda saklanır (yitirilmez): düğme "Kapat"; "Yine de kapat" yalnız saklanamayan metin varken.
    function test_defter_ve_kelime_bekleyenleri_ayri_soylenir() {
        Varlik.kulliyatGerek(sinama)
        const not_ = Sinama.isaretYaz(sozler, 2, 200, 240, "highlight", "Masada")
        const m = Qt.createQmlObject("import KelamOkur; DefterModeli {}", sinama)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            m.kitapAyarla(sozler)
            tryVerify(() => m.hazir && m.notaKay(not_) >= 0, 20000)
            Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
            m.notYaz(not_, "Masada yazılmamış")
            KelimeTaslaklari.taslakKoy("kelime", "yazılmamış taslak")
            KelimeTaslaklari.aramaKoy("başka", "arama notu", { kelime: "başka" })
            compare(KelimeTaslaklari.yitecekSayi, 0)   // Defter'in metni yerel depoda: yitmez
            compare(KelimeTaslaklari.kelimeSayisi, 2)
            compare(KelimeTaslaklari.sayi, 3)
            compare(DefterBekleyenleri.saklanan, 1)
            compare(DefterBekleyenleri.yitecek, 0)
            // Kaydın yokluğu ancak sözlük özeti gelince bilinir: "kelime"nin taslağı hiç yazılamaz (Y1), "başka"nın arama notu
            // yazılabilir.
            tryVerify(() => SozlukVekili.ozetHazir, 5000)
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
            compare(KelimeTaslaklari.bekleyenSayisi, 1)
            // 10 sn uyarısının metni de ikisini birlikte, "yitirilecek" demeden söyler; yazılamayanı ayrı söyler.
            const uyari = findChild(pencere, "kapatiliyorUyarisi")
            uyari.cihazAdi = "Ofis Mac"
            compare(findChild(uyari, "uyariMetni").text,
                    "Okur başka bir cihazda (Ofis Mac) açıldı; burada kapatılıyor. Kaydedilmemiş Defter ve kelime notların"
                    + " bu bilgisayarda saklanıyor; Okur burada kaydetmeye dönünce yazılır. 1 kelime notu yazılamıyor"
                    + " (kelimesi sözlükte yok ya da kaydı silinmiş); bu bilgisayarda saklanıyor. Kelimeler'deki Yazılamayan"
                    + " notlar'dan kopyalayabilir ya da silebilirsin.")
            KelimeTaslaklari.temizle()
            compare(findChild(uyari, "uyariMetni").text,
                    "Okur başka bir cihazda (Ofis Mac) açıldı; burada kapatılıyor. Kaydedilmemiş Defter notların bu"
                    + " bilgisayarda saklanıyor; Okur burada kaydetmeye dönünce yazılır.")
            KelimeTaslaklari.taslakKoy("kelime", "yazılmamış taslak")
            KelimeTaslaklari.aramaKoy("başka", "arama notu", { kelime: "başka" })
            const ileti = findChild(pencere, "bekleyenMetinPenceresi")
            pencere.close()
            tryVerify(() => ileti.visible, 3000)
            // Düzeltme 3 (Y1): kaydı olmayan sözcüğün taslağı hiç yazılamaz, ayrı ve doğru söylenir; sözcüğü henüz bilinmeyen
            // kelimenin notu kaydetmeye dönünce (yeniden bakılıp) yazılır.
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
            compare(findChild(ileti, "bekleyenMetinYazisi").text,
                    "Kaydedilmemiş 1 Defter notu bu bilgisayarda saklanıyor; Okur kaydetmeye dönünce yazılır. Kaydedilmemiş"
                    + " 1 kelime notu bu bilgisayarda saklanıyor; Okur kaydetmeye dönünce yazılır. 1 kelime notu yazılamıyor"
                    + " (kelimesi sözlükte yok ya da kaydı silinmiş); bu bilgisayarda saklanıyor. Kelimeler'deki Yazılamayan"
                    + " notlar'dan kopyalayabilir ya da silebilirsin.")
            compare(findChild(ileti, "bekleyenMetinKapatDugmesi").text, "Kapat")
            findChild(ileti, "bekleyenMetinVazgecDugmesi").clicked()
            tryVerify(() => !ileti.visible, 3000)
            // "Kapatılıyor" kipinde bu cihaz yine kaydeder (§5.5): Defter'in bekleyeni yazılır; sözcüğü bilinmeyen kelimenin notu
            // (sözlüğe ulaşılamıyor) saklanmayı sürdürür, kaydı olmayan sözcüğün taslağı yazılamaz: uyarı ikisini ayrı söyler.
            Sinama.oturumSur("kapatiliyor", "Ofis Mac")
            tryVerify(() => uyari.visible, 5000)
            tryCompare(DefterBekleyenleri, "sayi", 0, 5000)
            compare(KelimeTaslaklari.kelimeSayisi, 2)
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
            compare(findChild(uyari, "uyariMetni").text,
                    "Okur başka bir cihazda (Ofis Mac) açıldı; burada kapatılıyor. Kaydedilmemiş kelime notların bu"
                    + " bilgisayarda saklanıyor; Okur burada kaydetmeye dönünce yazılır. 1 kelime notu yazılamıyor (kelimesi sözlükte yok ya da kaydı"
                    + " silinmiş); bu bilgisayarda saklanıyor. Kelimeler'deki Yazılamayan notlar'dan kopyalayabilir ya da"
                    + " silebilirsin.")
        } finally {
            KelimeTaslaklari.temizle()
            Sinama.oturumSur("serbest", "")
            tryCompare(DefterBekleyenleri, "sayi", 0, 5000)
            pencere.destroy()
            m.destroy()
        }
    }
}
