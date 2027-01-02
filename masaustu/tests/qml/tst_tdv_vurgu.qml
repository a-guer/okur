import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama

// TDV maddesinde bulma (büyük pencere): uzak paragrafa gitme, vurgunun gerçekten çizilmesi, tuşlar. Sahte sözlük sunucusu, uydurma maddeler.
TestCase {
    id: sinama
    name: "TdvVurgu"
    width: 1200
    height: 900
    visible: true
    when: windowShown

    property var bp: null

    Component {
        id: pencereBileseni
        BuyukPencere {}
    }

    function init() {
        Sinama.sifirla()
        bp = createTemporaryObject(pencereBileseni, sinama)
    }
    function cleanup() {
        bp.close()
        Tema.okumaCercevesi = false
        Ayarlar.okumaTemasi = -1
    }

    function maddeAc(ad) {
        bp.ac("tdv", ad, false)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        tryVerify(() => liste().count > 0)
        tryCompare(bp, "opacity", 1)
        waitForRendering(liste())
    }
    function parca(ad) { return findChild(bp.contentItem, ad) }
    function liste() { return parca("tdvListesi") }
    function yaz(metin) {
        for (const h of metin)
            keyClick(h)
    }
    function metinOgesi(satir) {
        const o = liste().itemAtIndex(satir)
        return o ? o.children[0] : null
    }
    // Vurgunun ilk satırı listenin görünen alanında, üst yarısındadır.
    function vurguGorunur() {
        const v = bp.soru.vurgu
        const m = metinOgesi(v.oge)
        if (!m)
            return false
        const y = m.mapToItem(liste(), 0, m.positionToRectangle(v.bas).y).y
        return y >= 0 && y < liste().height * 0.6
    }
    function secim(satir) { return metinOgesi(satir).selectedText }
    function ayniRenk(a, b) { return Math.abs(a.r - b.r) + Math.abs(a.g - b.g) + Math.abs(a.b - b.b) < 0.03 }
    // Bölgede yazı rengine en yakın noktanın uzaklığı (ince harflerde renk tam tutmaz).
    function yaziyaUzaklik(goruntu, x, y, en, boy, renk) {
        let enAz = 3
        for (let i = 0; i < en; ++i)
            for (let j = 0; j < boy; ++j) {
                const p = goruntu.pixel(x + i, y + j)
                enAz = Math.min(enAz, Math.abs(p.r - renk.r) + Math.abs(p.g - renk.g) + Math.abs(p.b - renk.b))
            }
        return enAz
    }
    function renkSayisi(goruntu, x, y, en, boy, renk) {
        let n = 0
        for (let i = 0; i < en; ++i)
            for (let j = 0; j < boy; ++j)
                if (ayniRenk(goruntu.pixel(x + i, y + j), renk))
                    ++n
        return n
    }

    // Uzak öğede yol: positionViewAtIndex + forceLayout sonrası temsilci kuruludur.
    function test_uzak_paragraf_hemen_kurulur() {
        maddeAc("uzun")
        compare(liste().count, 1501)
        compare(liste().itemAtIndex(1401), null)
        liste().positionViewAtIndex(1401, ListView.Beginning)
        liste().forceLayout()
        verify(liste().itemAtIndex(1401) !== null)
        const m = metinOgesi(1401), duz = bp.madde.ogeler[1401].duz
        const bas = duz.indexOf("taş"), son = bas + 30
        compare(m.getText(bas, son), duz.slice(bas, son))
    }

    // Vurgu odaksız da çizilir; yazı rengi aynı kalır.
    function test_vurgu_cizilir() {
        maddeAc("uzun")
        const m = metinOgesi(4)
        const duz = bp.madde.ogeler[4].duz
        const bas = duz.indexOf("altın"), son = bas + 5
        const r = m.positionToRectangle(bas), r2 = m.positionToRectangle(son)
        verify(r2.x > r.x)
        // grabImage öğeyi değil pencereden onun yerini keser; açılır penceredeki öğede yanılır. Bütün görüntüden bakılır.
        const ust = () => Math.ceil(m.mapToItem(sinama, r.x, r.y).y)
        const x = Math.ceil(m.mapToItem(sinama, r.x, r.y).x), en = Math.floor(r2.x - r.x) - 1, boy = Math.floor(r.height) - 1
        // Yazılım çiziminde (offscreen) kenar solmasının MultiEffect katmanı boş çıkar.
        liste().layer.enabled = false
        waitForRendering(liste())
        const once = grabImage(sinama)
        const yaziOnce = yaziyaUzaklik(once, x, ust(), en, boy, m.color)
        verify(yaziOnce < 0.3, yaziOnce)
        // Vurgu yarı saydamdır: beklenen renk kâğıdın üstündeki hâlidir.
        const zemin = once.pixel(x, ust()), s = m.selectionColor
        const vurgu = Qt.rgba(s.r * s.a + zemin.r * (1 - s.a), s.g * s.a + zemin.g * (1 - s.a), s.b * s.a + zemin.b * (1 - s.a), 1)
        verify(!ayniRenk(zemin, vurgu))
        compare(renkSayisi(once, x, ust(), en, boy, vurgu), 0)
        bp.soru.metin = "altın"
        compare(secim(4), "altın")
        verify(!m.activeFocus)
        wait(300)   // kayma bitsin
        const sonra = grabImage(sinama)
        verify(renkSayisi(sonra, x, ust(), en, boy, vurgu) > en * boy / 4)
        fuzzyCompare(yaziyaUzaklik(sonra, x, ust(), en, boy, m.color), yaziOnce, 0.1)
        // Kutu temizlenince kalkar.
        bp.soru.temizle()
        compare(secim(4), "")
        compare(renkSayisi(grabImage(sinama), x, ust(), en, boy, vurgu), 0)
    }

    // Sekiz okuma arka planının çerçevesinde: vurgunun altındaki yazı (soluk kaynakça da) okunur, vurgu kâğıttan ayrılır.
    function parlaklik(r) {
        const d = (v) => v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * d(r.r) + 0.7152 * d(r.g) + 0.0722 * d(r.b)
    }
    function karsitlik(a, b) {
        const x = parlaklik(a), y = parlaklik(b)
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
    }
    function ustune(s, z) { return Qt.rgba(s.r * s.a + z.r * (1 - s.a), s.g * s.a + z.g * (1 - s.a), s.b * s.a + z.b * (1 - s.a), 1) }
    function test_vurgu_okunur_data() { return Tema.okumaTemalari.map(t => ({ tag: t.ad, tema: t.tema })) }
    function test_vurgu_okunur(veri) {
        Ayarlar.okumaTemasi = veri.tema
        Tema.okumaCercevesi = true
        maddeAc("ornek-kaynakca")
        for (const tur of ["paragraf", "bibliyografya"]) {
            const m = findChild(liste().contentItem, "tdvMetni_" + tur)
            verify(m, tur)
            const zemin = ustune(m.selectionColor, Tema.kagit)
            verify(karsitlik(m.color, zemin) >= 4.5, tur + " " + karsitlik(m.color, zemin))
            verify(Math.abs(zemin.r - Tema.kagit.r) + Math.abs(zemin.g - Tema.kagit.g) + Math.abs(zemin.b - Tema.kagit.b) > 0.15, tur)
        }
    }

    function test_yazdikca_bulur_ve_gider() {
        maddeAc("uzun")
        const alan = parca("tdvAramaAlani"), sayac = parca("tdvSayaci"), yazi = parca("tdvSayacYazisi")
        verify(alan.visible)
        compare(parca("tdvAramaYerTutucu").text, "Maddede ara")
        verify(!sayac.visible)
        keyClick(Qt.Key_F, Qt.ControlModifier)
        verify(alan.activeFocus)
        yaz("a")
        verify(!sayac.visible)
        yaz("ltin")   // ı/i önemsiz
        compare(yazi.text, "1 / 3")
        compare(bp.soru.vurgu.oge, 4)
        tryVerify(() => vurguGorunur())
        keyClick(Qt.Key_Return)
        compare(yazi.text, "2 / 3")
        compare(bp.soru.vurgu.oge, 701)
        verify(vurguGorunur())
        compare(secim(701), "altın")
        keyClick(Qt.Key_F3)
        compare(yazi.text, "3 / 3")
        verify(vurguGorunur())
        compare(secim(1401), "altın")
        keyClick(Qt.Key_F3)   // başa döner
        compare(yazi.text, "1 / 3")
        verify(vurguGorunur())
        keyClick(Qt.Key_F3, Qt.ShiftModifier)
        compare(yazi.text, "3 / 3")
        keyClick(Qt.Key_Return, Qt.ShiftModifier)
        compare(yazi.text, "2 / 3")
        mouseClick(parca("tdvSonraki"))
        compare(yazi.text, "3 / 3")
        mouseClick(parca("tdvOnceki"))
        compare(yazi.text, "2 / 3")
        // Hiçbir şey gönderilmedi.
        compare(Sinama.istekSayisi("/v1/tdv-sor"), 0)
        yaz("zz")
        compare(yazi.text, "Maddede geçmiyor")
        verify(!parca("tdvSonraki").visible)
    }

    // Temsilci yok olup yeniden kurulunca vurgu yerindedir.
    function test_temsilci_yeniden_kurulunca_vurgu_durur() {
        maddeAc("uzun")
        bp.soru.metin = "altın"
        compare(secim(4), "altın")
        liste().positionViewAtEnd()
        liste().forceLayout()
        tryVerify(() => liste().itemAtIndex(4) === null)
        liste().positionViewAtBeginning()
        liste().forceLayout()
        tryVerify(() => liste().itemAtIndex(4) !== null)
        compare(secim(4), "altın")
    }

    // Vurgulu paragrafta kelimeye basmak ve bağlantı eskisi gibi çalışır.
    function test_kelimeye_basma_calisir() {
        maddeAc("uzun")
        bp.soru.metin = "altın"
        wait(300)
        const m = metinOgesi(4)
        const k = bp.madde.ogeler[4].duz.indexOf("altın") + 2
        const r = m.positionToRectangle(k)
        mouseClick(m, r.x + 2, r.y + r.height / 2)
        tryVerify(() => bp.madde.kucukPencere.acik)
        compare(secim(4), "altın")
        // Esc sırası: küçük pencere, kutu, büyük pencere.
        tryVerify(() => parca("tdvAramaCubugu").tuslar === false)
        wait(250)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.madde.kucukPencere.acik)
        verify(bp.visible)
        compare(bp.soru.metin, "altın")
        tryVerify(() => parca("tdvAramaCubugu").tuslar)
        keyClick(Qt.Key_Escape)
        compare(bp.soru.metin, "")
        compare(parca("tdvAramaAlani").text, "")
        verify(bp.visible)
        compare(secim(4), "")
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
    }

    function test_pencere_daralinca_yer_gorunur_kalir() {
        maddeAc("uzun")
        bp.soru.metin = "altın"
        bp.soru.sonraki()
        verify(vurguGorunur())
        const en = bp.width
        bp.width = 420
        tryVerify(() => liste().width < en - 300)
        tryVerify(() => vurguGorunur())
        bp.width = en
        tryVerify(() => vurguGorunur())
    }

    // Yerin altındaki alan kısalınca (kutunun altına cevap satırı gelince, pencere alçalınca) yer yine üst üçte birdedir.
    function test_alan_kisalinca_yer_gorunur_kalir() {
        maddeAc("uzun")
        bp.soru.metin = "altın"
        bp.soru.sonraki()
        verify(vurguGorunur())
        const boy = liste().height
        bp.height = bp.height - boy * 0.7
        tryVerify(() => liste().height < boy * 0.35)
        tryVerify(() => vurguGorunur())
    }

    // Aynı cümlenin iki yeri: her biri kendi paragrafında; madde değişince ve kapanınca kutu boşalır.
    function test_madde_degisince_kutu_temiz() {
        maddeAc("degirmenci")
        bp.soru.metin = "seçim günü"
        verify(bp.soru.eslesmeSayisi >= 2)
        bp.ac("tdv", "uzun", false)
        compare(bp.soru.metin, "")
        compare(bp.soru.eslesmeSayisi, 0)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        bp.soru.metin = "altın"
        bp.close()
        tryVerify(() => !bp.visible)
        compare(bp.soru.metin, "")
    }

    function test_kubbealtinda_kutu_yok() {
        bp.ac("kubbealti", "102", false)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        tryVerify(() => bp.opened)
        verify(!parca("tdvAramaCubugu").visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
    }
}
