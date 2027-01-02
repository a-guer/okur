import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Sözlükte elle arama: okuma ekranının kutusu (Ctrl+K) gerçek okuma ekranında, sahte sözlük sunucusuyla.
TestCase {
    id: sinama
    name: "SozlukAramaKutusu"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    StackView {
        id: yigin
        anchors.fill: parent
    }

    function init() {
        failOnWarning(/TypeError|ReferenceError|Binding loop/)
        Ayarlar.ciftSayfa = false
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        yigin.clear()
        Sinama.sifirla()
    }
    function cleanup() {
        Ayarlar.sozlukKapali = false
        Ayarlar.ciftSayfa = false
        yigin.clear()
    }

    function okumaAc() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.kok("Okuma", { kitap: "herkul:risale:sozler" })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir, 10000)
        tryVerify(() => !yigin.busy)
        ekran.forceActiveFocus()
        return ekran
    }
    function kutuAc(ekran) {
        keyClick(Qt.Key_K, Qt.ControlModifier)
        const kutu = findChild(ekran, "sozlukAramaKutusu")
        tryVerify(() => kutu.opened)
        return kutu
    }
    function yaz(metin) {
        for (const h of metin)
            keyClick(h)
    }
    function oge(kutu, ad) { return findChild(kutu.contentItem, ad) }

    function test_ctrl_k_acar_enter_ilkini_acar() {
        const ekran = okumaAc()
        const sira = ekran.okuyucu.sira
        const kutu = kutuAc(ekran)
        verify(oge(kutu, "sozlukAramaAlani").activeFocus)
        compare(oge(kutu, "sozlukAramaAlani").yerTutucu, "Sözlükte ara")
        yaz("or nv")   // boşluk, n ve v sayfanın tuşlarıdır: kutuda yalnız harf
        compare(kutu.arama.metin, "or nv")
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Left)
        compare(ekran.okuyucu.sira, sira)
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        compare(oge(kutu, "oneriBasligi").text, "ÖRNEK")
        compare(oge(kutu, "oneriKaynagi").text, "KUBBEALTI")
        compare(kutu.secili, -1)
        const bakis = Sinama.istekSayisi("/v1/bak")
        keyClick(Qt.Key_Return)
        const bp = findChild(ekran, "buyukPencere")
        tryVerify(() => bp.opened && !kutu.visible)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        compare(bp.madde.maddeId, "102")
        compare(bp.madde.site, "kubbealti")
        compare(Sinama.istekSayisi("/v1/bak"), bakis)   // kelime yeniden sorulmaz
        compare(SozlukVekili.acilisSayisi("kubbealti", "102"), 1)
        // Pencere klavyeyi aldı; kapanınca sayfa.
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        tryVerify(() => ekran.activeFocus)
        keyClick(Qt.Key_Right)
        tryCompare(ekran.okuyucu, "sira", sira + 1)
        // Yazılan harf saklanmaz.
        kutuAc(ekran)
        compare(kutu.arama.metin, "")
        compare(kutu.arama.durum, "bos")
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        tryVerify(() => ekran.activeFocus)
        verify(yigin.currentItem === ekran)   // Esc yalnız kutuyu kapattı
    }

    function test_oklarla_secim() {
        Sinama.oneriDurumu = "cok"
        const ekran = okumaAc()
        const kutu = kutuAc(ekran)
        yaz("or")
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        keyClick(Qt.Key_Up)
        compare(kutu.secili, -1)
        for (let i = 0; i < 25; ++i)
            keyClick(Qt.Key_Down)
        compare(kutu.secili, 19)
        // Seçilen satır görünür alandadır ve kutu pencereye sığar.
        const kaydirma = oge(kutu, "sozlukAramaKaydirma")
        const son = oge(kutu, "sozlukOnerisi19")
        const y = son.mapToItem(kaydirma, 0, 0).y
        verify(y >= -0.5 && y + son.height <= kaydirma.height + 0.5, "y " + y)
        verify(kutu.y + kutu.height <= sinama.height)
        keyClick(Qt.Key_Up)
        compare(kutu.secili, 18)
        keyClick(Qt.Key_Return)
        const bp = findChild(ekran, "buyukPencere")
        tryVerify(() => bp.opened)
        compare(bp.madde.maddeId, "19")
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        // Fareyle; yeni harf seçimi bırakır.
        kutuAc(ekran)
        yaz("or")
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        keyClick(Qt.Key_Down)
        keyClick("n")
        compare(kutu.secili, -1)
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        mouseClick(oge(kutu, "sozlukOnerisi2"))
        tryVerify(() => bp.opened)
        compare(bp.madde.site, "tdv")
        keyClick(Qt.Key_Escape)
    }

    // Sonuç gelmeden basılan Enter, gelince ilkini açar; arada harf yazılırsa ya da kutu kapanırsa açmaz.
    function test_erken_enter() {
        Sinama.oneriGecikmesi = 500
        const ekran = okumaAc()
        const kutu = kutuAc(ekran)
        const bp = findChild(ekran, "buyukPencere")
        yaz("or")
        compare(oge(kutu, "sozlukAramaIletisi").text, "Aranıyor…")
        keyClick(Qt.Key_Return)
        yaz("n")
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        verify(!bp.visible)
        yaz("e")
        keyClick(Qt.Key_Return)
        tryVerify(() => bp.opened, 5000)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        kutuAc(ekran)
        yaz("or")
        keyClick(Qt.Key_Return)
        keyClick(Qt.Key_Escape)
        wait(900)
        verify(!bp.visible && !kutu.visible)
    }

    function test_iletiler() {
        Sinama.oneriDurumu = "yok"
        const ekran = okumaAc()
        const kutu = kutuAc(ekran)
        yaz("zz")
        tryCompare(kutu.arama, "durum", "yok", 5000)
        compare(oge(kutu, "sozlukAramaIletisi").text, "Sözlükte bu harflerle başlayan madde yok.")
        verify(!oge(kutu, "sozlukAramaYenidenDene").visible)
        Sinama.oneriDurumu = "hata"
        yaz("z")
        tryCompare(kutu.arama, "durum", "hata", 5000)
        compare(oge(kutu, "sozlukAramaIletisi").text, "Sözlüğe ulaşılamadı.")
        const dugme = oge(kutu, "sozlukAramaYenidenDene")
        verify(dugme.visible)
        compare(dugme.text, "Yeniden dene")
        Sinama.oneriDurumu = ""
        wait(50)
        mouseClick(dugme)
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        Ayarlar.sozlukKapali = true
        tryCompare(kutu.arama, "durum", "hata", 5000)
        compare(dugme.text, "Sözlüğü aç")
        const n = Sinama.istekSayisi("/v1/oneri")
        yaz("z")
        tryCompare(kutu.arama, "durum", "hata", 5000)
        compare(Sinama.istekSayisi("/v1/oneri"), n)
        wait(50)
        mouseClick(dugme)
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        verify(!Ayarlar.sozlukKapali)
        keyClick(Qt.Key_Escape)
    }

    // Kelimeler ekranı: kayıt yokken de kutudan sözlüğe bakılır; açılan madde sayılır.
    function test_kelimeler_ekraninda() {
        Gezgin.kok("Kelimeler")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kelimelerEkrani", 5000)
        tryVerify(() => !yigin.busy)
        const ekran = yigin.currentItem
        const alan = findChild(ekran, "kelimeAramasi")
        const bolum = findChild(ekran, "sozlukteBolumu")
        verify(!bolum.visible)
        alan.forceActiveFocus()
        yaz("ornek")
        tryVerify(() => findChild(bolum, "sozlukOnerisi1") !== null, 5000)
        verify(bolum.visible)
        compare(findChild(bolum, "sozlukteBasligi").text, "Sözlükte")
        const bos = findChild(ekran, "bosMetin")
        verify(bos.visible)
        const baslik = findChild(bolum, "sozlukteBasligi")
        verify(baslik.mapToItem(ekran, 0, 0).y >= bos.mapToItem(ekran, 0, bos.height).y)
        keyClick(Qt.Key_Down)
        verify(findChild(bolum, "sozlukOnerisi0").activeFocus)
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Return)
        const bp = findChild(ekran, "buyukPencere")
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        compare(bp.madde.maddeId, "ihlas")
        compare(SozlukVekili.acilisSayisi("tdv", "ihlas"), 1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        alan.metin = ""
        verify(!bolum.visible)
    }

    function test_dugme_tek_ve_cift_sayfada_data() { return [{ tag: "tek", cift: false }, { tag: "cift", cift: true }] }
    function test_dugme_tek_ve_cift_sayfada(veri) {
        Ayarlar.ciftSayfa = veri.cift
        const ekran = okumaAc()
        const dugme = findChild(ekran, veri.cift ? "ciftSozlukteAraDugmesi" : "sozlukteAraDugmesi")
        verify(dugme.visible)
        compare(dugme.Accessible.name, "Kelime ara ya da soru sor")
        mouseClick(dugme)
        const kutu = findChild(ekran, "sozlukAramaKutusu")
        tryVerify(() => kutu.opened)
        verify(oge(kutu, "sozlukAramaAlani").activeFocus)
        mouseClick(oge(kutu, "sozlukAramaKapat"))
        tryVerify(() => !kutu.visible)
        tryVerify(() => ekran.activeFocus)
    }

    // ---- Soru (tasarım 2027-01-02) ----

    function soruAc(durum) {
        Sinama.soruDurumu = durum
        Sinama.soruGenel = true
        ilk = Sinama.istekSayisi("/v1/tdv-sor")
    }
    property int ilk: 0
    function sorulan() { return Sinama.istekSayisi("/v1/tdv-sor") - ilk }
    function soruKutusu(ekran) {
        const kutu = kutuAc(ekran)
        tryVerify(() => oge(kutu, "kutuSorDugmesi").visible, 5000)
        return kutu
    }
    function maddeHazir(bp, kimlik) {
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        compare(bp.madde.maddeId, kimlik)
    }

    // Maddesiz soruyu bilmeyen sunucuda kutu yalnız öneri verir; Enter soruya benzeyen yazıyı da göndermez.
    function test_eski_sunucuda_sorulmaz() {
        soruAc("baska")
        Sinama.soruGenel = false
        Sinama.oneriDurumu = "yok"
        const ekran = okumaAc()
        const kutu = kutuAc(ekran)
        tryVerify(() => SozlukVekili.tdvSorVar, 5000)
        verify(!oge(kutu, "kutuSorDugmesi").visible)
        compare(oge(kutu, "sozlukAramaAlani").yerTutucu, "Sözlükte ara")
        yaz("kim acar?")
        keyClick(Qt.Key_Return)
        tryCompare(kutu.arama, "durum", "yok", 5000)
        compare(oge(kutu, "sozlukAramaIletisi").text, "Sözlükte bu harflerle başlayan madde yok.")
        keyClick(Qt.Key_Return)
        wait(200)
        compare(sorulan(), 0)
        compare(kutu.soruDurumu, "bos")
        keyClick(Qt.Key_Escape)
    }

    Component {
        id: asilPencere
        ApplicationWindow {
            readonly property alias yigin: yigini
            readonly property alias tuslar: tusOlaylari
            width: 1440
            height: 900
            visible: true
            StackView {
                id: yigini
                anchors.fill: parent
            }
            Item {
                TestEvent { id: tusOlaylari }
            }
        }
    }
    Component {
        id: bosEkran
        Item {}
    }

    // Soru → cevabın ilk maddesi kendiliğinden açılır, yeri vurguludur; kapanınca kutu, soru ve yerler durur. Esc sırayla madde, kutu;
    // kitaptan çıkılmaz, kalınan yer değişmez (programın asıl penceresi gibi ApplicationWindow'da: Qt 6.12'de odak orada başkadır).
    function test_soru_cevabi_acilir_kutu_durur() {
        soruAc("baska")
        Sinama.soruGecikmesi = 300
        Varlik.kulliyatGerek(sinama)
        const pencere = createTemporaryObject(asilPencere, null)
        tryVerify(() => pencere.active)
        const tus = (k, d) => pencere.tuslar.keyClick(k, d || Qt.NoModifier, -1)
        Gezgin.yigin = pencere.yigin
        Gezgin.kok(bosEkran)
        Gezgin.ac("Okuma", { kitap: "herkul:risale:sozler" })
        tryVerify(() => pencere.yigin.depth === 2 && !pencere.yigin.busy, 5000)
        const ekran = pencere.yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir && ekran.activeFocus, 10000)
        const yer = [ekran.okuyucu.sira, ekran.okuyucu.kaydirma]
        const kutu = findChild(ekran, "sozlukAramaKutusu"), bp = findChild(ekran, "buyukPencere")
        tus(Qt.Key_K, Qt.ControlModifier)
        tryVerify(() => kutu.opened)
        const sor = oge(kutu, "kutuSorDugmesi")
        tryVerify(() => sor.visible, 5000)
        compare(oge(kutu, "sozlukAramaAlani").yerTutucu, "Kelime ara ya da soru sor")
        verify(!sor.enabled)
        for (const h of "kim secer?")
            pencere.tuslar.keyClickChar(h, Qt.NoModifier, -1)
        verify(sor.enabled && sor.birincil)
        compare(sorulan(), 0)   // yazmakla sorulmaz
        tus(Qt.Key_Return)
        compare(kutu.soruDurumu, "soruluyor")
        verify(!sor.enabled)
        verify(oge(kutu, "kutuIlerlemesi").visible)
        compare(oge(kutu, "kutuSoruIletisi").text, "Aranıyor…")
        compare(oge(kutu, "kutuSoruEylemi").text, "Vazgeç")
        maddeHazir(bp, "degirmen")
        compare(sorulan(), 1)
        compare(Sinama.sonSoru().soru, "kim secer?")
        compare(Sinama.sonSoru().slug, undefined)
        tryVerify(() => bp.soru.vurgu.oge !== undefined)
        compare(bp.soru.ileti, "Cevap bu bölümde")
        compare(SozlukVekili.acilisSayisi("tdv", "degirmen"), 0)   // okur açmadı
        verify(kutu.visible)
        tryVerify(() => bp.activeFocus)
        tus(Qt.Key_Right)
        tus(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        verify(kutu.visible)
        const alan = oge(kutu, "sozlukAramaAlani")
        tryVerify(() => alan.activeFocus)
        compare(alan.metin, "kim secer?")
        compare(oge(kutu, "kutuSoruIletisi").text, "Cevap burada:")
        compare(kutu.satirSayisi, 3)
        compare(findChild(oge(kutu, "cevapYeri0"), "cevapMaddesi").text, "DEĞİRMEN · Seçimi")
        compare(findChild(oge(kutu, "cevapYeri1"), "cevapAlintisi").text, "Irmak kıyısında oturanlar değirmencilerini kendileri seçer.")
        verify(!sor.birincil)
        // Öbür yerler klavyeyle ve fareyle; aynı soru yeniden sorulmaz.
        tus(Qt.Key_Down)
        tus(Qt.Key_Down)
        compare(kutu.secili, 1)
        tus(Qt.Key_Return)
        maddeHazir(bp, "ornek-irmak")
        tus(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        tryVerify(() => alan.activeFocus)
        pencere.tuslar.mouseClick(oge(kutu, "cevapYeri2"), 40, 20, Qt.LeftButton, Qt.NoModifier, -1)
        maddeHazir(bp, "ornek-tasci")
        tus(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        tryVerify(() => alan.activeFocus)
        compare(sorulan(), 1)
        compare(pencere.yigin.depth, 2)
        tus(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        compare(pencere.yigin.depth, 2)
        tryVerify(() => ekran.activeFocus)
        compare([ekran.okuyucu.sira, ekran.okuyucu.kaydirma], yer)
        // Yeniden açılan kutu boştur.
        tus(Qt.Key_K, Qt.ControlModifier)
        tryVerify(() => kutu.opened)
        compare([alan.metin, kutu.soruDurumu, kutu.satirSayisi], ["", "bos", 0])
        pencere.yigin.clear()
        pencere.close()
        Gezgin.yigin = yigin
        sinama.Window.window.requestActivate()   // sonraki sınamaların kısayolları etkin pencere ister
        tryCompare(sinama.Window.window, "active", true)
    }

    // Kutu kapanınca, yazı değişince ya da vazgeçilince gelen cevap hiçbir şey açmaz.
    function test_gec_cevap_acmaz_data() { return [{ tag: "kapandi" }, { tag: "yazildi" }, { tag: "vazgecildi" }] }
    function test_gec_cevap_acmaz(veri) {
        soruAc("baska")
        Sinama.soruGecikmesi = 400
        const ekran = okumaAc()
        const kutu = soruKutusu(ekran), bp = findChild(ekran, "buyukPencere")
        yaz("kim secer?")
        keyClick(Qt.Key_Return)
        compare(kutu.soruDurumu, "soruluyor")
        waitForRendering(kutu.contentItem)
        if (veri.tag === "kapandi")
            keyClick(Qt.Key_Escape)
        else if (veri.tag === "yazildi")
            keyClick(Qt.Key_Backspace)
        else
            mouseClick(oge(kutu, "kutuSoruEylemi"))
        compare(kutu.soruDurumu, "bos")
        wait(800)
        compare(sorulan(), 1)
        verify(!bp.visible)
        compare(kutu.soruDurumu, "bos")
        compare(kutu.visible, veri.tag !== "kapandi")
        if (kutu.visible) {
            verify(oge(kutu, "sozlukAramaAlani").activeFocus)
            keyClick(Qt.Key_Escape)
        }
    }

    // Kelime yazıp Enter'a basmak soru hakkı yemez: öneri açılır, öneriler henüz gelmediyse beklenir. Yalnız öyle başlayan madde
    // yoksa ya da yazı başlık olamayacak kadar uzunsa sorulur.
    function test_kelimede_enter_sormaz() {
        soruAc("baska")
        Sinama.oneriGecikmesi = 300
        const ekran = okumaAc()
        const kutu = soruKutusu(ekran), bp = findChild(ekran, "buyukPencere"), sor = oge(kutu, "kutuSorDugmesi")
        yaz("or")
        verify(sor.enabled && !sor.birincil)
        keyClick(Qt.Key_Return)
        tryVerify(() => bp.opened && !kutu.visible, 5000)
        compare(bp.madde.maddeId, "102")
        compare(sorulan(), 0)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        // Seçili öneri, yazı soruya benzese de açılır.
        soruKutusu(ekran)
        yaz("kim")
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        verify(sor.birincil)
        keyClick(Qt.Key_Down)
        verify(!sor.birincil)
        keyClick(Qt.Key_Return)
        tryVerify(() => bp.opened)
        compare(sorulan(), 0)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        // Öyle başlayan madde yok: erken Enter de sorar.
        Sinama.oneriDurumu = "yok"
        soruKutusu(ekran)
        yaz("zz")
        keyClick(Qt.Key_Return)
        compare(kutu.soruDurumu, "bos")
        maddeHazir(bp, "degirmen")
        compare(sorulan(), 1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        // "Sor" düğmesi her zaman sorar.
        Sinama.oneriDurumu = ""
        soruKutusu(ekran)
        yaz("or")
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        waitForRendering(kutu.contentItem)
        mouseClick(sor)
        maddeHazir(bp, "degirmen")
        compare(sorulan(), 2)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        keyClick(Qt.Key_Escape)
    }

    function test_uzun_yazi_sorudur() {
        soruAc("yok")
        const ekran = okumaAc()
        const kutu = soruKutusu(ekran), alan = oge(kutu, "sozlukAramaAlani")
        const n = Sinama.istekSayisi("/v1/oneri")
        alan.metin = "a".repeat(400)
        compare(alan.metin.length, 300)
        verify(oge(kutu, "kutuSorDugmesi").birincil)
        wait(400)
        compare(Sinama.istekSayisi("/v1/oneri"), n)   // başlık diye aranmaz
        verify(!oge(kutu, "sozlukAramaIletisi").visible)
        keyClick(Qt.Key_Return)
        tryCompare(kutu, "soruDurumu", "yok", 5000)
        compare(Sinama.sonSoru().soru.length, 300)
        keyClick(Qt.Key_Escape)
    }

    // Kutu sunucuya ulaşılamazken açıldı (Kütüphane'de nabız yoktur): arama yeniden cevap alınca "Sor" kutu kapanmadan gelir.
    function test_ag_gelince_sor_gelir_data() {
        return [{ tag: "yeniden-dene", yazi: "zz kim" }, { tag: "yazinca", yazi: "zz kim" },
                { tag: "uzun", yazi: "zz kim " + "a".repeat(80) }, { tag: "oneri-bozuk", yazi: "zz kim" }]
    }
    function test_ag_gelince_sor_gelir(veri) {
        Varlik.kulliyatGerek(sinama)
        soruAc("baska")
        Sinama.oneriDurumu = "yok"
        Sinama.kesinti = true
        const ekran = kutuphaneAc()
        const kutu = kutuAc(ekran), bp = ekran.buyukPencere, sor = oge(kutu, "kutuSorDugmesi"), ileti = oge(kutu, "sozlukAramaIletisi")
        const alan = oge(kutu, "sozlukAramaAlani")
        alan.metin = veri.yazi
        tryCompare(kutu.arama, "durum", "hata", 15000)
        compare(ileti.text, "Sözlüğe ulaşılamadı.")
        verify(!sor.visible)
        Sinama.kesinti = false
        if (veri.tag === "oneri-bozuk")
            Sinama.oneriDurumu = "hata"
        if (veri.tag === "yazinca") {
            alan.metin += "i"
        } else {
            waitForRendering(kutu.contentItem)
            mouseClick(oge(kutu, "sozlukAramaYenidenDene"))
        }
        tryVerify(() => sor.visible, 5000)
        verify(sor.birincil)
        compare(alan.yerTutucu, "Kelime ara ya da soru sor")
        compare(ileti.visible, veri.tag === "oneri-bozuk")   // "madde yok" denmez
        alan.forceActiveFocus()
        keyClick(Qt.Key_Return)
        maddeHazir(bp, "degirmen")
        compare(sorulan(), 1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
    }

    // "Sor" bilinmeden basılan Enter yutulmaz: yoklama cevabı beklenir, soru bir kez sorulur. Hata ekranında Enter yeniden arar.
    function test_ag_gelince_enter_sorar_data() {
        const uzun = "zz kim " + "a".repeat(80)
        return [{ tag: "kisa", yazi: "zz kim" }, { tag: "uzun", yazi: uzun }, { tag: "arada", yazi: uzun },
                { tag: "hatada", yazi: "zz" }, { tag: "yokta", yazi: "zz" }]
    }
    function test_ag_gelince_enter_sorar(veri) {
        Varlik.kulliyatGerek(sinama)
        soruAc("baska")
        Sinama.oneriDurumu = "yok"
        Sinama.kesinti = veri.tag !== "yokta"
        Sinama.soruGenel = veri.tag !== "yokta"
        const ekran = kutuphaneAc()
        const kutu = kutuAc(ekran), alan = oge(kutu, "sozlukAramaAlani"), bp = ekran.buyukPencere
        alan.metin = "zz"
        tryCompare(kutu.arama, "durum", veri.tag === "yokta" ? "yok" : "hata", 15000)
        tryCompare(SozlukVekili, "saglikSoruluyor", false, 15000)
        Sinama.kesinti = false
        Sinama.soruGenel = true
        if (veri.tag === "arada")
            Sinama.oneriGecikmesi = 1500
        alan.metin = veri.yazi
        alan.forceActiveFocus()
        if (veri.tag === "arada")
            wait(400)   // arama sürüyor
        keyClick(Qt.Key_Return)
        if (veri.tag === "arada") {
            compare(kutu.arama.durum, "araniyor")
            SozlukVekili.tdvSorVarMi(true)   // sağlık cevabı aramadan önce gelir
        }
        maddeHazir(bp, "degirmen")
        compare(sorulan(), 1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
    }

    // Yoklama "soru cevaplanmıyor" derse bekleyen Enter düşer: destek sonradan gelince kendiliğinden sorulmaz.
    function test_bekleyen_enter_duser() {
        soruAc("baska")
        Sinama.soruGenel = false
        Sinama.oneriDurumu = "yok"
        const ekran = okumaAc()
        const kutu = kutuAc(ekran), sor = oge(kutu, "kutuSorDugmesi"), ileti = oge(kutu, "sozlukAramaIletisi")
        yaz("zz")
        keyClick(Qt.Key_Return)
        tryCompare(kutu.arama, "durum", "yok", 5000)
        tryCompare(kutu, "acilacak", false, 5000)
        verify(ileti.visible)
        keyClick(Qt.Key_Return)
        tryCompare(kutu, "acilacak", false, 5000)
        Sinama.soruGenel = true
        SozlukVekili.tdvSorVarMi(true)
        tryVerify(() => sor.visible, 5000)
        wait(300)
        compare(sorulan(), 0)
        compare(kutu.soruDurumu, "bos")
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
    }

    // "Sor" yokken 64 harfi aşan yazıda da kısa yazıdaki ileti durur.
    function test_uzun_yazida_iletiler() {
        soruAc("baska")
        Sinama.kesinti = true
        const ekran = okumaAc()
        const kutu = kutuAc(ekran), alan = oge(kutu, "sozlukAramaAlani"), ileti = oge(kutu, "sozlukAramaIletisi")
        for (const yazi of ["zz", "zz".repeat(50)]) {
            alan.metin = yazi
            tryCompare(kutu.arama, "durum", "hata", 15000)
            compare(ileti.text, "Sözlüğe ulaşılamadı.")
            verify(ileti.visible)
        }
        Ayarlar.sozlukKapali = true
        for (const yazi of ["yy", "yy".repeat(50)]) {
            alan.metin = yazi
            tryCompare(kutu.arama, "durum", "hata", 5000)
            compare(ileti.text, "Sözlük kapalı: yazdığın harfler sözlük sunucusuna gönderilmiyor.")
            compare(oge(kutu, "sozlukAramaYenidenDene").text, "Sözlüğü aç")
        }
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
    }

    function test_soru_iletileri_data() {
        return [{ tag: "yok", ileti: "TDV İslâm Ansiklopedisi'nde bu sorunun cevabı bulunamadı.", yer: 0 },
                { tag: "kelime", ileti: "Yapay zekâya şu an ulaşılamadı. Kelimelere göre yakın yerler:", yer: 3 },
                { tag: "sinir", ileti: "Bugünkü soru hakkı doldu. Kelimelere göre yakın yerler:", yer: 2 },
                { tag: "emin-degil", ileti: "Yakın görünen yerler (emin değil):", yer: 1 },
                { tag: "hata", ileti: "Sunucuya ulaşılamadı.", yer: 0 },
                { tag: "kaldirildi", ileti: "Sunucuya ulaşılamadı.", yer: 0 }]
    }
    function test_soru_iletileri(veri) {
        soruAc(veri.tag)
        const ekran = okumaAc()
        const kutu = soruKutusu(ekran), bp = findChild(ekran, "buyukPencere")
        yaz("kim secer?")
        keyClick(Qt.Key_Return)
        tryVerify(() => kutu.soruDurumu !== "soruluyor", 5000)
        compare(oge(kutu, "kutuSoruIletisi").text, veri.ileti)
        compare(kutu.satirSayisi, veri.yer)
        if (veri.tag === "emin-degil") {   // ilk yer yine açılır
            maddeHazir(bp, "degirmenci")
            keyClick(Qt.Key_Escape)
            tryVerify(() => !bp.visible)
        } else {
            wait(300)
            verify(!bp.visible)
        }
        const hata = veri.tag === "hata" || veri.tag === "kaldirildi"
        compare(oge(kutu, "kutuSoruEylemi").visible, hata)
        if (hata) {
            Sinama.soruDurumu = "yok"
            compare(oge(kutu, "kutuSoruEylemi").text, "Yeniden dene")
            waitForRendering(kutu.contentItem)
            mouseClick(oge(kutu, "kutuSoruEylemi"))
            tryCompare(kutu, "soruDurumu", "yok", 5000)
        } else if (veri.tag === "kelime") {
            waitForRendering(kutu.contentItem)
            mouseClick(oge(kutu, "cevapYeri1"))
            maddeHazir(bp, "degirmenci")
            tryVerify(() => bp.soru.vurgu.oge !== undefined)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !bp.visible)
        }
        verify(kutu.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
    }

    // Soruya bakılırken sayfanın süresi işlemez, açılan maddeninki işler; kutu kapanınca sayfa sürer.
    function test_okuma_suresi() {
        soruAc("baska")
        const ekran = okumaAc()
        sinama.Window.window.requestActivate()
        tryVerify(() => sinama.Window.window.active)
        Sinama.sureBaslat(sinama.Window.window)
        Sinama.sureGec(10)
        const kutu = soruKutusu(ekran), bp = findChild(ekran, "buyukPencere")
        verify(ekran.sayfaOrtulu)
        yaz("kim secer?")
        Sinama.sureGec(4)
        keyClick(Qt.Key_Return)
        maddeHazir(bp, "degirmen")
        Sinama.sureGec(7)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        Sinama.sureGec(3)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        verify(!ekran.sayfaOrtulu)
        Sinama.sureGec(5)
        Sinama.sureBitir()
        tryVerify(() => Sinama.sureler()["madde:degirmen"] !== undefined)
        const s = Sinama.sureler()
        compare(s["madde:degirmen"], 7)
        let sayfa = 0
        for (const k in s)
            if (k.startsWith("herkul:"))
                sayfa += s[k]
        compare(sayfa, 15)
    }

    // ---- Kütüphane ----

    function kutuphaneAc() {
        Gezgin.kok("Kutuphane")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kutuphaneEkrani" && !yigin.busy, 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.model.yuklendi, 10000)
        waitForRendering(ekran)
        return ekran
    }
    function test_kutuphanede_data() { return [{ tag: "genis", en: 1440 }, { tag: "dar", en: 960 }] }
    function test_kutuphanede(veri) {
        Varlik.kulliyatGerek(sinama)
        soruAc("baska")
        sinama.width = veri.en
        const ekran = kutuphaneAc()
        const alan = findChild(ekran, "sozlugeSorAlani"), kutu = findChild(ekran, "sozlukAramaKutusu"), bp = ekran.buyukPencere
        compare(alan.text, "Sözlüğe sor")
        verify(alan.visible)
        compare(alan.mapToItem(ekran, 0, 0).x, ekran.yanBosluk)
        compare(alan.width, veri.en - 2 * ekran.yanBosluk)
        verify(findChild(ekran, "ayarlarDugmesi").mapToItem(ekran, 44, 0).x <= veri.en - ekran.yanBosluk + 0.5)   // üst çubuk taşmaz
        compare(findChild(ekran, "kutuphaneAramasi").yerTutucu, "Kitap ya da cümle ara")
        mouseClick(alan)
        tryVerify(() => kutu.opened)
        verify(oge(kutu, "sozlukAramaAlani").activeFocus)
        verify(kutu.x >= 0 && kutu.x + kutu.width <= veri.en)
        tryVerify(() => oge(kutu, "kutuSorDugmesi").visible, 5000)
        yaz("kim secer?")
        keyClick(Qt.Key_Return)
        maddeHazir(bp, "degirmen")
        compare(SozlukVekili.acilisSayisi("tdv", "degirmen"), 0)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        verify(kutu.visible)
        compare(kutu.satirSayisi, 3)
        tryVerify(() => oge(kutu, "sozlukAramaAlani").activeFocus)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        tryVerify(() => alan.activeFocus)
        // Kelime: önerinin maddesi; kitap araması yazarken de Ctrl+K.
        findChild(ekran, "kutuphaneAramasi").forceActiveFocus()
        yaz("ab")
        keyClick(Qt.Key_K, Qt.ControlModifier)
        tryVerify(() => kutu.opened)
        compare(findChild(ekran, "kutuphaneAramasi").metin, "ab")
        yaz("or")
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        keyClick(Qt.Key_Return)
        maddeHazir(bp, "102")
        verify(!kutu.visible)
        tryVerify(() => bp.activeFocus)
        compare(SozlukVekili.acilisSayisi("kubbealti", "102"), 1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        verify(yigin.currentItem === ekran)
        sinama.width = 1440
    }
}
