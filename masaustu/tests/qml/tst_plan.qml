import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Plan ekranı (okuma araçları Task 11): gerçek ekran, gerçek veri iş parçacığı (geçici dizin; planlar `durum`'a
// doğrudan yazılır — qml_veri_main.cpp planlarlaSifirla), sabit saatli PlanDenetleyici (2026-12-05T14:00, Cumartesi).
// İki plan: Mektubat (bugünkü hedefi geçilmiş: tamam) ve Sözler (bugünkü aralığın %60'ı okunmuş: etkin plan).
TestCase {
    id: sinama
    name: "PlanEkrani"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"
    readonly property string mektubat: "herkul:risale:mektubat"
    readonly property string saat: "2026-12-05T14:00:00"
    readonly property int sozlerBolumu: 3
    property var kap: null
    property var denetleyici: null

    Component {
        id: kayitEkrani
        Item {
            objectName: "kayitEkrani"
            property string kitap
        }
    }
    Component {
        id: bosEkran
        Item { objectName: "bosEkran" }
    }
    Component {
        id: sahteOrman
        Item { objectName: "ormanEkrani" }
    }
    Component {
        id: kapBileseni
        Item {}
    }

    StackView {
        id: yigin
        anchors.fill: parent
    }

    function init() {
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        kap = kapBileseni.createObject(sinama)
    }

    function cleanup() {
        // Ekran (ve denetleyiciye bağlamaları) denetleyicinin kabından önce yok olur.
        yigin.clear(StackView.Immediate)
        wait(50)
        denetleyici = null
        kap.destroy()
        kap = null
    }

    // Sözler: dün (4 Aralık) hedefi bölüm başı, bugün (5 Aralık) bölümün ortası (5k); okur 3k'da → kesir 0,6.
    // Mektubat: bugün hedefi 2000, okur 3000'de → tamam. Pzt–Cum gün özetleri tuvaldeki çubuklar.
    function tipikTohum() {
        Varlik.kulliyatGerek(sinama)
        const k = Math.floor(Sinama.bolumMetni(sozler, sozlerBolumu, 0, 10000000).length / 10)
        verify(k >= 100)
        return {
            planlar: [
                { kitap: sozler, baslik: "Sözler", gunler: [
                    { tarih: "2026-12-04", bolum: sozlerBolumu, ofset: 0 },
                    { tarih: "2026-12-05", bolum: sozlerBolumu, ofset: 5 * k },
                    { tarih: "2026-12-06", bolum: sozlerBolumu + 1, ofset: 0 }] },
                { kitap: mektubat, baslik: "Mektubat", gunler: [
                    { tarih: "2026-12-04", bolum: 1, ofset: 0 },
                    { tarih: "2026-12-05", bolum: 1, ofset: 2000 }] }
            ],
            konumlar: { "herkul:risale:sozler": { bolum: sozlerBolumu, ofset: 3 * k },
                        "herkul:risale:mektubat": { bolum: 1, ofset: 3000 } },
            okunanGunler: ["2026-12-01", "2026-12-02", "2026-12-03", "2026-12-04"],
            gunOzetleri: [{ tarih: "2026-11-30", buyume: 0.71 }, { tarih: "2026-12-01", buyume: 0.91 },
                          { tarih: "2026-12-02", buyume: 0.38 }, { tarih: "2026-12-03", buyume: 0.2, tamam: true },
                          { tarih: "2026-12-04", buyume: 0.556 }]
        }
    }

    function ekranAc(tohum, altinda) {
        verify(Sinama.planlarlaSifirla(tohum))
        const d = Sinama.planDenetleyici(saat, kap)
        verify(d)
        denetleyici = d
        if (altinda)
            Gezgin.kok(bosEkran)
        else
            yigin.clear()
        if (altinda)
            Gezgin.ac("Plan", { denetleyici: d, okumaEkrani: kayitEkrani })
        else
            Gezgin.kok("Plan", { denetleyici: d, okumaEkrani: kayitEkrani })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "planEkrani", 5000)
        tryVerify(() => !yigin.busy)
        const e = yigin.currentItem
        tryVerify(() => e.plan.hazir, 10000)
        waitForRendering(e)
        return e
    }

    function test_tuval_metinleri() {
        failOnWarning(/.*/)
        const e = ekranAc(tipikTohum())
        compare(findChild(e, "ekranAltBasligi").text, "Okuma planı")
        compare(findChild(e, "ekranAltBasligi").punto, 13)
        const baslik = findChild(e, "planBasligi")
        compare(baslik.punto, 36)
        verify(baslik.text.startsWith("Bugün ") && baslik.text.endsWith(" sayfa daha"), baslik.text)
        const basla = findChild(e, "okumayaBaslaDugmesi")
        verify(basla.visible)
        compare(basla.text, "Okumaya başla")
        compare(basla.height, 46)
        compare(basla.punto, 15)
        compare(basla.agirlik, 700)
        compare(basla.yatayBosluk, 22)
        // Tuvaldeki düğmenin genişliği CSS kenarını da içerir (yazı + 2 × 22 + 2 × kalın).
        compare(basla.width, basla.implicitContentWidth + 2 * 22 + 2 * Tema.kalin)
        const basliklar = { hedefBasligi: "Bugünkü hedef", haftaBasligi: "Bu hafta", seriBasligi: "Okuma serisi",
                            kitaplarBasligi: "Plandaki kitaplar" }
        for (const ad in basliklar) {
            compare(findChild(e, ad).text, basliklar[ad])
            compare(findChild(e, ad).punto, 18)
        }
        const adlar = ["Pzt", "Sal", "Çar", "Per", "Cum", "Cmt", "Paz"]
        for (let i = 0; i < 7; ++i)
            compare(findChild(e, "gunAdi_" + i).text, adlar[i])
        compare(findChild(e, "seriSayisi").text, "4 gün")
        compare(findChild(e, "seriSayisi").punto, 52)
        compare(findChild(e, "seriSatiri").text, "Bugün de okursan 5 gün olur.")
        compare(findChild(e, "hedefKitapSatiri").text, "Sözler · " + Sinama.bolumBasligi(sozler, sozlerBolumu))
        verify(/^s\. \d+'(den|dan|ten|tan) s\. \d+'(e|a|ye|ya)$/.test(findChild(e, "hedefAralikSatiri").text),
               findChild(e, "hedefAralikSatiri").text)
        compare(findChild(e, "hedefBitisSatiri").text, "Plan bitişi: 6 Aralık")
        compare(findChild(e, "kitapAdi_0").text, "Mektubat")
        compare(findChild(e, "kitapAdi_1").text, "Sözler")
        compare(findChild(e, "kitapAdi_0").agirlik, 700)
        verify(!findChild(e, "bosMetin").visible)
        // Üç panel tek satırda, eşit genişlik ve yükseklik; kitaplar paneli altta tam genişlikte (1440: 36 + 3 × 441,33).
        const p = ["hedefPaneli", "haftaPaneli", "seriPaneli"].map(ad => findChild(e, ad))
        for (const x of p) {
            verify(x.visible)
            fuzzyCompare(x.width, (1440 - 72 - 44) / 3, 0.5)
            compare(x.y, p[0].y)
            compare(x.height, p[0].height)
        }
        fuzzyCompare(p[1].x - p[0].x, p[0].width + 22, 0.5)
        const kitaplar = findChild(e, "kitaplarPaneli")
        compare(kitaplar.width, 1440 - 72)
        compare(kitaplar.mapToItem(e, 0, 0).y, p[0].mapToItem(e, 0, p[0].height).y + 22)
        // Gövde üst çubuğun 28 px altında başlar; paneller 36 px içeride.
        compare(p[0].mapToItem(e, 0, 0).y, findChild(e, "planGovdesi").y + 28)
        compare(p[0].mapToItem(e, 0, 0).x, 36)
    }

    function test_halka_orani() {
        const e = ekranAc(tipikTohum())
        const halka = findChild(e, "halka")
        tryVerify(() => Math.abs(halka.dolguAcisi - 0.6 * 360) <= 1, 5000, "açı " + halka.dolguAcisi)
        fuzzyCompare(halka.izAcisi, 360 - halka.dolguAcisi, 0.001)
        compare(halka.width, 120)
        compare(findChild(e, "halkaIci").width, 92)
        compare(findChild(e, "halkaYazisi").punto, 22)
        verify(/^\d+\/\d+$/.test(findChild(e, "halkaYazisi").text), findChild(e, "halkaYazisi").text)
    }

    function test_cubuk_yukseklikleri() {
        const e = ekranAc(tipikTohum())
        // Pzt–Cum gün özetlerinden (Per tamam → 96); Cmt bugün: canlı büyüme (Sözler 0,6 ve Mektubat 1 → 0,8), soluk.
        const beklenen = [70, 88, 40, 96, 56, 78, 6]
        for (let i = 0; i < 7; ++i) {
            const c = findChild(e, "cubuk_" + i)
            compare(c.height, beklenen[i], "çubuk " + i)
            compare(c.color, i < 6 ? Tema.vurgu : Tema.yuzey2)
            compare(c.opacity, i === 5 ? 0.55 : 1)
            // Alta hizalı: bütün çubukların altı aynı.
            compare(c.y + c.height, findChild(e, "cubuk_0").y + findChild(e, "cubuk_0").height)
        }
        compare(findChild(e, "haftaCubuklari").height, 124)
    }

    function test_okumaya_basla_kitabi_acar() {
        const e = ekranAc(tipikTohum())
        mouseClick(findChild(e, "okumayaBaslaDugmesi"))
        tryVerify(() => yigin.currentItem.objectName === "kayitEkrani")
        compare(yigin.currentItem.kitap, sozler)
    }

    // Bugünkü hedef panelinin başlık satırında `Orman →` (masaüstü Orman Task 12): Orman ekranını açar (fare, klavye).
    function test_orman_baglantisi() {
        const e = ekranAc(tipikTohum())
        e.ormanEkrani = bosEkran
        const b = findChild(e, "ormanBaglantisi")
        verify(b && b.visible)
        compare(b.text, "Orman →")
        const baslik = findChild(e, "hedefBasligi")
        fuzzyCompare(b.mapToItem(e, 0, b.baselineOffset).y, baslik.mapToItem(e, 0, baslik.baselineOffset).y, 0.5)
        const panel = findChild(e, "hedefPaneli")
        fuzzyCompare(b.mapToItem(panel, b.width, 0).x, panel.width - e.ic, 0.5)
        mouseClick(b)
        tryVerify(() => yigin.currentItem.objectName === "bosEkran")
        yigin.pop(null, StackView.Immediate)
        tryVerify(() => yigin.currentItem === e)
        b.forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryVerify(() => yigin.currentItem.objectName === "bosEkran")
    }

    // Orman → Plan → "Orman →" yığını büyütmez, alttaki Orman'a döner.
    function test_orman_baglantisi_geri_doner() {
        const e = ekranAc(tipikTohum())
        e.ormanEkrani = bosEkran
        yigin.clear()
        Gezgin.kok(sahteOrman)
        Gezgin.ac("Plan", { denetleyici: denetleyici, okumaEkrani: kayitEkrani, ormanEkrani: bosEkran })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "planEkrani" && !yigin.busy)
        compare(yigin.depth, 2)
        mouseClick(findChild(yigin.currentItem, "ormanBaglantisi"))
        tryVerify(() => !yigin.busy && yigin.currentItem.objectName === "ormanEkrani")
        compare(yigin.depth, 1)
    }

    function test_plan_yok_bos_hal() {
        const e = ekranAc({})
        compare(findChild(e, "planBasligi").text, "Okuma planı yok")
        const bos = findChild(e, "bosMetin")
        verify(bos.visible)
        compare(bos.text, "Henüz okuma planın yok. Sorumlun Orman Takip'ten plan atayınca burada görünür.")
        verify(!findChild(e, "okumayaBaslaDugmesi").visible)
        for (const ad of ["hedefPaneli", "haftaPaneli", "seriPaneli", "kitaplarPaneli"])
            verify(!findChild(e, ad).visible, ad)
    }

    // Verilen denetleyici kullanılır, ekranın kendi (duvar saatli) denetleyicisi hiç kurulmaz; verilmezse kurulur ve
    // ilk bağlamalar (denetleyici henüz yokken) uyarı vermez.
    function test_varsayilan_denetleyici_yalniz_verilmezse() {
        const e = ekranAc(tipikTohum())
        compare(e.plan, denetleyici)
        compare(findChild(e, "varsayilanDenetleyici"), null)

        failOnWarning(/.*/)
        Gezgin.kok("Plan", { okumaEkrani: kayitEkrani })
        tryVerify(() => yigin.currentItem && yigin.currentItem !== e && yigin.currentItem.objectName === "planEkrani"
                  && !yigin.busy)
        const v = yigin.currentItem
        verify(v.plan !== null)
        compare(v.plan, findChild(v, "varsayilanDenetleyici"))
        tryVerify(() => v.plan.tikEtkin())
        // Verilen denetleyici ekrandan uzun yaşar: ekran kalkarken uyarısız durdurulur.
        tryVerify(() => !denetleyici.tikEtkin())
    }

    // Açılınca planlar istenir ve dakika saati çalışır; üstüne başka ekran gelince durur, geri dönünce yeniden istenir.
    function test_ekran_acilinca_yeniler() {
        const once = Sinama.planIstekleri
        const e = ekranAc(tipikTohum(), true)
        tryVerify(() => Sinama.planIstekleri === once + 1)
        verify(e.plan.tikEtkin())
        mouseClick(findChild(e, "okumayaBaslaDugmesi"))
        tryVerify(() => yigin.currentItem.objectName === "kayitEkrani" && !yigin.busy)
        tryVerify(() => !e.plan.tikEtkin())
        compare(Sinama.planIstekleri, once + 1)
        Gezgin.geri()
        tryVerify(() => yigin.currentItem === e && !yigin.busy)
        tryVerify(() => e.plan.tikEtkin())
        compare(Sinama.planIstekleri, once + 2)
        // Esc geri döner (altta boş ekran).
        e.forceActiveFocus()
        keyClick(Qt.Key_Escape)
        tryVerify(() => yigin.currentItem.objectName === "bosEkran" && !yigin.busy)
        tryVerify(() => !denetleyici.tikEtkin())
    }
}
