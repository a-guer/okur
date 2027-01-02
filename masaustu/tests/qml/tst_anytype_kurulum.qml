import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Anytype kurulum kapısı, kurulum ekranı ve Ayarlar › Anytype (Aşama 1 Task 2). Gerçek Main.qml; AnytypeVekili
// motorsuz, durumunu AnytypeSinama sürer. Kapı açıktır (KELAM_ANYTYPE_KAPI ortamda yok).
TestCase {
    id: sinama
    name: "AnytypeKurulum"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property int kurulmamis: 0
    readonly property int baslatiliyor: 1
    readonly property int hazir: 2
    readonly property int esitleniyor: 3
    readonly property int hata: 4
    readonly property string ifade: "elma armut kiraz dut erik fındık gül hayat iz kalem lale mavi"

    function init() {
        wait(60)   // önceki sınamanın (silinmeyi bekleyen) penceresi durum değişikliklerine karışmasın
        AnytypeSinama.sifirla()
    }

    function pencereAc(ozellikler) {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null, ozellikler || {})
        verify(pencere)
        return pencere
    }

    function bul(kok, ad) { return findChild(kok, ad) }

    // Yerleşim (Layout, panel boyu animasyonu) otursun, sonra tıkla.
    function tikla(oge) {
        verify(oge, "öge yok")
        tryVerify(() => oge.visible && oge.width > 0 && oge.height > 0)
        let ata = oge
        while (ata && ata.objectName !== "anytypePaneli")
            ata = ata.parent
        if (ata)   // kurulum panelinin boy animasyonu bitsin (taşan düğme kırpılır, tıklanamaz)
            tryVerify(() => ata.gosterilen === ata.hedefYukseklik)
        wait(60)
        mouseClick(oge)
    }

    function kurulumuBekle(pencere) {
        tryVerify(() => bul(pencere.contentItem, "anytypeKurulum") !== null, 5000)
        return bul(pencere.contentItem, "anytypeKurulum")
    }

    function test_kapi_kurulmamisken_kurulum_ekrani() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            compare(bul(e, "kurulumBasligi").text, "Anytype hesabın")
            compare(bul(e, "kurulumAciklamasi").text, "Okur notlarını ve okuduklarını kendi Anytype hesabında tutar.")
            compare(bul(e, "hesabimlaGirDugmesi").text, "Hesabımla gir")
            compare(bul(e, "yeniHesapDugmesi").text, "Yeni Anytype hesabı oluştur")
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
            verify(bul(p.contentItem, "arapcaYaziTipiAnahtari") === null)   // yazı tipi seçeneği yalnız Ayarlar'da
        } finally { p.destroy() }
    }

    // P46: anahtar zinciri olmayan bilgisayarda ifade kaydedilmez. Hesap kuruluyken açılışta "12 kelimeni yeniden gir";
    // yeni hesabın kelimelerinin altında uyarı; Ayarlar "Anahtar zinciri yok; ifade kaydedilmiyor" der.
    function test_anahtar_zinciri_yokken_ifade_yeniden_istenir() {
        failOnWarning(/.*/)
        AnytypeSinama.ifadeSaklamasiAyarla(false, true)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            compare(bul(e, "kurulumBasligi").text, "12 kelimeni yeniden gir")
            compare(bul(e, "kurulumAciklamasi").text, "Anahtar zinciri bu bilgisayarda yok; 12 kelimen kaydedilmedi. "
                    + "Notlarının Anytype'a gitmesi için hesabına yeniden gir.")
            // Yeni hesap: kelimelerin uyarısı kaydedilmeyeceğini söyler.
            AnytypeSinama.ifadeSaklamasiAyarla(false, false)
            AnytypeSinama.ifadeGonder(ifade)
            tryVerify(() => bul(e, "uyariMetni") !== null)
            compare(bul(e, "uyariMetni").metin, "Bu 12 kelimeyi kaybedersen hesabın kurtarılamaz. Bir kâğıda yaz ve sakla. "
                    + "Anahtar zinciri bu bilgisayarda yok; kelimeler kaydedilmeyecek, Okur'u her açtığında yeniden gireceksin.")
            tikla(bul(e, "ifadeOnayKutusu"))
            AnytypeSinama.durumAyarla(hazir, true, true)
            tikla(bul(e, "devamDugmesi"))
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            const satir = bul(bul(p.contentItem, "anytypeBolumu"), "anytypeIfadeKaydedilmiyor")
            verify(satir.visible)
            compare(satir.text, "Anahtar zinciri yok; ifade kaydedilmiyor. Okur'u her açtığında 12 kelimeni yeniden gireceksin.")
            AnytypeSinama.ifadeSaklamasiAyarla(true, false)
            tryCompare(satir, "visible", false)
        } finally { p.destroy() }
    }

    function test_kurulum_belli_olmadan_ekran_gosterilmez() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, false)
        const p = pencereAc()
        try {
            wait(300)
            verify(bul(p.contentItem, "anytypeKurulum") === null)
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
            AnytypeSinama.durumAyarla(kurulmamis, false, true)
            kurulumuBekle(p)
        } finally { p.destroy() }
    }

    function test_kurulu_ise_dogrudan_kutuphane() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true)
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            verify(bul(p.contentItem, "anytypeKurulum") === null)
        } finally { p.destroy() }
    }

    function test_yeni_hesap_onay_kutusu_olmadan_devam_kapali() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "yeniHesapDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["hesapOlustur"])
            AnytypeSinama.durumAyarla(baslatiliyor, true, true)
            AnytypeSinama.ifadeGonder(ifade)
            const kelimeler = ifade.split(" ")
            for (let i = 0; i < 12; ++i)
                tryCompare(bul(e, "ifadeKelimesi_" + i), "text", kelimeler[i])
            compare(bul(e, "uyariMetni").text,
                    "Bu 12 kelimeyi kaybedersen hesabın kurtarılamaz. Bir kâğıda yaz ve sakla.")
            const onay = bul(e, "ifadeOnayKutusu")
            compare(onay.text, "Bunları güvenli bir yere yazdım")
            compare(onay.checked, false)
            compare(bul(e, "devamDugmesi").enabled, false)
            // Onay kutusu işaretsizken "Anytype hazırlanıyor…" denmez (Devam'ı bekleten Anytype değil, onay).
            compare(bul(e, "hazirlikSatiri").text, "Hesabın hazırlanıyor; bu sırada kelimeleri yaz.")
            // kopyalama yolu yok
            verify(bul(e, "kopyalaDugmesi") === null)
            tikla(onay)
            compare(onay.checked, true)
            compare(bul(e, "devamDugmesi").enabled, true)
            // Anytype henüz hazır değilken Devam bekler (şimdi "Anytype hazırlanıyor…"); hazır olunca kütüphane açılır.
            tikla(bul(e, "devamDugmesi"))
            compare(bul(e, "hazirlikSatiri").text, "Anytype hazırlanıyor…")
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
            AnytypeSinama.durumAyarla(hazir, true, true)
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            verify(bul(p.contentItem, "anytypeKurulum") === null)
        } finally { p.destroy() }
    }

    function test_yeni_hesap_hazirken_devam_hemen_kutuphaneye_gider() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "yeniHesapDugmesi"))
            AnytypeSinama.durumAyarla(hazir, true, true)
            AnytypeSinama.ifadeGonder(ifade)
            tryCompare(bul(e, "ifadeKelimesi_0"), "text", "elma")
            // İfade ekrandayken kurulu olsa bile ekran kalır.
            wait(300)
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
            tikla(bul(e, "ifadeOnayKutusu"))
            tikla(bul(e, "devamDugmesi"))
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
        } finally { p.destroy() }
    }

    function test_ifade_yapistirilinca_on_iki_kutuya_bolunur() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "hesabimlaGirDugmesi"))
            const ilk = bul(e, "kelimeKutusu_0")
            tryVerify(() => ilk !== null && ilk.visible)
            compare(bul(e, "girDugmesi").text, "Gir")
            compare(bul(e, "girDugmesi").enabled, false)
            // Yapıştırma: bütün ifade tek kutuya (satır sonları ve çift boşluklarla).
            ilk.text = "  elma armut  kiraz\ndut erik fındık gül hayat iz kalem lale mavi \n"
            const kelimeler = ifade.split(" ")
            for (let i = 0; i < 12; ++i)
                tryCompare(bul(e, "kelimeKutusu_" + i), "text", kelimeler[i])
            compare(bul(e, "girDugmesi").enabled, true)
            tikla(bul(e, "girDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["girisYap:" + ifade])
        } finally { p.destroy() }
    }

    function test_ifade_ortadan_yapistirilinca_o_kutudan_baslar() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "hesabimlaGirDugmesi"))
            tryVerify(() => bul(e, "kelimeKutusu_5") !== null)
            bul(e, "kelimeKutusu_5").text = "bir iki üç dört"
            tryCompare(bul(e, "kelimeKutusu_8"), "text", "dört")
            compare(bul(e, "kelimeKutusu_4").text, "")
            compare(bul(e, "girDugmesi").enabled, false)
        } finally { p.destroy() }
    }

    function test_giris_hatasi_gosterilir_ve_kutular_korunur() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "hesabimlaGirDugmesi"))
            tryVerify(() => bul(e, "kelimeKutusu_0") !== null)
            bul(e, "kelimeKutusu_0").text = ifade
            tryCompare(bul(e, "girDugmesi"), "enabled", true)
            tikla(bul(e, "girDugmesi"))
            AnytypeSinama.durumAyarla(baslatiliyor, false, true)
            tryCompare(bul(e, "hazirlaniyorMetni"), "text", "Anytype hazırlanıyor…")
            AnytypeSinama.hataGonder("Bu kelimelerle hesap bulunamadı.")
            AnytypeSinama.durumAyarla(kurulmamis, false, true)
            tryCompare(bul(e, "hataMetni"), "text", "Bu kelimelerle hesap bulunamadı.")
            verify(!bul(e, "hazirlaniyorMetni").visible)
            compare(bul(e, "kelimeKutusu_11").text, "mavi")
        } finally { p.destroy() }
    }

    function test_hesap_olustuktan_sonra_kurulum_hatasi_yeniden_dene_ve_cikis() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "yeniHesapDugmesi"))
            AnytypeSinama.durumAyarla(hata, true, true)
            AnytypeSinama.ifadeGonder(ifade)
            AnytypeSinama.hataGonder("Anytype hazırlanamadı.")
            tryCompare(bul(e, "ifadeKelimesi_11"), "text", "mavi")
            tryCompare(bul(e, "hataMetni"), "text", "Anytype hazırlanamadı.")
            // Önce kelimelerin yazıldığı onaylanır: ancak sonra "Yeniden dene" ve "Hesaptan çık" açılır (ikisi de
            // kapalı başlar; kelimeler yazılmadan hesaptan çıkılamaz).
            compare(bul(e, "yenidenDeneDugmesi").text, "Yeniden dene")
            compare(bul(e, "hesaptanCikDugmesi").text, "Hesaptan çık")
            compare(bul(e, "yenidenDeneDugmesi").enabled, false)
            compare(bul(e, "hesaptanCikDugmesi").enabled, false)
            verify(bul(e, "devamDugmesi") === null || !bul(e, "devamDugmesi").visible)
            tikla(bul(e, "ifadeOnayKutusu"))
            compare(bul(e, "yenidenDeneDugmesi").enabled, true)
            compare(bul(e, "hesaptanCikDugmesi").enabled, true)
            tikla(bul(e, "yenidenDeneDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["hesapOlustur", "yenidenDene"])
            // Süren işte "meşgul" ileti geçicidir; yeniden denemek serbest.
            AnytypeSinama.hataGonder("Anytype şu an meşgul; biraz sonra yeniden dene.")
            tryCompare(bul(e, "hataMetni"), "text", "Anytype şu an meşgul; biraz sonra yeniden dene.")
            compare(bul(e, "yenidenDeneDugmesi").enabled, true)
            tikla(bul(e, "hesaptanCikDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["hesapOlustur", "yenidenDene", "cikis"])
        } finally { p.destroy() }
    }

    // İlk aktarım (§7.7) sürerken Ayarlar'da metin ve çubuk; bitince ikisi de kalkar.
    function test_ayarlarda_aktarim_ilerlemesi() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            const b = bul(p.contentItem, "anytypeBolumu")
            const g = bul(b, "anytypeAktarimi")
            verify(g)
            verify(!g.visible)
            AnytypeSinama.aktarimAyarla(3, 12)
            tryCompare(g, "visible", true)
            compare(bul(g, "anytypeAktarimMetni").text, "Anytype'a aktarılıyor: 3/12 kitap")
            compare(bul(g, "anytypeAktarimCubugu").deger, 0.25)
            tryVerify(() => bul(g, "anytypeAktarimCubugu").width > 200)
            AnytypeSinama.aktarimAyarla(0, 0)
            tryCompare(g, "visible", false)
            // Aktarım alanın ilk eşitlemesini bekliyor (P24): metin var, çubuk yok.
            AnytypeSinama.beklemeAyarla(1)
            tryCompare(g, "visible", true)
            compare(bul(g, "anytypeAktarimMetni").text, "Anytype hesabın eşitleniyor; aktarım sonra başlayacak")
            verify(!bul(g, "anytypeAktarimCubugu").visible)
            AnytypeSinama.beklemeAyarla(2)
            tryCompare(bul(g, "anytypeAktarimMetni"), "text", "Anytype hesabın henüz eşitlenmedi; aktarım bekliyor")
            AnytypeSinama.aktarimAyarla(1, 4)
            tryCompare(bul(g, "anytypeAktarimMetni"), "text", "Anytype'a aktarılıyor: 1/4 kitap")
            verify(bul(g, "anytypeAktarimCubugu").visible)
            AnytypeSinama.aktarimAyarla(0, 0)
            // Görev 8: kelime ilk aktarımı (kitaplarınkinden sonra) kendi metniyle.
            AnytypeSinama.kelimeAktarimAyarla(40, 310)
            tryCompare(bul(g, "anytypeAktarimMetni"), "text", "Anytype'a aktarılıyor: kelimeler 40/310")
            verify(bul(g, "anytypeAktarimCubugu").visible)
            compare(bul(g, "anytypeAktarimCubugu").deger, 40 / 310)
            AnytypeSinama.kelimeAktarimAyarla(0, 0)
            AnytypeSinama.beklemeAyarla(0)
            tryCompare(g, "visible", false)
        } finally { p.destroy() }
    }

    function okumaAc(p, cift) {
        Varlik.kulliyatGerek(sinama)
        Ayarlar.ciftSayfa = cift
        Gezgin.kok("Okuma", { kitap: "herkul:risale:sozler" })
        tryVerify(() => bul(p.contentItem, "okumaEkrani") !== null && bul(p.contentItem, "okumaEkrani").okuyucu.hazir, 10000)
        tryCompare(bul(p.contentItem, "yigin"), "busy", false)
        return bul(p.contentItem, "okumaEkrani")
    }

    // P32 (§7.11): okuma ekranının üst çubuğunda (tek ve çift sayfa) Anytype durumu: simge + "Anytype"; durumu simge ve
    // erişilebilir ad söyler, ipucu (başlık + tek cümle) üzerine gelince ve klavye odağında; hareket azaltmada dönmez.
    function test_ust_cubukta_anytype_durumu() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        const eskiCift = Ayarlar.ciftSayfa
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            for (const [cift, ad] of [[false, "anytypeGostergesi"], [true, "ciftAnytypeGostergesi"]]) {
                const ekran = okumaAc(p, cift)
                const g = bul(ekran, ad)
                verify(g, ad)
                tryCompare(g, "visible", true)
                compare(bul(g, "gostergeYazisi").text, "Anytype")
                compare(bul(g, "gostergeYazisi").font.pixelSize, 13)
                // P37: yazı öbür düğmelerle aynı renkte; durumu yalnız simgenin rengi söyler.
                compare(bul(g, "gostergeYazisi").color, Tema.murekkep)
                compare(g.height, cift ? 38 : 40)
                const satirlar = [
                    [() => {}, "esitli", "Anytype bağlı, eşitli"],
                    [() => AnytypeSinama.durumAyarla(esitleniyor, true, true, "0.51.15"), "esitleniyor", "Anytype eşitleniyor"],
                    [() => { AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15"); AnytypeSinama.agAyarla(true) },
                     "cevrimdisi", "Anytype çevrimdışı"],
                    [() => { AnytypeSinama.agAyarla(false); AnytypeSinama.durumAyarla(hata, true, true, "0.51.15") },
                     "bagliDegil", "Anytype bağlı değil"],
                    [() => { AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15"); AnytypeSinama.alanAyarla(1, false) },
                     "bagliDegil", "Anytype bağlı değil"],
                    [() => AnytypeSinama.alanAyarla(0, false), "esitli", "Anytype bağlı, eşitli"],
                ]
                for (const [kur, durum, baslik] of satirlar) {
                    kur()
                    tryCompare(g, "durum", durum)
                    compare(g.Accessible.name, baslik)
                    compare(g.baslik, baslik)
                    verify(g.aciklama.length > 0)
                    // Yalnız o durumun simgesi görünür (geçiş solması bitince); yazının yeri değişmez.
                    tryCompare(bul(g, "durumSimgesi_" + durum), "opacity", 1)
                }
                compare(bul(g, "durumSimgesi_esitli").renk, Tema.bagli)
                compare(bul(g, "durumSimgesi_bagliDegil").renk, Tema.hata)
                // Dönme: eşitlenirken döner; hareket azaltmada durur, simge kalır.
                const yaziX = bul(g, "gostergeYazisi").x
                AnytypeSinama.durumAyarla(esitleniyor, true, true, "0.51.15")
                tryCompare(g.simgeOgesi, "donuyor", true)
                compare(bul(g, "gostergeYazisi").x, yaziX)
                g.hareketAzalt = true
                tryCompare(g.simgeOgesi, "donuyor", false)
                compare(bul(g, "durumSimgesi_esitleniyor").rotation, 0)
                tryCompare(bul(g, "durumSimgesi_esitleniyor"), "opacity", 1)   // simge kalır
                g.hareketAzalt = false
                // İpucu: bekleyen değişiklik; çevrimdışıyken "bağlanınca gönderilecek" (kaç değişiklik beklediğiyle).
                AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
                AnytypeSinama.bekleyenAyarla(3, 0)
                tryCompare(g, "aciklama", "3 değişiklik gönderiliyor.")
                AnytypeSinama.agAyarla(true)
                tryCompare(g, "aciklama", "3 değişiklik bekliyor; bağlanınca gönderilecek.")
                compare(g.Accessible.description, g.aciklama)
                wait(60)
                mouseMove(g, g.width / 2, g.height / 2)
                tryCompare(g, "ipucuAcik", true, 3000)
                compare(bul(g.ipucu.contentItem, "gostergeIpucuBasligi").text, "Anytype çevrimdışı")
                compare(bul(g.ipucu.contentItem, "gostergeIpucuMetni").text, "3 değişiklik bekliyor; bağlanınca gönderilecek.")
                mouseMove(ekran, ekran.width / 2, ekran.height / 2)
                tryCompare(g, "ipucuAcik", false)
                // Klavye odağında da (Tab).
                g.forceActiveFocus(Qt.TabFocusReason)
                tryCompare(g, "ipucuAcik", true, 3000)
                bul(ekran, cift ? "ciftSayfaNotuDugmesi" : "sayfaNotuDugmesi").forceActiveFocus(Qt.TabFocusReason)
                tryCompare(g, "ipucuAcik", false)
                AnytypeSinama.agAyarla(false)
                AnytypeSinama.bekleyenAyarla(0, 0)
            }
        } finally {
            Ayarlar.ciftSayfa = eskiCift
            p.destroy()
        }
    }

    function parlaklik(c) {
        const k = (v) => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * k(c.r) + 0.7152 * k(c.g) + 0.0722 * k(c.b)
    }
    function kontrast(a, b) {
        const x = parlaklik(a), y = parlaklik(b)
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
    }

    // A2-31 R1: yazma kapısı kapalıyken bekleyen değişiklik sayısı Anytype simgesinin üstünde (tek ve çift sayfa); ipucu ve
    // ekran okuyucu nedeni ve sayıyı söyler. Rozet yazıyı kaydırmaz; 99'dan büyükse "99+". Üç okuma teması × açık/koyu
    // uygulama temasında rozet yazısı ≥ 4,5:1 (AAA 7:1 de), rozet çevresine ≥ 3:1.
    function test_anytype_simgesinde_bekleyen_sayisi() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        const eskiCift = Ayarlar.ciftSayfa
        const eskiKip = Ayarlar.temaKipi
        const eskiOkuma = Ayarlar.okumaTemasi
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            for (const [cift, ad] of [[false, "anytypeGostergesi"], [true, "ciftAnytypeGostergesi"]]) {
                const ekran = okumaAc(p, cift)
                const g = bul(ekran, ad)
                tryCompare(g, "visible", true)
                const rozet = bul(g, "gostergeRozeti")
                verify(rozet)
                verify(!rozet.visible)   // eşitli: sayı yok
                const yaziX = bul(g, "gostergeYazisi").x
                const genislik = g.width
                AnytypeSinama.bekleyenAyarla(3, 0)
                AnytypeSinama.agAyarla(true)
                tryCompare(g, "durum", "cevrimdisi")
                tryCompare(rozet, "visible", true)
                compare(bul(rozet, "gostergeRozetYazisi").text, "3")
                compare(bul(g, "gostergeYazisi").x, yaziX)   // yerleşim kaymaz
                compare(g.width, genislik)
                compare(g.Accessible.name, "Anytype çevrimdışı")
                compare(g.Accessible.description, "3 değişiklik bekliyor; bağlanınca gönderilecek.")
                // Rozet simgenin sol üst köşesinde: simgenin yarısından azını örter, yazıya değmez, göstergenin içinde.
                const simge = bul(g, "gostergeSimgesi")
                const yazi = bul(g, "gostergeYazisi")
                const kontrol = () => {
                    const r = rozet.mapToItem(g, 0, 0)
                    const s = simge.mapToItem(g, 0, 0)
                    verify(r.x < s.x && r.x + rozet.width > s.x, "rozet simgenin sol kenarında")
                    verify(r.y < s.y && r.y + rozet.height > s.y, "rozet simgenin üst kenarında")
                    verify(r.x + rozet.width <= s.x + simge.width / 2 + 4 && r.y + rozet.height <= s.y + simge.height / 2,
                           "simgenin çoğu görünür")
                    verify(r.x >= 0 && r.y >= 0 && r.x + rozet.width <= g.width, "göstergenin içinde")
                    if (yazi.visible)
                        verify(r.x + rozet.width + 8 <= yazi.mapToItem(g, 0, 0).x, "yazıya değmez")
                }
                kontrol()
                // Eşitleniyor (Anytype'ın ilk eşitlemesi): neden ipucunda.
                AnytypeSinama.agAyarla(false)
                AnytypeSinama.kapiAyarla(2)
                tryCompare(g, "durum", "esitleniyor")
                compare(g.aciklama, "3 değişiklik bekliyor; Anytype eşitlenince gönderilecek.")
                compare(g.Accessible.description, g.aciklama)
                verify(rozet.visible)
                AnytypeSinama.kapiAyarla(3)
                tryCompare(g, "aciklama", "3 değişiklik bekliyor; Okur eşitlenince gönderilecek.")
                AnytypeSinama.bekleyenAyarla(120, 0)
                tryCompare(bul(rozet, "gostergeRozetYazisi"), "text", "99+")
                compare(bul(g, "gostergeYazisi").x, yaziX)
                const r = rozet.mapToItem(g, 0, 0)
                verify(r.x >= 0 && r.x + rozet.width + 4 <= yazi.mapToItem(g, 0, 0).x, "99+ göstergede, yazıya değmez")
                // Kontrast: üç okuma teması × açık/koyu.
                for (const kip of [0, 1]) {
                    Ayarlar.temaKipi = kip
                    for (const t of [0, 1, 2]) {
                        Ayarlar.okumaTemasi = t
                        const k1 = kontrast(rozet.yaziRengi, rozet.dolgu)
                        verify(k1 >= 4.5, "rozet yazısı " + kip + "/" + t + ": " + k1)
                        const k2 = kontrast(rozet.dolgu, rozet.color)
                        verify(k2 >= 3, "rozet halkası " + kip + "/" + t + ": " + k2)
                    }
                }
                Ayarlar.temaKipi = eskiKip
                Ayarlar.okumaTemasi = eskiOkuma
                AnytypeSinama.kapiAyarla(0)
                AnytypeSinama.bekleyenAyarla(0, 0)
                tryCompare(rozet, "visible", false)
            }
        } finally {
            Ayarlar.ciftSayfa = eskiCift
            Ayarlar.temaKipi = eskiKip
            Ayarlar.okumaTemasi = eskiOkuma
            p.destroy()
        }
    }

    function cikisPenceresiniAc(p) {
        tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
        Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
        tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
        tryCompare(bul(p.contentItem, "yigin"), "busy", false)
        const b = bul(p.contentItem, "anytypeBolumu")
        tikla(bul(b, "anytypeCikisDugmesi"))
        const pencere = bul(p.contentItem, "anytypeCikisPenceresi") || bul(b, "anytypeCikisPenceresi")
        tryCompare(pencere, "opened", true)
        return [b, pencere]
    }

    // P48: bekleyen değişiklik varken çıkış uyarır ve kaç değişikliğin gitmediğini söyler; "Gönderilene dek bekle" beklemeyi
    // başlatır, ilerleme görünür; çevrimdışıyken "Bağlantı bekleniyor" der, çıkış çağrılmaz; gönderip çıkılınca pencere kapanır
    // ve kurulum ekranı açılır.
    function test_cikis_gonderilene_dek_bekler() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(3, 0)
        const p = pencereAc()
        try {
            p.requestActivate()   // R2-m4: Esc gerçekten bu pencereye gitsin
            tryVerify(() => p.active)
            const [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(0)
            compare(bul(pencere, "pencereBasligi").text, "Gönderilmemiş değişiklikler var")
            compare(bul(pencere, "anytypeCikisBekleyen").text,
                    "Anytype'a henüz gitmemiş 3 değişiklik Okur'da kalır; hesabına yeniden girdiğinde gönderilir.")
            verify(!bul(pencere, "anytypeCikisOnayDugmesi").visible)   // sessiz çıkış yok
            compare(bul(pencere, "anytypeCikisBekleDugmesi").text, "Gönderilene dek bekle")
            compare(bul(pencere, "anytypeCikisYineDeDugmesi").text, "Yine de çık")
            AnytypeSinama.agAyarla(true)
            AnytypeSinama.kapiAyarla(1)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            verify(AnytypeSinama.cagrilar().indexOf("cikisIcinBekle") >= 0, AnytypeSinama.cagrilar())
            AnytypeSinama.cikisBeklemesiAyarla(true, 3)
            tryCompare(pencere, "baslik", "Gönderilene dek bekleniyor")
            const metin = bul(pencere, "anytypeCikisBeklemeMetni")
            verify(metin.visible)
            compare(metin.Accessible.role, Accessible.StaticText)   // m8: canlı bölge (neden değişince duyurulur)
            compare(metin.Accessible.name, metin.text)
            // M-5 + m-f (karar): beklerken "Yine de çık" uyarı renginde ama kenarlı; dolu kırmızı yalnız son onayda.
            const yineDe = bul(pencere, "anytypeCikisYineDeDugmesi")
            verify(yineDe.visible)
            verify(yineDe.uyari)
            verify(!yineDe.birincil)
            compare(String(yineDe.renk), String(Tema.hata))
            // Birleşme 2 denetimi m-2: görünen yazı ve kenar da uyarı rengi (birleşik bağ: k5'in okuyucu paleti +
            // anytype'ın uyarı kipi, DugmeTemeli.qml). Bağ düşerse kenar palet.cizgi'ye (gri) döner.
            verify(Qt.colorEqual(yineDe.yaziRengi, Tema.hata), "" + yineDe.yaziRengi)
            verify(Qt.colorEqual(yineDe.kenarRengi, Tema.hata), "" + yineDe.kenarRengi)
            // Aynı bağın öbür yarısı: okuyucu paletli ikincil düğme o paletin mürekkep ve çizgisinde, uyarı kipinde
            // (okuyucu paletinde hata rengi yok) yine Tema.hata.
            const okuyucuDugmesi = Qt.createQmlObject("import KelamOkur; IkinciDugme { text: 'Vazgeç'; palet: Tema.okuyucu }", pencere)
            verify(Qt.colorEqual(okuyucuDugmesi.yaziRengi, Tema.okuyucu.murekkep), "" + okuyucuDugmesi.yaziRengi)
            verify(Qt.colorEqual(okuyucuDugmesi.kenarRengi, Tema.okuyucu.cizgi), "" + okuyucuDugmesi.kenarRengi)
            okuyucuDugmesi.uyari = true
            verify(Qt.colorEqual(okuyucuDugmesi.yaziRengi, Tema.hata))
            verify(Qt.colorEqual(okuyucuDugmesi.kenarRengi, Tema.hata))
            okuyucuDugmesi.destroy()
            compare(metin.text, "Bağlantı bekleniyor — 3 değişiklik kaldı. Bağlanınca gönderilip hesaptan çıkılacak.")
            // Düzeltme 1: bekleme metni kapının gerçek nedenini söyler.
            AnytypeSinama.agAyarla(false)
            for (const [kapi, beklenen] of [
                     [2, "Anytype eşitlemesi bekleniyor — 3 değişiklik kaldı. Bitince gönderilip hesaptan çıkılacak."],
                     [3, "Okur eşitlemesi bekleniyor — 3 değişiklik kaldı. Bitince gönderilip hesaptan çıkılacak."],
                     [4, "Okur sunucusuyla eşitlenemiyor — 3 değişiklik kaldı. Eşitlenince gönderilip hesaptan çıkılacak."],
                     [5, "Anytype eşitleme hatası veriyor — 3 değişiklik kaldı. Sorun çözülünce gönderilip hesaptan çıkılacak."]]) {
                AnytypeSinama.kapiAyarla(kapi)
                tryCompare(metin, "text", beklenen)
            }
            AnytypeSinama.kapiAyarla(0)
            AnytypeSinama.oturumAyarla("bekleniyor", "Ev")   // öbür cihaz kaydediyor: bu cihazdan gönderilemez
            tryCompare(metin, "text", "Okur şu an Ev cihazında açık — 3 değişiklik kaldı. Orada kapanınca gönderilip hesaptan çıkılacak.")
            AnytypeSinama.oturumAyarla("serbest", "")
            AnytypeSinama.agAyarla(true)
            AnytypeSinama.kapiAyarla(1)
            verify(!bul(pencere, "anytypeCikisBekleyen").visible)
            verify(!pencere.kapatilabilir)   // Esc beklemeyi sessizce arkada bırakmaz
            verify(pencere.activeFocus)
            keyClick(Qt.Key_Escape)
            wait(150)
            verify(pencere.opened)
            verify(bul(p.contentItem, "ayarlarEkrani") !== null)
            // Bağlanınca gönderilir: ilerleme artar.
            AnytypeSinama.agAyarla(false)
            AnytypeSinama.kapiAyarla(0)
            AnytypeSinama.cikisBeklemesiAyarla(true, 1)
            tryCompare(metin, "text", "Gönderiliyor — 1 değişiklik kaldı. Bitince hesaptan çıkılacak.")
            const cubuk = bul(pencere, "anytypeCikisIlerlemesi")
            verify(cubuk.visible)
            verify(Math.abs(cubuk.deger - 2 / 3) < 0.01, String(cubuk.deger))
            // 8b m6 (dal sonu): gönderilen yazım motorun yüklenmemiş sayacını artırabilir; çubuk geri gitmez.
            AnytypeSinama.cikisBeklemesiAyarla(true, 2)
            tryCompare(metin, "text", "Gönderiliyor — 2 değişiklik kaldı. Bitince hesaptan çıkılacak.")
            verify(Math.abs(cubuk.deger - 2 / 3) < 0.01, String(cubuk.deger))
            AnytypeSinama.cikisBeklemesiAyarla(true, 0)
            tryVerify(() => Math.abs(cubuk.deger - 1) < 0.01, 2000, String(cubuk.deger))
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
            // Servis gönderip çıktı.
            AnytypeSinama.cikisBeklemesiAyarla(false, 0)
            tryCompare(pencere, "visible", false)
            AnytypeSinama.durumAyarla(kurulmamis, false, true, "0.51.15")
            kurulumuBekle(p)
        } finally { p.destroy() }
    }

    // "Vazgeç" beklemeyi bırakır; "Yine de çık" neyin kaybolacağını açıkça söyleyen ikinci onaydan sonra çıkar.
    function test_cikis_beklemesi_vazgec_ve_yine_de_cik() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(2, 0)
        const p = pencereAc()
        try {
            let [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(4)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 6)
            tryCompare(pencere, "baslik", "Gönderilene dek bekleniyor")
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
            tryCompare(pencere, "visible", false)
            verify(AnytypeSinama.cagrilar().indexOf("cikisBeklemesiniBirak") >= 0)
            verify(!AnytypeVekili.cikisBekleniyor)
            // Yine de çık: ikinci onay kaybolanı (motorun yüklemediği 4) ve kalanı (Okur'da bekleyen 2) söyler.
            tikla(bul(b, "anytypeCikisDugmesi"))
            tryCompare(pencere, "opened", true)
            AnytypeSinama.yuklenmemisAyarla(4)
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            const onay = bul(p.contentItem, "anytypeYineDeCikPenceresi") || bul(b, "anytypeYineDeCikPenceresi")
            tryCompare(onay, "opened", true)
            // Düzeltme 1 (m7): ikinci onay açıkken ilk pencere altında kayık görünmez; "Vazgeç" ilk pencereye döner.
            tryCompare(pencere, "visible", false)
            tikla(bul(onay, "anytypeYineDeVazgecDugmesi"))
            tryCompare(onay, "visible", false)
            tryCompare(pencere, "opened", true)
            AnytypeSinama.yuklenmemisAyarla(4)
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            tryCompare(onay, "opened", true)
            tryCompare(pencere, "visible", false)
            AnytypeSinama.yuklenmemisAyarla(4)   // onay açılırken yeniden sorulan sayı (A2A-38)
            compare(bul(onay, "pencereBasligi").text, "Değişiklikler gitmeden çıkılsın mı?")
            compare(bul(onay, "anytypeYineDeKaybolur").text,
                    "Anytype'ın bu bilgisayarda henüz yüklemediği 4 değişiklik silinir; Anytype'ta hiç görünmez.")
            compare(bul(onay, "anytypeYineDeKaybolur").color, Tema.hata)
            compare(bul(onay, "anytypeYineDeKalir").text,
                    "Okur'da bekleyen 2 değişiklik silinmez; hesabına yeniden girdiğinde gönderilir.")
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
            tryCompare(bul(onay, "anytypeYineDeOnayDugmesi"), "enabled", true)
            tikla(bul(onay, "anytypeYineDeOnayDugmesi"))
            verify(AnytypeSinama.cagrilar().indexOf("cikis") >= 0)
            tryCompare(onay, "visible", false)
            tryCompare(pencere, "visible", false)
        } finally { p.destroy() }
    }

    // Düzeltme 2 (Y-m4): beklerken açılan "Yine de çık" onayı Esc ya da dışarı basmakla kapanırsa bekleme penceresi geri gelir
    // (bekleme görünmeden sürüp habersiz çıkılmaz). Onay açıkken bekleme biterse onay da kapanır; çıkılmış hesap için pencere
    // yeniden açılmaz, çıkış ikinci kez çağrılmaz.
    function test_yine_de_cik_onayi_kapaninca_beklemeye_donulur() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(2, 0)
        const p = pencereAc()
        try {
            // R2-m4 (dal sonu): gerçek Esc ve dışarı tıklama sürülür (ileride kapatilabilir değişirse gerileme yakalansın); tuşlar
            // etkin pencereye gider.
            p.requestActivate()
            tryVerify(() => p.active)
            const [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(0)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 2)
            tryCompare(pencere, "baslik", "Gönderilene dek bekleniyor")
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            const onay = bul(p.contentItem, "anytypeYineDeCikPenceresi") || bul(b, "anytypeYineDeCikPenceresi")
            tryCompare(onay, "opened", true)
            tryCompare(pencere, "visible", false)
            // Odak onayda: Esc arkadaki Ayarlar'ı geri götürmez (yalnız onayı kapatır).
            tryVerify(() => onay.activeFocus, 2000, "odak: " + p.activeFocusItem)
            keyClick(Qt.Key_Escape)
            tryCompare(onay, "visible", false)
            tryCompare(pencere, "opened", true)
            verify(AnytypeVekili.cikisBekleniyor)
            verify(bul(p.contentItem, "ayarlarEkrani") !== null, "Esc Ayarlar'ı kapattı")
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            tryCompare(onay, "opened", true)
            tryCompare(pencere, "visible", false)
            mouseClick(p.contentItem, 4, 4)   // onayın dışına basmak
            tryCompare(onay, "visible", false)
            tryCompare(pencere, "opened", true)
            verify(AnytypeVekili.cikisBekleniyor)
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            tryCompare(onay, "opened", true)
            tryCompare(pencere, "visible", false)
            AnytypeSinama.cikisBeklemesiAyarla(false, 0)   // servis gönderip çıktı
            tryCompare(onay, "visible", false)
            wait(300)
            verify(!pencere.visible)
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
        } finally { p.destroy() }
    }

    function yoklamaSayisi() { return AnytypeSinama.cagrilar().filter((c) => c === "yuklenmemisiYokla").length }

    // A2A-38: ikinci onay açılırken yüklenmemiş nesne yeniden sorulur (beklerken de); yanıt gelmeden ve açılışın ilk 600 ms'sinde
    // çıkılamaz (çift tıklama onayı geçmez). "Yüklenmemiş yok" yanıtında da uyarı durur (motorun sayacı gecikir); onay açıkken
    // bekleyen sayı değişirse eski sayı söylenmez.
    function test_ikinci_onay_guncel_sayiyla_ve_cift_tiklamasiz() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(2, 0)
        const p = pencereAc()
        try {
            const [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(0)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 2)
            tryCompare(pencere, "baslik", "Gönderilene dek bekleniyor")
            const once = yoklamaSayisi()
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            const onay = bul(p.contentItem, "anytypeYineDeCikPenceresi") || bul(b, "anytypeYineDeCikPenceresi")
            tryCompare(onay, "visible", true)
            const dugme = bul(onay, "anytypeYineDeOnayDugmesi")
            const kaybolur = bul(onay, "anytypeYineDeKaybolur")
            const denetleniyor = bul(onay, "anytypeYineDeDenetleniyor")
            compare(yoklamaSayisi(), once + 1)
            verify(denetleniyor.visible)
            compare(denetleniyor.text, "Eşitleme durumu denetleniyor…")
            verify(!kaybolur.visible)
            AnytypeSinama.yuklenmemisAyarla(3)
            verify(!dugme.enabled)   // yanıt hemen geldi: çift tıklama yine geçmez
            tryCompare(onay, "opened", true)
            mouseClick(dugme)
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
            verify(onay.opened)
            verify(!denetleniyor.visible)
            compare(kaybolur.text, "Anytype'ın bu bilgisayarda henüz yüklemediği 3 değişiklik silinir; Anytype'ta hiç görünmez.")
            tryCompare(dugme, "enabled", true)
            const varsa = "Anytype'ın bu bilgisayarda henüz yüklemediği değişiklikler varsa silinir; Anytype'ta hiç görünmez."
            AnytypeSinama.bekleyenAyarla(1, 0)   // biri gönderildi: 3 artık doğru olmayabilir
            tryCompare(kaybolur, "text", varsa)
            // Yeniden açılan onay baştan sorar ve baştan bekler; yanıt gelmedikçe düğme açılmaz.
            tikla(bul(onay, "anytypeYineDeVazgecDugmesi"))
            tryCompare(pencere, "opened", true)
            verify(AnytypeVekili.cikisBekleniyor)
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            tryCompare(onay, "opened", true)
            compare(yoklamaSayisi(), once + 3)   // ilk pencereye dönüş ve ikinci onay
            wait(800)
            verify(!dugme.enabled)
            AnytypeSinama.yuklenmemisAyarla(0)
            tryCompare(dugme, "enabled", true)
            verify(kaybolur.visible)
            compare(kaybolur.text, varsa)
            tikla(dugme)
            verify(AnytypeSinama.cagrilar().indexOf("cikis") >= 0)
        } finally { p.destroy() }
    }

    // A2A-38: çıkış beklerken hesap ya da "Kitaplar" alanı açılamazsa pencere kapanmaz, nedeni söyler; "Yeniden dene", "Yine de
    // çık", "Vazgeç". Kendiliğinden çıkılmaz; açılınca ilk soruya dönülür ve yüklenmemiş nesne yeniden sorulur.
    function test_cikis_beklerken_anytype_acilamaz_data() {
        return [
            { tag: "hesap", alan: false, baslik: "Anytype açılamadı", cagri: "yenidenDene",
              metin: "Anytype şu an açılamıyor. Açılana dek değişikliklerin gönderilemez." },
            { tag: "alan", alan: true, baslik: "Kitaplar alanı bulunamadı", cagri: "alaniYenidenAra",
              metin: "Anytype'ta Okur'un Kitaplar alanı açılamıyor. Açılana dek değişikliklerin gönderilemez." }
        ]
    }
    function test_cikis_beklerken_anytype_acilamaz(d) {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(2, 0)
        const engelle = (e) => d.alan ? AnytypeSinama.alanAyarla(e ? 1 : 0, false)
                                      : AnytypeSinama.durumAyarla(e ? hata : hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            const [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(0)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 2)
            tryCompare(pencere, "baslik", "Gönderilene dek bekleniyor")
            engelle(true)
            AnytypeSinama.cikisBeklemesiAyarla(false, -1)   // servis beklemeyi bıraktı
            tryCompare(pencere, "baslik", d.baslik)
            wait(200)
            verify(pencere.opened)
            compare(bul(pencere, "anytypeCikisEngeli").text, d.metin)
            verify(bul(pencere, "anytypeCikisEngeli").visible)
            verify(bul(pencere, "anytypeCikisBekleyen").visible)
            const uyari = bul(pencere, "anytypeCikisEngelUyarisi")
            verify(uyari.visible)
            compare(uyari.text, "Çıkarsan Anytype'ın bu bilgisayarda henüz yüklemediği değişiklikler varsa silinir; Anytype'ta hiç görünmez.")
            compare(uyari.color, Tema.hata)
            for (const ad of ["anytypeCikisMetni", "anytypeCikisYuklenmemis", "anytypeCikisDenetlenemedi", "anytypeCikisDenetleniyor",
                              "anytypeCikisCevrimdisi", "anytypeCikisBeklemeAlani", "anytypeCikisBekleDugmesi", "anytypeCikisOnayDugmesi"])
                verify(!bul(pencere, ad).visible, ad)
            verify(bul(pencere, "anytypeCikisVazgecDugmesi").visible)
            verify(bul(pencere, "anytypeCikisYineDeDugmesi").visible)
            // "Yine de çık" yine ikinci onaydan geçer; onaydan vazgeçilince bu pencereye dönülür.
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            const onay = bul(p.contentItem, "anytypeYineDeCikPenceresi") || bul(b, "anytypeYineDeCikPenceresi")
            tryCompare(onay, "opened", true)
            tikla(bul(onay, "anytypeYineDeVazgecDugmesi"))
            tryCompare(pencere, "opened", true)
            compare(pencere.baslik, d.baslik)
            const dene = bul(pencere, "anytypeCikisYenidenDeneDugmesi")
            const deneniyor = bul(pencere, "anytypeCikisDeneniyor")
            compare(dene.text, "Yeniden dene")
            verify(!deneniyor.visible)
            tikla(dene)
            verify(AnytypeSinama.cagrilar().indexOf(d.cagri) >= 0, AnytypeSinama.cagrilar())
            verify(!dene.enabled)
            verify(deneniyor.visible)
            compare(deneniyor.text, "Yeniden deneniyor…")
            if (!d.alan) {   // motor açılırken pencere titremez: sonuç gelene dek aynı pencere
                AnytypeSinama.durumAyarla(baslatiliyor, true, true, "0.51.15")
                wait(3300)
                compare(pencere.baslik, d.baslik)
                verify(!dene.enabled)
                AnytypeSinama.durumAyarla(hata, true, true, "0.51.15")
            }
            tryCompare(dene, "enabled", true, 5000)   // yine açılamadı: yeniden denenebilir
            verify(!deneniyor.visible)
            const once = yoklamaSayisi()
            engelle(false)
            tryCompare(pencere, "baslik", "Gönderilmemiş değişiklikler var")
            verify(pencere.opened)
            compare(yoklamaSayisi(), once + 1)
            verify(bul(pencere, "anytypeCikisBekleDugmesi").visible)
            verify(!dene.visible)
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
        } finally { p.destroy() }
    }

    // C-I1: Okur eşitlemesi kapalıyken (kapı 6) beklemek sonuç vermez: pencere bekletmez, nedenini söyler, eşitlemeyi açtırır.
    // Sözler telefonunkiler. Beklerken kapanırsa da aynı; gidecek bir şey yoksa olağan tek onay.
    function okurKapaliPenceresi(b, pencere, bekleyen) {
        tryCompare(pencere, "baslik", "Okur eşitlemesi kapalı")
        const engel = bul(pencere, "anytypeCikisEngeli")
        verify(engel.visible)
        compare(engel.text, "Okur eşitlemesi açılana dek değişikliklerin Anytype'a gönderilemez.")
        compare(bul(pencere, "anytypeCikisBekleyen").visible, bekleyen > 0)
        if (bekleyen > 0)
            compare(bul(pencere, "anytypeCikisBekleyen").text, "Anytype'a henüz gitmemiş " + bekleyen
                    + " değişiklik Okur'da kalır; hesabına yeniden girdiğinde gönderilir.")
        const uyari = bul(pencere, "anytypeCikisEngelUyarisi")
        verify(uyari.visible)
        compare(uyari.text, "Çıkarsan Anytype'ın bu bilgisayarda henüz yüklemediği değişiklikler varsa silinir; Anytype'ta hiç görünmez.")
        for (const ad of ["anytypeCikisMetni", "anytypeCikisYuklenmemis", "anytypeCikisDenetlenemedi", "anytypeCikisDenetleniyor",
                          "anytypeCikisCevrimdisi", "anytypeCikisBeklemeAlani", "anytypeCikisDeneniyor", "anytypeCikisBekleDugmesi",
                          "anytypeCikisOnayDugmesi", "anytypeCikisYenidenDeneDugmesi"])
            verify(!bul(pencere, ad).visible, ad)
        verify(bul(pencere, "anytypeCikisVazgecDugmesi").visible)
        verify(bul(pencere, "anytypeCikisYineDeDugmesi").visible)
        const ac = bul(pencere, "anytypeCikisEsitlemeyiAcDugmesi")
        verify(ac.visible)
        compare(ac.text, "Eşitlemeyi aç")
        return ac
    }
    function test_cikis_okur_esitlemesi_kapaliyken_data() {
        return [ { tag: "bekleyen", bekleyen: 2, yuklenmemis: 0, cevrimdisi: false },
                 { tag: "yuklenmemis", bekleyen: 0, yuklenmemis: 4, cevrimdisi: false },
                 { tag: "denetlenemedi", bekleyen: 0, yuklenmemis: -1, cevrimdisi: false },
                 { tag: "cevrimdisi", bekleyen: 0, yuklenmemis: 0, cevrimdisi: true } ]
    }
    function test_cikis_okur_esitlemesi_kapaliyken(d) {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(d.bekleyen, 0)
        AnytypeSinama.agAyarla(d.cevrimdisi)
        AnytypeSinama.kapiAyarla(6)
        const p = pencereAc()
        try {
            p.requestActivate()
            tryVerify(() => p.active)
            const [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(d.yuklenmemis)
            okurKapaliPenceresi(b, pencere, d.bekleyen)
            // "Yine de çık" yine ikinci onaydan geçer; vazgeçilince bu pencereye dönülür.
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            const onay = bul(p.contentItem, "anytypeYineDeCikPenceresi") || bul(b, "anytypeYineDeCikPenceresi")
            tryCompare(onay, "opened", true)
            tikla(bul(onay, "anytypeYineDeVazgecDugmesi"))
            tryCompare(pencere, "opened", true)
            AnytypeSinama.yuklenmemisAyarla(d.yuklenmemis)
            // "Eşitlemeyi aç" Ayarlar'daki düğmeyle aynı yere götürür; odak kapanan pencerede kalmaz.
            tikla(okurKapaliPenceresi(b, pencere, d.bekleyen))
            tryCompare(pencere, "visible", false)
            tryVerify(() => bul(p.contentItem, "esitlemeBolumu").visible)
            verify(!b.visible)
            wait(200)
            verify(!pencere.visible && !onay.visible)
            for (const c of ["cikis", "cikisIcinBekle"])
                compare(AnytypeSinama.cagrilar().indexOf(c), -1)
        } finally { p.destroy() }
    }
    function test_cikis_beklerken_okur_esitlemesi_kapanir() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(2, 0)
        AnytypeSinama.kapiAyarla(3)
        const p = pencereAc()
        try {
            const [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(0)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 2)
            tryCompare(pencere, "baslik", "Gönderilene dek bekleniyor")
            AnytypeSinama.kapiAyarla(6)
            AnytypeSinama.cikisBeklemesiAyarla(false, -1)   // servis beklemeyi bıraktı
            wait(200)
            verify(pencere.opened)
            okurKapaliPenceresi(b, pencere, 2)
            // Eşitleme açılınca ilk soruya dönülür, yüklenmemiş nesne yeniden sorulur; kendiliğinden çıkılmaz.
            const once = yoklamaSayisi()
            AnytypeSinama.kapiAyarla(3)
            tryCompare(pencere, "baslik", "Gönderilmemiş değişiklikler var")
            verify(pencere.opened)
            compare(yoklamaSayisi(), once + 1)
            verify(bul(pencere, "anytypeCikisBekleDugmesi").visible)
            verify(!bul(pencere, "anytypeCikisEsitlemeyiAcDugmesi").visible)
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
        } finally { p.destroy() }
    }
    // Gidecek bir şey yokken bırakılan bekleme pencereyi sessizce kapatmaz: olağan soru yeniden sorulur.
    function test_okur_esitlemesi_kapaliyken_gidecek_yoksa_olagan_onay() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(1, 0)
        AnytypeSinama.kapiAyarla(3)
        const p = pencereAc()
        try {
            const [b, pencere] = cikisPenceresiniAc(p)
            AnytypeSinama.yuklenmemisAyarla(0)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 1)
            tryCompare(pencere, "baslik", "Gönderilene dek bekleniyor")
            AnytypeSinama.bekleyenAyarla(0, 0)
            const once = yoklamaSayisi()
            AnytypeSinama.kapiAyarla(6)
            AnytypeSinama.cikisBeklemesiAyarla(false, -1)
            wait(200)
            verify(pencere.opened)
            compare(yoklamaSayisi(), once + 1)
            AnytypeSinama.yuklenmemisAyarla(0)
            tryCompare(pencere, "baslik", "Hesaptan çıkılsın mı?")
            verify(!bul(pencere, "anytypeCikisEngeli").visible)
            verify(!bul(pencere, "anytypeCikisEsitlemeyiAcDugmesi").visible)
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
            tikla(bul(pencere, "anytypeCikisOnayDugmesi"))
            verify(AnytypeSinama.cagrilar().indexOf("cikis") >= 0)
        } finally { p.destroy() }
    }

    // Engel ikinci onay açıkken doğarsa ilk pencereye, yani nedene dönülür.
    function test_ikinci_onay_acikken_anytype_acilamaz() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(2, 0)
        const p = pencereAc()
        try {
            const [b, pencere] = cikisPenceresiniAc(p)
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 2)
            tikla(bul(pencere, "anytypeCikisYineDeDugmesi"))
            const onay = bul(p.contentItem, "anytypeYineDeCikPenceresi") || bul(b, "anytypeYineDeCikPenceresi")
            tryCompare(onay, "opened", true)
            AnytypeSinama.durumAyarla(hata, true, true, "0.51.15")
            AnytypeSinama.cikisBeklemesiAyarla(false, -1)
            tryCompare(onay, "visible", false)
            tryCompare(pencere, "opened", true)
            compare(pencere.baslik, "Anytype açılamadı")
            compare(AnytypeSinama.cagrilar().indexOf("cikis"), -1)
        } finally { p.destroy() }
    }

    // Dönen hesabın Okur eşitlemesi kapalı (kapı 6): neden açık yazılır, düğme Eşitleme bölümüne götürür.
    function test_ayarlar_karti_okur_esitlemesi_kapaliyken() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            const b = bul(p.contentItem, "anytypeBolumu")
            verify(!bul(b, "anytypeOkurKapali").visible)
            AnytypeSinama.kapiAyarla(6)
            tryCompare(bul(b, "anytypeNoktasi"), "durum", "bagliDegil")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Okur eşitlemesi kapalı")
            AnytypeSinama.bekleyenAyarla(2, 0)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Okur eşitlemesi kapalı · 2 değişiklik bekliyor")
            verify(bul(b, "anytypeOkurKapaliMetni").visible)
            verify(!bul(b, "anytypeYenidenDeneDugmesi").visible)
            bul(b, "anytypeEsitlemeyiAcDugmesi").clicked()
            tryVerify(() => bul(p.contentItem, "esitlemeBolumu").visible)
            verify(!b.visible)
        } finally { p.destroy() }
    }

    // Anytype açılışta açılamadı (depo ya da zincir okunamıyor): kütüphane açılır, kurulum ekranı açılmaz; Ayarlar nedeni ve
    // "Yeniden dene"yi gösterir. Kurulum belli olunca olağan kapı sürer.
    function test_acilamayan_anytype_uygulamayi_bekletmez() {
        failOnWarning(/.*/)
        const p = pencereAc()
        try {
            wait(200)
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
            AnytypeSinama.acilamiyorAyarla("Okur'un veri dosyası şu an açılamıyor.")
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            const b = bul(p.contentItem, "anytypeBolumu")
            tryCompare(bul(b, "anytypeNoktasi"), "durum", "bagliDegil")
            compare(bul(b, "anytypeDurumMetni").text, "Anytype şu an açılamıyor")
            verify(bul(b, "anytypeSonHata").visible)
            compare(bul(b, "anytypeSonHata").text, "Okur'un veri dosyası şu an açılamıyor.")
            verify(bul(b, "anytypeYenidenDeneDugmesi").visible)
            verify(!bul(b, "anytypeCikisDugmesi").visible)
            AnytypeSinama.acilamiyorAyarla("")
            AnytypeSinama.durumAyarla(0, false, true)
            tryVerify(() => bul(p.contentItem, "anytypeKurulum") !== null, 5000)
        } finally { p.destroy() }
    }

    // Düzeltme 2 (Y-m6): Okur sunucusuna ulaşılamazken (kapı 4) Ayarlar'daki Anytype kartı "Çevrimdışı" demez (Anytype bağlı);
    // üst çubuktaki ipucuyla aynı nedeni söyler.
    function test_ayarlar_karti_okur_sunucusu_yokken() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            const b = bul(p.contentItem, "anytypeBolumu")
            AnytypeSinama.agAyarla(false)
            AnytypeSinama.kapiAyarla(4)
            tryCompare(bul(b, "anytypeNoktasi"), "durum", "cevrimdisi")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Okur sunucusuyla eşitlenemiyor · notların bu cihazda")
            // M-6: bekleyen değişiklik varsa sayısı söylenir.
            AnytypeSinama.bekleyenAyarla(2, 0)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Okur sunucusuyla eşitlenemiyor · 2 değişiklik bekliyor")
            // m2: Anytype eşitleme hatası veriyor (kapı 5): kırmızı ünlem, "eşitleniyor" denmez.
            AnytypeSinama.kapiAyarla(5)
            tryCompare(bul(b, "anytypeNoktasi"), "durum", "bagliDegil")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Anytype eşitlenemiyor · 2 değişiklik bekliyor")
            AnytypeSinama.bekleyenAyarla(0, 0)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Anytype eşitlenemiyor · notların bu cihazda")
            AnytypeSinama.kapiAyarla(0)
            // M-2: kaydetmeyen kipte yeşil tik yok: nötr saat ve kaydedilmediği söylenir.
            AnytypeSinama.oturumAyarla("kaydetmiyor", "Ofis Mac")
            tryCompare(bul(b, "anytypeNoktasi"), "durum", "bekliyor")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Kaydedilmiyor · Okur Ofis Mac cihazında açık")
            AnytypeSinama.oturumAyarla("serbest", "")
            tryCompare(bul(b, "anytypeNoktasi"), "durum", "esitli")
            AnytypeSinama.kapiAyarla(4)
            AnytypeSinama.agAyarla(true)
            AnytypeSinama.kapiAyarla(1)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Çevrimdışı · notların bu cihazda")
        } finally {
            AnytypeSinama.agAyarla(false)
            AnytypeSinama.kapiAyarla(0)
            p.destroy()
        }
    }

    // Tek cihaz zorunlu (A2-31 R1): Ayarlar'da kapatılabilecek bir anahtar yok. Anytype bölümünde tek anahtar
    // Arapça yazı tipininki (Aşama 3 Görev 7b); Ayarlar ekranının hiçbir yerinde adı oturum/tek cihaz olan anahtar yok.
    function test_tek_cihaz_ayarlardan_kapatilamaz() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            const anahtarMi = (o) => (o.acik !== undefined && o.istendi !== undefined) || o.checkState !== undefined
            const topla = (kok) => {
                const l = []
                const gez = (o) => {
                    if (anahtarMi(o))
                        l.push(o)
                    for (let i = 0; i < o.children.length; ++i)
                        gez(o.children[i])
                }
                gez(kok)
                return l
            }
            compare(topla(bul(p.contentItem, "anytypeBolumu")).map((o) => o.objectName), ["arapcaYaziTipiAnahtari"])
            for (const a of topla(bul(p.contentItem, "ayarlarEkrani")))
                verify(!/oturum|cihaz|tekCihaz/i.test(a.objectName + " " + (a.text || "")), a.objectName + " " + a.text)
        } finally { p.destroy() }
    }

    // Basınca Ayarlar'ın Anytype bölümü açılır; orada ve Defter'de aynı simge.
    function test_anytype_gostergesine_basinca_ayarlar() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        const eskiCift = Ayarlar.ciftSayfa
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            const ekran = okumaAc(p, false)
            AnytypeSinama.agAyarla(true)
            // Defter'in durumu aynı simgeyi kullanır.
            tikla(bul(ekran, "defterDugmesi"))
            const defter = bul(ekran, "defterEsitlemeNoktasi")
            tryVerify(() => defter && defter.visible)
            compare(defter.durum, "cevrimdisi")
            compare(bul(defter, "defterDurumu").text, "Çevrimdışı, notlar bu cihazda")
            // m-a: Defter de kapı 4 ve 5'in nedenini Ayarlar'daki sözlerle söyler.
            AnytypeSinama.agAyarla(false)
            AnytypeSinama.kapiAyarla(4)
            tryCompare(defter, "durum", "cevrimdisi")
            tryCompare(bul(defter, "defterDurumu"), "text", "Okur sunucusuyla eşitlenemiyor, notlar bu cihazda")
            AnytypeSinama.kapiAyarla(5)
            tryCompare(defter, "durum", "bagliDegil")
            tryCompare(bul(defter, "defterDurumu"), "text", "Anytype eşitlenemiyor, notlar bu cihazda")
            AnytypeSinama.kapiAyarla(6)
            tryCompare(bul(defter, "defterDurumu"), "text", "Okur eşitlemesi kapalı, Anytype'a yazılmıyor")
            AnytypeSinama.kapiAyarla(5)
            AnytypeSinama.kapiAyarla(0)
            AnytypeSinama.agAyarla(true)
            tryCompare(defter, "durum", "cevrimdisi")
            const g = bul(ekran, "anytypeGostergesi")
            compare(g.Accessible.role, Accessible.Button)
            tikla(g)
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            const b = bul(p.contentItem, "anytypeBolumu")
            compare(bul(b, "anytypeNoktasi").durum, "cevrimdisi")
            compare(bul(b, "anytypeNoktasi").simgeOgesi.durum, "cevrimdisi")
            compare(bul(b, "anytypeDurumMetni").text, "Çevrimdışı · notların bu cihazda")
            // Klavyeyle de basılır (Enter).
            Gezgin.geri()
            tryVerify(() => bul(p.contentItem, "okumaEkrani") !== null)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)
            const g2 = bul(bul(p.contentItem, "okumaEkrani"), "anytypeGostergesi")
            g2.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
        } finally {
            AnytypeSinama.kapiAyarla(0)
            AnytypeSinama.agAyarla(false)
            Ayarlar.ciftSayfa = eskiCift
            p.destroy()
        }
    }

    // Dar pencerede göstergelerin yazısı gizlenir, simgeler (ve ipucu) kalır; kitap başlığı kısalmaz. Geniş pencerede yazılı.
    function test_dar_pencerede_yalniz_simgeler() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        const eskiCift = Ayarlar.ciftSayfa
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            const ekran = okumaAc(p, false)
            const g = bul(ekran, "anytypeGostergesi")
            const baslik = bul(ekran, "ustKitapBasligi")
            verify(ekran.tekEtiketli)
            verify(bul(g, "gostergeYazisi").visible)
            compare(g.width, g.etiketliGenislik)
            ignoreWarning("This plugin does not support propagateSizeHints()")   // offscreen
            p.width = p.minimumWidth
            tryVerify(() => ekran.width === 960)
            verify(!baslik.truncated && baslik.width > 200, "en küçük pencerede başlığa yer kalmadı: " + baslik.width)
            p.minimumWidth = 0   // en küçük pencere (960) "Sözler"e yetiyor: daraltılmış çubuk ("Sözlükte ara" düğmesiyle 652'ye dek sığar)
            p.width = 660
            tryCompare(ekran, "tekEtiketli", false)
            verify(!bul(g, "gostergeYazisi").visible)
            verify(bul(g, "gostergeSimgesi").visible)
            compare(g.width, g.darGenislik)
            compare(g.Accessible.name, "Anytype bağlı, eşitli")
            verify(!baslik.truncated, "başlık kısaldı")
            p.width = 1440
            tryCompare(ekran, "tekEtiketli", true)
            verify(bul(g, "gostergeYazisi").visible)
        } finally {
            Ayarlar.ciftSayfa = eskiCift
            p.width = 1440
            ignoreWarning("This plugin does not support propagateSizeHints()")
            p.minimumWidth = 960
            p.destroy()
        }
    }

    // A2A-37: kaydetmeyen kipte (Okur öbür cihazda açık) kart bekleyen değişiklik ya da duran aktarım varken de "Eşitleniyor…",
    // "aktarılıyor" demez; çıkış beklemesi "Gönderiliyor" demez.
    function test_kaydetmeyen_kipte_gonderiliyor_denmez() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        AnytypeSinama.bekleyenAyarla(2, 0)
        AnytypeSinama.aktarimAyarla(3, 12)
        AnytypeSinama.oturumAyarla("kaydetmiyor", "Ofis Mac")
        const p = pencereAc()
        try {
            const [b, pencere] = cikisPenceresiniAc(p)
            tryCompare(bul(b, "anytypeNoktasi"), "durum", "bekliyor")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Kaydedilmiyor · Okur Ofis Mac cihazında açık")
            verify(!bul(b, "anytypeAktarimi").visible)
            AnytypeSinama.oturumAyarla("kaydetmiyor", "")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Kaydedilmiyor · Okur başka bir cihazında açık")
            tikla(bul(pencere, "anytypeCikisBekleDugmesi"))
            AnytypeSinama.cikisBeklemesiAyarla(true, 2)
            tryCompare(bul(pencere, "anytypeCikisBeklemeMetni"), "text",
                       "Okur şu an başka bir cihazında açık — 2 değişiklik kaldı. Orada kapanınca gönderilip hesaptan çıkılacak.")
            AnytypeSinama.oturumAyarla("serbest", "")
            tryCompare(bul(pencere, "anytypeCikisBeklemeMetni"), "text", "Gönderiliyor — 2 değişiklik kaldı. Bitince hesaptan çıkılacak.")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Eşitleniyor…")
            verify(bul(b, "anytypeAktarimi").visible)
            // Alanın ilk eşitlemesini bekleyen aktarım ilerleme söylemez: kalır.
            AnytypeSinama.aktarimAyarla(0, 0)
            AnytypeSinama.beklemeAyarla(1)
            AnytypeSinama.oturumAyarla("kaydetmiyor", "Ofis Mac")
            verify(bul(b, "anytypeAktarimi").visible)
            compare(bul(b, "anytypeAktarimMetni").text, "Anytype hesabın eşitleniyor; aktarım sonra başlayacak")
        } finally { p.destroy() }
    }

    function test_ayarlar_anytype_durumu_ve_cikis_onayi() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)   // geçiş bitmeden tıklanamaz
            const b = bul(p.contentItem, "anytypeBolumu")
            compare(bul(b, "anytypeDurumMetni").text, "Eşitli")
            compare(bul(b, "anytypeLisansSatiri").text,
                    "Anytype motoru: anytype-heart 0.51.15 · Any Source Available License 1.0")
            // M-4: ayraç yalnız iki parça tek satırdayken; satır kırılınca sonda "·" sarkmaz.
            const lisans = bul(b, "anytypeLisansSatiri")
            const ayrac = bul(b, "anytypeLisansAyraci")
            lisans.width = 1200
            tryVerify(() => lisans.tekSatir && ayrac.visible)
            lisans.width = 240
            tryVerify(() => !lisans.tekSatir && !ayrac.visible)
            verify(lisans.height > 30)   // iki satır
            lisans.width = Qt.binding(() => lisans.parent.width)
            tryVerify(() => ayrac.visible === lisans.tekSatir)
            AnytypeSinama.durumAyarla(esitleniyor, true, true, "0.51.15")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Eşitleniyor…")
            AnytypeSinama.durumAyarla(hata, true, true, "0.51.15")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Anytype'a bağlanılamıyor")
            tikla(bul(b, "anytypeYenidenDeneDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["yenidenDene"])
            AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")

            tikla(bul(b, "anytypeCikisDugmesi"))
            const pencere = bul(p.contentItem, "anytypeCikisPenceresi") || bul(b, "anytypeCikisPenceresi")
            verify(pencere)
            tryCompare(pencere, "opened", true)
            compare(bul(pencere, "anytypeCikisMetni").text,
                    "Okur bu bilgisayarda Anytype hesabından çıkacak. Anytype'taki sayfaların silinmez; "
                    + "Okur'un kendi notları da silinmez.")
            // Onaydan önce çıkış çağrısı yok (pencere açılırken yalnız yüklenmemiş nesneler yoklanır, K41).
            compare(AnytypeSinama.cagrilar(), ["yenidenDene", "yuklenmemisiYokla"])
            // I4: yanıt gelene dek düğme soluk; servis "yüklenmemiş yok" deyince basılır.
            verify(!bul(pencere, "anytypeCikisOnayDugmesi").enabled)
            AnytypeSinama.yuklenmemisAyarla(0)
            tryVerify(() => bul(pencere, "anytypeCikisOnayDugmesi").enabled)
            tikla(bul(pencere, "anytypeCikisOnayDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["yenidenDene", "yuklenmemisiYokla", "cikis"])
            // Servis çıkışı bitirince (kurulu = false) kapı kurulum ekranını açar.
            AnytypeSinama.durumAyarla(kurulmamis, false, true, "0.51.15")
            kurulumuBekle(p)
            verify(bul(p.contentItem, "ayarlarEkrani") === null)
        } finally { p.destroy() }
    }

    // I1: çıkış penceresi Anytype'a henüz gitmemiş değişiklikleri sayısıyla söyler (Okur'da kalır, yeniden girişte gider);
    // çevrimdışıyken bağlanıp çıkmayı önerir.
    function test_cikis_penceresi_bekleyen_degisiklikleri_soyler() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)
            const b = bul(p.contentItem, "anytypeBolumu")
            AnytypeSinama.bekleyenAyarla(3, 0)
            AnytypeSinama.agAyarla(true)
            tikla(bul(b, "anytypeCikisDugmesi"))
            const pencere = bul(p.contentItem, "anytypeCikisPenceresi") || bul(b, "anytypeCikisPenceresi")
            tryCompare(pencere, "opened", true)
            compare(bul(pencere, "anytypeCikisMetni").text,
                    "Okur bu bilgisayarda Anytype hesabından çıkacak. Anytype'taki sayfaların silinmez; "
                    + "Okur'un kendi notları da silinmez.")
            compare(bul(pencere, "anytypeCikisBekleyen").text,
                    "Anytype'a henüz gitmemiş 3 değişiklik Okur'da kalır; hesabına yeniden girdiğinde gönderilir.")
            verify(bul(pencere, "anytypeCikisBekleyen").visible)
            compare(bul(pencere, "anytypeCikisCevrimdisi").text,
                    "Anytype şu an çevrimdışı. Son değişikliklerin henüz Anytype'a ulaşmamış olabilir; bağlanıp eşitlendikten sonra çıkman daha güvenli.")
            verify(bul(pencere, "anytypeCikisCevrimdisi").visible)
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
            tryCompare(pencere, "visible", false)   // kapanış geçişi bitsin: örtü düğmeye basışı yutmasın
            AnytypeSinama.bekleyenAyarla(0, 0)
            AnytypeSinama.agAyarla(false)
            tikla(bul(b, "anytypeCikisDugmesi"))
            tryCompare(pencere, "opened", true)
            verify(!bul(pencere, "anytypeCikisBekleyen").visible)
            verify(!bul(pencere, "anytypeCikisCevrimdisi").visible)
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
        } finally { p.destroy() }
    }

    // K41 (Aşama 2 Görev 1, Step 0d; P48): çevrimiçiyken de Okur'un yazdığı ama motorun ağa henüz yüklemediği nesne varsa
    // (alanın pending_object_count'u) ya da gönderilmeyi bekleyen değişiklik varsa çıkış penceresi kırmızıyla uyarır. Pencere
    // açılırken yüklenmemiş nesne servise yeniden sorulur.
    function test_cikis_uyarisi_yuklenmemis_nesnede() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)
            const b = bul(p.contentItem, "anytypeBolumu")
            const uyari = "Anytype bu bilgisayardaki 2 değişikliği henüz yüklemedi; çıkarsan bunlar silinir. Gönderilmesini "
                    + "bekleyip çıkman daha güvenli."
            tikla(bul(b, "anytypeCikisDugmesi"))
            const pencere = bul(p.contentItem, "anytypeCikisPenceresi") || bul(b, "anytypeCikisPenceresi")
            tryCompare(pencere, "opened", true)
            verify(AnytypeSinama.cagrilar().indexOf("yuklenmemisiYokla") >= 0)
            // I4: servisin yanıtı gelene dek "denetleniyor", onay düğmesi soluk.
            const denetleniyor = bul(pencere, "anytypeCikisDenetleniyor")
            verify(denetleniyor.visible)
            compare(denetleniyor.text, "Eşitleme durumu denetleniyor…")
            verify(!bul(pencere, "anytypeCikisOnayDugmesi").enabled)
            AnytypeSinama.yuklenmemisAyarla(2)
            verify(!denetleniyor.visible)
            // P48: yüklenmemiş nesne varken doğrudan çıkış yok: "Gönderilene dek bekle" ya da "Yine de çık".
            verify(!bul(pencere, "anytypeCikisOnayDugmesi").visible)
            verify(bul(pencere, "anytypeCikisBekleDugmesi").visible)
            verify(bul(pencere, "anytypeCikisYineDeDugmesi").visible)
            const satir = bul(pencere, "anytypeCikisYuklenmemis")
            verify(satir.visible)
            compare(satir.text, uyari)
            compare(satir.color, Tema.hata)
            verify(!bul(pencere, "anytypeCikisCevrimdisi").visible)
            verify(!bul(pencere, "anytypeCikisBekleyen").visible)
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
            tryCompare(pencere, "visible", false)
            // Bekleyen değişiklik de aynı uyarıyı verir (yüklenmemiş nesne yokken).
            AnytypeSinama.bekleyenAyarla(1, 0)
            tikla(bul(b, "anytypeCikisDugmesi"))
            tryCompare(pencere, "opened", true)
            AnytypeSinama.yuklenmemisAyarla(0)
            verify(satir.visible)
            compare(satir.text, "Son değişikliklerin henüz Anytype'a ulaşmadı; eşitlenmesini bekleyip çıkman daha güvenli.")
            verify(bul(pencere, "anytypeCikisBekleyen").visible)
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
            tryCompare(pencere, "visible", false)
            // Çevrimdışıyken çevrimdışı uyarısı yeter (iki kırmızı satır olmaz); hiçbir şey beklemiyorsa uyarı yok.
            AnytypeSinama.agAyarla(true)
            tikla(bul(b, "anytypeCikisDugmesi"))
            tryCompare(pencere, "opened", true)
            verify(bul(pencere, "anytypeCikisCevrimdisi").visible)
            verify(!satir.visible)
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
            tryCompare(pencere, "visible", false)
            AnytypeSinama.agAyarla(false)
            AnytypeSinama.bekleyenAyarla(0, 0)
            tikla(bul(b, "anytypeCikisDugmesi"))
            tryCompare(pencere, "opened", true)
            AnytypeSinama.yuklenmemisAyarla(0)
            verify(!satir.visible)
            verify(!bul(pencere, "anytypeCikisDenetlenemedi").visible)
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
            tryCompare(pencere, "visible", false)
            // I4: eşitleme durumu okunamadı (-1) ya da yanıt gelmedi: "yok" sayılmaz, kırmızı "denetlenemedi" uyarısı.
            const denetlenemedi = "Anytype'ın eşitleme durumu denetlenemedi; son değişikliklerin henüz Anytype'a ulaşmamış "
                    + "olabilir. Eşitlenmesini bekleyip çıkman daha güvenli."
            tikla(bul(b, "anytypeCikisDugmesi"))
            tryCompare(pencere, "opened", true)
            AnytypeSinama.yuklenmemisAyarla(-1)
            const okunamadi = bul(pencere, "anytypeCikisDenetlenemedi")
            verify(okunamadi.visible)
            compare(okunamadi.text, denetlenemedi)
            compare(okunamadi.color, Tema.hata)
            verify(!satir.visible)
            verify(bul(pencere, "anytypeCikisBekleDugmesi").visible)   // bilinmiyor: sessiz çıkış yok
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
            tryCompare(pencere, "visible", false)
            tikla(bul(b, "anytypeCikisDugmesi"))   // yanıt hiç gelmez
            tryCompare(pencere, "opened", true)
            verify(!okunamadi.visible)
            tryVerify(() => okunamadi.visible, 6000)
            verify(bul(pencere, "anytypeCikisBekleDugmesi").visible)
            tikla(bul(pencere, "anytypeCikisVazgecDugmesi"))
        } finally { p.destroy() }
    }

    // I3: çalışma sırasındaki hata Ayarlar › Anytype'ta durum satırının altında görünür (Yeniden dene temizler). Sayfası daha
    // yeni bir Okur'la yazılmış kitap varsa durum "Okur'u güncelle" der, "Eşitli" demez.
    function test_ayarlarda_calisma_hatasi_ve_guncelleme() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)
            const b = bul(p.contentItem, "anytypeBolumu")
            const hataSatiri = bul(b, "anytypeSonHata")
            verify(!hataSatiri.visible)
            AnytypeSinama.bekleyenAyarla(0, 0, 1)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Okur'u güncelle")
            AnytypeSinama.bekleyenAyarla(0, 0, 0)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Eşitli")
            AnytypeSinama.durumAyarla(hata, true, true, "0.51.15")
            AnytypeSinama.hataGonder("Anytype motoru art arda çöktü; yeniden başlatılmıyor. Ayarlar'dan yeniden deneyebilirsin.")
            tryCompare(hataSatiri, "visible", true)
            compare(hataSatiri.text, "Anytype motoru art arda çöktü; yeniden başlatılmıyor. Ayarlar'dan yeniden deneyebilirsin.")
            tikla(bul(b, "anytypeYenidenDeneDugmesi"))
            tryCompare(hataSatiri, "visible", false)
        } finally { p.destroy() }
    }

    // Dal düzeltmesi m1 (Aşama 2 Görev 1, Step 0a): sayfası daha yeni bir Okur'la yazılmış kitap varken durum satırı
    // "Okur'u güncelle" der; servisin aynı anlamdaki ret iletisi altındaki kırmızı satırda ikinci kez görünmez. Ret metni
    // "sen" dilinde. Başka bir hata yine görünür; güncelleme gereği kalkınca bayat ret iletisi de kalkar.
    function test_guncelle_iletisi_bir_kez() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)
            const b = bul(p.contentItem, "anytypeBolumu")
            const hataSatiri = bul(b, "anytypeSonHata")
            const ret = "Bu kitabın Anytype sayfası Okur'un daha yeni bir sürümüyle yazılmış; sayfayı güncellemek için Okur'u güncelle."
            compare(AnytypeVekili.guncelleHatasi, ret)
            AnytypeSinama.bekleyenAyarla(0, 0, 1)
            AnytypeSinama.hataGonder(ret)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Okur'u güncelle")
            wait(50)
            verify(!hataSatiri.visible)
            AnytypeSinama.hataGonder("Anytype şu an başka bir işle meşgul; biraz sonra yeniden dene.")
            tryCompare(hataSatiri, "visible", true)
            AnytypeSinama.hataGonder(ret)
            tryCompare(hataSatiri, "visible", false)
            AnytypeSinama.bekleyenAyarla(0, 0, 0)
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Eşitli")
            compare(AnytypeVekili.sonHata, "")
            verify(!hataSatiri.visible)
        } finally { p.destroy() }
    }

    // Görev 4 düzeltme 2 (I-1): kelime şeması alanın eşitlenmesini uzun beklerse Ayarlar bunu kırmızı hata olarak değil, bilgi
    // satırı olarak söyler (son hata satırı boş kalır); şema açılınca satır kalkar.
    function test_kelime_semasi_beklemesi_bilgi_satiri() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)
            const b = bul(p.contentItem, "anytypeBolumu")
            const satir = bul(b, "anytypeKelimeBeklemesi")
            verify(satir !== null)
            verify(!satir.visible)
            AnytypeSinama.kelimeBeklemesiAyarla(true)
            tryCompare(satir, "visible", true)
            compare(satir.text, AnytypeVekili.kelimeBeklemesiMetni)
            verify(satir.text.indexOf("eşitlenmesini bekliyor") >= 0)
            verify(!Qt.colorEqual(satir.color, Tema.hata))
            verify(!bul(b, "anytypeSonHata").visible)
            compare(AnytypeVekili.sonHata, "")
            AnytypeSinama.kelimeBeklemesiAyarla(false)
            tryCompare(satir, "visible", false)
        } finally { p.destroy() }
    }

    // P30: "Kitaplar" alanı beş dakikada bulunamazsa Ayarlar'da başlık, Yeniden bak ve onaylı Yeni alan aç; bağlanılamıyorsa
    // düğme yerine söylenir. Beklerken durum "Eşitli" demez (minor 1). İki alan tek satırla söylenir.
    function test_ayarlar_kitaplar_alani_bulunamadi() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true, "0.51.15")
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
            tryVerify(() => bul(p.contentItem, "anytypeBolumu") !== null && bul(p.contentItem, "anytypeBolumu").visible, 5000)
            tryCompare(bul(p.contentItem, "yigin"), "busy", false)
            const b = bul(p.contentItem, "anytypeBolumu")
            const bolum = bul(b, "anytypeAlanBolumu")
            verify(!bolum.visible)
            verify(!bul(b, "anytypeIkiAlan").visible)
            // Süre dolmadan: yalnız bekleme; düğme yok, "Eşitli" denmez.
            AnytypeSinama.beklemeAyarla(1)
            tryVerify(() => bul(b, "anytypeDurumMetni").text !== "Eşitli")
            verify(!bolum.visible)
            AnytypeSinama.alanAyarla(1, false)
            tryCompare(bolum, "visible", true)
            compare(bul(b, "anytypeAlanBasligi").text, "Kitaplar alanı bulunamadı")
            verify(bul(b, "anytypeYeniAlanDugmesi").visible)
            verify(!bul(b, "anytypeBaglanilamiyor").visible)
            tikla(bul(b, "anytypeYenidenBakDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["alaniYenidenAra"])
            tikla(bul(b, "anytypeYeniAlanDugmesi"))
            const pencere = bul(p.contentItem, "anytypeYeniAlanPenceresi") || bul(b, "anytypeYeniAlanPenceresi")
            tryCompare(pencere, "opened", true)
            compare(bul(pencere, "anytypeYeniAlanMetni").text,
                    "Kitaplar alanın başka bir cihazdaysa ve sonradan gelirse iki alanın olur. Notların silinmez.")
            compare(AnytypeSinama.cagrilar(), ["alaniYenidenAra"])   // onaydan önce alan açılmaz
            tikla(bul(pencere, "anytypeYeniAlanVazgecDugmesi"))
            tryCompare(pencere, "visible", false)   // kapanış geçişi bitti (karartma basışı yutmasın)
            compare(AnytypeSinama.cagrilar(), ["alaniYenidenAra"])
            tikla(bul(b, "anytypeYeniAlanDugmesi"))
            tryCompare(pencere, "opened", true)
            tikla(bul(pencere, "anytypeYeniAlanOnayDugmesi"))
            compare(AnytypeSinama.cagrilar(), ["alaniYenidenAra", "yeniAlanAc"])
            tryCompare(pencere, "opened", false)
            // Görünen alan bağlanamıyor: düğmenin yerinde söylenir, Yeniden bak kalır.
            AnytypeSinama.alanAyarla(2, false)
            tryCompare(bul(b, "anytypeYeniAlanDugmesi"), "visible", false)
            verify(bul(b, "anytypeBaglanilamiyor").visible)
            verify(bul(b, "anytypeYenidenBakDugmesi").visible)
            // Alan indi: bölüm kalkar; iki alan varsa tek satır.
            AnytypeSinama.alanAyarla(0, true)
            AnytypeSinama.beklemeAyarla(0)
            tryCompare(bolum, "visible", false)
            verify(bul(b, "anytypeIkiAlan").visible)
            compare(bul(b, "anytypeIkiAlan").text, "Anytype'ta iki Kitaplar alanı var; Okur birini kullanıyor.")
            tryCompare(bul(b, "anytypeDurumMetni"), "text", "Eşitli")
        } finally { p.destroy() }
    }

    function test_onaylanmamis_ifade_yeniden_acilista_gosterilir() {
        failOnWarning(/.*/)
        // Kelimeler gösterilmiş, onaylanmadan uygulama kapanmış: hesap var (kurulu) ama onay yok.
        AnytypeSinama.durumAyarla(hazir, true, true)
        AnytypeSinama.onayAyarla(false)
        compare(AnytypeSinama.kayitliOnay(), false)   // kalıcı (ayar dosyasında)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tryVerify(() => AnytypeSinama.cagrilar().indexOf("ifadeyiYenidenGoster") >= 0)
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
            AnytypeSinama.ifadeGonder(ifade)   // servis sırdan yeniden yayar
            tryCompare(bul(e, "ifadeKelimesi_0"), "text", "elma")
            compare(bul(e, "devamDugmesi").enabled, false)
            tikla(bul(e, "ifadeOnayKutusu"))
            compare(AnytypeSinama.kayitliOnay(), true)
            tikla(bul(e, "devamDugmesi"))
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
        } finally { p.destroy() }
    }

    function test_yeni_ifade_gelince_onay_bayragi_kalici_duser() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        compare(AnytypeSinama.kayitliOnay(), true)
        AnytypeSinama.ifadeGonder(ifade)
        compare(AnytypeSinama.kayitliOnay(), false)
        AnytypeSinama.onayAyarla(true)
        compare(AnytypeSinama.kayitliOnay(), true)
    }

    function test_ifadeyi_kendisi_girince_onayli_sayilir() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        AnytypeSinama.onayAyarla(false)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "hesabimlaGirDugmesi"))
            tryVerify(() => bul(e, "kelimeKutusu_0") !== null)
            bul(e, "kelimeKutusu_0").text = ifade
            tryCompare(bul(e, "girDugmesi"), "enabled", true)
            tikla(bul(e, "girDugmesi"))
            compare(AnytypeSinama.kayitliOnay(), true)
        } finally { p.destroy() }
    }

    function test_kurulum_bitince_onceki_hedefe_donulur() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(hazir, true, true)
        const p = pencereAc()
        try {
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            // Kapı kapanırken ekranda olan hedef (anytypeHedefi bildiren herhangi bir ekran) hatırlanır.
            const deneme = Qt.createQmlObject('import QtQuick; QtObject { property Component c: Component { Item { objectName: "hedefDeneme"; property var anytypeHedefi: ({ ekran: null }) } } }', sinama).c
            verify(deneme)
            Gezgin.kok(deneme)
            tryVerify(() => bul(p.contentItem, "hedefDeneme") !== null)
            bul(p.contentItem, "hedefDeneme").anytypeHedefi = { ekran: deneme, ozellikler: {} }
            AnytypeSinama.durumAyarla(kurulmamis, false, true)
            const e = kurulumuBekle(p)
            tikla(bul(e, "yeniHesapDugmesi"))
            AnytypeSinama.durumAyarla(hazir, true, true)
            AnytypeSinama.ifadeGonder(ifade)
            tryCompare(bul(e, "ifadeKelimesi_0"), "text", "elma")
            tikla(bul(e, "ifadeOnayKutusu"))
            tikla(bul(e, "devamDugmesi"))
            tryVerify(() => bul(p.contentItem, "hedefDeneme") !== null, 5000)
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
        } finally { p.destroy() }
    }

    function test_on_ikiden_fazla_kelime_yapistirilirsa_doldurulmaz() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "hesabimlaGirDugmesi"))
            tryVerify(() => bul(e, "kelimeKutusu_0") !== null)
            bul(e, "kelimeKutusu_0").text = ifade + " fazla"
            tryCompare(bul(e, "hataMetni"), "text", "12 kelime bekleniyordu, 13 kelime yapıştırıldı.")
            compare(bul(e, "kelimeKutusu_0").text, "")
            compare(bul(e, "kelimeKutusu_11").text, "")
            compare(bul(e, "girDugmesi").enabled, false)
        } finally { p.destroy() }
    }

    function test_uzayan_hazirlikta_cikis_yollari_sunulur() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            e.uzunSureMs = 150
            tikla(bul(e, "hesabimlaGirDugmesi"))
            tryVerify(() => bul(e, "kelimeKutusu_0") !== null)
            bul(e, "kelimeKutusu_0").text = ifade
            tryCompare(bul(e, "girDugmesi"), "enabled", true)
            tikla(bul(e, "girDugmesi"))
            AnytypeSinama.durumAyarla(baslatiliyor, false, true)
            tryCompare(bul(e, "ilkGirisMetni"), "visible", true)
            compare(bul(e, "ilkGirisMetni").text, "İlk giriş, internetine göre birkaç dakika sürebilir.")
            tryCompare(bul(e, "bekleGeriDugmesi"), "visible", true)
            compare(bul(e, "uzunSureMetni").visible, false)   // girişte uzun sürmesi beklenir
            compare(bul(e, "bekleYenidenDeneDugmesi").visible, false)
            tikla(bul(e, "bekleGeriDugmesi"))
            compare(AnytypeSinama.cagrilar().slice(-1)[0], "kurulumuBirak")   // on dakika arkada sürmesin
            tryVerify(() => bul(e, "hesabimlaGirDugmesi") !== null)
            // Hesap varken (kurulu) yeniden dene ve hesaptan çık sunulur.
            AnytypeSinama.durumAyarla(kurulmamis, false, true)
            AnytypeSinama.durumAyarla(baslatiliyor, true, true)
            tryCompare(bul(e, "uzunSureMetni"), "visible", true)
            compare(bul(e, "bekleYenidenDeneDugmesi").visible, true)
            compare(bul(e, "bekleCikisDugmesi").visible, true)
            tikla(bul(e, "bekleYenidenDeneDugmesi"))
            compare(AnytypeSinama.cagrilar().slice(-1)[0], "yenidenDene")
        } finally { p.destroy() }
    }

    function test_kurulum_gec_belli_olursa_bekleme_yazisi_cikar() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, false)
        const p = pencereAc({ anytypeBeklemeMs: 150 })
        try {
            tryVerify(() => bul(p.contentItem, "anytypeBeklemeYazisi").visible, 3000)
            compare(bul(p.contentItem, "anytypeBeklemeYazisi").text, "Anytype hazırlanıyor…")
            AnytypeSinama.durumAyarla(kurulmamis, false, true)
            kurulumuBekle(p)
            verify(!bul(p.contentItem, "anytypeBeklemeYazisi").visible)
        } finally { p.destroy() }
    }

    function test_kapi_ikinci_kez_de_acilir_ve_bagli_pencereler_acilir() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            let e = kurulumuBekle(p)
            verify(p.anytypeKurulumda)
            tikla(bul(e, "yeniHesapDugmesi"))
            AnytypeSinama.durumAyarla(hazir, true, true)
            AnytypeSinama.ifadeGonder(ifade)
            tryCompare(bul(e, "ifadeKelimesi_0"), "text", "elma")
            tikla(bul(e, "ifadeOnayKutusu"))
            tikla(bul(e, "devamDugmesi"))
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            // Kapı kapandı: bağlı değil, hesap/sözlük bildirimleri açılabilir.
            tryCompare(p, "anytypeKurulumda", false)
            verify(p.anytypeKurulumEkrani === null)
            // İkinci kapı (Ayarlar › Hesaptan çık gibi): kurulu false -> kurulum yeniden açılır.
            AnytypeSinama.durumAyarla(kurulmamis, false, true)
            e = kurulumuBekle(p)
            verify(p.anytypeKurulumda)
            tikla(bul(e, "hesabimlaGirDugmesi"))
            tryVerify(() => bul(e, "kelimeKutusu_0") !== null)
            bul(e, "kelimeKutusu_0").text = ifade
            tryCompare(bul(e, "girDugmesi"), "enabled", true)
            tikla(bul(e, "girDugmesi"))
            AnytypeSinama.durumAyarla(hazir, true, true)
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
            tryCompare(p, "anytypeKurulumda", false)
        } finally { p.destroy() }
    }

    function test_hesap_olusturulurken_onay_bayragi_hemen_duser() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        compare(AnytypeSinama.kayitliOnay(), true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "yeniHesapDugmesi"))
            // Henüz ifade gelmedi; ama hesap oluşurken uygulama çökerse kelimeler yeniden gösterilsin.
            compare(AnytypeSinama.kayitliOnay(), false)
        } finally { p.destroy() }
    }

    // hesapOlustur sonrası hata, ifade gelmeden (kurulu, Hata); Yeniden dene -> Hazır.
    function test_hata_sonrasi_hazir_olunca_onayliysa_kapanir() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "yeniHesapDugmesi"))
            AnytypeSinama.durumAyarla(hata, true, true)
            AnytypeSinama.hataGonder("Anytype hazırlanamadı.")
            tryVerify(() => bul(e, "yenidenDeneDugmesi") !== null)
            tikla(bul(e, "yenidenDeneDugmesi"))
            AnytypeSinama.onayAyarla(true)   // ifade zaten onaylanmış
            AnytypeSinama.durumAyarla(baslatiliyor, true, true)
            AnytypeSinama.durumAyarla(hazir, true, true)
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
        } finally { p.destroy() }
    }

    function test_hata_sonrasi_hazir_olunca_onaysizsa_kelimeler_gosterilir() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            tikla(bul(e, "yeniHesapDugmesi"))   // onay bayrağı düştü
            AnytypeSinama.durumAyarla(hata, true, true)
            AnytypeSinama.hataGonder("Anytype hazırlanamadı.")
            tryVerify(() => bul(e, "yenidenDeneDugmesi") !== null)
            tikla(bul(e, "yenidenDeneDugmesi"))
            AnytypeSinama.durumAyarla(hazir, true, true)
            tryVerify(() => AnytypeSinama.cagrilar().indexOf("ifadeyiYenidenGoster") >= 0)
            verify(bul(p.contentItem, "kutuphaneEkrani") === null)
            AnytypeSinama.ifadeGonder(ifade)
            tryCompare(bul(e, "ifadeKelimesi_0"), "text", "elma")
        } finally { p.destroy() }
    }

    function test_geri_dedikten_sonra_hazir_olunca_kapanir() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            e.uzunSureMs = 150
            tikla(bul(e, "hesabimlaGirDugmesi"))
            tryVerify(() => bul(e, "kelimeKutusu_0") !== null)
            bul(e, "kelimeKutusu_0").text = ifade
            tryCompare(bul(e, "girDugmesi"), "enabled", true)
            tikla(bul(e, "girDugmesi"))
            AnytypeSinama.durumAyarla(baslatiliyor, false, true)
            tryCompare(bul(e, "bekleGeriDugmesi"), "visible", true)
            tikla(bul(e, "bekleGeriDugmesi"))
            tryVerify(() => bul(e, "hesabimlaGirDugmesi") !== null)
            AnytypeSinama.durumAyarla(hazir, true, true)   // giriş sonunda başardı
            tryVerify(() => bul(p.contentItem, "kutuphaneEkrani") !== null, 5000)
        } finally { p.destroy() }
    }

    // Eski ekranın yok oluşu, ikinci kapı yeni ekranı atadıktan sonra gelirse yeni başvuruyu silmemeli.
    function test_eski_ekranin_yok_olusu_yeni_basvuruyu_silmez() {
        failOnWarning(/.*/)
        AnytypeSinama.durumAyarla(kurulmamis, false, true)
        const p = pencereAc()
        try {
            const e = kurulumuBekle(p)
            verify(p.anytypeKurulumEkrani === e)
            const yeniEkran = Qt.createQmlObject('import QtQuick; Item {}', p)
            p.anytypeKurulumEkrani = yeniEkran      // ikinci kapı atadı
            e.yokOluyor()                           // birinci ekranın gecikmiş yok oluşu
            verify(p.anytypeKurulumEkrani === yeniEkran)
            verify(p.anytypeKurulumda)
        } finally { p.destroy() }
    }
}
