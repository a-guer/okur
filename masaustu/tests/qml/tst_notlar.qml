import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Notlar ekranı (okuma araçları Task 7): gerçek ekran (sınama penceresinde; cam katmanı yok), gerçek veri iş parçacığı
// (geçici dizin, her sınamadan önce sıfırlanır; qml_veri_main.cpp). İşaretler IsaretVekili'yle gerçek bölüm metninden
// tohumlanır. Okuma ekranı yerine kayıt ekranı (kitap + hedef).
TestCase {
    id: sinama
    name: "NotlarEkrani"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"
    readonly property string mektubat: "herkul:risale:mektubat"
    readonly property int gun: 86400000

    Component {
        id: kayitEkrani
        Item {
            objectName: "kayitEkrani"
            property string kitap
            property var hedef: null
        }
    }
    Component {
        id: bosEkran
        Item { objectName: "bosEkran" }
    }
    Component {
        id: sahteOkuyucu
        Item {
            property string kitap
            property var gidilen: null
            function git(k, b, h, u) { gidilen = [k, b, h, u] }
        }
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
        verify(Sinama.sifirla())
    }

    function cleanup() {
        yigin.clear()
    }

    // Sözler bölüm 2: 3 vurgu (biri alt çizgi; en eskisi 5 gün önce), 2 not (en yenisi bugün), 1 yer imi.
    function tohumla() {
        Varlik.kulliyatGerek(sinama)
        Sinama.isaretYaz(sozler, 2, 400, 430, "highlight", "", 5 * gun)
        Sinama.isaretYaz(sozler, 2, 600, 640, "underline", "", gun)
        Sinama.isaretYaz(sozler, 2, 800, 830, "highlight", "Notum: hafta sonu yeniden oku.", 3600000)
        Sinama.isaretYaz(sozler, 2, 1000, 1040, "highlight", "", 2000)
        Sinama.isaretYaz(sozler, 2, 1200, 1230, "highlight", "Bu da ikinci not.", 1000)
        Sinama.yerImiYaz(sozler, 2, 1500, 0)
    }

    function ekranAc(ozellikler, altinda) {
        if (altinda) {
            Gezgin.kok(bosEkran)
            Gezgin.ac("Notlar", ozellikler)
        } else {
            Gezgin.kok("Notlar", ozellikler === undefined ? { kitap: sozler } : ozellikler)
        }
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "notlarEkrani", 5000)
        tryVerify(() => !yigin.busy)
        const e = yigin.currentItem
        e.okumaEkrani = kayitEkrani
        waitForRendering(e)
        return e
    }

    function liste(e) { return findChild(e, "isaretListesi") }
    function ikinciNot() { return Sinama.isaretler(sozler).find((i) => i.not === "Bu da ikinci not.").anahtar }
    function kart(e, n) { return liste(e).itemAtIndex(n) }
    function sade(s) { return s.replace(/\s+/g, " ").trim() }
    // Dört sekme aynı satırda (aynı y) ve panele sığar.
    function tekSatir(e) {
        const ilk = findChild(e, "sekme_0")
        const son = findChild(e, "sekme_3")
        for (let i = 1; i < 4; ++i)
            compare(findChild(e, "sekme_" + i).y, ilk.y)
        const panel = findChild(e, "isaretPaneli")
        verify(son.mapToItem(panel, son.width, 0).x <= panel.width - 20)
    }

    function test_tuval_metinleri() {
        Varlik.kulliyatGerek(sinama)
        failOnWarning(/.*/)
        tohumla()
        const e = ekranAc()
        tryCompare(findChild(e, "kitapAdi"), "text", "Sözler")
        compare(findChild(e, "kitapAdi").agirlik, 700)
        compare(findChild(e, "kitapAdi").punto, 14)
        compare(findChild(e, "ekranAltBasligi").text, "Notlar ve vurgular")
        compare(findChild(e, "ekranAltBasligi").punto, 13)
        compare(findChild(e, "panelBasligi").text, "Bu kitaptaki işaretlerin")
        compare(findChild(e, "panelBasligi").punto, 22)
        const metinler = ["Tümü · 5", "Vurgular · 3", "Notlar · 2", "Yer imleri · 1"]
        for (let i = 0; i < 4; ++i) {
            const s = findChild(e, "sekme_" + i)
            compare(s.text, metinler[i])
            compare(s.birincil, i === 0)
            compare(s.height, 34)
            compare(s.punto, 13)
            compare(s.yatayBosluk, 12)
        }
        const disa = findChild(e, "disaAktarDugmesi")
        const yeni = findChild(e, "yeniNotDugmesi")
        compare(disa.text, "Dışa aktar")
        verify(!disa.birincil)
        compare(disa.height, 44)
        compare(yeni.text, "Yeni not")
        verify(yeni.birincil)
        compare(yeni.agirlik, 700)
        compare(yeni.height, 44)
        compare(disa.width, yeni.width)
        verify(findChild(e, "geriDugmesi").visible)

        // Panel: flex 1 1 340px, en çok 400; dört sekme tek satırda (panel gerekirse genişler).
        const panel = findChild(e, "isaretPaneli")
        verify(panel.width >= 340 + (1440 - 56 - 340 - 560 - 24) / 1000 - 0.01)
        verify(panel.width <= 400)
        compare(panel.x, 28)
        tekSatir(e)
        compare(liste(e).count, 5)
        compare(liste(e).spacing, 10)

        // İlk kart: en yeni (ikinci not); yer, alıntı, not.
        tryCompare(kart(e, 0), "yer", "s. " + Sinama.basiliNo(sozler, 2, 1200) + " · bugün")
        compare(kart(e, 0).alinti, "\u200E“\u2068" + sade(Sinama.bolumMetni(sozler, 2, 1200, 1230)) + "\u2069”")
        verify(findChild(kart(e, 0), "kartNotu").visible)
        compare(findChild(kart(e, 0), "kartNotu").text, "Bu da ikinci not.")
        verify(!findChild(kart(e, 1), "kartNotu").visible)
        const once = new Date(Date.now() - 5 * gun)
        const bicim = once.getFullYear() === new Date().getFullYear() ? "d MMMM" : "d MMMM yyyy"
        tryCompare(kart(e, 4), "yer", "s. " + Sinama.basiliNo(sozler, 2, 400) + " · "
                   + once.toLocaleDateString(Qt.locale("tr_TR"), bicim))
        verify(kart(e, 0).secili)
        verify(!findChild(e, "bosYonlendirme").visible)

        // Sağda kâğıt: panelin üst kenarından başlar, düğme sırası altında, ikisi panelin altına dek; işaret
        // Tema.isaret dolgulu.
        const kagit = findChild(e, "baglamKagidi")
        tryVerify(() => kagit.visible && e.model.baglam.hazir)
        verify(kagit.width <= 720)
        const pk = panel.mapToItem(e, 0, 0), kk = kagit.mapToItem(e, 0, 0)
        compare(kk.y, pk.y)
        const sira = findChild(e, "kagitDugmeleri")
        const sk = sira.mapToItem(e, 0, 0)
        compare(sk.y, kk.y + kagit.height + 16)
        compare(sk.y + sira.height, pk.y + panel.height)
        // Yatayda ana alanın ortasında.
        fuzzyCompare(kk.x + kagit.width / 2, (pk.x + panel.width + 24 + 1440 - 28) / 2, 0.5)
        verify(e.model.baglam.metin.indexOf("background-color") >= 0)
        compare(findChild(e, "okumayaGitDugmesi").text, "Okumaya git")
        compare(findChild(e, "notDugmesi").text, "Notu düzenle")
        compare(findChild(e, "silDugmesi").text, "Sil")
        mouseClick(kart(e, 1))
        compare(e.model.secili, 1)
        compare(findChild(e, "notDugmesi").text, "Not ekle")
        verify(kart(e, 1).secili)
        verify(!kart(e, 0).secili)
    }

    function test_sekme_degisir() {
        tohumla()
        const e = ekranAc()
        mouseClick(findChild(e, "sekme_2"))
        compare(e.model.sekme, 2)
        verify(findChild(e, "sekme_2").birincil)
        verify(!findChild(e, "sekme_0").birincil)
        tryCompare(liste(e), "count", 2)
        verify(kart(e, 0).notlu && kart(e, 1).notlu)
        compare(e.model.secili, 0)

        mouseClick(findChild(e, "sekme_3"))
        tryCompare(liste(e), "count", 1)
        tryCompare(kart(e, 0), "alinti", Sinama.bolumBasligi(sozler, 2))
        verify(!findChild(e, "notDugmesi").visible)
        verify(findChild(e, "okumayaGitDugmesi").visible)
        verify(findChild(e, "silDugmesi").visible)

        mouseClick(findChild(e, "sekme_1"))
        tryCompare(liste(e), "count", 3)
        verify(!kart(e, 0).notlu)
        mouseClick(findChild(e, "sekme_0"))
        tryCompare(liste(e), "count", 5)

        // Klavye: ↓ seçer.
        liste(e).forceActiveFocus()
        keyClick(Qt.Key_Down)
        compare(e.model.secili, 1)
        keyClick(Qt.Key_Up)
        compare(e.model.secili, 0)
    }

    function test_satir_cift_tik_okumaya_gider() {
        tohumla()
        const e = ekranAc()
        tryVerify(() => e.model.git(0).ham === 1200)
        mouseDoubleClickSequence(kart(e, 0))
        tryCompare(yigin, "depth", 2)
        compare(yigin.currentItem.objectName, "kayitEkrani")
        compare(yigin.currentItem.kitap, sozler)
        compare(yigin.currentItem.hedef.bolum, 2)
        compare(yigin.currentItem.hedef.ham, 1200)
        compare(yigin.currentItem.hedef.uzunluk, 30)
        yigin.pop(null, StackView.Immediate)

        // Enter seçili satıra gider.
        mouseClick(kart(e, 1))
        keyClick(Qt.Key_Return)
        tryCompare(yigin, "depth", 2)
        compare(yigin.currentItem.hedef.ham, 1000)
        yigin.pop(null, StackView.Immediate)

        // Okumaya git: yer iminde uzunluk 0.
        mouseClick(findChild(e, "sekme_3"))
        tryCompare(liste(e), "count", 1)
        mouseClick(findChild(e, "okumayaGitDugmesi"))
        tryCompare(yigin, "depth", 2)
        compare(yigin.currentItem.hedef.ham, 1500)
        compare(yigin.currentItem.hedef.uzunluk, 0)
        yigin.clear()

        // Okuyucudan açıldıysa ona dönülür (Arama'daki gibi).
        const o = createTemporaryObject(sahteOkuyucu, sinama, { kitap: sozler })
        const e2 = ekranAc({ kitap: sozler, okuyucuEkrani: o }, true)
        compare(yigin.depth, 2)
        tryVerify(() => e2.model.git(0).ham === 1200)
        mouseClick(findChild(e2, "okumayaGitDugmesi"))
        tryCompare(yigin, "depth", 1)
        compare(o.gidilen, [sozler, 2, 1200, 30])
    }

    function test_kitap_secimi() {
        Varlik.kulliyatGerek(sinama)
        tohumla()
        Sinama.isaretYaz(mektubat, 1, 100, 130, "highlight", "Mektubat notu", 0)
        const e = ekranAc()
        const secim = findChild(e, "kitapSecimi")
        tryCompare(secim, "count", 2)
        tryCompare(findChild(e, "kitapAdi"), "text", "Sözler")
        const i = e.model.kitaplar.findIndex(k => k.kimlik === mektubat)
        verify(i >= 0)
        mouseClick(secim)
        tryVerify(() => secim.popup.opened)
        const popupListesi = secim.popup.contentItem
        tryVerify(() => popupListesi.itemAtIndex(i) !== null)
        mouseClick(popupListesi.itemAtIndex(i))
        tryCompare(e.model, "kitap", mektubat)
        tryCompare(liste(e), "count", 1)
        tryVerify(() => findChild(e, "kitapAdi").text.length > 0 && findChild(e, "kitapAdi").text !== "Sözler")
        compare(findChild(e, "sekme_2").text, "Notlar · 1")
        compare(kart(e, 0).not, "Mektubat notu")
    }

    // Eklenen kitabın adı `kitaplarim` kaydından; silinince son bilinen ad kalır (yeniden açılışta da), adı hiç
    // bilinmeyen kitap "Silinmiş kitap". Ham kimlik görünmez; bu cihazda olmayan kitap açılmaz, nedeni söylenir.
    function test_eklenen_kitabin_adi() {
        Varlik.kulliyatGerek(sinama)
        const eklenen = "u-b830f1d3c6061c7bceef78e4cd036205"
        const adi = (e, kimlik) => {
            const k = e.model.kitaplar.find(k => k.kimlik === kimlik)
            return k ? k.baslik : undefined
        }
        const hamYok = (e) => {
            verify(!e.model.kitapBasligi.startsWith("u-"), e.model.kitapBasligi)
            for (const k of e.model.kitaplar)
                verify(!k.baslik.startsWith("u-"), k.baslik)
        }
        tohumla()
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        Sinama.isaretYaz(eklenen, 1, 0, 10, "highlight", "Kitabımdaki not", 0)
        const e = ekranAc({ kitap: eklenen })
        tryCompare(findChild(e, "kitapAdi"), "text", "Örnek Kitap")
        tryVerify(() => adi(e, eklenen) === "Örnek Kitap" && adi(e, sozler) === "Sözler")
        hamYok(e)
        tryCompare(liste(e), "count", 1)
        mouseDoubleClickSequence(kart(e, 0))
        tryCompare(yigin, "depth", 2)   // hazır kitap açılır
        yigin.pop(null, StackView.Immediate)

        verify(Sinama.kitaplarimSil(eklenen))
        wait(0)
        hamYok(e)
        compare(findChild(e, "kitapAdi").text, "Örnek Kitap")
        compare(adi(e, eklenen), "Örnek Kitap")
        Bildirim.acik = false
        mouseDoubleClickSequence(kart(e, 0))
        compare(yigin.depth, 1)
        verify(Bildirim.acik)
        compare(Bildirim.metin, "Bu kitap silindi.")

        yigin.clear()
        verify(Sinama.yenidenBaslat())
        const e2 = ekranAc({ kitap: eklenen })
        tryCompare(findChild(e2, "kitapAdi"), "text", "Örnek Kitap")

        // Adı bu cihazda hiç görülmemiş kitap (notu başka cihazdan geldi); kitap dönüştürülüyorsa adı bellidir, açılmaz.
        yigin.clear()
        const baska = "u-435a4425b1fe4c9fa0a42dd99a1a8b20"
        const e3 = ekranAc({ kitap: baska })
        tryCompare(findChild(e3, "kitapAdi"), "text", "Silinmiş kitap")
        tryVerify(() => adi(e3, baska) === "Silinmiş kitap")
        verify(Sinama.kitaplarimTohumla(baska, "donusturuluyor", "yok"))
        tryVerify(() => findChild(e3, "kitapAdi").text !== "Silinmiş kitap")
        hamYok(e3)
    }

    function test_bos_metin() {
        Varlik.kulliyatGerek(sinama)
        const e = ekranAc({ kitap: "" })
        const bos = findChild(e, "bosMetin")
        tryCompare(bos, "text", "Henüz notun ya da vurgun yok")
        verify(bos.visible)
        verify(!findChild(e, "baglamKagidi").visible)
        // Sağ alan boş kalmaz: yönlendirme.
        const yon = findChild(e, "bosYonlendirme")
        verify(yon.visible)
        compare(findChild(yon, "bosBaslik").text, "İşaretlerin burada toplanır")
        compare(findChild(yon, "bosAciklama").text,
                "Okurken bir yeri seç; vurgula, altını çiz ya da not ekle. Yer\u00A0imleri de burada listelenir.")
        verify(findChild(e, "yeniNotDugmesi").kapali)
        verify(findChild(e, "disaAktarDugmesi").kapali)
        yigin.clear()

        Sinama.isaretYaz(mektubat, 1, 100, 130, "highlight", "", 0)
        const e2 = ekranAc({ kitap: sozler })
        tryCompare(findChild(e2, "bosMetin"), "text", "Bu kitapta henüz işaret yok")
        verify(findChild(e2, "bosMetin").visible)
        verify(findChild(e2, "bosYonlendirme").visible)
        // Bu kitapta işaret ve yer imi yok: dışa aktarılacak bir şey yok.
        verify(findChild(e2, "disaAktarDugmesi").kapali)
        // "Yer imleri" satır sonunda bölünmez.
        verify(findChild(e2, "bosAciklama").text.indexOf("Yer\u00A0imleri") >= 0)
        verify(!findChild(e2, "yeniNotDugmesi").kapali)
        compare(findChild(e2, "sekme_0").text, "Tümü · 0")
        yigin.clear()

        // Kitap verilmezse varsayılan: işaretli kitaplardan son okunan.
        Sinama.okundu(mektubat)
        const e3 = ekranAc({ kitap: "" })
        tryCompare(e3.model, "kitap", mektubat)
        tryCompare(liste(e3), "count", 1)
    }

    // Bölümde ilk Arapça parçanın [bas, son) aralığı (en az `en` karakter).
    function arapcaAralik(kitap, bolum, en) {
        Varlik.kulliyatGerek(sinama)
        const m = Sinama.bolumMetni(kitap, bolum, 0, 1000000)
        const r = /[\u0600-\u06FF][\u0600-\u06FF\u064B-\u065F\u0670\s،؛]+[\u0600-\u06FF\u064B-\u065F\u0670]/g
        let x
        while ((x = r.exec(m)) !== null)
            if (x[0].length >= en)
                return [x.index, x.index + x[0].length]
        return null
    }

    // İki basamaklı sayılarla da dört sekme tek satırda.
    function test_sekmeler_tek_satir() {
        Varlik.kulliyatGerek(sinama)
        for (let i = 0; i < 12; ++i)
            Sinama.isaretYaz(sozler, 2, 100 + 40 * i, 120 + 40 * i, "highlight", "", 1000 * i)
        for (let i = 0; i < 11; ++i)
            Sinama.isaretYaz(sozler, 3, 100 + 40 * i, 120 + 40 * i, "highlight", "not " + i, 1000 * i)
        for (let i = 0; i < 10; ++i)
            Sinama.yerImiYaz(sozler, 4, 100 + 200 * i, 1000 * i)
        const e = ekranAc()
        tryCompare(findChild(e, "sekme_3"), "text", "Yer imleri · 10")
        compare(findChild(e, "sekme_0").text, "Tümü · 23")
        waitForRendering(e)
        tekSatir(e)
        verify(findChild(e, "isaretPaneli").width <= 400)
    }

    // Arapça ve karışık alıntı: kartta ve not düzenleyicide satır soldan sağa (tırnaklar doğru uçlarda).
    function test_arapca_alinti_soldan_saga() {
        Varlik.kulliyatGerek(sinama)
        const a = arapcaAralik(sozler, 2, 40)
        verify(a)
        Sinama.isaretYaz(sozler, 2, a[0], a[1], "highlight", "Arapça not", 0)
        const e = ekranAc()
        tryVerify(() => liste(e).count === 1 && kart(e, 0).alinti.length > 0)
        const alinti = findChild(kart(e, 0), "kartAlintisi")
        verify(alinti.text.startsWith("\u200E“\u2068"))
        verify(alinti.text.endsWith("\u2069”"))
        compare(alinti.effectiveHorizontalAlignment, Text.AlignLeft)
        mouseClick(findChild(e, "notDugmesi"))
        const d = e.notDuzenleyici
        tryVerify(() => d.opened)
        const da = findChild(d.contentItem, "notAlintisi")
        verify(da.text.startsWith("\u200E“\u2068"))
        compare(da.effectiveHorizontalAlignment, Text.AlignLeft)
        d.close()
        tryVerify(() => !d.visible)
    }

    // Seçili kart en çok 10 satır; uzun bağlam kâğıdın içinde kayar, düğmeler pencerede kalır.
    function test_uzun_alinti() {
        // Büyük yazı: bağlam (≤ 1200 karakter) kâğıda sığmaz.
        const punto = Ayarlar.punto, satir = Ayarlar.satir
        Ayarlar.punto = 27
        Ayarlar.satir = 2.0
        try {
            uzunAlinti()
        } finally {
            Ayarlar.punto = punto
            Ayarlar.satir = satir
        }
    }
    function uzunAlinti() {
        Varlik.kulliyatGerek(sinama)
        Sinama.isaretYaz(sozler, 3, 300, 1100, "highlight", "Uzun not", 0)
        const e = ekranAc()
        tryCompare(liste(e), "count", 1)
        tryVerify(() => e.model.baglam.hazir)
        waitForRendering(e)
        const alinti = findChild(kart(e, 0), "kartAlintisi")
        verify(kart(e, 0).secili)
        compare(alinti.maximumLineCount, 10)
        verify(alinti.truncated)
        const kaydirma = findChild(e, "baglamKaydirma")
        tryVerify(() => kaydirma.interactive)
        const sira = findChild(e, "kagitDugmeleri")
        verify(sira.mapToItem(e, 0, sira.height).y <= e.height - 28 + 0.5)
        mouseClick(findChild(e, "okumayaGitDugmesi"))
        tryCompare(yigin, "depth", 2)
    }

    function test_yeni_not() {
        tohumla()
        const e = ekranAc()
        mouseClick(findChild(e, "sekme_1"))
        mouseClick(findChild(e, "yeniNotDugmesi"))
        const d = e.notDuzenleyici
        tryVerify(() => d.opened)
        compare(d.alinti, "")
        const alan = findChild(d.contentItem, "notMetni")
        tryVerify(() => alan.activeFocus)
        keyClick(Qt.Key_B)
        keyClick(Qt.Key_N)
        mouseClick(findChild(d.contentItem, "notKaydet"))
        tryVerify(() => !d.visible)
        tryCompare(e.model, "notlar", 3)
        // Vurgular'da görünmez: Tümü'ye geçilir, yeni not seçilir (bölüm 0'ın başı; kayıtlı konum yok).
        tryVerify(() => e.model.seciliSatir.not === "bn")
        compare(e.model.sekme, 0)
        compare(e.model.seciliSatir.tur, "section")
        tryCompare(kart(e, e.model.secili), "alinti", Sinama.bolumBasligi(sozler, 0))
    }

    function test_not_duzenle_ve_sil() {
        Varlik.kulliyatGerek(sinama)
        tohumla()
        const e = ekranAc()
        tryCompare(kart(e, 0), "not", "Bu da ikinci not.")
        mouseClick(findChild(e, "notDugmesi"))
        const d = e.notDuzenleyici
        tryVerify(() => d.opened)
        const alan = findChild(d.contentItem, "notMetni")
        compare(alan.yazi, "Bu da ikinci not.")
        compare(d.alinti, Sinama.bolumMetni(sozler, 2, 1200, 1230))
        alan.alan.text = "Düzeltildi."
        mouseClick(findChild(d.contentItem, "notKaydet"))
        tryVerify(() => !d.visible)
        tryCompare(kart(e, 0), "not", "Düzeltildi.")

        // Notlu renkli vurgu (AA15, P14): onayla yalnız notu gider, vurgu kalır.
        const anahtar = e.model.seciliSatir.anahtar
        mouseClick(findChild(e, "silDugmesi"))
        const onay = e.silPenceresi
        tryVerify(() => onay.opened)
        compare(onay.baslik, "Bu not silinsin mi?")
        compare(findChild(onay.contentItem, "silMetni").text, "Düzeltildi.")
        const kalir = findChild(onay.contentItem, "silVurguKalir")
        verify(kalir.visible)
        compare(kalir.text, "Vurgu kalır.")
        mouseClick(findChild(onay.contentItem, "silOnay"))
        tryVerify(() => !onay.visible)
        tryVerify(() => Sinama.isaretler(sozler).some((i) => i.anahtar === anahtar && i.not === ""), 5000)
        compare(e.model.tumu, 5)
        tryCompare(e.model.seciliSatir, "anahtar", anahtar)
        tryVerify(() => !e.model.seciliSatir.notlu)
        compare(findChild(e, "silDugmesi").Accessible.name, "Vurguyu sil")
        // Notu silinen vurgu artık notsuz: ikinci basışta onaysız gider.
        mouseClick(findChild(e, "silDugmesi"))
        tryCompare(e.model, "tumu", 4)
        verify(!onay.visible)
        // Notsuz vurgu: onaysız.
        compare(e.model.secili, 0)
        verify(!kart(e, 0).notlu)
        mouseClick(findChild(e, "silDugmesi"))
        tryCompare(e.model, "tumu", 3)
        verify(!onay.visible)
        // Yer imi: "Yer imi kaldırıldı".
        mouseClick(findChild(e, "sekme_3"))
        tryCompare(liste(e), "count", 1)
        mouseClick(findChild(e, "silDugmesi"))
        tryCompare(e.model, "yerImleri", 0)
        compare(Bildirim.metin, "Yer imi kaldırıldı")
    }

    // Dal düzeltmesi m3 (Aşama 2 Görev 1, Step 0c): silme sorusu açıkken başka cihaz oturumu devralırsa (kaydetmeyen kip)
    // Sil hiçbir şey silmez ve nedeni doğru söylenir: "Not bu arada değişti" değil, kaydetmeyen kipin metni.
    function test_kaydetmeyen_kipte_sil_dogru_bildirim() {
        tohumla()
        const e = ekranAc()
        try {
            tryCompare(kart(e, 0), "not", "Bu da ikinci not.")
            const anahtar = e.model.seciliSatir.anahtar
            mouseClick(findChild(e, "silDugmesi"))
            const onay = e.silPenceresi
            tryVerify(() => onay.opened)
            Sinama.oturumSur("kaydetmiyor", "Telefon")
            Bildirim.acik = false
            mouseClick(findChild(onay.contentItem, "silOnay"))
            tryVerify(() => !onay.visible)
            verify(Bildirim.acik)
            compare(Bildirim.metin, "Bu oturum kaydedilmiyor — Okur Telefon cihazında açık.")
            wait(200)
            verify(Sinama.isaretler(sozler).some((i) => i.anahtar === anahtar && i.not === "Bu da ikinci not."))
        } finally {
            Sinama.oturumSur("serbest", "")
        }
    }

    // AA15: metni boyamayan "Not al" kaydının notu silinince kayıt da gider (görünür vurgusu yok); pencere "Vurgu kalır"
    // demez.
    function test_not_al_kaydi_silinince_gider() {
        Varlik.kulliyatGerek(sinama)
        const anahtar = Sinama.notAl(sozler, 2, 300, 320, "Not al ile yazıldı.")
        const e = ekranAc()
        tryVerify(() => e.model.sayi === 1)
        e.model.secili = 0
        tryCompare(e.model.seciliSatir, "anahtar", anahtar)
        mouseClick(findChild(e, "silDugmesi"))
        const onay = e.silPenceresi
        tryVerify(() => onay.opened)
        compare(onay.baslik, "Bu not silinsin mi?")
        verify(!findChild(onay.contentItem, "silVurguKalir").visible)
        mouseClick(findChild(onay.contentItem, "silOnay"))
        tryVerify(() => !onay.visible)
        tryVerify(() => !Sinama.isaretler(sozler).some((i) => i.anahtar === anahtar), 5000)
        tryCompare(e.model, "tumu", 0)
    }

    // Görev 9 (§5.4, §7.9): Notlar'da düzenleme Defter'in yazım yolundan gider: düzenleyici notun biçimli hâlini (Defter'deki
    // düzenleme metni) açar, yazı alanı Defter'inkiyle aynı (NotAlani: "- " madde, `**kalın**`); kaydedilen metin Defter
    // modelinde aynen, kayda düz metni. Defter açılmaz.
    function test_duzenleme_defterdeki_notu_degistirir() {
        tohumla()
        const anahtar = ikinciNot()
        Sinama.defterNotuYaz(anahtar, "**Bu** da ikinci not.", false)
        const e = ekranAc()
        tryCompare(kart(e, 0), "not", "Bu da ikinci not.")
        compare(e.model.seciliSatir.anahtar, anahtar)
        mouseClick(findChild(e, "notDugmesi"))
        const d = e.notDuzenleyici
        tryVerify(() => d.opened)
        const alan = findChild(d.contentItem, "notMetni")
        compare(alan.yazi, "**Bu** da ikinci not.")   // biçimli hâli
        compare(alan.saltOkunur, false)
        tryVerify(() => alan.activeFocus)
        alan.alan.text = "- **Bu** da ikinci not.\n- ek"
        mouseClick(findChild(d.contentItem, "notKaydet"))
        tryVerify(() => !d.visible)
        tryCompare(kart(e, 0), "not", "Bu da ikinci not.\nek")
        // Defter modelinde aynı metin: ayrı bir Defter modeli (okuma ekranının paneli gibi) aynı düzenleme metnini görür.
        const defter = Qt.createQmlObject("import KelamOkur; DefterModeli {}", e)
        defter.kitapAyarla(sozler)
        tryVerify(() => defter.hazir, 10000)
        tryCompare(defter.notDurumu(anahtar), "metin", "- **Bu** da ikinci not.\n- ek")
        defter.destroy()
        verify(!findChild(yigin, "defterPaneli"))
    }

    // Salt okunur not (Okur'un gösteremediği biçim) Notlar'da da düzenlenmez: biçimiyle gösterilir, açıklaması altında,
    // Kaydet yok, Vazgeç "Kapat".
    function test_salt_okunur_not_duzenlenmez() {
        tohumla()
        Sinama.defterNotuYaz(ikinciNot(), "", true)
        const e = ekranAc()
        tryCompare(kart(e, 0), "not", "Bu da ikinci not.")
        mouseClick(findChild(e, "notDugmesi"))
        const d = e.notDuzenleyici
        tryVerify(() => d.opened)
        const alan = findChild(d.contentItem, "notMetni")
        verify(alan.saltOkunur)
        verify(findChild(d.contentItem, "saltOkunurAciklamasi").visible)
        verify(!findChild(d.contentItem, "notKaydet").visible)
        compare(findChild(d.contentItem, "notVazgec").text, "Kapat")
        mouseClick(findChild(d.contentItem, "notVazgec"))
        tryVerify(() => !d.visible)
        compare(kart(e, 0).not, "Bu da ikinci not.")
    }

    // Bütün yazısı silinen not (§7.3): "Bu not silinsin mi?" (Evet / Hayır). Hayır yazıyı geri getirir; Evet notu siler,
    // vurgu kalır.
    function test_bosaltilan_not_sorulur() {
        tohumla()
        const e = ekranAc()
        tryCompare(kart(e, 0), "not", "Bu da ikinci not.")
        const anahtar = e.model.seciliSatir.anahtar
        mouseClick(findChild(e, "notDugmesi"))
        const d = e.notDuzenleyici
        tryVerify(() => d.opened)
        const alan = findChild(d.contentItem, "notMetni")
        const soru = findChild(d.contentItem, "silmeSorusu")
        tryVerify(() => alan.activeFocus)
        alan.alan.selectAll()
        keyClick(Qt.Key_Delete)
        tryVerify(() => soru.visible, 3000)
        verify(findChild(d.contentItem, "notKaydet").kapali)
        compare(findChild(soru, "notuSil").text, "Evet")
        compare(findChild(soru, "silmektenVazgec").text, "Hayır")
        mouseClick(findChild(soru, "silmektenVazgec"))
        compare(alan.yazi, "Bu da ikinci not.")
        verify(!soru.visible)
        alan.alan.selectAll()
        keyClick(Qt.Key_Delete)
        tryVerify(() => soru.visible, 3000)
        mouseClick(findChild(soru, "notuSil"))
        tryVerify(() => !d.visible)
        tryVerify(() => Sinama.isaretler(sozler).some((i) => i.anahtar === anahtar && i.not === ""), 5000)
        const vurgu = Sinama.isaretler(sozler).find((i) => i.anahtar === anahtar)
        compare(vurgu.tur, "highlight")
        compare(vurgu.renk, "@highlight-slot:0:40")
    }

    // Düzeltme turu 1, I4: kitabı bu bilgisayarda olmayan not da düzenlenir (Defter'in yazım yolu kitap metnine gerekmez);
    // Defter modeli ilk düzenlemede kurulur, notlar okunurken düğme "Açılıyor…" der.
    function test_kitabi_olmayan_notun_duzenlenmesi() {
        const yok = "telefon:yok:kitap"
        const anahtar = Sinama.kitapsizNot(yok, "telefondaki söz", "Telefonda yazıldı.")
        const e = ekranAc({ kitap: yok })
        tryVerify(() => e.model.sayi === 1)
        e.model.secili = 0
        tryCompare(e.model.seciliSatir, "anahtar", anahtar)
        const dugme = findChild(e, "notDugmesi")
        compare(dugme.text, "Notu düzenle")
        mouseClick(dugme)
        const d = e.notDuzenleyici
        tryVerify(() => d.opened, 10000)
        verify(dugme.text === "Notu düzenle")   // açılınca meşgul yazısı kalkar
        const alan = findChild(d.contentItem, "notMetni")
        compare(alan.yazi, "Telefonda yazıldı.")
        alan.alan.text = "Masada **düzeltildi**."
        mouseClick(findChild(d.contentItem, "notKaydet"))
        tryVerify(() => !d.visible)
        tryVerify(() => Sinama.isaretler(yok).some((i) => i.anahtar === anahtar && i.not === "Masada düzeltildi."), 5000)
    }

    // Defter modeli Notlar açılırken kurulmaz (kitabı okumaz, Anytype'tan çekmez); ilk düzenlemede kurulur.
    function test_acilis_defter_modeli_kurmaz() {
        tohumla()
        const e = ekranAc()
        tryCompare(kart(e, 0), "not", "Bu da ikinci not.")
        const m = e.defterModeli
        compare(m.kitap, "")
        mouseClick(findChild(e, "notDugmesi"))
        compare(findChild(e, "notDugmesi").text, "Açılıyor…")
        tryVerify(() => e.notDuzenleyici.opened, 10000)
        compare(m.kitap, sozler)
        verify(!m.anytypeCek)
        e.notDuzenleyici.close()
        tryVerify(() => !e.notDuzenleyici.visible)
    }

    function test_disa_aktar() {
        tohumla()
        const e = ekranAc()
        tryCompare(findChild(e, "kitapAdi"), "text", "Sözler")
        mouseClick(findChild(e, "disaAktarDugmesi"))
        const p = e.disaAktarPenceresi
        tryVerify(() => p.visible)
        compare(p.fileMode, 2)   // FileDialog.SaveFile
        verify(decodeURIComponent(String(p.selectedFile)).endsWith("/Sözler-yer-imleri-ve-notlar.txt"),
               String(p.selectedFile))
        p.close()
        tryVerify(() => !p.visible)
        // Pencere ayrı bir pencere; offscreen platformu kapanınca ana pencereyi yeniden etkinleştirmez (masaüstü
        // pencere yöneticisi eder). Sonraki sınamalar odak beklediğinden elle etkinleştirilir.
        sinama.Window.window.requestActivate()
        tryVerify(() => { e.forceActiveFocus(); return e.activeFocus })

        const adres = Sinama.dosyaAdresi("cikti.txt")
        e.disaAktar(adres)
        tryCompare(Bildirim, "metin", "Dışa aktarıldı", 10000)
        const metin = Sinama.dosyaOku(adres)
        verify(metin.startsWith("【Vurgular：】\n"))
        verify(metin.indexOf("【Not】Bu da ikinci not.") >= 0)
        verify(metin.indexOf("【Kitap】Sözler") >= 0)

        Bildirim.acik = false
        ignoreWarning(/Dışa aktarma dosyası açılamadı/)
        e.disaAktar(Sinama.dosyaAdresi("yok/dosya.txt"))
        tryCompare(Bildirim, "metin", "Dışa aktarılamadı; yeniden dene.", 10000)
    }
}
