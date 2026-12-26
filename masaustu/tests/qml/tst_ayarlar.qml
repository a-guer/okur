import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur

// Ayarlar ekranı (Task 12): soluk öğeler, görünüm ayarlarının Ayarlar'a yazılması ve önizleme, Eşitleme bölümü
// (sahte durum ve eylemlerle; bu süreçte veri iş parçacığı yok, sunucuya hiçbir şey gitmez).
TestCase {
    id: sinama
    name: "AyarlarEkrani"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    Component {
        id: ekranBileseni
        AyarlarEkrani { anchors.fill: parent }
    }

    // VeriVekili yerine: çağrıları kaydeder; metin yardımcıları gerçek VeriVekili'ninkiler.
    Component {
        id: sahteBileseni
        QtObject {
            property var cagrilar: []
            property string iceAktarDonusu: ""
            property bool sunucuDegissin: false
            signal onayGeriAlindi(bool basarili)
            signal baglantiSunucuDegisti()
            function baglantiIceAktar(adres) {
                kaydet("baglantiIceAktar:" + adres)
                if (iceAktarDonusu.length === 0 && sunucuDegissin)
                    baglantiSunucuDegisti()   // gerçek VeriVekili gibi: çağrı dönmeden
                return iceAktarDonusu
            }
            function kaydet(c) { cagrilar = cagrilar.concat([c]) }
            function esitlemeyiAc() { kaydet("esitlemeyiAc") }
            function onayiGeriAl() { kaydet("onayiGeriAl") }
            function onayiReddet() { kaydet("onayiReddet") }
            function esitle(neden) { kaydet("esitle:" + neden) }
            function cikisYap() { kaydet("cikisYap") }
            function esitlemeSatiri(d) { return VeriVekili.esitlemeSatiri(d) }
            function cikisMetni(n) { return VeriVekili.cikisMetni(n) }
            function yalnizBuradaMetni(n) { return VeriVekili.yalnizBuradaMetni(n) }
            function parmakIziSatiri(p) { return VeriVekili.parmakIziSatiri(p) }
        }
    }


    function kur() {
        const e = createTemporaryObject(ekranBileseni, sinama)
        verify(e)
        waitForRendering(e)   // Row/Column yerleşimi (polish) tıklamadan önce
        return e
    }

    // Eşitleme sekmesi açık, sahte eylemlerle.
    function esitlemeKur(durum, hesap) {
        const e = kur()
        const sahte = createTemporaryObject(sahteBileseni, sinama)
        e.esitleme.eylemler = sahte
        e.esitleme.durum = durum
        e.esitleme.hesap = hesap || { satir: "KK-0007 · MacBook Air", parmakIzi: "698B EA63 DC44 A344",
                                      sirDeposu: "dosya", bagli: true }
        mouseClick(findChild(e, "sekme_esitleme"))
        compare(e.sekme, "esitleme")
        waitForRendering(e)
        return { ekran: e, sahte: sahte }
    }

    function init() {
        Ayarlar.temaKipi = 0
        Ayarlar.okumaTemasi = -1
        Ayarlar.punto = 20
        Ayarlar.satir = 1.8
        Ayarlar.ikiYana = true
        Ayarlar.ciftSayfa = false
        Ayarlar.kitapYazisi = 0
        Ayarlar.boyama = true
    }
    function cleanupTestCase() { Ayarlar.temaKipi = 2 }

    function solukMu(oge) {
        return oge && oge.ileti === "Sonraki sürümde" && Math.abs(oge.opacity - 0.45) < 1e-6
    }

    // Kütüphane'nin Ayarlar düğmesi Gezgin'e "AyarlarEkrani" verir; Gezgin bu dosyayı kurabilmeli.
    function test_gezgin_ekrani_bulur() {
        const c = Gezgin.bilesen("AyarlarEkrani")
        verify(c !== null)
        verify(!Gezgin.sonEkranYok)
    }

    function test_soluk_sekmeler() {
        failOnWarning(/.*/)
        const e = kur()
        verify(solukMu(findChild(e, "sekme_sozluk")))
        verify(solukMu(findChild(e, "sekme_sesli")))
        // Sözlük alt projesinden beri boya anahtarı gerçek ayardır (soluk değil).
        verify(findChild(e, "solukBoya") === null)
        const boya = findChild(e, "solukBoyaKutusu")
        verify(boya)
        verify(!solukMu(boya))
        verify(!solukMu(boya.parent))
        compare(boya.text, "Bakılan kelimelerin altını çiz")
        verify(!solukMu(findChild(e, "sekme_gorunum")))
        verify(!solukMu(findChild(e, "sekme_esitleme")))
        // Basınca yalnız bildirim; sekme değişmez.
        for (const ad of ["sekme_sozluk", "sekme_sesli"]) {
            Bildirim.acik = false
            mouseClick(findChild(e, ad))
            verify(Bildirim.acik)
            compare(Bildirim.metin, "Sonraki sürümde")
            compare(e.sekme, "gorunum")
        }
    }

    // `Bakılan kelimelerin altını çiz` Ayarlar.boyama'yı yazar ve izler (varsayılan açık).
    function test_boyama_anahtari_ayari_yazar() {
        const e = kur()
        const k = findChild(e, "solukBoyaKutusu")
        verify(k.checked)
        compare(Ayarlar.boyama, true)
        Bildirim.acik = false
        mouseClick(k)
        compare(Ayarlar.boyama, false)
        verify(!k.checked)
        verify(!Bildirim.acik)
        mouseClick(k)
        compare(Ayarlar.boyama, true)
        verify(k.checked)
        // Başka yerden değişince kutu izler.
        Ayarlar.boyama = false
        verify(!k.checked)
        Ayarlar.boyama = true
        verify(k.checked)
    }

    function test_punto_kaydirici_ayarlari_yazar() {
        const e = kur()
        const k = findChild(e, "puntoKaydirici")
        compare(k.from, 15)
        compare(k.to, 27)
        compare(k.value, 20)
        compare(findChild(e, "yaziBoyutuDegeri").text, "20 px")
        k.forceActiveFocus()
        for (let i = 0; i < 4; ++i)
            keyClick(Qt.Key_Right)
        compare(Ayarlar.punto, 24)
        compare(findChild(e, "yaziBoyutuDegeri").text, "24 px")
        compare(findChild(e, "onizlemeParagraf1").font.pixelSize, 24)
        compare(findChild(e, "onizlemeParagraf2").font.pixelSize, 24)
        // Fareyle en sağa: 27 (sınır); başka yerden değişince (Aa paneli) kaydırıcı izler.
        mouseClick(k, k.width - 1, k.height / 2)
        compare(Ayarlar.punto, 27)
        Ayarlar.punto = 16
        compare(k.value, 16)
        compare(findChild(e, "onizlemeParagraf1").font.pixelSize, 16)
    }

    function test_satir_araligi() {
        const e = kur()
        const k = findChild(e, "satirKaydirici")
        compare(k.from, 1.2)
        compare(k.to, 2.2)
        compare(k.stepSize, 0.05)
        compare(findChild(e, "satirAraligiDegeri").text, "1,80")
        k.forceActiveFocus()
        keyClick(Qt.Key_Right)
        compare(Ayarlar.satir, 1.85)
        compare(findChild(e, "satirAraligiDegeri").text, "1,85")
        compare(findChild(e, "onizlemeParagraf1").satirAraligi, 1.85)
        mouseClick(k, 1, k.height / 2)
        compare(Ayarlar.satir, 1.2)
    }

    function test_tema_secimi() {
        const e = kur()
        compare(Tema.koyu, false)
        mouseClick(findChild(e, "tema_koyu"))
        compare(Ayarlar.temaKipi, 1)
        compare(Tema.koyu, true)
        verify(findChild(e, "tema_koyu").secili)
        verify(!findChild(e, "tema_acik").secili)
        mouseClick(findChild(e, "tema_sistem"))
        compare(Ayarlar.temaKipi, 2)
        mouseClick(findChild(e, "tema_acik"))
        compare(Ayarlar.temaKipi, 0)
        compare(Tema.koyu, false)
        // Kart okuma temasını da uygulamayı izlemeye döndürür (Aa panelinde seçilmiş Sepya kalmaz); seçili karta basmak da.
        Ayarlar.okumaTemasi = 1
        verify(findChild(e, "tema_acik").secili)
        mouseClick(findChild(e, "tema_acik"))
        compare(Ayarlar.okumaTemasi, -1)
        compare(Tema.okumaTemasi, 0)
        Ayarlar.okumaTemasi = 1
        findChild(e, "tema_koyu").forceActiveFocus()
        keyClick(Qt.Key_Space)
        compare(Ayarlar.okumaTemasi, -1)
        compare(Ayarlar.temaKipi, 1)
        compare(Tema.okumaTemasi, 2)
        mouseClick(findChild(e, "tema_acik"))
        compare(findChild(e, "tema_acikAdi").text, "Açık")
        compare(findChild(e, "tema_koyuAdi").text, "Koyu")
        compare(findChild(e, "tema_sistemAdi").text, "Sistem")
    }

    function test_kitap_yazisi_ve_onay_kutulari() {
        const e = kur()
        const secim = findChild(e, "kitapYazisiSecimi")
        compare(secim.model, ["Lora", "Literata", "Herkul Souven"])
        compare(secim.currentIndex, 1)   // init: Ayarlar.kitapYazisi 0 (Literata) → ikinci sırada
        secim.currentIndex = 2
        secim.activated(2)
        compare(Ayarlar.kitapYazisi, 1)
        compare(findChild(e, "onizlemeParagraf1").font.family, Tema.govdeAilesi)
        verify(Tema.govdeAilesi !== "Literata")
        secim.currentIndex = 0
        secim.activated(0)
        compare(Ayarlar.kitapYazisi, 2)
        compare(Tema.govdeAilesi, "Lora")
        compare(findChild(e, "onizlemeParagraf1").font.family, "Lora")

        const p = findChild(e, "onizlemeParagraf1")
        compare(p.horizontalAlignment, Text.AlignJustify)
        mouseClick(findChild(e, "ikiYanaKutusu"))
        compare(Ayarlar.ikiYana, false)
        compare(p.horizontalAlignment, Text.AlignLeft)
        mouseClick(findChild(e, "ciftSayfaKutusu"))
        compare(Ayarlar.ciftSayfa, true)
        verify(findChild(e, "ciftSayfaKutusu").checked)
    }

    // Önizleme okuyucunun kâğıdıdır: etkin okuma temasının renkleri (çerçeve açıkken de Sepya ya da Karanlık).
    function test_onizleme_kagidi() {
        const e = kur()
        const o = findChild(e, "onizleme")
        for (const [tema, yuzey] of [[0, "#FFFFFF"], [1, "#FBF5E9"], [2, "#171C28"]]) {
            Ayarlar.okumaTemasi = tema
            verify(Qt.colorEqual(o.color, yuzey), tema + " " + o.color)
            verify(Qt.colorEqual(o.border.color, Tema.okuyucu.cizgi))
            verify(Qt.colorEqual(findChild(e, "onizlemeBasligi").color, Tema.okuyucu.murekkep))
            verify(Qt.colorEqual(findChild(e, "onizlemeEtiketi").color, Tema.okuyucu.soluk))
            for (const ad of ["onizlemeParagraf1", "onizlemeParagraf2"])
                verify(Qt.colorEqual(findChild(e, ad).color, Tema.okuyucu.govde), ad)
            compare(Tema.koyu, false)
        }
    }

    // Önizlemede bakılan sözcüğün altı okuyucudaki gibi kesik çizgilidir (1 px, 3 dolu 2 boş, anlam çizgisi rengi); kutusu
    // yoktur.
    function test_onizleme_cizgisi() {
        const e = kur()
        const p = findChild(e, "onizlemeParagraf1")
        verify(p.text.indexOf("<span") < 0)
        verify(findChild(e, "onizlemeBoyasi0") === null)
        const b = findChild(e, "onizlemeCizgisi0")
        verify(b !== null && b.visible)
        compare(b.height, 1)
        compare(b.y, Math.round(b.y))
        verify(b.clip)
        const ilk = findChild(b, "kesik0"), ikinci = findChild(b, "kesik1")
        compare(ilk.width, 3)
        compare(ikinci.x - ilk.x, 5)
        verify(Qt.colorEqual(ilk.color, Tema.okuyucu.anlamCizgisi))
        const olcu = Qt.createQmlObject("import QtQuick; TextMetrics { text: \"tefekkür\" }", e)
        olcu.font = p.font
        fuzzyCompare(b.width, olcu.advanceWidth, 1)
        // 1440 px'te sözcük ikinci satırda: çizgi o satırın taban çizgisinin altında.
        verify(b.y > p.cssSatir * 1.5 && b.y < p.cssSatir * 2, "y " + b.y)
        verify(b.x >= 0 && b.x + b.width <= p.width + 1)
        Ayarlar.punto = 26   // yeniden dizilince çizgi sözcüğü izler
        tryVerify(() => Math.abs(findChild(e, "onizlemeCizgisi0").width - olcu.advanceWidth * 26 / 20) < 3)
        Ayarlar.punto = 20
        Ayarlar.boyama = false   // ayar kapalıyken önizlemede de çizilmez
        verify(findChild(e, "onizlemeCizgisi0") === null || !findChild(e, "onizlemeCizgisi0").visible)
        Ayarlar.boyama = true
    }

    // Tuval düzeni (1440 × 900): form 32,94 480 × 526; önizleme 540,94, sağda 32 boşluk; sekmeler başlıktan 24 sonra.
    function test_tuval_duzeni() {
        const e = kur()
        const form = findChild(e, "gorunumFormu")
        const f = form.mapToItem(e, 0, 0)
        compare(f.y, 94)
        compare(form.width, 480)
        compare(form.height, 526)
        const o = findChild(e, "onizleme")
        const op = o.mapToItem(e, 0, 0)
        compare(op.x, f.x + 480 + 28)
        compare(op.y, 94)
        compare(op.x + o.width, 1440 - 32)
        compare(findChild(e, "onizlemeParagraf1").height, 72)   // 2 satır × 20 px × 1.8
        compare(o.height, 329)
    }

    // Dar pencere (en az 960 × 640): önizleme formun altına iner (flex-wrap), içerik kayar; Eşitleme panelleri de.
    function test_dar_pencere() {
        const e = kur()
        e.anchors.fill = undefined
        e.width = 960
        e.height = 640
        waitForRendering(e)
        const form = findChild(e, "gorunumFormu"), o = findChild(e, "onizleme")
        verify(!e.yanYana)
        compare(o.mapToItem(e, 0, 0).x, form.mapToItem(e, 0, 0).x)
        compare(o.mapToItem(e, 0, 0).y, form.mapToItem(e, 0, 0).y + form.height + 28)
        compare(o.width, 960 - 64)
        const icerik = findChild(e, "ayarIcerigi")
        verify(icerik.contentHeight > icerik.height)
        mouseClick(findChild(e, "sekme_esitleme"))
        waitForRendering(e)
        const b = findChild(e, "baglantiPaneli"), s = findChild(e, "esitlemePaneli")
        compare(b.mapToItem(e, 0, 0).x, s.mapToItem(e, 0, 0).x)
        verify(b.mapToItem(e, 0, 0).y > s.mapToItem(e, 0, 0).y + s.height)
        const p = findChild(e, "paylasimPaneli")
        compare(p.mapToItem(e, 0, 0).x, s.mapToItem(e, 0, 0).x)
        compare(p.mapToItem(e, 0, 0).y, b.mapToItem(e, 0, 0).y + b.height + 28)
    }

    // Sorumlunla paylaşım (masaüstü Orman Task 14): "Notlarımı sorumlumla paylaş" (varsayılan açık) ve "Şu an
    // okuduğum kitabı paylaş" anahtarları Ayarlar'a yazar (canlı paylaşımı açmak metnin sürümünü yazar), her an
    // kapatılabilir; not açıklaması hâline göre. Geniş pencerede panel ilk satırın altında, solda.
    function test_ayarlar_anahtarlari() {
        failOnWarning(/.*/)
        const eskiNot = Ayarlar.notPaylasimi, eskiCanli = Ayarlar.canliPaylasimOnaySurumu
        Ayarlar.notPaylasimi = true
        Ayarlar.canliPaylasim = false
        try {
            const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
            const e = k.ekran
            const p = findChild(e, "paylasimPaneli"), s = findChild(e, "esitlemePaneli")
            const b = findChild(e, "baglantiPaneli")
            verify(p.visible)
            compare(p.mapToItem(e, 0, 0).x, s.mapToItem(e, 0, 0).x)
            compare(p.mapToItem(e, 0, 0).y, Math.max(s.mapToItem(e, 0, 0).y + s.height,
                                                     b.mapToItem(e, 0, 0).y + b.height) + 28)
            compare(p.width, s.width)
            compare(findChild(e, "paylasimBasligi").text, "Sorumlunla paylaşım")
            compare(findChild(e, "paylasimAciklamasi").text, VeriVekili.metinler.paylasimAciklama)
            const not = findChild(e, "notPaylasimiAnahtari"), canli = findChild(e, "canliPaylasimAnahtari")
            const notAciklamasi = findChild(e, "notPaylasimiAciklamasi")
            compare(findChild(e, "notPaylasimiAdi").text, "Notlarımı sorumlumla paylaş")
            compare(findChild(e, "canliPaylasimAdi").text, "Şu an okuduğum kitabı paylaş")
            compare(findChild(e, "canliPaylasimAciklamasi").text, VeriVekili.metinler.canliMetni)
            compare(not.Accessible.name, "Notlarımı sorumlumla paylaş")
            compare(canli.Accessible.name, "Şu an okuduğum kitabı paylaş")
            verify(not.acik)
            verify(!canli.acik)
            compare(notAciklamasi.text, VeriVekili.metinler.notAcik)

            mouseClick(not)
            verify(!Ayarlar.notPaylasimi)
            verify(!not.acik)
            compare(notAciklamasi.text, VeriVekili.metinler.notKapali)
            mouseClick(not)
            verify(Ayarlar.notPaylasimi)
            compare(notAciklamasi.text, VeriVekili.metinler.notAcik)

            mouseClick(canli)
            verify(Ayarlar.canliPaylasim)
            compare(Ayarlar.canliPaylasimOnaySurumu, 1)
            verify(canli.acik)
            mouseClick(canli)
            verify(!Ayarlar.canliPaylasim)
            compare(Ayarlar.canliPaylasimOnaySurumu, 0)
            canli.forceActiveFocus()
            keyClick(Qt.Key_Space)
            verify(Ayarlar.canliPaylasim)
            // Paneller üst üste binmez; içerik paylaşım panelini de kaydırarak gösterir.
            const icerik = findChild(e, "ayarIcerigi")
            verify(icerik.contentHeight >= p.mapToItem(icerik.contentItem, 0, 0).y + p.height + 28)
        } finally {
            Ayarlar.notPaylasimi = eskiNot
            Ayarlar.canliPaylasimOnaySurumu = eskiCanli
        }
    }

    SignalSpy {
        id: silmeIzi
        target: KayitPaylasimi
        signalName: "silmeIstendi"
    }

    // Okuma süreleri ve hata özetleri (kayıt tasarımı §5): yalnız sunucu alıyorsa görünür, kapalı başlar, hesabındır;
    // buradaki seçim izin penceresinin yanıtıdır.
    function test_kayit_anahtarlari() {
        failOnWarning(/.*/)
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const e = k.ekran, m = KayitPaylasimi.metinler
        const sure = findChild(e, "surePaylasimiAnahtari"), hata = findChild(e, "hataPaylasimiAnahtari")
        verify(!sure.visible && !hata.visible)   // eski sunucu
        try {
            KayitPaylasimi.durumAyarla("KK-0007", ["sure1", "hata1"], true)
            verify(sure.visible && hata.visible && !sure.acik && !hata.acik)
            compare(KayitPaylasimi.soran, "KK-0007")
            compare(findChild(e, "surePaylasimiAdi").text, m.sure)
            compare(findChild(e, "surePaylasimiAciklamasi").text, m.sureMetni)
            compare(findChild(e, "hataPaylasimiAdi").text, m.hata)
            compare(findChild(e, "hataPaylasimiAciklamasi").text, m.hataMetni)
            const sureSil = findChild(e, "surePaylasimiSil"), hataSil = findChild(e, "hataPaylasimiSil")
            verify(sureSil.visible && hataSil.visible)
            compare(sureSil.text, "Sunucudaki kayıtlarımı sil")
            const icerik = findChild(e, "ayarIcerigi")
            const sonaKaydir = () => {   // satırlar görününce ve açıklama uzayınca yerleşim bir sonraki karede değişir
                waitForRendering(e)
                icerik.contentY = Math.max(0, icerik.contentHeight - icerik.height)
                waitForRendering(e)
                const y = hata.mapToItem(icerik, 0, 0).y
                verify(y > 0 && y + hata.height < icerik.height, "anahtar görünmüyor: " + y)
            }
            sonaKaydir()
            mouseClick(sure)
            verify(KayitPaylasimi.sureAcik && sure.acik && !hata.acik)
            compare(KayitPaylasimi.soran, "")
            compare(findChild(e, "surePaylasimiAciklamasi").text, m.sureMetni + " " + m.kapatinca)
            verify(!sureSil.visible && hataSil.visible)   // açık anahtarı kapatmak zaten siler
            sonaKaydir()
            mouseClick(hata)
            verify(KayitPaylasimi.hataAcik)
            KayitPaylasimi.durumAyarla("KK-0008", ["sure1", "hata1"], true)
            verify(!sure.acik && !hata.acik)
            KayitPaylasimi.durumAyarla("KK-0007", ["sure1", "hata1"], true)
            verify(sure.acik && hata.acik)
            mouseClick(sure)
            verify(!KayitPaylasimi.sureAcik && !sure.acik)
            verify(sureSil.visible && !hataSil.visible)
            // Önce sorar; vazgeçmek bir şey yapmaz.
            silmeIzi.clear()
            Bildirim.acik = false
            const soru = findChild(e, "kayitSilPenceresi")
            const bas = () => {
                sonaKaydir()
                mouseClick(sureSil)
                tryVerify(() => soru.opened)
            }
            bas()
            compare(findChild(soru.contentItem, "kayitSilMetni").text, "Bütün cihazlarından gönderilen süreler silinsin mi?")
            mouseClick(findChild(soru.contentItem, "kayitSilVazgecDugmesi"))
            tryVerify(() => !soru.visible)
            compare(silmeIzi.count, 0)
            bas()
            mouseClick(findChild(soru.contentItem, "kayitSilOnayDugmesi"))
            tryVerify(() => !soru.visible)
            compare(silmeIzi.count, 1)
            verify(Bildirim.acik)
            compare(Bildirim.metin, m.silinecek)
            verify(!sure.acik)
            bas()   // soru açıkken hesap değişirse yeni hesaba geçmez
            KayitPaylasimi.durumAyarla("KK-0008", ["sure1", "hata1"], true)
            tryVerify(() => !soru.visible)
            compare(silmeIzi.count, 1)
            KayitPaylasimi.durumAyarla("KK-0007", [], true)   // eski sunucu
            verify(!sureSil.visible && !hataSil.visible)
        } finally {
            KayitPaylasimi.surePaylas(false)
            KayitPaylasimi.hataPaylas(false)
            KayitPaylasimi.durumAyarla("", [], false)
        }
    }

    // Ayar dosyası yazılamıyor (disk dolu gibi): anahtarın altında tek satır; açma geçerli olmaz.
    function test_kayit_secimi_kaydedilemedi() {
        failOnWarning(/.*/)
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const bul = ad => findChild(k.ekran, ad)
        try {
            KayitPaylasimi.durumAyarla("KK-0009", ["sure1", "hata1"], true)
            KayitPaylasimi.surePaylas(true)
            verify(!bul("surePaylasimiUyarisi").visible)
            if (!AyarDosyasi.yazilabilir(false))
                skip("bu kullanıcı salt okunur dosyaya da yazıyor")
            KayitPaylasimi.surePaylas(false)
            verify(!bul("surePaylasimiAnahtari").acik && bul("surePaylasimiUyarisi").visible)
            compare(bul("surePaylasimiUyarisi").text, "Seçimin kaydedilemedi; diskte yer açıp yeniden dene.")
            verify(!bul("hataPaylasimiUyarisi").visible)
            KayitPaylasimi.hataPaylas(true)
            verify(!bul("hataPaylasimiAnahtari").acik && bul("hataPaylasimiUyarisi").visible)
            verify(AyarDosyasi.yazilabilir(true))
            KayitPaylasimi.hataPaylas(true)
            verify(bul("hataPaylasimiAnahtari").acik)
            verify(!bul("surePaylasimiUyarisi").visible && !bul("hataPaylasimiUyarisi").visible)
        } finally {
            AyarDosyasi.yazilabilir(true)
            KayitPaylasimi.surePaylas(false)
            KayitPaylasimi.hataPaylas(false)
            KayitPaylasimi.durumAyarla("", [], false)
        }
    }

    function test_esitleme_bilgileri() {
        failOnWarning(/.*/)
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        verify(!findChild(k.ekran, "gorunumBolumu").visible)
        compare(findChild(k.ekran, "hesapSatiri").text, "KK-0007 · MacBook Air")
        compare(findChild(k.ekran, "parmakIziSatiri").text, "Anahtar parmak izi: 698B EA63 DC44 A344")
        compare(findChild(k.ekran, "sirSatiri").text, VeriVekili.metinler.sirDosya)
        compare(findChild(k.ekran, "esitlemeDurumSatiri").text, "Henüz eşitlenmedi")
        verify(findChild(k.ekran, "esitlemeAnahtari").acik)
        k.ekran.esitleme.hesap = { satir: "KK-0007 · MacBook Air", parmakIzi: "698B", sirDeposu: "anahtarZinciri" }
        compare(findChild(k.ekran, "sirSatiri").text, "Bağlantı bilgisi işletim sisteminin anahtar zincirinde.")
        k.ekran.esitleme.durum = { acik: false, son: null }
        compare(findChild(k.ekran, "esitlemeDurumSatiri").text,
                "Kapalı. Açarsan okuma verilerin cihazlarının arasında eşitlenir.")
        verify(!findChild(k.ekran, "simdiEsitleDugmesi").visible)
    }

    // Takip'in imzalı profili ad verince hesap satırı o adı gösterir; hesap kimliği (Android "Kimlik: …") ayrı satırda
    // kalır. Ad henüz kimlikse (onaydan önce) aynı kimlik iki kez yazılmaz.
    function test_esitleme_kimlik_satiri() {
        failOnWarning(/.*/)
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 },
                              { satir: "KK-0007 · MacBook Air", kullanici: "KK-0007", ad: "KK-0007",
                                parmakIzi: "698B EA63 DC44 A344", sirDeposu: "anahtarZinciri", bagli: true })
        const kimlik = findChild(k.ekran, "kimlikSatiri")
        verify(kimlik)
        verify(!kimlik.visible)
        k.ekran.esitleme.hesap = { satir: "Ayşe Okur · MacBook Air", kullanici: "KK-0007", ad: "Ayşe Okur",
                                   parmakIzi: "698B EA63 DC44 A344", sirDeposu: "anahtarZinciri", bagli: true }
        compare(findChild(k.ekran, "hesapSatiri").text, "Ayşe Okur · MacBook Air")
        verify(kimlik.visible)
        compare(kimlik.text, "Kimlik: KK-0007")
    }

    function test_simdi_esitle() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const d = findChild(k.ekran, "simdiEsitleDugmesi")
        compare(d.text, "Şimdi eşitle")
        mouseClick(d)
        compare(k.sahte.cagrilar, ["esitle:elle"])
        compare(d.text, "Eşitleniyor…")
        mouseClick(d)   // çalışırken ikinci döngü istenmez
        compare(k.sahte.cagrilar.length, 1)
        k.ekran.esitleme.durum = { acik: true, son: null, calisiyor: true }
        k.ekran.esitleme.durum = { acik: true, son: Date.now(), calisiyor: false }
        compare(d.text, "Şimdi eşitle")
        verify(!d.kapali)
    }

    // Açmak: onay penceresi; "Şimdi değil" hiçbir şey yapmaz, "Kabul et" onay + döngü.
    function test_esitlemeyi_acmak_onay_sorar() {
        const k = esitlemeKur({ acik: false, son: null, calisiyor: false, bekleyen: 0 })
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        const p = findChild(k.ekran, "onayPenceresi")
        tryVerify(() => p.opened)
        compare(p.baslik, "Cihazlar arasında eşitleme")
        compare(findChild(p.contentItem, "onayMetni").text,
                "Okuma verilerin (notlar, vurgular, kelimeler, okuduğun bölümler, kaldığın yerler, ayarlar) "
                + "cihazların arasında eşitlenmek için sunucuda saklanacak.")
        verify(!findChild(k.ekran, "esitlemeAnahtari").acik)   // onaysız açılmaz
        mouseClick(findChild(p.contentItem, "onayRedDugmesi"))
        tryVerify(() => !p.visible)
        compare(k.sahte.cagrilar, [])
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        tryVerify(() => p.opened)
        mouseClick(findChild(p.contentItem, "onayKabulDugmesi"))
        tryVerify(() => !p.visible)
        compare(k.sahte.cagrilar, ["esitlemeyiAc"])
    }

    // Kapatmak: iki seçenek; varsayılan her cihazda (onayiGeriAl, sonucu beklenir), ya da yalnız burada (onayiReddet).
    // Ruling 12b: varsayılan yalnız bu bilgisayar (sunucuya dokunmaz); onay düğmesinin adı seçimi söyler; her cihazda
    // kapatmak açık bir seçim ve kırmızı "Her cihazda kapat" ister.
    function test_kapatma_varsayilani_yalniz_burada() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        const p = findChild(k.ekran, "kapatPenceresi")
        tryVerify(() => p.opened)
        compare(p.baslik, "Eşitleme kapatılsın mı?")
        const her = findChild(p.contentItem, "secenek_herCihazda")
        const yalniz = findChild(p.contentItem, "secenek_yalnizBurada")
        verify(yalniz.secili)
        verify(!her.secili)
        verify(yalniz.mapToItem(p.contentItem, 0, 0).y < her.mapToItem(p.contentItem, 0, 0).y)   // önce güvenli olan
        const dugme = findChild(p.contentItem, "kapatDugmesi")
        compare(dugme.text, "Yalnız burada kapat")
        verify(Qt.colorEqual(dugme.renk, Tema.vurgu))
        compare(yalniz.aciklama, "Sunucudaki kayıtların ve öbür cihazlarının eşitlemesi olduğu gibi kalır; yalnız bu "
                + "bilgisayar eşitlemeyi bırakır. Bu cihazdaki verilerin yerinde kalır.")
        verify(!findChild(p.contentItem, "onceEsitleDugmesi").visible)   // bekleyen yok
        mouseClick(dugme)
        tryVerify(() => !p.visible)
        compare(k.sahte.cagrilar, ["onayiReddet"])   // onayiGeriAl hiç çağrılmadı
    }

    function test_kapatma_dugmesi_secimi_soyler() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        const p = findChild(k.ekran, "kapatPenceresi")
        tryVerify(() => p.opened)
        const her = findChild(p.contentItem, "secenek_herCihazda")
        const yalniz = findChild(p.contentItem, "secenek_yalnizBurada")
        const dugme = findChild(p.contentItem, "kapatDugmesi")
        compare(her.aciklama, "Sunucudaki eşitleme kayıtların ve eklediğin kitapların sunucudaki kopyası silinir; bütün "
                + "cihazlarında eşitleme kapanır. Bu cihazdaki verilerin ve bu cihaza inmiş kitapların yerinde kalır. Öbür cihazların da kendi verilerini korur.")
        mouseClick(her)
        verify(her.secili)
        compare(dugme.text, "Her cihazda kapat")
        verify(Qt.colorEqual(dugme.renk, Tema.hata))
        mouseClick(yalniz)
        compare(dugme.text, "Yalnız burada kapat")
        verify(Qt.colorEqual(dugme.renk, Tema.vurgu))
        compare(findChild(p.contentItem, "kapatVazgecDugmesi").text, "Vazgeç")
        compare(k.sahte.cagrilar, [])
    }

    // Ok tuşları seçimi iki seçenek arasında taşır (odaktakini yeniden seçmez); odak seçileni izler.
    function test_kapatma_ok_tuslari() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        const p = findChild(k.ekran, "kapatPenceresi")
        tryVerify(() => p.opened)
        const her = findChild(p.contentItem, "secenek_herCihazda")
        const yalniz = findChild(p.contentItem, "secenek_yalnizBurada")
        yalniz.forceActiveFocus()
        keyClick(Qt.Key_Down)
        verify(her.secili)
        verify(her.activeFocus)
        keyClick(Qt.Key_Down)   // sonda kalır
        verify(her.secili)
        keyClick(Qt.Key_Up)
        verify(yalniz.secili)
        verify(yalniz.activeFocus)
        keyClick(Qt.Key_Up)
        verify(yalniz.secili)
    }

    // Her cihazda: sunucuya ulaşılamazsa pencere kalır, hata görünür; her açılış varsayılana döner.
    function test_her_cihazda_kapatma_sonucu() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        const p = findChild(k.ekran, "kapatPenceresi")
        tryVerify(() => p.opened)
        mouseClick(findChild(p.contentItem, "secenek_herCihazda"))
        mouseClick(findChild(p.contentItem, "kapatDugmesi"))
        compare(k.sahte.cagrilar, ["onayiGeriAl"])
        verify(p.mesgul)
        verify(findChild(p.contentItem, "kapatDugmesi").kapali)
        k.sahte.onayGeriAlindi(false)
        verify(p.visible)
        compare(findChild(p.contentItem, "kapatHatasi").text,
                "Eşitleme kapatılamadı; sunucuya ulaşılamadı. Biraz sonra yeniden dene.")
        mouseClick(findChild(p.contentItem, "kapatDugmesi"))
        k.sahte.onayGeriAlindi(true)
        tryVerify(() => !p.visible)
        compare(k.sahte.cagrilar, ["onayiGeriAl", "onayiGeriAl"])
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        tryVerify(() => p.opened)
        verify(findChild(p.contentItem, "secenek_yalnizBurada").secili)
        compare(findChild(p.contentItem, "kapatHatasi").visible, false)
    }

    // Bekleyen varken yalnız burada kapatmak: sayı açıklamada; önce eşitlemek istenebilir.
    function test_yalniz_burada_bekleyen_sayisi() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 4 })
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        const p = findChild(k.ekran, "kapatPenceresi")
        tryVerify(() => p.opened)
        compare(findChild(p.contentItem, "secenek_yalnizBurada").aciklama,
                "Sunucudaki kayıtların ve öbür cihazlarının eşitlemesi olduğu gibi kalır; yalnız bu bilgisayar "
                + "eşitlemeyi bırakır. Bu cihazdaki verilerin yerinde kalır. Bu bilgisayarda henüz gönderilmemiş 4 "
                + "değişiklik var; kapatırsan burada bekler, eşitlemeyi yeniden açınca gönderilir.")
        const once = findChild(p.contentItem, "onceEsitleDugmesi")
        verify(once.visible)
        compare(once.text, "Önce eşitle")
        mouseClick(once)
        compare(k.sahte.cagrilar, ["esitle:elle"])
        verify(p.visible)
        compare(once.text, "Eşitleniyor…")
        k.ekran.esitleme.durum = { acik: true, son: null, calisiyor: true, bekleyen: 4 }
        k.ekran.esitleme.durum = { acik: true, son: Date.now(), calisiyor: false, bekleyen: 0 }
        verify(!once.visible)
        compare(findChild(p.contentItem, "secenek_yalnizBurada").aciklama,
                "Sunucudaki kayıtların ve öbür cihazlarının eşitlemesi olduğu gibi kalır; yalnız bu bilgisayar "
                + "eşitlemeyi bırakır. Bu cihazdaki verilerin yerinde kalır.")
        mouseClick(findChild(p.contentItem, "secenek_herCihazda"))
        verify(!once.visible)
    }

    // İnceleme 3: pencere açıkken iki panel aynı boyda kalır (Eşitleme paneli küçülmez).
    function test_pencere_acikken_paneller_ayni_boyda() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const s = findChild(k.ekran, "esitlemePaneli"), b = findChild(k.ekran, "baglantiPaneli")
        compare(s.height, b.height)
        for (const ad of ["kapatPenceresi", "cikisPenceresi"]) {
            const p = findChild(k.ekran, ad)
            if (ad === "kapatPenceresi")
                mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
            else
                mouseClick(findChild(k.ekran, "cikisDugmesi"))
            tryVerify(() => p.opened)
            waitForRendering(k.ekran)
            compare(s.height, b.height)
            p.close()
            tryVerify(() => !p.visible)
        }
        k.ekran.esitleme.durum = { acik: false, son: null }
        mouseClick(findChild(k.ekran, "esitlemeAnahtari"))
        const o = findChild(k.ekran, "onayPenceresi")
        tryVerify(() => o.opened)
        waitForRendering(k.ekran)
        compare(s.height, b.height)
    }

    function test_cikis() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 3 })
        mouseClick(findChild(k.ekran, "cikisDugmesi"))
        const p = findChild(k.ekran, "cikisPenceresi")
        tryVerify(() => p.opened)
        compare(p.baslik, "Çıkış yapılsın mı?")
        compare(findChild(p.contentItem, "cikisMetni").text,
                "Bu cihazdaki kitapların ve okuma verilerin yerinde kalır; yeniden bağlanmak için Orman Takip'ten "
                + "yeni kod gerekir. Gönderilmemiş 3 değişiklik var; aynı hesaba yeniden bağlanıp eşitlemeyi açınca "
                + "gönderilir, ama bağlı değilken sildiklerin geri gelebilir.")
        mouseClick(findChild(p.contentItem, "cikisVazgecDugmesi"))
        tryVerify(() => !p.visible)
        compare(k.sahte.cagrilar, [])
        mouseClick(findChild(k.ekran, "cikisDugmesi"))
        tryVerify(() => p.opened)
        mouseClick(findChild(p.contentItem, "cikisOnayDugmesi"))
        compare(k.sahte.cagrilar, ["cikisYap"])
    }

    // ---- Bağlantı dosyası satırı (masaüstü 6) ----

    // Eşitleme panelinin en üstünde: durum "Yüklü değil" (birincil İçe aktar…) ya da "Yüklü · <sunucu>" (ikincil);
    // düğme `Bağlantı dosyası (*.json)` süzgeçli dosya penceresini açar.
    function test_baglanti_dosyasi_satiri() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const b = k.ekran.esitleme
        b.baglantiOrtamdan = false   // sınama ortamında KELAM_SUNUCU kurulu
        b.baglantiSunucusu = ""
        const durum = findChild(b, "baglantiDosyasiDurumu")
        const dugme = findChild(b, "iceAktarDugmesi")
        verify(durum.visible && dugme.visible)
        compare(durum.text, "Yüklü değil")
        compare(dugme.text, "İçe aktar…")
        verify(dugme.birincil)
        b.baglantiSunucusu = "100.64.0.1"
        compare(durum.text, "Yüklü · 100.64.0.1")
        verify(!dugme.birincil)
        // Ortam değişkeni dosyanın önüne geçiyorsa durum dosyanınkini değil kullanılan sunucuyu gösterir.
        b.baglantiOrtamdan = true
        b.baglantiSunucusu = "127.0.0.1"
        compare(durum.text, "Kullanılan · 127.0.0.1 (ortam değişkeni)")
        verify(!dugme.birincil)
        b.baglantiOrtamdan = false
        // Kartın düğmesindeki dosya simgesi.
        compare(dugme.simge, "dosya")
        // Satır, eşitleme anahtarının üstünde.
        const anahtar = findChild(b, "esitlemeAnahtari")
        verify(dugme.mapToItem(b, 0, 0).y + dugme.height < anahtar.mapToItem(b, 0, 0).y)

        const p = b.baglantiPenceresi
        mouseClick(dugme)
        tryVerify(() => p.visible)
        compare(p.fileMode, 0)   // FileDialog.OpenFile
        compare(p.nameFilters, ["Bağlantı dosyası (*.json)"])
        compare(p.title, "Bağlantı dosyasını içe aktar")
        p.close()
        tryVerify(() => !p.visible)
        sinama.Window.window.requestActivate()   // offscreen: pencere kapanınca ana pencere etkinleşmez
        compare(k.sahte.cagrilar, [])
    }

    // İçe aktarma hatası satırın altında Tema.hata ile; başarı onu siler. Sunucu değiştiyse içe aktarma anında
    // bildirim; kalıcı ipucu baglantiSunucusuFarkli'dan (test_sunucu_farkli_ipucu).
    function test_baglanti_dosyasi_hatasi_ve_sunucu_uyarisi() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const b = k.ekran.esitleme
        const hata = findChild(b, "baglantiHatasi")
        verify(!hata.visible)

        k.sahte.iceAktarDonusu = "Bağlantı dosyası okunamadı: geçerli bir JSON dosyası değil."
        b.baglantiPenceresi.iceAktar("file:///tmp/okur-baglanti.json")
        compare(k.sahte.cagrilar, ["baglantiIceAktar:file:///tmp/okur-baglanti.json"])
        verify(hata.visible)
        compare(hata.text, "Bağlantı dosyası okunamadı: geçerli bir JSON dosyası değil.")
        verify(Qt.colorEqual(hata.color, Tema.hata))
        compare(hata.Accessible.role, Accessible.AlertMessage)

        k.sahte.iceAktarDonusu = ""
        b.baglantiPenceresi.iceAktar("file:///tmp/okur-baglanti.json")
        verify(!hata.visible)
        compare(Bildirim.metin, "Bağlantı dosyası içe aktarıldı")

        k.sahte.sunucuDegissin = true
        b.baglantiPenceresi.iceAktar("file:///tmp/yeni-sunucu.json")
        verify(!hata.visible)
        compare(Bildirim.metin, "Sunucu değişti; hesabını yeniden bağlaman gerekecek")
        Bildirim.acik = false
    }

    // Hesabın sunucusu etkin kayıt sunucusundan farklıyken (VeriVekili.baglantiSunucusuFarkli; kalıcı, yeniden
    // açılışta da) satırın altında sakin bir ipucu: çıkış yapıp yeniden bağlan.
    function test_sunucu_farkli_ipucu() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const b = k.ekran.esitleme
        const satir = findChild(b, "sunucuFarkliSatiri")
        b.sunucuFarkli = false
        verify(!satir.visible)
        b.sunucuFarkli = true
        verify(satir.visible)
        compare(satir.text, "Hesabın başka bir sunucuya bağlı; yeni sunucuyu kullanmak için çıkış yapıp yeniden bağlan.")
        verify(Qt.colorEqual(satir.color, Tema.soluk) === false)   // ipucu, soluk durum metninden ayrışır
        verify(Qt.colorEqual(satir.color, Tema.hata) === false)    // ama hata değildir
        const anahtar = findChild(b, "esitlemeAnahtari")
        verify(satir.mapToItem(b, 0, 0).y + satir.height <= anahtar.mapToItem(b, 0, 0).y)
    }

    // Bağlantı dosyası yokken (eski hesap) eşitleme "açık ve yolunda" görünmez: durum satırı dosyanın eksik olduğunu
    // söyler, Şimdi eşitle gizli; kapalıyken anahtar açılamaz (onay sunucuya gider), açıkken kapatılabilir.
    function test_baglanti_dosyasi_yokken_esitleme_bekler() {
        const k = esitlemeKur({ acik: true, son: null, calisiyor: false, bekleyen: 0 })
        const b = k.ekran.esitleme
        const satir = findChild(b, "esitlemeDurumSatiri")
        const simdi = findChild(b, "simdiEsitleDugmesi")
        const anahtar = findChild(b, "esitlemeAnahtari")
        verify(simdi.visible)
        b.baglantiVar = false
        compare(satir.text, "Bağlantı dosyası yüklü değil; eşitleme, dosyayı içe aktarınca sürer.")
        verify(!simdi.visible)
        verify(anahtar.enabled)
        b.durum = { acik: false, son: null, calisiyor: false, bekleyen: 0 }
        compare(satir.text, "Bağlantı dosyası yüklü değil; eşitlemeyi açmak için önce onu içe aktar.")
        verify(!anahtar.enabled)
        // Popup.open() visible'ı eşzamanlı kurar: tıklamadan hemen sonra bakmak yeter (aşağıda olumlusu).
        const onay = findChild(k.ekran, "onayPenceresi")
        mouseClick(anahtar)
        verify(!onay.visible)
        b.baglantiVar = true
        compare(satir.text, VeriVekili.esitlemeSatiri(b.durum))
        verify(anahtar.enabled)
        mouseClick(anahtar)
        verify(onay.visible)
        onay.close()
        tryVerify(() => !onay.visible)
    }
}
