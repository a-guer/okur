import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Lügat paneli, büyük pencere ve sözlük bağlantı noktası (Task 8): gerçek okuma ekranı (Sözler), gerçek veri ve sözlük
// iş parçacıkları, sahte sözlük sunucusu (qml_lugat_main.cpp: her kelime İHLÂS'a çıkar; Sinama.ikinciKelime ZAMAN'a).
// Her sınamadan önce iş parçacıkları boş dizinlerle yeniden başlar (önbellek, sözcükler ve sayılar sıfır).
TestCase {
    id: sinama
    name: "Lugat"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"
    readonly property string mektubat: "herkul:risale:mektubat"

    Component {
        id: bosEkran
        Item { objectName: "bosEkran" }
    }

    Component {
        id: noktaBileseni
        BaglantiNoktasi {}
    }

    StackView {
        id: yigin
        anchors.fill: parent
    }

    function init() {
        Ayarlar.punto = 20
        Ayarlar.satir = 1.8
        Ayarlar.kitapYazisi = 0
        Ayarlar.ciftSayfa = false
        Ayarlar.sayfaGenisligi = 1   // Otomatik geniş pencerede büyür (tst_okuma)
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        KelimeTaslaklari.temizle()
        yigin.clear()
        Sinama.sifirla()
    }

    function cleanup() {
        Ayarlar.sozlukKapali = false
        Ayarlar.boyama = true
        Sinama.sureBitir()
        yigin.clear()
        yigin.anchors.fill = sinama   // boyut değiştiren sınama yarıda kalsa da sonrakiler 1440×900'de başlar
    }

    function okumaAc(kitap, altinda) {
        if (!kitap || kitap.startsWith("herkul:"))
            Varlik.kulliyatGerek(sinama)
        if (altinda) {
            Gezgin.kok(bosEkran)
            Gezgin.ac("Okuma", { kitap: kitap || sozler })
        } else {
            Gezgin.kok("Okuma", { kitap: kitap || sozler })
        }
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir && findChild(ekran, "tekSayfa").dolu, 10000)
        tryVerify(() => !yigin.busy)
        return ekran
    }

    // Sayfanın sol yarısındaki n. kelimenin ortası (sayfa öğesi koordinatı) ve dokunuşu; ust: görünümün üstü (kaydırma).
    function kelime(sayfa, n, ust) {
        let son = -1
        let i = 0
        const bas = ust || 0
        for (let y = bas + 12; y < Math.min(sayfa.height, bas + 560); y += 14) {
            for (let x = 4; x < sayfa.width / 2; x += 6) {
                const d = sayfa.kelimeAt(Qt.point(x, y))
                if (!d.kelime || d.bas === son)
                    continue
                son = d.bas
                if (d.kelime.length >= 4 && i++ === n) {
                    const r = d.sinir
                    return { x: r.x + r.width / 2, y: r.y + r.height / 2, dokunus: d }
                }
            }
        }
        return null
    }

    function kelimeyeBas(ekran, n) {
        const sayfa = findChild(ekran, "tekSayfa")
        const k = kelime(sayfa, n || 0, ekran.okuyucu.kaydirma)
        verify(k, "sayfada kelime yok")
        mouseClick(sayfa, k.x, k.y)
        return k
    }

    // Panel açılır ve sonuç gelir (kâğıt kayması bitene dek beklenir).
    function paneliAc(ekran, n) {
        const k = kelimeyeBas(ekran, n)
        tryCompare(ekran.lugat, "durum", "sonuc", 10000)
        const panel = findChild(ekran, "lugatPaneli")
        tryCompare(panel, "opacity", 1, 2000)
        wait(250)
        return k
    }

    function buyukPencere(ekran) { return findChild(ekran, "buyukPencere") }

    // Paneldeki öğe (gerekirse panel içi kaydırılıp görünür yapılır).
    function panelde(panel, ad) {
        const o = findChild(panel, ad)
        verify(o, ad)
        const k = findChild(panel, "lugatKaydirma")
        const p = o.mapToItem(k.contentItem, 0, 0)
        if (p.y < k.contentY || p.y + o.height > k.contentY + k.height)
            k.contentY = Math.max(0, Math.min(p.y - 20, k.contentHeight - k.height))
        return o
    }

    function test_kelimeye_basinca_panel_acilir() {
        Sinama.bakGecikmesi = 400
        const ekran = okumaAc()
        const panel = findChild(ekran, "lugatPaneli")
        verify(panel)
        verify(!panel.visible)
        const k = kelimeyeBas(ekran, 2)
        // Aynı olay döngüsünde "Aranıyor…" (ağ beklenmez).
        compare(ekran.lugat.durum, "araniyor")
        compare(ekran.lugat.kelime, k.dokunus.kelime)
        tryVerify(() => panel.visible)
        tryCompare(findChild(panel, "lugatIleti"), "text", "Aranıyor…")
        compare(findChild(panel, "lugatKelime").text, k.dokunus.kelime)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(findChild(panel, "kartEtiketi_tdv"), "text", "TDV · İHLÂS")
        compare(findChild(panel, "kartEtiketi_kubbealti").text, "KUBBEALTI · İHLÂS")
        compare(findChild(panel, "buyukPenceredeAc").text, "Büyük pencerede aç ›")
        verify(!findChild(panel, "kartRozeti_tdv").visible)   // sayı 0: rozet yok
        verify(findChild(panel, "kartMetni_tdv").text.startsWith("Sınama için uydurulmuş"))
        compare(findChild(panel, "kubbealtiAnlami").text.substring(0, 11), "1. Riyâsız ")
        verify(findChild(panel, "notAlani").visible)
        compare(findChild(panel, "notAlani").placeholderText, "Bu kelime için bir not yaz")
        compare(findChild(panel, "notEtiketi").text, "Kelime notu")
        // Kart kenarı CSS'teki gibi dolgunun üstünde ayrı katman (yarı saydam cizgi yuzey2'nin üstüne biner; tek
        // Rectangle'da kenar dolguya binmez ve koyu temada ~15 düzey sönük kalır: Task 10 ölçümü).
        const dolgu = findChild(findChild(panel, "kart_tdv"), "kartDolgusu")
        const kenar = findChild(findChild(panel, "kart_tdv"), "kartKenari")
        verify(dolgu && kenar)
        verify(Qt.colorEqual(dolgu.color, Tema.yuzey2))
        compare(dolgu.border.width, 0)
        verify(Qt.colorEqual(kenar.color, "transparent"))
        compare(kenar.border.width, Tema.kalin)
        verify(Qt.colorEqual(kenar.border.color, Tema.cizgi))
        compare(kenar.radius, Tema.yaricap)
        // Tuval ölçüleri: 1440'ta genişlik 360 (clamp 360–440), sağda 28, kâğıtla aynı yükseklik; başlık 28 px.
        const kagit = findChild(ekran, "kagit")
        tryCompare(panel, "x", 1440 - 28 - 360)
        compare(panel.width, 360)
        compare(panel.y, kagit.y)
        compare(panel.height, kagit.height)
        compare(findChild(panel, "lugatKelime").font.pixelSize, 28)
        // Geçtiği yerler: bu bakış (Sözler).
        tryVerify(() => findChild(panel, "gecisYeri0") !== null && findChild(panel, "gecisYeri0").visible, 5000)
        compare(findChild(panel, "gectigiYerlerBasligi").text, "GEÇTİĞİ YERLER")
        // İçerik paneldan uzun: kesilen alt kenar solar (KenarSolmasi), başta üst kenar solmaz.
        const kaydirma = findChild(panel, "lugatKaydirma")
        const solma = findChild(panel, "kenarSolmasi")
        tryVerify(() => kaydirma.layer.enabled)
        verify(!solma.ustSolar && solma.altSolar)
        kaydirma.contentY = 40
        verify(solma.ustSolar)
        kaydirma.contentY = kaydirma.contentHeight - kaydirma.height
        verify(solma.ustSolar && !solma.altSolar)
        kaydirma.contentY = 0
        verify(findChild(panel, "gecisYeri0").text.startsWith("Sözler · "))
        // Seçili kelime okuyucuda işaretli; kapatınca kalkar.
        compare(ekran.lugat.acik, true)
        mouseClick(findChild(panel, "lugatKapat"))
        compare(ekran.lugat.acik, false)
        tryVerify(() => !panel.visible)
    }

    function test_esc_once_paneli_kapatir() {
        const ekran = okumaAc(sozler, true)
        compare(yigin.depth, 2)
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        mouseClick(findChild(panel, "kart_tdv"))
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        // 1. Esc büyük pencereyi kapatır (panel açık kalır).
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        verify(ekran.lugat.acik)
        verify(ekran.activeFocus)
        // 2. Esc paneli kapatır. Solarken (180 ms) içerik donmuş kalır (denetleyici hemen boşalır).
        const kelimeYazisi = findChild(panel, "lugatKelime").text
        verify(kelimeYazisi.length > 0)
        keyClick(Qt.Key_Escape)
        verify(!ekran.lugat.acik)
        compare(ekran.lugat.kelime, "")
        verify(panel.visible)
        compare(findChild(panel, "lugatKelime").text, kelimeYazisi)
        verify(findChild(panel, "kart_tdv") !== null)
        tryVerify(() => !panel.visible)
        compare(yigin.depth, 2)
        // 3. Esc geri.
        keyClick(Qt.Key_Escape)
        tryCompare(yigin, "depth", 1)
    }

    // Okuyucu boşta (komşu sayfa ön yüklemesi, ertelenmiş dizgi ve sayfa sayımı bitti) olana dek bekle; sonra sayaç
    // değeri. Süreye dayanan bekleme yavaş CI'da ön yüklemenin aralarında erken dönüyordu. Panel açıldıktan sonra da
    // böyle okunur: tetiklenen bir dizgi bitmeden karşılaştırılmasın.
    function duruSayac(ekran) {
        tryVerify(() => Sinama.okuyucuBosta(ekran.okuyucu), 20000, "okuyucu boşta değil")
        return Sinama.toplamDizmeSayaci()
    }

    // Kâğıt panelle aynı ekranda: önce o anki boyutta panel açılır, kâğıdın sağ kenarı + 24 ≤ panel.x mı bakılır.
    function kagitPanelliOlc(ekran, n) {
        const kagit = findChild(ekran, "kagit")
        const gorunum = findChild(ekran, "tekGorunum")
        const gw = gorunum.width
        const dizme = duruSayac(ekran)
        paneliAc(ekran, n)
        const panel = findChild(ekran, "lugatPaneli")
        tryVerify(() => kagit.x + kagit.width + 24 <= panel.x, 2000,
                  "kâğıt " + kagit.x + "+" + kagit.width + ", panel " + panel.x)
        compare(gorunum.width, gw)
        // Kaydırma göstergesi kâğıdın içinde, metnin sağında.
        const g = findChild(ekran, "kaydirmaGostergesi")
        verify(g.x >= gorunum.x + gorunum.width && g.x + g.width <= kagit.width, "gösterge " + g.x)
        wait(400)
        compare(duruSayac(ekran), dizme)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
    }

    // Kâğıdın metin kutusu değişmez (yeniden dizgi yok); tek sayfada kâğıt kalan alana kayar, gerekirse yalnız sağ iç
    // boşluğu daralır; o da yetmezse panel üstünde yüzer.
    function test_kagit_genisligi_degismez() {
        const ekran = okumaAc()
        const kagit = findChild(ekran, "kagit")
        const sayfa = findChild(ekran, "tekSayfa")
        const g = kagit.width
        const sg = sayfa.width
        const x0 = kagit.x
        compare(g, 828)
        compare(x0, 306)
        const dizme = duruSayac(ekran)
        paneliAc(ekran)
        // Kâğıt panelin solundaki alanda ortalanır (P31): (1440 − 28 − 360 − 828) / 2 = 112.
        tryCompare(kagit, "x", 112)
        compare(kagit.width, 828)
        compare(sayfa.width, sg)
        wait(400)   // denetleyicinin 150 ms'lik dizgi ertelemesi geçsin
        compare(duruSayac(ekran), dizme)
        const panel = findChild(ekran, "lugatPaneli")
        verify(kagit.x + kagit.width + 24 <= panel.x)
        // Sözlükle okurken iki sayfa düğmesi de görünür ve panelin altında kalmaz.
        const ileri = findChild(ekran, "tekSonrakiDugmesi")
        verify(ileri.visible && findChild(ekran, "tekOncekiDugmesi").visible)
        verify(ileri.x + ileri.width <= panel.x)
        // Panel açıkken sayfa çevirmek paneli kapatmaz.
        keyClick(Qt.Key_Right)
        tryVerify(() => ekran.okuyucu.sira === 1)
        verify(ekran.lugat.acik)
        keyClick(Qt.Key_Escape)
        tryCompare(kagit, "x", x0)
        tryCompare(kagit, "width", g)
        wait(400)
        // Ara genişlikler: 1280'de kâğıt tam sığar (x 40); 1210'da sola dayanır, sağ iç boşluk 84 → 26.
        yigin.anchors.fill = undefined
        yigin.width = 1280
        yigin.height = 900
        tryCompare(kagit, "x", 226)
        kagitPanelliOlc(ekran, 1)
        yigin.width = 1210
        tryCompare(kagit, "x", 191)
        kagitPanelliOlc(ekran, 1)
        // 1200 ve 1100 (sağ boşluğu daralsa da sığmaz): test_dar_pencerede_metin_yeniden_dizilir.
        // Geniş pencerede de kalan alanın ortasına geçer: (1920 − 28 − 440 − 828) / 2 = 312.
        yigin.width = 1920
        yigin.height = 900
        tryCompare(kagit, "x", 546)
        const d2 = Sinama.toplamDizmeSayaci()
        const d3 = duruSayac(ekran)
        paneliAc(ekran, 1)
        const p = findChild(ekran, "lugatPaneli")
        tryCompare(p, "width", 440)
        wait(400)
        compare(kagit.x, 312)
        compare(kagit.width, 828)
        verify(kagit.x + kagit.width + 24 <= p.x)
        verify(findChild(ekran, "tekSonrakiDugmesi").visible && findChild(ekran, "tekOncekiDugmesi").visible)
        compare(duruSayac(ekran), d3)
        verify(d3 >= d2)
        yigin.anchors.fill = sinama
    }

    // Görünümün üst satırındaki kelimelerin ham başları (soldan sağa; sayfa öğesi koordinatı). Üst satır görünümün
    // üstünden başlar (denetleyici çapa satırını tam üste koyar): ilk satır yüksekliğinin üst yarısında taranır.
    function ustSatir(ekran) {
        const sayfa = findChild(ekran, "tekSayfa")
        const y = ekran.okuyucu.kaydirma + Ayarlar.punto * Ayarlar.satir / 2
        const baslar = []
        for (let x = 2; x < sayfa.width; x += 4) {
            const d = sayfa.kelimeAt(Qt.point(x, y))
            if (d.kelime && baslar.indexOf(d.bas) < 0)
                baslar.push(d.bas)
        }
        return baslar
    }

    // Kaydırılabilir bir sayfaya gidip birkaç satır aşağı kaydırır (okurun kaldığı yer görünümün ortasında bir satır).
    function kaydirilmisSayfa(ekran) {
        const oku = ekran.okuyucu
        for (let i = 0; i < 30 && oku.icerikYuksekligi < oku.gorunumYuksekligi + 300; ++i) {
            const sira = oku.sira
            oku.sonraki()
            tryVerify(() => oku.sira !== sira && findChild(ekran, "tekSayfa").dolu, 5000)
        }
        verify(oku.icerikYuksekligi >= oku.gorunumYuksekligi + 300, "kaydırılabilir sayfa yok")
        oku.satirKaydir(5)
        tryVerify(() => oku.kaydirma > 0)
        // Satır yükseklikleri ve blok araları türe göre değişir: görünüm bir satırın üstüne oturtulur (blok arasında ya da
        // satırın ortasında kalmasın).
        const sayfa = findChild(ekran, "tekSayfa")
        let satir = null
        for (let y = oku.kaydirma + 2; y < oku.kaydirma + 150 && !satir; y += 4)
            for (let x = 2; x < sayfa.width && !satir; x += 8) {
                const k = sayfa.kelimeAt(Qt.point(x, y))
                if (k.kelime)
                    satir = k.sinir
            }
        verify(satir, "kaydırılan yerde satır yok")
        oku.kaydirmaAyarla(satir.y)
        wait(300)
    }

    // Task 11 (denetleyici kararı): dar pencerede (sağ iç boşluk en aza inse de metin kutusu panele 24 px yaklaşamıyorsa,
    // 1210 px'ten dar) metin panel açıkken kalan alana göre yeniden dizilir; okurun yeri (görünümün üst satırı) korunur
    // ve panel kapanınca eski dizgiye aynı yerle döner. Sığan genişlikte (1210) yeniden dizgi yok.
    function test_dar_pencerede_metin_yeniden_dizilir() {
        const ekran = okumaAc()
        const oku = ekran.okuyucu
        const kagit = findChild(ekran, "kagit")
        const gor = findChild(ekran, "tekGorunum")
        const sayfa = findChild(ekran, "tekSayfa")
        yigin.anchors.fill = undefined
        yigin.height = 800
        const olculer = [
            // genişlik, metin kutusu; panel açıkken kâğıt = kalan (lugatX − 52), metin = kalan − 84 − 20
            { w: 1200, kagit: 828, metin: 660, dar: 656 },
            { w: 1100, kagit: 828, metin: 660, dar: 556 }
        ]
        for (const o of olculer) {
            yigin.width = o.w
            tryCompare(kagit, "width", o.kagit)
            compare(gor.width, o.metin)
            wait(400)
            tryVerify(() => sayfa.dolu && sayfa.width === o.metin)
            kaydirilmisSayfa(ekran)
            const sira = oku.sira
            const kaydirma = oku.kaydirma
            const ust = ustSatir(ekran)
            verify(ust.length > 0, "üst satırda kelime yok")
            tryVerify(() => oku.sayimBitti, 20000)   // arka plandaki sayım da dizer (toplam sayaç)
            const dizme = Sinama.toplamDizmeSayaci()
            paneliAc(ekran, 1)
            const panel = findChild(ekran, "lugatPaneli")
            // Metin panelin solunda, arada en az 24 px; kâğıt sola dayanır, sağ iç boşluk en az 20.
            tryCompare(gor, "width", o.dar)
            tryCompare(kagit, "x", 28)
            verify(kagit.x + gor.x + gor.width + 24 <= panel.x,
                   o.w + ": metin sağı " + (kagit.x + gor.x + gor.width) + ", panel " + panel.x)
            verify(kagit.x + kagit.width + 24 <= panel.x)
            // Sayfa numarası, sağ iç boşluk daralsa da metnin altında ortalı.
            const no = findChild(ekran, "yaprakSayfaNo")
            fuzzyCompare(no.x + no.width / 2, gor.x + gor.width / 2, 1)
            const g = findChild(ekran, "kaydirmaGostergesi")
            verify(g.x >= gor.x + gor.width && g.x + g.width <= kagit.width, "gösterge " + g.x)
            // Yeniden dizildi; aynı basılı sayfa, üst satırda okurun kaldığı kelime.
            tryVerify(() => Sinama.toplamDizmeSayaci() > dizme && sayfa.dolu && sayfa.width === o.dar, 5000,
                      o.w + ": dizme " + dizme + "→" + Sinama.toplamDizmeSayaci() + ", dolu " + sayfa.dolu + ", genişlik "
                      + sayfa.width)
            wait(400)
            compare(oku.sira, sira)
            tryVerify(() => ustSatir(ekran).indexOf(ust[0]) >= 0, 3000,
                      o.w + ": üst satır " + JSON.stringify(ustSatir(ekran)) + ", beklenen " + ust[0])
            verify(ekran.lugat.acik)
            // Panel kapanınca eski genişlik ve tam olarak aynı yer.
            keyClick(Qt.Key_Escape)
            tryVerify(() => !panel.visible)
            tryCompare(gor, "width", o.metin)
            tryVerify(() => sayfa.width === o.metin, 5000)
            wait(400)
            compare(oku.sira, sira)
            // Denetleyici korunan üst satırı görünümün tam üstüne koyar (boyut değişimindeki gibi): kaydırma o satırın
            // üstüne oturur (satırın bir kısmı görünür durumdan en çok bir satır yüksekliği kadar).
            tryVerify(() => Math.abs(oku.kaydirma - kaydirma) < Ayarlar.punto * Ayarlar.satir, 3000,
                      o.w + ": kaydırma " + kaydirma + "→" + oku.kaydirma)
            compare(JSON.stringify(ustSatir(ekran)), JSON.stringify(ust))
        }
        // 1210: sağ boşluk 26'ya daralarak sığar; metin kutusu değişmez, yeniden dizgi yok.
        yigin.width = 1210
        tryCompare(kagit, "width", 828)
        wait(400)
        // Arka plandaki ön yükleme ve sayfa sayımı da dizer (toplam sayaç): bitmeleri beklenir.
        tryVerify(() => sayfa.dolu, 20000)
        const gw = gor.width
        const dizme = duruSayac(ekran)
        paneliAc(ekran, 1)
        tryCompare(kagit, "width", 770)
        compare(gor.width, gw)
        compare(gw, 660)
        compare(kagit.width - gor.x - gor.width, 26)
        wait(400)
        compare(duruSayac(ekran), dizme)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !findChild(ekran, "lugatPaneli").visible)
        yigin.anchors.fill = sinama
    }

    // Dar pencerede panel açılınca metin yeniden dizilir; basılan kelime alttaki solma bandına ya da görünümün dışına
    // düşmez (en az kaydırmayla görünür yere gelir), panel kapanınca okurun yeri aynıdır.
    function test_dar_pencerede_basilan_kelime_gorunur() {
        const ekran = okumaAc()
        const oku = ekran.okuyucu
        const gor = findChild(ekran, "tekGorunum")
        const sayfa = findChild(ekran, "tekSayfa")
        yigin.anchors.fill = undefined
        yigin.width = 1000
        yigin.height = 800
        tryCompare(gor, "width", 660)
        tryVerify(() => Sinama.okuyucuBosta(oku) && sayfa.dolu && sayfa.width === 660, 20000)
        kaydirilmisSayfa(ekran)
        verify(!oku.sonda)
        const sira = oku.sira
        const kaydirma = oku.kaydirma
        // Görünümün son tam satırındaki kelime.
        let k = null
        for (let y = kaydirma + gor.height - 4; y > kaydirma && !k; y -= 4)
            for (let x = sayfa.width / 2; x < sayfa.width - 4 && !k; x += 6) {
                const d = sayfa.kelimeAt(Qt.point(x, y))
                if (d.kelime && d.kelime.length >= 4 && d.sinir.height < 50
                    && d.sinir.y + d.sinir.height <= kaydirma + gor.height)
                    k = d
            }
        verify(k, "son satırda kelime yok")
        mouseClick(sayfa, k.sinir.x + k.sinir.width / 2, k.sinir.y + k.sinir.height / 2)
        tryCompare(ekran.lugat, "durum", "sonuc", 10000)
        tryCompare(gor, "width", 456)
        tryVerify(() => Sinama.okuyucuBosta(oku) && sayfa.width === 456 && sayfa.uyumlu, 20000)
        compare(oku.sira, sira)
        // Kelimenin yeni kutusu.
        let kutu = null
        for (let y = 2; y < sayfa.height && !kutu; y += 4)
            for (let x = 2; x < sayfa.width && !kutu; x += 4) {
                const d = sayfa.kelimeAt(Qt.point(x, y))
                if (d.kelime && d.bas === k.bas)
                    kutu = d.sinir
            }
        verify(kutu, "kelime sayfada yok")
        const ust = kutu.y - oku.kaydirma, alt = kutu.y + kutu.height - oku.kaydirma
        verify(ust >= 0, "kelime görünümün üstünde: " + ust)
        verify(alt <= gor.height - (oku.sonda ? 0 : 28) + 0.5, "kelime solma bandında ya da altında: " + alt + " / " + gor.height)
        // En az kaydırma: kelime solma bandının hemen üstünde durur (aşağı fazla gidilmez).
        verify(oku.sonda || alt >= gor.height - 28 - 1.5, "gereğinden çok kaydı: " + alt + " / " + gor.height)
        verify(oku.kaydirma > kaydirma)
        keyClick(Qt.Key_Escape)
        tryCompare(gor, "width", 660)
        tryVerify(() => Sinama.okuyucuBosta(oku) && sayfa.width === 660 && sayfa.uyumlu, 20000)
        compare(oku.sira, sira)
        verify(Math.abs(oku.kaydirma - kaydirma) < Ayarlar.punto * Ayarlar.satir, kaydirma + "→" + oku.kaydirma)
        yigin.anchors.fill = sinama
    }

    // Üst kenardaki satırın kelimesi de, Lügat açıkken boy değişince de görünür kalır: yarım görünen satırınki üstteki solma
    // bandının altına iner; tam görünen üst satır okurun yeridir, yerinde kalır.
    function test_dar_pencerede_ustteki_kelime_gorunur_data() { return [{ tag: "yarım", kay: 14 }, { tag: "tam", kay: 0 }] }
    function test_dar_pencerede_ustteki_kelime_gorunur(veri) {
        const ekran = okumaAc()
        const oku = ekran.okuyucu
        const gor = findChild(ekran, "tekGorunum")
        const sayfa = findChild(ekran, "tekSayfa")
        yigin.anchors.fill = undefined
        try {
            yigin.width = 1000
            yigin.height = 800
            tryCompare(gor, "width", 660)
            tryVerify(() => Sinama.okuyucuBosta(oku) && sayfa.dolu && sayfa.width === 660, 20000)
            kaydirilmisSayfa(ekran)
            oku.kaydirmaAyarla(oku.kaydirma + veri.kay)
            wait(100)
            let k = null
            for (let x = sayfa.width / 2; x < sayfa.width - 4 && !k; x += 6) {
                const d = sayfa.kelimeAt(Qt.point(x, oku.kaydirma + 10))
                if (d.kelime && d.kelime.length >= 4 && (d.sinir.y < oku.kaydirma - 1) === (veri.kay > 0))
                    k = d
            }
            verify(k, "üst kenarda satır yok")
            mouseClick(sayfa, k.sinir.x + k.sinir.width / 2, oku.kaydirma + 10)
            tryCompare(ekran.lugat, "durum", "sonuc", 10000)
            const gorunur = (ad) => {
                tryVerify(() => Sinama.okuyucuBosta(oku) && sayfa.width === 456 && sayfa.uyumlu, 20000, ad)
                let kutu = null
                for (let y = 2; y < sayfa.height && !kutu; y += 4)
                    for (let x = 2; x < sayfa.width && !kutu; x += 4) {
                        const d = sayfa.kelimeAt(Qt.point(x, y))
                        if (d.kelime && d.bas === k.bas)
                            kutu = d.sinir
                    }
                verify(kutu, ad + ": kelime sayfada yok")
                const ust = kutu.y - oku.kaydirma, alt = ust + kutu.height
                verify(ust >= (veri.kay > 0 ? Math.min(28, kutu.y) : 0) - 0.5, ad + ": üst bantta " + ust)
                verify(alt <= gor.height - (oku.sonda ? 0 : 28) + 0.5, ad + ": alt bantta " + alt)
            }
            tryCompare(gor, "width", 456)
            gorunur("açılış")
            for (const p of [27, 15, 20]) {
                Ayarlar.punto = p
                wait(200)
                gorunur(p + " px")
            }
            keyClick(Qt.Key_Escape)
        } finally {
            yigin.anchors.fill = sinama
        }
    }

    // Nabız yalnız yığının üstünde Okuma varken: üstüne ekran açılınca, geri dönülünce ve kok() ile (yığın
    // boşalırken Okuma ekranı yok olur) durur.
    function test_nabiz_okumadan_cikinca_durur() {
        okumaAc(sozler, true)
        tryVerify(() => SozlukVekili.nabizCalisiyor())
        Gezgin.ac(bosEkran)
        tryVerify(() => !SozlukVekili.nabizCalisiyor())
        Gezgin.geri()
        tryVerify(() => SozlukVekili.nabizCalisiyor())
        Gezgin.geri()
        tryVerify(() => !SozlukVekili.nabizCalisiyor())
        okumaAc(sozler, true)
        tryVerify(() => SozlukVekili.nabizCalisiyor())
        Gezgin.kok(bosEkran)
        tryVerify(() => !SozlukVekili.nabizCalisiyor())
        compare(yigin.depth, 1)
    }

    // Kelimenin üstünde el imleci (basınca Lügat açılır); boş yerde ok.
    function test_kelime_ustunde_el_imleci() {
        const ekran = okumaAc()
        const sayfa = findChild(ekran, "tekSayfa")
        const fare = findChild(sayfa, "sayfaFaresi")
        const k = kelime(sayfa, 0)
        mouseMove(sayfa, k.x, k.y)
        tryCompare(fare, "cursorShape", Qt.PointingHandCursor)
        mouseMove(sayfa, 2, sayfa.height - 2)
        tryCompare(fare, "cursorShape", Qt.ArrowCursor)
    }

    function test_nokta_baglanti_durumu() {
        const ekran = okumaAc()
        const nokta = findChild(ekran, "baglantiNoktasi")
        verify(nokta)
        // Okuma ekranı açılınca nabız başlar; sahte sunucu sağlıklı → Var.
        tryCompare(SozlukVekili, "baglanti", 1, 5000)
        tryVerify(() => nokta.visible)
        // Anytype göstergesiyle aynı simge dili (§7.11): yeşil tik / kırmızı ünlem + "Sözlük"; durumu ad söyler.
        compare(nokta.durum, "esitli")
        verify(Qt.colorEqual(findChild(nokta, "durumSimgesi_esitli").renk, "#2E9E5B"))
        verify(Qt.colorEqual(Tema.bagli, "#2E9E5B"))
        compare(findChild(nokta, "durumSimgesi_esitli").opacity, 1)
        compare(findChild(nokta, "gostergeYazisi").text, "Sözlük")
        compare(findChild(nokta, "gostergeYazisi").font.pixelSize, 13)
        compare(findChild(nokta, "gostergeYazisi").color, Tema.murekkep)   // P37
        compare(nokta.Accessible.name, "Sözlük bağlı")
        Sinama.baglantiSabitle(2)
        compare(nokta.durum, "bagliDegil")
        verify(Qt.colorEqual(findChild(nokta, "durumSimgesi_bagliDegil").renk, Tema.hata))
        compare(nokta.Accessible.name, "Sözlük bağlı değil")
        // Bilgi verir, basılmaz.
        compare(nokta.Accessible.role, Accessible.StaticText)
        // Bilinmiyor: görünmez.
        const n0 = createTemporaryObject(noktaBileseni, sinama, { baglanti: 0 })
        verify(!n0.visible)
        n0.baglanti = 1
        verify(n0.visible)
        // Çift sayfa üst çubuğunda da.
        Ayarlar.ciftSayfa = true
        tryVerify(() => ekran.okuyucu.ciftSayfa)
        const cift = findChild(ekran, "ciftBaglantiNoktasi")
        verify(cift.visible)
        compare(cift.Accessible.name, "Sözlük bağlı değil")
        compare(cift.height, 38)
    }

    // Renk solmasının sayfa süresi yalnız sayfa görünürken işler: yan panel tek sayfayı örtmez (kâğıt kayar), çift sayfada
    // Lügat sağ sayfanın üstüne gelir; büyük pencere ve Aa hep örter.
    function test_sayfa_ortulu() {
        const ekran = okumaAc()
        verify(!ekran.sayfaOrtulu)
        const k = paneliAc(ekran)
        verify(ekran.panelAcik)
        const kagit = findChild(ekran, "kagit"), panel = findChild(ekran, "lugatPaneli")
        verify(kagit.mapToItem(ekran, kagit.width, 0).x <= panel.mapToItem(ekran, 0, 0).x)
        verify(!ekran.sayfaOrtulu)
        const bp = buyukPencere(ekran)
        bp.ac("tdv", "ihlas", false)
        tryVerify(() => bp.visible)
        verify(ekran.sayfaOrtulu)
        bp.close()
        tryVerify(() => !ekran.sayfaOrtulu)
        ekran.lugat.kapat()
        Ayarlar.ciftSayfa = true
        tryVerify(() => ekran.okuyucu.ciftSayfa)
        tryVerify(() => !ekran.sayfaOrtulu)
        ekran.kelimeAc(k.dokunus)
        tryVerify(() => ekran.lugat.acik && ekran.sayfaOrtulu)
        ekran.lugat.kapat()
        tryVerify(() => !ekran.sayfaOrtulu)
        ekran.defterAcik = true   // kitap defterin soluna sığar
        tryVerify(() => !ekran.kagitKayiyor)
        verify(!ekran.sayfaOrtulu)
        ekran.defterAcik = false
    }

    // Okuma süreleri (kayıt planı Görev 10): süre, okurun son dokunduğu yerindir. Gerçek basma, tekerlek ve tuşlarla;
    // saati sınama ilerletir. Not paneli: tst_isaret.qml.
    function test_sureler() {
        const ekran = okumaAc()
        const oku = ekran.okuyucu
        const sayfa = findChild(ekran, "tekSayfa"), panel = findChild(ekran, "lugatPaneli"), bp = buyukPencere(ekran)
        oku.konumaGit(3, 1500)
        tryVerify(() => Sinama.okuyucuBosta(oku), 20000)
        verify(oku.basiliNo > 0)
        const yer = () => sozler + "/" + oku.bolum + "/" + oku.basiliNo
        const ilk = yer()
        sinama.Window.window.requestActivate()   // offscreen: önceki sınamanın penceresi kapanınca etkinleşmez
        tryVerify(() => sinama.Window.window.active)
        Sinama.sureBaslat(sinama.Window.window)
        Sinama.sureGec(10)
        paneliAc(ekran)
        Sinama.sureGec(5)
        mouseWheel(sayfa, 50, oku.kaydirma + 50, 0, -120)   // sayfada kaydırdı: bakış bitti, panel açık
        Sinama.sureGec(4)
        mouseWheel(panel, 50, panel.height / 2, 0, -120)     // panele döndü: aynı bakış
        Sinama.sureGec(3)
        keyClick(Qt.Key_Right)                               // sayfa çevirdi
        verify(ekran.lugat.acik)
        tryVerify(() => Sinama.okuyucuBosta(oku), 20000)
        const ikinci = yer()
        verify(ikinci !== ilk)
        Sinama.sureGec(6)
        tryVerify(() => !findChild(panel, "lugatKaydirma").moving)   // tekerleğin kaydırması durmadan basılan yer kayar
        mouseClick(panelde(panel, "kart_tdv"))
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        Sinama.sureGec(8)
        keyClick(Qt.Key_Down)
        Sinama.sureGec(1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        Sinama.sureGec(2)
        // Kelime notu yazmak ne maddeye ne sayfaya yazılır.
        mouseClick(panelde(panel, "notAlani"))
        Sinama.sureGec(50)
        keyClick(Qt.Key_A)
        Sinama.sureGec(50)
        mouseWheel(sayfa, 50, oku.kaydirma + 50, 0, -120)
        Sinama.sureGec(7)
        // Görünüm paneli sayfayı örter; kapanınca sayfa sürer.
        const aa = findChild(ekran, "aaPaneli")
        mouseClick(findChild(ekran, "aaDugmesi"))
        tryVerify(() => aa.opened)
        Sinama.sureGec(30)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !aa.visible)
        Sinama.sureGec(4)
        // İçindekiler gibi başka ekran: sayfa durur.
        Gezgin.ac(bosEkran)
        tryVerify(() => !yigin.busy)
        Sinama.sureGec(40)
        Gezgin.geri()
        tryVerify(() => !yigin.busy)
        Sinama.sureGec(5)
        yigin.clear()   // okuma ekranı (olay döngüsünde) yok edilir: süren görünüm yazılır
        tryVerify(() => Sinama.sureler()[ikinci] === 6 + 7 + 4 + 5)
        Sinama.sureGec(100)
        const s = Sinama.sureler()
        compare(s[ilk], 14)
        compare(s["madde:ihlas"], 5 + 3 + 8 + 1 + 2)
        compare(s["kez:ihlas"], 1)
        compare(s[ikinci], 6 + 7 + 4 + 5)
        compare(Object.keys(s).length, 4)
    }

    // İzin yokken ekranlar aynı gezintide hiçbir şey ölçmez.
    function test_sureler_izinsiz() {
        const ekran = okumaAc()
        Sinama.sureBaslat(sinama.Window.window)
        Sinama.sureBitir()
        Sinama.sureGec(20)
        paneliAc(ekran)
        Sinama.sureGec(20)
        keyClick(Qt.Key_Right)
        Sinama.sureGec(20)
        yigin.clear()
        compare(Object.keys(Sinama.sureler()).length, 0)
    }

    function test_buyuk_pencere_sayaci_artirir() {
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        verify(!findChild(panel, "kartRozeti_tdv").visible)
        mouseClick(findChild(panel, "kart_tdv"))
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        // Sayı hemen artar (iyimser), panel açık kalır.
        verify(ekran.lugat.acik)
        verify(findChild(panel, "kartRozeti_tdv").visible)
        compare(findChild(findChild(panel, "kartRozeti_tdv"), "rozetYazisi").text, "1")
        // Tuval rozeti: `min-width: 26px; padding: 0 7px` (content-box: en az 40 geniş), 22 yüksek, köşe 11; yazı
        // etiketin 700 ağırlığını miras alır. Büyük penceredeki rozet de aynı.
        for (const r of [findChild(panel, "kartRozeti_tdv"), findChild(bp.contentItem, "maddeRozeti")]) {
            compare(r.width, 40)
            compare(r.height, 22)
            compare(r.radius, 11)
            compare(findChild(r, "rozetYazisi").font.weight, 700)
            compare(findChild(r, "rozetYazisi").font.pixelSize, 12)
        }
        compare(SozlukVekili.acilisSayisi("tdv", "ihlas"), 1)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        compare(findChild(bp.contentItem, "maddeBasligi").text, "İHLÂS")
        verify(findChild(bp.contentItem, "sitedeAcDugmesi").visible)
        compare(findChild(bp.contentItem, "sitedeAcDugmesi").text, "Sitede aç")
        // Ölçüler: en çok 860 × pencerenin %85'i, ortada.
        compare(bp.width, 860)
        compare(bp.height, Math.round(900 * 0.85))
        compare(bp.x, Math.round((1440 - 860) / 2))
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        // Kubbealtı kartı da büyük pencereyi açar ve sayar.
        mouseClick(findChild(panel, "kart_kubbealti"))
        tryVerify(() => bp.opened)
        compare(findChild(findChild(panel, "kartRozeti_kubbealti"), "rozetYazisi").text, "1")
        tryCompare(bp.madde, "durum", "hazir", 5000)
        compare(bp.madde.site, "kubbealti")
        compare(findChild(bp.contentItem, "kubbealtiEtiketi0").text, "Köken: ")
        compare(findChild(bp.contentItem, "kubbealtiNo0").text, "1.")
        verify(!findChild(bp.contentItem, "sitedeAcDugmesi").visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        // Tekrar açılınca 2.
        mouseClick(findChild(panel, "kart_tdv"))
        tryVerify(() => bp.opened)
        compare(findChild(findChild(panel, "kartRozeti_tdv"), "rozetYazisi").text, "2")
        keyClick(Qt.Key_Escape)
    }

    function test_buyuk_pencere_yeniden_dene() {
        Sinama.kubbealtiHatasi = true
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        mouseClick(findChild(panel, "kart_kubbealti"))
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hata", 5000)
        compare(findChild(bp.contentItem, "maddeIleti").text, "Sunucuya ulaşılamadı")
        const dugme = findChild(bp.contentItem, "yenidenDeneDugmesi")
        tryVerify(() => dugme.visible)
        compare(dugme.text, "Yeniden dene")
        // Pencere içeriğe göre: hata iletisinde %85'e uzamaz.
        tryVerify(() => bp.height < Math.round(900 * 0.85) - 200, 2000, "yükseklik " + bp.height)
        Sinama.kubbealtiHatasi = false
        const istek = Sinama.istekSayisi("/v1/kubbealti/")
        mouseClick(dugme)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        verify(!dugme.visible)
        compare(findChild(bp.contentItem, "maddeBasligi").text, "İHLÂS")
        compare(SozlukVekili.acilisSayisi("kubbealti", "694355"), 1)   // yeniden deneme saymaz
        compare(Sinama.istekSayisi("/v1/kubbealti/"), istek + 1)
    }

    // ---- Kök ----

    // Kök manadan sonra gelir: üstteki satırlar yerinden oynamaz; basınca kökün maddesi açılır ve sayılır.
    function test_kok_paneli() {
        Sinama.kokDurumu = "zincir"
        Sinama.kokGecikmesi = 700
        const ekran = okumaAc()
        kelimeyeBas(ekran)
        tryCompare(ekran.lugat, "durum", "sonuc", 10000)
        const panel = findChild(ekran, "lugatPaneli")
        compare(findChild(panel, "kart_kok"), null)
        const yerler = () => ["kart_tdv", "kart_kubbealti"].map(ad => findChild(panel, ad).mapToItem(panel, 0, 0).y)
        tryCompare(panel, "opacity", 1, 2000)
        const once = yerler()
        tryVerify(() => findChild(panel, "kart_kok") !== null, 5000)
        compare(yerler(), once)
        const kokler = ekran.lugat.satirlar.filter(s => s.tur === "kok")
        compare(kokler.map(s => s.etiket), ["Kökü: GÖZLÜK", "Onun kökü: GÖZ"])
        const kart = panelde(panel, "kart_kok")
        compare(kart.Accessible.name, "Kökü: GÖZLÜK")
        compare(kart.Accessible.role, Accessible.Button)
        verify(kart.y > findChild(panel, "kart_kubbealti").y)
        compare(findChild(kart, "kartEtiketi_kok").text, "Kökü: GÖZLÜK")
        compare(findChild(kart, "kubbealtiAnlami").text, kokler[0].anlamlar[0])
        verify(findChild(kart, "parcaOku").visible)
        verify(!findChild(kart, "kartRozeti_kok").visible)
    }

    // Altta tamlamanın öbür kelimesi varken kök basılan kelimenin adıyla ayrılır.
    function test_kok_oteki_kelimenin_altinda_karismaz() {
        const ekran = okumaAc()
        const k = kelime(findChild(ekran, "tekSayfa"), 0, ekran.okuyucu.kaydirma)
        Sinama.tamlama = "uydurma tamlama"
        Sinama.altKelimeler = k.dokunus.kelime + "|başka"
        Sinama.kokDurumu = "acik"
        paneliAc(ekran, 0)
        tryVerify(() => ekran.lugat.satirlar.some(s => s.tur === "kok"), 5000)
        const l = ekran.lugat.satirlar, son = l.length - 1
        compare(l[son].tur, "kok")
        compare(l[son - 1].tur + ":" + l[son - 1].baslik, "kelimeBasligi:" + k.dokunus.kelime)
        compare(l[son - 2].tur, "kubbealti")
    }

    function test_kokun_maddesi_acilir() {
        Sinama.kokDurumu = "acik"
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        tryVerify(() => findChild(panel, "kart_kok") !== null, 5000)
        wait(50)
        mouseClick(panelde(panel, "kart_kok"))
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        compare(findChild(bp.contentItem, "maddeBasligi").text, "ŞEFKAT")
        compare(SozlukVekili.acilisSayisi("kubbealti", "102"), 1)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        // Kubbealtı maddesinin altında bütün anlamlarıyla; başlığı o maddeyi aynı pencerede açar.
        mouseClick(panelde(panel, "kart_kubbealti"))
        tryVerify(() => bp.opened)
        tryVerify(() => findChild(bp.contentItem, "kokBolumu") !== null, 5000)
        const bolum = findChild(bp.contentItem, "kokBolumu")
        compare(findChild(bolum, "kokEtiketi").text, "Kökü: ŞEFKAT")
        verify(findChild(bolum, "kubbealtiNo3") !== null)
        compare(findChild(bolum, "kubbealtiNo0").text, "1.")
        const baslik = findChild(bolum, "kokBasligi")
        let kayan = bolum
        while (kayan && kayan.contentY === undefined)
            kayan = kayan.parent
        kayan.contentY = kayan.contentHeight - kayan.height
        wait(50)
        mouseClick(baslik)
        tryCompare(bp.madde, "maddeId", "102")
        tryCompare(bp.madde, "durum", "hazir", 5000)
        compare(SozlukVekili.acilisSayisi("kubbealti", "102"), 2)
        wait(200)
        compare(findChild(bp.contentItem, "kokBolumu"), null)
        keyClick(Qt.Key_Escape)
    }

    // Bağ kesin ama mana uzak: yalnız adı; kökü olmayanda ve eski sunucuda hiçbir şey.
    function test_kapali_kok_yalniz_adi_data() { return [{ tag: "kapali", kart: true }, { tag: "bos", kart: false }, { tag: "eski sunucu", kart: false }] }
    function test_kapali_kok_yalniz_adi(veri) {
        Sinama.kokDurumu = veri.tag === "eski sunucu" ? "" : veri.tag
        const once = Sinama.istekSayisi("/v1/kok/")
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        tryVerify(() => Sinama.istekSayisi("/v1/kok/") === once + 1, 5000)
        if (!veri.kart) {
            wait(300)
            compare(findChild(panel, "kart_kok"), null)
            return
        }
        tryVerify(() => findChild(panel, "kart_kok") !== null, 5000)
        const kart = panelde(panel, "kart_kok")
        compare(findChild(kart, "kartEtiketi_kok").text, "Kökü: KUL")
        compare(findChild(kart, "kubbealtiAnlami"), null)
        verify(!findChild(kart, "kartMetni_kok").visible)
    }

    // TDV'deki kelimenin küçük penceresi: kök altına eklenir, pencere yerinden oynamaz; kök tıklanmaz.
    function test_tdv_kelimesinde_kok() {
        yigin.anchors.fill = undefined
        yigin.width = 1440
        yigin.height = 640
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        mouseClick(findChild(panel, "kart_tdv"))
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        const liste = findChild(bp.contentItem, "tdvListesi")
        tryVerify(() => findChild(liste, "tdvMetni_paragraf") !== null)
        const metin = findChild(liste, "tdvMetni_paragraf")
        const r = metin.positionToRectangle(metin.getText(0, metin.length).indexOf("ihlâs") + 2)
        Sinama.kokDurumu = "acik"   // panelin bakışı eski sunucuya: saklanmadı
        Sinama.kokGecikmesi = 800
        mouseClick(metin, r.x + 1, r.y + r.height / 2)
        const kucuk = findChild(bp.contentItem, "kucukPencere")
        tryVerify(() => kucuk.opened && bp.madde.kucukPencere.durum === "sonuc", 5000)
        tryVerify(() => kucuk.sabit)
        const y = kucuk.y
        compare(findChild(kucuk.contentItem, "kart_kok"), null)
        const ust = findChild(kucuk.contentItem, "kart_kubbealti").y
        tryVerify(() => findChild(kucuk.contentItem, "kart_kok") !== null, 5000)
        wait(50)
        compare(kucuk.y, y)
        compare(findChild(kucuk.contentItem, "kart_kubbealti").y, ust)
        verify(kucuk.y + kucuk.height <= kucuk.parent.height)
        const kart = findChild(kucuk.contentItem, "kart_kok")
        verify(!kart.enabled)
        verify(!findChild(kart, "parcaOku").visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kucuk.visible)
        verify(bp.visible)
    }

    // Tamlamanın kelimeleriyle uzayan küçük pencere taşmaz, içinde kayar.
    function test_tdv_kelimesi_dort_kelimeyle_kayar() {
        yigin.anchors.fill = undefined
        yigin.width = 960
        yigin.height = 640
        const ekran = okumaAc()
        paneliAc(ekran)
        mouseClick(findChild(findChild(ekran, "lugatPaneli"), "kart_tdv"))
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        const liste = findChild(bp.contentItem, "tdvListesi")
        tryVerify(() => findChild(liste, "tdvMetni_paragraf") !== null)
        const metin = findChild(liste, "tdvMetni_paragraf")
        const r = metin.positionToRectangle(metin.getText(0, metin.length).indexOf("ihlâs") + 2)
        Sinama.tamlama = "zaman-ı ihlâs"
        Sinama.altKelimeler = "bir|iki|üç|dört"
        mouseClick(metin, r.x + 1, r.y + r.height / 2)
        const kucuk = findChild(bp.contentItem, "kucukPencere")
        tryVerify(() => kucuk.opened && bp.madde.kucukPencere.durum === "sonuc", 5000)
        compare(bp.madde.kucukPencere.satirlar.filter(s => s.tur === "kelimeBasligi").map(s => s.baslik),
                ["zaman-ı ihlâs", "bir", "iki", "üç", "dört"])
        const kaydirma = kucuk.contentItem
        tryVerify(() => kaydirma.contentHeight > kaydirma.height && kucuk.y >= 0 && kucuk.y + kucuk.height <= kucuk.parent.height)
        kaydirma.contentY = kaydirma.contentHeight - kaydirma.height
        const satirlar = Array.from(kaydirma.contentItem.children[0].children).filter(o => o.objectName.startsWith("kart_"))
        const son = satirlar[satirlar.length - 1]
        compare(findChild(son, "kartEtiketi_kubbealti").text, "KUBBEALTI · İHLÂS")
        verify(son.mapToItem(kaydirma, 0, son.height).y <= kaydirma.height + 0.5)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kucuk.visible)
    }

    function test_tdv_kelimesi_yalniz_kubbealti() {
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        mouseClick(findChild(panel, "kart_tdv"))
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        const liste = findChild(bp.contentItem, "tdvListesi")
        tryVerify(() => findChild(liste, "tdvMetni_paragraf") !== null)
        const metin = findChild(liste, "tdvMetni_paragraf")
        compare(metin.textFormat, TextEdit.RichText)
        verify(metin.readOnly)
        const duz = metin.getText(0, metin.length)
        // Belgenin düz metni öğenin `duz`uyla aynı (kelimeBak konumu onda arar).
        const ogeler = bp.madde.ogeler
        let ilk = 0
        while (ogeler[ilk].tur !== "paragraf")
            ++ilk
        compare(duz, ogeler[ilk].duz)
        const bas = duz.indexOf("ihlâs")
        verify(bas > 0)
        const r = metin.positionToRectangle(bas + 2)
        const bakis = Sinama.istekSayisi("/v1/bak")
        mouseClick(metin, r.x + 1, r.y + r.height / 2)
        // kucukPencere bir QVariantMap: Qt 6.8'de okunan değer kopyadır (tryCompare eski kopyaya bakar); her denemede
        // yeniden okunur.
        tryVerify(() => bp.madde.kucukPencere.acik === true, 5000)
        tryVerify(() => bp.madde.kucukPencere.durum === "sonuc", 5000)
        compare(bp.madde.kucukPencere.kelime, "ihlâs")
        compare(Sinama.istekSayisi("/v1/bak"), bakis + 1)
        const kucuk = findChild(bp.contentItem, "kucukPencere")
        tryVerify(() => kucuk.opened)
        tryCompare(findChild(kucuk.contentItem, "kartEtiketi_kubbealti"), "text", "KUBBEALTI · İHLÂS")
        compare(findChild(kucuk.contentItem, "kartEtiketi_tdv"), null)
        // İz yok: sayılar değişmedi, yeni bakış yok (panelin "Geçtiği yerler"i tek satır).
        compare(SozlukVekili.acilisSayisi("tdv", "ihlas"), 1)
        compare(SozlukVekili.acilisSayisi("kubbealti", "694355"), 0)
        verify(findChild(panel, "gecisYeri0") !== null)
        compare(findChild(panel, "gecisYeri1"), null)
        // Esc: önce küçük pencere, sonra büyük pencere, sonra panel.
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kucuk.visible)
        verify(bp.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        verify(ekran.lugat.acik)
        keyClick(Qt.Key_Escape)
        verify(!ekran.lugat.acik)
    }

    // Zengin metin etiketli öğeler (görünür; Text/TextEdit/TextArea).
    function etiketliOgeler(kok) {
        const l = []
        const gez = (o) => {
            if (o.visible && typeof o.text === "string" && o.text.toLowerCase().indexOf("<img src=") >= 0)
                l.push(o)
            for (let i = 0; i < o.children.length; ++i)
                gez(o.children[i])
        }
        gez(kok)
        return l
    }

    // Sunucudan gelen anlam/özet ve kullanıcının notu düz metin gösterilir: etiket yorumlanmaz, uzak resim
    // (http://127.0.0.1:9/x.png) yüklenmez.
    function test_zararli_metin_duz_gosterilir() {
        Sinama.zararli = true
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        // TDV özeti ve Kubbealtı anlamı.
        tryVerify(() => etiketliOgeler(panel).length >= 2, 5000, etiketliOgeler(panel).map(o => o.objectName).join(","))
        for (const o of etiketliOgeler(panel))
            compare(o.textFormat, Text.PlainText, o.objectName + ": " + o.text)
        // Not alanına yazılan etiket metin olarak kalır.
        const not = findChild(panel, "notAlani")
        not.text = "<img src=\"http://127.0.0.1:9/x.png\"><b>x</b> not"
        compare(not.textFormat, TextEdit.PlainText)
        compare(not.getText(0, not.length), not.text)
        // Büyük pencerede Kubbealtı anlamları.
        const bp = buyukPencere(ekran)
        bp.ac("kubbealti", "694355", false)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        tryVerify(() => etiketliOgeler(bp.contentItem).length >= 1, 5000)
        for (const o of etiketliOgeler(bp.contentItem))
            compare(o.textFormat, Text.PlainText, o.objectName + ": " + o.text)
        bp.close()
        tryVerify(() => !bp.visible)
    }

    // Review Focus: 200 KB'lık madde tembel listede (yalnız görünen öğeler kurulur); açılış karesi < 100 ms.
    function test_buyuk_madde_tembel_liste() {
        const ekran = okumaAc()
        const bp = buyukPencere(ekran)
        bp.ac("tdv", "buyuk", false)
        tryVerify(() => bp.opened)
        tryCompare(bp.madde, "durum", "hazir", 10000)
        const liste = findChild(bp.contentItem, "tdvListesi")
        tryVerify(() => liste.count > 100)
        waitForRendering(liste)
        let kurulu = 0
        for (let i = 0; i < liste.contentItem.children.length; ++i)
            kurulu += liste.contentItem.children[i].visible ? 1 : 0
        verify(kurulu < liste.count / 4, "kurulu " + kurulu + " / " + liste.count)
        // Uzun liste: kesilen kenarlar solar (katman yalnız o zaman açık).
        verify(liste.layer.enabled)
        // Açılış karesinin işi: öğelerin (QVariantList → JS) dönüşümü, modelin verilmesi ve görünen temsilcilerin
        // kurulması.
        liste.model = []
        liste.forceLayout()
        const t0 = Date.now()
        liste.model = bp.madde.ogeler
        liste.forceLayout()
        const sure = Date.now() - t0
        verify(sure < 100, "açılış " + sure + " ms")
        // Ortaya kaydırınca oradaki öğeler kurulur.
        liste.contentY = liste.contentHeight / 2
        liste.forceLayout()
        verify(liste.indexAt(10, liste.contentY + 10) > 20)
        compare(SozlukVekili.acilisSayisi("tdv", "buyuk"), 0)   // say = false
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
    }

    // "Geçtiği yerler": aynı kitapta konuma gider, başka kitap Okuma'yı yığına o kitapla açar.
    function test_gectigi_yere_gider() {
        // Mektubat'ta İHLÂS'a bakılır.
        let ekran = okumaAc(mektubat)
        paneliAc(ekran)
        keyClick(Qt.Key_Escape)
        // Sözler'de bakılır: yerler en yeni önce (Sözler, Mektubat).
        ekran = okumaAc(sozler)
        const sira0 = ekran.okuyucu.sira
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        tryVerify(() => findChild(panel, "gecisYeri1") !== null, 5000)
        verify(findChild(panel, "gecisYeri0").text.startsWith("Sözler · "))
        verify(findChild(panel, "gecisYeri1").text.startsWith("Mektubat · "))
        verify(findChild(panel, "gecisYeri1").text.indexOf(" — “") > 0)
        // Aynı kitap: sayfa çevrilmişken satır o konuma döndürür (panel açık kalır).
        keyClick(Qt.Key_Right)
        keyClick(Qt.Key_Right)
        tryVerify(() => ekran.okuyucu.sira === sira0 + 2)
        mouseClick(panelde(panel, "gecisYeri0"))
        tryCompare(ekran.okuyucu, "sira", sira0, 5000)
        compare(yigin.depth, 1)
        verify(ekran.lugat.acik)
        // Başka kitap: yığına Okuma (Mektubat) girer.
        const yer = ekran.lugat.yerler[1]
        mouseClick(panelde(panel, "gecisYeri1"))
        tryCompare(yigin, "depth", 2)
        tryVerify(() => !yigin.busy)
        const yeni = yigin.currentItem
        compare(yeni.objectName, "okumaEkrani")
        compare(yeni.kitap, mektubat)
        tryVerify(() => yeni.okuyucu.hazir, 10000)
        tryCompare(yeni.okuyucu, "bolum", yer.bolum, 10000)
    }

    // Masaüstünde olmayan kitaptaki bakış (telefondan eşitlenmiş): satır görünür (etiket kitap kimliği) ama soluk ve
    // edilgin; basınca okuma ekranı açılmaz.
    function test_olmayan_kitaptaki_yer_edilgin() {
        Sinama.yabanciKitaptaBakis()
        wait(20)
        const ekran = okumaAc(sozler)
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        tryVerify(() => findChild(panel, "gecisYeri1") !== null, 5000)
        const bizde = findChild(panel, "gecisYeri0")
        const yabanci = findChild(panel, "gecisYeri1")
        verify(bizde.text.startsWith("Sözler · "))
        verify(bizde.enabled)
        verify(yabanci.text.startsWith("telefon:yok:kitap"), yabanci.text)
        verify(!yabanci.enabled)
        verify(!yabanci.hoverEnabled)
        compare(yabanci.contentItem.color, Tema.soluk)
        compare(bizde.contentItem.color, Tema.murekkep)
        const sira = ekran.okuyucu.sira
        mouseMove(panelde(panel, "gecisYeri1"))
        compare(yabanci.contentItem.color, Tema.soluk)
        mouseClick(panelde(panel, "gecisYeri1"))
        wait(300)
        compare(yigin.depth, 1)
        compare(ekran.okuyucu.sira, sira)
        verify(ekran.lugat.acik)
    }

    // Denetleyici devri: not alanı kelime değişince o kelimenin notunu gösterir (eski metin kalmaz); yazarken ilgisiz
    // özet güncellemesi imleci oynatmaz; odak kaybında yazılır.
    function test_not_alani_kelimeyle_degisir() {
        const ekran = okumaAc()
        const sayfa = findChild(ekran, "tekSayfa")
        const a = paneliAc(ekran, 0)
        let b = null
        for (let n = 1; n < 40 && !b; ++n) {
            const k = kelime(sayfa, n)
            if (k && ekran.okuyucu.katliAnahtar(k.dokunus.kelime) !== ekran.okuyucu.katliAnahtar(a.dokunus.kelime))
                b = k
        }
        verify(b)
        Sinama.ikinciKelime = b.dokunus.kelime
        const panel = findChild(ekran, "lugatPaneli")
        const alan = panelde(panel, "notAlani")
        compare(alan.text, "")
        mouseClick(alan)
        verify(alan.activeFocus)
        keyClick(Qt.Key_N)
        keyClick(Qt.Key_O)
        keyClick(Qt.Key_T)
        compare(alan.text, "not")
        compare(alan.cursorPosition, 3)
        // İlgisiz özet güncellemesi (başka maddenin açılışı): metin ve imleç yerinde.
        alan.cursorPosition = 1
        SozlukVekili.maddeAcildi("kubbealti", "baska-madde")
        wait(50)
        compare(alan.text, "not")
        compare(alan.cursorPosition, 1)
        // B kelimesi (başka sözcük): alan B'nin notunu (boş) gösterir; A'nın notu yazıldı.
        mouseClick(sayfa, b.x, b.y)
        compare(ekran.lugat.kelime, b.dokunus.kelime)
        compare(alan.text, "")
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(findChild(panel, "kartEtiketi_ilgiliTdv"), "text", "İlgili TDV maddesi: ZAMAN")
        compare(alan.text, "")
        // A'ya dönünce A'nın notu.
        mouseClick(sayfa, a.x, a.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(alan, "text", "not")
        // Panel kapanırken yazılır.
        mouseClick(panelde(panel, "notAlani"))
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_X)
        mouseClick(findChild(panel, "lugatKapat"))
        mouseClick(sayfa, a.x, a.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(alan, "text", "notx")
    }

    // Ulaşılamadı / Bulunamadı: not alanı gösterilmez (taslak orada düşer).
    // Ctrl+K not yazarken de sözlük kutusunu açar; yazı alanının "satırın sonunu sil" tuşu olup notu yemez
    // (o tuş yalnız X11/Wayland tuş düzeninde var: QT_QPA_PLATFORM=xcb ile koşunca yakalar).
    function test_not_yazarken_ctrl_k_notu_silmez() {
        const ekran = okumaAc()
        paneliAc(ekran)
        const alan = panelde(findChild(ekran, "lugatPaneli"), "notAlani")
        mouseClick(alan)
        for (const h of "abc")
            keyClick(h)
        keyClick(Qt.Key_Home)
        keyClick(Qt.Key_K, Qt.ControlModifier)
        compare(alan.text, "abc")
        const kutu = findChild(ekran, "sozlukAramaKutusu")
        tryVerify(() => kutu.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        compare(alan.text, "abc")
        tryCompare(ekran.lugat, "notMetni", "abc")
    }

    // Programın asıl penceresi gibi ApplicationWindow: Qt 6.12, kapanan açılır pencerenin odağını orada başka geri verir.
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

    // Okurken Ctrl+K ile açılan maddede tuşlar maddenindir: → sayfayı çevirmez, Esc kitabı değil yalnız maddeyi kapatır.
    function test_kutudan_acilan_maddede_tuslar_onun() {
        const pencere = createTemporaryObject(asilPencere, null)
        tryVerify(() => pencere.active)
        Gezgin.yigin = pencere.yigin
        Gezgin.kok(bosEkran)
        Gezgin.ac("Okuma", { kitap: sozler })
        tryVerify(() => pencere.yigin.depth === 2 && !pencere.yigin.busy, 5000)
        const ekran = pencere.yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir && ekran.activeFocus, 10000)
        const sira = ekran.okuyucu.sira
        const kutu = findChild(ekran, "sozlukAramaKutusu")
        const bp = buyukPencere(ekran)
        pencere.tuslar.keyClick(Qt.Key_K, Qt.ControlModifier, -1)
        tryVerify(() => kutu.opened)
        for (const h of "or")
            pencere.tuslar.keyClickChar(h, Qt.NoModifier, -1)
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        pencere.tuslar.keyClick(Qt.Key_Return, Qt.NoModifier, -1)
        tryVerify(() => bp.opened && !kutu.visible)
        tryVerify(() => bp.activeFocus)
        pencere.tuslar.keyClick(Qt.Key_Right, Qt.NoModifier, -1)
        compare(ekran.okuyucu.sira, sira)
        // Maddenin içindeki kelimenin küçük penceresi ve sorunun açtığı ikinci pencere de kapanınca tuşlar maddeye döner.
        bp.ac("tdv", "ihlas", false)
        tryCompare(bp.madde, "durum", "hazir", 5000)
        const liste = findChild(bp.contentItem, "tdvListesi")
        tryVerify(() => findChild(liste, "tdvMetni_paragraf") !== null)
        const metin = findChild(liste, "tdvMetni_paragraf")
        const r = metin.positionToRectangle(metin.getText(0, metin.length).indexOf("ihlâs") + 2)
        pencere.tuslar.mouseClick(metin, r.x + 1, r.y + r.height / 2, Qt.LeftButton, Qt.NoModifier, -1)
        const kucuk = findChild(bp.contentItem, "kucukPencere")
        tryVerify(() => kucuk.opened)
        pencere.tuslar.keyClick(Qt.Key_Escape, Qt.NoModifier, -1)
        tryVerify(() => !kucuk.visible)
        verify(bp.visible)
        tryVerify(() => bp.activeFocus)
        bp.baskaMaddeAc({ slug: "zaman" })
        const ikinci = bp.ustteki
        tryVerify(() => ikinci.opened && ikinci.activeFocus)
        pencere.tuslar.keyClick(Qt.Key_Escape, Qt.NoModifier, -1)
        tryVerify(() => !ikinci.visible)
        verify(bp.visible)
        tryVerify(() => bp.activeFocus)
        pencere.tuslar.keyClick(Qt.Key_Escape, Qt.NoModifier, -1)
        tryVerify(() => !bp.visible)
        compare(pencere.yigin.depth, 2)
        tryVerify(() => ekran.activeFocus)
        pencere.yigin.clear()
        pencere.close()
        sinama.Window.window.requestActivate()   // sonraki sınamaların kısayolları etkin pencere ister
        tryCompare(sinama.Window.window, "active", true)
    }

    // Kelime notundan açılan kutudan madde okunup kapatılınca imleç yine nottadır.
    function test_not_yazarken_maddeye_bakip_donulur() {
        Ayarlar.okumaTemasi = 1
        const ekran = okumaAc()
        paneliAc(ekran)
        const alan = panelde(findChild(ekran, "lugatPaneli"), "notAlani")
        mouseClick(alan)
        for (const h of "abc")
            keyClick(h)
        keyClick(Qt.Key_K, Qt.ControlModifier)
        const kutu = findChild(ekran, "sozlukAramaKutusu")
        tryVerify(() => kutu.opened)
        for (const h of "or")
            keyClick(h)
        tryCompare(kutu.arama, "durum", "hazir", 5000)
        keyClick(Qt.Key_Return)
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened && !kutu.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        tryVerify(() => alan.activeFocus)
        for (const h of " tn")
            keyClick(h)
        compare(alan.text, "abc tn")
        compare(Ayarlar.okumaTemasi, 1)
        // Notun ortasında da.
        for (const tus of [Qt.Key_Home, Qt.Key_Right])
            keyClick(tus)
        keyClick(Qt.Key_K, Qt.ControlModifier)
        tryVerify(() => kutu.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        tryVerify(() => alan.activeFocus)
        wait(100)
        keyClick("x")
        compare(alan.text, "axbc tn")
        tryCompare(ekran.lugat, "notMetni", "abc tn")   // odak kaybında yazılmıştı
        Ayarlar.okumaTemasi = -1
    }

    function test_not_alani_hatada_gizli() {
        Sinama.bakHatasi = true
        Sinama.bakGecikmesi = 400
        const ekran = okumaAc()
        kelimeyeBas(ekran, 0)
        const panel = findChild(ekran, "lugatPaneli")
        tryVerify(() => findChild(panel, "notAlani").visible)   // aranırken (taslak)
        tryCompare(ekran.lugat, "durum", "ulasilamadi", 10000)
        tryCompare(findChild(panel, "lugatIleti"), "text", "Sunucuya ulaşılamadı")
        verify(!findChild(panel, "notAlani").visible)
        verify(!findChild(panel, "notEtiketi").visible)
    }

    // Masaüstü 6: bağlantı dosyası yokken (VeriVekili.baglantiVar false) üst çubuktaki sözlük noktası gizli (kırmızı
    // "Sözlük bağlı değil" değil); sonuç gelmeyen kelimede panel ileti satırı yerine "Bağlantı dosyası gerekli" kartını
    // gösterir. Dosya gelince (baglantiDegisti) kelimeye kendiliğinden yeniden bakılır, kart kalkar, nokta döner.
    function test_baglanti_dosyasi_yokken_kart() {
        Sinama.bakHatasi = true
        Sinama.baglantiKaldir(true)
        try {
            const ekran = okumaAc()
            const nokta = findChild(ekran, "baglantiNoktasi")
            tryCompare(SozlukVekili, "baglanti", 1, 5000)   // nabız sahte sözlük sunucusuna ulaşıyor
            verify(!nokta.visible)
            const k = kelimeyeBas(ekran, 0)
            tryCompare(ekran.lugat, "durum", "ulasilamadi", 10000)
            const panel = findChild(ekran, "lugatPaneli")
            tryCompare(panel, "opacity", 1, 2000)
            const kart = panelde(panel, "baglantiKarti")
            verify(kart.visible)
            compare(findChild(kart, "baglantiKartiEtiketi").text, "BAĞLANTI DOSYASI GEREKLİ")
            compare(findChild(kart, "baglantiKartiAciklamasi").Accessible.name,
                    "Eşitleme, sözlük ve okuma planları için sorumlunun verdiği okur-baglanti.json dosyasını içe aktar.")
            compare(findChild(kart, "baglantiKartiDugmesi").text, "İçe aktar…")
            verify(!findChild(panel, "lugatIleti").visible)
            verify(!findChild(panel, "sozlukKapaliBolumu").visible)

            Sinama.bakHatasi = false
            Sinama.baglantiKaldir(false)   // içe aktarma gibi: baglantiDegisti
            tryCompare(ekran.lugat, "durum", "sonuc", 10000)
            compare(ekran.lugat.kelime, k.dokunus.kelime)
            verify(!kart.visible)
            tryVerify(() => nokta.visible)
        } finally {
            Sinama.baglantiKaldir(false)
        }
    }

    // "Sözlüğü kapalı tut" seçilmişse panel genel "Sunucuya ulaşılamadı" yerine bunu söyleyen satırı ve "Sözlüğü aç"
    // düğmesini gösterir; ağa çıkılmaz. Düğme sözlüğü açar ve kelimeye hemen yeniden bakar (iki temada).
    function test_kapali_sozluk_paneli_data() {
        return [ { tag: "açık tema", tema: 0 }, { tag: "koyu tema", tema: 1 } ]
    }
    function test_kapali_sozluk_paneli(veri) {
        const eskiTema = Ayarlar.temaKipi
        Ayarlar.temaKipi = veri.tema
        Ayarlar.sozlukKapali = true
        try {
            const istek0 = Sinama.istekSayisi("/v1/")
            const bak0 = Sinama.istekSayisi("/v1/bak")
            const ekran = okumaAc()
            const k = kelimeyeBas(ekran, 1)
            tryCompare(ekran.lugat, "durum", "kapali", 10000)
            const panel = findChild(ekran, "lugatPaneli")
            tryCompare(panel, "opacity", 1, 2000)
            compare(Tema.koyu, veri.tema === 1)
            verify(findChild(panel, "sozlukKapaliBolumu").visible)
            compare(findChild(panel, "sozlukKapaliIletisi").text,
                    "Sözlük kapalı: baktığın kelimeler sözlük sunucusuna gönderilmiyor.")
            verify(!findChild(panel, "lugatIleti"))   // genel ileti satırı yok
            verify(!findChild(panel, "notAlani").visible)
            const dugme = panelde(panel, "sozluguAcDugmesi")
            verify(dugme.visible)
            compare(dugme.text, "Sözlüğü aç")
            wait(100)
            compare(Sinama.istekSayisi("/v1/"), istek0)

            mouseClick(dugme)
            verify(!Ayarlar.sozlukKapali)
            tryCompare(ekran.lugat, "durum", "sonuc", 10000)
            compare(ekran.lugat.kelime, k.dokunus.kelime)
            compare(Sinama.istekSayisi("/v1/bak"), bak0 + 1)
            tryVerify(() => !findChild(panel, "sozlukKapaliBolumu").visible)
            tryVerify(() => findChild(panel, "kart_tdv") !== null && findChild(panel, "kart_tdv").visible)
        } finally {
            Ayarlar.temaKipi = eskiTema
        }
    }

    // ---- Anytype iş durumu (Aşama 2 Görev 9, K11/K12/K30): AnytypeVekili motorsuz sürülür (Sinama.anytype*). ----

    // Panelin sözcüğünün kimlikleri (katlı anahtar: Kelime sayfasının anahtarı; en yeni notun anahtarı).
    function kimlikler(ekran) {
        tryVerify(() => ekran.lugat.sozcuk.length > 0, 5000)
        return SozlukVekili.sozcukKimlikleri(ekran.lugat.sozcuk)
    }

    function test_anytype_noktasi_is_durumunu_gosterir() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        paneliAc(ekran, 2)
        const panel = findChild(ekran, "lugatPaneli")
        const k = kimlikler(ekran).katliAnahtar
        verify(k && k.length > 0, "katlı anahtar yok")
        const nokta = findChild(panel, "lugatAnytypeNoktasi")
        verify(nokta)
        // Durum yokken (iş görülmedi, sayfa yok) nokta yok.
        verify(!nokta.visible)
        // Düzeltme 2 (A2-36): sırada bekleyen ama yazılamayan iş "bekliyor" (saat), yeşil "Anytype'ta" değil.
        const durumlar = [["esitleniyor", "Anytype'a yazılıyor"], ["esitli", "Anytype'ta"],
                          ["bekliyor", "Bekliyor: Anytype'a henüz gitmedi"], ["bagliDegil", "Anytype'a yazılamadı"]]
        for (const [durum, metin] of durumlar) {
            Sinama.anytypeKelimeDurumu(k, durum)
            tryCompare(nokta, "durum", durum)
            verify(nokta.visible)
            compare(nokta.metin, metin)
            compare(nokta.Accessible.name, metin)
            if (durum === "bekliyor") {
                const simge = findChild(nokta, "durumSimgesi_bekliyor")
                verify(simge, "bekliyor simgesi (saat) yok")
                tryCompare(simge, "opacity", 1)
                compare(simge.ad, "durumSaat")
                compare(findChild(nokta, "durumSimgesi_esitli").visible, false)
                nokta.forceActiveFocus(Qt.TabFocusReason)
                tryVerify(() => nokta.ipucuAcik)
                compare(findChild(panel, "lugatAnytypeIpucuMetni").text, metin)
                findChild(panel, "lugatKapat").forceActiveFocus(Qt.TabFocusReason)
                tryVerify(() => !nokta.ipucuAcik)
            }
        }
        // Başka kelimenin durumu bu noktayı değiştirmez.
        Sinama.anytypeKelimeDurumu(k + "-baska", "esitleniyor")
        wait(50)
        compare(nokta.durum, "bagliDegil")
        // Klavyeyle ulaşılır; odakta ipucu açılır.
        nokta.forceActiveFocus(Qt.TabFocusReason)
        tryVerify(() => nokta.ipucuAcik)
        compare(findChild(panel, "lugatAnytypeIpucuMetni").text, "Anytype'a yazılamadı")
        // Simge kutusu sabit: durum değişince başlık kaymaz.
        const x0 = findChild(panel, "lugatKelime").x
        Sinama.anytypeKelimeDurumu(k, "esitli")
        tryCompare(nokta, "durum", "esitli")
        compare(findChild(panel, "lugatKelime").x, x0)
        // Anytype kurulmamışsa nokta yok.
        Sinama.anytypeKur(false)
        tryVerify(() => !nokta.visible)
    }

    // A2A-43: bu cihaz kaydetmiyorken ya da kelimenin notu kaydedilmeden beklerken nokta yeşil "Anytype'ta" demez; saat ve
    // göstergenin sözüyle neyin beklediği.
    function test_kaydetmeyen_kipte_ve_taslakta_anytypeta_denmez() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            paneliAc(ekran, 2)
            const panel = findChild(ekran, "lugatPaneli")
            const k = kimlikler(ekran).katliAnahtar
            const sozcuk = ekran.lugat.sozcuk
            const nokta = findChild(panel, "lugatAnytypeNoktasi")
            const bak = (durum, metin) => {
                tryCompare(nokta, "metin", metin)
                compare(nokta.durum, durum)
                compare(nokta.Accessible.name, metin)
            }
            Sinama.anytypeKelimeDurumu(k, "esitli")
            bak("esitli", "Anytype'ta")
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            bak("bekliyor", "Okur şu an Ofis Mac cihazında açık; bu cihaz kaydetmiyor.")
            KelimeTaslaklari.taslakKoy(sozcuk, "yarım not")
            const kapaninca = "1 değişiklik bekliyor; Okur Ofis Mac cihazında kapanınca gönderilecek."
            bak("bekliyor", kapaninca)
            KelimeTaslaklari.taslakSil(sozcuk)
            Sinama.anytypeKelimeDurumu(k, "bekliyor")
            bak("bekliyor", kapaninca)
            Sinama.anytypeOturum("kaydetmiyor", "")
            bak("bekliyor", "1 değişiklik bekliyor; Okur başka bir cihazında kapanınca gönderilecek.")
            // Yazılamadı örtülmez; sayfasız kelimede kaydedilmemiş not yoksa simge yok.
            Sinama.anytypeKelimeDurumu(k, "bagliDegil")
            bak("bagliDegil", "Anytype'a yazılamadı")
            Sinama.anytypeKelimeDurumu(k, "")
            tryVerify(() => !nokta.visible)
            Sinama.anytypeKelimeDurumu(k, "esitli")
            Sinama.anytypeOturum("serbest", "")
            bak("esitli", "Anytype'ta")
            // Kaydederken de yazılamamış (ertelenmiş) taslak bekliyorsa yeşil yok.
            KelimeTaslaklari.ertelenenler = Object.assign({}, KelimeTaslaklari.ertelenenler, { ["taslak:" + sozcuk]: true })
            KelimeTaslaklari.taslaklar = Object.assign({}, KelimeTaslaklari.taslaklar, { [sozcuk]: "yarım not" })
            const kaydedince = "Kaydedilmemiş notun var; kaydedince Anytype'a gönderilecek."
            bak("bekliyor", kaydedince)
            // m-4: kelimenin Anytype sayfası henüz yokken de.
            Sinama.anytypeKelimeDurumu(k, "")
            bak("bekliyor", kaydedince)
            verify(nokta.visible)
            Sinama.anytypeKelimeDurumu(k, "bagliDegil")
            bak("bagliDegil", "Anytype'a yazılamadı")
            Sinama.anytypeKelimeDurumu(k, "")
            bak("bekliyor", kaydedince)
            KelimeTaslaklari.taslakSil(sozcuk)
            tryVerify(() => !nokta.visible)
            Sinama.anytypeKelimeDurumu(k, "esitli")
            bak("esitli", "Anytype'ta")
        } finally {
            KelimeTaslaklari.temizle()
            Sinama.anytypeOturum("serbest", "")
        }
    }

    function test_anytype_kurulmamisken_nokta_yok() {
        Sinama.anytypeKur(false)
        const ekran = okumaAc()
        paneliAc(ekran, 2)
        const k = kimlikler(ekran).katliAnahtar
        Sinama.anytypeKelimeDurumu(k, "esitli")
        wait(50)
        verify(!findChild(findChild(ekran, "lugatPaneli"), "lugatAnytypeNoktasi").visible)
    }

    function test_panel_acilinca_kelime_cekilir_bir_kez() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        const a = paneliAc(ekran, 2)
        const k = kimlikler(ekran).katliAnahtar
        tryVerify(() => Sinama.anytypeCagrilari().indexOf("kelimeCek:" + k) >= 0, 5000)
        // Özet güncellemeleri (sayaç, not) yeniden çekmez.
        SozlukVekili.maddeAcildi("kubbealti", "baska-madde")
        const panel = findChild(ekran, "lugatPaneli")
        mouseClick(panelde(panel, "notAlani"))
        keyClick(Qt.Key_N)
        mouseClick(findChild(panel, "lugatKapat"))
        tryVerify(() => !panel.visible)
        compare(Sinama.anytypeCagrilari().filter(c => c === "kelimeCek:" + k).length, 1)
        // Yeniden açılınca bir kez daha.
        mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryVerify(() => Sinama.anytypeCagrilari().filter(c => c === "kelimeCek:" + k).length === 2, 5000)
        wait(100)
        compare(Sinama.anytypeCagrilari().filter(c => c.startsWith("kelimeCek:")).length, 2)
    }

    function test_salt_okunur_kelime_notu() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        const a = paneliAc(ekran, 2)
        const panel = findChild(ekran, "lugatPaneli")
        kimlikler(ekran)
        verify(SozlukVekili.notKaydet(ekran.lugat.sozcuk, "", "Anytype'ta renkli not").length > 0)
        const alan = panelde(panel, "notAlani")
        tryCompare(alan, "text", "Anytype'ta renkli not")
        verify(!alan.readOnly)
        const aciklama = findChild(panel, "saltOkunurAciklamasi")
        verify(aciklama && !aciklama.visible)
        const n = kimlikler(ekran).notAnahtari
        verify(n && n.length > 0, "not anahtarı yok")
        Sinama.anytypeSaltOkunur([n])
        tryCompare(alan, "readOnly", true)
        verify(aciklama.visible)
        compare(aciklama.text, "Bu not Anytype'ta düzenlenmiş; orada düzenle")
        compare(alan.Accessible.description, "Bu not Anytype'ta düzenlenmiş; orada düzenle")
        // Yazılamaz: tuş metni değiştirmez; işlenmeyen tuş okumaya sızmaz (End kitabın sonuna atlamaz); kapanınca
        // (yazım) not aynı kalır.
        const sayfa0 = ekran.okuyucu.basiliNo
        mouseClick(alan)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_PageDown)
        compare(alan.text, "Anytype'ta renkli not")
        compare(ekran.okuyucu.basiliNo, sayfa0)
        mouseClick(findChild(panel, "lugatKapat"))
        tryVerify(() => !panel.visible)
        mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(alan, "text", "Anytype'ta renkli not")
        verify(alan.readOnly)
        // Düzelince (Anytype'ta düz metne dönünce) yeniden yazılabilir.
        Sinama.anytypeSaltOkunur([])
        tryCompare(alan, "readOnly", false)
        verify(!aciklama.visible)
    }

    function test_kaydetmeyen_kipte_not_alani_soluk() {
        Sinama.anytypeKur(true)
        Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
        try {
            const ekran = okumaAc()
            paneliAc(ekran, 2)   // bakış yine yapılır (kayıtsız)
            const panel = findChild(ekran, "lugatPaneli")
            const alan = panelde(panel, "notAlani")
            verify(alan.visible)
            compare(alan.enabled, false)
            verify(alan.opacity < 1)
            Bildirim.acik = false
            mouseClick(alan)
            tryVerify(() => Bildirim.acik)
            compare(Bildirim.metin, AnytypeVekili.kaydetmiyorMetni())
            wait(100)
            verify(Sinama.anytypeCagrilari().every(c => !c.startsWith("kelimeCek:")))
            Sinama.anytypeOturum("serbest", "")
            tryCompare(alan, "enabled", true)
            compare(alan.opacity, 1)
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Söz öbeği (tasarım 2026-12-24 §5): aranırken söylenir, altında parça kartları (basınca o parçanın maddesi); bulunan madde
    // onların yerine geçer, başlığı büyük yazılır. Parçalarda not alanı yok; uzun başlık kesilmeden sarar.
    // Üstte bütünün manası, başlık onun adı; altında her kelime için ince ayraç, adı ve kendi manası; basılan kart büyük pencerede.
    function test_kelime_maddeleri_data() {
        return [{ tag: "yok", kelimeler: [] }, { tag: "bir", kelimeler: ["<b>ihlâs</b>"] },
                { tag: "dört, dar pencere", kelimeler: ["bir", "iki", "üç", "çok uzun yazılmış bir dördüncü kelime adı, satıra sığmaz"], dar: true }]
    }
    function test_kelime_maddeleri(veri) {
        Sinama.tamlama = "<i>zaman</i>-ı ihlâs-ı tâmmın uzunca bir adı"
        Sinama.altKelimeler = veri.kelimeler.join("|")
        if (veri.dar) {
            yigin.anchors.fill = undefined
            yigin.width = 960
            yigin.height = 640
        }
        const ekran = okumaAc()
        const k = paneliAc(ekran, 0)
        const panel = findChild(ekran, "lugatPaneli")
        const baslik = findChild(panel, "lugatKelime")
        compare(ekran.lugat.kelime, k.dokunus.kelime)
        compare(baslik.text, veri.kelimeler.length ? Sinama.tamlama : k.dokunus.kelime)
        compare(baslik.textFormat, Text.PlainText)
        verify(!baslik.truncated && baslik.lineCount === (veri.kelimeler.length ? 2 : 1))
        let turler = ["kubbealti", "ilgiliTdv"]
        for (const _ of veri.kelimeler)
            turler = turler.concat(["kelimeBasligi", "tdv", "ayrinti", "kubbealti"])
        compare(ekran.lugat.satirlar.map(s => s.tur), turler)
        const kaydirma = findChild(panel, "lugatKaydirma"), sutun = kaydirma.contentItem.children[0]
        const satirlar = Array.from(sutun.children).filter(o => o.objectName.startsWith("kart_") && o.visible)
        compare(satirlar.length, turler.length)
        const ust = (o) => o.mapToItem(sutun, 0, 0).y
        for (let i = 1; i < satirlar.length; ++i)
            verify(ust(satirlar[i]) >= ust(satirlar[i - 1]) + satirlar[i - 1].height)
        veri.kelimeler.forEach((soz, i) => {
            const satir = satirlar[2 + 4 * i], ad = findChild(satir, "kelimeBasligi"), cizgi = findChild(satir, "kelimeAyraci")
            compare(ad.text, soz)
            compare(ad.textFormat, Text.PlainText)
            verify(!ad.truncated && ad.width <= satir.width && ad.mapToItem(satir, 0, ad.height).y <= satir.height)
            verify(ad.font.pixelSize < baslik.font.pixelSize && ad.font.pixelSize > findChild(satirlar[3], "kartMetni_tdv").font.pixelSize)
            verify(cizgi.visible && cizgi.height <= 1.5 && cizgi.width === satir.width && ust(cizgi) + cizgi.height <= ust(ad))
            verify(!satir.dugme)
            compare(satir.Accessible.role, Accessible.Heading)
            compare(satir.Accessible.name, soz)
        })
        compare(findChild(satirlar[0], "kartEtiketi_kubbealti").text, "KUBBEALTI · ZAMAN")
        if (veri.kelimeler.length) {   // son kart panelin içinde kayarak görünür; kendi maddesini açar
            const son = satirlar[satirlar.length - 1]
            compare(findChild(son, "kartEtiketi_kubbealti").text, "KUBBEALTI · İHLÂS")
            verify(kaydirma.contentHeight > kaydirma.height && panel.height <= findChild(ekran, "kagit").height)
            kaydirma.contentY = Math.min(ust(son), kaydirma.contentHeight - kaydirma.height)
            mouseClick(son, son.width / 2, 20)
            const bp = buyukPencere(ekran)
            tryVerify(() => bp.opened)
            compare(SozlukVekili.acilisSayisi("kubbealti", "694355"), 1)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !bp.visible)
            // Tanımın hemen altındaki satır hedef maddeyi açar (açılış sayısı değişince satırlar yeniden kuruldu).
            const ayrinti = Array.from(sutun.children).filter(o => o.objectName.startsWith("kart_") && o.visible)[4]
            compare(findChild(ayrinti, "kartEtiketi_ayrinti").text, "Ayrıntısı: el-BÜYÜK")
            compare(ayrinti.Accessible.role, Accessible.Button)
            kaydirma.contentY = Math.min(ust(ayrinti), kaydirma.contentHeight - kaydirma.height)
            mouseClick(ayrinti, 40, ayrinti.height / 2)
            tryVerify(() => bp.opened)
            compare(bp.madde.site + ":" + bp.madde.maddeId, "tdv:buyuk")
            keyClick(Qt.Key_Escape)
            tryVerify(() => !bp.visible)
        }
        // Önbellekten aynısı.
        const n = Sinama.istekSayisi("/v1/bak"), once = JSON.stringify(ekran.lugat.satirlar.map(s => [s.tur, s.baslik, s.maddeId]))
        ekran.lugat.yenidenBak()
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        compare(JSON.stringify(ekran.lugat.satirlar.map(s => [s.tur, s.baslik, s.maddeId])), once)
        compare(baslik.text, veri.kelimeler.length ? Sinama.tamlama : k.dokunus.kelime)
        compare(Sinama.istekSayisi("/v1/bak"), n)
    }

    function test_soz_obegi() {
        Sinama.ifadeDurumu = "yok"
        Sinama.ifadeGecikmesi = 1500
        const ekran = okumaAc()
        const k = kelime(findChild(ekran, "tekSayfa"), 0, ekran.okuyucu.kaydirma)
        const d = Object.assign({}, k.dokunus)
        d.kelime = "zaman-ı ihlâs"
        Sinama.ikinciKelime = "zaman-ı"
        ekran.kelimeAc(d)
        const panel = findChild(ekran, "lugatPaneli")
        verify(ekran.lugat.obek)
        verify(!findChild(panel, "notAlani").visible)   // aranırken de: öbeğin sözcüğü yok
        const kart = (tur) => { const o = findChild(panel, "kart_" + tur); return o && o.visible ? o : null }
        tryVerify(() => kart("parca") !== null, 10000)
        const durum = () => findChild(panel, "obekDurumu")
        compare(durum().text, "Sözlüklerde aranıyor…")
        verify(findChild(kart("obekDurumu"), "obekAraniyor").visible)
        compare(panel.sonDuyuru, "Sözlüklerde aranıyor…")
        compare(ekran.lugat.durum, "araniyor")
        tryVerify(() => ekran.lugat.satirlar.every(s => s.metin !== "Aranıyor…"))
        compare(durum().text, "Sözlüklerde aranıyor…")   // parçalar aramayı beklemez
        tryVerify(() => durum().text === "Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı.", 5000)
        verify(!findChild(kart("obekDurumu"), "obekAraniyor").visible)
        compare(panel.sonDuyuru, "Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı.")
        compare(ekran.lugat.durum, "parcalar")
        verify(!findChild(panel, "notAlani").visible)
        compare(ekran.lugat.satirlar.map(s => s.tur), ["obekDurumu", "parcalarBasligi", "parca", "parca"])
        compare(findChild(panel, "parcalarBasligi").text, "Kelimeleri tek tek")
        const p = kart("parca")
        compare(findChild(p, "kartEtiketi_parca").text, "KUBBEALTI · ZAMAN")
        verify(findChild(p, "parcaOku").visible)
        verify(findChild(p, "kartMetni_parca").lineCount <= 3)
        const altta = (ust, alt) => alt.mapToItem(panel, 0, 0).y >= ust.mapToItem(panel, 0, ust.height).y
        verify(altta(kart("obekDurumu"), kart("parcalarBasligi")) && altta(kart("parcalarBasligi"), p))
        const baslik = findChild(panel, "lugatKelime")
        verify(!baslik.truncated)
        verify(baslik.x + baslik.width <= findChild(panel, "lugatKapat").x)
        // Klavye: Tab ile kart, Enter/Boşluk açar.
        verify(p.focusPolicy === Qt.TabFocus)
        mouseClick(p)
        const bp = buyukPencere(ekran)
        tryVerify(() => bp.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        compare(SozlukVekili.acilisSayisi("kubbealti", "742896"), 1)
        // Bulunan madde: başlığı büyük ve düz yazı, cümledeki anlam önce, öbür sözlük için tek sessiz satır.
        Sinama.ifadeGecikmesi = 0
        for (const [uyum, dipnot] of [["uygun", ""], ["bilinmiyor", "Cümledeki anlamıyla karşılaştırılamadı."]]) {
            Sinama.ifadeDurumu = uyum
            d.kelime = "zaman-ı " + uyum
            ekran.kelimeAc(d)
            tryCompare(ekran.lugat, "durum", "sonuc", 10000)
            const bulunan = kart("kubbealti"), buyuk = findChild(bulunan, "kartBasligi_kubbealti")
            compare(findChild(bulunan, "kartEtiketi_kubbealti").text, "KUBBEALTI")
            verify(buyuk.visible)
            compare(buyuk.text, "<i>ZAMÂN-I</i> UYDURMA")
            compare(buyuk.textFormat, Text.PlainText)
            verify(buyuk.font.pixelSize > findChild(bulunan, "kartEtiketi_kubbealti").font.pixelSize)
            verify(bulunan.Accessible.name.includes("ZAMÂN-I"))
            compare(findChild(bulunan, "kubbealtiAnlami").text, "2. İki")
            const gonderme = findChild(bulunan, "kartYonlendirmesi_kubbealti")
            compare(gonderme.text, "“<i>Zamân</i>” başlığı bu maddeye gönderiyor.")
            compare(gonderme.textFormat, Text.PlainText)
            tryVerify(() => altta(buyuk, gonderme) && altta(gonderme, findChild(bulunan, "kubbealtiAnlami")))
            verify(bulunan.Accessible.name.includes("gönderiyor"))
            const dip = findChild(bulunan, "kartDipnotu")
            compare(dip.visible, dipnot.length > 0)
            compare(dip.text, dipnot)
            compare(findChild(panel, "sozlukteYok").text, "TDV'de yok")
            compare(ekran.lugat.satirlar.map(s => s.tur), ["kubbealti", "sozlukteYok"])
            verify(findChild(panel, "notAlani").visible)
        }
        // Anlamı başka: metni gösterilmez, parçaların altında söylenir; satıra basınca maddesi açılır.
        Sinama.ifadeDurumu = "baska"
        d.kelime = "zaman-ı baska"
        ekran.kelimeAc(d)
        tryVerify(() => kart("baskaAnlam") !== null && ekran.lugat.satirlar.every(s => s.metin !== "Aranıyor…"), 10000)
        compare(ekran.lugat.satirlar.map(s => s.tur), ["parcalarBasligi", "parca", "parca", "baskaAnlam"])
        const baskaSatiri = kart("baskaAnlam")
        compare(findChild(baskaSatiri, "baskaAnlamIletisi").text, "Sözlükte var, ama bu cümledeki anlamı farklı.")
        const baskaAdi = findChild(baskaSatiri, "kartEtiketi_baskaAnlam")
        compare(baskaAdi.text, "KUBBEALTI · <İ>ZAMÂN-I</İ> UYDURMA")
        tryVerify(() => altta(findChild(baskaSatiri, "baskaAnlamIletisi"), baskaAdi))   // satır yerleşince
        const baskaGonderme = findChild(baskaSatiri, "duzYonlendirme")
        tryVerify(() => baskaGonderme.visible && altta(baskaAdi, baskaGonderme))
        verify(baskaGonderme.mapToItem(baskaSatiri, 0, baskaGonderme.height).y <= baskaSatiri.height)
        verify(baskaSatiri.dugme && baskaSatiri.focusPolicy === Qt.TabFocus)
        verify(baskaSatiri.Accessible.name.includes("anlamı farklı"))
        verify(!findChild(panel, "notAlani").visible)
        const kaydirma = findChild(panel, "lugatKaydirma")
        kaydirma.contentY = Math.max(0, kaydirma.contentHeight - kaydirma.height)
        mouseClick(baskaSatiri)
        tryVerify(() => bp.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        // Aynı adlı öteki madde: "İlgili TDV maddesi" gibi basılan satır.
        Sinama.ifadeDurumu = "esadli"
        d.kelime = "zaman-ı evvel"
        ekran.kelimeAc(d)
        tryVerify(() => kart("digerMadde") !== null, 10000)
        compare(findChild(panel, "kartEtiketi_digerMadde").text, "Kubbealtı’nda aynı adlı 2. madde: UYDURMA")
        const ay = findChild(kart("digerMadde"), "duzAyirt_digerMadde")
        verify(ay.visible)
        compare(ay.text, "<i>ikinci</i> madde")
        compare(ay.textFormat, Text.PlainText)
        const ad = findChild(panel, "kartEtiketi_digerMadde")
        verify(ay.mapToItem(panel, 0, 0).y >= ad.mapToItem(panel, 0, ad.height).y)
        verify(ay.mapToItem(panel, 0, ay.height).y <= kart("digerMadde").mapToItem(panel, 0, kart("digerMadde").height).y)
        verify(!findChild(kart("kubbealti"), "kartAyirt_kubbealti").visible)   // alan yoksa satır yok
        verify(findChild(panel, "notAlani").visible)
        mouseClick(kart("digerMadde"))
        tryVerify(() => bp.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        compare(SozlukVekili.acilisSayisi("kubbealti", "742896"), 3)
        // Uzun seçim: ileti, istek yok, not alanı yok.
        const n = Sinama.istekSayisi("/v1/")
        d.kelime = "bir iki üç dört beş altı yedi"
        ekran.kelimeAc(d)
        compare(ekran.lugat.durum, "uzun")
        tryCompare(findChild(panel, "lugatIleti"), "text", "Seçim uzun. En çok 6 kelime seçin.")
        verify(!findChild(panel, "notAlani").visible)
        wait(200)
        compare(Sinama.istekSayisi("/v1/ifade") + Sinama.istekSayisi("/v1/bak"), n - Sinama.istekSayisi("/v1/saglik") - Sinama.istekSayisi("/v1/kubbealti") - Sinama.istekSayisi("/v1/tdv")
                - Sinama.istekSayisi("/v1/kok") - Sinama.istekSayisi("/v1/oneri"))
    }

    // Öbeğe eski sürümde yazılmış not, öbek parçalarına ayrılsa da görünür ve düzenlenir (bağlantı yokken de).
    function test_obegin_eski_notu_parcalarda() {
        const ekran = okumaAc()
        const d = Object.assign({}, kelime(findChild(ekran, "tekSayfa"), 0, ekran.okuyucu.kaydirma).dokunus)
        d.kelime = "zaman-ı ihlâs"
        Sinama.obekNotuYaz(d.kelime, "eski not")
        Sinama.ikinciKelime = "zaman-ı"
        const panel = findChild(ekran, "lugatPaneli"), alan = findChild(panel, "notAlani")
        for (const hata of [false, true]) {
            Sinama.ifadeDurumu = hata ? "" : "yok"
            Sinama.bakHatasi = hata
            ekran.kelimeAc(d)
            tryVerify(() => ekran.lugat.obek && ekran.lugat.sozcuk.length > 0, 10000)
            tryVerify(() => alan.visible)
            compare(alan.text, "eski not")
        }
        alan.forceActiveFocus()
        alan.cursorPosition = alan.length
        keyClick(Qt.Key_X)
        panel.kapat()
        ekran.kelimeAc(d)
        tryCompare(alan, "text", "eski notx", 10000)
        verify(!panel.notBekliyor)
    }

    // Tasarım 2026-12-24 R1: boyalı kelimede panelin son satırı "Rengi kaldır"; kaldırınca "Renklendir". Panelin altında
    // sabittir (kaydırmadan görünür), ulaşılamadıda da vardır; sayfadaki boya hemen kalkar.
    function test_rengi_kaldir_satiri() {
        const ekran = okumaAc()
        const k = paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        const satir = findChild(panel, "lugatRenkSatiri")
        verify(satir)
        verify(!satir.visible)   // maddesi açılmamış: boyalı değil
        const kaydirma = findChild(panel, "lugatKaydirma")
        const tamAlt = kaydirma.y + kaydirma.height
        SozlukVekili.maddeAcildi("kubbealti", "694355")
        tryVerify(() => satir.visible)
        compare(satir.text, "Rengi kaldır")
        compare(satir.Accessible.name, "Rengi kaldır")
        verify(satir.height >= 40)
        // Panelin içinde, kaydırılan içeriğin altında (örtmez).
        verify(kaydirma.y + kaydirma.height <= satir.mapToItem(panel, 0, 0).y)
        verify(satir.mapToItem(panel, 0, satir.height).y <= panel.height)
        const katli = ekran.okuyucu.katliAnahtar(k.dokunus.kelime)
        mouseClick(satir)
        compare(satir.text, "Renklendir")
        compare(ekran.lugat.renkDurumu, "kaldirilmis")
        verify(ekran.lugat.acik)
        compare(SozlukVekili.acilisSayisi("kubbealti", "694355"), 1)
        verify(ekran.activeFocus)   // tıklama klavyeyi okumadan almaz
        mouseClick(satir)
        compare(satir.text, "Rengi kaldır")
        // Klavyeyle.
        satir.forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Return)
        compare(satir.text, "Renklendir")
        keyClick(Qt.Key_Space)
        compare(satir.text, "Rengi kaldır")
        // Ağ yokken de.
        Sinama.bakHatasi = true
        ekran.forceActiveFocus()
        const d = Object.assign({}, k.dokunus)
        d.baglam = "önbellekte olmayan " + d.kelime
        d.baglamOfseti = 19
        ekran.kelimeAc(d)
        tryCompare(ekran.lugat, "durum", "ulasilamadi", 5000)
        verify(satir.visible)
        mouseClick(satir)
        compare(satir.text, "Renklendir")
        // Ayar kapalıyken satır yok, içerik yeri geri gelir.
        Ayarlar.boyama = false
        tryVerify(() => !satir.visible)
        compare(kaydirma.y + kaydirma.height, tamAlt)
        Ayarlar.boyama = true
    }

    // R8: kaydetmeyen kipte satır soluk; basınca kipin açıklaması, renk değişmez.
    function test_kaydetmeyen_kipte_renk_satiri() {
        const ekran = okumaAc()
        paneliAc(ekran)
        const panel = findChild(ekran, "lugatPaneli")
        const satir = findChild(panel, "lugatRenkSatiri")
        SozlukVekili.maddeAcildi("tdv", "ihlas")
        tryVerify(() => satir.visible)
        compare(satir.opacity, 1)
        Sinama.anytypeKur(true)
        Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
        try {
            tryVerify(() => satir.opacity < 1)
            Bildirim.acik = false
            mouseClick(satir)
            tryVerify(() => Bildirim.acik)
            compare(Bildirim.metin, AnytypeVekili.kaydetmiyorMetni())
            compare(ekran.lugat.renkDurumu, "boyali")
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // A2-15: kullanıcı Lügat'ı arşivlediyse panel söyler.
    function test_lugat_arsivde_satiri() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        paneliAc(ekran, 2)
        const panel = findChild(ekran, "lugatPaneli")
        const satir = findChild(panel, "lugatAnytypeBilgisi")
        verify(satir && !satir.visible)
        Sinama.anytypeLugatArsivde(true)
        tryVerify(() => satir.visible)
        compare(satir.text, "Lügat Anytype'ta arşivde: kelime sayfaları yazılıyor ama Lügat'a eklenmiyor.")
        // Ekran okuyucu satırı metniyle okur (düzeltme 1: rolü ve adı yoktu).
        compare(satir.Accessible.role, Accessible.StaticText)
        compare(satir.Accessible.name, satir.text)
        Sinama.anytypeLugatArsivde(false)
        tryVerify(() => !satir.visible)
    }

    // Görev 4 düzeltme 2 (I-1) × Görev 9: kelime şeması alanın eşitlenmesini uzun beklerken panel AnytypeVekili.kelimeBeklemesi
    // bağıyla bilgi satırını gösterir (sessiz kalmaz); bekleme bitince kalkar. Arşiv satırı önce gelir; kurulmamışken satır yok.
    function test_lugat_kelime_beklemesi_satiri() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        paneliAc(ekran, 2)
        const panel = findChild(ekran, "lugatPaneli")
        const satir = findChild(panel, "lugatAnytypeBilgisi")
        verify(satir && !satir.visible)
        Sinama.anytypeKelimeBeklemesi(true)
        tryVerify(() => satir.visible)
        compare(satir.text, AnytypeVekili.kelimeBeklemesiMetni)
        compare(satir.Accessible.name, AnytypeVekili.kelimeBeklemesiMetni)
        verify(satir.text.indexOf("eşitlenmesini bekliyor") >= 0)
        Sinama.anytypeLugatArsivde(true)
        tryCompare(satir, "text", "Lügat Anytype'ta arşivde: kelime sayfaları yazılıyor ama Lügat'a eklenmiyor.")
        Sinama.anytypeLugatArsivde(false)
        tryCompare(satir, "text", AnytypeVekili.kelimeBeklemesiMetni)
        Sinama.anytypeKur(false)
        tryVerify(() => !satir.visible)
        Sinama.anytypeKur(true)
        tryVerify(() => satir.visible)
        Sinama.anytypeKelimeBeklemesi(false)
        tryVerify(() => !satir.visible)
        compare(satir.text, "")
    }

    // ---- Görev 9 düzeltme 1 ----

    // I1 (sınıf: alan düzenlenemez olurken yazılmamış metin) — sonuç hâli, kaydetmeyen kipe düşüş: yazılan not kip değişmeden
    // (kaydetmeBitiyor; veri kapısı ondan sonra kapanır) yazılır. Alan odaktayken edilgin olmaz: metin ve imleç yerinde, salt
    // okunur ve soluk. Kullanıcıya söylenir (Bildirim: ekran okuyucuya AlertMessage).
    function test_kaydetmeyen_kipe_dusunce_yazilan_not_yitmez() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            const a = paneliAc(ekran, 2)
            const panel = findChild(ekran, "lugatPaneli")
            kimlikler(ekran)
            const alan = panelde(panel, "notAlani")
            mouseClick(alan)
            verify(alan.activeFocus)
            keyClick(Qt.Key_A)
            keyClick(Qt.Key_B)
            keyClick(Qt.Key_C)
            Bildirim.acik = false
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            verify(alan.activeFocus, "odaktaki alan edilgin olup odağı yitirdi")
            compare(alan.text, "abc")
            verify(alan.readOnly)
            verify(alan.opacity < 1)
            tryVerify(() => Bildirim.acik)
            // M-3 (dal sonu): kip şeridi görünürken bildirim şeridin cümlesini yinelemez, yalnız ikinci cümleyi söyler.
            verify(ekran.kaydetmeyenSerit.visible)
            compare(Bildirim.metin, "Yazdığın not kaydedildi.")
            keyClick(Qt.Key_X)   // artık yazılmaz, sızmaz
            compare(alan.text, "abc")
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            Sinama.anytypeOturum("serbest", "")
            mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
            tryCompare(ekran.lugat, "durum", "sonuc", 5000)
            tryCompare(alan, "text", "abc")
            compare(ekran.lugat.notMetni, "abc")
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // I1 — aranırken (sözcük henüz bilinmiyor) kaydetmeyen kipe düşüş: denetleyicinin bakış taslağı sonuç gelince yazılmaya
    // çalışılırdı (kapı kapalı: yitiyordu). Metin yerel depoda tutulur; sonuç gelince sözcüğün bekleyen taslağı olur
    // (KelimeTaslaklari: kapanış uyarısı sayar, Kelimeler gösterir), alanda ve açıklama satırında görünür; kaydetmeye dönünce bir
    // kez yazılır. Düzeltme 2: metinler değişti ("bu bilgisayarda saklanıyor"; "kapatırsan yitirilir" artık doğru değil).
    function test_aranirken_kaydetmeyen_kipe_dusunce_not_yitmez() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            const sayfa = findChild(ekran, "tekSayfa")
            const a = paneliAc(ekran, 2)   // kaydederken: sözcük (İHLÂS) kaydı oluşur
            const panel = findChild(ekran, "lugatPaneli")
            const sozcuk = (kimlikler(ekran), ekran.lugat.sozcuk)
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            // Önbellekte olmayan başka bir yazılış (sahte sunucu onu da İHLÂS'a çıkarır): bakış ağa gider, aranırken sürer.
            let b = null
            for (let n = 3; n < 40 && !b; ++n) {
                const k = kelime(sayfa, n)
                if (k && ekran.okuyucu.katliAnahtar(k.dokunus.kelime) !== ekran.okuyucu.katliAnahtar(a.dokunus.kelime))
                    b = k
            }
            verify(b)
            Sinama.bakGecikmesi = 2500
            mouseClick(sayfa, b.x, b.y)
            tryCompare(ekran.lugat, "durum", "araniyor")
            tryCompare(panel, "opacity", 1, 2000)
            wait(250)
            const alan = panelde(panel, "notAlani")
            tryVerify(() => alan.visible)
            mouseClick(alan)
            tryVerify(() => alan.activeFocus)
            keyClick(Qt.Key_X)
            keyClick(Qt.Key_Y)
            keyClick(Qt.Key_Z)
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            compare(alan.text, "xyz")
            verify(alan.readOnly)
            compare(ekran.lugat.durum, "araniyor")   // düşüş gerçekten aranırken oldu
            tryCompare(ekran.lugat, "durum", "sonuc", 10000)
            compare(ekran.lugat.sozcuk, sozcuk)
            tryVerify(() => KelimeTaslaklari.taslaklar[sozcuk] === "xyz")
            compare(alan.text, "xyz")
            const bekliyor = findChild(panel, "notBekliyorAciklamasi")
            verify(bekliyor && bekliyor.visible)
            compare(bekliyor.text, "Kaydedilmemiş notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır.")
            compare(bekliyor.Accessible.name, bekliyor.text)
            verify(ekran.kaydetmeyenSerit.visible)
            compare(Bildirim.metin, "Notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır.")   // M-3
            tryVerify(() => findChild(panel, "notBekliyorEtiketi").visible)
            compare(alan.opacity, 1)   // bekleyen metin tam kontrastla (AAA)
            compare(ekran.lugat.notMetni, "")   // kaydetmeyen kipte yazılmadı
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "xyz")
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => !(sozcuk in KelimeTaslaklari.taslaklar))
            Sinama.bakGecikmesi = 0
            mouseClick(sayfa, b.x, b.y)
            tryCompare(ekran.lugat, "durum", "sonuc", 5000)
            tryCompare(alan, "text", "xyz")
            tryCompare(ekran.lugat, "notMetni", "xyz")
            verify(!findChild(panel, "notBekliyorAciklamasi").visible)
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // I1 — yazarken not salt okunura döner (Anytype'ta biçimlendi): yazılan metin odak beklenmeden yazılır (Görev 7: Anytype'ta
    // notun altına "Okur'daki sürüm"), alan metni yerinde; kullanıcıya söylenir. Kapanışta ikinci kez yazılmaz.
    function test_yazarken_salt_okunura_donen_not_yitmez() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        const a = paneliAc(ekran, 2)
        const panel = findChild(ekran, "lugatPaneli")
        kimlikler(ekran)
        verify(SozlukVekili.notKaydet(ekran.lugat.sozcuk, "", "ilk").length > 0)
        const alan = panelde(panel, "notAlani")
        tryCompare(alan, "text", "ilk")
        const n = kimlikler(ekran).notAnahtari
        mouseClick(alan)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Space)
        keyClick(Qt.Key_E)
        keyClick(Qt.Key_K)
        compare(alan.text, "ilk ek")
        Bildirim.acik = false
        Sinama.anytypeSaltOkunur([n])
        tryCompare(alan, "readOnly", true)
        verify(alan.activeFocus)
        compare(alan.text, "ilk ek")
        tryCompare(ekran.lugat, "notMetni", "ilk ek")
        tryVerify(() => Bildirim.acik)
        compare(Bildirim.metin, "Bu not Anytype'ta düzenlenmiş. Yazdığın metin kaydedildi; Anytype'ta notun altında ayrı bir sürüm olarak durur.")
        mouseClick(findChild(panel, "lugatKapat"))
        tryVerify(() => !panel.visible)
        mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(alan, "text", "ilk ek")
        compare(kimlikler(ekran).notAnahtari, n)   // yeni not açılmadı
    }

    // m4 (b) ve I1'in ters yüzü: salt okunur alan odaktayken not uzaktan değişir; odak bırakılınca ya da panel kapanırken
    // eski metin yazılmaz (notKaydet gitmez), alan yeni metne döner.
    function test_salt_okunur_alan_bayat_metni_yazmaz() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        const a = paneliAc(ekran, 2)
        const panel = findChild(ekran, "lugatPaneli")
        kimlikler(ekran)
        const sozcuk = ekran.lugat.sozcuk
        verify(SozlukVekili.notKaydet(sozcuk, "", "eski").length > 0)
        const alan = panelde(panel, "notAlani")
        tryCompare(alan, "text", "eski")
        const n = kimlikler(ekran).notAnahtari
        Sinama.anytypeSaltOkunur([n])
        tryCompare(alan, "readOnly", true)
        mouseClick(alan)
        verify(alan.activeFocus)
        verify(SozlukVekili.notKaydet(sozcuk, n, "Anytype'tan yeni").length > 0)
        tryCompare(ekran.lugat, "notMetni", "Anytype'tan yeni")
        compare(alan.text, "eski")   // odakta yenilenmez
        // Odak bırakılınca: yazılmaz, alan yeni metni gösterir.
        findChild(panel, "lugatKapat").forceActiveFocus(Qt.TabFocusReason)
        tryCompare(alan, "text", "Anytype'tan yeni")
        wait(100)
        compare(ekran.lugat.notMetni, "Anytype'tan yeni")
        // Yeniden odakta, uzaktan bir değişiklik daha; panel kapanırken yazılmaz.
        mouseClick(alan)
        verify(SozlukVekili.notKaydet(sozcuk, n, "üçüncü").length > 0)
        tryCompare(ekran.lugat, "notMetni", "üçüncü")
        mouseClick(findChild(panel, "lugatKapat"))
        tryVerify(() => !panel.visible)
        mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(alan, "text", "üçüncü")
        wait(100)
        compare(ekran.lugat.notMetni, "üçüncü")
    }

    // m4 (a): panel açıkken kaydetmeye dönülünce Kelime sayfasının notları çekilir (bir kez).
    function test_kaydetmeye_donunce_kelime_cekilir() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            const a = paneliAc(ekran, 2)   // kaydederken: sözcük kaydı ve ilk çekme
            const k = kimlikler(ekran).katliAnahtar
            const cekme = () => Sinama.anytypeCagrilari().filter(c => c === "kelimeCek:" + k).length
            tryVerify(() => cekme() === 1, 5000)
            const panel = findChild(ekran, "lugatPaneli")
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
            tryCompare(ekran.lugat, "durum", "sonuc", 5000)
            wait(100)
            compare(cekme(), 1)   // kaydetmeyen kipte çekilmez
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => cekme() === 2, 5000)
            SozlukVekili.maddeAcildi("kubbealti", "baska-madde")
            wait(100)
            compare(cekme(), 2)
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // m5: Anytype kurulmamışken başlık nokta için yer ayırmaz (uzun kelime erken kesilmez); kuruluyken sabit pay.
    function test_nokta_payi_yalniz_anytype_kuruluyken() {
        Sinama.anytypeKur(false)
        const ekran = okumaAc()
        paneliAc(ekran, 2)
        const ust = findChild(findChild(ekran, "lugatPaneli"), "lugatUst")
        verify(ust)
        compare(ust.noktaPayi, 0)
        Sinama.anytypeKur(true)
        tryCompare(ust, "noktaPayi", 34)
    }

    // m6: kaydetmeyen kipte edilgin not alanının açıklamasına klavyeyle de ulaşılır: Tab sırasında, odak halkası, odaklanınca
    // ve Boşluk/Enter'da açıklama bildirimi; ekran okuyucuya ad ve açıklama.
    function test_kaydetmeyen_kipte_aciklamaya_klavyeyle_ulasilir() {
        Sinama.anytypeKur(true)
        Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
        try {
            const ekran = okumaAc()
            paneliAc(ekran, 2)
            const panel = findChild(ekran, "lugatPaneli")
            const katman = panelde(panel, "notAlaniKaydetmiyor")
            verify(katman.visible)
            verify(katman.activeFocusOnTab)
            verify(!findChild(panel, "notAlani").enabled)
            compare(katman.Accessible.name, "Kelime notu")
            compare(katman.Accessible.description, AnytypeVekili.kaydetmiyorMetni())
            Bildirim.acik = false
            katman.forceActiveFocus(Qt.TabFocusReason)
            tryVerify(() => Bildirim.acik)
            compare(Bildirim.metin, AnytypeVekili.kaydetmiyorMetni())
            verify(findChild(panel, "notAlaniKaydetmiyorHalkasi").visible)
            Bildirim.acik = false
            keyClick(Qt.Key_Space)
            tryVerify(() => Bildirim.acik)
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => !katman.visible)
            verify(!katman.activeFocus)
            tryVerify(() => findChild(panel, "notAlani").activeFocus)   // odak yazılabilir alana geçer
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // ---- Görev 9 düzeltme 2 (I1 kökten): kaydedilmemiş kelime notu yerel depoda kalıcı ----

    // Sayfada, a'dan başka sözcüğe (katlı anahtar) giden bir kelime (sahte sunucu yine İHLÂS'a çıkarır; bakış ağa gider).
    function baskaKelime(ekran, a) {
        const sayfa = findChild(ekran, "tekSayfa")
        for (let n = 3; n < 40; ++n) {
            const k = kelime(sayfa, n)
            if (k && ekran.okuyucu.katliAnahtar(k.dokunus.kelime) !== ekran.okuyucu.katliAnahtar(a.dokunus.kelime))
                return k
        }
        return null
    }
    // Kelimeye basılır, aranırken not alanına yazılır (bakış Sinama.bakGecikmesi kadar sürer).
    function aranirkenYaz(ekran, k, tuslar) {
        mouseClick(findChild(ekran, "tekSayfa"), k.x, k.y)
        tryCompare(ekran.lugat, "durum", "araniyor")
        const panel = findChild(ekran, "lugatPaneli")
        tryCompare(panel, "opacity", 1, 2000)
        wait(250)
        const alan = panelde(panel, "notAlani")
        tryVerify(() => alan.visible)
        mouseClick(alan)
        tryVerify(() => alan.activeFocus)
        for (const t of tuslar)
            keyClick(t)
        return alan
    }
    function notMetniOf(sozcuk) {
        const k = SozlukVekili.sozcukKimlikleri(sozcuk)
        return k.notAnahtari ? SozlukVekili.notBilgisi(k.notAnahtari).metin : undefined
    }

    // Sınıf satırı "odaksız + kaydetmeyen kipe düşüş" ve "panel kapalıyken kaydetmeye dönüş": aranırken yazılıp odak bırakılan
    // metin, sonuç kaydetmeyen kipte gelince yerel depoda kalır (sözcüğün yeni not taslağı); panel kapalıyken kaydetmeye dönünce
    // KelimeTaslaklari onu bir kez yazar ve aynı işlemde siler.
    function test_odaksiz_taslak_dususte_saklanir_panelsiz_yazilir() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            const a = paneliAc(ekran, 2)   // sözcük kaydı oluşur
            const sozcuk = (kimlikler(ekran), ekran.lugat.sozcuk)
            const panel = findChild(ekran, "lugatPaneli")
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            const b = baskaKelime(ekran, a)
            verify(b)
            Sinama.bakGecikmesi = 2500
            const alan = aranirkenYaz(ekran, b, [Qt.Key_O, Qt.Key_D, Qt.Key_A])
            findChild(panel, "lugatKapat").forceActiveFocus(Qt.TabFocusReason)   // alan odaksız
            tryVerify(() => !alan.activeFocus)
            compare(ekran.lugat.durum, "araniyor")
            compare(KelimeTaslaklari.aramalar[ekran.lugat.kelime].metin, "oda")
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            tryCompare(ekran.lugat, "durum", "sonuc", 10000)
            tryVerify(() => KelimeTaslaklari.taslaklar[sozcuk] === "oda", 5000)
            compare(Object.keys(KelimeTaslaklari.aramalar).length, 0)
            compare(notMetniOf(sozcuk), undefined)
            tryCompare(alan, "text", "oda")
            tryVerify(() => findChild(panel, "notBekliyorEtiketi").visible)
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            Sinama.bakGecikmesi = 0
            Sinama.anytypeOturum("serbest", "")
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
            tryVerify(() => notMetniOf(sozcuk) === "oda", 5000)
            wait(200)
            compare(SozlukVekili.sozcukKimlikleri(sozcuk).notAnahtari !== undefined, true)
        } finally {
            Sinama.bakGecikmesi = 0
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Sınıf satırı "aranırken panel kapatılır" (kaydederken): bakışın taslağı sonuç gelince yazılır, yerel depoda kalmaz.
    function test_aranirken_panel_kapaninca_taslak_yazilir() {
        Sinama.anytypeKur(true)
        const ekran = okumaAc()
        Sinama.bakGecikmesi = 1200
        const k = kelime(findChild(ekran, "tekSayfa"), 2)
        aranirkenYaz(ekran, k, [Qt.Key_K, Qt.Key_P])
        const kelimeAdi = ekran.lugat.kelime
        compare(KelimeTaslaklari.aramalar[kelimeAdi].metin, "kp")
        const panel = findChild(ekran, "lugatPaneli")
        mouseClick(findChild(panel, "lugatKapat"))
        tryVerify(() => !panel.visible)
        tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 10000)
        Sinama.bakGecikmesi = 0
        mouseClick(findChild(ekran, "tekSayfa"), k.x, k.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 5000)
        tryCompare(ekran.lugat, "notMetni", "kp")
        compare(SozlukVekili.sozcukKimlikleri(ekran.lugat.sozcuk).notAnahtari !== undefined, true)
    }

    // Sınıf satırı "kaydı olmayan kelime + panel yok edildi": ilk bakış aranırken yazılır, sonuç kaydetmeyen kipte gelir (bakış
    // kaydedilmez: sözcüğün kaydı yok, not ona yazılamaz). Metin kelimenin arama notu olarak kalır; Okuma ekranı kapanınca da
    // (panel yok edilir) yitmez. Kaydetmeye dönünce kelimeye panelsiz yeniden bakılır: bakış kaydedilir, not yazılır.
    function test_kaydi_olmayan_kelimenin_notu_panelsiz_bakisla_yazilir() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            Sinama.bakGecikmesi = 2500
            const k = kelime(findChild(ekran, "tekSayfa"), 2)
            const casus = Qt.createQmlObject("import QtTest; SignalSpy { signalName: 'aramaTaslagiBitti' }", sinama)
            casus.target = ekran.lugat
            const alan = aranirkenYaz(ekran, k, [Qt.Key_Y, Qt.Key_O, Qt.Key_K])
            const kelimeAdi = ekran.lugat.kelime
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            tryCompare(ekran.lugat, "durum", "sonuc", 10000)
            compare(ekran.lugat.sozcuk, "")   // kaydı olmayan sözcük: denetleyici sözcük anahtarı vermez
            tryCompare(casus, "count", 1)
            const sozcuk = casus.signalArguments[0][1]   // sonucun sözcük anahtarı
            compare(casus.signalArguments[0][3], false)  // yazılmadı
            casus.destroy()
            verify(sozcuk.length > 0)
            verify(!("katliAnahtar" in SozlukVekili.sozcukKimlikleri(sozcuk)), "kaydetmeyen kipte bakış kaydedildi")
            compare(KelimeTaslaklari.aramalar[kelimeAdi].metin, "yok")
            compare(alan.text, "yok")
            const panel = findChild(ekran, "lugatPaneli")
            tryVerify(() => findChild(panel, "notBekliyorEtiketi").visible)
            compare(findChild(panel, "notBekliyorAciklamasi").text,
                    "Kaydedilmemiş notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır.")
            yigin.clear()   // Okuma ekranı (panel ve denetleyicisi) yok edilir
            wait(100)
            compare(KelimeTaslaklari.aramalar[kelimeAdi].metin, "yok")
            compare(KelimeTaslaklari.kelimeSayisi, 1)
            Sinama.bakGecikmesi = 0
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => notMetniOf(sozcuk) === "yok", 10000)
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
            wait(300)
            compare(notMetniOf(sozcuk), "yok")
            compare(KelimeTaslaklari.kelimeSayisi, 0)   // ikinci kez yazılmaz
        } finally {
            Sinama.bakGecikmesi = 0
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Sınıf satırı "sonuç gelmedi" (ulaşılamadı): aranırken yazılan not düşmez; alan görünür kalır, metin "bekliyor" etiketi ve
    // doğru açıklamayla. Kelimeye yeniden bakılınca (sunucu dönünce) bu bakışın taslağı olur, yazılır.
    function test_ulasilamayan_kelimenin_notu_dusmez() {
        Sinama.anytypeKur(true)
        Sinama.bakHatasi = true
        Sinama.bakGecikmesi = 800
        const ekran = okumaAc()
        const k = kelime(findChild(ekran, "tekSayfa"), 0)
        const alan = aranirkenYaz(ekran, k, [Qt.Key_U, Qt.Key_Z])
        tryCompare(ekran.lugat, "durum", "ulasilamadi", 10000)
        const panel = findChild(ekran, "lugatPaneli")
        verify(alan.visible)
        compare(alan.text, "uz")
        compare(alan.opacity, 1)
        tryVerify(() => findChild(panel, "notBekliyorEtiketi").visible)
        const aciklama = findChild(panel, "notBekliyorAciklamasi")
        verify(aciklama.visible)
        compare(aciklama.text, "Kelimeye bakılamadığı için notun yazılamadı; bu bilgisayarda saklanıyor, kelimeye yeniden bakılınca yazılır.")
        // N2 (Görev 9): sözlük kapalıyken yeniden bakış yazmaz: açıklama sözlüğün açılmasını söyler.
        Ayarlar.sozlukKapali = true
        try {
            tryCompare(aciklama, "text", "Sözlük kapalı olduğu için notun yazılamadı; bu bilgisayarda saklanıyor, sözlüğü açınca yazılır.")
        } finally {
            Ayarlar.sozlukKapali = false
        }
        tryCompare(aciklama, "text", "Kelimeye bakılamadığı için notun yazılamadı; bu bilgisayarda saklanıyor, kelimeye yeniden bakılınca yazılır.")
        compare(KelimeTaslaklari.aramalar[ekran.lugat.kelime].metin, "uz")
        mouseClick(findChild(panel, "lugatKapat"))
        tryVerify(() => !panel.visible)
        compare(KelimeTaslaklari.kelimeSayisi, 1)
        Sinama.bakHatasi = false
        mouseClick(findChild(ekran, "tekSayfa"), k.x, k.y)
        tryCompare(ekran.lugat, "durum", "sonuc", 10000)
        tryCompare(ekran.lugat, "notMetni", "uz")
        tryCompare(KelimeTaslaklari, "kelimeSayisi", 0)
        verify(!findChild(panel, "notBekliyorEtiketi").visible)
    }

    // Görev 9 m2 (dal sonu): aranırken yazılıp silinen not bakışa bağlı kalmaz. Bağ kalsaydı aynı oturumda o kelimeye
    // "ulaşılamadı" hâlinde yazılan not panelsiz yeniden bakışta atlanır, ancak panel yok edilince yazılırdı.
    function test_aranirken_bosaltilan_not_bakisa_bagli_kalmaz() {
        Sinama.anytypeKur(true)
        Sinama.bakHatasi = true
        Sinama.bakGecikmesi = 800
        try {
            const ekran = okumaAc()
            const k = kelime(findChild(ekran, "tekSayfa"), 1)
            const alan = aranirkenYaz(ekran, k, [Qt.Key_A, Qt.Key_Backspace])
            const kelimeAdi = ekran.lugat.kelime
            compare(alan.text, "")
            verify(!(kelimeAdi in KelimeTaslaklari.aramalar))
            verify(!(kelimeAdi in KelimeTaslaklari.bagli), JSON.stringify(KelimeTaslaklari.bagli))
            tryCompare(ekran.lugat, "durum", "ulasilamadi", 10000)
            keyClick(Qt.Key_U)
            keyClick(Qt.Key_Z)
            tryVerify(() => kelimeAdi in KelimeTaslaklari.aramalar && KelimeTaslaklari.aramalar[kelimeAdi].metin === "uz")
            verify(!(kelimeAdi in KelimeTaslaklari.bagli))
            // Sunucu döndü: panel açıkken de panelsiz yeniden bakış notu yazar.
            Sinama.bakHatasi = false
            Sinama.bakGecikmesi = 0
            KelimeTaslaklari.hepsiniYaz(true)
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 10000)
        } finally {
            Sinama.bakHatasi = false
            Sinama.bakGecikmesi = 0
        }
    }

    // Sınıf satırı "ikinci kurtarma": aynı yere ikinci kurtarma (alanın tabanı depodakinden farklı) öncekini ezmez, birleştirir
    // ve söyler; tabanı tutan güncelleme ise yerine geçer. Düzenleme, taslak ve arama notu için aynı kural.
    function test_ikinci_kurtarma_oncekini_ezmez() {
        Sinama.anytypeKur(true)
        Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
        try {
            verify(!KelimeTaslaklari.taslakKoy("s1", "birinci", ""))
            verify(KelimeTaslaklari.taslakKoy("s1", "ikinci", ""))           // eski taban: birleşir
            compare(KelimeTaslaklari.taslaklar["s1"], "birinci\n\nikinci")
            verify(!KelimeTaslaklari.taslakKoy("s1", "birinci\n\nikinci!", "birinci\n\nikinci"))   // tabanı tutan: yerine geçer
            compare(KelimeTaslaklari.taslaklar["s1"], "birinci\n\nikinci!")
            verify(KelimeTaslaklari.taslakKoy("s1", "birinci", "eski"))       // içerilen metin: uzun olan kalır (alan onu alır)
            compare(KelimeTaslaklari.taslaklar["s1"], "birinci\n\nikinci!")
            verify(!KelimeTaslaklari.duzenlemeKoy("n1", "bir", "s2", "kayıtlı", "kayıtlı"))
            verify(KelimeTaslaklari.duzenlemeKoy("n1", "iki", "s2", "kayıtlı", "kayıtlı"))
            compare(KelimeTaslaklari.duzenlemeler["n1"], "bir\n\niki")
            verify(!KelimeTaslaklari.aramaKoy("kelime", "a", { kelime: "kelime" }))
            verify(KelimeTaslaklari.aramaKoy("kelime", "b", { kelime: "kelime" }, ""))
            compare(KelimeTaslaklari.aramalar["kelime"].metin, "a\n\nb")
            compare(KelimeTaslaklari.kelimeSayisi, 3)
            // Tabanı tutmayan boş metin başka yoldan kurtarılmışı silmez.
            KelimeTaslaklari.taslakKoy("s1", "", "başka")
            compare(KelimeTaslaklari.taslaklar["s1"], "birinci\n\nikinci!")
        } finally {
            KelimeTaslaklari.temizle()
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Sınıf satırı "panel bekleyen notla yeniden açılır" + "ikinci kurtarma (arayüzden)": kaydetmeyen kipte bekleyen taslak
    // panel yeniden açılınca alanda görünür; başka yoldan (Kelimeler) aynı sözcüğe kurtarılan metin panelin gösterdiğini ezmez.
    function test_bekleyen_not_panelde_birlesir() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            const a = paneliAc(ekran, 2)
            const sozcuk = (kimlikler(ekran), ekran.lugat.sozcuk)
            const panel = findChild(ekran, "lugatPaneli")
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            panel.notuBeklet("panelden", sozcuk, "")
            const alan = panelde(panel, "notAlani")
            tryCompare(alan, "text", "panelden")
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            // Kelimeler'in eski tabanla kurtarması (taslağı görmeden açılmış alan).
            Bildirim.acik = false
            verify(KelimeTaslaklari.taslakKoy(sozcuk, "kelimelerden", ""))
            compare(KelimeTaslaklari.taslaklar[sozcuk], "panelden\n\nkelimelerden")
            mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
            tryCompare(ekran.lugat, "durum", "sonuc", 5000)
            tryCompare(alan, "text", "panelden\n\nkelimelerden")
            tryVerify(() => findChild(panel, "notBekliyorEtiketi").visible)
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => notMetniOf(sozcuk) === "panelden\n\nkelimelerden", 5000)
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0)
            tryVerify(() => !findChild(panel, "notBekliyorEtiketi").visible)
            tryCompare(alan, "text", "panelden\n\nkelimelerden")
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Sınıf satırı "uzaktan değişiklik": bekleyen düzenleme yazılırken not arada başka yerde değişmişse (kayıtlı metin düzenleme
    // başındakinden farklı) üstüne yazılmaz: bekleyen metin yeni not olur, uzaktan gelen metin yerinde kalır. Değişmemişse
    // düzenleme notun kendisine yazılır.
    function test_bekleyen_duzenleme_uzak_degisikligi_ezmez() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            paneliAc(ekran, 2)
            kimlikler(ekran)
            const sozcuk = ekran.lugat.sozcuk
            const n = SozlukVekili.notKaydet(sozcuk, "", "uzaktan değişti")
            verify(n.length > 0)
            tryCompare(ekran.lugat, "notMetni", "uzaktan değişti")
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            // Düzenleme başındaki kayıtlı metin "ilk"ti; not arada "uzaktan değişti" oldu.
            KelimeTaslaklari.duzenlemeKoy(n, "benim düzenlemem", sozcuk, "ilk", "ilk")
            Sinama.anytypeOturum("serbest", "")
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
            tryVerify(() => SozlukVekili.notBilgisi(n).metin === "uzaktan değişti")
            tryVerify(() => SozlukVekili.sozcukKimlikleri(sozcuk).notAnahtari !== n, 5000)   // en yeni not: yeni not
            compare(notMetniOf(sozcuk), "benim düzenlemem")
            compare(SozlukVekili.notBilgisi(n).metin, "uzaktan değişti")
            // Değişmemiş notun bekleyen düzenlemesi notun kendisine yazılır.
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            KelimeTaslaklari.duzenlemeKoy(n, "aynı notta", sozcuk, "uzaktan değişti", "uzaktan değişti")
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => SozlukVekili.notBilgisi(n).metin === "aynı notta", 5000)
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Sınıf satırı "uygulama yeniden açılır": bekleyen notlar Okur'un yerel deposundan geri gelir (bellek boşaltılıp yeniden
    // okunur), panel onları gösterir; kaydetmeye dönünce yazılır. Yerel deponun boşaltılması (temizle) silme olarak kalıcıdır.
    function test_bekleyen_notlar_yeniden_acilista_geri_gelir() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            const a = paneliAc(ekran, 2)
            const sozcuk = (kimlikler(ekran), ekran.lugat.sozcuk)
            const panel = findChild(ekran, "lugatPaneli")
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            panel.notuBeklet("kalıcı not", sozcuk, "")
            KelimeTaslaklari.aramaKoy("başkakelime", "arama notu", { kelime: "başkakelime", kitap: sozler })
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            wait(200)   // yerel depoya yazım (veri iş parçacığı)
            KelimeTaslaklari.sinamaYenidenAc()
            compare(KelimeTaslaklari.kelimeSayisi, 0)
            tryCompare(KelimeTaslaklari, "yuklendi", true, 5000)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "kalıcı not")
            compare(KelimeTaslaklari.aramalar["başkakelime"].metin, "arama notu")
            compare(KelimeTaslaklari.aramalar["başkakelime"].bilgi.kitap, sozler)
            mouseClick(findChild(ekran, "tekSayfa"), a.x, a.y)
            tryCompare(ekran.lugat, "durum", "sonuc", 5000)
            tryCompare(panelde(panel, "notAlani"), "text", "kalıcı not")
            // Panel yeniden açılırken solarak gelir (görünürlük opaklığa bağlı): etiket görünene dek beklenir.
            tryVerify(() => findChild(panel, "notBekliyorEtiketi").visible, 2000,
                   JSON.stringify({ b: panel.bekleyen, k: panel.kaydetmiyor, n: panel.notBekliyor, s: ekran.lugat.sozcuk,
                                    t: KelimeTaslaklari.taslaklar, d: ekran.lugat.durum }))
            KelimeTaslaklari.aramaSil("başkakelime")
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => notMetniOf(sozcuk) === "kalıcı not", 5000)
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0)
            wait(200)
            KelimeTaslaklari.sinamaYenidenAc()
            tryCompare(KelimeTaslaklari, "yuklendi", true, 5000)
            compare(KelimeTaslaklari.kelimeSayisi, 0)   // yazılan, yerel depodan da silindi
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Küçük bulgu (AAA): kaydetmeyen kipte bekleyen not tam kontrastla (opaklık 1) ve "Bekliyor" etiketiyle (saat simgesi +
    // yazı; renk tek başına anlam taşımaz) gösterilir; edilgin katman ekran okuyucuya "bekliyor" der. Bekleyen yokken alan
    // soluk, etiket yok.
    function test_bekleyen_not_tam_kontrast_ve_etiketli() {
        Sinama.anytypeKur(true)
        Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
        try {
            const ekran = okumaAc()
            paneliAc(ekran, 2)
            const panel = findChild(ekran, "lugatPaneli")
            const alan = panelde(panel, "notAlani")
            const etiket = findChild(panel, "notBekliyorEtiketi")
            verify(alan.opacity < 1)
            verify(!etiket.visible)
            // Kaydetmeyen kipte bakılan kelimenin sözcük kaydı yok: bekleyen metin kelimenin arama notudur.
            KelimeTaslaklari.aramaKoy(ekran.lugat.kelime, "bekleyen metin", ekran.lugat.aramaBilgisi())
            tryVerify(() => etiket.visible)
            compare(alan.opacity, 1)
            compare(alan.text, "bekleyen metin")
            compare(findChild(panel, "notBekliyorEtiketiMetni").text, "Bekliyor")
            compare(etiket.Accessible.name, "Bekliyor: not kaydedilmedi")
            const katman = findChild(panel, "notAlaniKaydetmiyor")
            compare(katman.Accessible.name, "Kelime notu, bekliyor")
            compare(katman.Accessible.description, AnytypeVekili.kaydetmiyorMetni() + " "
                    + "Kaydedilmemiş notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır.")
            compare(alan.Accessible.description, katman.Accessible.description)
        } finally {
            KelimeTaslaklari.temizle()
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // ---- Görev 9 düzeltme 3 ----

    // Y1: sözlükte bulunamayan kelimenin notu yazılamaz. Kelimeye panelsiz bir kez bakılır; "bulunamadı" sonucu yerel depoda
    // işaretlenir. Sonra ne kaydetmeye dönüşte, ne panelin yok edilmesinde (Okuma ekranından her çıkış), ne doğrudan çağrıda, ne
    // de yeniden açılışta kelime değişmeden yeniden bakılır. Not silinmez, yazılamaz sayılır.
    function test_bulunamayan_kelimenin_notu_bir_kez_bakilir() {
        Sinama.anytypeKur(true)
        try {
            Sinama.bulunamayanKelime = "qxzv"
            KelimeTaslaklari.aramaKoy("qxzv", "bulunamayan not", { kelime: "qxzv", kitap: sozler })
            compare(KelimeTaslaklari.yazilamayanSayisi, 0)   // henüz bakılmadı: yeniden bakılacak
            const once = Sinama.istekSayisi("/v1/bak")
            KelimeTaslaklari.hepsiniYaz(true)
            tryVerify(() => Sinama.istekSayisi("/v1/bak") === once + 1, 5000)
            tryVerify(() => KelimeTaslaklari.aramalar["qxzv"] !== undefined
                      && KelimeTaslaklari.aramalar["qxzv"].bulunamadi === true, 5000)
            compare(KelimeTaslaklari.aramalar["qxzv"].metin, "bulunamayan not")
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
            compare(KelimeTaslaklari.kelimeSayisi, 1)
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            Sinama.anytypeOturum("serbest", "")
            KelimeTaslaklari.baglariCoz("lugat-yok")
            KelimeTaslaklari.hepsiniYaz(true)
            wait(500)
            compare(Sinama.istekSayisi("/v1/bak"), once + 1)
            // Yeniden açılış: işaret kalıcı, yine bakılmaz.
            KelimeTaslaklari.sinamaYenidenAc()
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 1, 5000)
            verify(KelimeTaslaklari.aramalar["qxzv"].bulunamadi)
            wait(500)
            compare(Sinama.istekSayisi("/v1/bak"), once + 1)
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // Y1: bulunamayan kelimede yazılan not yerel depoda "bulunamadı" diye işaretlenir, yazılamaz sayılır. Panel onu kaydetmeye
    // dönünce yazılacakmış gibi anlatmaz (kaydetmeyen kipe düşünce de): bulunamadı açıklaması, bildirimde de
    // "kaydetmeye dönünce" yok. Açıklama metnin nerede durduğunu söyler.
    function test_bulunamayan_kelimede_yazilan_not_yazilamaz_sayilir() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            Sinama.bulunamayanKelime = "*"
            Sinama.bakGecikmesi = 800
            const alan = aranirkenYaz(ekran, kelime(findChild(ekran, "tekSayfa"), 2), [Qt.Key_N, Qt.Key_O, Qt.Key_T])
            const kelimeAdi = ekran.lugat.kelime
            tryCompare(ekran.lugat, "durum", "bulunamadi", 10000)
            tryVerify(() => KelimeTaslaklari.aramalar[kelimeAdi] !== undefined
                      && KelimeTaslaklari.aramalar[kelimeAdi].bulunamadi === true, 5000)
            compare(KelimeTaslaklari.aramalar[kelimeAdi].metin, "not")
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
            const panel = findChild(ekran, "lugatPaneli")
            const aciklama = findChild(panel, "notBekliyorAciklamasi")
            tryVerify(() => aciklama.visible)
            compare(aciklama.text, panel.bulunamadiMetni)
            verify(panel.bulunamadiMetni.indexOf("Yazılamayan notlar") >= 0, panel.bulunamadiMetni)
            compare(findChild(panel, "lugatAnytypeNoktasi").durum, "")   // hiç gönderilmeyecek: "kaydedince gönderilecek" denmez
            // Yazmayı sürdürünce işaret kalır.
            verify(alan.activeFocus)
            keyClick(Qt.Key_A)
            tryCompare(alan, "text", "nota")
            tryVerify(() => KelimeTaslaklari.aramalar[kelimeAdi].metin === "nota")
            verify(KelimeTaslaklari.aramalar[kelimeAdi].bulunamadi === true)
            Bildirim.acik = false
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            wait(100)
            compare(aciklama.text, panel.bulunamadiMetni)
            verify(!Bildirim.acik || Bildirim.metin.indexOf("kaydetmeye dönünce") < 0, Bildirim.metin)
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
        } finally {
            Sinama.bakGecikmesi = 0
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // m1: bekleyen not ancak yazımı gerçekten başarılı olunca silinir. Yazım reddedilirse (sözcüğün kaydı başka cihazda silinmiş,
    // GUI'nin özeti bayat: SozlukYazici yetim notu yazmaz) taslak bekleyende ve yerel depoda kalır, yazılamaz sayılır.
    function test_reddedilen_yazimda_taslak_kalir() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            paneliAc(ekran, 2)
            kimlikler(ekran)
            const sozcuk = ekran.lugat.sozcuk
            const panel = findChild(ekran, "lugatPaneli")
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            KelimeTaslaklari.taslakKoy(sozcuk, "reddedilecek not")
            wait(300)
            Sinama.sozcuguSessizSil(sozcuk)
            verify(KelimeTaslaklari.kayitVar(sozcuk))   // GUI'nin özeti bayat: yazılabilir sanılır
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => !KelimeTaslaklari.kayitVar(sozcuk), 5000)   // yazım denendi, özet tazelendi
            wait(300)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "reddedilecek not")
            compare(KelimeTaslaklari.yazilamayanSayisi, 1)
            compare(notMetniOf(sozcuk), undefined)
            KelimeTaslaklari.sinamaYenidenAc()
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 1, 5000)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "reddedilecek not")
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }

    // m3: hesap değişirken kuyruğa girmiş yazımlar. Eski hesabın taslağı yeni hesabın kelimelerine asla yazılmaz (yeni hesapta
    // aynı sözcük olsa da); eski hesabın bekleyenleri yerel depoya da geri yazılmaz (silmeden sonra işlenen bayat yazım düşer).
    function test_hesap_degisiminde_eski_taslak_yeni_hesaba_yazilmaz() {
        Sinama.anytypeKur(true)
        try {
            const ekran = okumaAc()
            paneliAc(ekran, 2)
            kimlikler(ekran)
            const sozcuk = ekran.lugat.sozcuk
            const panel = findChild(ekran, "lugatPaneli")
            mouseClick(findChild(panel, "lugatKapat"))
            tryVerify(() => !panel.visible)
            Sinama.hesapDegistir("hesap-a", "")
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            KelimeTaslaklari.taslakKoy(sozcuk, "eski hesabın notu")
            KelimeTaslaklari.aramaKoy("eskikelime", "eski hesabın arama notu", { kelime: "eskikelime", kitap: sozler },
                                      undefined, true)
            wait(300)
            // Yeni hesaba bağlanılır; GUI bunu duymadan (aynı turda) kaydetmeye dönülür: bekleyenler yazılmaya çalışılır.
            Sinama.hesapDegistir("hesap-b", sozcuk)
            verify(KelimeTaslaklari.kayitVar(sozcuk))
            Sinama.anytypeOturum("serbest", "")
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 0, 5000)
            tryVerify(() => KelimeTaslaklari.kayitVar(sozcuk), 5000)   // yeni hesabın sözcüğü
            wait(500)
            compare(notMetniOf(sozcuk), undefined)
            KelimeTaslaklari.sinamaYenidenAc()
            wait(500)
            compare(KelimeTaslaklari.kelimeSayisi, 0)
            // Sahibi dönünce bekleyenleri kendiliğinden gelir (A3-29), kaydetmeye dönünce kendi kelimesine yazılır.
            Sinama.anytypeOturum("kaydetmiyor", "Ofis Mac")
            Sinama.hesapDegistir("hesap-a", "")
            tryCompare(KelimeTaslaklari, "kelimeSayisi", 2, 5000)
            compare(KelimeTaslaklari.taslaklar[sozcuk], "eski hesabın notu")
            verify("eskikelime" in KelimeTaslaklari.aramalar)
            Sinama.anytypeOturum("serbest", "")
            tryVerify(() => notMetniOf(sozcuk) === "eski hesabın notu", 5000)
            verify(!(sozcuk in KelimeTaslaklari.taslaklar))
        } finally {
            Sinama.anytypeOturum("serbest", "")
        }
    }
}
