import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Okuma ekranındaki Defter paneli (gerçek külliyat ve veri iş parçacığı: qml_veri_main.cpp). Tohum: Sözler'in 1. bölümü
// okunmuş, 2. bölümünde bir not.
TestCase {
    id: sinama
    name: "Defter"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"
    property string not_
    property string secili

    StackView { id: yigin; anchors.fill: parent }
    SignalSpy { id: konumCasusu; signalName: "sayfaDegisti" }

    function init() {
        Varlik.kulliyatGerek(sinama)   // bütün sınamalar Sözler'de
        Ayarlar.punto = 20
        Ayarlar.satir = 1.8
        Ayarlar.kitapYazisi = 0
        Ayarlar.ciftSayfa = false
        Ayarlar.temaKipi = 0
        Ayarlar.okumaTemasi = -1
        Ayarlar.sayfaGenisligi = 1
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        sinama.width = 1440
        verify(Sinama.sifirla())
        Sinama.istekleriKaydet(true)
        Sinama.sayfadaGoster(sozler, [1])
        not_ = Sinama.notAl(sozler, 2, 200, 240, "Masada alınmış not")
        secili = Sinama.bolumMetni(sozler, 2, 200, 240)
    }
    function cleanup() {
        yigin.clear()
        Sinama.istekleriKaydet(false)
        Sinama.oturumSur("serbest", "")
    }

    function okumaAc() {
        Gezgin.kok("Okuma", { kitap: sozler, hedef: { bolum: 1, ham: 0, uzunluk: 0 } })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir, 10000)
        tryVerify(() => !yigin.busy)
        return ekran
    }
    function defterAc(ekran) {
        mouseClick(findChild(ekran, "defterDugmesi"))
        const panel = findChild(ekran, "defterPaneli")
        tryVerify(() => panel.model.hazir && panel.opacity === 1, 20000)
        tryVerify(() => panel.model.notaKay(not_) >= 0)
        return panel
    }
    // `tur`daki ilk satırın öğesi.
    function satir(panel, ad, sira) {
        const l = panel.liste
        let k = 0
        for (let i = 0; i < l.count; ++i) {
            const s = l.itemAtIndex(i)
            const o = s ? findChild(s, ad) : null
            if (o && k++ === (sira || 0))
                return o
        }
        return null
    }
    // Satırlar sonraki karede kurulur: bekler.
    function bekle(panel, ad) {
        let o = null
        tryVerify(() => (o = satir(panel, ad)) !== null)
        return o
    }
    function parca(panel, anahtar) {
        const s = panel.liste.itemAtIndex(panel.model.notaKay(anahtar))
        return s ? findChild(s, "notAlaniKabi") : null
    }
    // Öğenin ortası, kökten aşağı en üstteki çocuklar izlenince ona (ya da içine) varıyor mu (basış ona gider mi).
    function enUstteMi(kok, oge) {
        let it = kok, q = oge.mapToItem(kok, oge.width / 2, oge.height / 2)
        while (it) {
            if (it === oge)
                return true
            const c = it.childAt(q.x, q.y)
            if (!c)
                return false
            q = c.mapFromItem(it, q.x, q.y)
            it = c
        }
        return false
    }
    // Parçanın işaretine basar, balonu döndürür.
    function bilgiAc(panel, anahtar) {
        tryVerify(() => parca(panel, anahtar) !== null)   // satır yükte geç kurulabilir
        const isaret = findChild(parca(panel, anahtar), "notIsareti")
        tryVerify(() => isaret.visible)
        waitForRendering(panel)
        mouseClick(isaret)
        const balon = findChild(panel, "notBilgisi")
        tryVerify(() => balon.opened)
        return balon
    }
    function alanBul(panel) { return bekle(panel, "defterNotAlani") }
    // Yazının ilk satırının ortasına basar: odaksız tek satırlık not yazısı kadar alçaktır, alanın ortası satır sonundaki
    // işarete düşebilir (G2).
    function alanaTikla(alan) {
        if (alan.parent.sakin) {   // boş devam parçası odaksızken ince: çerçevenin alt payına basılır
            mouseClick(findChild(alan.parent, "devamYeri"))
            return
        }
        const r = alan.positionToRectangle(0)
        mouseClick(alan, alan.leftPadding + Math.min(40, alan.width / 4), r.y + r.height / 2)
    }
    // `bas`taki kaçışın (ters bölü + işaret) görünen işaretinin sol yarısına basar.
    function isaretinSolunaBas(alan, bas) {
        const a = alan.positionToRectangle(bas), b = alan.positionToRectangle(bas + 2)
        mouseClick(alan, a.x + (b.x - a.x) * 0.25, a.y + a.height / 2)
    }
    function yaz(metin) {
        for (const h of metin)
            keyClick(h)
    }

    // Düğme paneli Lügat'in yerine, aynı genişlikte açar; Defter'in kitabı Anytype'tan istenir; yeniden basınca kapanır.
    function test_dugme_paneli_acar() {
        const ekran = okumaAc()
        const panel = findChild(ekran, "defterPaneli")
        verify(!panel.visible)
        compare(findChild(ekran, "defterDugmesi").Accessible.name, "Defter")
        defterAc(ekran)
        compare(panel.x, ekran.lugatX)
        compare(panel.width, ekran.lugatGenislik)
        compare(panel.y, findChild(ekran, "kagit").y)
        compare(findChild(panel, "defterBasligi").text, ekran.okuyucu.kitapBasligi)
        verify(Sinama.istekler().indexOf("defterAcildi") >= 0 || Sinama.istekler().indexOf("kitap_cek") >= 0)
        verify(ekran.activeFocus)   // açmak okumanın odağını almaz
        // Kâğıt panelin solunda kalır.
        const kagit = findChild(ekran, "kagit")
        tryVerify(() => kagit.x + kagit.width <= ekran.lugatX - 24 + 0.5)
        mouseClick(findChild(ekran, "defterDugmesi"))
        tryVerify(() => !panel.visible)
        defterAc(ekran)
        mouseClick(findChild(panel, "defterKapat"))
        tryVerify(() => !panel.visible)
    }

    function test_bolumler_kapali_baslar_acilinca_metin() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const bolum = bekle(panel, "defterBolumu")
        verify(bolum && !bolum.acik)
        verify(!satir(panel, "defterMetni"))
        verify(satir(panel, "defterNotAlani"))   // notlar açılışta görünür
        verify(satir(panel, "okunmadiSatiri"))
        mouseClick(bolum, 40, bolum.height / 2)
        tryVerify(() => satir(panel, "defterMetni") !== null)
        const metin = satir(panel, "defterMetinYazisi")
        const bas = Sinama.bolumMetni(sozler, 1, 0, 400).replace(/\s+/g, "")
        compare(metin.getText(0, metin.length).replace(/\s+/g, "").slice(0, 60), bas.slice(0, 60))
        verify(metin.height > 60)
        verify(satir(panel, "defterBolumu").acik)
        // Klavyeyle kapanır.
        bolum.forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Space)
        tryVerify(() => satir(panel, "defterMetni") === null)
    }

    function test_kitapta_goster() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        compare(ekran.okuyucu.bolum, 1)
        const balon = bilgiAc(panel, not_)
        const goster = findChild(balon.contentItem, "notBilgisiGoster")
        compare(goster.text, "Kitapta göster ↗")
        compare(findChild(balon.contentItem, "notBilgisiSozu").text, secili.replace(/\s+/g, " ").trim())
        mouseClick(goster)
        tryCompare(ekran.okuyucu, "bolum", 2)
        verify(panel.visible)
        tryVerify(() => !balon.visible)
    }

    // ---- Sayfanın notları tek not gibi akar (P27, P29) ----

    function test_isaret() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null)
        const kap = parca(panel, not_)
        const isaret = findChild(kap, "notIsareti")
        tryVerify(() => isaret.visible)
        verify(!satir(panel, "notTarihi") && !satir(panel, "oncekiSurum") && !satir(panel, "oncekiSurumBasligi"))
        verify(/^.+ · \d\d \S+ \d{4} \d\d:\d\d$/.test(isaret.bilgi), isaret.bilgi)
        compare(isaret.Accessible.name, "Not bilgisi, " + isaret.bilgi)
        // Yazının sonunda durur; satırı yükseltmez.
        const son = kap.alan.positionToRectangle(kap.alan.length)
        tryVerify(() => isaret.x >= son.x && isaret.x <= son.x + 4 && isaret.y < son.y)
        verify(isaret.x + isaret.width <= kap.width)
        const boy = kap.height
        // Uzun satırda da yazının üstüne binmez, alanın içinde kalır.
        alanaTikla(kap.alan)
        keyClick(Qt.Key_End)
        for (let i = 0; i < 60; ++i) {
            keyClick("a")
            wait(0)
            const r = kap.alan.positionToRectangle(kap.alan.length)
            verify(isaret.x >= r.x - 0.5 && isaret.x + isaret.width <= kap.width, i + ": " + isaret.x + " " + r.x)
        }
        kap.alan.undo()
        keyClick(Qt.Key_Escape)
        compare(kap.height, boy)
        // Üç temada seçilir.
        for (const t of [0, 1, 2]) {
            Ayarlar.okumaTemasi = t
            verify(karsitlik(Tema.okuyucuRisale.soluk, Tema.okuyucuRisale.yuzey) >= 4.5)
        }
        Ayarlar.okumaTemasi = -1
        // İpucu.
        const ipucu = findChild(isaret, "notIsaretiIpucu")
        mouseMove(isaret, isaret.width / 2, isaret.height / 2)
        tryVerify(() => ipucu.visible, 3000)
        compare(ipucu.text, isaret.bilgi)
        mouseMove(ekran, 10, ekran.height - 10)
        tryVerify(() => !ipucu.visible)
    }

    // 8c düzeltme turu 2 (G1): ipucu, sorulan notun yazısını örtmez: grubun çerçevesinin dışında (altta, yer yoksa üstte),
    // sağ kenarı işaretle hizalı, panelin içinde açılır; renkleri okuma paletinden (balonla aynı aile).
    function test_ipucu_notu_ortmez_data() {
        return [{ tag: "geniş", genislik: 1440 }, { tag: "dar", genislik: 1000 }]
    }
    function test_ipucu_notu_ortmez(veri) {
        sinama.width = veri.genislik
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "Telefonda yazılan uzunca bir not; ders halkasında birlikte okunacak.", "Telefon")
        wait(5)
        const m = Sinama.notAl(sozler, 2, 215, 225, "Masada sonra yazılan ikinci parça, o da birkaç kelime.")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null && parca(panel, m) !== null && parca(panel, not_) !== null)
        const parcalar = [parca(panel, not_), parca(panel, n), parca(panel, m)]
        waitForRendering(panel)
        // Grubun ilk ve son parçası arasında kalan (ortadaki) ile sonuncunun işaretleri.
        parcalar.sort((a, b) => a.mapToItem(panel, 0, 0).y - b.mapToItem(panel, 0, 0).y)
        const yazilar = parcalar.map((p) => p.gorunenAlan.mapToItem(panel, 0, 0, p.gorunenAlan.width, p.gorunenAlan.height))
        const kesisir = (a, b) => a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height
        for (const p of [parcalar[1], parcalar[2]]) {
            const isaret = findChild(p, "notIsareti")
            tryVerify(() => isaret.visible)
            const ipucu = findChild(isaret, "notIsaretiIpucu")
            mouseMove(isaret, isaret.width / 2, isaret.height / 2)
            tryVerify(() => ipucu.opened, 3000)
            const r = ipucu.background.mapToItem(panel, 0, 0, ipucu.background.width, ipucu.background.height)
            for (const y of yazilar)
                verify(!kesisir(r, y), "ipucu yazıyı örtüyor: " + JSON.stringify(r) + " / " + JSON.stringify(y))
            verify(r.x >= 0 && r.x + r.width <= panel.width, "panelin dışında: " + JSON.stringify(r))
            const i = isaret.mapToItem(panel, 0, 0)
            // Sağ kenarı işaretle hizalı; sola sığmıyorsa panelin sol iç kenarına dayanır.
            if (i.x + isaret.width - r.width >= panel.ic)
                fuzzyCompare(r.x + r.width, i.x + isaret.width, 2)
            else
                fuzzyCompare(r.x, panel.ic, 2)
            compare(String(ipucu.background.color), String(panel.palet.yuzey))
            compare(String(ipucu.contentItem.color), String(panel.palet.murekkep))
            mouseMove(ekran, 10, ekran.height - 10)
            tryVerify(() => !ipucu.visible)
        }
    }

    // 8c düzeltme turu 2 (G2): iki satırlık yazma payı yalnız odaktaki, yazılabilir notta. Odaksız tek satırlık notun ve
    // salt okunur notun altında boş satır kalmaz.
    function test_tek_satirlik_notun_alti_bos_kalmaz() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null)
        const kap = parca(panel, not_)
        const cerceve = findChild(kap.parent, "defterNotCercevesi")
        waitForRendering(panel)
        const tekSatir = kap.alan.contentHeight + kap.ustPay + kap.altPay
        verify(kap.alan.lineCount === 1)
        verify(cerceve.height <= tekSatir + 1, "odaksız: " + cerceve.height + " > " + tekSatir)
        // Mi-d (8c düzeltme turu 3): kısa nota basınca kart büyümez, altındaki liste itilmez; Esc'te de yerinde kalır.
        const odaksiz = cerceve.height
        const altindaki = panel.liste.itemAtIndex(panel.model.notaKay(not_) + 1)
        const altY = altindaki ? altindaki.y : -1
        alanaTikla(kap.alan)
        tryVerify(() => kap.alan.activeFocus)
        wait(100)
        compare(cerceve.height, odaksiz)
        if (altindaki)
            compare(altindaki.y, altY)
        keyClick(Qt.Key_Escape)
        wait(100)
        compare(cerceve.height, odaksiz)
        yigin.clear()
        // Salt okunur not: açıklamanın altında boşluk yalnız alt pay kadar.
        Sinama.defterNotuYaz(not_, "Anytype'ta yazılmış", true)
        const ekran2 = okumaAc()
        const panel2 = defterAc(ekran2)
        tryVerify(() => parca(panel2, not_) !== null && parca(panel2, not_).saltOkunur)
        const ro = parca(panel2, not_)
        waitForRendering(panel2)
        const aciklama = findChild(ro, "saltOkunurAciklamasi")
        verify(aciklama.visible)
        const okunurAlan = findChild(ro, "defterNotOkunur")
        verify(okunurAlan.height <= okunurAlan.contentHeight + ro.ustPay + ro.altPay + 1,
               "salt okunur: " + okunurAlan.height + " > " + (okunurAlan.contentHeight + ro.ustPay + ro.altPay))
        // Açıklamanın altında parçanın sonuna en çok bir pay (boş devam parçası ayrı satırdır: yazılacak yer).
        const aciklamaAlti = aciklama.mapToItem(ro, 0, aciklama.height).y
        verify(ro.height - aciklamaAlti <= ro.pay + 1, "açıklamanın altı " + (ro.height - aciklamaAlti))
    }

    // 8c düzeltme turu 3 (G2', P35): salt okunur ya da başka cihazın parçasıyla biten kartta boş devam parçası odaksızken
    // yer kaplamaz: çerçevenin altı son yazının (ya da açıklamanın) altından bir pay aşağıdadır. Kartın üstüne gelince alt
    // kenarda soluk "Devamını yaz…" görünür; odak çerçevenin altına basınca, Enter ya da sağ/aşağı okla gelir, Esc'te kart
    // yine küçülür.
    function test_salt_okunur_notun_kartinda_bos_satir_yok_data() {
        return [{ tag: "salt okunur", salt: true }, { tag: "başka cihaz", salt: false }]
    }
    function test_salt_okunur_notun_kartinda_bos_satir_yok(veri) {
        let anahtar = not_
        if (veri.salt)
            Sinama.defterNotuYaz(not_, "Anytype'ta yazılmış", true)
        else
            anahtar = Sinama.telefonNotu(sozler, 2, 210, 230, "Telefonda yazılan", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, anahtar) !== null && parca(panel, anahtar).saltOkunur === veri.salt)
        const son = parca(panel, anahtar)
        let devam = null
        tryVerify(() => (devam = findChild(panel.liste.itemAtIndex(panel.model.notaKay(anahtar) + 1), "notAlaniKabi")) !== null
                  && devam.devam)
        waitForRendering(panel)
        const cerceve = findChild(devam.parent, "defterNotCercevesi")
        const kartAlti = () => devam.mapToItem(panel, 0, devam.height).y
        // Kartın alt köşeleri son parçada: çerçevesi parçanın altında biter (kırpılıp açık kalmaz).
        const sonCerceve = findChild(son.parent, "defterNotCercevesi")
        fuzzyCompare(sonCerceve.mapToItem(panel, 0, sonCerceve.height).y, kartAlti(), 0.5)
        const yaziAlti = () => {
            if (veri.salt) {
                const a = findChild(son, "saltOkunurAciklamasi")
                verify(a.visible)
                return a.mapToItem(panel, 0, a.height).y
            }
            const g = son.gorunenAlan
            return g.mapToItem(panel, 0, g.topPadding + g.contentHeight).y
        }
        const bosluk = kartAlti() - yaziAlti()
        verify(bosluk <= son.pay + 1, "kartın altında " + bosluk + " px (en çok " + (son.pay + 1) + ")")
        verify(bosluk >= son.pay - 3, "kartın altı sıkışık: " + bosluk + " px")
        // İpucu üstüne gelinmeden görünmez; gelince alt kenarda soluk.
        const ipucu = findChild(devam, "devamIpucu")
        mouseMove(panel, 2, 2)   // fare önceki sınamadan kalmış olabilir
        tryVerify(() => !ipucu.visible)
        mouseMove(son.gorunenAlan, 30, 8)
        tryVerify(() => ipucu.visible)
        compare(ipucu.text, "Devamını yaz…")
        verify(Qt.colorEqual(ipucu.color, panel.palet.soluk))
        mouseMove(panel, 2, 2)
        tryVerify(() => !ipucu.visible)
        // Çerçevenin altına basınca devama odak; yazacak satır açılır.
        const kucuk = kartAlti()
        mouseClick(panel, cerceve.mapToItem(panel, 60, 0).x, kucuk - 3)
        tryVerify(() => devam.alan.activeFocus)
        tryVerify(() => kartAlti() > kucuk + 10)
        compare(devam.alan.placeholderText, "Devamını yaz…")
        keyClick(Qt.Key_Escape)
        tryVerify(() => !devam.alan.activeFocus)
        tryVerify(() => Math.abs(kartAlti() - kucuk) < 0.5)
        // Klavyeyle: son parçanın sonunda Enter, sağ ok, aşağı ok.
        for (const tus of [Qt.Key_Return, Qt.Key_Right, Qt.Key_Down]) {
            const g = son.gorunenAlan
            mouseClick(g, g.leftPadding + 2, g.topPadding + 8)   // satır sonunda işaret durur
            tryVerify(() => g.activeFocus)
            g.cursorPosition = g.length
            keyClick(tus)
            tryVerify(() => devam.alan.activeFocus, 2000, "tuş " + tus)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !devam.alan.activeFocus)
        }
        compare(Sinama.argumanlar("not_yaz").length, 0)
    }

    // 8c düzeltme turu 4 (Mi-2): fare üstündeyken kaldırılan parça kartın "üstünde" sayacını azaltır; fare çıkınca boş devamın
    // ipucu kapanır (takılı kalmaz).
    function test_devam_ipucu_silinen_parcada_takilmaz() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "Telefonda yazılan", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        let devam = null
        tryVerify(() => parca(panel, not_) !== null
                  && (devam = findChild(panel.liste.itemAtIndex(panel.model.notaKay(n) + 1), "notAlaniKabi")) !== null
                  && devam.devam)
        waitForRendering(panel)
        const ipucu = findChild(devam, "devamIpucu")
        mouseMove(parca(panel, not_).alan, 30, 8)
        tryVerify(() => ipucu.visible)
        panel.model.notSil(not_)
        tryVerify(() => parca(panel, not_) === null)
        mouseMove(panel, 2, 2)
        tryVerify(() => !ipucu.visible)
    }

    // 8c düzeltme turu 2 (G3): kaydırılmış listede başlık çizgisinin hemen altındaki şerit (listenin üst payı) tam saydamdır;
    // solma ondan sonra başlar, yarım satır çizginin altında kesik durmaz. (Yazılım çizicisinde MultiEffect çizilmez: maskenin
    // kendisi denetlenir.)
    function test_liste_cizginin_altinda_yarim_satir_birakmaz() {
        for (let i = 0; i < 8; ++i)
            Sinama.notAl(sozler, 2, 300 + 40 * i, 320 + 40 * i, "Uzun listede " + i + ". not\nikinci satır\nüçüncü satır\ndördüncü satır")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const liste = panel.liste
        const maske = findChild(panel, "defterSolmasi")
        verify(maske !== null)
        compare(maske.bosluk, liste.topMargin)
        tryVerify(() => maske.etkin)
        tryVerify(() => { liste.kaydir(57); return maske.ustSolar })
        const yol = findChild(maske, "kenarSolmasiYolu")
        const duraklar = yol.gradient.stops
        const sinir = liste.topMargin / maske.height
        let saydamSon = -1
        for (let i = 0; i < duraklar.length; ++i) {
            if (duraklar[i].position <= sinir + 1e-6)
                verify(duraklar[i].color.a === 0, "durak " + i + " (" + duraklar[i].position + ") saydam değil")
            if (duraklar[i].color.a === 0 && duraklar[i].position <= sinir + 1e-6)
                saydamSon = Math.max(saydamSon, duraklar[i].position)
        }
        fuzzyCompare(saydamSon, sinir, 1e-6)
        // Okuma ekranı gibi öbür kullanımlar etkilenmez: varsayılan 0.
        const lugatMaske = Qt.createQmlObject('import KelamOkur; import QtQuick; Item { Flickable { id: f } KenarSolmasi { hedef: f } }', sinama)
        compare(findChild(lugatMaske, "kenarSolmasi").bosluk, 0)
        lugatMaske.destroy()
    }

    // Klavye: yazıdan Sekme işarete, Boşluk ya da Enter balonu açar, Esc kapatıp işarete döner (Defter kapanmaz).
    function test_isaret_klavye_ve_dokunma() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null)
        const kap = parca(panel, not_)
        const isaret = findChild(kap, "notIsareti")
        const balon = findChild(panel, "notBilgisi")
        alanaTikla(kap.alan)
        keyClick(Qt.Key_Tab)
        verify(isaret.activeFocus && isaret.visualFocus)
        for (const t of [Qt.Key_Space, Qt.Key_Return]) {
            keyClick(t)
            tryVerify(() => balon.opened)
            const [cihaz, zaman] = isaret.bilgi.split(" · ")
            compare(findChild(balon.contentItem, "notBilgisiCihaz").text, cihaz)
            compare(findChild(balon.contentItem, "notBilgisiZaman").text, zaman)
            const goster = findChild(balon.contentItem, "notBilgisiGoster")
            verify(goster.visualFocus)
            for (const m of [Qt.NoModifier, Qt.ShiftModifier]) {   // odak balondan çıkmaz (tek düğmesi var)
                keyClick(Qt.Key_Tab, m)
                verify(goster.activeFocus)
            }
            keyClick(Qt.Key_Escape)
            tryVerify(() => !balon.visible)
            verify(isaret.activeFocus && isaret.visualFocus && panel.visible)
        }
        // Parmakla: işaret küçüktür, dokunma payı kenarından taşar.
        const d = touchEvent(isaret)
        d.press(1, isaret, isaret.width + 5, isaret.height / 2).commit()
        d.release(1, isaret, isaret.width + 5, isaret.height / 2).commit()
        tryVerify(() => balon.opened)
        mouseClick(kap.alan, 6, 6)   // balon yazının alt satırını örter
        tryVerify(() => !balon.visible)
    }

    // Telefonun notunun sonuna yazılan yeni parçaya gider: telefonun yazısı değişmez, görünüş tek not.
    function test_baska_cihazin_notu_surdurulur() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "Telefonda yazılan", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null)
        const s = panel.model.notaKay(n)
        compare(s, panel.model.notaKay(not_) + 1)
        const ust = parca(panel, not_), kap = parca(panel, n)
        verify(findChild(kap, "notIsareti").bilgi.startsWith("Telefon · "))
        let devam = null
        tryVerify(() => (devam = findChild(panel.liste.itemAtIndex(s + 1), "notAlaniKabi")) !== null)
        verify(devam.devam && devam.alan.text.length === 0)
        compare(devam.alan.placeholderText, "")   // boş yer göze batmaz
        verify(!findChild(devam, "notIsareti").visible)
        // Tek çerçeve: parçalar bitişik, arada boşluk yok.
        for (const [a, b] of [[ust, kap], [kap, devam]])
            fuzzyCompare(a.mapToItem(panel, 0, a.height).y, b.mapToItem(panel, 0, 0).y, 0.01)
        // Telefonun yazısının sonuna yazınca.
        alanaTikla(kap.alan)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        yaz(" ve")
        verify(devam.alan.activeFocus)
        yaz(" masada")
        compare(kap.alan.text, "Telefonda yazılan")
        compare(devam.alan.text, "ve masada")
        tryVerify(() => findChild(devam, "notIsareti").visible, 5000)
        compare(Sinama.notMetni(n), "Telefonda yazılan")
        verify(devam.alan.activeFocus)   // kayıttan sonra satır ve odak yerinde
        compare(devam.alan.cursorPosition, 9)
        verify(!devam.devam)
        yaz(".")
        tryVerify(() => Sinama.argumanlar("not_yaz").some((a) => a.endsWith("|ve masada.")), 5000)
        // Oklarla parçalar arasında tek yazı gibi gezilir.
        keyClick(Qt.Key_Up)
        verify(kap.alan.activeFocus)
        compare(kap.alan.cursorPosition, kap.alan.length)
        keyClick(Qt.Key_Down)
        verify(devam.alan.activeFocus)
        compare(devam.alan.cursorPosition, 0)
        keyClick(Qt.Key_Left)
        verify(kap.alan.activeFocus)
        // Grubun bütün çerçevesi odakta vurgulanır.
        for (const k of [ust, kap, devam])
            verify(Qt.colorEqual(findChild(k.parent, "defterNotCercevesi").border.color, panel.palet.vurgu))
        // Telefonun yazısının içi düzenlenirse onun kaydı değişir.
        kap.alan.cursorPosition = 0
        yaz("x")
        tryVerify(() => Sinama.notMetni(n) === "xTelefonda yazılan", 5000)
    }

    // 8c düzeltme turu 1 (I2): telefonun düz notunda önek ya da `*` gibi duran yazı düzenleme metninde kaçışlıdır ("\- süt");
    // ters bölü görünmez, oklar onunla ardındaki işaretin arasında durmaz, geri silme ikisini birlikte siler. Metin değişmez.
    // 8c düzeltme turu 2 (Mi-3): fareyle ters bölü ile işaretin arasına düşen imleç kaçışın önüne alınır (yazı kaçışı
    // bozmaz); seçilip kopyalanan yazıda ters bölü yoktur.
    function test_kacisin_ortasina_yazilmaz_kopyada_ters_bolu_yok() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "- süt\n2*3*4", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null)
        const alan = parca(panel, n).alan
        compare(alan.text, "\\- süt\n2\\*3\\*4")
        waitForRendering(panel)
        // Fare "-"nin sol yarısına basar: imleç ters bölünün önüne.
        isaretinSolunaBas(alan, 0)
        verify(alan.activeFocus)
        tryCompare(alan, "cursorPosition", 0)
        yaz("x")
        compare(alan.text, "x\\- süt\n2\\*3\\*4")
        tryVerify(() => Sinama.notMetni(n) === "x- süt\n2*3*4", 5000)
        // Satırın ortasındaki kaçış: "2" ile "*" arası.
        const ikinci = alan.text.indexOf("2\\*")
        isaretinSolunaBas(alan, ikinci + 1)
        tryCompare(alan, "cursorPosition", ikinci + 1)
        // Kopya: kaçış atılır.
        alan.select(alan.text.indexOf("\\-"), alan.length)
        keyClick(Qt.Key_C, Qt.ControlModifier)
        compare(Sinama.pano(), "- süt\n2*3*4")
    }

    // 8c düzeltme turu 4 (I-K): kaçışın önüne gerçek tuşlarla yazılan harfler sırasıyla girer (imleç sinyali yazı
    // güncellenmeden gelse de kaçış kuralı yazıyı geri çekmez): satır başında Ctrl+Home, "-"nin üstüne basınca, ikinci satırda
    // "2" ile "\\*" arası.
    function test_kacisin_onune_yazilan_sira_bozulmaz() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "- süt\n2*3*4", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null)
        const alan = parca(panel, n).alan
        compare(alan.text, "\\- süt\n2\\*3\\*4")
        waitForRendering(panel)
        mouseClick(alan, alan.leftPadding + 30, alan.topPadding + 8)
        tryVerify(() => alan.activeFocus)
        keyClick(Qt.Key_Home, Qt.ControlModifier)
        compare(alan.cursorPosition, 0)
        yaz("ab")
        compare(alan.text, "ab\\- süt\n2\\*3\\*4")
        compare(alan.cursorPosition, 2)
        // "-"nin üstüne basınca imleç kaçışın önüne alınır; yazı oradan sırayla girer.
        isaretinSolunaBas(alan, 2)
        tryCompare(alan, "cursorPosition", 2)
        yaz("cd")
        compare(alan.text, "abcd\\- süt\n2\\*3\\*4")
        compare(alan.cursorPosition, 4)
        // İkinci satır: "2" ile "\\*" arası.
        alan.cursorPosition = alan.text.indexOf("2") + 1
        yaz("xy")
        compare(alan.text, "abcd\\- süt\n2xy\\*3\\*4")
        compare(alan.cursorPosition, alan.text.indexOf("y") + 1)
        tryVerify(() => Sinama.notMetni(n) === "abcd- süt\n2xy*3*4", 5000)
    }

    // 8c düzeltme turu 3 (Mi-c): elle noktalamanın önüne yazılan `\\` imleci geri atmaz (sonraki harf ardına gelir);
    // X11 birincil seçimine ters bölüsüz metin gider; sağ tık panoya bir şey koymaz.
    function test_kacis_kenarlari() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "a-b", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null)
        const kap = parca(panel, n)
        const alan = kap.alan
        compare(alan.text, "a-b")
        waitForRendering(panel)
        mouseClick(alan, alan.leftPadding + 2, alan.topPadding + 8)   // kısa yazı: ortası satır sonundaki işarete düşer
        tryVerify(() => alan.activeFocus)
        alan.cursorPosition = 1
        yaz("\\")
        compare(alan.text, "a\\-b")
        compare(alan.cursorPosition, 2)
        yaz("x")
        compare(alan.text, "a\\x-b")
        // Mi-y (8d): dikey ve sözcük gezinmesinden sonra da imleç görünmez ters bölünün hemen ardında kalmaz.
        alan.text = "iiiiiiiiiiii\na\\#b"
        const ters = alan.text.lastIndexOf("\\")
        const orta = alan.positionToRectangle(ters + 1).x, sonra = alan.positionToRectangle(ters + 2).x
        let ust = -1
        for (let p = 0; p <= 12 && ust < 0; ++p) {
            const x = alan.positionToRectangle(p).x
            if (x > orta + 0.5 && x < (orta + sonra) / 2 - 0.5)
                ust = p
        }
        verify(ust >= 0, "üst satırda işaretin sol yarısına düşen yer yok")
        alan.cursorPosition = ust
        keyClick(Qt.Key_Down)
        tryVerify(() => alan.cursorPosition !== ters + 1, 1000, "Down: " + alan.cursorPosition)
        alan.cursorPosition = ust
        keyClick(Qt.Key_PageDown)
        tryVerify(() => alan.cursorPosition !== ters + 1, 1000, "PageDown: " + alan.cursorPosition)
        alan.text = "ab \\#cd ef"
        const ters2 = alan.text.indexOf("\\")
        alan.cursorPosition = 0
        for (let i = 0; i < 6; ++i) {
            keyClick(Qt.Key_Right, Qt.ControlModifier)
            tryVerify(() => alan.cursorPosition !== ters2 + 1, 1000, "Ctrl+Right " + i)
        }
        alan.cursorPosition = alan.length
        for (let i = 0; i < 6; ++i) {
            keyClick(Qt.Key_Left, Qt.ControlModifier)
            tryVerify(() => alan.cursorPosition !== ters2 + 1, 1000, "Ctrl+Left " + i)
        }
        // macOS'ta sözcük adımı Option (Alt) + ok: o da denetime girer. Burada Alt+ok imleci oynatmaz; imleç kaçışın
        // ortasına konup basılır, denetim onu önüne alır.
        for (const k of [Qt.Key_Right, Qt.Key_Left]) {
            alan.cursorPosition = ters2 + 1
            keyClick(k, Qt.AltModifier)
            tryVerify(() => alan.cursorPosition !== ters2 + 1, 1000, "Alt+ok " + k)
        }
        alan.text = "a\\#b\niiiiiiiiiiii"
        alan.cursorPosition = 5 + (ust)   // aynı x, alt satırda
        keyClick(Qt.Key_Up)
        tryVerify(() => alan.cursorPosition !== 2, 1000, "Up: " + alan.cursorPosition)
        alan.text = "a\\-b"
        // Birincil seçim: seçimin ters bölüsüz hâli.
        alan.text = "\\- süt"
        alan.select(0, alan.length)
        compare(kap.birincilMetin(), "- süt")
        if (Sinama.birincilVar())
            tryVerify(() => Sinama.birincil() === "- süt")
        alan.select(0, 2)
        compare(kap.birincilMetin(), "-")
        alan.select(2, alan.length)
        compare(kap.birincilMetin(), "")   // kaçışsız seçimde Qt'nin kendi davranışı
        // Mi-1 (tur 4): Ctrl+C ile birincil seçim aynı düz metni verir (madde ve onay kutusu satırları dahil).
        alan.text = "- ekmek\n[ ] bal\n[x] un\n\\- süt"   // eskisiyle başlamaz: devama gitmez
        alan.select(0, alan.length)
        keyClick(Qt.Key_C, Qt.ControlModifier)
        compare(kap.birincilMetin(), Sinama.pano())
        // Sağ tık: menü yok, pano değişmez.
        alan.select(0, alan.length)
        keyClick(Qt.Key_C, Qt.ControlModifier)
        const once = Sinama.pano()
        mouseClick(alan, alan.leftPadding + 10, alan.topPadding + 8, Qt.RightButton)
        compare(Sinama.pano(), once)
        verify(!once.includes("\\"))
    }

    function test_telefon_notunda_ters_bolu_gorunmez() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "- süt\n1. bir\n2*3*4", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null)
        const alan = parca(panel, n).alan
        compare(alan.text, "\\- süt\n1\\. bir\n2\\*3\\*4")
        waitForRendering(panel)
        for (let i = 0; i < alan.length; ++i) {
            if (alan.text[i] !== "\\")
                continue
            const genislik = alan.positionToRectangle(i + 1).x - alan.positionToRectangle(i).x
            verify(genislik < 1, "ters bölü " + i + ": " + genislik + " px")
        }
        // Yazı ve işaretler görünür kalır.
        verify(alan.positionToRectangle(2).x - alan.positionToRectangle(1).x > 2)
        alanaTikla(alan)
        alan.cursorPosition = 0
        keyClick(Qt.Key_Right)
        compare(alan.cursorPosition, 2)
        keyClick(Qt.Key_Left)
        compare(alan.cursorPosition, 0)
        alan.cursorPosition = alan.text.indexOf("1") + 1
        keyClick(Qt.Key_Right)
        compare(alan.text.slice(alan.cursorPosition - 2, alan.cursorPosition), "\\.")
        keyClick(Qt.Key_Left)
        compare(alan.text[alan.cursorPosition - 1], "1")
        // İçi düzenlenince telefonun öbür satırları olduğu gibi kalır.
        alan.cursorPosition = alan.text.indexOf("\n")
        yaz(" taze")
        tryVerify(() => Sinama.notMetni(n) === "- süt taze\n1. bir\n2*3*4", 5000)
        // Geri silme kaçışı işaretiyle birlikte siler.
        alan.cursorPosition = 2
        keyClick(Qt.Key_Backspace)
        compare(alan.text.split("\n")[0], " süt taze")
        compare(alan.cursorPosition, 0)
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        compare(alan.text.split("\n")[0], "\\- süt taze")
    }

    // 8c düzeltme turu 1 (M1): grubun ortasındaki telefon parçasının sonuna yazılan, ardındaki bu cihazın parçasının başına yeni
    // satır olarak girer; telefonun kaydı değişmez.
    function test_ortadaki_yabanci_parcanin_sonuna_yazmak() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "Telefonda yazılan", "Telefon")
        wait(5)
        const m = Sinama.notAl(sozler, 2, 215, 225, "Masada sonra")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null && parca(panel, m) !== null)
        compare(panel.model.notaKay(m), panel.model.notaKay(n) + 1)
        const kap = parca(panel, n), benim = parca(panel, m)
        waitForRendering(panel)
        alanaTikla(kap.alan)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        yaz("ve")
        compare(kap.alan.text, "Telefonda yazılan")
        compare(benim.alan.text, "ve\nMasada sonra")
        verify(benim.alan.activeFocus)
        compare(benim.alan.cursorPosition, 2)
        tryVerify(() => Sinama.notMetni(m) === "ve\nMasada sonra", 5000)
        compare(Sinama.notMetni(n), "Telefonda yazılan")
    }

    // Enter ve boşluk da devama geçer; boş bırakılan devam kayıt olmaz, silme sorulmaz.
    function test_bos_devam_kaydedilmez() {
        const n = Sinama.telefonNotu(sozler, 2, 210, 230, "Telefonda yazılan", "Telefon")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, n) !== null)
        const kap = parca(panel, n)
        waitForRendering(panel)
        alanaTikla(kap.alan)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_Return)
        const devam = findChild(panel.liste.itemAtIndex(panel.model.notaKay(n) + 1), "notAlaniKabi")
        verify(devam.alan.activeFocus)
        compare(devam.alan.placeholderText, "Devamını yaz…")
        const cerceve = findChild(devam.parent, "defterNotCercevesi")
        verify(Qt.colorEqual(cerceve.border.color, panel.palet.vurgu))
        yaz("a")
        keyClick(Qt.Key_Backspace)
        compare(devam.alan.text, "")
        compare(panel.model.bekleyenYazim, 0)
        keyClick(Qt.Key_Backspace)
        verify(kap.alan.activeFocus)
        compare(kap.alan.cursorPosition, kap.alan.length)
        wait(1300)
        verify(!findChild(devam, "silmeSorusu").visible)
        compare(Sinama.argumanlar("not_yaz").length, 0)
        compare(Sinama.notMetni(n), "Telefonda yazılan")
    }

    // Gerçek çakışmada işaret ayrı simgedir; önceki sürüm balonda okunur ve kopyalanır, notun altında satırı yoktur.
    function test_gercek_cakismada_onceki_surum_isaretten_acilir() {
        Sinama.defterSurumuYaz(not_, "Önceki sürüm · Ofis Mac · 01 Ara 2026 10:00", "eski hâl\nikinci satır")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null)
        const isaret = findChild(parca(panel, not_), "notIsareti")
        tryVerify(() => isaret.cakisma)
        verify(isaret.Accessible.name.endsWith(", önceki sürümü var"))
        verify(!satir(panel, "oncekiSurum"))
        const balon = bilgiAc(panel, not_)
        let surum = null
        tryVerify(() => (surum = findChild(balon.contentItem, "oncekiSurum")) !== null)
        compare(findChild(surum, "oncekiSurumBasligi").text, "Önceki sürüm · Ofis Mac · 01 Ara 2026 10:00")
        const metin = findChild(surum, "oncekiSurumMetni")
        compare(duzYazi(metin), "eski hâl\nikinci satır")
        verify(metin.readOnly)
        const kopyala = findChild(surum, "oncekiSurumKopyala")
        tryVerify(() => kopyala.y >= metin.y + metin.height)
        waitForRendering(panel)
        mouseClick(kopyala)
        compare(Sinama.pano(), "eski hâl\nikinci satır")
        verify(Sinama.panoHtml().indexOf("ikinci satır") >= 0)
        verify(balon.opened)
        // Balon pencerenin ve panelin içinde kalır; liste kayınca kapanır.
        const zemin = findChild(balon.background, "notBilgisiZemini")
        const p = zemin.mapToItem(panel, 0, 0)
        verify(p.x >= 0 && p.x + zemin.width <= panel.width)
        verify(zemin.mapToItem(null, 0, zemin.height).y <= sinama.height)
        // İşareti ve notun son satırını örtmez.
        const i = isaret.mapToItem(panel, 0, 0)
        verify(p.y >= i.y + isaret.height || p.y + zemin.height <= i.y, p.y + " " + zemin.height + " " + i.y)
        panel.liste.contentY += 3
        tryVerify(() => !balon.visible)
    }

    // 8c düzeltme turu 1 (M6): işaret listenin dibindeyken balon notun üstüne açılmaz: liste gerektiği kadar kayar, balon
    // işaretin altında açılır; panelin başlığını ve kapat düğmesini örtmez.
    function test_balon_notu_ve_basligi_ortmez() {
        let uzun = []
        for (let i = 1; i <= 6; ++i)
            uzun.push("eski hâlin " + i + ". satırı")
        Sinama.defterSurumuYaz(not_, "Önceki sürüm · Ofis Mac · 01 Ara 2026 10:00", uzun.join("\n"))
        Sinama.sayfadaGoster(sozler, [1, 2, 3])
        Sinama.notAl(sozler, 3, 100, 140, "Sonraki bölümün notu")   // notun altında kayacak yer olsun
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null && parca(panel, not_).cakisma)
        const liste = panel.liste
        const isaret = findChild(parca(panel, not_), "notIsareti")
        tryVerify(() => isaret.visible)
        // İşaret listenin dibine gelsin.
        const dip = () => isaret.mapToItem(liste, 0, isaret.height).y
        liste.contentY += dip() - (liste.height - 30)
        waitForRendering(panel)
        verify(liste.height - dip() <= 40, "işaret dipte değil: " + dip() + " / " + liste.height)   // altta balona yer yok
        verify(!liste.atYEnd)
        const once = liste.contentY
        mouseClick(isaret)
        const balon = findChild(panel, "notBilgisi")
        tryVerify(() => balon.opened)
        const zemin = findChild(balon.background, "notBilgisiZemini")
        const b = zemin.mapToItem(panel, 0, 0)
        const i = isaret.mapToItem(panel, 0, 0)
        verify(liste.contentY > once, "liste kaymadı")
        // Yer gerektiği kadar açıldı: balon sıkışıp içinden kaymıyor (altı satırlık sürüm sığar).
        verify(!findChild(balon.contentItem, "kenarSolmasi").etkin, "balon sıkıştı")
        verify(b.y >= i.y + isaret.height, "balon işaretin altında değil: " + b.y + " < " + (i.y + isaret.height))
        const l = liste.mapToItem(panel, 0, 0)
        verify(b.y >= l.y && b.y + zemin.height <= l.y + liste.height + 1, "balon listenin dışına taşıyor")
        const kapat = findChild(panel, "defterKapat")
        if (kapat)
            verify(b.y >= kapat.mapToItem(panel, 0, kapat.height).y)
        balon.close()
        // Liste kayamıyorsa (sonda) yer çok olan yana, ama başlığı örtmeden.
        liste.kaydir(1e6)
        waitForRendering(panel)
        tryVerify(() => liste.atYEnd)
        const isaret2 = findChild(parca(panel, not_), "notIsareti")
        if (isaret2 && isaret2.visible && isaret2.mapToItem(liste, 0, 0).y > 0) {
            mouseClick(isaret2)
            tryVerify(() => balon.opened)
            verify(zemin.mapToItem(panel, 0, 0).y >= l.y)
            balon.close()
        }
    }

    // 8c düzeltme turu 1 (M7): balona sığmayan içerik belli olur: altta (kaydırılınca üstte de) solar.
    function test_balon_tasinca_solar() {
        let uzun = []
        for (let i = 1; i <= 40; ++i)
            uzun.push("eski hâlin " + i + ". satırı")
        Sinama.defterSurumuYaz(not_, "Önceki sürüm · Ofis Mac · 01 Ara 2026 10:00", uzun.join("\n"))
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null && parca(panel, not_).cakisma)
        const balon = bilgiAc(panel, not_)
        const solma = findChild(balon.contentItem, "kenarSolmasi")
        verify(solma !== null)
        tryVerify(() => solma.etkin)
        verify(solma.altSolar)
        verify(!solma.ustSolar)
        const kaydirici = solma.hedef
        kaydirici.contentY = kaydirici.contentHeight - kaydirici.height
        tryVerify(() => solma.ustSolar && !solma.altSolar)
        balon.close()
    }

    // Renkli vurgunun notu bugünkü gibi ayrı kutuda, tarihi ve sözüyle (Görev 9b'ye kadar).
    function test_renkli_vurgunun_notu() {
        const v = Sinama.isaretYaz(sozler, 2, 205, 235, "highlight", "Vurgunun notu")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, v) !== null)
        const oge = panel.liste.itemAtIndex(panel.model.notaKay(v))
        compare(oge.grup, "")
        verify(findChild(oge, "notTarihi").text.length > 0)
        verify(findChild(oge, "notAlintisi"))
        verify(!findChild(oge, "notIsareti").visible)
        const goster = findChild(oge, "notuKitaptaGoster")
        // Saydamken basılamaz; üstüne gelince basılır.
        mouseMove(ekran, 10, ekran.height - 10)
        tryVerify(() => goster.opacity === 0)
        verify(!goster.enabled)
        mouseMove(goster, goster.width / 2, goster.height / 2)
        tryVerify(() => goster.enabled && goster.opacity > 0.5)
        mouseClick(goster)
        tryCompare(ekran.okuyucu, "bolum", 2)
    }

    function test_not_bir_saniye_sonra_yazilir() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        compare(alan.text, "Masada alınmış not")
        verify(!satir(panel, "notAlintisi"))   // parçalar arasında söz satırı yok (balonda)
        alanaTikla(alan)
        verify(alan.activeFocus)
        keyClick(Qt.Key_End)
        yaz("lar")
        compare(alan.text, "Masada alınmış notlar")
        wait(300)
        compare(Sinama.notMetni(not_), "Masada alınmış not")
        tryVerify(() => Sinama.notMetni(not_) === "Masada alınmış notlar", 4000)
        tryVerify(() => Sinama.argumanlar("not_yaz").indexOf(not_ + "|Masada alınmış notlar") >= 0)
        verify(alan.activeFocus)   // kayıttan sonra odak ve imleç yerinde
        compare(alan.cursorPosition, alan.length)
    }

    function test_esc_ve_disari_basmak_odagi_okumaya_verir() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        alanaTikla(alan)
        verify(alan.activeFocus)
        keyClick(Qt.Key_Escape)
        verify(!alan.activeFocus)
        verify(ekran.activeFocus && !panel.odakta)
        verify(panel.visible)
        compare(yigin.depth, 1)
        alanaTikla(alan)
        verify(alan.activeFocus)
        const kagit = findChild(ekran, "kagit")
        mouseClick(kagit, 8, kagit.height - 8)
        verify(!alan.activeFocus && !panel.odakta)
        verify(panel.visible)
        const sira = ekran.okuyucu.sira
        keyClick(Qt.Key_Right)
        tryVerify(() => ekran.okuyucu.sira === sira + 1)   // oklar yine sayfayı çevirir
    }

    function test_bicim_menusu_data() {
        return [
            { tag: "ok tuşları", yazi: "/", asagi: 2, sec: Qt.Key_Return, onek: "- " },
            { tag: "süzme", yazi: "/ma", asagi: 0, sec: Qt.Key_Tab, onek: "- " },
            { tag: "onay", yazi: "/onay", asagi: 0, sec: Qt.Key_Return, onek: "[ ] " },
            { tag: "başlık 2", yazi: "/baslik 2", asagi: 0, sec: Qt.Key_Return, onek: "## " },
            { tag: "uymayan", yazi: "/yok", asagi: 0, sec: 0, onek: "", yok: true },
            { tag: "sondan", yazi: "/", asagi: -1, sec: Qt.Key_Return, onek: "[ ] " }
        ]
    }
    function test_bicim_menusu(v) {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        const kap = alan.parent
        alanaTikla(alan)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Return)
        yaz(v.yazi)
        if (v.yok) {   // uymayan yazı menüyü kapatır, yazı kalır
            verify(!kap.menuAcik)
            verify(alan.text.endsWith(v.yazi))
            return
        }
        tryVerify(() => kap.menuAcik)
        for (let i = 0; i < v.asagi; ++i)
            keyClick(Qt.Key_Down)
        if (v.asagi < 0)
            keyClick(Qt.Key_Up)
        keyClick(v.sec)
        tryVerify(() => !kap.menuAcik)
        compare(alan.text, "Masada alınmış not\n" + v.onek)
        compare(alan.cursorPosition, alan.length)
        verify(alan.activeFocus)
        yaz("bir")
        compare(alan.text, "Masada alınmış not\n" + v.onek + "bir")
    }

    // Menü fareyle de seçilir; var olan önekin yerine geçer; Esc kapatır ve aynı "/" için yeniden açılmaz.
    function test_bicim_menusu_esc_ve_fare() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        const kap = alan.parent
        alanaTikla(alan)
        keyClick(Qt.Key_End)
        yaz(" /")
        tryVerify(() => kap.menuAcik)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kap.menuAcik)
        verify(alan.activeFocus)
        yaz("m")
        verify(!kap.menuAcik)
        keyClick(Qt.Key_Backspace)
        keyClick(Qt.Key_Backspace)
        yaz("/")
        tryVerify(() => kap.menuAcik)
        const liste = findChild(kap, "bicimListesi") || kap.menu.contentItem
        tryVerify(() => liste.itemAtIndex(4) !== null)
        mouseClick(liste.itemAtIndex(4))   // Alıntı
        compare(alan.text, "> Masada alınmış not ")
        keyClick(Qt.Key_End)
        yaz("/madde")
        keyClick(Qt.Key_Return)
        compare(alan.text, "- Masada alınmış not ")
    }

    function test_kalin_egik_ve_liste() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        alanaTikla(alan)
        alan.select(7, 14)   // "alınmış"
        keyClick(Qt.Key_B, Qt.ControlModifier)
        compare(alan.text, "Masada **alınmış** not")
        compare(alan.selectedText, "alınmış")
        keyClick(Qt.Key_I, Qt.ControlModifier)
        compare(alan.text, "Masada ***alınmış*** not")
        keyClick(Qt.Key_B, Qt.ControlModifier)
        compare(alan.text, "Masada *alınmış* not")
        keyClick(Qt.Key_I, Qt.ControlModifier)
        compare(alan.text, "Masada alınmış not")
        alan.deselect()
        alan.cursorPosition = alan.length - 1   // seçimsiz: imleçteki kelime
        keyClick(Qt.Key_B, Qt.ControlModifier)
        compare(alan.text, "Masada alınmış **not**")
        // Enter madde satırını sürer; boş maddede listeden çıkar.
        alan.selectAll()
        keyClick(Qt.Key_Delete)
        yaz("- bir")
        keyClick(Qt.Key_Return)
        yaz("iki")
        keyClick(Qt.Key_Return)
        keyClick(Qt.Key_Return)
        yaz("son")
        compare(alan.text, "- bir\n- iki\nson")
    }

    // Yazılan geri alınır (Ctrl+Z); kayıttan sonra da.
    function test_geri_alma() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        alanaTikla(alan)
        keyClick(Qt.Key_End)
        yaz(" bir")
        tryVerify(() => Sinama.notMetni(not_) === "Masada alınmış not bir", 4000)
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        compare(alan.text, "Masada alınmış not")
        alan.selectAll()
        keyClick(Qt.Key_Delete)
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        compare(alan.text, "Masada alınmış not")
    }

    function test_bosalan_not_sorulur() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        const soru = findChild(alan.parent, "silmeSorusu")
        alanaTikla(alan)
        alan.selectAll()
        keyClick(Qt.Key_Delete)
        tryVerify(() => soru.visible, 3000)
        waitForRendering(panel)
        compare(Sinama.notMetni(not_), "Masada alınmış not")
        // Dal denetimi M4: soru ekran okuyucuya duyurulur. M3: boş not kaydedilmez, başlık "Kaydediliyor…" demez.
        compare(alan.parent.sonDuyuru, "Bu not silinsin mi? Evet ya da Hayır.")
        compare(panel.model.bekleyenYazim, 1)
        compare(panel.model.bekleyenMetin, 0)
        verify(panel.esitleme.metin !== "Kaydediliyor…", panel.esitleme.metin)
        compare(findChild(soru, "notuSil").text, "Evet")
        compare(findChild(soru, "silmektenVazgec").text, "Hayır")
        mouseClick(findChild(soru, "silmektenVazgec"))
        compare(alan.text, "Masada alınmış not")
        verify(!soru.visible && alan.activeFocus)
        alan.selectAll()
        keyClick(Qt.Key_Delete)
        tryVerify(() => soru.visible, 3000)
        waitForRendering(panel)
        mouseClick(findChild(soru, "notuSil"))
        tryVerify(() => panel.model.notaKay(not_) < 0)
        verify(ekran.activeFocus && !panel.odakta)
        // "Not al"ın kaydı metni boyamaz: bütünüyle silinir (Görev 9, §7.3).
        tryVerify(() => !Sinama.isaretler(sozler).some((i) => i.anahtar === not_))
    }

    // Renkli vurgunun notu silinince (Evet) vurgu kalır, yalnız not gider.
    function test_vurgunun_notu_silinince_vurgu_kalir() {
        const v = Sinama.isaretYaz(sozler, 2, 260, 300, "highlight", "Vurgunun notu")
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => panel.model.notaKay(v) >= 0)
        let alan = null
        tryVerify(() => (alan = findChild(panel.liste.itemAtIndex(panel.model.notaKay(v)), "defterNotAlani")) !== null)
        alanaTikla(alan)
        alan.selectAll()
        keyClick(Qt.Key_Delete)
        const soru = findChild(alan.parent, "silmeSorusu")
        tryVerify(() => soru.visible, 3000)
        // Soru satırı uzatır; sütun ve liste sonraki satırı sonraki cilalarda (polish) aşağı iter. O zamana dek sonraki
        // satır (bölüm başlığı) "Evet"in üstünde durur ve basış ona gider (düzeltme turu 3'te yükte düşüyordu).
        const evet = findChild(soru, "notuSil")
        tryVerify(() => enUstteMi(panel, evet), 3000, "Evet'in üstünde başka satır")
        mouseClick(evet)
        tryVerify(() => panel.model.notaKay(v) < 0)
        tryVerify(() => Sinama.isaretler(sozler).some((i) => i.anahtar === v && i.not === ""))
        compare(Sinama.isaretler(sozler).find((i) => i.anahtar === v).renk, "@highlight-slot:0:40")
    }

    // Lügat açıkken düğme Lügat'i kapatıp Defter'i gösterir; Defter açıkken kelime Lügat'i açar, o kapanınca Defter döner.
    function test_lugat_ve_defter() {
        const ekran = okumaAc()
        const lugatPaneli = findChild(ekran, "lugatPaneli")
        ekran.lugat.ac(ekran.okuyucu, { kelime: "nefis", bolum: 1, bas: 0, son: 5, baglam: "nefis", baglamOfseti: 0,
                                        anlam: "", konumJson: "", sinir: Qt.rect(0, 0, 10, 10) })
        tryVerify(() => lugatPaneli.visible)
        const panel = defterAc(ekran)
        tryVerify(() => !lugatPaneli.visible)
        verify(!ekran.lugat.acik)
        mouseClick(bekle(panel, "defterBolumu"), 40, 10)
        let metin = null
        tryVerify(() => (metin = satir(panel, "defterMetinYazisi")) !== null)
        // Anlamı olan ilk kelimeye basılır.
        let yer = null
        for (let y = 4; y < metin.height && !yer; y += 6)
            for (let x = 4; x < metin.width && !yer; x += 6)
                if (metin.linkAt(x, y).startsWith("kelime:") && metin.mapToItem(panel, x, y).y < panel.height - 60)
                    yer = Qt.point(x, y)
        verify(yer)
        // Bulunan nokta kelimenin tam kenarı olabilir: ortasına basılır.
        const kutu = findChild(panel, "metinSusleri").baglantiKutusu(metin.positionAt(yer.x, yer.y), metin.linkAt(yer.x, yer.y))
        yer = Qt.point(kutu.x + kutu.width / 2, kutu.y + kutu.height / 2)
        const adres = metin.linkAt(yer.x, yer.y).slice(7)
        mouseClick(metin, yer.x, yer.y)
        tryVerify(() => ekran.lugat.acik && lugatPaneli.opacity === 1)
        compare(ekran.okuyucu.katliAnahtar(ekran.lugat.kelime), adres)
        tryVerify(() => !panel.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !lugatPaneli.visible && panel.opacity === 1)
        verify(satir(panel, "defterBolumu").acik)   // hâli korunur
    }

    // Birleşme (okuma-duzeni → anytype): Defter'deki dipnot işareti sayfadaki gibi açılır: başlıkta numara ("DİPNOT 1"),
    // gövde NotMetni'nin biçimli HTML'i (model.dipnot, sayfanın noktadaki'siyle aynı çözücü).
    function test_dipnot_penceresi_numarali() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        mouseClick(bekle(panel, "defterBolumu"), 40, 10)
        let metin = null
        tryVerify(() => (metin = satir(panel, "defterMetinYazisi")) !== null)
        waitForRendering(panel)
        let yer = null
        for (let y = 4; y < metin.height && !yer; y += 3)
            for (let x = 2; x < metin.width && !yer; x += 2)
                if (metin.linkAt(x, y).startsWith("dipnot:") && metin.mapToItem(panel, x, y).y < panel.height - 60
                        && metin.mapToItem(panel, x, y).y > 60)
                    yer = Qt.point(x, y)
        verify(yer, "Defter'in metninde görünen dipnot işareti yok")
        const kutu = findChild(panel, "metinSusleri").baglantiKutusu(metin.positionAt(yer.x, yer.y), metin.linkAt(yer.x, yer.y))
        yer = Qt.point(kutu.x + kutu.width / 2, kutu.y + kutu.height / 2)
        const adres = metin.linkAt(yer.x, yer.y)
        verify(adres.startsWith("dipnot:"), adres)
        let satirNo = -1
        for (let i = 0; i < panel.liste.count && satirNo < 0; ++i)
            if (panel.liste.itemAtIndex(i) && findChild(panel.liste.itemAtIndex(i), "defterMetinYazisi") === metin)
                satirNo = i
        verify(satirNo >= 0)
        const d = panel.model.dipnot(satirNo, parseInt(adres.slice(7)))
        verify(d.numara.length > 0, JSON.stringify(d))
        verify(d.html.indexOf("<p") >= 0, d.html)
        mouseClick(metin, yer.x, yer.y)
        const dp = findChild(ekran, "dipnotPenceresi")
        tryVerify(() => dp.opened)
        compare(dp.numara, d.numara)
        compare(findChild(dp.contentItem, "dipnotBasligi").text, "DİPNOT " + d.numara)
        compare(dp.metin, d.html)
        dp.close()
        tryVerify(() => !dp.visible)
    }

    // Birleşme (okuma-duzeni → anytype; `panelAcik` Defter'i de kapsar): Defter açıkken Aa paneli kendi düğmesinde açılır,
    // Defter'in üstünde görünür, ayar değişince Defter açık kalır ve sayfa paneline sığar; Esc yalnız Aa'yı kapatır.
    function test_aa_paneli_defter_acikken() {
        const ekran = okumaAc()
        const defter = defterAc(ekran)
        const dugme = findChild(ekran, "aaDugmesi")
        verify(dugme.visible)
        mouseClick(dugme)
        const aa = findChild(ekran, "aaPaneli")
        tryVerify(() => aa.opened)
        waitForRendering(aa.contentItem)
        fuzzyCompare(aa.x + aa.width, dugme.mapToItem(ekran, dugme.width, 0).x, 0.5)
        verify(aa.x >= 16 && aa.x + aa.width <= ekran.width - 16)
        mouseClick(findChild(aa.contentItem, "temaKaranlik"))
        tryCompare(Ayarlar, "okumaTemasi", 2)
        mouseClick(findChild(aa.contentItem, "puntoArti"))
        tryCompare(Ayarlar, "punto", 21)
        verify(aa.opened)
        verify(ekran.defterAcik && defter.opacity === 1)
        const kagit = findChild(ekran, "kagit")
        tryVerify(() => Sinama.okuyucuBosta(ekran.okuyucu) && kagit.x + kagit.width <= ekran.lugatX - 24 + 0.5, 20000)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !aa.visible)
        verify(ekran.defterAcik && defter.visible)
    }

    // Defter açıkken tek sayfa görünümü de yanlarda 4 px geniş kırpar (satır ucundaki seçili kelimenin çerçevesi kesilmez)
    // ve paneli örtmez. Satır sonundaki kelimeye basınca Lügat Defter'in üstünde açılır: metin sütunu yeniden dizilmez,
    // kelime görünür kalır, çerçevesinin yeri kırpılmaz.
    function test_satir_sonundaki_kelime_defter_acikken_data() { return [{ tag: "1440", w: 1440 }, { tag: "dar 1000", w: 1000 }] }
    function test_satir_sonundaki_kelime_defter_acikken(veri) {
        sinama.width = veri.w
        const ekran = okumaAc()
        defterAc(ekran)
        const oku = ekran.okuyucu
        const gor = findChild(ekran, "tekGorunum")
        const sayfa = findChild(ekran, "tekSayfa")
        const pencere = findChild(ekran, "tekPencere")
        const lugatPaneli = findChild(ekran, "lugatPaneli")
        tryVerify(() => Sinama.okuyucuBosta(oku) && sayfa.dolu && sayfa.uyumlu, 20000)
        const sol = sayfa.mapToItem(pencere, 0, 0).x
        verify(sol >= 3 && pencere.width - (sol + sayfa.width) >= 3, "yan pay " + sol)
        const sag = pencere.mapToItem(ekran, pencere.width, 0).x
        verify(sag <= ekran.lugatX - 8, "pencere panele taşıyor: " + sag + " / " + ekran.lugatX)
        const genislik = sayfa.width, kaydirma = oku.kaydirma, sira = oku.sira
        // Görünen bir satırın son kelimesi (iki yana yaslı: sağ kenara değer).
        let k = null
        for (let y = oku.kaydirma + 40; y < oku.kaydirma + gor.height - 40 && !k; y += 7) {
            const d = sayfa.kelimeAt(Qt.point(sayfa.width - 2, y))
            if (d.kelime && d.kelime.length >= 3 && d.sinir.x + d.sinir.width > sayfa.width - 2)
                k = d
        }
        verify(k, "satır sonunda kelime yok")
        mouseClick(sayfa, k.sinir.x + k.sinir.width / 2, k.sinir.y + k.sinir.height / 2)
        tryVerify(() => ekran.lugat.acik && lugatPaneli.opacity === 1, 10000)
        wait(300)
        compare(sayfa.width, genislik)
        compare(oku.sira, sira)
        compare(oku.kaydirma, kaydirma)
        const ust = k.sinir.y - oku.kaydirma
        verify(ust >= 0 && ust + k.sinir.height <= gor.height, "kelime görünmüyor: " + ust)
        // Çerçeve (kelimenin 3 px dışına kadar) kırpan pencerenin içinde (piksel sınaması: tst_sayfa_cizimi
        // secili_halkasi_satir_ucunda_disarida; burada yazılım çizicisi düğümleri çizmez).
        compare(ekran.lugat.kelime, k.kelime)
        const r = sayfa.mapToItem(pencere, k.sinir.x, k.sinir.y, k.sinir.width, k.sinir.height)
        verify(r.x + r.width + 3 <= pencere.width + 0.5, "çerçeve kırpılır: " + (r.x + r.width + 3) + " / " + pencere.width)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !ekran.lugat.acik && ekran.defterGorunur)
        compare(sayfa.width, genislik)
        sinama.width = 1440
    }

    function test_salt_okunur_ve_kaydetmeyen_kip() {
        Sinama.defterNotuYaz(not_, "", true)
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        tryVerify(() => alan.readOnly)
        const kap = alan.parent
        verify(findChild(kap, "saltOkunurAciklamasi").visible)
        compare(duzYazi(findChild(kap, "defterNotOkunur")), "Masada alınmış not")
        Sinama.defterNotuYaz(not_, "**Masada** alınmış not", false)
        panel.model.kitapAyarla(sozler)
        tryCompare(alan, "text", "**Masada** alınmış not")
        verify(!alan.readOnly && !findChild(kap, "saltOkunurAciklamasi").visible)
        Sinama.oturumSur("kaydetmiyor", "Dizüstü")
        tryVerify(() => alan.readOnly)
        // Görev 11 şeridinin diliyle.
        compare(findChild(panel, "defterDurumu").text, "Kaydedilmiyor · Okur Dizüstü cihazında açık")
        // "Kaydedilmiyor"un yanında eşitlik simgesi durmaz (çelişmesin).
        verify(!findChild(panel, "defterEsitlemeNoktasi").simgeOgesi.visible)
    }

    // Defter okuma temasını izler; dar pencerede okunan metin görünür kalır; çift sayfada sağ sayfanın üstündedir.
    function test_tema_ve_yerlesim() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        for (const t of [0, 1, 2]) {
            Ayarlar.okumaTemasi = t
            tryVerify(() => Qt.colorEqual(panel.dolgu, Tema.okuyucuRisale.yuzey))
            verify(Qt.colorEqual(panel.kenarRengi, Tema.okuyucuRisale.cizgi))
        }
        Ayarlar.okumaTemasi = -1
        sinama.width = 1000
        const sayfa = findChild(ekran, "tekSayfa")
        tryVerify(() => ekran.okuyucu.hazir && sayfa.mapToItem(ekran, sayfa.width, 0).x <= ekran.lugatX - 20, 10000)
        verify(sayfa.width >= 400)
        sinama.width = 1440
        // Defter açıkken 1440'ta çift sayfa sığmaz: tek sayfa sürer (P25).
        Ayarlar.ciftSayfa = true
        wait(400)
        verify(!ekran.okuyucu.ciftSayfa)
        mouseClick(findChild(ekran, "defterDugmesi"))
        tryVerify(() => !panel.visible)
        tryVerify(() => ekran.okuyucu.ciftSayfa, 10000)
        const d = findChild(ekran, "ciftDefterDugmesi")
        verify(d.visible)
    }

    // P28: salt okunur metinde `**` görünmez (biçimiyle çizilir); "Kopyala" panoya düz metin ve HTML koyar.
    function test_salt_okunur_metin_bicimli() {
        const bicimli = "## Kısa\n**Kalın** ve *eğik* yazı\n- ilk madde\n1. bir\n1. iki\n[x] bitti\n> söz"
        Sinama.defterSurumuYaz(not_, "Önceki sürüm · Ofis Mac · 01 Ara 2026 10:00", bicimli)
        Sinama.defterNotuYaz(not_, "**Masada** alınmış not", false)
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null && parca(panel, not_).cakisma)
        const balon = bilgiAc(panel, not_)
        let surum = null
        tryVerify(() => (surum = findChild(balon.contentItem, "oncekiSurum")) !== null)
        const metin = findChild(surum, "oncekiSurumMetni")
        const gorunen = "Kısa\nKalın ve eğik yazı\n• ilk madde\n1. bir\n2. iki\n☑ bitti\nsöz"
        compare(duzYazi(metin), gorunen)
        // Alıntı ve biten kutu da üç temada okunur.
        for (const t of [0, 1, 2]) {
            Ayarlar.okumaTemasi = t
            const renk = String(Tema.okuyucuRisale.soluk)
            tryVerify(() => metin.text.indexOf(renk) >= 0, 2000, String(t))
            verify(karsitlik(Tema.okuyucuRisale.soluk, Tema.okuyucuRisale.yuzey) >= 4.5)
        }
        Ayarlar.okumaTemasi = -1
        compare(metin.Accessible.description, gorunen)
        const kopyala = findChild(surum, "oncekiSurumKopyala")
        tryVerify(() => kopyala.y >= metin.y + metin.height)
        mouseClick(kopyala)
        compare(Sinama.pano(), gorunen)
        const h = Sinama.panoHtml()
        for (const p of ["<h2>Kısa</h2>", "<b>Kalın</b> ve <i>eğik</i> yazı", "<ul><li>ilk madde</li></ul>",
                         "<ol><li>bir</li><li>iki</li></ol>"])
            verify(h.indexOf(p) >= 0, p + " | " + h)
        // Seçilip Ctrl+C: ekranda görünen.
        metin.forceActiveFocus()
        metin.select(0, 4)
        keyClick(Qt.Key_C, Qt.ControlModifier)
        compare(Sinama.pano(), "Kısa")
        keyClick(Qt.Key_Escape)
        tryVerify(() => !balon.visible)

        // Kaydetmeyen kipte notun kendisi de böyle.
        const kap = alanBul(panel).parent
        tryVerify(() => kap.alan.text === "**Masada** alınmış not")
        const okunur = findChild(kap, "defterNotOkunur")
        verify(!okunur.visible)
        Sinama.oturumSur("kaydetmiyor", "Dizüstü")
        tryVerify(() => okunur.visible && !kap.alan.visible)
        compare(duzYazi(okunur), "Masada alınmış not")
        Sinama.oturumSur("serbest", "")
        tryVerify(() => !okunur.visible && kap.alan.visible)
        compare(kap.alan.text, "**Masada** alınmış not")
    }
    function karsitlik(a, b) {
        const isik = (r) => {
            const d = (c) => c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4)
            return 0.2126 * d(r.r) + 0.7152 * d(r.g) + 0.0722 * d(r.b)
        }
        const x = isik(a), y = isik(b)
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
    }
    function duzYazi(alan) { return alan.getText(0, alan.length).replace(/\u2029/g, "\n").replace(/\u00a0/g, " ") }

    // P28: Defter açıkken kâğıt panelin solundaki alanın ortasında; iki sayfa düğmesi birlikte görünür, yer yoksa birlikte
    // gizlenir. Klavye her durumda çalışır.
    function test_sayfa_dugmeleri_defter_acikken() {
        const ekran = okumaAc()
        defterAc(ekran)
        const kagit = findChild(ekran, "kagit")
        const geri = findChild(ekran, "tekOncekiDugmesi")
        const ileri = findChild(ekran, "tekSonrakiDugmesi")
        tryCompare(kagit, "x", 112)
        compare(ekran.lugatX - kagit.x - kagit.width, 112)
        verify(geri.visible && ileri.visible)
        // İki düğme de kendi boşluğunun içinde, aynı uzaklıkta.
        verify(geri.x >= 0 && ileri.x + ileri.width <= ekran.lugatX)
        compare(kagit.x - geri.x - geri.width, ileri.x - kagit.x - kagit.width)
        const sira = ekran.okuyucu.sira
        mouseClick(ileri)
        tryVerify(() => ekran.okuyucu.sira === sira + 1)
        mouseClick(geri)
        tryVerify(() => ekran.okuyucu.sira === sira)
        for (const [w, gorunur] of [[1920, true], [1360, true], [1340, false], [1200, false], [1000, false], [1440, true]]) {
            sinama.width = w
            tryVerify(() => ekran.okuyucu.hazir && geri.visible === gorunur && ileri.visible === gorunur, 5000, String(w))
            tryVerify(() => kagit.x >= 28 && kagit.x + kagit.width <= ekran.lugatX - 24 + 0.5, 5000, String(w))
            const s = ekran.okuyucu.sira
            keyClick(Qt.Key_Right)
            tryVerify(() => ekran.okuyucu.sira === s + 1, 5000, String(w))
            keyClick(Qt.Key_Left)
            tryVerify(() => ekran.okuyucu.sira === s, 5000, String(w))
        }
        // Lügat Defter'in üstünde açılınca kâğıt oynamaz.
        ekran.lugat.ac(ekran.okuyucu, { kelime: "nefis", bolum: 1, bas: 0, son: 5, baglam: "nefis", baglamOfseti: 0,
                                        anlam: "", konumJson: "", sinir: Qt.rect(0, 0, 10, 10) })
        tryVerify(() => findChild(ekran, "lugatPaneli").opacity === 1)
        compare(kagit.x, 112)
        verify(geri.visible && ileri.visible)
    }

    // P25 I2: çift sayfa panelden kalan genişliğe sığmazsa Defter açıkken tek sayfa; konum korunur; kapanınca çift sayfa.
    function test_defter_acikken_tek_sayfa() {
        Ayarlar.ciftSayfa = true
        const ekran = okumaAc()
        tryVerify(() => ekran.okuyucu.ciftSayfa, 10000)
        ekran.okuyucu.konumaGit(2, 3000, 0)
        tryVerify(() => ekran.okuyucu.hazir && ekran.okuyucu.bolum === 2, 10000)
        const ham = Sinama.ustSatirHami(ekran.okuyucu)
        mouseClick(findChild(ekran, "ciftDefterDugmesi"))
        const panel = findChild(ekran, "defterPaneli")
        tryVerify(() => panel.model.hazir && panel.opacity === 1, 20000)
        tryVerify(() => !ekran.okuyucu.ciftSayfa && ekran.okuyucu.hazir, 10000)
        const kagit = findChild(ekran, "kagit")
        tryVerify(() => kagit.visible && kagit.x + kagit.width <= panel.x - 20 + 0.5)
        // Ham ofset korunur: tek sayfanın üst satırı çift sayfanın ilk satırının yakınında.
        tryVerify(() => Math.abs(Sinama.ustSatirHami(ekran.okuyucu) - ham) < 400, 10000)
        compare(ekran.okuyucu.bolum, 2)
        mouseClick(findChild(ekran, "defterDugmesi"))
        tryVerify(() => ekran.okuyucu.ciftSayfa && ekran.okuyucu.hazir, 10000)
        // Yeniden dizgi kuyrukta: aynı çift sayfaya dönülür.
        tryVerify(() => Sinama.ustSatirHami(ekran.okuyucu) === ham, 10000)
        compare(ekran.okuyucu.bolum, 2)
        // Geniş pencerede çift sayfa kalır, panel sayfayı örtmez.
        sinama.width = 2000
        mouseClick(findChild(ekran, "ciftDefterDugmesi"))
        tryVerify(() => panel.opacity === 1)
        wait(400)
        verify(ekran.okuyucu.ciftSayfa)
        const kitap = findChild(ekran, "kitapPaneli")
        tryVerify(() => kitap.x + kitap.width <= panel.x - 20 + 0.5)
        sinama.width = 1440
    }

    // Esc: önce panelin odağı okumaya, okumada Esc Defter'i kapatır (Lügat gibi), sonraki Esc geri.
    function test_esc_defteri_kapatir() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        verify(ekran.activeFocus)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
        verify(!ekran.defterAcik)
        compare(yigin.depth, 1)
    }

    // Salt okunur alan odakta düzenlenebilir alanın vurgu çerçevesini almaz; kaydetmeyen kipte basınca açıklama çıkar;
    // ekran okuyucu notu tarihiyle adlandırır.
    function test_salt_okunur_odak_ve_adlar() {
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const alan = alanBul(panel)
        verify(alan.Accessible.name.startsWith("Not, "), alan.Accessible.name)
        verify(alan.Accessible.name.indexOf(findChild(alan.parent, "notIsareti").bilgi) >= 0)
        const cerceve = bekle(panel, "defterNotCercevesi")
        verify(Qt.colorEqual(cerceve.border.color, panel.palet.cizgi))
        alanaTikla(alan)
        verify(Qt.colorEqual(cerceve.border.color, panel.palet.vurgu))
        Sinama.oturumSur("kaydetmiyor", "Dizüstü")
        tryVerify(() => alan.readOnly)
        Bildirim.acik = false
        // Odak okunur görünüme geçer; basılınca da onda kalır.
        const okunur = findChild(alan.parent, "defterNotOkunur")
        tryVerify(() => okunur.visible && okunur.activeFocus)
        verify(okunur.Accessible.name.startsWith("Not, ") && okunur.Accessible.name.endsWith(", kaydedilmiyor"))
        alanaTikla(okunur)
        verify(okunur.activeFocus && !alan.activeFocus)
        verify(Qt.colorEqual(cerceve.border.color, panel.palet.soluk))
        tryVerify(() => Bildirim.acik && Bildirim.metin === AnytypeVekili.kaydetmiyorMetni())
        // Metin satırının adı kısa.
        mouseClick(bekle(panel, "defterBolumu"), 40, 10)
        const yazi = bekle(panel, "defterMetinYazisi")
        verify(yazi.Accessible.name.length <= 200, yazi.Accessible.name.length)
        verify(yazi.Accessible.name.startsWith("Kitap metni"))
    }

    // Yalnız bu not salt okunursa (devamı yazılabilir) çerçeve odaktaki parçaya göre renklenir.
    function test_salt_okunur_parcada_cerceve() {
        Sinama.defterNotuYaz(not_, "Anytype'ta yazılmış", true)
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        tryVerify(() => parca(panel, not_) !== null && parca(panel, not_).saltOkunur)
        const kap = parca(panel, not_)
        const cerceve = findChild(kap.parent, "defterNotCercevesi")
        waitForRendering(panel)
        mouseClick(findChild(kap, "defterNotOkunur"), 20, 14)
        tryVerify(() => findChild(kap, "defterNotOkunur").activeFocus)
        verify(Qt.colorEqual(cerceve.border.color, panel.palet.soluk))
        const devam = findChild(panel.liste.itemAtIndex(panel.model.notaKay(not_) + 1), "notAlaniKabi")
        alanaTikla(devam.alan)
        verify(devam.alan.activeFocus)
        verify(Qt.colorEqual(cerceve.border.color, panel.palet.vurgu))
    }

    function test_bos_defter() {
        verify(Sinama.sifirla())
        const ekran = okumaAc()
        mouseClick(findChild(ekran, "defterDugmesi"))
        const panel = findChild(ekran, "defterPaneli")
        tryVerify(() => panel.model.hazir, 20000)
        verify(findChild(panel, "defterBosluk").visible)
        compare(findChild(panel, "defterBosBasligi").text, "Bu kitabın defteri henüz boş")
        verify(!panel.liste.visible)
    }

    // Kartın satırı görünür olunca sütun yeniden dizilir (yer polish'te değişir): tıklamadan önce pencere dizilmiş olmalı,
    // yoksa tık eski yere düşer.
    function eskiKartaTikla(o) {
        verify(waitForPolish(o.Window.window))
        mouseClick(o)
    }

    // Birleşme k5 (I-1): önceki sürümün (kitap ekleme k5) kaydedilmemiş not taslağı açılışta yerel depoya taşınır (ayar
    // dosyasından ancak orada görülünce silinir) ve Defter'in başında, listenin üstünde görünür: metni seçilebilir, "Kopyala"
    // panoya yazar, "Taslağı at" atar ("Taslak atıldı." + "Geri al"), Geri al geri koyar. Atılan taslak yeniden açılışta yok.
    function test_eski_surumun_taslagi_defterin_basinda() {
        const eski = "Eski sürümde yazılmış not.\nİkinci satırı da var."
        Ayarlar.notTaslagiYaz(sozler, eski)
        verify(Sinama.yenidenBaslat())
        tryVerify(() => Ayarlar.notTaslagi(sozler) === "", 5000)
        compare(DefterBekleyenleri.eskiTaslak(sozler), eski)
        const ekran = okumaAc()
        const panel = defterAc(ekran)
        const kart = findChild(panel, "eskiTaslakKarti")
        tryVerify(() => kart.visible)
        compare(findChild(kart, "eskiTaslakBasligi").text, "Önceki sürümden kalan not")
        const metin = findChild(kart, "eskiTaslakMetni")
        compare(metin.text, eski)
        verify(metin.readOnly && metin.selectByMouse)
        verify(panel.liste.y >= kart.y + kart.height)   // liste kartın altından başlar
        const kopyala = findChild(kart, "eskiTaslakKopyala")
        compare(kopyala.text, KitapVekili.metinler.KOPYALA)
        eskiKartaTikla(kopyala)
        compare(Sinama.pano(), eski)
        compare(Bildirim.metin, KitapVekili.metinler.KOPYALANDI)
        const at = findChild(kart, "eskiTaslagiAt")
        compare(at.text, KitapVekili.metinler.TASLAGI_AT)
        eskiKartaTikla(at)
        compare(DefterBekleyenleri.eskiTaslak(sozler), "")
        verify(kart.visible)   // "Geri al" için kalır
        verify(!metin.visible)
        compare(findChild(kart, "eskiTaslakAtildiMetni").text, KitapVekili.metinler.TASLAK_ATILDI)
        const geri = findChild(kart, "eskiTaslakGeriAl")
        compare(geri.text, KitapVekili.metinler.GERI_AL)
        eskiKartaTikla(geri)
        compare(DefterBekleyenleri.eskiTaslak(sozler), eski)
        verify(metin.visible)
        eskiKartaTikla(at)
        mouseClick(findChild(panel, "defterKapat"))
        tryVerify(() => !panel.visible)
        mouseClick(findChild(ekran, "defterDugmesi"))
        tryVerify(() => panel.opacity === 1)
        verify(!kart.visible)   // atılan taslak panel yeniden açılınca gitmiş
        verify(Sinama.yenidenBaslat())
        wait(200)
        compare(DefterBekleyenleri.eskiTaslak(sozler), "")
    }
}
