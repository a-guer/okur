import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import "varlik.js" as Varlik

// Arama ekranı (gerçek külliyat ve paylaşılan arama dizini; önbellek yapı dizininde): tuval ölçüleri, süzgeçler,
// soluk Notlarımda, panelle süzme, sonuca basınca okuyucu (kütüphaneden ve okuyucudan), uygulamada uyarısız açılış.
TestCase {
    id: sinama
    name: "AramaEkrani"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"

    StackView {
        id: yigin
        anchors.fill: parent
    }

    Component {
        id: altEkran
        Item { objectName: "altEkran" }
    }

    function init() {
        Ayarlar.punto = 20
        Ayarlar.satir = 1.8
        Ayarlar.kitapYazisi = 0
        Ayarlar.ciftSayfa = false
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
    }

    function cleanup() {
        yigin.clear()
    }

    function aramaAc(ozellikler) {
        Varlik.kulliyatGerek(sinama)
        Gezgin.kok(altEkran)
        Gezgin.ac("Arama", ozellikler)
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "aramaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.model.hazir, 600000)
        tryVerify(() => ekran.model.bosta() && !ekran.model.mesgul, 20000)
        tryVerify(() => !yigin.busy)
        return ekran
    }

    function test_tuval_duzeni() {
        const ekran = aramaAc({ sorgu: "hikmet" })
        const m = ekran.model
        verify(m.rowCount() > 0)
        verify(/^\d+ kitapta [\d.]+ sonuç/.test(findChild(ekran, "ozet").text), findChild(ekran, "ozet").text)
        const kutu = findChild(ekran, "aramaKutusu")
        compare(kutu.height, 56)
        compare(kutu.width, 796)
        compare(kutu.metin, "hikmet")
        verify(kutu.activeFocus || kutu.focus)
        const ozet = findChild(ekran, "ozet")
        compare(ozet.x, kutu.x + kutu.width + 14)
        // Üst çubuk: 24 + 56 + 14 + 34 + 18 + kenar
        for (const ad of ["suzgec_tumu", "suzgec_risale", "sapkasiz"]) {
            const d = findChild(ekran, ad)
            compare(d.height, 34)
        }
        verify(findChild(ekran, "suzgec_tumu").birincil)
        verify(!findChild(ekran, "suzgec_risale").birincil)
        verify(!findChild(ekran, "suzgec_bukitap").visible)
        // Soluk Notlarımda: 0.45, basınca bildirim.
        const notlar = findChild(ekran, "solukNotlarimda")
        compare(notlar.opacity, 0.45)
        compare(notlar.Accessible.name, "Notlarımda")
        mouseClick(notlar)
        compare(Bildirim.metin, "Sonraki sürümde")
        verify(Bildirim.acik)
        // Panel: x 32, y üst + 24, 240.5 px; satırlar 34 px, sayıya göre azalan.
        const panel = findChild(ekran, "kitaplarPaneli")
        verify(panel.visible)
        compare(panel.x, 32)
        fuzzyCompare(panel.width, 240.55, 0.1)
        // İçerik kadar: başlık 15 + 8 + satırlar (34, aralık 2) + iç boşluk; en çok pencere altına 24 kalana dek.
        const kitapListesi = findChild(ekran, "kitapListesi")
        compare(kitapListesi.height, Math.min(kitapListesi.contentHeight, 900 - panel.y - 24 - 34 - 15 - 8))
        verify(kitapListesi.height >= 34)
        compare(panel.y + panel.height <= 900 - 24, true)
        const k = m.kitaplar
        verify(k.length > 5)
        compare(k[0].kimlik, sozler)   // arama sırası (Karar 9a): Risale önce, Sözler başta
        compare(k[1].kimlik, "herkul:risale:mektubat")
        // Kartlar: ana sütunda, kitap adı vurgu, parçacık Literata 18 px satır 28.8, eşleşme işaretli.
        const liste = findChild(ekran, "sonucListesi")
        tryVerify(() => liste.itemAtIndex(0) !== null)
        const kart = findChild(liste.itemAtIndex(0), "sonucKarti")
        const p = kart.mapToItem(ekran, 0, 0)
        fuzzyCompare(p.x, 296.55, 0.1)
        compare(p.y, panel.y)
        fuzzyCompare(kart.width, 1440 - 32 - 296.55, 0.1)
        compare(findChild(kart, "kartKitap").color, Tema.vurgu)
        compare(findChild(kart, "kartYer").color, Tema.kagitSoluk)
        verify(/^ · s\. \d+$/.test(findChild(kart, "kartSayfa").text), findChild(kart, "kartSayfa").text)
        // Uzun bölüm başlığı kartı taşırmaz; sayfa numarası görünür kalır.
        for (let i = 0; i < 6; ++i) {
            const o = liste.itemAtIndex(i)
            if (!o) continue
            const ks = findChild(o, "kartSayfa")
            verify(ks.x + ks.width <= findChild(o, "sonucKarti").width - 2 * 22, "taşma: satır " + i)
        }
        const parcacik = findChild(kart, "parcacik")
        compare(parcacik.font.family, "Literata")
        compare(parcacik.font.pixelSize, 18)
        fuzzyCompare(parcacik.lineHeight, 28.8, 0.01)
        compare(parcacik.textFormat, Text.RichText)
        const renk = ekran.cssRengi(Tema.isaret)
        verify(parcacik.text.indexOf('<span style="background-color:' + renk + '">') >= 0, parcacik.text)
        const e = m.data(m.index(0, 0), 260)   // EslesmeRol
        verify(parcacik.text.indexOf(">" + e + "</span>") >= 0)
        compare(findChild(liste.itemAtIndex(0), "kartKitap").text, "Sözler")
        // Kaçış ve Arapça koşular Herkul Mushaf'la (1.3 ×), dipnot penceresiyle aynı kural.
        const h = ekran.parcacikHtml("a<b> بِسْمِ اللّٰهِ ", "x&y", "")
        verify(h.indexOf("a&lt;b&gt;") === 0, h)
        verify(h.indexOf("Shaikh Hamdullah Mushaf") > 0, h)
        verify(h.indexOf("font-size:23px") > 0, h)
        verify(h.indexOf(">x&amp;y</span>") > 0, h)
    }

    function test_suzgecler_ve_panel() {
        const ekran = aramaAc({ sorgu: "hikmet" })
        const m = ekran.model
        const toplam = m.toplam
        mouseClick(findChild(ekran, "suzgec_risale"))
        compare(m.kapsam, "risale")
        tryVerify(() => m.bosta() && !m.mesgul)
        verify(m.toplam < toplam)
        verify(findChild(ekran, "suzgec_risale").birincil)
        for (let i = 0; i < m.rowCount(); ++i)
            verify(m.kitaplar.every(k => k.kimlik.startsWith("herkul:risale:")))
        // Şapkasız da bul: aç/kapa.
        const s = findChild(ekran, "sapkasiz")
        mouseClick(s)
        verify(m.sapkasiz)
        verify(s.birincil)
        tryVerify(() => m.bosta() && !m.mesgul)
        mouseClick(s)
        verify(!m.sapkasiz)
        tryVerify(() => m.bosta() && !m.mesgul)
        // Panelde ilk kitap: o kitaba süzer, panel aynı kalır; yeniden basınca Risale'ye döner.
        const liste = findChild(ekran, "kitapListesi")
        const ilk = m.kitaplar[0]
        const satir = liste.itemAtIndex(0)
        mouseClick(satir)
        compare(m.kapsam, "kitap")
        compare(m.kitap, ilk.kimlik)
        tryVerify(() => m.bosta() && !m.mesgul)
        compare(m.toplam, ilk.sayi)
        compare(m.kitaplar[0].kimlik, ilk.kimlik)
        verify(satir.secili)
        mouseClick(liste.itemAtIndex(0))
        compare(m.kapsam, "risale")
        // Yazınca arar.
        const kutu = findChild(ekran, "aramaKutusu")
        kutu.forceActiveFocus()
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Backspace)
        keyClick(Qt.Key_Backspace)
        compare(m.sorgu, "hikm")
        tryVerify(() => m.bosta() && !m.mesgul)
        verify(m.toplam >= toplam / 10)
        keyClick(Qt.Key_Escape)
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "altEkran")
    }

    function test_kutuphaneden_sonuca_basinca_okuyucu_acilir() {
        const ekran = aramaAc({ sorgu: "Ey sersem nefsim, ne zaman uyanacaksın" })
        compare(ekran.model.rowCount(), 1)
        const liste = findChild(ekran, "sonucListesi")
        tryVerify(() => liste.itemAtIndex(0) !== null)
        mouseClick(findChild(liste.itemAtIndex(0), "sonucKarti"))
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const okuma = yigin.currentItem
        tryVerify(() => okuma.okuyucu.hazir && okuma.okuyucu.bolum === 17, 20000)
        compare(okuma.kitap, sozler)
        tryCompare(okuma.okuyucu, "basiliNo", 318, 20000)
        // Geri: arama sonuçlarına dönülür.
        Gezgin.geri()
        tryVerify(() => yigin.currentItem === ekran)
    }

    function test_okuyucudan_bu_kitap_ve_ayni_okuyucuya_donus() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.kok("Okuma", { kitap: sozler })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const okuma = yigin.currentItem
        tryVerify(() => okuma.okuyucu.hazir, 20000)
        tryVerify(() => !yigin.busy)
        okuma.forceActiveFocus()
        keySequence("Ctrl+F")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "aramaEkrani", 5000)
        const ekran = yigin.currentItem
        compare(ekran.kitap, sozler)
        compare(ekran.model.kapsam, "kitap")
        const bu = findChild(ekran, "suzgec_bukitap")
        verify(bu.visible)
        verify(bu.birincil)
        tryVerify(() => !yigin.busy)
        const kutu = findChild(ekran, "aramaKutusu")
        verify(kutu.activeFocus)
        keyClick("E")
        compare(kutu.metin, "E")
        kutu.metin = "Ey sersem nefsim, ne zaman uyanacaksın"   // QTest yalnız ASCII tuşlar
        keyClick(Qt.Key_Return)
        tryVerify(() => ekran.model.bosta() && !ekran.model.mesgul && ekran.model.rowCount() === 1, 20000)
        compare(ekran.model.toplam, 1)
        // Aşağı ok + Enter: aynı okuyucuya dönülür, konuma gidilir.
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Return)
        tryVerify(() => yigin.currentItem === okuma, 5000)
        compare(yigin.depth, 1)
        tryVerify(() => okuma.okuyucu.bolum === 17 && okuma.okuyucu.basiliNo === 318, 20000)
    }

    function test_uygulamada_uyarisiz() {
        Varlik.kulliyatGerek(sinama)
        failOnWarning(/.*/)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            // Kütüphanenin arama alanından: Enter → arama ekranı sorguyla.
            tryVerify(() => Gezgin.yigin.currentItem && Gezgin.yigin.currentItem.objectName === "kutuphaneEkrani", 5000)
            const kutuphane = Gezgin.yigin.currentItem
            const alan = findChild(kutuphane, "kutuphaneAramasi")
            alan.metin = "hikmet"
            alan.kabul(alan.metin)
            tryVerify(() => Gezgin.yigin.currentItem.objectName === "aramaEkrani", 5000)
            const ekran = Gezgin.yigin.currentItem
            tryVerify(() => ekran.model.hazir && ekran.model.bosta() && ekran.model.rowCount() > 0, 600000)
            tryVerify(() => !Gezgin.yigin.busy)
            // Üst çubuk 147 px (24 + 56 + 14 + 34 + 18 + 1), içerik 24 altında; panel ve kartlar camlı.
            const panel = findChild(ekran, "kitaplarPaneli")
            compare(panel.y, 171)
            verify(findChild(panel, "cam").visible)
            const liste = findChild(ekran, "sonucListesi")
            tryVerify(() => liste.itemAtIndex(0) !== null)
            const kart = findChild(liste.itemAtIndex(0), "sonucKarti")
            compare(kart.mapToItem(ekran, 0, 0).y, 171)
            verify(!findChild(kart, "cam").visible)   // sonuç kartı düz kâğıt: arkasında bulanıklık yok
            Gezgin.geri()
        } finally {
            pencere.destroy()
            Gezgin.yigin = yigin
        }
    }
}
