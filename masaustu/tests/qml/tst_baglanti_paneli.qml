import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama

// Son düzenleme paneli (MD9, tasarım eki §9; Görev 7): Kütüphane'nin "Bağlantıdan ekle" paneli gerçek BaglantiVekili'yle
// (sayfa sahte indiriciden, önizleme sahte sunucudan; ağ yok; yardimci/qml_kitap_main.cpp). Aşamalar, klavye ve odak,
// çıkar/geri al, düzenleme ve açık taslak (I2), Ekle/Vazgeç, hata, ekran okuyucu adları ve duyuruları, üç okuma teması,
// dar pencere, metin kaçışı (Ruling B6), biçim aralıkları, çözülemeyen resim (Ruling B28), kitap onayı.
TestCase {
    id: sinama
    name: "BaglantiPaneli"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property var m: KitapVekili.metinler
    property int ilkOkumaTemasi: -1
    property int ilkTemaKipi: 2

    StackView {
        id: yigin
        anchors.fill: parent
    }
    SignalSpy { id: duyurular; signalName: "duyuruYapildi" }

    // Tek parça (paneli olmadan; QML güvenlik kuralları için elle verilen satırlar).
    Component {
        id: tekParca
        OnizlemeParcasi {
            width: 600
        }
    }

    function init() {
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        Bildirim.metin = ""
        ilkOkumaTemasi = Ayarlar.okumaTemasi
        ilkTemaKipi = Ayarlar.temaKipi
        yigin.clear()
        duyurular.clear()
    }
    function cleanup() {
        Sinama.baglantiGec("hepsi", 1000)
        BaglantiVekili.vazgec()
        Ayarlar.okumaTemasi = ilkOkumaTemasi
        Ayarlar.temaKipi = ilkTemaKipi
        sinama.width = 1440
        sinama.height = 900
        yigin.clear()
    }

    // ---- önizleme sonucu kurucuları (sunucunun sözleşmesi, sürüm 1) ----

    function metinBlogu(id, icerik, ek) {
        const b = { id: id, type: "paragraph", alignment: "justify",
                    content: typeof icerik === "string" ? [{ type: "text", text: icerik }] : icerik }
        return Object.assign(b, ek || {})
    }
    function parca(kimlik, tur, md, bloklar) {
        return { kimlik: kimlik, tur: tur, md: md, bloklar: bloklar, liste_bas: false, liste_son: false }
    }
    function paragraf(k, metin) { return parca(k, "paragraf", metin, [metinBlogu(k + "_0", metin)]) }
    function baslikParcasi(k, metin, duzey) {
        return parca(k, "baslik", "#".repeat(duzey) + " " + metin,
                     [{ id: k + "_0", type: "heading", depth: duzey, alignment: "justify",
                        content: [{ type: "text", text: metin }] }])
    }
    function resimParcasi(k, asset, alt) {
        return parca(k, "resim", "![" + alt + "](assets/" + asset + ")",
                     [{ id: k + "_0", type: "image", asset: asset, width: 0, height: 0, alt: alt }])
    }
    function sonuc(parcalar, resimler) {
        return { surum: 1, baslik: "Kuşların Göç Yolları", yazar: "Ayşe Yılmaz", taban: "", parcalar: parcalar,
                 resimler: resimler || [] }
    }
    // İki paragraf, ikinci düzey başlık, üç resim (r1–r3): 6 parça.
    function ornekSonuc() {
        return sonuc([paragraf("p1", "Her sonbahar milyonlarca kuş güneye doğru yola çıkar."),
                      baslikParcasi("p2", "Yol bulma", 2),
                      paragraf("p3", "Kuşlar güneşi, yıldızları ve yerin manyetik alanını kullanır."),
                      resimParcasi("p4", "r1", "Göç haritası"),
                      resimParcasi("p5", "r2", "Leylek sürüsü"),
                      resimParcasi("p6", "r3", "Turna")],
                     [{ kimlik: "r1", kaynak: "https://ornek.test/r1.png", alt: "Göç haritası" },
                      { kimlik: "r2", kaynak: "https://ornek.test/r2.png", alt: "Leylek sürüsü" },
                      { kimlik: "r3", kaynak: "https://ornek.test/r3.png", alt: "Turna" }])
    }

    // ---- panel ----

    function kutuphaneAc(onayli) {
        verify(Sinama.kitapSifirla(true, onayli === undefined ? true : onayli))
        Gezgin.kok("Kutuphane")
        tryVerify(() => findChild(yigin, "kutuphaneEkrani") !== null, 5000)
        const e = findChild(yigin, "kutuphaneEkrani")
        tryVerify(() => e.model.yuklendi, 10000)
        waitForRendering(e)
        duyurular.target = e.baglantiPaneli
        return e
    }
    function panelAc(ayar, onayli) {
        const e = kutuphaneAc(onayli)
        Sinama.baglantiKur(ayar)
        e.baglantiAc("https://ornek.test/yazi")
        const p = e.baglantiPaneli
        tryVerify(() => p.opened && p.opacity === 1)
        return p
    }
    // Hazır ve resimler bitti (Ekle etkin).
    function hazirPanel(ayar) {
        const p = panelAc(ayar || { sonuc: ornekSonuc() })
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        tryVerify(() => BaglantiVekili.asamaMetni === "", 5000)   // resimler bitti
        tryVerify(() => oge(p, "parcaListesi").count === BaglantiVekili.parcalar.rowCount())
        mouseMove(sinama, 2, 2)   // fare bir parçanın üstünde kalmasın (simge düğmeleri üstüne gelince görünür)
        waitForRendering(p.contentItem)
        return p
    }
    function oge(p, ad) { return findChild(p.contentItem, ad) }
    function parcaOgesi(p, i) {
        const l = oge(p, "parcaListesi")
        l.positionViewAtIndex(i, ListView.Contain)
        l.forceLayout()
        return l.itemAtIndex(i)
    }
    function parcaAlt(p, i, ad) { return findChild(parcaOgesi(p, i), ad) }
    function sonDuyuru() { return duyurular.count > 0 ? duyurular.signalArguments[duyurular.count - 1][0] : "" }
    function duyuruVar(metin) {
        for (let i = 0; i < duyurular.count; ++i)
            if (duyurular.signalArguments[i][0] === metin)
                return true
        return false
    }
    // İlk parçaya klavyeyle gelinir (başlık → yazar → ilk parça).
    function ilkParcayaGel(p) {
        tryVerify(() => oge(p, "baslikAlani").activeFocus)
        keyClick(Qt.Key_Tab)
        keyClick(Qt.Key_Tab)
        tryVerify(() => parcaOgesi(p, 0).activeFocus)
    }

    // WCAG göreli parlaklık ve karşıtlık.
    function parlaklik(c) {
        const d = (v) => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * d(c.r) + 0.7152 * d(c.g) + 0.0722 * d(c.b)
    }
    function karsitlik(a, b) {
        const x = parlaklik(a), y = parlaklik(b)
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
    }

    // ---- sınamalar ----

    function test_acilis_ve_asamalar() {
        const e = kutuphaneAc()
        Sinama.baglantiKur({ sonuc: ornekSonuc(), tut: ["sayfa", "onizleme", "resim"] })
        e.baglantiAc("https://ornek.test/yazi")
        const p = e.baglantiPaneli
        tryVerify(() => p.opened)
        compare(p.objectName, "baglantiPaneli")
        const asama = oge(p, "asamaSatiri")
        const ekle = oge(p, "ekleDugmesi")
        tryCompare(asama, "text", m.SAYFA_INDIRILIYOR)
        verify(asama.visible)
        verify(!ekle.enabled)
        verify(oge(p, "yukleniyorGorunumu").visible)
        verify(!oge(p, "parcaListesi").visible)
        tryVerify(() => duyuruVar(m.SAYFA_INDIRILIYOR))
        compare(Sinama.baglantiKayit().sayfalar, ["https://ornek.test/yazi"])

        Sinama.baglantiGec("sayfa", 1)
        tryCompare(asama, "text", m.YAZI_AYIKLANIYOR)
        verify(!ekle.enabled)
        tryVerify(() => duyuruVar(m.YAZI_AYIKLANIYOR))

        Sinama.baglantiGec("onizleme", 1)
        tryCompare(BaglantiVekili, "durum", "hazir")
        const liste = oge(p, "parcaListesi")
        tryVerify(() => liste.visible && liste.count === 6)
        compare(asama.text, m.RESIMLER_INDIRILIYOR.replace("%1", "0/3"))
        const cubuk = oge(p, "resimIlerlemesi")
        verify(cubuk.visible)
        verify(!ekle.enabled)
        // Hazır olunca bir kez: başlık ve bilgi satırı.
        tryVerify(() => duyuruVar(m.DUZENLEME_BASLIK + ". " + BaglantiVekili.bilgiSatiri))

        Sinama.baglantiGec("resim", 1)
        tryCompare(asama, "text", m.RESIMLER_INDIRILIYOR.replace("%1", "1/3"))
        compare(cubuk.deger, 1 / 3)
        compare(cubuk.ad, asama.text)   // ilerleme çubuğunun değeri okunur
        verify(!ekle.enabled, "Ekle resimler bitmeden kapalı")
        // Sayaç her resimde duyurulmaz.
        verify(!duyuruVar(m.RESIMLER_INDIRILIYOR.replace("%1", "1/3")))

        Sinama.baglantiGec("resim", 2)
        tryVerify(() => ekle.enabled)
        compare(asama.text, "")
        verify(!cubuk.visible)
        // Resimler bitince bir kez bilgi satırı.
        tryVerify(() => sonDuyuru() === BaglantiVekili.bilgiSatiri)
        compare(oge(p, "bilgiSatiri").text, BaglantiVekili.bilgiSatiri)
        compare(oge(p, "panelBasligi").text, m.DUZENLEME_BASLIK)
    }

    function test_odak_ve_tab_sirasi() {
        const p = hazirPanel()
        const baslik = oge(p, "baslikAlani"), yazar = oge(p, "yazarAlani")
        const vazgec = oge(p, "vazgecDugmesi"), ekle = oge(p, "ekleDugmesi")
        tryVerify(() => baslik.activeFocus)
        compare(baslik.text, "Kuşların Göç Yolları")
        compare(yazar.text, "Ayşe Yılmaz")
        compare(baslik.Accessible.name, m.BASLIK_ETIKETI)
        compare(yazar.Accessible.name, m.YAZAR_ETIKETI)
        keyClick(Qt.Key_Tab)
        verify(yazar.activeFocus, "Tab → yazar")
        for (let i = 0; i < 6; ++i) {
            keyClick(Qt.Key_Tab)
            const o = parcaOgesi(p, i)
            verify(o.activeFocus, "Tab → parça " + i)
            verify(findChild(o, "odakHalkasi").visible, "odak halkası " + i)
        }
        keyClick(Qt.Key_Tab)
        verify(vazgec.activeFocus, "son parçadan Tab → Vazgeç")
        keyClick(Qt.Key_Tab)
        verify(ekle.activeFocus, "Tab → Ekle")
        verify(ekle.visualFocus)
        keyClick(Qt.Key_Tab)
        verify(baslik.activeFocus, "Ekle'den Tab → başlık (panelde döner)")
        keyClick(Qt.Key_Backtab)
        verify(ekle.activeFocus)
        keyClick(Qt.Key_Backtab)
        verify(vazgec.activeFocus)
        keyClick(Qt.Key_Backtab)
        verify(parcaOgesi(p, 5).activeFocus, "Vazgeç'ten Shift+Tab → son parça")
        // Parçada ↑/↓ önceki/sonraki.
        keyClick(Qt.Key_Up)
        verify(parcaOgesi(p, 4).activeFocus)
        keyClick(Qt.Key_Up)
        keyClick(Qt.Key_Up)
        keyClick(Qt.Key_Up)
        keyClick(Qt.Key_Up)
        verify(parcaOgesi(p, 0).activeFocus)
        keyClick(Qt.Key_Up)
        verify(parcaOgesi(p, 0).activeFocus, "ilk parçada ↑ yerinde")
        keyClick(Qt.Key_Down)
        verify(parcaOgesi(p, 1).activeFocus)
        keyClick(Qt.Key_Backtab)
        keyClick(Qt.Key_Backtab)
        verify(yazar.activeFocus, "ilk parçadan Shift+Tab → yazar")
        // Simge düğmeleri odaktaki parçada görünür; sekme durağı değildir.
        keyClick(Qt.Key_Tab)
        const ilk = parcaOgesi(p, 0)
        verify(findChild(ilk, "duzenleDugmesi").visible)
        verify(findChild(ilk, "cikarDugmesi").visible)
        verify(!findChild(parcaOgesi(p, 2), "duzenleDugmesi").visible)
    }

    function test_klavye_cikar_geri_al() {
        const p = hazirPanel()
        ilkParcayaGel(p)
        duyurular.clear()
        keyClick(Qt.Key_Delete)
        tryCompare(parcaOgesi(p, 0), "durum", "cikarildi")
        verify(parcaAlt(p, 0, "cikarildiSeridi").visible)
        compare(parcaAlt(p, 0, "cikarildiYazisi").text, m.CIKARILDI)
        compare(sonDuyuru(), m.CIKARILDI)
        const geriAl = parcaAlt(p, 0, "geriAlDugmesi")
        compare(geriAl.text, m.GERI_AL)
        tryVerify(() => geriAl.activeFocus, 2000)
        verify(geriAl.visualFocus)
        verify(BaglantiVekili.degisti)
        // Şerit daralır (150 ms), yerleşim zıplamaz: tek satırlık şerit.
        tryCompare(parcaOgesi(p, 0), "height", 52, 1000)
        // Ctrl+Z son çıkarmayı geri alır; geri gelen parçanın adı duyurulur.
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        tryCompare(parcaOgesi(p, 0), "durum", "normal")
        compare(sonDuyuru(), parcaOgesi(p, 0).Accessible.name)
        tryVerify(() => parcaOgesi(p, 0).activeFocus)
        // Backspace de çıkarır; şeritteki Geri al yalnız o parçayı geri koyar.
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Backspace)
        tryCompare(parcaOgesi(p, 1), "durum", "cikarildi")
        keyClick(Qt.Key_Down)   // şeritten sonraki parçaya
        verify(parcaOgesi(p, 2).activeFocus)
        keyClick(Qt.Key_Delete)
        tryCompare(parcaOgesi(p, 2), "durum", "cikarildi")
        const ilkSerit = parcaAlt(p, 1, "geriAlDugmesi")
        ilkSerit.forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryCompare(parcaOgesi(p, 1), "durum", "normal")
        compare(parcaOgesi(p, 2).durum, "cikarildi")
        // Çıkarılmış parçaya ekran okuyucu adı: "Çıkarıldı: <ad>".
        verify(parcaOgesi(p, 2).Accessible.name.startsWith(m.CIKARILDI + ": "))
    }

    function test_duzenle() {
        const p = hazirPanel()
        Sinama.baglantiGec("hepsi", 0)
        ilkParcayaGel(p)
        const ilkMd = parcaOgesi(p, 0).md
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu && kutu.visible && kutu.activeFocus)
        compare(kutu.text, ilkMd)
        compare(kutu.textFormat, TextEdit.PlainText)
        verify(kutu.Accessible.name.startsWith(m.PARCAYI_DUZENLE + ": "))
        verify(!oge(p, "ekleDugmesi").enabled, "açık taslakta Ekle kapalı")
        // Esc değişmemiş taslağı kapatır.
        keyClick(Qt.Key_Escape)
        tryVerify(() => !parcaAlt(p, 0, "duzenlemeKutusu").visible)
        verify(p.opened)
        compare(parcaOgesi(p, 0).md, ilkMd)
        compare(Sinama.baglantiKayit().mdIstekleri, 0)
        tryVerify(() => parcaOgesi(p, 0).activeFocus)
        tryVerify(() => oge(p, "ekleDugmesi").enabled)
        // Yazılmış taslakta Esc sorar (I2); Düzenlemeye dön taslağı korur.
        keyClick(Qt.Key_Return)   // Enter da düzenler
        const kutu2 = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu2.activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_Space)
        keyClick(Qt.Key_A)
        keyClick(Qt.Key_Escape)
        tryVerify(() => p.atOnayi.opened)
        compare(p.atOnayi.baslik, m.DEGISIKLIKLER_ATILSIN_MI)
        mouseClick(findChild(p.atOnayi.contentItem, "duzenlemeyeDonDugmesi"))
        tryVerify(() => !p.atOnayi.visible)
        verify(p.opened)
        compare(parcaAlt(p, 0, "duzenlemeKutusu").text, ilkMd + " a")
        // Ctrl+Enter onaylar: parcaDuzenle, yanıt gelene dek "Güncelleniyor…".
        Sinama.baglantiKur({ sonuc: ornekSonuc(), tut: ["md"] })
        parcaAlt(p, 0, "duzenlemeKutusu").forceActiveFocus()
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        tryVerify(() => Sinama.baglantiKayit().mdIstekleri === 1)
        compare(Sinama.baglantiKayit().sonMd[0].md, ilkMd + " a")
        tryCompare(parcaOgesi(p, 0), "durum", "guncelleniyor")
        const g = parcaAlt(p, 0, "guncelleniyorSatiri")
        verify(g.visible)
        compare(g.text, m.GUNCELLENIYOR)
        verify(!oge(p, "ekleDugmesi").enabled)
        Sinama.baglantiGec("md", 1)
        tryCompare(parcaOgesi(p, 0), "durum", "normal")
        compare(parcaAlt(p, 0, "satirMetni_0").text, ilkMd + " a")
        verify(BaglantiVekili.degisti)
        // Boş bırakılıp Tamam'lanan parça çıkarılır (geri alınabilir).
        tryVerify(() => parcaOgesi(p, 0).activeFocus)
        keyClick(Qt.Key_F2)
        const kutu3 = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu3.activeFocus)
        kutu3.selectAll()
        keyClick(Qt.Key_Delete)
        compare(kutu3.text, "")
        // Tamam parçanın sınırları içinde (yerleşim tamam; yoksa tık alttaki parçaya düşer).
        tryVerify(() => {
            const d = parcaOgesi(p, 0), t = findChild(d, "tamamDugmesi")
            return t.mapToItem(d, 0, 0).y + t.height <= d.height
        })
        mouseClick(parcaAlt(p, 0, "tamamDugmesi"))
        tryCompare(parcaOgesi(p, 0), "durum", "cikarildi")
        compare(sonDuyuru(), m.CIKARILDI)
    }

    function test_ekle_kisayolu() {
        const p = hazirPanel()
        ilkParcayaGel(p)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        tryVerify(() => !p.visible)
        tryVerify(() => Sinama.baglantiKayit().paketler.length === 1)
        verify(String(Sinama.baglantiKayit().paketler[0]).endsWith("Kuşların Göç Yolları.textpack"))
        verify(Bildirim.acik)
        compare(Bildirim.metin, m.EKLENIYOR_BILDIRIMI)
        compare(BaglantiVekili.durum, "bos")
    }

    function test_ekle_dugmesi_ve_baslik() {
        const p = hazirPanel()
        const baslik = oge(p, "baslikAlani")
        tryVerify(() => baslik.activeFocus)
        baslik.selectAll()
        keyClick(Qt.Key_Delete)
        compare(baslik.placeholderText, m.ADSIZ_YAZI)
        keyClick(Qt.Key_G)
        compare(BaglantiVekili.baslik, "g")
        verify(BaglantiVekili.degisti)
        // Ekle basılınca panel kapanır (düğmede ilerleme, sonra bildirim).
        mouseClick(oge(p, "ekleDugmesi"))
        tryVerify(() => !p.visible)
        tryVerify(() => Sinama.baglantiKayit().paketler.length === 1)
        verify(String(Sinama.baglantiKayit().paketler[0]).endsWith("/g.textpack"))
        compare(Bildirim.metin, m.EKLENIYOR_BILDIRIMI)
    }

    function test_vazgec_onayi() {
        // Değişiklik yokken Esc doğrudan kapatır; önizleme sunucudan silinir.
        let p = hazirPanel()
        tryVerify(() => oge(p, "baslikAlani").activeFocus)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !p.visible)
        compare(BaglantiVekili.durum, "bos")
        tryVerify(() => Sinama.baglantiKayit().silinenler.length === 1)
        compare(Sinama.baglantiKayit().paketler.length, 0)
        // Bir parça çıkarılmışken Esc sorar.
        p = hazirPanel()
        ilkParcayaGel(p)
        keyClick(Qt.Key_Delete)
        tryCompare(parcaOgesi(p, 0), "durum", "cikarildi")
        keyClick(Qt.Key_Escape)
        tryVerify(() => p.atOnayi.opened)
        compare(p.atOnayi.baslik, m.DEGISIKLIKLER_ATILSIN_MI)
        const don = findChild(p.atOnayi.contentItem, "duzenlemeyeDonDugmesi")
        const at = findChild(p.atOnayi.contentItem, "atDugmesi")
        compare(don.text, m.DUZENLEMEYE_DON)
        compare(at.text, m.AT)
        tryVerify(() => don.activeFocus, 2000, "güvenli seçenek odakta")
        mouseClick(don)
        tryVerify(() => !p.atOnayi.visible)
        verify(p.opened)
        compare(BaglantiVekili.durum, "hazir")
        // Vazgeç düğmesi de sorar; At kapatır.
        mouseClick(oge(p, "vazgecDugmesi"))
        tryVerify(() => p.atOnayi.opened)
        mouseClick(at)
        tryVerify(() => !p.visible)
        compare(BaglantiVekili.durum, "bos")
        compare(Sinama.baglantiKayit().paketler.length, 0)
        // Açık (değişmemiş) taslak varken Vazgeç sorar (I2).
        p = hazirPanel()
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        tryVerify(() => parcaAlt(p, 0, "duzenlemeKutusu").activeFocus)
        mouseClick(oge(p, "vazgecDugmesi"))
        tryVerify(() => p.atOnayi.opened)
        mouseClick(findChild(p.atOnayi.contentItem, "atDugmesi"))
        tryVerify(() => !p.visible)
        // Yüklenirken Vazgeç sormadan iptal eder.
        p = panelAc({ sonuc: ornekSonuc(), tut: ["sayfa"] })
        tryCompare(oge(p, "asamaSatiri"), "text", m.SAYFA_INDIRILIYOR)
        tryVerify(() => oge(p, "vazgecDugmesi").activeFocus)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !p.visible)
        compare(BaglantiVekili.durum, "bos")
    }

    function test_erisilebilir_adlar() {
        const uzun = "Ç".repeat(70) + " ğ".repeat(20)
        const p = hazirPanel({
            sonuc: sonuc([paragraf("p1", "Göç eden kuşlar"), baslikParcasi("p2", "Yol bulma", 2),
                          resimParcasi("p3", "r1", "Göç haritası"), paragraf("p4", uzun)],
                         [{ kimlik: "r1", kaynak: "https://ornek.test/r1.png", alt: "Göç haritası" }]),
            resimler: { "https://ornek.test/r1.png": "hata" }
        })
        compare(parcaOgesi(p, 0).Accessible.name, "Paragraf: Göç eden kuşlar")
        compare(parcaOgesi(p, 1).Accessible.name, "Başlık, düzey 2: Yol bulma")
        compare(parcaOgesi(p, 2).Accessible.name, "Resim alınamadı: Göç haritası")
        // 80 kod noktası + "…" (B27).
        compare(parcaOgesi(p, 3).Accessible.name, "Paragraf: " + uzun.slice(0, 80) + "…")
        compare(parcaAlt(p, 0, "duzenleDugmesi").Accessible.name, m.PARCAYI_DUZENLE)
        compare(parcaAlt(p, 0, "cikarDugmesi").Accessible.name, m.PARCAYI_CIKAR)
        // Alınamayan resim: rozet ve soluk alt metin; üstte toplam satırı.
        compare(parcaAlt(p, 2, "resimRozeti").visible, true)
        compare(parcaAlt(p, 2, "resimRozetiYazisi").text, m.RESIM_ALINAMADI)
        compare(parcaAlt(p, 2, "resimAltMetni").text, "Göç haritası")
        compare(oge(p, "alinamayanSatiri").text, m.RESIMLER_ALINAMADI.replace("%1", "1"))
        verify(oge(p, "alinamayanSatiri").visible)
    }

    function test_cozulemeyen_resim() {
        // Başlığı geçerli, gövdesi bozuk resim: akış "hazır" sayar, panel çözemez → resimAlinamadi (Ruling B28).
        ignoreWarning(new RegExp("Error decoding: file:.*/r1: Unable to read image data"))
        const p = hazirPanel({
            sonuc: sonuc([paragraf("p1", "Kuşlar"), resimParcasi("p2", "r1", "Leylek")],
                         [{ kimlik: "r1", kaynak: "https://ornek.test/r1.png", alt: "Leylek" }]),
            resimler: { "https://ornek.test/r1.png": "bozuk:40x30" }
        })
        tryCompare(BaglantiVekili, "alinamayanResim", 1, 5000)
        tryVerify(() => parcaOgesi(p, 1).Accessible.name === "Resim alınamadı: Leylek")
        verify(parcaAlt(p, 1, "resimRozeti").visible)
        verify(!BaglantiVekili.degisti, "kullanıcı değişikliği sayılmaz")
        // Çözülen resim: iskelet kalkar, resim görünür.
        const p2 = hazirPanel({
            sonuc: sonuc([resimParcasi("p1", "r1", "Turna")],
                         [{ kimlik: "r1", kaynak: "https://ornek.test/r1.png", alt: "Turna" }]),
            resimler: { "https://ornek.test/r1.png": "png:40x30" }
        })
        const g = parcaAlt(p2, 0, "resimGorseli")
        tryCompare(g, "status", Image.Ready)
        verify(String(g.source).startsWith("file:"))
        compare(g.width, 40)   // büyütülmez (okuyucunun resimBoyutu)
        verify(!parcaAlt(p2, 0, "resimIskeleti").visible)
        compare(parcaOgesi(p2, 0).Accessible.name, "Resim: Turna")
    }

    function test_uc_tema() {
        const p = hazirPanel({
            sonuc: sonuc([paragraf("p1", "Göç eden kuşlar"), baslikParcasi("p2", "Yol", 2)])
        })
        for (let t = 0; t < 3; ++t) {
            Ayarlar.okumaTemasi = t
            compare(Tema.okumaTemasi, t)
            waitForRendering(p.contentItem)
            const kagit = oge(p, "onizlemeKagidi")
            compare(kagit.color, Tema.okuyucu.yuzey)
            const metin = parcaAlt(p, 0, "satirMetni_0")
            compare(metin.color, Tema.okuyucu.govde)
            compare(metin.font.family, Tema.govdeAilesi)
            compare(metin.font.pixelSize, Ayarlar.punto)
            verify(karsitlik(metin.color, kagit.color) >= 4.5, "tema " + t + " gövde " + karsitlik(metin.color, kagit.color))
            const b = parcaAlt(p, 1, "satirMetni_0")
            verify(karsitlik(b.color, kagit.color) >= 4.5, "tema " + t + " başlık")
            // Odak halkası kâğıt üstünde ≥ 3:1.
            const halka = parcaAlt(p, 0, "odakHalkasi")
            verify(karsitlik(halka.border.color, kagit.color) >= 3, "tema " + t + " halka")
            // Çerçeve yazıları (cam üstünde) ≥ 4.5; bilgi satırı soluk ≥ 4.5.
            verify(karsitlik(oge(p, "bilgiSatiri").color, Tema.yuzey) >= 4.5, "tema " + t + " bilgi")
        }
    }

    // Görev 7 M12: altyazı (0.85 P, normal metin) kâğıtta ve üstüne gelme zemininde ≥ 4.5:1, üç temada. Okuyucunun
    // "çok soluk"u (cokSoluk) açıkta 3.7, sepyada 3.8 kalıyordu: panel "soluk" rolünü kullanır.
    function test_uc_tema_altyazi() {
        const p = hazirPanel({
            sonuc: sonuc([parca("p1", "paragraf", "Göç haritası (2024)",
                                [metinBlogu("p1_0", "Göç haritası (2024)", { caption: true })])])
        })
        const metin = parcaAlt(p, 0, "satirMetni_0")
        const zemin = parcaAlt(p, 0, "ustuneGelmeZemini")
        for (let t = 0; t < 3; ++t) {
            Ayarlar.okumaTemasi = t
            waitForRendering(p.contentItem)
            const kagit = oge(p, "onizlemeKagidi").color
            // Üstüne gelme zemini: kâğıt üstünde %55 yumuşak vurgu.
            const ustte = Qt.rgba(kagit.r + (zemin.color.r - kagit.r) * 0.55, kagit.g + (zemin.color.g - kagit.g) * 0.55,
                                  kagit.b + (zemin.color.b - kagit.b) * 0.55, 1)
            compare(metin.color, Tema.okuyucu.soluk)   // B34: okuyucu altyazısıyla aynı rol (tst_tema: sayfaRenkleri.altyazi)
            verify(karsitlik(metin.color, kagit) >= 4.5, "tema " + t + " altyazı/kâğıt " + karsitlik(metin.color, kagit))
            verify(karsitlik(metin.color, ustte) >= 4.5, "tema " + t + " altyazı/üstüne gelme " + karsitlik(metin.color, ustte))
        }
    }

    function test_uc_tema_rozet() {
        const p = hazirPanel({
            sonuc: sonuc([resimParcasi("p1", "r1", "Göç haritası")],
                         [{ kimlik: "r1", kaynak: "https://ornek.test/r1.png", alt: "Göç haritası" }]),
            resimler: { "https://ornek.test/r1.png": "hata" }
        })
        for (let t = 0; t < 3; ++t) {
            Ayarlar.okumaTemasi = t
            waitForRendering(p.contentItem)
            const rozet = parcaAlt(p, 0, "resimRozeti"), yazi = parcaAlt(p, 0, "resimRozetiYazisi")
            const alt = parcaAlt(p, 0, "resimAltMetni")
            verify(karsitlik(yazi.color, rozet.color) >= 4.5, "tema " + t + " rozet")
            verify(karsitlik(alt.color, oge(p, "onizlemeKagidi").color) >= 4.5, "tema " + t + " alt metin")
        }
    }

    function test_hata_gorunumu() {
        const p = panelAc({ sonuc: ornekSonuc(), baslatHatasi: "onizleme_bos" })
        const h = oge(p, "hataGorunumu")
        tryVerify(() => h.visible)
        compare(oge(p, "hataMetni").text, m.ONIZLEME_BOS)
        verify(!oge(p, "parcaListesi").visible)
        tryVerify(() => duyuruVar(m.ONIZLEME_BOS))
        compare(Sinama.baglantiKayit().baslatSayisi, 1)
        const yeniden = oge(p, "yenidenDeneDugmesi"), kapat = oge(p, "kapatDugmesi")
        compare(yeniden.text, m.YENIDEN_DENE)
        compare(kapat.text, m.KAPAT)
        tryVerify(() => yeniden.activeFocus)
        // Alt çubukta Vazgeç/Ekle yok (Kapat aynı işi görür).
        verify(!oge(p, "vazgecDugmesi").visible)
        verify(!oge(p, "ekleDugmesi").visible)
        keyClick(Qt.Key_Return)
        tryVerify(() => Sinama.baglantiKayit().baslatSayisi === 2)
        verify(p.opened, "yeniden denerken panel kapanmaz")
        tryVerify(() => h.visible)
        mouseClick(kapat)
        tryVerify(() => !p.visible)
        compare(BaglantiVekili.durum, "bos")
    }

    function test_cok_uzun() {
        const p = hazirPanel({
            sonuc: sonuc([paragraf("p1", "Kısa giriş."),
                          parca("p2", "paragraf", "a".repeat(512 * 1024 + 1), [metinBlogu("p2_0", "Çok uzun parça")])])
        })
        verify(BaglantiVekili.cokUzun)
        const ekle = oge(p, "ekleDugmesi")
        compare(ekle.enabled, false)
        const satir = oge(p, "cokUzunSatiri")
        verify(satir.visible)
        compare(satir.text, m.YAZI_COK_UZUN)
        // Uzun parça çıkarılınca Ekle açılır.
        parcaOgesi(p, 1).forceActiveFocus()
        keyClick(Qt.Key_Delete)
        tryVerify(() => ekle.enabled)
        verify(!satir.visible)
    }

    function test_dar_pencere() {
        sinama.width = 900
        sinama.height = 700
        const p = hazirPanel()
        tryCompare(p, "width", Math.min(880, Math.floor(900 * 0.92)))
        compare(p.height, Math.round(700 * 0.9))
        verify(p.x >= 0 && p.x + p.width <= 900, "panel yatayda içeride")
        verify(p.y >= 0 && p.y + p.height <= 700, "panel dikeyde içeride")
        for (const ad of ["vazgecDugmesi", "ekleDugmesi", "baslikAlani", "yazarAlani"]) {
            const o = oge(p, ad)
            const k = o.mapToItem(null, 0, 0)
            verify(k.x >= p.x && k.x + o.width <= p.x + p.width, ad + " yatayda içeride")
            verify(k.y >= p.y && k.y + o.height <= p.y + p.height, ad + " dikeyde içeride")
        }
        const baslik = oge(p, "baslikAlani")
        verify(baslik.implicitWidth <= baslik.width, "başlık kesilmiyor")
        const liste = oge(p, "parcaListesi")
        verify(liste.contentWidth <= liste.width + 1, "yatay kaydırma yok")
        compare(liste.flickableDirection, Flickable.VerticalFlick)
        // Vazgeç ve Ekle aynı satırda, Ekle sağda.
        const v = oge(p, "vazgecDugmesi").mapToItem(null, 0, 0), e = oge(p, "ekleDugmesi").mapToItem(null, 0, 0)
        compare(v.y, e.y)
        verify(v.x < e.x)
    }

    // Görünümün altındaki parça düzenlenince düzenleyici (Tamam dahil) görünüme kaydırılır.
    function test_duzenleyici_gorunume_kayar() {
        sinama.width = 900
        sinama.height = 700
        const parcalar = []
        for (let i = 0; i < 12; ++i)
            parcalar.push(paragraf("p" + i, "Kuşlar her yıl aynı yolu bulur; güneşi, yıldızları ve yerin manyetik "
                                            + "alanını birlikte kullanır. Paragraf " + i + "."))
        const p = hazirPanel({ sonuc: sonuc(parcalar, []) })
        const liste = oge(p, "parcaListesi")
        verify(p.parcaOdakla(6, false))
        const o = liste.itemAtIndex(6)
        tryVerify(() => o.activeFocus)
        keyClick(Qt.Key_F2)
        tryVerify(() => o.duzenleniyor)
        const tamam = findChild(o, "tamamDugmesi")
        tryVerify(() => {
            const k = tamam.mapToItem(liste, 0, 0)
            return k.y >= 0 && k.y + tamam.height <= liste.height
        }, 2000, "Tamam görünümün içinde")
        verify(findChild(o, "duzenlemeKutusu").activeFocus)
    }

    function test_metin_kacisi() {
        const metinler = ["<img src=\"https://127.0.0.1:1/x.png\">", "<a href=\"javascript:x()\">t</a>", "&lt;b&gt;",
                          "<b>kalın değil</b> &amp; \""]
        const parcalar = []
        for (let i = 0; i < metinler.length; ++i)
            parcalar.push(paragraf("p" + i, metinler[i]))
        const istekler = Sinama.agIstekleri()
        const p = hazirPanel({ sonuc: sonuc(parcalar) })
        for (let i = 0; i < metinler.length; ++i) {
            const t = parcaAlt(p, i, "satirMetni_0")
            compare(t.text, metinler[i])
            compare(t.textFormat, TextEdit.PlainText)
            verify(!t.selectByMouse)
            compare(t.length, metinler[i].length)   // belge de düz metin (etiket yorumlanmadı)
        }
        waitForRendering(p.contentItem)
        wait(200)
        compare(Sinama.agIstekleri(), istekler, "panel ağa istek atmadı")
        // Resim yalnız file: adresinden: https verilen satırda kaynak boş.
        const o = createTemporaryObject(tekParca, sinama, {
            guncellendi: false,
            index: 0, kimlik: "p1", tur: "resim", md: "", durum: "normal", erisilebilirAd: "Resim: x",
            satirlar: [{ tur: "resim", metin: "", araliklar: [], duzey: 0, girinti: 0, hiza: "center", isaret: "",
                         alinti: false, resimAdresi: "https://127.0.0.1:1/x.png", resimDurumu: "hazir", alt: "x",
                         resim: "r1", sutunlar: 0, tablo: [] }]
        })
        verify(o)
        const g = findChild(o, "resimGorseli")
        compare(String(g.source), "")
        wait(200)
        compare(Sinama.agIstekleri(), istekler)
    }

    function test_bicim_araliklari() {
        const icerik = [{ type: "text", text: "Kalın", bold: true }, { type: "text", text: " ve " },
                        { type: "text", text: "eğik", italic: true }, { type: "text", text: " ve " },
                        { type: "text", text: "bağ", link: "https://ornek.test/" }]
        const p = hazirPanel({ sonuc: sonuc([parca("p1", "paragraf", "**Kalın** ve *eğik* ve [bağ](https://ornek.test/)",
                                                   [metinBlogu("p1_0", icerik)])]) })
        const t = parcaAlt(p, 0, "satirMetni_0")
        compare(t.text, "Kalın ve eğik ve bağ")
        let b = BicimUygulayici.bicimAt(t.textDocument, 2)
        verify(b.kalin)
        verify(!b.egik)
        b = BicimUygulayici.bicimAt(t.textDocument, 11)
        verify(b.egik)
        verify(!b.kalin)
        compare(b.renk, Tema.okuyucu.vurgulu)   // okuyucudaki gibi eğik vurgulu
        b = BicimUygulayici.bicimAt(t.textDocument, 7)
        verify(!b.kalin && !b.egik && !b.altiCizili)
        b = BicimUygulayici.bicimAt(t.textDocument, 18)
        verify(b.altiCizili)
        compare(b.renk, Tema.okuyucu.vurgu)
        // Bağlantı tıklanmaz.
        mouseClick(t, t.positionToRectangle(18).x + 2, t.positionToRectangle(18).y + 4)
        compare(Sinama.acilanAdresler().length, 0)
        compare(t.text, "Kalın ve eğik ve bağ")
        // Tema değişince biçim yeniden verilir (renk izler).
        Ayarlar.okumaTemasi = 2
        tryVerify(() => Qt.colorEqual(BicimUygulayici.bicimAt(t.textDocument, 18).renk, Tema.okuyucu.vurgu))
    }

    function test_liste_ve_tablo() {
        const liste = parca("p1", "liste", "1. bir\n\n   devam\n2. iki", [
            metinBlogu("p1_0", "bir", { listItem: { ordered: true, number: 1, depth: 1 } }),
            metinBlogu("p1_1", "devam", { listItem: { ordered: true, number: 1, depth: 1, devam: true } }),
            metinBlogu("p1_2", "iki", { listItem: { ordered: true, number: 2, depth: 1 } })])
        const tablo = parca("p2", "tablo", "| a | b |\n|---|---|\n| 1 | 2 |", [{
            id: "p2_0", type: "table", cols: 2,
            rows: [{ cells: [{ col: 0, header: true, content: [{ type: "text", text: "a" }] },
                             { col: 1, header: true, content: [{ type: "text", text: "b" }] }] },
                   { cells: [{ col: 0, content: [{ type: "text", text: "1" }] },
                             { col: 1, content: [{ type: "text", text: "2" }] }] }] }])
        const p = hazirPanel({ sonuc: sonuc([liste, tablo]) })
        // Madde sayısı okuyucuyla aynı: devam paragrafı madde değil (I1).
        compare(parcaOgesi(p, 0).Accessible.name, "Liste, 2 madde: bir devam iki")
        compare(parcaAlt(p, 0, "satirIsareti_0").text, "1.")
        compare(parcaAlt(p, 0, "satirIsareti_1").text, "")
        compare(parcaAlt(p, 0, "satirIsareti_2").text, "2.")
        compare(parcaAlt(p, 0, "satirMetni_1").x, parcaAlt(p, 0, "satirMetni_0").x)   // devam girintide sürer
        compare(parcaOgesi(p, 1).Accessible.name, "Tablo, 2 sütun, 2 satır")
        compare(parcaAlt(p, 1, "hucre_0_0").text, "a")
        compare(parcaAlt(p, 1, "hucre_1_1").text, "2")
        verify(parcaAlt(p, 1, "hucre_0_0").font.weight >= Font.Bold)
    }

    function test_onay_penceresi() {
        const e = kutuphaneAc(false)
        Sinama.baglantiKur({ sonuc: ornekSonuc() })
        e.baglantiAc("https://ornek.test/yazi")
        const p = e.baglantiPaneli
        const onay = e.kitapOnayPenceresi
        tryVerify(() => onay.opened, 5000)
        tryVerify(() => p.opened, 1000, "panel onayın altında açık kalır")
        compare(Sinama.cagrilar().onaylar.length, 0)
        mouseClick(findChild(onay.contentItem, "kitapOnayKabulDugmesi"))
        tryVerify(() => !onay.visible)
        tryVerify(() => Sinama.cagrilar().onaylar.length === 1 && Sinama.cagrilar().onaylar[0] === true)
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        verify(p.opened)
        tryVerify(() => oge(p, "baslikAlani").activeFocus, 3000, "onaydan sonra odak panelde")
        compare(Sinama.cagrilar().yukleme, 0, "kitap yükleme kuyruğuna bir şey gitmedi")
        // Reddedilince akış biter, panel kapanır.
        BaglantiVekili.vazgec()
        p.close()
        tryVerify(() => !p.visible)
        Sinama.onayiDegistir(false)
        Sinama.baglantiKur({ sonuc: ornekSonuc() })
        e.baglantiAc("https://ornek.test/yazi")
        tryVerify(() => onay.opened, 5000)
        mouseClick(findChild(onay.contentItem, "kitapOnayVazgecDugmesi"))
        tryVerify(() => !p.visible)
        compare(BaglantiVekili.durum, "bos")
        compare(Sinama.baglantiKayit().baslatSayisi, 0)
    }

    function test_esitleme_kapaliyken_panel_acilmaz() {
        verify(Sinama.kitapSifirla(false, false))
        Gezgin.kok("Kutuphane")
        tryVerify(() => findChild(yigin, "kutuphaneEkrani") !== null, 5000)
        const e = findChild(yigin, "kutuphaneEkrani")
        e.baglantiAc("https://ornek.test/yazi")
        verify(!e.baglantiPaneli.visible)
        verify(Bildirim.acik)
        compare(Bildirim.metin, m.ESITLEME_KAPALI)
        compare(BaglantiVekili.durum, "bos")
    }

    // ---- Düzeltme 1 ----

    // I1: pencere kapatılırken değişiklik ya da açık taslak varsa sorulur; "Düzenlemeye dön" panelde bırakır,
    // "At" işi bırakıp kapanışı sürdürür. Değişiklik yokken kapanış durdurulmaz.
    function test_pencere_kapatma_sorar() {
        let p = hazirPanel()
        const e = findChild(yigin, "kutuphaneEkrani")
        let devam = 0
        const surdur = () => { ++devam }
        verify(!e.kapanisiDurdur(surdur), "değişiklik yokken kapanış sürer")
        ilkParcayaGel(p)
        keyClick(Qt.Key_Delete)
        tryCompare(parcaOgesi(p, 0), "durum", "cikarildi")
        verify(e.kapanisiDurdur(surdur))
        tryVerify(() => p.atOnayi.opened)
        compare(p.atOnayi.baslik, m.DEGISIKLIKLER_ATILSIN_MI)
        verify(e.kapanisiDurdur(surdur), "soru açıkken ikinci kapanış da durur")
        mouseClick(findChild(p.atOnayi.contentItem, "duzenlemeyeDonDugmesi"))
        tryVerify(() => !p.atOnayi.visible)
        verify(p.opened)
        compare(BaglantiVekili.durum, "hazir")
        compare(parcaOgesi(p, 0).durum, "cikarildi")
        compare(devam, 0)
        verify(e.kapanisiDurdur(surdur))
        tryVerify(() => p.atOnayi.opened)
        mouseClick(findChild(p.atOnayi.contentItem, "atDugmesi"))
        tryCompare(BaglantiVekili, "durum", "bos")
        tryVerify(() => devam === 1, 2000, "At kapanışı sürdürür")
        tryVerify(() => !p.visible)
        verify(!e.kapanisiDurdur(surdur), "iş bırakıldı: ikinci kapanış durmaz")
        // Yalnız açık (yazılmamış) taslak da sorulur.
        p = hazirPanel()
        const e2 = findChild(yigin, "kutuphaneEkrani")   // hazirPanel kütüphaneyi yeniden kurar
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        tryVerify(() => parcaAlt(p, 0, "duzenlemeKutusu").activeFocus)
        verify(e2.kapanisiDurdur(surdur))
        tryVerify(() => p.atOnayi.opened)
    }

    // I2: panel açıkken bırakılan adres eski işi sorulmadan atmaz; değişiklik varken sorulur, "At" yeni adresi açar.
    // Dosya bırakma panel açıkken kabul edilmez.
    function test_panel_acikken_birakma() {
        const p = hazirPanel()
        const e = findChild(yigin, "kutuphaneEkrani")
        ilkParcayaGel(p)
        keyClick(Qt.Key_Delete)
        tryCompare(parcaOgesi(p, 0), "durum", "cikarildi")
        const once = Sinama.baglantiKayit().sayfalar.length
        Sinama.metinSurukle(e, "https://ornek.test/baska")
        wait(200)
        compare(Sinama.baglantiKayit().sayfalar.length, once, "yeni sayfa istenmedi")
        compare(BaglantiVekili.durum, "hazir")
        compare(parcaOgesi(p, 0).durum, "cikarildi", "çıkarılmış parça yerinde")
        tryVerify(() => p.atOnayi.opened)
        // Düzenlemeye dön: hiçbir şey değişmez.
        mouseClick(findChild(p.atOnayi.contentItem, "duzenlemeyeDonDugmesi"))
        tryVerify(() => !p.atOnayi.visible)
        compare(Sinama.baglantiKayit().sayfalar.length, once)
        verify(BaglantiVekili.degisti)
        // Dosya bırakma panel açıkken kabul edilmez.
        verify(!Sinama.surukle(e, [Sinama.dosyaYaz("yazi.md")], true))
        wait(100)
        compare(Sinama.cagrilar().yukleme, 0)
        // Yeniden bırak, At: yeni adres panelde açılır (panel kapanmaz).
        Sinama.metinSurukle(e, "https://ornek.test/baska")
        tryVerify(() => p.atOnayi.opened)
        mouseClick(findChild(p.atOnayi.contentItem, "atDugmesi"))
        tryVerify(() => Sinama.baglantiKayit().sayfalar.length === once + 1)
        compare(Sinama.baglantiKayit().sayfalar[once], "https://ornek.test/baska")
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        verify(p.opened)
        verify(!BaglantiVekili.degisti)
        // Değişiklik yokken bırakılan adres sormadan açılır.
        Sinama.metinSurukle(e, "https://ornek.test/ucuncu")
        tryVerify(() => Sinama.baglantiKayit().sayfalar.length === once + 2)
        verify(!p.atOnayi.opened, "sorulmadı")
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        verify(p.opened)
    }

    // I2 eki: Kitap ekle penceresi açıkken bırakılan adres pencereyi kapatıp paneli açar.
    function test_kitap_ekle_acikken_birakma() {
        const e = kutuphaneAc()
        Sinama.baglantiKur({ sonuc: ornekSonuc() })
        e.kitapSec()
        tryVerify(() => e.kitapEklePenceresi.opened)
        verify(Sinama.metinSurukle(e, "https://ornek.test/y"))
        tryVerify(() => !e.kitapEklePenceresi.visible)
        tryVerify(() => e.baglantiPaneli.opened)
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
    }

    // M4: Ekle başarısız olunca uyarı duyurulur, odak Ekle'ye (etkinse) ya da Vazgeç'e döner.
    function test_ekle_hatasi_duyurulur() {
        const p = hazirPanel({ sonuc: ornekSonuc(), mdHatasi: "onizleme_hazirlanamadi" })
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu.activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        tryCompare(parcaOgesi(p, 0), "durum", "guncellenemedi", 5000)
        const ekle = oge(p, "ekleDugmesi")
        tryVerify(() => ekle.enabled)
        duyurular.clear()
        mouseClick(ekle)
        tryVerify(() => BaglantiVekili.hataMetni === m.ONIZLEME_GUNCELLENEMEDI, 5000)
        compare(BaglantiVekili.durum, "hazir")
        tryVerify(() => duyuruVar(m.ONIZLEME_GUNCELLENEMEDI), 2000, "uyarı duyuruldu")
        tryVerify(() => ekle.activeFocus || oge(p, "vazgecDugmesi").activeFocus, 2000, "odak düşmedi")
    }

    // Ruling B33: Ekle'nin yeniden çizimi başarılıysa eklenmez; parça "güncellendi, bir bak" vurgusu alır, ileti
    // duyurulur, odak Ekle'de kalır; ikinci Ekle (yeni istek açmadan) ekler. Vurgu sonraki değişiklikte kalkar.
    function test_ekle_yeniden_cizimi_once_gosterir() {
        const p = hazirPanel({ sonuc: ornekSonuc(), mdHataSayisi: 1 })
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu.activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        tryCompare(parcaOgesi(p, 0), "durum", "guncellenemedi", 5000)
        verify(!parcaOgesi(p, 0).guncellendi)
        verify(!parcaAlt(p, 0, "guncellendiEtiketi").visible)
        const ekle = oge(p, "ekleDugmesi")
        tryVerify(() => ekle.enabled)
        duyurular.clear()
        mouseClick(ekle)
        tryVerify(() => BaglantiVekili.hataMetni === m.ONIZLEME_GUNCELLENDI, 5000)
        compare(BaglantiVekili.durum, "hazir")
        compare(Sinama.baglantiKayit().paketler.length, 0, "henüz eklenmedi")
        const o = parcaOgesi(p, 0)
        compare(o.durum, "normal")
        verify(o.guncellendi)
        const etiket = parcaAlt(p, 0, "guncellendiEtiketi")
        verify(etiket.visible)
        compare(etiket.text, m.PARCA_GUNCELLENDI)
        verify(parcaAlt(p, 0, "guncellendiCizgisi").visible)
        verify(karsitlik(etiket.color, oge(p, "onizlemeKagidi").color) >= 4.5, "etiket karşıtlığı")
        verify(o.Accessible.name.startsWith(m.PARCA_GUNCELLENDI + ": "), o.Accessible.name)
        tryVerify(() => duyuruVar(m.ONIZLEME_GUNCELLENDI), 2000, "ileti duyuruldu")
        tryVerify(() => ekle.enabled && ekle.activeFocus, 2000, "odak Ekle'de")
        compare(oge(p, "uyariSatiri").text, m.ONIZLEME_GUNCELLENDI)
        const istek = Sinama.baglantiKayit().mdIstekleri
        mouseClick(ekle)
        tryVerify(() => Sinama.baglantiKayit().paketler.length === 1, 5000)
        compare(Sinama.baglantiKayit().mdIstekleri, istek, "ikinci Ekle yeni istek açmaz")
    }

    // Son denetim I1/M1: Ekle sürerken (yeniden önizleme uçuyor) başlık ve yazar salt okunur (Android gibi), Ctrl+Z
    // çıkarma yığınını vekilden ayırmaz; "hazır"a dönünce alanlar vekille aynı, Ctrl+Z yine çalışır.
    function test_eklenirken_alanlar_ve_geri_al_kilitli() {
        const p = hazirPanel({ sonuc: ornekSonuc(), mdHataSayisi: 1, tut: ["md"] })
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu.activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        Sinama.baglantiGec("md", 1)
        tryCompare(parcaOgesi(p, 0), "durum", "guncellenemedi", 5000)
        verify(p.parcaOdakla(2, false))
        keyClick(Qt.Key_Delete)
        tryCompare(parcaOgesi(p, 2), "durum", "cikarildi")
        compare(p.cikarilanlar.length, 1)
        const ekle = oge(p, "ekleDugmesi")
        tryVerify(() => ekle.enabled)
        mouseClick(ekle)
        tryCompare(BaglantiVekili, "durum", "ekleniyor", 5000)
        const baslik = oge(p, "baslikAlani"), yazar = oge(p, "yazarAlani")
        for (const alan of [baslik, yazar]) {
            verify(alan.readOnly)
            const once = alan.text
            alan.forceActiveFocus()
            tryVerify(() => alan.activeFocus, 1000, "odak kaybolmaz")
            keyClick(Qt.Key_End)
            keyClick(Qt.Key_X)
            compare(alan.text, once)
        }
        compare(BaglantiVekili.baslik, "Kuşların Göç Yolları")
        compare(BaglantiVekili.yazar, "Ayşe Yılmaz")
        // Ctrl+Z (parçadayken) ve çıkarılan parçanın Geri al'ı Ekle sürerken bir şey yapmaz, duyurmaz.
        verify(p.parcaOdakla(0, false))
        duyurular.clear()
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        p.geriKoy(2)
        wait(50)
        compare(p.cikarilanlar.length, 1)
        compare(parcaOgesi(p, 2).durum, "cikarildi")
        compare(duyurular.count, 0)
        // Yeniden çizim başarılı: B33, "hazır"a dönülür; alanlar yazılabilir ve vekille aynı.
        Sinama.baglantiGec("md", 1)
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        verify(!baslik.readOnly && !yazar.readOnly)
        compare(baslik.text, BaglantiVekili.baslik)
        compare(yazar.text, BaglantiVekili.yazar)
        verify(p.parcaOdakla(0, false))
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        tryCompare(parcaOgesi(p, 2), "durum", "normal")
        compare(p.cikarilanlar.length, 0)
        verify(!BaglantiVekili.geriAlinabilir)
    }

    // B39 (son denetim yeniden incelemesi, dışarıdaki 1): Ekle sürerken parça çıkarılamaz ve düzenleme açılmaz
    // (Delete, Çıkar, F2, doğrudan panel.cikar); açık kalmış bir taslağın Tamam'ı yazılanı atmaz. Android'de parça
    // eylemleri `etkin = !ekleniyor`.
    function test_eklenirken_parca_islemleri_kilitli() {
        const p = hazirPanel({ sonuc: ornekSonuc(), mdHataSayisi: 1, tut: ["md"] })
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu.activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        Sinama.baglantiGec("md", 1)
        tryCompare(parcaOgesi(p, 0), "durum", "guncellenemedi", 5000)
        // Parça 3'te açık taslak; Ekle başka yoldan başlar (panelin Ekle'si taslak açıkken kapalı).
        verify(p.parcaOdakla(3, false))
        keyClick(Qt.Key_F2)
        const kutu3 = parcaAlt(p, 3, "duzenlemeKutusu")
        tryVerify(() => kutu3.activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_Y)
        const yazilan = kutu3.text
        BaglantiVekili.ekle()
        tryCompare(BaglantiVekili, "durum", "ekleniyor", 5000)
        duyurular.clear()
        // Açık taslağın Tamam'ı: taslak açık kalır, yazılan durur (vekil Ekle sürerken düzeltmeyi almaz).
        kutu3.forceActiveFocus()
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        wait(50)
        verify(p.taslaklar[parcaOgesi(p, 3).kimlik] !== undefined, "taslak kapanmadı")
        compare(kutu3.text, yazilan)
        p.taslakKapat(parcaOgesi(p, 3).kimlik)
        // Çıkarma ve düzenleme yolları.
        const parca = parcaOgesi(p, 2)
        verify(!parca.duzenlenebilir)
        verify(!parcaAlt(p, 2, "parcaDugmeleri").visible)
        verify(p.parcaOdakla(2, false))
        keyClick(Qt.Key_Delete)
        keyClick(Qt.Key_F2)
        p.cikar(2)
        wait(50)
        compare(parcaOgesi(p, 2).durum, "normal")
        compare(p.cikarilanlar.length, 0)
        compare(Object.keys(p.taslaklar).length, 0)
        compare(duyurular.count, 0)
        // Yeniden çizim başarılı: "hazır"a dönülür, çıkarma yine çalışır.
        Sinama.baglantiGec("md", 1)
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        p.cikar(2)
        tryCompare(parcaOgesi(p, 2), "durum", "cikarildi")
        compare(p.cikarilanlar.length, 1)
    }

    // Tur 3, madde 4: taslağın Vazgeç ve Tamam'ı bulundukları okuyucu kâğıdının paletiyle çizilir (uygulama kipinden
    // bağımsız; önce koyu kipte açık kâğıt üstüne koyu düğme düşüyordu). İki uygulama kipi × üç okuma teması: yazı/dolgu
    // ≥ 4.5:1, odak halkası kâğıtta ≥ 3:1.
    function test_taslak_dugmeleri_kagit_paletinde() {
        const p = hazirPanel()
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        tryVerify(() => parcaAlt(p, 0, "duzenlemeKutusu").activeFocus)
        const vazgec = parcaAlt(p, 0, "duzenlemeVazgecDugmesi")
        const tamam = parcaAlt(p, 0, "tamamDugmesi")
        for (let kip = 0; kip < 2; ++kip) {
            Ayarlar.temaKipi = kip
            for (let t = 0; t < 3; ++t) {
                Ayarlar.okumaTemasi = t
                waitForRendering(p.contentItem)
                const r = Tema.okuyucu
                const ad = "kip " + kip + " tema " + t + ": "
                verify(Qt.colorEqual(vazgec.dolguRengi, r.yuzey), ad + "Vazgeç dolgusu " + vazgec.dolguRengi)
                verify(Qt.colorEqual(vazgec.yaziRengi, r.murekkep), ad + "Vazgeç yazısı " + vazgec.yaziRengi)
                verify(Qt.colorEqual(vazgec.kenarRengi, r.cizgi), ad + "Vazgeç kenarı " + vazgec.kenarRengi)
                verify(Qt.colorEqual(tamam.dolguRengi, r.vurgu), ad + "Tamam dolgusu " + tamam.dolguRengi)
                verify(Qt.colorEqual(tamam.yaziRengi, r.vurguYazi), ad + "Tamam yazısı " + tamam.yaziRengi)
                for (const d of [vazgec, tamam]) {
                    verify(Qt.colorEqual(d.odakRengi, r.vurgu), ad + d.objectName + " odak halkası")
                    verify(karsitlik(d.yaziRengi, d.dolguRengi) >= 4.5,
                           ad + d.objectName + " yazı/dolgu " + karsitlik(d.yaziRengi, d.dolguRengi))
                    verify(karsitlik(d.odakRengi, r.yuzey) >= 3, ad + d.objectName + " odak/kâğıt")
                }
            }
        }
        // Panelin kendi düğmeleri (cam üstünde) uygulama paletinde kalır.
        const panelVazgec = oge(p, "vazgecDugmesi")
        verify(panelVazgec !== null)
        verify(Qt.colorEqual(panelVazgec.dolguRengi, Tema.yuzey), "panel Vazgeç dolgusu " + panelVazgec.dolguRengi)
    }

    // Küçük düzeltme 5: Ekle sürerken açık taslağın Tamam'ı gerçekten devre dışı görünür (soluk, tıklanamaz), nedeni
    // ekran okuyucuya ve gözle görünür biçimde söylenir; yazılan korunur, kutuya yazılamaz; Tab Vazgeç'te takılmaz.
    // "Hazır"a dönülünce hepsi geri gelir.
    function test_eklenirken_taslak_tamami_devre_disi() {
        const p = hazirPanel({ sonuc: ornekSonuc(), mdHataSayisi: 1, tut: ["md"] })
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        tryVerify(() => parcaAlt(p, 0, "duzenlemeKutusu").activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        Sinama.baglantiGec("md", 1)
        tryCompare(parcaOgesi(p, 0), "durum", "guncellenemedi", 5000)
        verify(p.parcaOdakla(3, false))
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 3, "duzenlemeKutusu")
        tryVerify(() => kutu.activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_Y)
        const yazilan = kutu.text
        const tamam = parcaAlt(p, 3, "tamamDugmesi")
        const vazgec = parcaAlt(p, 3, "duzenlemeVazgecDugmesi")
        const not = parcaAlt(p, 3, "duzenlemeNotu")
        verify(tamam.enabled)
        compare(tamam.opacity, 1)
        compare(tamam.Accessible.description, "")
        verify(!not.visible)
        const r = parcaOgesi(p, 3).r
        verify(Qt.colorEqual(kutu.color, r.murekkep))
        compare(kutu.Accessible.description, "")
        BaglantiVekili.ekle()
        tryCompare(BaglantiVekili, "durum", "ekleniyor", 5000)
        // Devre dışı görünüm ve neden.
        verify(!tamam.enabled)
        compare(tamam.opacity, 0.5)
        compare(tamam.Accessible.description, m.EKLENIYOR_BILDIRIMI)
        verify(not.visible)
        compare(not.text, m.EKLENIYOR_BILDIRIMI)
        verify(kutu.readOnly)
        // Tur 2, madde 3: salt okunur kutu panelin salt okunur başlık/yazar alanları gibi soluk ("soluk" rolü; zemini
        // `ic`, üç okuma temasında ≥ 4.5:1: tst_tema okuyucu_kontrastlari).
        verify(Qt.colorEqual(kutu.color, r.soluk), "salt okunur kutu soluk değil: " + kutu.color)
        // Tur 2, madde 2: nedeni odakla ulaşılan kutunun kendisi taşır (devre dışı Tamam'a odak gitmez).
        compare(kutu.Accessible.description, m.EKLENIYOR_BILDIRIMI)
        // Fare ve klavye: hiçbir şey olmaz, yazılan durur, kutuya yazılamaz.
        mouseClick(tamam)
        kutu.forceActiveFocus()
        keyClick(Qt.Key_Z)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        wait(50)
        verify(p.taslaklar[parcaOgesi(p, 3).kimlik] !== undefined, "taslak kapanmadı")
        compare(kutu.text, yazilan)
        // Tab Vazgeç'ten devre dışı Tamam'a takılmadan ilerler.
        vazgec.forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Tab)
        verify(!vazgec.activeFocus, "Tab Vazgeç'te takıldı")
        verify(!tamam.activeFocus)
        // Tur 2, madde 1: ileri ve geri gezinmede odak hiçbir adımda kaybolmaz, devre dışı Tamam'a düşmez.
        kutu.forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Tab)
        verify(vazgec.activeFocus, "kutu → Vazgeç")
        keyClick(Qt.Key_Tab)
        tryVerify(() => parcaOgesi(p, 4).activeFocus, 1000, "Vazgeç → sonraki parça")
        keyClick(Qt.Key_Backtab)
        tryVerify(() => vazgec.activeFocus, 1000, "sonraki parçadan geri: Vazgeç'e (devre dışı Tamam'a değil)")
        verify(!tamam.activeFocus)
        keyClick(Qt.Key_Backtab)
        verify(kutu.activeFocus, "Vazgeç → kutu")
        keyClick(Qt.Key_Backtab)
        tryVerify(() => parcaOgesi(p, 2).activeFocus, 1000, "kutu → önceki parça")
        keyClick(Qt.Key_Tab)
        tryVerify(() => kutu.activeFocus, 1000, "önceki parçadan ileri → kutu")
        // Panelin geri yolu (`parcaOdakla(i, true)`: sonraki parçadan ya da panel Vazgeç'inden) da Vazgeç'e iner.
        parcaOgesi(p, 4).forceActiveFocus(Qt.TabFocusReason)
        verify(p.parcaOdakla(3, true))
        tryVerify(() => vazgec.activeFocus, 1000, "geri odaklama devre dışı Tamam'a gitti")
        // Yeniden çizim başarılı: "hazır"a dönülür; Tamam yine etkin, not kalkar, yazılan yerinde.
        Sinama.baglantiGec("md", 1)
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        verify(tamam.enabled)
        compare(tamam.opacity, 1)
        compare(tamam.Accessible.description, "")
        verify(!not.visible)
        verify(!kutu.readOnly)
        compare(kutu.text, yazilan)
        verify(Qt.colorEqual(kutu.color, r.murekkep))
        compare(kutu.Accessible.description, "")
        // "Hazır"da geri odaklama yine Tamam'a.
        verify(p.parcaOdakla(3, true))
        tryVerify(() => tamam.activeFocus, 1000)
    }

    function test_guncellendi_vurgusu_degisiklikte_kalkar() {
        const p = hazirPanel({ sonuc: ornekSonuc(), mdHataSayisi: 1 })
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        tryVerify(() => parcaAlt(p, 0, "duzenlemeKutusu").activeFocus)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_X)
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        tryCompare(parcaOgesi(p, 0), "durum", "guncellenemedi", 5000)
        mouseClick(oge(p, "ekleDugmesi"))
        tryVerify(() => parcaOgesi(p, 0).guncellendi, 5000)
        BaglantiVekili.parcaCikar(1)
        tryVerify(() => !parcaOgesi(p, 0).guncellendi)
        verify(!parcaAlt(p, 0, "guncellendiEtiketi").visible)
        compare(BaglantiVekili.hataMetni, "")
    }

    // M5: görünüm dışındaki parça Ctrl+Z ile geri gelince görünüme getirilir, odaklanır ve duyurulur.
    function test_gorunum_disindan_geri_al() {
        const parcalar = []
        for (let i = 0; i < 40; ++i)
            parcalar.push(paragraf("p" + i, "Kuşlar her yıl aynı yolu bulur; güneşi, yıldızları ve yerin manyetik "
                                            + "alanını birlikte kullanır. Paragraf " + i + "."))
        const p = hazirPanel({ sonuc: sonuc(parcalar, []) })
        ilkParcayaGel(p)
        keyClick(Qt.Key_Delete)
        tryCompare(parcaOgesi(p, 0), "durum", "cikarildi")
        const ilkAd = parcaOgesi(p, 0).erisilebilirAd
        // Sona git: ilk parçanın temsilcisi düşer.
        verify(p.parcaOdakla(39, false))
        const liste = oge(p, "parcaListesi")
        tryVerify(() => liste.itemAtIndex(0) === null, 3000)
        duyurular.clear()
        keyClick(Qt.Key_Z, Qt.ControlModifier)
        tryVerify(() => liste.itemAtIndex(0) !== null && liste.itemAtIndex(0).activeFocus, 2000)
        compare(liste.itemAtIndex(0).durum, "normal")
        compare(sonDuyuru(), ilkAd)
        waitForRendering(p.contentItem)   // geri kaydırmanın temsilcileri kurulsun (temizlikte yarım kalmasın)
        wait(100)
    }

    // M1: liste işareti ilk satırın taban çizgisinde (okuyucu gibi).
    function test_liste_isareti_hizasi() {
        const liste = parca("p1", "liste", "- bir\n- iki", [
            metinBlogu("p1_0", "bir", { listItem: { ordered: false, depth: 1 } }),
            metinBlogu("p1_1", "iki", { listItem: { ordered: false, depth: 1 } })])
        const p = hazirPanel({ sonuc: sonuc([liste]) })
        const isaret = parcaAlt(p, 0, "satirIsareti_0")
        const metin = parcaAlt(p, 0, "satirMetni_0")
        const ilk = metin.positionToRectangle(0)
        olcer.font = metin.font
        const metinTaban = metin.mapToItem(null, 0, ilk.y).y + olcer.ascent
        const isaretTaban = isaret.mapToItem(null, 0, isaret.baselineOffset).y
        verify(Math.abs(metinTaban - isaretTaban) <= 1, "işaret tabanı " + isaretTaban + ", metin tabanı " + metinTaban)
    }
    FontMetrics { id: olcer }

    // M6: düzenleyicide ilk satırda ↑, son satırda ↓ odağı parçadan kaçırmaz.
    function test_duzenleyicide_ok_tuslari() {
        const p = hazirPanel()
        ilkParcayaGel(p)
        keyClick(Qt.Key_Down)
        tryVerify(() => parcaOgesi(p, 1).activeFocus)
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 1, "duzenlemeKutusu")
        tryVerify(() => kutu.activeFocus)
        keyClick(Qt.Key_Home, Qt.ControlModifier)
        keyClick(Qt.Key_Up)
        verify(kutu.activeFocus, "↑ kutuda kaldı")
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_Down)
        verify(kutu.activeFocus, "↓ kutuda kaldı")
    }

    // M7: düzenleyicinin Vazgeç'i de Esc gibi davranır (yazılmışsa sorar) ve ekran okuyucuda parçayı söyler.
    function test_duzenleyici_vazgec() {
        const p = hazirPanel()
        ilkParcayaGel(p)
        keyClick(Qt.Key_F2)
        const kutu = parcaAlt(p, 0, "duzenlemeKutusu")
        tryVerify(() => kutu.activeFocus)
        const vazgec = parcaAlt(p, 0, "duzenlemeVazgecDugmesi")
        compare(vazgec.Accessible.description, parcaAlt(p, 0, "duzenlemeKutusu").Accessible.name)
        keyClick(Qt.Key_End, Qt.ControlModifier)
        keyClick(Qt.Key_X)
        mouseClick(vazgec)
        tryVerify(() => p.atOnayi.opened)
        mouseClick(findChild(p.atOnayi.contentItem, "atDugmesi"))
        tryVerify(() => !parcaOgesi(p, 0).duzenleniyor)
        tryVerify(() => !p.atOnayi.visible)   // soru penceresinin kapanış geçişi (kipli kaplaması) bitti
        // Yazılmamış taslakta sormadan kapanır.
        tryVerify(() => parcaOgesi(p, 0).activeFocus)
        keyClick(Qt.Key_F2)
        tryVerify(() => parcaAlt(p, 0, "duzenlemeKutusu").activeFocus)
        mouseClick(parcaAlt(p, 0, "duzenlemeVazgecDugmesi"))
        tryVerify(() => !parcaOgesi(p, 0).duzenleniyor)
        verify(!p.atOnayi.visible)
    }

    // M2: kenar boşluğu yetince Düzenle/Çıkar kâğıdın sağ boşluğunda (metni örtmez); dar kâğıtta parçanın içinde.
    function test_dugmeler_kenarda() {
        let p = hazirPanel()
        ilkParcayaGel(p)
        let o = parcaOgesi(p, 0)
        let d = findChild(o, "parcaDugmeleri")
        tryVerify(() => d.visible)
        verify(d.x >= o.width, "düğmeler metnin sağında")
        const k = d.mapToItem(oge(p, "parcaListesi"), 0, 0)
        verify(k.x + d.width <= oge(p, "parcaListesi").width, "düğmeler görünümün içinde")
        BaglantiVekili.vazgec()
        tryVerify(() => !p.visible)
        sinama.width = 600
        sinama.height = 700
        p = hazirPanel()
        ilkParcayaGel(p)
        o = parcaOgesi(p, 0)
        d = findChild(o, "parcaDugmeleri")
        tryVerify(() => d.visible)
        verify(d.x + d.width <= o.width + 4, "dar kâğıtta parçanın içinde")
    }

    // M10: başlık parçası ekran okuyucuda başlık; parça listesi liste.
    function test_erisilebilir_roller() {
        const p = hazirPanel()
        compare(oge(p, "parcaListesi").Accessible.role, Accessible.List)
        compare(parcaOgesi(p, 1).Accessible.role, Accessible.Heading)
        compare(parcaOgesi(p, 0).Accessible.role, Accessible.ListItem)
    }

    // M13: B6 tablo hücresi, resim açıklaması ve başlık alanında da: etiket yorumlanmaz, ağa istek yok.
    function test_metin_kacisi_diger_yollar() {
        const kotu = "<img src=\"https://127.0.0.1:1/y.png\"><b>x</b>"
        const tablo = parca("p1", "tablo", "| a |\n|---|\n| b |", [{
            id: "p1_0", type: "table", cols: 1,
            rows: [{ cells: [{ col: 0, header: true, content: [{ type: "text", text: kotu }] }] }] }])
        const resim = parca("p2", "resim", "![x](assets/r9)",
                            [{ id: "p2_0", type: "image", asset: "r9", width: 0, height: 0, alt: kotu }])
        const istekler = Sinama.agIstekleri()
        const s = sonuc([tablo, resim], [{ kimlik: "r9", kaynak: "https://ornek.test/r9.png", alt: kotu }])
        s.baslik = kotu
        const p = hazirPanel({ sonuc: s, resimler: { "https://ornek.test/r9.png": "hata" } })
        const hucre = parcaAlt(p, 0, "hucre_0_0")
        compare(hucre.text, kotu)
        compare(hucre.textFormat, Text.PlainText)
        const alt = parcaAlt(p, 1, "resimAltMetni")
        compare(alt.text, kotu)
        compare(alt.textFormat, Text.PlainText)
        compare(oge(p, "baslikAlani").text, kotu)
        waitForRendering(p.contentItem)
        wait(200)
        compare(Sinama.agIstekleri(), istekler, "panel ağa istek atmadı")
    }
}
