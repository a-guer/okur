import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Kelimeler ekranı (Task 9): gerçek ekran (sınama penceresinde; cam katmanı yok), gerçek veri ve sözlük iş
// parçacıkları; sözlük verisi her sınamadan önce tohumlanır (qml_kelimeler_main.cpp: "sinama" = TEFEKKÜR, İHLÂS,
// HİKMET TDV satırları + sebat (yalnız Kubbealtı) + zaman (ilgili TDV) → TDV 3, Kelimelerim 5).
TestCase {
    id: sinama
    name: "KelimelerEkrani"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    Component {
        id: bosEkran
        Item { objectName: "bosEkran" }
    }

    StackView {
        id: yigin
        anchors.fill: parent
    }

    function init() {
        Sinama.ciftBasisKorumasi(false)
        Sinama.oturumSur("serbest", "")
        Sinama.saltOkunurSur([])
        KelimeTaslaklari.temizle()
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        verify(Sinama.tohumla("sinama"))
    }

    function cleanup() {
        yigin.clear()
        Sinama.oturumSur("serbest", "")
    }

    function ekranAc(altinda) {
        if (altinda) {
            Gezgin.kok(bosEkran)
            Gezgin.ac("Kelimeler")
        } else {
            Gezgin.kok("Kelimeler")
        }
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kelimelerEkrani", 5000)
        tryVerify(() => !yigin.busy)
        const ekran = yigin.currentItem
        tryVerify(() => satir(ekran, 0) !== null)
        waitForRendering(ekran)
        return ekran
    }

    function ogeler(kok, ad) {
        const l = []
        const gez = (o) => {
            if (o.objectName === ad)
                l.push(o)
            for (let i = 0; i < o.children.length; ++i)
                gez(o.children[i])
        }
        gez(kok)
        return l
    }

    // Yazınca kayıtlı kelimeler yerinde kalır, altlarında "Sözlükte" bölümü açılır (burada sunucuya ulaşılamaz).
    function test_sozlukte_bolumu_listenin_altinda() {
        const ekran = ekranAc()
        const liste = findChild(ekran, "kelimeListesi")
        const y = satir(ekran, 0).y
        const bolum = findChild(ekran, "sozlukteBolumu")
        verify(!bolum.visible)
        compare(bolum.height, 0)
        const ad = satir(ekran, 0).baslik
        findChild(ekran, "kelimeAramasi").metin = ad
        tryVerify(() => satir(ekran, 0) !== null && satir(ekran, 0).baslik === ad)
        compare(satir(ekran, 0).y, y)
        tryVerify(() => findChild(bolum, "sozlukAramaIletisi").text === "Sözlüğe ulaşılamadı.", 15000)
        const son = satir(ekran, liste.count - 1)
        verify(son === null || bolum.y >= son.y + son.height - 0.5)
        verify(findChild(bolum, "sozlukAramaYenidenDene").visible)
        ekran.bolumAc(2)   // Tekrar: kutu da bölüm de yok
        verify(!bolum.visible)
        ekran.bolumAc(0)
        findChild(ekran, "kelimeAramasi").metin = ""
        verify(!bolum.visible)
        compare(bolum.height, 0)
    }

    // Listede görünen n. satırın temsilcisi.
    function satir(ekran, n) {
        const liste = findChild(ekran, "kelimeListesi")
        return liste ? liste.itemAtIndex(n) : null
    }

    function test_sekmeler() {
        failOnWarning(/.*/)
        const ekran = ekranAc(true)
        compare(findChild(ekran, "kelimelerBasligi").text, "Kelimeler")
        const tdv = findChild(ekran, "sekme_tdv")
        const kelimelerim = findChild(ekran, "sekme_kelimelerim")
        compare(tdv.text, "TDV Listesi · 3")
        compare(kelimelerim.text, "Kelimelerim · 5")
        verify(tdv.birincil)
        verify(!kelimelerim.birincil)
        compare(tdv.height, 36)
        compare(tdv.agirlik, 700)
        compare(kelimelerim.agirlik, 400)
        compare(findChild(ekran, "kelimeListesi").count, 3)

        mouseClick(kelimelerim)
        compare(ekran.model.bolum, 1)
        verify(kelimelerim.birincil)
        verify(!tdv.birincil)
        tryCompare(findChild(ekran, "kelimeListesi"), "count", 5)
        compare(satir(ekran, 0).baslik, "zaman")
        verify(satir(ekran, 0).secili)   // yeni bölümde ilk satır seçili (boya)
        compare(satir(ekran, 0).alt, "Son bakış: 2 Aralık 2026")

        // Tekrar: bugün sorulacak kartların sayısı.
        const tekrar = findChild(ekran, "sekme_tekrar")
        compare(tekrar.text, "Tekrar · 5")
        verify(!tekrar.birincil)

        // Arama alanı tuvaldeki gibi 280 (+ iç boşluk ve kenar) × 42; yazınca 300 ms sonra süzer, sekme sayıları kalır.
        const ara = findChild(ekran, "kelimeAramasi")
        compare(ara.height, 42)
        ara.metin = "ihl"
        compare(findChild(ekran, "kelimeListesi").count, 5)
        tryCompare(findChild(ekran, "kelimeListesi"), "count", 1)
        compare(kelimelerim.text, "Kelimelerim · 5")
        ara.metin = "zzz"
        tryCompare(findChild(ekran, "kelimeListesi"), "count", 0)
        const bos = findChild(ekran, "bosMetin")
        verify(bos.visible)
        compare(bos.text, "Eşleşen kayıt yok")
        ara.metin = ""
        compare(findChild(ekran, "kelimeListesi").count, 5)

        // İki bölümün seçili satırı aynı sözcükse de (kart değişmez) yeni bölümün satırı boyalı.
        ara.metin = "tefek"
        tryCompare(findChild(ekran, "kelimeListesi"), "count", 1)
        mouseClick(tdv)
        tryVerify(() => satir(ekran, 0) && satir(ekran, 0).baslik === "TEFEKKÜR")
        verify(satir(ekran, 0).secili)
        mouseClick(kelimelerim)
        tryVerify(() => satir(ekran, 0) && satir(ekran, 0).baslik === "tefekkür")
        verify(satir(ekran, 0).secili)
        ara.metin = ""

        // Geri.
        mouseClick(findChild(ekran, "geriDugmesi"))
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "bosEkran")
    }

    function test_sira_secimi() {
        const ekran = ekranAc()
        const s0 = findChild(ekran, "sira_0")
        const s1 = findChild(ekran, "sira_1")
        const s2 = findChild(ekran, "sira_2")
        compare(findChild(ekran, "siralaEtiketi").text, "Sırala:")
        compare(s0.text, "Eklenme tarihi")
        compare(s1.text, "Alfabe")
        compare(s2.text, "En çok bakılan")
        verify(s0.secili)
        compare(s0.color, Tema.vurgu)
        compare(s1.color, Tema.soluk)
        compare(satir(ekran, 0).baslik, "TEFEKKÜR")
        compare(satir(ekran, 0).alt, "1 Aralık 2026 · TDV 3 kez · 1 not")

        mouseClick(s1)
        compare(ekran.model.siralama, 1)
        verify(s1.secili)
        verify(!s0.secili)
        tryVerify(() => satir(ekran, 0) && satir(ekran, 0).baslik === "HİKMET")
        mouseClick(s2)
        tryVerify(() => satir(ekran, 0) && satir(ekran, 0).baslik === "İHLÂS")

        // Kelimelerim'de ilk sıra "Son bakış".
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        compare(findChild(ekran, "sira_0").text, "Son bakış")
        mouseClick(findChild(ekran, "sira_0"))
        tryVerify(() => satir(ekran, 0) && satir(ekran, 0).baslik === "zaman")
    }

    function test_secim_ve_kart() {
        Varlik.kulliyatGerek(sinama)
        const ekran = ekranAc()
        const m = ekran.model
        compare(m.secili, 0)
        verify(satir(ekran, 0).secili)
        const kart = findChild(ekran, "tekrarKarti")
        verify(kart.visible)
        compare(findChild(kart, "kartEtiketi").text, "TEKRAR KARTI")
        compare(findChild(kart, "kartBasligi").text, "tefekkür")
        compare(findChild(kart, "kartBasligi").punto, 44)
        compare(findChild(kart, "kartTanimi").text, "Bir konu üzerinde derinlemesine düşünme.")
        compare(findChild(kart, "kartAlintisi").text, "“çünkü arada kalan zaman tefekkürün zamanıdır, ey insan.”")
        tryVerify(() => findChild(kart, "kartKaynagi").text.startsWith("Sözler · "), 5000)

        // Tıklayınca seçilir; klavyeyle aşağı/yukarı.
        mouseClick(satir(ekran, 2))
        compare(m.secili, 2)
        verify(satir(ekran, 2).secili)
        verify(!satir(ekran, 0).secili)
        tryVerify(() => findChild(kart, "kartBasligi").text === "hikmet")
        keyClick(Qt.Key_Up)
        compare(m.secili, 1)
        // Seçili TDV satırında "Listeden çıkar"; Kelimelerim'de yok.
        const cikar = findChild(ekran, "listedenCikarDugmesi")
        verify(cikar.visible)
        compare(cikar.text, "Listeden çıkar")
        mouseClick(cikar)
        compare(m.tdvSayisi, 2)
        compare(findChild(ekran, "sekme_tdv").text, "TDV Listesi · 2")
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        verify(!findChild(ekran, "listedenCikarDugmesi").visible)
    }

    function test_sag_tik_listeden_cikar() {
        const ekran = ekranAc()
        const m = ekran.model
        mouseClick(satir(ekran, 1), 20, 20, Qt.RightButton)
        const menu = findChild(ekran, "satirMenusu")
        tryCompare(menu, "opened", true)
        compare(m.secili, 1)   // sağ tık seçer
        const oge = menu.itemAt(0)
        verify(oge)
        compare(oge.text, "Listeden çıkar")
        mouseClick(oge)
        tryCompare(menu, "visible", false)
        compare(m.tdvSayisi, 2)
        tryCompare(findChild(ekran, "kelimeListesi"), "count", 2)
        compare(satir(ekran, 0).baslik, "TEFEKKÜR")
        compare(satir(ekran, 1).baslik, "HİKMET")

        // Kelimelerim'de sağ tık menüsü açılmaz.
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        tryCompare(findChild(ekran, "kelimeListesi"), "count", 5)
        mouseClick(satir(ekran, 0), 20, 20, Qt.RightButton)
        wait(100)
        verify(!menu.opened)
    }

    function test_cift_tik_buyuk_pencere() {
        const ekran = ekranAc()
        const bp = findChild(ekran, "buyukPencere")
        verify(bp)
        mouseDoubleClickSequence(satir(ekran, 0), 30, 20)
        tryCompare(bp, "opened", true)
        compare(bp.madde.site, "tdv")
        compare(bp.madde.maddeId, "tefekkur")
        wait(200)
        // Kelimeler'den açılış sayılmaz.
        compare(SozlukVekili.acilisSayisi("tdv", "tefekkur"), 3)
        compare(satir(ekran, 0).alt, "1 Aralık 2026 · TDV 3 kez · 1 not")
        bp.close()
        tryCompare(bp, "visible", false)

        // Enter: seçili satır; TDV maddesi olmayan kelime Kubbealtı'yla.
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        tryCompare(findChild(ekran, "kelimeListesi"), "count", 5)
        mouseClick(satir(ekran, 4))
        compare(satir(ekran, 4).baslik, "sebat")
        keyClick(Qt.Key_Return)
        tryCompare(bp, "opened", true)
        compare(bp.madde.site, "kubbealti")
        compare(bp.madde.maddeId, "800001")
        wait(100)
        compare(SozlukVekili.acilisSayisi("kubbealti", "800001"), 0)
        bp.close()
    }

    // Tek cihazda açık (§5.5): kaydetmeyen kipte kelime notu yazılmaz/silinmez, kelime listeden çıkarılmaz; düğmeler
    // soluk, alanlar salt okunur, basınca açıklama gösterilir; kaydetmeye dönünce her şey çalışır.
    function test_kaydetmeyen_kip_kelime_notlari() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const aciklama = findChild(panel, "kaydetmiyorAciklamasi")
        verify(!aciklama.visible)
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        const metin = "Bu oturum kaydedilmiyor — Okur Ofis Mac cihazında açık."
        tryVerify(() => aciklama.visible)
        compare(aciklama.text, metin)
        compare(ogeler(panel, "notAlani")[0].readOnly, true)
        const ekle = findChild(panel, "notEkleDugmesi")
        const sil = ogeler(panel, "notSilDugmesi").filter(o => o.visible)[0]
        compare(ekle.opacity, 0.5)
        compare(sil.opacity, 0.5)
        // Not ekle: taslak açılmaz, açıklama gösterilir.
        mouseClick(ekle)
        compare(Bildirim.metin, metin)
        verify(Bildirim.acik)
        verify(!findChild(panel, "yeniNotAlani").visible)
        // Sil: onay penceresi açılmaz, not yerinde.
        Bildirim.acik = false
        mouseClick(sil)
        verify(Bildirim.acik)
        verify(!findChild(ekran, "notSilPenceresi").opened)
        compare(m.seciliNotlar.length, 1)
        compare(m.seciliNotlar[0].metin, "Düşünmek ibadettir.")
        // Kaydetmeye dönünce Not ekle çalışır.
        Sinama.oturumSur("serbest", "")
        tryVerify(() => !aciklama.visible)
        compare(ekle.opacity, 1)
        mouseClick(ekle)
        tryVerify(() => findChild(panel, "yeniNotAlani").visible)
    }

    // Aşama 2 Görev 9 (K30): Anytype'ta düz metinle gösterilemeyen not salt okunurdur: alan düzenlenemez, Sil yok, altında
    // açıklama; düzelince (liste değişince) yeniden düzenlenir.
    function test_salt_okunur_kelime_notu() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        tryCompare(m, "bolum", 1)
        mouseClick(satir(ekran, 3))
        compare(m.seciliKart.baslik, "hikmet")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 2)
        const salt = m.seciliNotlar.find(n => n.metin === "ikinci not").anahtar
        const alan = () => ogeler(panel, "notAlani").find(o => o.text === "ikinci not")
        const oburu = () => ogeler(panel, "notAlani").find(o => o.text === "birinci not")
        const aciklamalar = () => ogeler(panel, "saltOkunurAciklamasi").filter(o => o.visible)
        compare(aciklamalar().length, 0)
        verify(!alan().readOnly)
        compare(ogeler(panel, "notSilDugmesi").filter(o => o.visible).length, 2)

        Sinama.saltOkunurSur([salt])
        tryCompare(alan(), "readOnly", true)
        verify(!oburu().readOnly)
        compare(aciklamalar().length, 1)
        compare(aciklamalar()[0].text, "Bu not Anytype'ta düzenlenmiş; orada düzenle")
        compare(alan().Accessible.description, "Bu not Anytype'ta düzenlenmiş; orada düzenle")
        compare(ogeler(panel, "notSilDugmesi").filter(o => o.visible).length, 1)
        // Yazılamaz: tuşlar metni değiştirmez, odaktan çıkınca not aynı kalır.
        alan().forceActiveFocus()
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_X)
        compare(alan().text, "ikinci not")
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        wait(100)
        verify(notlarda(m, "ikinci not"))
        verify(!notlarda(m, "ikinci notx"))

        Sinama.saltOkunurSur([])
        tryCompare(alan(), "readOnly", false)
        compare(aciklamalar().length, 0)
        compare(ogeler(panel, "notSilDugmesi").filter(o => o.visible).length, 2)
    }

    // Tek cihazda açık (§5.5): yazarken oturum kaydetmeyen kipe düşerse yazılan metin yitmez. Taslak açık kalır,
    // düzenlenen notun metni alanda kalır. Seçim değişince ya da ekrandan çıkınca bellekte tutulur, geri dönünce
    // yerinde görünür; kaydetmeye dönünce bir kez yazılır. Kaydetmeyen kipte hiçbir şey yazılmaz.
    function test_kaydetmeyen_kipe_dusunce_taslak_yitmez() {
        let ekran = ekranAc()
        let m = ekran.model
        let panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const sozcuk = m.seciliSozcuk
        mouseClick(findChild(panel, "notEkleDugmesi"))
        let yeni = findChild(panel, "yeniNotAlani")
        tryVerify(() => yeni.visible && yeni.activeFocus)
        keyClick(Qt.Key_A)
        keyClick(Qt.Key_B)
        // Yazarken oturum başka cihaza geçer; odak gider: taslak açık kalır, metin yerinde, hiçbir şey yazılmaz.
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        verify(yeni.visible)
        compare(yeni.text, "ab")
        compare(m.seciliNotlar.length, 1)
        const aciklama = findChild(panel, "kaydetmiyorAciklamasi")
        tryVerify(() => aciklama.visible)
        // Görev 9 düzeltme 2: metin Okur'un yerel deposunda kalıcı; "uygulamayı kapatırsan yitirilir" artık doğru değil.
        verify(aciklama.text.indexOf("Kaydedilmemiş notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır.") >= 0,
               aciklama.text)
        verify(aciklama.text.indexOf("yitiril") < 0, aciklama.text)
        verify(Bildirim.metin.indexOf("Notun bu bilgisayarda saklanıyor") >= 0, Bildirim.metin)
        compare(KelimeTaslaklari.taslaklar[sozcuk], "ab")

        // Seçim başka kelimeye geçer: taslak o kelimenin altında görünmez; geri dönünce yerinde.
        ekran.sec(1)
        tryVerify(() => m.seciliSozcuk !== sozcuk)
        tryVerify(() => !findChild(panel, "yeniNotAlani").visible)
        ekran.sec(0)
        tryCompare(m, "seciliSozcuk", sozcuk)
        tryVerify(() => findChild(panel, "yeniNotAlani").visible)
        compare(findChild(panel, "yeniNotAlani").text, "ab")

        // Ekrandan çıkılır ve yeniden girilir: taslak yerinde (bellekte), yine yazılmamış.
        yigin.clear()
        ekran = ekranAc()
        m = ekran.model
        panel = findChild(ekran, "notPaneli")
        tryCompare(m, "seciliSozcuk", sozcuk)
        tryVerify(() => findChild(panel, "yeniNotAlani").visible)
        compare(findChild(panel, "yeniNotAlani").text, "ab")
        compare(m.seciliNotlar.length, 1)

        // Kaydetmeye dönünce yazılır, taslak kapanır, açıklama kalkar; odak oynayınca ikinci kez yazılmaz.
        Sinama.oturumSur("serbest", "")
        tryVerify(() => notlarda(m, "ab"))
        tryVerify(() => !findChild(panel, "yeniNotAlani").visible)
        verify(!findChild(panel, "kaydetmiyorAciklamasi").visible)
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        wait(100)
        compare(m.seciliNotlar.length, 2)
    }

    function test_kaydetmeyen_kipe_dusunce_not_duzenlemesi_yitmez() {
        let ekran = ekranAc()
        let m = ekran.model
        let panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const sozcuk = m.seciliSozcuk
        const alan = ogeler(panel, "notAlani")[0]
        alan.forceActiveFocus()
        alan.text = "Değişti ama kaydedilmedi."
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        compare(alan.text, "Değişti ama kaydedilmedi.")
        compare(m.seciliNotlar[0].metin, "Düşünmek ibadettir.")
        tryVerify(() => findChild(panel, "kaydetmiyorAciklamasi").text.indexOf("Kaydedilmemiş notun") >= 0)

        // Seçim başka kelimeye geçip döner: düzenleme alanda.
        ekran.sec(1)
        tryVerify(() => m.seciliSozcuk !== sozcuk)
        ekran.sec(0)
        tryCompare(m, "seciliSozcuk", sozcuk)
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        compare(ogeler(panel, "notAlani").filter(o => o.visible)[0].text, "Değişti ama kaydedilmedi.")

        // Ekrandan çıkıp yeniden girilir: düzenleme alanda, kayıt değişmemiş.
        yigin.clear()
        ekran = ekranAc()
        m = ekran.model
        panel = findChild(ekran, "notPaneli")
        tryCompare(m, "seciliSozcuk", sozcuk)
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        compare(ogeler(panel, "notAlani").filter(o => o.visible)[0].text, "Değişti ama kaydedilmedi.")
        compare(m.seciliNotlar[0].metin, "Düşünmek ibadettir.")

        // Kaydetmeye dönünce yazılır.
        Sinama.oturumSur("serbest", "")
        tryVerify(() => notlarda(m, "Değişti ama kaydedilmedi."))
        compare(m.seciliNotlar.length, 1)
        tryVerify(() => !findChild(panel, "kaydetmiyorAciklamasi").visible)
    }

    // Görev 9 düzeltme 2 (I1, sınıf satırı "ekran kapalıyken kaydetmeye dönüş"): Kelimeler'de bekleyen düzenleme ve taslak,
    // ekran kapandıktan sonra kaydetmeye dönülünce de yazılır (yazan KelimeTaslaklari; ekran gerekmez), bir kez.
    function test_ekran_kapaliyken_bekleyenler_yazilir() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const sozcuk = m.seciliSozcuk
        const anahtar = m.seciliNotlar[0].anahtar
        const alan = ogeler(panel, "notAlani")[0]
        alan.forceActiveFocus()
        alan.text = "Ekran kapalıyken yazılacak."
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        compare(KelimeTaslaklari.duzenlemeler[anahtar], "Ekran kapalıyken yazılacak.")
        KelimeTaslaklari.taslakKoy(sozcuk, "Lügat'tan kalan taslak")
        yigin.clear()
        wait(50)
        compare(KelimeTaslaklari.kelimeSayisi, 2)
        compare(SozlukVekili.notBilgisi(anahtar).metin, "Düşünmek ibadettir.")
        Sinama.oturumSur("serbest", "")
        tryVerify(() => SozlukVekili.notBilgisi(anahtar).metin === "Ekran kapalıyken yazılacak.", 5000)
        tryCompare(KelimeTaslaklari, "kelimeSayisi", 0)
        // Ekran yeniden açılınca: iki not (düzenlenen ve taslaktan yeni), ikinci kez yazılmaz.
        const e2 = ekranAc()
        tryCompare(e2.model, "seciliSozcuk", sozcuk)
        tryVerify(() => e2.model.seciliNotlar.length === 2)
        verify(notlarda(e2.model, "Ekran kapalıyken yazılacak."))
        verify(notlarda(e2.model, "Lügat'tan kalan taslak"))
        wait(200)
        compare(e2.model.seciliNotlar.length, 2)
        verify(!findChild(findChild(e2, "notPaneli"), "yeniNotAlani").visible)
    }

    // Düzeltme 1 (I-2, A2-43): soğuk açılışta yerel depodan gelen kelime notu taslağı, Defter taslağı gibi oturum kararını
    // bekler: karar yokken (oturumun varsayılanı "serbest") yazılmaz; karar "kaydetmiyor"sa yine yazılmaz, kaydetmeye dönünce
    // yazılır. Karar hiç gelmezse sınırda (P10: yerel kapı açık) yazılır.
    function test_soguk_acilista_kelime_taslagi_oturum_kararini_bekler() {
        const ekran = ekranAc()
        const sozcuk = ekran.model.seciliSozcuk
        yigin.clear()
        const soguk = (metin, sinirMs) => {
            Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
            KelimeTaslaklari.taslakKoy(sozcuk, metin)
            wait(200)   // yerel depoya yazım (veri iş parçacığı)
            // Yeniden açılış: bellek boşalır, taslak yerel depodan gelir; oturum varsayılanı "serbest", karar yok. (Yanıt
            // kuyrukta: üç çağrı arasında işlenmez.)
            KelimeTaslaklari.sinamaYenidenAc()
            Sinama.oturumSur("serbest", "")
            Sinama.kararBekle(sinirMs)
            tryCompare(KelimeTaslaklari, "yuklendi", true, 5000)
        }
        try {
            soguk("Soğuk açılışta bekleyen taslak.", 60000)
            verify(!AnytypeVekili.oturumKarari)
            wait(500)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "Soğuk açılışta bekleyen taslak.")
            compare(Object.keys(KelimeTaslaklari.gidenler).length, 0)
            // Karar: oturum başka cihazda; yine yazılmaz.
            Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
            verify(AnytypeVekili.oturumKarari)
            wait(300)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "Soğuk açılışta bekleyen taslak.")
            // Kaydetmeye dönünce yazılır.
            Sinama.oturumSur("serbest", "")
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
            tryVerify(() => Object.keys(KelimeTaslaklari.gidenler).length === 0, 5000)
            // Karar hiç gelmezse sınırda yazılır.
            soguk("Sınırda yazılacak taslak.", 3000)
            verify(!AnytypeVekili.oturumKarari)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "Sınırda yazılacak taslak.")
            tryVerify(() => AnytypeVekili.oturumKarari, 5000)
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
            const e2 = ekranAc()
            tryCompare(e2.model, "seciliSozcuk", sozcuk)
            tryVerify(() => notlarda(e2.model, "Soğuk açılışta bekleyen taslak.")
                      && notlarda(e2.model, "Sınırda yazılacak taslak."), 5000)
        } finally {
            Sinama.oturumSur("serbest", "")
        }
    }

    function test_notlar() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        compare(findChild(panel, "notBasligi").text, "Kelime notu")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        compare(ogeler(panel, "notAlani")[0].text, "Düşünmek ibadettir.")

        // Not ekle: yeni boş alan, yazıp odaktan çıkınca kaydedilir.
        const ekle = findChild(panel, "notEkleDugmesi")
        compare(ekle.text, "Not ekle")
        mouseClick(ekle)
        const yeni = findChild(panel, "yeniNotAlani")
        tryVerify(() => yeni.visible && yeni.activeFocus)
        keyClick(Qt.Key_A)
        keyClick(Qt.Key_B)
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        tryVerify(() => m.seciliNotlar.length === 2)
        verify(!yeni.visible)
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 2)
        compare(satir(ekran, 0).alt, "1 Aralık 2026 · TDV 3 kez · 2 not")

        // Düzenle: alanı değiştirip odaktan çıkınca güncellenir.
        const alan = ogeler(panel, "notAlani").find(o => o.text === "Düşünmek ibadettir.")
        verify(alan)
        alan.forceActiveFocus()
        alan.text = "Düzeltildi."
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        tryVerify(() => m.seciliNotlar.some(n => n.metin === "Düzeltildi."))

        // Sil: önce onay (Android: "Not silinsin mi?" · Sil / Vazgeç).
        const sil = ogeler(panel, "notSilDugmesi").filter(o => o.visible)
        compare(sil.length, 2)
        compare(sil[0].text, "Sil")
        const onay = findChild(ekran, "notSilPenceresi")
        verify(onay)
        mouseClick(sil[0])
        tryVerify(() => onay.opened)
        compare(onay.baslik, "Not silinsin mi?")
        compare(findChild(onay.contentItem, "notSilMetni").text, m.seciliNotlar[0].metin)
        const vazgec = findChild(onay.contentItem, "notSilVazgec")
        compare(vazgec.text, "Vazgeç")
        mouseClick(vazgec)
        tryVerify(() => !onay.visible)
        compare(m.seciliNotlar.length, 2)
        mouseClick(sil[0])
        tryVerify(() => onay.opened)
        const evet = findChild(onay.contentItem, "notSilOnay")
        compare(evet.text, "Sil")
        mouseClick(evet)
        tryVerify(() => m.seciliNotlar.length === 1)
        tryVerify(() => !onay.visible)
        compare(satir(ekran, 0).alt, "1 Aralık 2026 · TDV 3 kez · 1 not")
    }

    function notlarda(m, metin) {
        return m.seciliNotlar.some(n => n.metin === metin)
    }

    // Taslak yazılırken sekme değişir → not taslağın açıldığı kelimeye yazılır (yeni seçime değil).
    function test_taslak_sekme_degisince_dogru_kelimeye() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        compare(m.seciliKart.baslik, "tefekkür")
        mouseClick(findChild(panel, "notEkleDugmesi"))
        const yeni = findChild(panel, "yeniNotAlani")
        tryVerify(() => yeni.visible && yeni.activeFocus)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_Y)
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        tryCompare(m, "bolum", 1)
        findChild(ekran, "kelimeListesi").forceActiveFocus()   // kalan odak varsa şimdi bırakılır
        compare(m.seciliKart.baslik, "zaman")
        verify(!notlarda(m, "xy"))
        verify(!yeni.visible)
        compare(yeni.text, "")
        mouseClick(findChild(ekran, "sekme_tdv"))
        tryCompare(m, "bolum", 0)
        compare(m.seciliKart.baslik, "tefekkür")
        tryVerify(() => notlarda(m, "xy"))
        compare(m.seciliNotlar.length, 2)
    }

    // Var olan not düzenlenirken sekme değişir → düzenleme kaybolmaz.
    function test_not_duzenlenirken_sekme_degisir() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        tryCompare(m, "bolum", 1)
        mouseClick(satir(ekran, 3))
        compare(m.seciliKart.baslik, "hikmet")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 2)
        const alan = ogeler(panel, "notAlani").find(o => o.text === "ikinci not")
        alan.forceActiveFocus()   // sağ sütunda pencerenin altında kalabilir
        tryVerify(() => alan.activeFocus)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Exclam)
        compare(alan.text, "ikinci not!")
        mouseClick(findChild(ekran, "sekme_tdv"))
        tryCompare(m, "bolum", 0)
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        tryCompare(m, "bolum", 1)
        compare(m.seciliKart.baslik, "hikmet")
        tryVerify(() => notlarda(m, "ikinci not!"))
        verify(!notlarda(m, "ikinci not"))
    }

    // Seçimi yazım kaydırır (uzak özet gibi; odak not alanında kalır): açık düzenleme ve taslak kendi kelimesine
    // yazılır, taslak kapanır.
    function test_ozet_secimi_kaydirinca_notlar_korunur() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        compare(m.seciliKart.baslik, "tefekkür")

        // Var olan not odakta düzenlenirken TEFEKKÜR listeden gider; seçim İHLÂS'a geçer.
        const alan = ogeler(panel, "notAlani").find(o => o.text === "Düşünmek ibadettir.")
        mouseClick(alan)
        tryVerify(() => alan.activeFocus)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Exclam)
        m.listedenCikar(0)
        compare(m.seciliKart.baslik, "ihlâs")
        verify(!notlarda(m, "Düşünmek ibadettir.!"))

        // İHLÂS'ta taslak açıkken İHLÂS da listeden gider; seçim HİKMET'e geçer, taslak kapanır.
        mouseClick(findChild(panel, "notEkleDugmesi"))
        const yeni = findChild(panel, "yeniNotAlani")
        tryVerify(() => yeni.visible && yeni.activeFocus)
        keyClick(Qt.Key_Z)
        m.listedenCikar(0)
        compare(m.seciliKart.baslik, "hikmet")
        tryVerify(() => !yeni.visible)
        compare(yeni.text, "")
        verify(!notlarda(m, "z"))

        // Kelimelerim'de ikisi de kendi kelimesinde.
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        m.bolum = 1
        m.secili = 1   // tefekkür
        compare(m.seciliKart.baslik, "tefekkür")
        tryVerify(() => notlarda(m, "Düşünmek ibadettir.!"))
        m.secili = 2   // ihlâs
        compare(m.seciliKart.baslik, "ihlâs")
        tryVerify(() => notlarda(m, "z"))
    }

    // Ekrandan çıkarken (geri, yığının boşaltılması, pencerenin kapanması) odaktaki not düzenlemesi ve açık taslak
    // yazılır (Task 9 incelemesi). notlariYaz odak bırakılmadan da yazar (ekran yok edilirken ya da pencere
    // kapanırken odak kaybı gelmeyebilir).
    function yenidenAc() {
        Gezgin.ac("Kelimeler")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kelimelerEkrani" && !yigin.busy, 5000)
        return yigin.currentItem
    }

    function test_ekrandan_cikarken_not_yazilir() {
        let ekran = ekranAc(true)
        let panel = findChild(ekran, "notPaneli")
        const alan = ogeler(panel, "notAlani").find(o => o.text === "Düşünmek ibadettir.")
        mouseClick(alan)
        tryVerify(() => alan.activeFocus)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Exclam)
        ekran.notlariYaz()
        verify(alan.activeFocus)
        verify(notlarda(ekran.model, "Düşünmek ibadettir.!"))
        keyClick(Qt.Key_Exclam)
        Gezgin.geri()
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "bosEkran" && !yigin.busy)

        ekran = yenidenAc()
        compare(ekran.model.seciliKart.baslik, "tefekkür")
        verify(notlarda(ekran.model, "Düşünmek ibadettir.!!"))

        // Açık taslak: notlariYaz yazar ve kapatır; yığın boşaltılırken (menüden başka kök ekran) de yazılır.
        panel = findChild(ekran, "notPaneli")
        mouseClick(findChild(panel, "notEkleDugmesi"))
        let yeni = findChild(panel, "yeniNotAlani")
        tryVerify(() => yeni.visible && yeni.activeFocus)
        keyClick(Qt.Key_Q)
        ekran.notlariYaz()
        verify(notlarda(ekran.model, "q"))
        verify(!yeni.visible)
        mouseClick(findChild(panel, "notEkleDugmesi"))
        tryVerify(() => yeni.visible && yeni.activeFocus)
        keyClick(Qt.Key_W)
        Gezgin.kok(bosEkran)
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "bosEkran" && !yigin.busy)

        ekran = yenidenAc()
        compare(ekran.model.seciliKart.baslik, "tefekkür")
        verify(notlarda(ekran.model, "w"))
        compare(ekran.model.seciliNotlar.length, 3)
    }

    // Sunucudan ya da eşitlemeden gelen metin (başlık, tanım, alıntı, not) düz metin gösterilir: etiket
    // yorumlanmaz, uzak resim (http://127.0.0.1:9/x.png) yüklenmez.
    function test_zararli_metin_duz_gosterilir() {
        verify(Sinama.tohumla("zararli"))
        const ekran = ekranAc()
        const kart = findChild(ekran, "tekrarKarti")
        tryVerify(() => findChild(kart, "kartAlintisi").text.indexOf("<img") >= 0, 5000)
        tryVerify(() => ogeler(findChild(ekran, "notPaneli"), "notAlani").filter(o => o.visible).length === 1)
        const etiketli = []
        const gez = (o) => {
            if (o.visible && typeof o.text === "string" && o.text.toLowerCase().indexOf("<img src=") >= 0)
                etiketli.push(o)
            for (let i = 0; i < o.children.length; ++i)
                gez(o.children[i])
        }
        gez(ekran)
        const adlar = etiketli.map(o => o.objectName)
        // Satır başlığı ve tanımı, kart başlığı, tanımı ve alıntısı, not alanı.
        verify(etiketli.length >= 6, adlar.join(","))
        for (const o of etiketli)
            compare(o.textFormat, Text.PlainText, o.objectName + ": " + o.text)
        // Düz metin: etiket metnin parçası olarak görünür (zengin metinde yalnız "x" kalırdı).
        const tanim = findChild(kart, "kartTanimi")
        verify(tanim.implicitWidth > 200, tanim.implicitWidth)
    }

    function test_bos_liste() {
        verify(Sinama.tohumla("bos"))
        Gezgin.kok("Kelimeler")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kelimelerEkrani", 5000)
        const ekran = yigin.currentItem
        const bos = findChild(ekran, "bosMetin")
        tryVerify(() => bos.visible)
        compare(bos.text, "Henüz TDV maddesine bakılmadı")
        compare(findChild(ekran, "sekme_tdv").text, "TDV Listesi · 0")
        verify(!findChild(ekran, "tekrarKarti").visible)
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        compare(bos.text, "Henüz bakılan kelime yok")
    }

    // Görev 9 düzeltme 1 (I1; sınıf: alan düzenlenemez olurken yazılmamış metin): yazarken not salt okunura döner (Anytype'ta
    // biçimlendi). Yazılan metin odak beklenmeden yazılır (Görev 7 kuralı: Anytype'ta notun altına "Okur'daki sürüm"); alan
    // metni yerinde, kullanıcıya söylenir; odak gidince ikinci kez yazılmaz.
    function test_yazarken_salt_okunura_donen_not_yitmez() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const alan = ogeler(panel, "notAlani")[0]
        const anahtar = m.seciliNotlar[0].anahtar
        alan.forceActiveFocus()
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_X)
        compare(alan.text, "Düşünmek ibadettir.x")
        Bildirim.acik = false
        Sinama.saltOkunurSur([anahtar])
        tryCompare(alan, "readOnly", true)
        tryVerify(() => notlarda(m, "Düşünmek ibadettir.x"))
        verify(alan.activeFocus)
        compare(alan.text, "Düşünmek ibadettir.x")
        tryVerify(() => Bildirim.acik)
        compare(Bildirim.metin, "Bu not Anytype'ta düzenlenmiş. Yazdığın metin kaydedildi; Anytype'ta notun altında ayrı bir sürüm olarak durur.")
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        wait(100)
        compare(m.seciliNotlar.length, 1)
        compare(m.seciliNotlar[0].metin, "Düşünmek ibadettir.x")
        compare(alan.text, "Düşünmek ibadettir.x")
    }

    // I1'in ters yüzü: salt okunur alan odaktayken not uzaktan değişir; odak bırakılınca ya da ekrandan çıkarken eski metin
    // yazılmaz, alan yeni metne döner.
    function test_salt_okunur_alan_bayat_metni_yazmaz() {
        let ekran = ekranAc()
        let m = ekran.model
        let panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const alan = ogeler(panel, "notAlani")[0]
        const anahtar = m.seciliNotlar[0].anahtar
        Sinama.saltOkunurSur([anahtar])
        tryCompare(alan, "readOnly", true)
        alan.forceActiveFocus()
        m.notKaydet(anahtar, "Anytype'tan gelen")
        tryVerify(() => notlarda(m, "Anytype'tan gelen"))
        compare(alan.text, "Düşünmek ibadettir.")   // odakta yenilenmez
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        tryCompare(alan, "text", "Anytype'tan gelen")
        wait(100)
        verify(notlarda(m, "Anytype'tan gelen"))
        // Odaktayken bir değişiklik daha; ekrandan çıkılır (notlariYaz): eski metin yazılmaz.
        alan.forceActiveFocus()
        m.notKaydet(anahtar, "üçüncü")
        tryVerify(() => notlarda(m, "üçüncü"))
        yigin.clear()
        ekran = ekranAc()
        m = ekran.model
        panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        wait(100)
        compare(m.seciliNotlar[0].metin, "üçüncü")
        compare(ogeler(panel, "notAlani")[0].text, "üçüncü")
    }

    // ---- Görev 9 düzeltme 3 ----

    // m4: Kelimeler'de not düzenlenirken başka cihazdan gelen değişiklik, bekleyen düzenleme kaydetmeye dönünce yazılırken
    // ezilmez (Lügat'taki gibi): düzenleme başındaki kayıtlı metin odakta yakalanır; not arada değiştiyse yazılan metin yeni
    // not olur, uzaktaki değişiklik yerinde kalır.
    function test_duzenlerken_gelen_uzak_degisiklik_ezilmez() {
        const ekran = ekranAc()
        const m = ekran.model
        const panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const anahtar = m.seciliNotlar[0].anahtar
        const alan = ogeler(panel, "notAlani")[0]
        alan.forceActiveFocus()
        alan.text = "Benim düzenlemem."
        // Odaktayken uzaktan değişiklik uygulanır, sonra bu cihaz kaydetmeyen kipe düşer ve odak bırakılır.
        m.notKaydet(anahtar, "Uzaktan değişti.")
        tryVerify(() => notlarda(m, "Uzaktan değişti."))
        compare(alan.text, "Benim düzenlemem.")
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        findChild(ekran, "kelimeListesi").forceActiveFocus()
        compare(KelimeTaslaklari.duzenlemeler[anahtar], "Benim düzenlemem.")
        Sinama.oturumSur("serbest", "")
        tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
        tryVerify(() => m.seciliNotlar.length === 2, 5000)
        verify(notlarda(m, "Uzaktan değişti."))
        verify(notlarda(m, "Benim düzenlemem."))
        compare(SozlukVekili.notBilgisi(anahtar).metin, "Uzaktan değişti.")
    }

    // Dar denetim I-a: alan odaktayken not uzaktan silinir (kaydeden kip). Satır kalkar ama yazılan metin kaybolmaz: kelimesine
    // yeni not olur. Kelimenin kaydı da yoksa "Yazılamayan notlar"a düşer.
    function test_odaktayken_silinen_notun_metni_kaybolmaz() {
        const ekran = ekranAc()
        const m = ekran.model
        const sozcuk = m.seciliSozcuk
        const panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const anahtar = m.seciliNotlar[0].anahtar
        compare(m.seciliNotlar[0].sozcuk, sozcuk)
        const alan = ogeler(panel, "notAlani")[0]
        alan.forceActiveFocus()
        alan.text = "Silinirken yazdığım."
        m.notSil(anahtar)   // başka cihazda silindi, Okur'a indi
        tryVerify(() => notlarda(m, "Silinirken yazdığım."), 5000)
        verify(!notlarda(m, "Düşünmek ibadettir."))
        compare(KelimeTaslaklari.kelimeSayisi, 0)
        // Kelimenin kaydı da yok (silinen notun sözcüğü başka cihazda silinmiş): metin taslak olarak kalır, yazılamayanlarda
        // listelenir.
        ekran.notYaz("silinmis-not", "Kaydı da gitti.", "Eski metin.", "Eski metin.", "silinmis|9")
        compare(KelimeTaslaklari.taslaklar["silinmis|9"], "Kaydı da gitti.")
        compare(KelimeTaslaklari.yazilamayanSayisi, 1)
        KelimeTaslaklari.temizle()
    }

    // Dal sonu m-g: aynı durum kaydetmeyen kipte. Bekleyen düzenleme notun kendi sözcüğünü taşır: "Yazılamayan notlar"a
    // "Bilinmeyen kelime" diye düşmez; kaydetmeye dönünce kelimesine yazılır.
    function test_kaydetmeyen_kipte_odaktayken_silinen_notun_metni_yazilir() {
        const ekran = ekranAc()
        const m = ekran.model
        const sozcuk = m.seciliSozcuk
        const panel = findChild(ekran, "notPaneli")
        tryVerify(() => ogeler(panel, "notAlani").filter(o => o.visible).length === 1)
        const anahtar = m.seciliNotlar[0].anahtar
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        const alan = ogeler(panel, "notAlani")[0]
        alan.forceActiveFocus()
        alan.text = "Kaydetmezken yazdığım."
        m.notSil(anahtar)   // başka cihazda silindi, Okur'a indi
        tryVerify(() => KelimeTaslaklari.duzenlemeler[anahtar] === "Kaydetmezken yazdığım.", 5000)
        compare(KelimeTaslaklari.duzenlemeBilgileri[anahtar].sozcuk, sozcuk)
        compare(KelimeTaslaklari.yazilamayanSayisi, 0)
        Sinama.oturumSur("serbest", "")
        tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
        tryVerify(() => notlarda(m, "Kaydetmezken yazdığım."), 5000)
        verify(!notlarda(m, "Düşünmek ibadettir."))
        // Silinen notun anahtarı diriltilmez: metin yeni nottur (kaydeden kipteki I-a ile aynı).
        verify(m.seciliNotlar.every(n => n.anahtar !== anahtar), JSON.stringify(m.seciliNotlar))
        compare(SozlukVekili.notBilgisi(anahtar).metin, undefined)
    }

    // Y1: hiç yazılamayacak bekleyen kelime notları (sözlükte bulunamayan kelimenin notu, kaydı başka cihazda silinmiş sözcüğün
    // notu) Kelimeler'de bir şeritte söylenir; "Göster" onları listeler (kelime, neden, metin). Kopyala metni panoya koyar; Sil
    // önce sorar, sonra bekleyeni atar. Yazılabilecek bekleyen (kaydı olan sözcüğün taslağı) sayılmaz, listelenmez. Not
    // panelinin açıklaması yalnız yazılabilecek bekleyen için "kaydetmeye dönünce yazılır" der.
    function test_yazilamayan_notlar_gorulur_kopyalanir_silinir() {
        const ekran = ekranAc()
        const m = ekran.model
        const sozcuk = m.seciliSozcuk
        const panel = findChild(ekran, "notPaneli")
        const serit = findChild(ekran, "yazilamayanSeridi")
        verify(serit, "yazilamayanSeridi")
        verify(!serit.visible)
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        KelimeTaslaklari.aramaKoy("qxzv", "bulunamayan kelimenin notu", { kelime: "qxzv" }, undefined, true)
        KelimeTaslaklari.taslakKoy("silinmis|1", "kaydı silinmiş sözcüğün notu")
        compare(KelimeTaslaklari.yazilamayanSayisi, 2)
        const aciklama = findChild(panel, "kaydetmiyorAciklamasi")
        verify(aciklama.text.indexOf("kaydetmeye dönünce") < 0, aciklama.text)
        KelimeTaslaklari.taslakKoy(sozcuk, "kaydı olan kelimenin taslağı")
        compare(KelimeTaslaklari.yazilamayanSayisi, 2)
        compare(KelimeTaslaklari.kelimeSayisi, 3)
        tryVerify(() => aciklama.text.indexOf("Kaydedilmemiş notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır.") >= 0)
        tryVerify(() => serit.visible)
        compare(findChild(serit, "yazilamayanSeritYazisi").text, "2 kelime notu yazılamıyor; bu bilgisayarda saklanıyor.")
        mouseClick(findChild(serit, "yazilamayanGosterDugmesi"))
        const pencere = findChild(ekran, "yazilamayanNotlarPenceresi")
        tryVerify(() => pencere.opened)
        compare(pencere.baslik, "Yazılamayan notlar")
        const satirlar = () => ogeler(pencere.contentItem, "yazilamayanSatir")
        // Satır düğmeleri bir Row'da: görünür olunca konumları sonraki cilada yerleşir; tıklamadan önce beklenir.
        const tikla = (o) => {
            verify(o)
            tryVerify(() => o.visible && o.width > 0)
            waitForItemPolished(o.parent)
            mouseClick(o)
        }
        const bul = (metin) => satirlar().find(o => o.metin === metin)
        tryVerify(() => satirlar().length === 2)
        const arama = bul("bulunamayan kelimenin notu")
        verify(arama)
        compare(findChild(arama, "yazilamayanBaslik").text, "qxzv")
        compare(findChild(arama, "yazilamayanNeden").text, "Sözlükte bulunamadı")
        compare(findChild(arama, "yazilamayanMetin").text, "bulunamayan kelimenin notu")
        const silinmis = bul("kaydı silinmiş sözcüğün notu")
        verify(silinmis)
        compare(findChild(silinmis, "yazilamayanBaslik").text, "silinmis")
        compare(findChild(silinmis, "yazilamayanNeden").text, "Kelimenin kaydı silinmiş")
        // Kopyala: metin panoya.
        tikla(findChild(arama, "yazilamayanKopyala"))
        const yapistir = Qt.createQmlObject("import QtQuick; TextEdit {}", sinama)
        yapistir.paste()
        compare(yapistir.text, "bulunamayan kelimenin notu")
        yapistir.destroy()
        // N1b: düğme adları hangi notu söyler.
        compare(findChild(arama, "yazilamayanKopyala").Accessible.name, "qxzv notunu kopyala")
        compare(findChild(silinmis, "yazilamayanSil").Accessible.name, "silinmis notunu sil")
        compare(findChild(silinmis, "yazilamayanSilOnay").Accessible.name, "silinmis notunu sil, eminim")
        compare(findChild(silinmis, "yazilamayanSilSorusu").Accessible.role, Accessible.AlertMessage)
        // Sil: önce sorar; Vazgeç bırakır.
        tikla(findChild(silinmis, "yazilamayanSil"))
        tryVerify(() => findChild(silinmis, "yazilamayanSilOnay").visible)
        // N1a: soru açılınca odak güvenli seçenekte (klavyeyle görünmez düğmede kalmaz); kapanınca "Sil"e döner.
        tryVerify(() => findChild(silinmis, "yazilamayanSilVazgec").activeFocus)
        keyClick(Qt.Key_Space)
        tryVerify(() => !findChild(silinmis, "yazilamayanSilOnay").visible)
        tryVerify(() => findChild(silinmis, "yazilamayanSil").activeFocus)
        compare(KelimeTaslaklari.yazilamayanSayisi, 2)
        tikla(findChild(silinmis, "yazilamayanSil"))
        tryVerify(() => findChild(silinmis, "yazilamayanSilOnay").visible)
        tikla(findChild(silinmis, "yazilamayanSilOnay"))
        tryCompare(KelimeTaslaklari, "yazilamayanSayisi", 1)
        verify(!("silinmis|1" in KelimeTaslaklari.taslaklar))
        tryVerify(() => satirlar().length === 1)
        compare(findChild(serit, "yazilamayanSeritYazisi").text, "1 kelime notu yazılamıyor; bu bilgisayarda saklanıyor.")
        // Sonuncusu da silinince pencere kapanır, şerit gizlenir; yazılabilir taslak yerinde.
        const son = satirlar()[0]
        tikla(findChild(son, "yazilamayanSil"))
        tryVerify(() => findChild(son, "yazilamayanSilOnay").visible)
        tikla(findChild(son, "yazilamayanSilOnay"))
        tryCompare(KelimeTaslaklari, "yazilamayanSayisi", 0)
        tryVerify(() => !pencere.visible)
        tryVerify(() => !serit.visible)
        verify(!("qxzv" in KelimeTaslaklari.aramalar))
        compare(KelimeTaslaklari.taslaklar[sozcuk], "kaydı olan kelimenin taslağı")
    }

    // G9 N1c/N1d (dal sonu): açık "Bu not silinsin mi?" sorusu liste yeniden kurulunca (başka bir bekleyen değişti) kapanmaz;
    // "Kopyala" → "Kopyalandı" düğmenin genişliğini değiştirmez, "Sil" kaymaz.
    function test_yazilamayan_soru_yenilenince_kalir_kopyalandi_kaydirmaz() {
        const ekran = ekranAc()
        const serit = findChild(ekran, "yazilamayanSeridi")
        Sinama.oturumSur("kaydetmiyor", "Ofis Mac")
        KelimeTaslaklari.aramaKoy("qxzv", "bulunamayan kelimenin notu", { kelime: "qxzv" }, undefined, true)
        KelimeTaslaklari.taslakKoy("silinmis|1", "kaydı silinmiş sözcüğün notu")
        tryVerify(() => serit.visible)
        mouseClick(findChild(serit, "yazilamayanGosterDugmesi"))
        const pencere = findChild(ekran, "yazilamayanNotlarPenceresi")
        tryVerify(() => pencere.opened)
        const satirlar = () => ogeler(pencere.contentItem, "yazilamayanSatir")
        const bul = (metin) => satirlar().find(o => o.metin === metin)
        const tikla = (o) => {
            verify(o)
            tryVerify(() => o.visible && o.width > 0)
            waitForItemPolished(o.parent)
            mouseClick(o)
        }
        tryVerify(() => satirlar().length === 2)
        // N1d: Kopyalandı genişliği değiştirmez.
        const arama = bul("bulunamayan kelimenin notu")
        const kopyala = findChild(arama, "yazilamayanKopyala")
        const sil = findChild(arama, "yazilamayanSil")
        tryVerify(() => kopyala.width > 0 && sil.width > 0)
        waitForItemPolished(kopyala.parent)
        const genislik = kopyala.width
        const silX = sil.mapToItem(arama, 0, 0).x
        const ilkDogal = kopyala.implicitWidth
        tikla(kopyala)
        tryCompare(kopyala, "text", "Kopyalandı")
        tryVerify(() => kopyala.implicitWidth > ilkDogal)   // yazı gerçekten genişledi (iç satır yerleşti)
        waitForItemPolished(kopyala.parent)
        compare(kopyala.width, genislik)
        compare(sil.mapToItem(arama, 0, 0).x, silX)
        // N1c: soru açıkken başka bir yazılamayan not eklenir, liste yeniden kurulur; soru açık kalır, odak güvenli seçenekte.
        tikla(findChild(bul("kaydı silinmiş sözcüğün notu"), "yazilamayanSil"))
        tryVerify(() => findChild(bul("kaydı silinmiş sözcüğün notu"), "yazilamayanSilOnay").visible)
        const once = bul("kaydı silinmiş sözcüğün notu")
        KelimeTaslaklari.aramaKoy("baska", "başka bir arama notu", { kelime: "baska" }, undefined, true)
        tryVerify(() => satirlar().length === 3)
        tryVerify(() => bul("kaydı silinmiş sözcüğün notu") !== once)   // gerçekten yeniden kuruldu
        const sonra = bul("kaydı silinmiş sözcüğün notu")
        verify(findChild(sonra, "yazilamayanSilOnay").visible)
        verify(!findChild(sonra, "yazilamayanSil").visible)
        tryVerify(() => findChild(sonra, "yazilamayanSilVazgec").activeFocus)
        verify(!findChild(bul("bulunamayan kelimenin notu"), "yazilamayanSilOnay").visible)   // yalnız sorulan satır
        tikla(findChild(sonra, "yazilamayanSilVazgec"))
        tryVerify(() => !findChild(bul("kaydı silinmiş sözcüğün notu"), "yazilamayanSilOnay").visible)
        KelimeTaslaklari.aramaSil("baska")
    }

    // ---- Kelime kartları (Tekrar) ----

    function tekrarAc(altinda) {
        const ekran = ekranAc(altinda)
        mouseClick(findChild(ekran, "sekme_tekrar"))
        verify(ekran.tekrarAcik)
        tryVerify(() => findChild(ekran, "tekrarIcerigi").opacity === 1)
        return ekran
    }
    function kelime(ekran) { return findChild(ekran, "soruKelimesi").text }

    function test_tekrar_kart_akisi() {
        failOnWarning(/.*/)
        const ekran = tekrarAc(true)
        const sekme = findChild(ekran, "sekme_tekrar")
        verify(sekme.birincil)
        verify(sekme.Accessible.selected)
        verify(!findChild(ekran, "sekme_tdv").birincil)
        for (const ad of ["listePaneli", "sagSutun", "kelimeAramasi"])
            verify(!findChild(ekran, ad).visible, ad)
        compare(kelime(ekran), "zaman")
        compare(findChild(ekran, "soruCumlesi").text, "zaman")
        compare(findChild(ekran, "soruEtiketi").text, "TEKRAR KARTI · YENİ")
        const goster = findChild(ekran, "manayiGoster")
        const biliyorum = findChild(ekran, "biliyorumDugmesi")
        const sor = findChild(ekran, "tekrarSorDugmesi")
        verify(goster.visible && !biliyorum.visible && !sor.visible)
        verify(!findChild(ekran, "manaPaneli").visible)

        mouseClick(goster)
        verify(!goster.visible && biliyorum.visible && sor.visible)
        verify(findChild(ekran, "manaPaneli").visible)
        // Kubbealtı'na ulaşılamıyor, ilgili TDV maddesi mana değil: ileti; düğmeler yine çalışır.
        const ileti = findChild(ekran, "manaIletisi")
        tryCompare(ileti, "text", "Mana için bağlantı gerekiyor")
        verify(findChild(ekran, "manaYenidenDene").visible)
        mouseClick(biliyorum)
        compare(sekme.text, "Tekrar · 4")
        compare(kelime(ekran), "tefekkür")
        verify(goster.visible)
        verify(!findChild(ekran, "manaPaneli").visible)
        compare(Bildirim.metin, "Yarın yeniden sorulacak")
        compare(Bildirim.eylemMetni, "Geri al")

        // Cümle son bakıştan, kelime boyalı.
        compare(findChild(ekran, "soruCumlesi").text, "bir saat tefekkür bir sene ibadetten hayırlıdır denildi")
        tryVerify(() => ogeler(ekran, "kelimeBoyasi").length === 1)
        const boya = ogeler(ekran, "kelimeBoyasi")[0]
        verify(boya.width > 40)
        const satirOrtasi = findChild(ekran, "soruCumlesi").cssSatir / 2   // tek satır: boya yazının tam arkasında
        verify(Math.abs(boya.y + boya.height / 2 - satirOrtasi) <= 2, boya.y + " " + boya.height + " " + satirOrtasi)
        tryVerify(() => findChild(ekran, "soruKaynagi").text.length > 0)

        // Geri al: bildirimin düğmesi; kart cevabı açık döner, bildirim kapanır.
        mouseClick(findChild(Bildirim, "bildirimEylemi"))
        compare(kelime(ekran), "zaman")
        verify(biliyorum.visible)
        verify(!Bildirim.acik)
        compare(sekme.text, "Tekrar · 5")

        // TDV'nin tanımı yerelde: sözlük satırında aynen.
        mouseClick(biliyorum)
        mouseClick(goster)
        tryCompare(ileti, "text", "Öbür sözlüğün manası için bağlantı gerekiyor")
        compare(findChild(ekran, "kartEtiketi_tdv").text, "TDV · TEFEKKÜR")
        compare(findChild(ekran, "kartMetni_tdv").text, "Bir konu üzerinde derinlemesine düşünme.")
        verify(!findChild(ekran, "kart_tdv").dugme)   // manası yazan satır düğme değildir

        // Listeye dönünce liste yerinde, bölüm aynı.
        mouseClick(findChild(ekran, "sekme_tdv"))
        verify(findChild(ekran, "listePaneli").visible)
        verify(!findChild(ekran, "tekrarGorunumu").visible)
        compare(ekran.model.bolum, 0)
    }

    function test_tekrar_klavye() {
        failOnWarning(/.*/)
        const ekran = tekrarAc(true)
        const tekrar = ekran.tekrar
        keyClick(Qt.Key_2)   // mana kapalıyken değerlendirme yok
        keyClick(Qt.Key_1)
        compare(tekrar.bugun, 5)
        compare(tekrar.durum, TekrarDenetleyici.Soru)
        keyClick(Qt.Key_Space)
        compare(tekrar.durum, TekrarDenetleyici.Cevap)
        keyClick(Qt.Key_Space)   // ikinci basış bir şey yapmaz
        compare(tekrar.durum, TekrarDenetleyici.Cevap)
        keyClick(Qt.Key_2)
        compare(tekrar.bugun, 4)
        compare(kelime(ekran), "tefekkür")
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        compare(tekrar.bugun, 5)
        compare(kelime(ekran), "zaman")
        keyClick(Qt.Key_1)       // Tekrar sor: sona
        compare(tekrar.bugun, 5)
        for (const k of ["tefekkür", "ihlâs", "hikmet", "sebat", "zaman"]) {
            compare(kelime(ekran), k)
            keyClick(k === "ihlâs" ? Qt.Key_Enter : Qt.Key_Return)
            keyClick(Qt.Key_2)
        }
        compare(tekrar.durum, TekrarDenetleyici.Bitti)
        // Bitti: başlık ve yarın; tuşlar etkisiz.
        const durum = findChild(ekran, "tekrarDurumKarti")
        verify(durum.visible)
        compare(findChild(ekran, "tekrarDurumBasligi").text, "Bugünlük bitti")
        compare(findChild(ekran, "tekrarDurumMetni").text, "Yarın 5 kart sorulacak.")
        compare(findChild(ekran, "sekme_tekrar").text, "Tekrar · 0")
        verify(!findChild(ekran, "tekrarDugmeleri").visible)
        keyClick(Qt.Key_Space)
        keyClick(Qt.Key_2)
        compare(tekrar.durum, TekrarDenetleyici.Bitti)
        // Tab ile düğmeye, Boşluk onu basar.
        verify(waitForPolish(sinama.Window.window))   // sütun yerleşsin
        mouseClick(findChild(ekran, "kelimelerimeDon"))
        compare(ekran.model.bolum, 1)
        verify(!ekran.tekrarAcik)
        keyClick(Qt.Key_Escape)
        tryVerify(() => yigin.currentItem.objectName === "bosEkran")
        tryCompare(Bildirim, "acik", false, 1000)   // geri alınacak ekran kapandı
    }

    // Tab ile düğme odaklanınca Boşluk o düğmeyi basar; düğme gizlenince tuşlar yine karta gider.
    function test_tekrar_dugme_odagi() {
        const ekran = tekrarAc(false)
        const goster = findChild(ekran, "manayiGoster")
        goster.forceActiveFocus(Qt.TabFocusReason)
        verify(goster.activeFocus)
        keyClick(Qt.Key_Space)
        compare(ekran.tekrar.durum, TekrarDenetleyici.Cevap)
        findChild(ekran, "biliyorumDugmesi").forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Space)
        compare(kelime(ekran), "tefekkür")
        compare(ekran.tekrar.durum, TekrarDenetleyici.Soru)
        keyClick(Qt.Key_Space)
        compare(ekran.tekrar.durum, TekrarDenetleyici.Cevap)
    }

    // Maddenin içindeki deyim, manası bu cihazda saklı değil: mana yerine nerede geçtiği yazar; basınca madde büyük pencerede
    // açılır, kapanınca kartın tuşları çalışır.
    function test_tekrar_deyimin_maddesi_acilir() {
        failOnWarning(/.*/)
        verify(Sinama.tohumla("deyim"))
        Gezgin.kok("Kelimeler")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kelimelerEkrani" && !yigin.busy, 5000)
        const ekran = yigin.currentItem
        mouseClick(findChild(ekran, "sekme_tekrar"))
        tryVerify(() => findChild(ekran, "tekrarIcerigi").opacity === 1)
        mouseClick(findChild(ekran, "manayiGoster"))
        tryCompare(ekran.tekrar, "manaDurumu", TekrarDenetleyici.ManaHazir)
        const satir = findChild(ekran, "kart_kubbealti")
        compare(findChild(satir, "kartEtiketi_kubbealti").text, "KUBBEALTI · BAŞ")
        compare(findChild(satir, "kartMetni_kubbealti").text, "Bu söz BAŞ maddesinin içinde geçiyor.")
        verify(findChild(satir, "kartMetni_kubbealti").visible)
        verify(findChild(satir, "buyukPenceredeAc").visible)
        compare(findChild(satir, "buyukPenceredeAc").text, "Maddeyi aç ›")
        compare(ogeler(ekran, "kubbealtiAnlami").length, 0)
        verify(!findChild(ekran, "manaIletisi").visible)
        verify(satir.dugme)
        compare(satir.Accessible.role, Accessible.Button)
        verify(waitForPolish(sinama.Window.window))
        tryVerify(() => findChild(ekran, "manaPaneli").opacity === 1)
        mouseClick(satir)
        const bp = ekran.buyukPencere
        tryVerify(() => bp.opened)
        compare(bp.madde.site, "kubbealti")
        bp.close()
        tryVerify(() => !bp.visible)
        keyClick(Qt.Key_2)
        compare(ekran.tekrar.durum, TekrarDenetleyici.Bitti)
    }

    function test_tekrar_sorma() {
        const ekran = tekrarAc(false)
        mouseClick(findChild(ekran, "sormaDugmesi"))
        compare(Bildirim.metin, "Bu kelime artık sorulmayacak")
        compare(findChild(ekran, "sekme_tekrar").text, "Tekrar · 4")
        compare(kelime(ekran), "tefekkür")
        // Listede kapatılmış kelimenin düğmeleri yerine Yeniden sor vardır ve neden söylenir.
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        compare(ekran.model.seciliKart.baslik, "zaman")
        verify(!findChild(ekran, "kartBiliyorum").visible)
        verify(!findChild(ekran, "kartTekrarSor").visible)
        compare(findChild(ekran, "kartTekrarBilgisi").text, "Bu kelime sorulmuyor")
        // Geri al listedeyken de.
        mouseClick(findChild(Bildirim, "bildirimEylemi"))
        verify(findChild(ekran, "kartBiliyorum").enabled)
        compare(findChild(ekran, "kartTekrarBilgisi").text, "Yeni kelime")
        verify(findChild(ekran, "listePaneli").visible)
    }

    // Çift tıklamanın ikincisi yerine gelen karta ya da düğmeye değmez (telefonda CIFT_BASIS_MS).
    function test_tekrar_cift_tik() {
        const ekran = tekrarAc(true)
        Sinama.ciftBasisKorumasi(true)
        wait(350)
        mouseDoubleClickSequence(findChild(ekran, "sormaDugmesi"))
        compare(kelime(ekran), "tefekkür")
        compare(ekran.tekrar.bugun, 4)      // yalnız "zaman" kapandı
        keyClick(Qt.Key_Space)              // yeni karta tuş da geçmez
        compare(ekran.tekrar.durum, TekrarDenetleyici.Soru)
        wait(350)
        const goster = findChild(ekran, "manayiGoster")
        mouseDoubleClickSequence(goster, goster.width * 0.75)   // yerine Biliyorum gelir
        compare(kelime(ekran), "tefekkür")
        compare(ekran.tekrar.durum, TekrarDenetleyici.Cevap)
        keyClick(Qt.Key_2)
        compare(kelime(ekran), "tefekkür")
        wait(350)
        mouseDoubleClickSequence(findChild(ekran, "biliyorumDugmesi"))
        compare(kelime(ekran), "ihlâs")
        compare(ekran.tekrar.durum, TekrarDenetleyici.Soru)
        compare(ekran.tekrar.bugun, 3)
    }

    function test_sag_kart_cift_tik() {
        const ekran = ekranAc(true)
        Sinama.ciftBasisKorumasi(true)
        const bilgi = findChild(ekran, "kartTekrarBilgisi"), biliyorum = findChild(ekran, "kartBiliyorum")
        mouseDoubleClickSequence(biliyorum)
        compare(bilgi.text, "Yarın sorulacak")
        wait(350)
        mouseClick(biliyorum)
        compare(bilgi.text, "3 gün sonra sorulacak")
    }

    // Kapatılan kelime sağ karttan yeniden açılır; basamağı ve günü kalır.
    function test_yeniden_sor() {
        failOnWarning(/.*/)
        const ekran = tekrarAc(false)
        keyClick(Qt.Key_Space)
        keyClick(Qt.Key_2)                  // zaman: yarın
        mouseClick(findChild(ekran, "sormaDugmesi"))   // tefekkür
        mouseClick(findChild(ekran, "sekme_kelimelerim"))
        const yeniden = findChild(ekran, "kartYenidenSor"), bilgi = findChild(ekran, "kartTekrarBilgisi")
        const biliyorum = findChild(ekran, "kartBiliyorum")
        compare(ekran.model.seciliKart.baslik, "zaman")
        verify(!yeniden.visible)
        verify(waitForPolish(sinama.Window.window))
        mouseClick(biliyorum)
        compare(bilgi.text, "3 gün sonra sorulacak")
        ekran.tekrar.sozcugeBas(ekran.model.seciliSozcuk, TekrarDenetleyici.Sorma)
        compare(bilgi.text, "Bu kelime sorulmuyor")
        verify(yeniden.visible)
        verify(!biliyorum.visible)
        verify(!findChild(ekran, "kartTekrarSor").visible)
        verify(waitForPolish(sinama.Window.window))
        mouseClick(yeniden)
        compare(bilgi.text, "3 gün sonra sorulacak")
        verify(!yeniden.visible)
        verify(biliyorum.visible)
        compare(Bildirim.metin, "Bu kelime yeniden sorulacak")
        mouseClick(findChild(Bildirim, "bildirimEylemi"))   // Geri al
        compare(bilgi.text, "Bu kelime sorulmuyor")
        // Kaydetmeyen kipte soluk, basınca açıklama.
        Sinama.oturumSur("kaydetmiyor", "Mac")
        compare(yeniden.opacity, 0.5)
        Bildirim.acik = false
        verify(waitForPolish(sinama.Window.window))
        mouseClick(yeniden)
        compare(Bildirim.metin, AnytypeVekili.kaydetmiyorMetni())
        compare(bilgi.text, "Bu kelime sorulmuyor")
    }

    function test_sag_kartin_dugmeleri() {
        failOnWarning(/.*/)
        const ekran = ekranAc(true)
        compare(ekran.model.seciliKart.baslik, "tefekkür")
        const biliyorum = findChild(ekran, "kartBiliyorum")
        const sor = findChild(ekran, "kartTekrarSor")
        const bilgi = findChild(ekran, "kartTekrarBilgisi")
        compare(biliyorum.height, 44)
        compare(biliyorum.opacity, 1)
        compare(bilgi.text, "Yeni kelime")
        mouseClick(biliyorum)
        compare(bilgi.text, "Yarın sorulacak")
        compare(findChild(ekran, "sekme_tekrar").text, "Tekrar · 4")
        mouseClick(biliyorum)
        compare(bilgi.text, "3 gün sonra sorulacak")
        compare(Bildirim.metin, "3 gün sonra yeniden sorulacak")
        mouseClick(findChild(Bildirim, "bildirimEylemi"))
        compare(bilgi.text, "Yarın sorulacak")
        mouseClick(sor)
        compare(bilgi.text, "Bugün sorulacak")
        compare(findChild(ekran, "sekme_tekrar").text, "Tekrar · 5")
        compare(ekran.model.secili, 0)
    }

    function test_tekrar_kaydetmeyen_kip() {
        Sinama.oturumSur("kaydetmiyor", "Mac")
        const ekran = tekrarAc(false)
        keyClick(Qt.Key_Space)   // mana açılır
        const biliyorum = findChild(ekran, "biliyorumDugmesi")
        compare(biliyorum.opacity, 0.5)
        compare(findChild(ekran, "sormaDugmesi").opacity, 0.5)
        for (const bas of [() => mouseClick(biliyorum), () => keyClick(Qt.Key_1),
                           () => mouseClick(findChild(ekran, "sormaDugmesi"))]) {
            Bildirim.acik = false
            bas()
            verify(Bildirim.acik)
            compare(Bildirim.metin, AnytypeVekili.kaydetmiyorMetni())
            compare(Bildirim.eylemMetni, "")
            compare(ekran.tekrar.bugun, 5)
            compare(ekran.tekrar.durum, TekrarDenetleyici.Cevap)
        }
        mouseClick(findChild(ekran, "sekme_tdv"))
        verify(waitForPolish(sinama.Window.window))
        const sag = findChild(ekran, "kartBiliyorum")
        compare(sag.opacity, 0.5)
        Bildirim.acik = false
        mouseClick(sag)
        verify(Bildirim.acik)
        compare(findChild(ekran, "kartTekrarBilgisi").text, "Yeni kelime")
    }

    function test_tekrar_bos() {
        failOnWarning(/.*/)
        verify(Sinama.tohumla("bos"))
        Gezgin.kok("Kelimeler")
        tryVerify(() => yigin.currentItem && !yigin.busy)
        const ekran = yigin.currentItem
        compare(findChild(ekran, "sekme_tekrar").text, "Tekrar · 0")
        mouseClick(findChild(ekran, "sekme_tekrar"))
        tryVerify(() => findChild(ekran, "tekrarDurumKarti").visible)
        compare(findChild(ekran, "tekrarDurumBasligi").text, "Henüz kart yok")
        compare(findChild(ekran, "tekrarDurumMetni").text, "Kitapta bir kelimeye bastıkça kartların burada birikir.")
        verify(!findChild(ekran, "kelimelerimeDon").visible)
        keyClick(Qt.Key_Space)
        compare(ekran.tekrar.durum, TekrarDenetleyici.Bos)

        // Yalnız ilgili TDV maddesi olan kelimenin kartı yok; nedeni sağdaki kartta.
        yigin.clear()
        verify(Sinama.tohumla("ilgili"))
        const e = ekranAc_ilgili()
        compare(e.tekrar.durum, TekrarDenetleyici.Bos)
        verify(!findChild(e, "kartBiliyorum").enabled)
        compare(findChild(e, "kartTekrarBilgisi").text, "Sözlükte kendi maddesi yok; kartı sorulmaz")
    }
    function ekranAc_ilgili() {
        Gezgin.kok("Kelimeler")
        tryVerify(() => yigin.currentItem && !yigin.busy)
        yigin.currentItem.model.bolum = 1
        tryVerify(() => satir(yigin.currentItem, 0) !== null)
        return yigin.currentItem
    }

    // Eşitlemeden gelen metin kartta düz yazıdır.
    function test_tekrar_zararli_metin() {
        failOnWarning(/.*/)
        verify(Sinama.tohumla("zararli"))
        const ekran = tekrarAc(false)
        keyClick(Qt.Key_Space)
        tryVerify(() => findChild(ekran, "kartMetni_tdv") !== null)
        for (const ad of ["soruKelimesi", "soruCumlesi", "kartMetni_tdv", "kartEtiketi_tdv"]) {
            const o = findChild(ekran, ad)
            verify(o.text.toLowerCase().indexOf("<b>x</b>") >= 0 || o.text.indexOf("<B>X</B>") >= 0, ad + ": " + o.text)
            compare(o.textFormat, Text.PlainText, ad)
        }
    }

    // En dar pencere (960 × 640): sekmeler, arama ve kart taşmaz; uzun içerikte düğmeler görünür kalır, bildirim onları örtmez.
    function test_tekrar_dar_pencere() {
        const ekran = ekranAc(false)
        ekran.StackView.view.anchors.fill = undefined
        yigin.width = 960
        yigin.height = 640
        verify(waitForPolish(sinama.Window.window))
        const sekme = findChild(ekran, "sekme_tekrar")
        const ara = findChild(ekran, "kelimeAramasi")
        const sekmeSag = sekme.mapToItem(ekran, sekme.width, 0).x
        verify(ara.mapToItem(ekran, 0, 0).x >= sekmeSag + 8, "arama sekmelere biniyor")
        verify(ara.width >= 160)
        mouseClick(sekme)
        keyClick(Qt.Key_Space)
        const d = findChild(ekran, "biliyorumDugmesi")
        const alt = d.mapToItem(ekran, 0, d.height).y
        verify(alt <= 640 - 32 - 44, "bildirim düğmeyi örter: " + alt)
        const kart = findChild(ekran, "soruKarti")
        verify(kart.mapToItem(ekran, 0, 0).x >= 27)
        // Mana açılınca içerik kendiliğinden kayar: ya tamamı görünür ya da görünür alanın üst üçte birinden başlar.
        const alan = findChild(ekran, "tekrarKaydirma"), mana = findChild(ekran, "manaPaneli")
        const ustu = alan.contentY
        yigin.height = 480
        for (const k of ["tefekkür", "ihlâs", "hikmet"]) {   // hikmet: yalnız TDV, manası beklemeden gelir
            keyClick(Qt.Key_Space)
            keyClick(Qt.Key_2)
            compare(kelime(ekran), k)
        }
        verify(waitForPolish(sinama.Window.window))
        compare(alan.contentY, ustu)   // soru baştan
        keyClick(Qt.Key_Space)
        tryVerify(() => alan.contentY > ustu, 2000, "kaymadı")
        tryVerify(() => mana.mapToItem(alan, 0, mana.height).y <= alan.height
                        || mana.mapToItem(alan, 0, 0).y <= alan.height * 0.36)
        // Okur kendisi kaydırınca yerine dönülmez.
        for (let i = 0; i < 6; ++i)
            keyClick(Qt.Key_Up)
        const y = alan.contentY
        wait(400)
        compare(alan.contentY, y)
        // İpucu bildirimin yerinde: bildirim varken gizlenir.
        const ipucu = findChild(ekran, "tekrarIpucu")
        verify(Bildirim.acik)
        verify(!ipucu.visible)
        Bildirim.eylemiKapat()
        verify(ipucu.visible)
        keyClick(Qt.Key_2)
        verify(Bildirim.acik)
        keyClick(Qt.Key_Space)
        verify(!ipucu.visible || ipucu.mapToItem(ekran, 0, ipucu.height).y <= yigin.height - 32 - 44)
        yigin.anchors.fill = sinama
    }

    function test_bildirim_eylemsiz_eskisi_gibi() {
        let sayi = 0
        Bildirim.goster("a", 500, "Geri al", () => ++sayi)
        const dugme = findChild(Bildirim, "bildirimEylemi")
        verify(dugme.visible)
        Bildirim.goster("b")
        verify(!dugme.visible)
        compare(Bildirim.eylemMetni, "")
        Bildirim.eylemiKapat()
        verify(Bildirim.acik)   // eylemsiz bildirim durur
        Bildirim.goster("c", 500, "Geri al", () => ++sayi)
        mouseClick(dugme)
        compare(sayi, 1)
        verify(!Bildirim.acik)
    }
}
