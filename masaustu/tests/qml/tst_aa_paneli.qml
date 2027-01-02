import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama

// Aa paneli tek başına (okuma ekranı olmadan): Okur'un geniş seçenekleri (`genisSecenekler`: sekiz arka plan, kâğıt dokusu,
// genişlik kaydırıcısı) ve Okur Sunum'da kalan eski hâli. Okuma ekranındaki davranışı tst_okuma'dadır.
TestCase {
    id: sinama
    name: "AaPaneli"
    width: 1200
    height: 1000
    visible: true
    when: windowShown

    Component {
        id: kapBileseni
        Item {
            property alias panel: aa
            property alias dugme: acan
            width: 1200
            height: 1000
            Item { id: acan; x: 1100; y: 10; width: 60; height: 40 }
            AaPaneli { id: aa }
        }
    }
    SignalSpy { id: degisti; target: Ayarlar; signalName: "degisti" }

    readonly property var temaAdlari: ["temaAydinlik", "temaSepya", "temaAdacayi", "temaKul", "temaParsomen", "temaKaranlik",
                                       "temaKestane", "temaGece"]
    readonly property var temalar: [0, 1, 4, 5, 3, 2, 6, 7]

    function init() {
        Ayarlar.temaKipi = 0
        Ayarlar.okumaTemasi = 0
        Ayarlar.metinGenisligi = 0
        Ayarlar.kagitDokusu = false
        Ayarlar.punto = 19
        Ayarlar.kitapYazisi = 2
        Ayarlar.ciftSayfa = false
    }
    function cleanup() { init() }

    function ac(ozellikler, yukseklik) {
        const kap = createTemporaryObject(kapBileseni, sinama, { height: yukseklik ?? 1000 })
        for (const ad in ozellikler ?? {})
            kap.panel[ad] = ozellikler[ad]
        kap.panel.ac(kap.dugme)
        tryVerify(() => kap.panel.opened)
        waitForRendering(kap.panel.contentItem)
        return kap.panel
    }
    function genis(w, cift, yukseklik) {
        return ac({ genisSecenekler: true, alanGenisligi: w ?? 1920, ciftGorunum: cift ?? false }, yukseklik)
    }
    function bul(panel, ad) { return findChild(panel.contentItem, ad) }
    function seciliGenislik(panel) {
        return ["genislikOtomatik", "genislikDar", "genislikNormal", "genislikGenis", "genislikTam"]
            .filter(ad => bul(panel, ad) && bul(panel, ad).secili)
    }
    // Bölüm başlığının sağındaki değer (ekrandaki ölçü).
    function deger(panel) { return bul(panel, "genislikDegeri").text }

    // Okur Sunum: panel bugünkü gibi.
    function test_eski_hali() {
        const p = ac({})
        compare(p.width, 312)
        for (const [ad, tema] of [["temaAydinlik", 0], ["temaSepya", 1], ["temaKaranlik", 2]]) {
            const k = bul(p, ad)
            verify(k && k.visible, ad)
            compare(k.width, (312 - 2 * Tema.kalin - 48 - 20) / 3)
            compare(findChild(k, ad + "Ornegi").height, 56)
            mouseClick(k)
            compare(Ayarlar.okumaTemasi, tema)
        }
        verify(bul(p, "temaAydinlik").x < bul(p, "temaSepya").x && bul(p, "temaSepya").x < bul(p, "temaKaranlik").x)
        for (const ad of ["temaParsomen", "temaAdacayi", "temaKul", "temaKestane", "temaGece", "genislikOtomatik", "genislikTam"])
            verify(!bul(p, ad), ad)
        verify(!bul(p, "dokuAnahtari").visible)
        verify(!bul(p, "genislikKaydirici").visible)
        compare(p.olcuOnizleme, -1)
        const dilim = bul(p, "genislikDar").width
        for (const [ad, basamak, px] of [["genislikDar", 0, 560], ["genislikGenis", 2, 780], ["genislikNormal", 1, 660]]) {
            compare(bul(p, ad).width, dilim)
            mouseClick(bul(p, ad))
            compare(Ayarlar.sayfaGenisligi, basamak)
            compare(Ayarlar.metinGenisligi, px)
            verify(bul(p, ad).secili)
        }
    }

    function test_arka_planlar() {
        const p = genis()
        compare(p.width, 360)
        compare(Tema.okumaTemalari.map(t => t.tema), temalar)
        let once = null
        for (let i = 0; i < 8; ++i) {
            const k = bul(p, temaAdlari[i])
            verify(k && k.visible, temaAdlari[i])
            compare(k.text, Tema.okumaTemalari[i].ad)
            const ornek = findChild(k, temaAdlari[i] + "Ornegi")
            compare(ornek.height, 44)
            verify(Qt.colorEqual(ornek.color, Tema.okumaTemalari[i].zemin))
            // 4 × 2, sırayla.
            const y = k.mapToItem(p.contentItem, 0, 0)
            if (once)
                verify(i % 4 === 0 ? y.y > once.y && y.x < once.x : y.y === once.y && y.x > once.x, temaAdlari[i])
            once = y
            degisti.clear()
            const ayni = Ayarlar.okumaTemasi === temalar[i]
            mouseClick(k)
            compare(Ayarlar.okumaTemasi, temalar[i])
            compare(degisti.count, ayni ? 0 : 1)
            verify(k.secili)
            compare(ornek.border.width, 2)
            compare(temaAdlari.filter(ad => bul(p, ad).secili).length, 1)
            // Ad sığar: kutusundan taşmaz.
            verify(findChild(k, temaAdlari[i] + "Adi").contentWidth <= k.width, k.text)
        }
    }

    function test_arka_plan_klavyesi() {
        const p = genis()
        const odakta = (ad) => verify(bul(p, ad).activeFocus && bul(p, ad).visualFocus,
                                      "beklenen " + ad + ", odakta " + p.contentItem.Window.activeFocusItem)
        bul(p, "temaAydinlik").forceActiveFocus(Qt.TabFocusReason)
        for (let i = 1; i < 8; ++i) {
            keyClick(Qt.Key_Right)
            odakta(temaAdlari[i])
        }
        keyClick(Qt.Key_Up)
        odakta("temaKul")
        keyClick(Qt.Key_Left)
        odakta("temaAdacayi")
        keyClick(Qt.Key_Down)
        odakta("temaKestane")
        keyClick(Qt.Key_Space)
        compare(Ayarlar.okumaTemasi, 6)
        keyClick(Qt.Key_Down)   // alt satırın altı: sonraki denetim
        odakta("dokuAnahtari")
        keyClick(Qt.Key_Space)
        compare(Ayarlar.kagitDokusu, true)
        keyClick(Qt.Key_Return)
        compare(Ayarlar.kagitDokusu, false)
        keyClick(Qt.Key_Up)
        odakta("temaGece")
        // Sekme sırası: bütün seçenekler, kaydırıcı genişlik düğmelerinden sonra.
        bul(p, "temaAydinlik").forceActiveFocus(Qt.TabFocusReason)
        for (const ad of temaAdlari.slice(1).concat(["dokuAnahtari", "puntoEksi", "puntoArti", "satirSik", "satirNormal", "satirFerah",
                          "genislikOtomatik", "genislikDar", "genislikNormal", "genislikGenis", "genislikTam", "genislikKaydirici",
                          "yaziLora", "yaziLiterata", "yaziSouven", "duzenTek", "duzenCift", "temaAydinlik"])) {
            keyClick(Qt.Key_Tab)
            odakta(ad)
        }
        keyClick(Qt.Key_Up)   // üst satırın üstü: önceki denetim (sona döner)
        odakta("duzenCift")
    }

    function test_kagit_dokusu_anahtari() {
        const p = genis()
        const a = bul(p, "dokuAnahtari")
        verify(a.visible)
        compare(a.Accessible.name, "Kâğıt dokusu")
        mouseClick(a)
        compare(Ayarlar.kagitDokusu, true)
        verify(a.acik)
        mouseClick(bul(p, "dokuEtiketi"))
        compare(Ayarlar.kagitDokusu, false)
    }

    function test_genislik_dugmeleri() {
        const p = genis(1920)
        compare(seciliGenislik(p), ["genislikOtomatik"])
        compare(deger(p), "800 px · satırda ≈ 87 harf")
        for (const [ad, g, px] of [["genislikDar", 560, 560], ["genislikNormal", 660, 660], ["genislikGenis", 780, 780],
                                   ["genislikTam", -1, 1600], ["genislikOtomatik", 0, 800]]) {
            degisti.clear()
            mouseClick(bul(p, ad))
            compare(Ayarlar.metinGenisligi, g)
            compare(degisti.count, 1)
            compare(seciliGenislik(p), [ad])
            verify(deger(p).startsWith(px + " px"), deger(p))
            tryCompare(bul(p, "genislikKaydirici"), "value", px)
        }
        Ayarlar.metinGenisligi = 1000   // kendi genişliği: beşi de değil
        compare(seciliGenislik(p), [])
        compare(bul(p, "genislikKaydirici").value, 1000)
        // Pencereye sığmayan seçim: ekranda görünen ölçü yazar.
        p.alanGenisligi = 1100
        verify(deger(p).startsWith("788 px"), deger(p))
        compare(Ayarlar.metinGenisligi, 1000)
    }

    // Her dilim yazısına göre geniş; bölüm adı ile değeri binişmez (yazılar ortalıdır, taşsa kesilmezdi).
    function test_genislik_dilimleri_sigar() {
        Ayarlar.metinGenisligi = -1
        Ayarlar.punto = 15
        Ayarlar.kitapYazisi = 1   // en uzun değer: "1600 px · satırda ≈ 252 harf"
        const p = genis(1920)
        let son = 0
        for (const ad of ["genislikOtomatik", "genislikDar", "genislikNormal", "genislikGenis", "genislikTam"]) {
            const d = bul(p, ad)
            mouseClick(d)   // seçiliyken kalın: en geniş hâli
            const yazi = findChild(d, ad + "Yazisi")
            verify(yazi.contentWidth + 16 <= d.width, ad + ": " + yazi.contentWidth + " / " + d.width)
            fuzzyCompare(d.x, son === 0 ? 3 : son, 0.01)
            son = d.x + d.width
        }
        fuzzyCompare(son, 360 - 2 * Tema.kalin - 48 - 3, 0.01)
        Ayarlar.metinGenisligi = -1
        const olcu = bul(p, "genislikDegeri"), ad = olcu.parent.children[0]
        verify(ad.x + ad.contentWidth + 8 <= olcu.x, (ad.x + ad.contentWidth) + " / " + olcu.x)
    }

    function kaydir(k, oran) { mouseMove(k, 8 + oran * (k.width - 16), k.height / 2) }

    function test_kaydirici() {
        const p = genis(1920)
        const k = bul(p, "genislikKaydirici")
        verify(k.visible && k.enabled)
        compare(k.from, 560)
        compare(k.to, 1600)
        degisti.clear()
        const tut = (oran) => mousePress(k, 8 + oran * (k.width - 16), k.height / 2)
        tut((800 - 560) / 1040)
        for (const oran of [0.3, 0.45, 0.6]) {
            kaydir(k, oran)
            const px = 560 + oran * 1040
            verify(Math.abs(p.olcuOnizleme - px) <= 8, p.olcuOnizleme + " / " + px)
            compare(p.olcuOnizleme % 10, 0)
            verify(deger(p).startsWith(p.olcuOnizleme + " px"), deger(p))
            compare(Ayarlar.metinGenisligi, 0)
        }
        compare(degisti.count, 0)
        const secilen = p.olcuOnizleme
        mouseRelease(k, 8 + 0.6 * (k.width - 16), k.height / 2)
        compare(Ayarlar.metinGenisligi, secilen)
        compare(degisti.count, 1)
        compare(p.olcuOnizleme, -1)
        compare(k.value, secilen)
        // Sonra düğmeler kaydırıcıyı oynatır.
        mouseClick(bul(p, "genislikDar"))
        compare(k.value, 560)
        // Sona dayanınca Tam.
        degisti.clear()
        tut(0)
        kaydir(k, 0.5)
        kaydir(k, 1)
        compare(p.olcuOnizleme, 1600)
        mouseRelease(k, k.width - 8, k.height / 2)
        compare(Ayarlar.metinGenisligi, -1)
        compare(degisti.count, 1)
        // Basıp oynatmadan bırakmak yazmaz.
        degisti.clear()
        tut(1)
        mouseRelease(k, k.width - 8, k.height / 2)
        compare(degisti.count, 0)
    }

    // Pencereye sığmayan seçimde tutamak sonda durur; basıp bırakmak seçimi Tam'a çevirmez.
    function test_kaydirici_sigmayan_secim() {
        Ayarlar.metinGenisligi = 1200
        const p = genis(1366)
        const k = bul(p, "genislikKaydirici")
        compare(k.to, 1054)
        compare(k.value, 1054)
        mousePress(k, k.width - 8, k.height / 2)
        mouseRelease(k, k.width - 8, k.height / 2)
        compare(Ayarlar.metinGenisligi, 1200)
        // Başka ölçüden sonuna kadar sürüklemek 1054 px'te de Tam'dır.
        Ayarlar.metinGenisligi = 660
        mousePress(k, 8, k.height / 2)
        kaydir(k, 0.5)
        kaydir(k, 1.2)
        mouseRelease(k, k.width + 30, k.height / 2)
        compare(Ayarlar.metinGenisligi, -1)
    }

    function test_kaydirici_esc() {
        const p = genis(1920)
        const k = bul(p, "genislikKaydirici")
        degisti.clear()
        mousePress(k, 8 + 0.23 * (k.width - 16), k.height / 2)
        kaydir(k, 0.5)
        verify(p.olcuOnizleme > 1000)
        keyClick(Qt.Key_Escape)
        compare(p.olcuOnizleme, -1)
        compare(k.value, 800)
        verify(p.opened)
        kaydir(k, 0.7)   // fare hâlâ basılı
        compare(p.olcuOnizleme, -1)
        compare(k.value, 800)
        mouseRelease(k, 8 + 0.7 * (k.width - 16), k.height / 2)
        compare(k.value, 800)
        compare(degisti.count, 0)
        compare(Ayarlar.metinGenisligi, 0)
        // Yeni basış yeniden çalışır; basılı değilken Esc paneli kapatır.
        mousePress(k, 8 + 0.23 * (k.width - 16), k.height / 2)
        kaydir(k, 0.5)
        mouseRelease(k, 8 + 0.5 * (k.width - 16), k.height / 2)
        compare(degisti.count, 1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !p.visible)
    }

    // Sürerken panel kapanırsa (ör. ekran değişir) vazgeçilir.
    function test_kaydirici_panel_kapanirsa() {
        const p = genis(1920)
        const k = bul(p, "genislikKaydirici")
        mousePress(k, 8 + 0.23 * (k.width - 16), k.height / 2)
        kaydir(k, 0.5)
        p.close()
        tryVerify(() => !p.visible)
        compare(p.olcuOnizleme, -1)
        mouseRelease(sinama, 900, 500)
        compare(Ayarlar.metinGenisligi, 0)
    }

    // Klavyede doğrudan yazar; 20 px'lik adımlar basamaklarda takılmaz.
    function test_kaydirici_klavyesi() {
        Ayarlar.metinGenisligi = 560
        const p = genis(1920)
        const k = bul(p, "genislikKaydirici")
        k.forceActiveFocus(Qt.TabFocusReason)
        let once = k.value
        for (let i = 0; i < 60 && Ayarlar.metinGenisligi !== -1; ++i) {
            keyClick(Qt.Key_Right)
            verify(k.value > once, "takıldı: " + once)
            once = k.value
        }
        compare(Ayarlar.metinGenisligi, -1)
        for (let i = 0; i < 60 && Ayarlar.metinGenisligi !== 560; ++i) {
            keyClick(Qt.Key_Left)
            verify(k.value < once, "takıldı: " + once)
            once = k.value
        }
        compare(Ayarlar.metinGenisligi, 560)
        verify(k.visualFocus)   // odak halkası tuşlarla da durur
        // Fareyle sürerken basılan tuş yazmaz, sürüklemeyi bitirmez.
        degisti.clear()
        mousePress(k, 8, k.height / 2)
        kaydir(k, 0.4)
        keyClick(Qt.Key_Right)
        kaydir(k, 0.5)
        compare(p.olcuOnizleme, 1080)
        compare(degisti.count, 0)
        mouseRelease(k, 8 + 0.5 * (k.width - 16), k.height / 2)
        compare(degisti.count, 1)
        compare(Ayarlar.metinGenisligi, 1080)
        keyClick(Qt.Key_Return)   // düğme değil: hata vermez
        keyClick(Qt.Key_Down)
        verify(bul(p, "yaziLora").activeFocus)
    }

    // Ekran okuyucunun artır / azalt eylemi de ok tuşları gibi yazar; söylenen değer ayarda kalır.
    function test_kaydirici_erisim_eylemi() {
        const p = genis(1920)
        const k = bul(p, "genislikKaydirici")
        for (const [eylem, px] of [["Increase", 820], ["Increase", 840], ["Decrease", 820]]) {
            verify(Sinama.erisimEylemi(k, eylem))
            compare(Ayarlar.metinGenisligi, px)
            compare(k.value, px)
        }
    }

    // Çift sayfada dar pencere: kaydırıcı kapalı, nedeni altında; değer ekranda görünendir.
    function test_cift_sayfa() {
        const p = genis(1366, true)
        const k = bul(p, "genislikKaydirici"), not = bul(p, "genislikNotu")
        verify(deger(p).startsWith("549 px"), deger(p))
        verify(!k.enabled)
        verify(not.visible)
        compare(not.text, "Çift sayfada metin pencereye sığdığı kadar geniştir.")
        p.alanGenisligi = 1920
        verify(k.enabled && !not.visible)
        compare(k.to, 826)
        verify(deger(p).startsWith("800 px"), deger(p))
        mousePress(k, k.width - 8, k.height / 2)
        kaydir(k, 0.6)
        kaydir(k, 1.2)
        mouseRelease(k, k.width + 30, k.height / 2)
        compare(Ayarlar.metinGenisligi, 830)   // Tam değil
        verify(deger(p).startsWith("826 px"), deger(p))
    }

    // Alçak pencerede içi kayar, odaktaki görünür kalır.
    function test_alcak_pencere() {
        const p = genis(1200, false, 600)
        const govde = p.contentItem
        verify(p.y + p.height <= 600 - 16)
        verify(govde.contentHeight > govde.height)
        bul(p, "temaAydinlik").forceActiveFocus(Qt.TabFocusReason)
        for (let i = 0; i < 26; ++i) {
            const o = govde.Window.activeFocusItem
            const y = o.mapToItem(govde, 0, 0).y
            verify(y >= 0 && y + o.height <= govde.height, o.objectName + " " + y)
            keyClick(Qt.Key_Tab)
        }
        const uzun = genis(1200, false, 1000)
        compare(uzun.contentItem.contentHeight > uzun.contentItem.height, false)
        // Genişlik bölümü 800 px yüksekte kaydırmadan görünür.
        const k = bul(uzun, "genislikKaydirici")
        verify(k.mapToItem(uzun.contentItem, 0, k.height).y + uzun.y <= 800 - 16)
    }
}
