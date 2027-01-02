import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Kitap ekleme akışı (kitap ekleme Task 9): "Kitap ekle" ve bırakma, onay penceresi, ekleme şeridi, kart menüsü (aslını
// indir, sil) ve Ayarlar › Eşitleme'deki geri çekme. Gerçek KitapVekili; sunucular sahte (yardimci/qml_kitap_main.cpp).
TestCase {
    id: sinama
    name: "KitapEkleme"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string eklenen: "u-b830f1d3c6061c7bceef78e4cd036205"
    readonly property var m: KitapVekili.metinler

    StackView {
        id: yigin
        anchors.fill: parent
    }
    SignalSpy { id: bildirimler; target: KitapVekili; signalName: "bildirim" }

    function init() {
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        Bildirim.metin = ""
        yigin.clear()
        bildirimler.clear()
    }
    function cleanup() {
        sinama.width = 1440
        sinama.height = 900
        Sinama.cevrimdisi(false)
        Sinama.grupta(false)
        Sinama.parcaBirak(1000)   // tutulan yükleme beklemesin
        yigin.clear()
    }

    function kutuphaneAc(esitleme, onayli) {
        verify(Sinama.kitapSifirla(esitleme, onayli))
        Gezgin.kok("Kutuphane")
        tryVerify(() => findChild(yigin, "kutuphaneEkrani") !== null, 5000)
        const ekran = findChild(yigin, "kutuphaneEkrani")
        tryVerify(() => ekran.model.yuklendi, 10000)
        waitForRendering(ekran)
        return ekran
    }
    // Görsel ağaçta adlı öğe; liste reuseItems: havuzdaki satır (eski kartlarıyla) atlanır.
    function canliOge(kok, ad) {
        if (kok.havuzda === true)
            return null
        if (kok.objectName === ad)
            return kok
        for (let i = 0; i < kok.children.length; ++i) {
            const b = canliOge(kok.children[i], ad)
            if (b)
                return b
        }
        return null
    }
    function kart(ekran) {
        const liste = findChild(ekran, "kitapListesi")
        liste.positionViewAtEnd()
        liste.forceLayout()
        return canliOge(liste, "kart_" + eklenen)
    }
    function rafVar(ekran) { return ekran.model.kitapSatiri(eklenen) >= 0 }
    function hazirKitapliKutuphane() {
        const ekran = kutuphaneAc(true, true)
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        tryVerify(() => kart(ekran) !== null)
        waitForRendering(ekran)
        return ekran
    }
    function pencere(ad) { return findChild(sinama.Window.window.contentItem, ad) || findChild(Overlay.overlay, ad) }

    function test_esitleme_kapaliyken() {
        const ekran = kutuphaneAc(false, false)
        const dugme = findChild(ekran, "kitapEkleDugmesi")
        compare(dugme.text, "Kitap ekle")
        mouseClick(dugme)
        verify(!ekran.kitapSecici.visible)
        verify(!ekran.kitapEklePenceresi.visible)   // MD: Kitap ekle penceresi de açılmaz
        verify(Bildirim.acik)
        compare(Bildirim.metin, m.ESITLEME_KAPALI)

        Bildirim.acik = false
        Sinama.surukle(ekran, [Sinama.dosyaYaz("a.epub"), Sinama.dosyaYaz("b.epub")], true)
        verify(Bildirim.acik)
        compare(Bildirim.metin, m.ESITLEME_KAPALI)
        compare(bildirimler.count, 0)
        compare(Sinama.cagrilar().toplam, 0)
        verify(Sinama.grupCagrilari().listeIstekleri <= 1)   // yalnız Kütüphane açılışının Gruptan listesi
        verify(!findChild(ekran, "kitapEklemeSeridi").visible)
    }

    // MD (M11): "Kitap ekle" önce Kitap ekle penceresini açar; "Dosya seç…" pencereyi kapatıp seçiciyi açar.
    function test_dosya_secici() {
        const ekran = kutuphaneAc(true, true)
        mouseClick(findChild(ekran, "kitapEkleDugmesi"))
        const p = ekran.kitapEklePenceresi
        tryVerify(() => p.opened)
        verify(!ekran.kitapSecici.visible)
        mouseClick(pencere("dosyaSecDugmesi"))
        tryVerify(() => !p.visible)
        tryVerify(() => ekran.kitapSecici.visible)
        compare(ekran.kitapSecici.fileMode, 1)   // FileDialog.OpenFiles
        compare(ekran.kitapSecici.nameFilters, ["Kitaplar (*.epub *.txt *.md *.markdown *.textpack *.zip)"])
        ekran.kitapSecici.close()
        tryVerify(() => !ekran.kitapSecici.visible)
        sinama.Window.window.requestActivate()
        // Bırakma gibi sırayla kuyruğa; uzantı büyük harfle de olur.
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.EPUB"), Sinama.dosyaYaz("iki.txt"), Sinama.dosyaYaz("uc.MD"),
                             Sinama.dosyaYaz("dort.markdown")])
        tryVerify(() => Sinama.cagrilar().yukleme === 4)
        compare(Sinama.cagrilar().adlar, ["bir.EPUB", "iki.txt", "uc.MD", "dort.markdown"])
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
        // MD6: Markdown paketi (.textpack, adı .zip olanı da) bırakılınca da yüklenir; uzantı büyük harfle de olur.
        ekran.kitaplariEkle([Sinama.zipYaz("bes.TEXTPACK"), Sinama.zipYaz("alti.zip")])
        tryVerify(() => Sinama.cagrilar().yukleme === 6)
        compare(Sinama.cagrilar().adlar.slice(4), ["bes.TEXTPACK", "alti.zip"])
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
    }

    function kitapEkleAc(ekran) {
        mouseClick(findChild(ekran, "kitapEkleDugmesi"))
        const p = ekran.kitapEklePenceresi
        tryVerify(() => p.opened && p.opacity === 1)
        return p
    }

    function test_kitap_ekle_penceresi_icerigi() {
        const ekran = kutuphaneAc(true, true)
        const p = kitapEkleAc(ekran)
        compare(p.baslik, m.KITAP_EKLE)
        compare(pencere("dosyaSecDugmesi").text, m.DOSYA_SEC)
        compare(pencere("bicimSatiri").text, m.EKLENEBILEN_BICIMLER)
        compare(pencere("webYazisiBasligi").text, m.WEB_YAZISI_BASLIK)
        compare(pencere("mdAciklama").text, m.MD_ACIKLAMA)
        const kutu = pencere("yonergeKutusu")
        compare(kutu.text, m.MD_YONERGESI)
        verify(kutu.readOnly)
        verify(kutu.selectByMouse)
        compare(kutu.Accessible.name, m.WEB_YAZISI_BASLIK)
        compare(kutu.Accessible.description, m.MD_YONERGESI)
        compare(pencere("yonergeKopyalaDugmesi").text, m.KOPYALA)
        compare(pencere("kitapEkleKapatDugmesi").text, m.KAPAT)
        // Düzen (tasarım eki §6): yukarıdan aşağı sırayla; yönerge kutusu kesilmez (metnin tamamı görünür).
        // B15: Bağlantıdan ekle en üstte (Al birincil), Dosya seç… ikincil.
        compare(pencere("baglantiBasligi").text, m.BAGLANTIDAN_EKLE)
        compare(pencere("adresEtiketi").text, m.ADRES_ETIKETI)
        verify(pencere("alDugmesi").birincil)
        verify(!pencere("dosyaSecDugmesi").birincil)
        const adresKoku = pencere("adresAlani").mapToItem(null, 0, 0)
        const alKoku = pencere("alDugmesi").mapToItem(null, 0, 0)
        compare(Math.round(adresKoku.y + pencere("adresAlani").height / 2),
                Math.round(alKoku.y + pencere("alDugmesi").height / 2))   // alan ve Al aynı satırda
        const sira = ["baglantiBasligi", "adresEtiketi", "adresAlani", "baglantiAyraci", "dosyaSecDugmesi",
                      "bicimSatiri", "webYazisiBasligi", "mdAciklama", "yonergeKutusu",
                      "yonergeKopyalaDugmesi", "kitapEkleKapatDugmesi"]
        let oncekiAlt = -1
        for (const ad of sira) {
            const o = pencere(ad)
            const ust = o.mapToItem(null, 0, 0).y
            verify(ust >= oncekiAlt, ad)
            oncekiAlt = ust + o.height
        }
        verify(kutu.contentHeight <= kutu.height + 1, kutu.contentHeight + " > " + kutu.height)
        // Satır aralığı açıklama satırıyla aynı: 14 px × 1,5 = 21 px (Yazi gibi sabit satır kutusu). İki yanlı: yönerge
        // ne sıkışık ne seyrek (yazı tipinin doğal satırına orantılı 1,5 ≈ 27 px olurdu).
        verify(kutu.lineCount >= 3)
        const aciklama = pencere("mdAciklama")
        compare(aciklama.cssSatir, 21)
        verify(Math.abs(kutu.contentHeight - kutu.lineCount * aciklama.cssSatir) <= 1,
               kutu.contentHeight + " / " + kutu.lineCount + " satır")
        // Kopyala metnin iç boşluğuyla hizalı: kutunun sağından ve altından 16 px.
        const cerceve = pencere("yonergeCercevesi"), kopyala = pencere("yonergeKopyalaDugmesi")
        compare(cerceve.width - (kopyala.x + kopyala.width), 16)
        compare(cerceve.height - (kopyala.y + kopyala.height), 16)
        verify(p.y >= 0 && p.y + p.height <= sinama.height, "pencere ekrana sığar")
        compare(p.width, 520)
        // Dar pencerede ekranın %90'ı.
        sinama.width = 500
        tryCompare(p, "width", 450)
        verify(kutu.contentHeight <= kutu.height + 1)
        p.close()
        tryVerify(() => !p.visible)
    }

    function test_yonerge_kopyalanir() {
        const ekran = kutuphaneAc(true, true)
        const p = kitapEkleAc(ekran)
        const dugme = pencere("yonergeKopyalaDugmesi")
        compare(dugme.Accessible.name, m.YONERGEYI_KOPYALA)
        compare(dugme.simge, "kopya")
        const genislik = dugme.width
        mouseClick(dugme)
        compare(Sinama.panoMetni(), m.MD_YONERGESI)
        compare(bildirimler.count, 1)
        compare(bildirimler.signalArguments[0][0], m.YONERGE_KOPYALANDI)
        compare(Bildirim.metin, m.YONERGE_KOPYALANDI)
        compare(dugme.text, m.KOPYALANDI)
        compare(dugme.simge, "tamam")
        compare(dugme.width, genislik)   // yerleşim sıçramaz
        compare(dugme.Accessible.name, m.YONERGEYI_KOPYALA)
        verify(p.opened)   // pencere açık kalır
        wait(2500)
        compare(dugme.text, m.KOPYALA)
        compare(dugme.simge, "kopya")
        compare(dugme.width, genislik)
        // Pencere yeniden açılınca düğme ilk hâlinde.
        mouseClick(dugme)
        compare(dugme.text, m.KOPYALANDI)
        p.close()
        tryVerify(() => !p.visible)
        kitapEkleAc(ekran)
        compare(dugme.text, m.KOPYALA)
        p.close()
        tryVerify(() => !p.visible)
    }

    function test_kitap_ekle_penceresi_klavye() {
        const ekran = kutuphaneAc(true, true)
        const p = kitapEkleAc(ekran)
        const adres = pencere("adresAlani")
        const al = pencere("alDugmesi")
        const dosyaSec = pencere("dosyaSecDugmesi")
        const kutu = pencere("yonergeKutusu")
        const kopyala = pencere("yonergeKopyalaDugmesi")
        const kapat = pencere("kitapEkleKapatDugmesi")
        // B15: açılınca odak adres alanında; Tab sırası adres → Al → Dosya seç… → yönerge → Kopyala → Kapat.
        tryVerify(() => adres.activeFocus)
        verify(findChild(p.contentItem, "adresCercevesi").odakta)   // odak kenarı görünür
        // Alan boşken Al kapalı (Android gibi) ve sekme durağı değil.
        verify(!al.enabled)
        keyClick(Qt.Key_Tab)
        verify(dosyaSec.activeFocus, "boş alanda Tab → Dosya seç")
        keyClick(Qt.Key_Backtab)
        verify(adres.activeFocus)
        keyClick(Qt.Key_A)
        verify(al.enabled)
        keyClick(Qt.Key_Tab)
        verify(al.activeFocus, "Tab → Al")
        verify(al.visualFocus)
        keyClick(Qt.Key_Tab)
        verify(dosyaSec.activeFocus, "Tab → Dosya seç")
        verify(dosyaSec.visualFocus)   // odak halkası görünür
        keyClick(Qt.Key_Tab)
        verify(kutu.activeFocus, "Tab → yönerge kutusu")
        keyClick(Qt.Key_Tab)
        verify(kopyala.activeFocus, "Tab → Kopyala")
        keyClick(Qt.Key_Tab)
        verify(kapat.activeFocus, "Tab → Kapat")
        // Odak pencerede döner: kütüphanenin arkadaki öğelerine kaçmaz.
        keyClick(Qt.Key_Tab)
        verify(adres.activeFocus, "Kapat'tan Tab → adres")
        keyClick(Qt.Key_Backtab)
        verify(kapat.activeFocus, "adresten Shift+Tab → Kapat")
        keyClick(Qt.Key_Backtab)
        verify(kopyala.activeFocus, "Shift+Tab → Kopyala")
        keyClick(Qt.Key_Backtab)
        verify(kutu.activeFocus, "Shift+Tab → yönerge kutusu")
        keyClick(Qt.Key_Backtab)
        verify(dosyaSec.activeFocus, "Shift+Tab → Dosya seç")
        keyClick(Qt.Key_Backtab)
        verify(al.activeFocus, "Shift+Tab → Al")
        keyClick(Qt.Key_Backtab)
        verify(adres.activeFocus, "Shift+Tab → adres")
        // Yönerge kutusu yazılamaz; klavyeyle seçilip kopyalanabilir.
        kutu.forceActiveFocus()
        keyClick(Qt.Key_X)
        compare(kutu.text, m.MD_YONERGESI)
        keyClick(Qt.Key_A, Qt.ControlModifier)
        compare(kutu.selectedText, m.MD_YONERGESI)
        // Esc kapatır (odak yönerge kutusundayken de); seçici açılmaz, yükleme yok.
        keyClick(Qt.Key_Escape)
        tryVerify(() => !p.visible)
        verify(!ekran.kitapSecici.visible)
        // Enter odaktaki düğmeyi basar: Kopyala, sonra Dosya seç.
        kitapEkleAc(ekran)
        tryVerify(() => adres.activeFocus)
        kopyala.forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Return)
        compare(kopyala.text, m.KOPYALANDI)
        compare(Sinama.panoMetni(), m.MD_YONERGESI)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !p.visible)
        kitapEkleAc(ekran)
        tryVerify(() => adres.activeFocus)
        keyClick(Qt.Key_Tab)   // alan boş: Al kapalı, doğrudan Dosya seç
        verify(dosyaSec.activeFocus)
        keyClick(Qt.Key_Return)
        tryVerify(() => !p.visible)
        tryVerify(() => ekran.kitapSecici.visible)
        ekran.kitapSecici.close()
        tryVerify(() => !ekran.kitapSecici.visible)
        sinama.Window.window.requestActivate()
        // Boş adres alanında Enter bir şey yapmaz (panel açılmaz, pencere açık kalır).
        kitapEkleAc(ekran)
        tryVerify(() => adres.activeFocus)
        keyClick(Qt.Key_Return)
        verify(p.opened)
        verify(!ekran.baglantiPaneli.visible)
        compare(pencere("adresHatasi").text, "")
        // Kapat düğmesi.
        mouseClick(kapat)
        tryVerify(() => !p.visible)
        verify(!ekran.kitapSecici.visible)
        wait(50)
        compare(Sinama.cagrilar().toplam, 0)
    }

    // B15: adres + Enter (ya da Al) → baglantiIstendi; pencere kapanır, panel açılır. Geçersiz adres alanın altında.
    function test_adres_al() {
        const ekran = kutuphaneAc(true, true)
        Sinama.baglantiKur({ sonuc: { surum: 1, baslik: "Yazı", yazar: "", taban: "", resimler: [],
                                      parcalar: [{ kimlik: "p1", tur: "paragraf", md: "Merhaba", liste_bas: false,
                                                   liste_son: false,
                                                   bloklar: [{ id: "p1_0", type: "paragraph", alignment: "justify",
                                                               content: [{ type: "text", text: "Merhaba" }] }] }] } })
        const p = kitapEkleAc(ekran)
        const adres = pencere("adresAlani")
        const hata = pencere("adresHatasi")
        compare(pencere("baglantiBasligi").text, m.BAGLANTIDAN_EKLE)
        compare(adres.Accessible.name, m.ADRES_ETIKETI)
        compare(adres.placeholderText, m.ADRES_YER_TUTUCU)
        compare(pencere("alDugmesi").text, m.AL)
        verify(!hata.visible)
        // ftp:// → ADRES_GECERSIZ alanın altında; pencere açık, panel açılmaz, sayfa istenmez.
        tryVerify(() => adres.activeFocus)
        keyClick(Qt.Key_F)
        keyClick(Qt.Key_T)
        keyClick(Qt.Key_P)
        adres.text = "ftp://x"
        keyClick(Qt.Key_Return)
        verify(hata.visible)
        compare(hata.text, m.ADRES_GECERSIZ)
        compare(adres.Accessible.description, m.ADRES_GECERSIZ)
        verify(p.opened)
        verify(!ekran.baglantiPaneli.visible)
        // Yerel adres kendi iletisiyle.
        adres.text = "https://127.0.0.1/yazi"
        mouseClick(pencere("alDugmesi"))
        compare(hata.text, m.ADRES_YEREL)
        verify(p.opened)
        // Yazınca hata silinir.
        adres.forceActiveFocus()
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_X)
        verify(!hata.visible)
        compare(Sinama.baglantiKayit().sayfalar.length, 0)
        // Geçerli adres (şemasız: https eklenir, B23) + Enter → istek, pencere kapanır, panel açılır.
        const istekler = []
        p.baglantiIstendi.connect((a) => istekler.push(a))
        adres.text = "ornek.test/yazi"
        adres.forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(istekler, ["ornek.test/yazi"])
        tryVerify(() => !p.visible)
        tryVerify(() => ekran.baglantiPaneli.opened)
        tryVerify(() => Sinama.baglantiKayit().sayfalar.length === 1)
        compare(Sinama.baglantiKayit().sayfalar[0], "https://ornek.test/yazi")
        tryCompare(BaglantiVekili, "durum", "hazir", 5000)
        // Yeniden açılan pencerede alan boş, hata yok.
        BaglantiVekili.vazgec()
        ekran.baglantiPaneli.close()
        tryVerify(() => !ekran.baglantiPaneli.visible)
        kitapEkleAc(ekran)
        compare(adres.text, "")
        verify(!hata.visible)
        p.close()
        tryVerify(() => !p.visible)
    }

    // B15: kütüphaneye https adresi bırakılınca Kitap ekle penceresi açılmadan aynı akış (vekil sahte indiriciyle; ağ
    // yok). http:// yükseltilir (B23); düz metin olarak bırakılan adres de olur; dosya bırakma bugünkü gibi.
    function test_https_birakilinca() {
        const ekran = kutuphaneAc(true, true)
        Sinama.baglantiKur({ sonuc: { surum: 1, baslik: "Yazı", yazar: "", taban: "", resimler: [], parcalar: [] } })
        verify(Sinama.surukle(ekran, ["https://ornek.test/y"], true))
        verify(!ekran.kitapEklePenceresi.visible)
        tryVerify(() => Sinama.baglantiKayit().sayfalar.length === 1)
        compare(Sinama.baglantiKayit().sayfalar[0], "https://ornek.test/y")
        tryVerify(() => ekran.baglantiPaneli.opened)
        BaglantiVekili.vazgec()
        ekran.baglantiPaneli.close()
        tryVerify(() => !ekran.baglantiPaneli.visible)
        verify(Sinama.metinSurukle(ekran, "  http://ornek.test/z \n"))
        verify(!ekran.kitapEklePenceresi.visible)
        tryVerify(() => Sinama.baglantiKayit().sayfalar.length === 2)
        compare(Sinama.baglantiKayit().sayfalar[1], "https://ornek.test/z")
        tryVerify(() => ekran.baglantiPaneli.opened)
        BaglantiVekili.vazgec()
        ekran.baglantiPaneli.close()
        tryVerify(() => !ekran.baglantiPaneli.visible)
        // Adres olmayan düz metin kabul edilmez; dosya bırakma eskisi gibi yükler.
        verify(!Sinama.metinSurukle(ekran, "merhaba dünya"))
        compare(Sinama.baglantiKayit().sayfalar.length, 2)
        Sinama.surukle(ekran, [Sinama.dosyaYaz("yazi.md")], true)
        tryVerify(() => Sinama.cagrilar().yukleme === 1)
        compare(Sinama.cagrilar().adlar, ["yazi.md"])
        verify(!ekran.baglantiPaneli.visible)
    }

    // Masaüstünde sürükle-bırak doğrudan ekler (pencere açılmaz); Markdown da kabul edilir.
    function test_md_birakilinca() {
        const ekran = kutuphaneAc(true, true)
        Sinama.surukle(ekran, [Sinama.dosyaYaz("yazi.md"), Sinama.dosyaYaz("UZUN.MARKDOWN")], true)
        verify(!ekran.kitapEklePenceresi.visible)
        tryVerify(() => Sinama.cagrilar().yukleme === 2)
        compare(Sinama.cagrilar().adlar, ["yazi.md", "UZUN.MARKDOWN"])
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
        Bildirim.acik = false
        Sinama.surukle(ekran, [Sinama.dosyaYaz("taslak.mdx")], true)
        verify(Bildirim.acik)
        compare(Bildirim.metin, "taslak.mdx: " + m.BICIM_DESTEKLENMIYOR)
        verify(!ekran.kitapEklePenceresi.visible)
        wait(100)
        compare(Sinama.cagrilar().yukleme, 2)
    }

    function test_ilk_eklemede_onay() {
        const ekran = kutuphaneAc(true, false)
        const serit = findChild(ekran, "kitapEklemeSeridi")
        verify(!serit.visible)
        Sinama.parcalariTut()
        verify(Sinama.surukle(ekran, [Sinama.dosyaYaz("Kış Defteri.txt", 9 * 1024 * 1024)], true))
        const onay = ekran.kitapOnayPenceresi
        tryVerify(() => onay.opened)
        compare(onay.baslik, m.ONAY_BASLIK)
        // Onay metni paragraf paragraf, sırayla.
        compare(m.ONAY_PARAGRAFLARI.length, 3)
        let oncekiAlt = -1
        for (let i = 0; i < m.ONAY_PARAGRAFLARI.length; ++i) {
            const p = pencere("kitapOnayParagrafi_" + i)
            compare(p.text, m.ONAY_PARAGRAFLARI[i])
            const ust = p.mapToItem(null, 0, 0).y
            verify(ust > oncekiAlt, "paragraf " + i)
            oncekiAlt = ust + p.height
        }
        compare(pencere("kitapOnayKabulDugmesi").text, "Kabul ediyorum")
        compare(pencere("kitapOnayVazgecDugmesi").text, "Vazgeç")
        compare(Sinama.cagrilar().istekler, 0)   // onaydan önce dosya adı bile gitmez
        mouseClick(pencere("kitapOnayKabulDugmesi"))
        tryVerify(() => !onay.visible)
        tryVerify(() => Sinama.cagrilar().yukleme === 1)
        compare(Sinama.cagrilar().onaylar, [true])
        tryVerify(() => serit.visible && serit.height === serit.acikYukseklik)
        compare(findChild(serit, "eklemeMetni").text, "Ekleniyor: Kış Defteri.txt · %0")
        Sinama.parcaBirak(1)
        tryCompare(findChild(serit, "eklemeMetni"), "text", "Ekleniyor: Kış Defteri.txt · %44")
        fuzzyCompare(findChild(serit, "eklemeCubugu").deger, 4 / 9, 0.001)
        Sinama.parcaBirak(10)
        tryVerify(() => !serit.visible)

        // Sunucu kaydı yazar; dönüştürme biter.
        verify(Sinama.kitaplarimTohumla(eklenen, "donusturuluyor", "yok"))
        tryVerify(() => kart(ekran) !== null)
        compare(findChild(kart(ekran), "kartDurumu").text, "Dönüştürülüyor…")
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        tryVerify(() => findChild(kart(ekran), "kartDurumu").text === "Başlanmadı")
        compare(findChild(kart(ekran), "bicimRozeti").text, "EPUB")
        compare(KitapVekili.acilmazNedeni(eklenen), "")
        compare(bildirimler.count, 0)
    }

    function test_serit_iptal() {
        const ekran = kutuphaneAc(true, true)
        const serit = findChild(ekran, "kitapEklemeSeridi")
        Sinama.parcalariTut()
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.txt", 9 * 1024 * 1024), Sinama.dosyaYaz("iki.txt")])
        tryVerify(() => serit.visible && serit.height === serit.acikYukseklik && Sinama.cagrilar().yukleme === 1)
        mouseClick(findChild(serit, "eklemeIptalDugmesi"))
        tryVerify(() => !serit.visible)
        Sinama.parcaBirak(100)
        wait(200)
        compare(Sinama.cagrilar().yukleme, 1)   // sıradaki dosya başlamadı
        compare(bildirimler.count, 0)
        verify(!serit.visible)
        tryVerify(() => Sinama.cagrilar().kapatilanlar.length === 1)   // sunucudaki yarım oturum da kapanır
    }

    function test_baska_cihazdan_geri_cekilmis_onay() {
        const ekran = kutuphaneAc(true, true)
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.txt")])
        tryVerify(() => Sinama.cagrilar().yukleme === 1)
        // İlk tur bitsin: süren tura eklenen dosya o turun onay yanıtını kullanır (K22 yeni turda sorar). Beklemeden
        // yük altında "iki.txt" süren tura katılıp 403 alabiliyordu (tam koşuda görüldü).
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
        Sinama.onayiDegistir(false)
        ekran.kitaplariEkle([Sinama.dosyaYaz("iki.txt"), Sinama.dosyaYaz("üç.txt")])
        const onay = ekran.kitapOnayPenceresi
        tryVerify(() => onay.opened)
        compare(Sinama.cagrilar().istekler, 1)   // geri çekilmişken "iki.txt"nin adı bile gitmedi
        mouseClick(pencere("kitapOnayKabulDugmesi"))
        tryVerify(() => Sinama.cagrilar().yukleme === 3)
        compare(Sinama.cagrilar().adlar, ["bir.txt", "iki.txt", "üç.txt"])
        tryVerify(() => !onay.visible && !findChild(ekran, "kitapEklemeSeridi").visible)
        compare(bildirimler.count, 0)
    }

    function test_yukleme_hatasi_soylenir() {
        const ekran = kutuphaneAc(true, true)
        Sinama.yuklemeHatasi("cok_fazla_yukleme")
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.txt")])
        tryCompare(Bildirim, "metin", "bir.txt: Aynı anda çok fazla yükleme var. Biraz bekleyip yeniden dene.")
        verify(Bildirim.acik)
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
    }

    // Sonu "/" ile biten klasör adresinde de ad söylenir (": Yalnız…" diye başlamaz).
    function test_egik_cizgili_klasor_adresi() {
        const ekran = kutuphaneAc(true, true)
        ekran.kitaplariEkle([String(Sinama.klasorYap("kesik.epub")) + "/"])
        tryCompare(Bildirim, "metin", "kesik.epub: " + m.BICIM_DESTEKLENMIYOR)
        compare(Sinama.cagrilar().toplam, 0)
        verify(Sinama.grupCagrilari().listeIstekleri <= 1)   // yalnız Kütüphane açılışının Gruptan listesi
    }

    function test_klasor_birakilinca() {
        const ekran = kutuphaneAc(true, true)
        Sinama.surukle(ekran, [Sinama.klasorYap("roman.epub")], true)
        tryCompare(Bildirim, "metin", "roman.epub: " + m.BICIM_DESTEKLENMIYOR)
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
        compare(Sinama.cagrilar().toplam, 0)
        verify(Sinama.grupCagrilari().listeIstekleri <= 1)   // yalnız Kütüphane açılışının Gruptan listesi
    }

    function test_vazgec_kuyrugu_bosaltir_data() {
        return [{ tag: "Vazgeç düğmesi", esc: false }, { tag: "Esc", esc: true }]
    }
    function test_vazgec_kuyrugu_bosaltir(veri) {
        const ekran = kutuphaneAc(true, false)
        verify(Sinama.surukle(ekran, [Sinama.dosyaYaz("bir.epub"), Sinama.dosyaYaz("iki.txt")], true))
        const onay = ekran.kitapOnayPenceresi
        tryVerify(() => onay.opened)
        if (veri.esc)
            keyClick(Qt.Key_Escape)
        else
            mouseClick(pencere("kitapOnayVazgecDugmesi"))
        tryVerify(() => !onay.visible)
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
        wait(200)
        compare(Sinama.cagrilar().istekler, 0)
        compare(Sinama.cagrilar().onaylar, [])   // sunucuya "hayır" gitmez
        verify(!onay.visible)                    // ikinci dosya için yeniden sorulmaz
    }

    function test_pdf_birakilinca() {
        const ekran = kutuphaneAc(true, true)
        const perde = findChild(ekran, "birakmaPerdesi")
        verify(!perde.visible)
        verify(Sinama.surukle(ekran, [Sinama.dosyaYaz("a.pdf")], false))
        tryVerify(() => perde.visible)
        Sinama.suruklemeCik(ekran)
        tryVerify(() => !perde.visible)

        // S37: PDF eklenmez. Bırakılan dosyalarda PDF varsa bir kez söylenir (adsız), öteki dosyalar
        // yüklenir; sunucuya hiçbir şey gitmez.
        Sinama.surukle(ekran, [Sinama.dosyaYaz("a.pdf")], true)
        verify(Bildirim.acik)
        compare(Bildirim.metin, m.PDF_YALNIZ_SAHIP)
        compare(bildirimler.count, 0)
        wait(100)
        compare(Sinama.cagrilar().toplam, 0)
        verify(Sinama.grupCagrilari().listeIstekleri <= 1)   // yalnız Kütüphane açılışının Gruptan listesi
        tryVerify(() => !perde.visible)

        // EPUB + iki PDF (biri büyük harfli uzantı): yalnız EPUB yüklenir, PDF iletisi bir kez.
        Bildirim.acik = false
        Bildirim.metin = ""
        let pdfIletisi = 0
        const say = () => { if (Bildirim.metin === m.PDF_YALNIZ_SAHIP) ++pdfIletisi }
        Bildirim.metinChanged.connect(say)
        Sinama.surukle(ekran, [Sinama.dosyaYaz("roman.epub"), Sinama.dosyaYaz("b.pdf"), Sinama.dosyaYaz("C.PDF")], true)
        Bildirim.metinChanged.disconnect(say)
        compare(pdfIletisi, 1)
        compare(Bildirim.metin, m.PDF_YALNIZ_SAHIP)
        verify(Bildirim.acik)
        tryVerify(() => Sinama.cagrilar().yukleme === 1)
        compare(Sinama.cagrilar().adlar, ["roman.epub"])

        // Desteklenmeyen öteki dosyalar eskisi gibi adıyla söylenir.
        tryVerify(() => !findChild(ekran, "kitapEklemeSeridi").visible)
        Bildirim.acik = false
        Sinama.surukle(ekran, [Sinama.dosyaYaz("d.pdf"), Sinama.dosyaYaz("e.txt"), "https://ornek.invalid/c.epub"], true)
        compare(Bildirim.metin, "c.epub: " + m.BICIM_DESTEKLENMIYOR)
        verify(Bildirim.acik)
        tryVerify(() => Sinama.cagrilar().yukleme === 2)
        compare(Sinama.cagrilar().adlar, ["roman.epub", "e.txt"])
    }

    function menuAc(ekran) {
        const k = kart(ekran)
        mouseClick(k, k.width / 2, 60, Qt.RightButton)
        tryVerify(() => ekran.kitapMenusu.opened)
        return ekran.kitapMenusu
    }

    function test_menu_yalniz_eklenen_kitapta() {
        Varlik.kulliyatGerek(sinama)
        const ekran = hazirKitapliKutuphane()
        const menu = menuAc(ekran)
        compare(findChild(menu.contentItem, "menuAsliniIndir").text, "Aslını indir…")
        compare(findChild(menu.contentItem, "menuKitabiSil").text, "Kitabı sil")
        menu.close()
        tryVerify(() => !menu.visible)
        // Düğmesinden ve klavyeden (Menü tuşu).
        const k = kart(ekran)
        mouseMove(k, k.width / 2, 60)
        tryVerify(() => findChild(k, "kartMenusuDugmesi").visible)
        const dugme = findChild(k, "kartMenusuDugmesi")
        compare(k.Accessible.description, m.KITAP_MENUSU_IPUCU)   // ekran okuyucu menünün yolunu söyler
        const baslik = findChild(k, "kapakBasligi"), yazar = findChild(k, "kapakYazari")
        verify(dugme.mapToItem(k, 0, 0).y >= baslik.mapToItem(k, 0, baslik.contentHeight).y, "düğme başlığı örtmez")
        verify(yazar.mapToItem(k, yazar.width, 0).x <= dugme.x, "düğme yazarı örtmez")
        mouseClick(dugme)
        tryVerify(() => menu.opened)
        mouseMove(ekran, ekran.width / 2, 10)
        wait(50)
        verify(dugme.visible)   // menü açıkken hangi kitabın menüsü olduğu görünür
        const menuUst = menu.background.mapToItem(ekran, 0, 0).y, dugmeUst = dugme.mapToItem(ekran, 0, 0).y
        verify(menuUst + menu.height <= dugmeUst || menuUst >= dugmeUst + dugme.height, "menü düğmesini örtmez")
        menu.close()
        tryVerify(() => !menu.visible)
        k.forceActiveFocus()
        keyClick(Qt.Key_Menu)
        tryVerify(() => menu.opened)
        menu.close()
        tryVerify(() => !menu.visible)
        k.forceActiveFocus()
        keyClick(Qt.Key_F10, Qt.ShiftModifier)
        tryVerify(() => menu.opened)
        menu.close()
        tryVerify(() => !menu.visible)
        // Külliyat kitabında menü yok.
        const liste = findChild(ekran, "kitapListesi")
        liste.positionViewAtBeginning()
        liste.forceLayout()
        const ilk = findChild(liste, "kart_herkul:risale:sozler")
        verify(ilk)
        compare(ilk.Accessible.description, "")
        mouseClick(ilk, 20, 20, Qt.RightButton)
        wait(50)
        verify(!menu.visible)
        compare(yigin.depth, 1)
    }

    // En küçük pencere (Main.qml: 960 px): düğmeler sığar, arama alanı daralır.
    function test_dar_pencerede_ust_cubuk() {
        sinama.width = 960
        const ekran = kutuphaneAc(true, true)
        const ayarlar = findChild(ekran, "ayarlarDugmesi"), ekle = findChild(ekran, "kitapEkleDugmesi")
        compare(ekran.width, 960)
        verify(ayarlar.mapToItem(ekran, ayarlar.width, 0).x <= ekran.width - ekran.yanBosluk + 0.5)
        verify(ekle.mapToItem(ekran, ekle.width, 0).x < ayarlar.mapToItem(ekran, 0, 0).x)
        verify(findChild(ekran, "kutuphaneAramasi").width >= 200)
    }

    function test_kitabi_sil() {
        const ekran = kutuphaneAc(true, true)
        const satirSayisi = ekran.model.satirlar.rowCount()
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        tryVerify(() => ekran.model.satirlar.rowCount() === satirSayisi + 2)   // raf başlığı ve kart satırı
        tryVerify(() => kart(ekran) !== null)
        waitForRendering(ekran)
        const sil = ekran.kitapSilPenceresi
        mouseClick(findChild(menuAc(ekran).contentItem, "menuKitabiSil"))
        tryVerify(() => sil.opened)
        compare(sil.baslik, m.SIL_BASLIK)
        compare(pencere("kitapSilMetni").text, m.SIL_METNI)
        mouseClick(pencere("kitapSilVazgecDugmesi"))
        tryVerify(() => !sil.visible)
        compare(Sinama.cagrilar().silinenler, [])

        mouseClick(findChild(menuAc(ekran).contentItem, "menuKitabiSil"))
        tryVerify(() => sil.opened)
        mouseClick(pencere("kitapSilDugmesi"))
        tryVerify(() => Sinama.cagrilar().silinenler.length === 1)
        compare(Sinama.cagrilar().silinenler, [eklenen])
        tryVerify(() => !sil.visible)
        verify(Sinama.mezarYaz(eklenen))
        tryVerify(() => !rafVar(ekran))
        compare(ekran.model.satirlar.rowCount(), satirSayisi)   // son kitaptı: raf da kalktı
    }

    // A2 T9 m1: kaydı giden (mezar) kitabın not taslağı silinir; kaydı duran kitabınki kalır. Külliyat kitabının
    // taslağı kayıt listesine bağlı değildir, kalır (eşlik düzeltme m6).
    function test_silinen_kitabin_taslagi_kalmaz() {
        const ekran = hazirKitapliKutuphane()
        Ayarlar.notTaslagiYaz(kulliyatKitabi, "Külliyat notu")
        Ayarlar.notTaslagiYaz(eklenen, "Silinecek kitabın notu")
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))   // yeni kayıt listesi: kitap duruyor
        wait(200)
        compare(Ayarlar.notTaslagi(eklenen), "Silinecek kitabın notu")
        verify(Sinama.mezarYaz(eklenen))
        tryVerify(() => !rafVar(ekran))
        tryVerify(() => Ayarlar.notTaslagi(eklenen) === "", 5000)
        compare(Ayarlar.notTaslagi(kulliyatKitabi), "Külliyat notu")
        Ayarlar.notTaslagiYaz(kulliyatKitabi, "")
    }

    readonly property string kulliyatKitabi: "herkul:risale:sozler"

    // A2 T9 m1: eşitleme onayı geri alınınca eklenen kitapların taslakları silinir (külliyatınki kalır, m6).
    function test_esitleme_kapaninca_taslaklar_silinir() {
        hazirKitapliKutuphane()
        Ayarlar.notTaslagiYaz(eklenen, "Bir not")
        Ayarlar.notTaslagiYaz(kulliyatKitabi, "Külliyat notu")
        VeriVekili.onayiGeriAl()
        tryVerify(() => !VeriVekili.esitlemeDurumu.acik, 5000)
        tryVerify(() => Ayarlar.notTaslagi(eklenen) === "", 5000)
        compare(Ayarlar.notTaslagi(kulliyatKitabi), "Külliyat notu")
        Ayarlar.notTaslagiYaz(kulliyatKitabi, "")
    }

    // Eşlik düzeltme I1: silme yalnız onayın geri alındığı geçişte (Android kapanisiBitir kancası gibi). Onay kapalıyken
    // saklanan taslak sonraki durum bildirimlerinde ve uygulama yeniden açılınca durur. Birleşme k5 (I-1): yeniden açılışta
    // ayar dosyasından Defter'in yerel deposuna taşınır (Defter'in başında görünür); silinmez.
    function test_kapanistan_sonra_saklanan_taslak_kalir() {
        hazirKitapliKutuphane()
        Ayarlar.notTaslagiYaz(eklenen, "Kapanıştan önce")
        VeriVekili.onayiGeriAl()
        tryVerify(() => !VeriVekili.esitlemeDurumu.acik, 5000)
        tryVerify(() => Ayarlar.notTaslagi(eklenen) === "", 5000)
        Ayarlar.notTaslagiYaz(eklenen, "Onay kapalıyken")
        VeriVekili.esitle("sınama")   // durum yeniden bildirilir
        wait(300)
        compare(Ayarlar.notTaslagi(eklenen), "Onay kapalıyken")
        verify(Sinama.yenidenBaslat())
        tryVerify(() => KitapVekili.kitaplar.length > 0, 5000)
        wait(500)
        compare(DefterBekleyenleri.eskiTaslak(eklenen), "Onay kapalıyken")
        DefterBekleyenleri.eskiTaslagiAt(eklenen)
        compare(Ayarlar.notTaslagi(eklenen), "")
    }

    // Kaydetme süzgeci ve önerilen ad kitabın biçiminden (MD: "Markdown (*.md *.markdown)", asıl adı yoksa başlık + .md;
    // Markdown paketi: "Markdown paketi (*.textpack *.zip)", asıl adı yoksa başlık + .textpack).
    function test_aslini_indir_data() {
        return [
            { tag: "epub", ek: {}, ad: "/kitap.epub", suzgec: ["EPUB (*.epub)"] },
            { tag: "md", ek: { kaynakBicimi: "md", asilAdi: "yazi.md" }, ad: "/yazi.md",
              suzgec: ["Markdown (*.md *.markdown)"] },
            { tag: "md adsız", ek: { kaynakBicimi: "md", asilAdi: "" }, ad: ".md", suzgec: ["Markdown (*.md *.markdown)"] },
            { tag: "markdown", ek: { kaynakBicimi: "md", asilAdi: "Uzun.markdown" }, ad: "/Uzun.markdown",
              suzgec: ["Markdown (*.md *.markdown)"] },
            // MD6: Markdown paketinin aslı paket olarak kaydedilir; asıl adı .zip ise .zip kalır.
            { tag: "textpack", ek: { kaynakBicimi: "textpack", asilAdi: "yazi.textpack" }, ad: "/yazi.textpack",
              suzgec: ["Markdown paketi (*.textpack *.zip)"] },
            { tag: "textpack adsız", ek: { kaynakBicimi: "textpack", asilAdi: "" }, ad: ".textpack",
              suzgec: ["Markdown paketi (*.textpack *.zip)"] },
            { tag: "zip", ek: { kaynakBicimi: "textpack", asilAdi: "yazi.zip" }, ad: "/yazi.zip",
              suzgec: ["Markdown paketi (*.textpack *.zip)"] }
        ]
    }
    function test_aslini_indir(veri) {
        const ekran = kutuphaneAc(true, true)
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir", "", veri.ek))
        tryVerify(() => kart(ekran) !== null)
        waitForRendering(ekran)
        if (veri.ek.kaynakBicimi === "md" || veri.ek.kaynakBicimi === "textpack")
            compare(findChild(kart(ekran), "bicimRozeti").text, "MD")
        const asilSha = Sinama.gercekAsliAyarla()
        verify(asilSha !== "")
        mouseClick(findChild(menuAc(ekran).contentItem, "menuAsliniIndir"))
        const p = ekran.asilKaydetPenceresi
        tryVerify(() => p.visible)
        compare(p.fileMode, 2)   // FileDialog.SaveFile
        const onerilen = decodeURIComponent(String(p.selectedFile)), suzgec = p.nameFilters
        if (veri.tag !== "epub") {   // karşılaştırmadan önce kapanır: düşen satır kaydetme penceresini açık bırakmaz
            p.close()
            tryVerify(() => !p.visible)
            sinama.Window.window.requestActivate()
        }
        verify(onerilen.endsWith(veri.ad), onerilen)
        compare(suzgec, veri.suzgec)
        if (veri.ek.kaynakBicimi === "textpack") {
            // .textpack de .zip de paketin uzantısıdır: seçilen ad olduğu gibi kalır; başka uzantıya paketinki eklenir.
            const paketUzantisi = veri.tag === "zip" ? "zip" : "textpack"
            compare(KitapVekili.asilHedefi(eklenen, Sinama.dosyaAdresi("adsiz")).ad, "adsiz." + paketUzantisi)
            for (const ad of ["yazi.textpack", "YAZI.TEXTPACK", "yazi.zip", "Yazi.ZIP"])
                compare(KitapVekili.asilHedefi(eklenen, Sinama.dosyaAdresi(ad)).ad, ad)
            compare(KitapVekili.asilHedefi(eklenen, Sinama.dosyaAdresi("yazi.md")).ad, "yazi.md." + paketUzantisi)
            return
        }
        if (veri.tag !== "epub") {
            compare(KitapVekili.asilHedefi(eklenen, Sinama.dosyaAdresi("adsiz")).ad, "adsiz.md")
            // .md de .markdown da Markdown'ın uzantısıdır: seçilen ad olduğu gibi kalır ("X.markdown.md" olmaz). Ad
            // uzantılı seçildiği için üzerine yazmayı sistem penceresi zaten sormuştur.
            const varOlan = Sinama.dosyaYaz("Uzun.markdown")
            for (const ad of ["Uzun.markdown", "Uzun.MarkDown", "yazi.md", "YAZI.MD"]) {
                const h = KitapVekili.asilHedefi(eklenen, Sinama.dosyaAdresi(ad))
                compare(h.ad, ad)
                compare(String(h.adres), String(Sinama.dosyaAdresi(ad)))
                verify(!h.uzerineYazar, ad)
            }
            compare(KitapVekili.asilHedefi(eklenen, Sinama.dosyaAdresi("yazi.txt")).ad, "yazi.txt.md")
            ekran.asilSecildi(varOlan)
            tryVerify(() => Sinama.dosyaSha(varOlan) === asilSha)
            verify(!ekran.uzerineYazPenceresi.visible)
            compare(Sinama.dosyaSha(Sinama.dosyaAdresi("Uzun.markdown.md")), "")
            return
        }
        p.close()
        tryVerify(() => !p.visible)
        sinama.Window.window.requestActivate()

        // A1 m7: kimliğe uymayan içerik (sunucuda bozulmuş) kaydedilmez; hedef yazılmaz, "Yükleme bozuldu".
        const bozuk = Sinama.dosyaAdresi("bozuk.epub")
        Sinama.asilAyarla("kitap.epub", "Kitabın aslı\n".repeat(1000))
        ekran.asliniKaydet(bozuk)
        tryCompare(Bildirim, "metin", m.YUKLEME_BOZULDU)
        compare(Sinama.dosyaSha(bozuk), "")

        Sinama.gercekAsliAyarla()
        const hedef = Sinama.dosyaAdresi("inen.epub")
        ekran.asliniKaydet(hedef)
        tryVerify(() => Sinama.dosyaSha(hedef) === asilSha)
        tryCompare(Bildirim, "metin", m.ASLI_KAYDEDILDI)
    }

    // Uzantısı silinen ada uzantı eklenir; o adda dosya varsa (sistem penceresi onu sormadı) üzerine yazma sorulur.
    function test_uzantisi_silinen_ad_sorulmadan_uzerine_yazmaz() {
        const ekran = hazirKitapliKutuphane()
        const asilSha = Sinama.gercekAsliAyarla()
        mouseClick(findChild(menuAc(ekran).contentItem, "menuAsliniIndir"))
        const p = ekran.asilKaydetPenceresi
        tryVerify(() => p.visible)
        compare(p.defaultSuffix, "")   // Qt uzantıyı sormadan eklerdi
        p.close()
        tryVerify(() => !p.visible)
        sinama.Window.window.requestActivate()

        const soru = ekran.uzerineYazPenceresi
        ekran.asilSecildi(Sinama.dosyaAdresi("yeni"))   // uzantılısı yok: sorulmadan yazılır
        tryVerify(() => Sinama.dosyaSha(Sinama.dosyaAdresi("yeni.epub")) === asilSha)
        verify(!soru.visible)

        const eski = Sinama.dosyaYaz("Var Olan.epub")
        const eskiSha = Sinama.dosyaSha(eski)
        ekran.asilSecildi(Sinama.dosyaAdresi("Var Olan"))
        tryVerify(() => soru.opened)
        compare(soru.baslik, m.UZERINE_YAZ_BASLIK)
        compare(pencere("uzerineYazMetni").text,
                "Bu klasörde “Var Olan.epub” adlı bir dosya zaten var. Üzerine yazarsan eskisi silinir.")
        mouseClick(pencere("uzerineYazVazgecDugmesi"))
        tryVerify(() => !soru.visible)
        wait(100)
        compare(Sinama.dosyaSha(eski), eskiSha)

        ekran.asilSecildi(Sinama.dosyaAdresi("Var Olan"))
        tryVerify(() => soru.opened)
        mouseClick(pencere("uzerineYazDugmesi"))
        tryVerify(() => !soru.visible)
        tryVerify(() => Sinama.dosyaSha(eski) === asilSha)

        // Uzantılı ad seçildiyse sistem penceresi zaten sormuştur.
        Sinama.dosyaYaz("Var Olan.epub")   // başka içerik: üzerine yazıldığı görünsün
        compare(Sinama.dosyaSha(eski), eskiSha)
        ekran.asilSecildi(eski)
        verify(!soru.visible)
        tryVerify(() => Sinama.dosyaSha(eski) === asilSha)
    }

    function test_esitleme_kapaliyken_menu() {
        const ekran = kutuphaneAc(false, false)
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        tryVerify(() => kart(ekran) !== null)
        waitForRendering(ekran)
        for (const ad of ["menuKitabiSil", "menuAsliniIndir"]) {
            Bildirim.acik = false
            mouseClick(findChild(menuAc(ekran).contentItem, ad))
            tryVerify(() => Bildirim.acik)
            compare(Bildirim.metin, m.ESITLEME_GEREKLI)
            verify(!ekran.kitapSilPenceresi.visible && !ekran.asilKaydetPenceresi.visible)
            tryVerify(() => !ekran.kitapMenusu.visible)
        }
        compare(Sinama.cagrilar().toplam, 0)
        verify(Sinama.grupCagrilari().listeIstekleri <= 1)   // yalnız Kütüphane açılışının Gruptan listesi
    }

    // Ayarlar açıkken eşitleme açılırsa kitap alanı kendiliğinden gelir.
    function test_ayarlarda_esitleme_acilinca_alan_gelir() {
        verify(Sinama.kitapSifirla(false, true))
        Gezgin.kok("AyarlarEkrani", { sekme: "esitleme" })
        tryVerify(() => findChild(yigin, "kitaplarimPaneli") !== null, 5000)
        verify(!findChild(yigin, "kitaplarimPaneli").visible)
        verify(Sinama.esitlemeAc())
        tryVerify(() => findChild(yigin, "kitaplarimPaneli").visible)
    }

    // Aslını indirme şeritte ilerler; İptal onu durdurur, hedef dosya yazılmaz.
    function test_aslini_indirme_seritte_iptal() {
        const ekran = hazirKitapliKutuphane()
        Sinama.asilAyarla("kitap.epub", "x".repeat(9 * 1024 * 1024))
        const serit = findChild(ekran, "kitapEklemeSeridi")
        Sinama.parcalariTut()
        const hedef = Sinama.dosyaAdresi("iptal-edilen.epub")
        ekran.asliniKaydet(hedef)
        tryVerify(() => serit.visible && serit.height === serit.acikYukseklik)
        compare(findChild(serit, "eklemeMetni").text, "İndiriliyor: iptal-edilen.epub · %0")
        Sinama.parcaBirak(1)
        tryCompare(findChild(serit, "eklemeMetni"), "text", "İndiriliyor: iptal-edilen.epub · %44")
        mouseClick(findChild(serit, "eklemeIptalDugmesi"))
        tryVerify(() => !serit.visible)
        Sinama.parcaBirak(100)
        wait(200)
        compare(Sinama.dosyaSha(hedef), "")
        compare(bildirimler.count, 0)
    }

    // İptal yalnız şeritte görünen işi keser: indirme sürerken eklenen kitap, indirme iptal edilince yüklenir.
    function test_indirme_iptali_eklemeyi_surdurur() {
        const ekran = hazirKitapliKutuphane()
        Sinama.asilAyarla("kitap.epub", "x".repeat(9 * 1024 * 1024))
        const serit = findChild(ekran, "kitapEklemeSeridi")
        const metin = findChild(serit, "eklemeMetni")
        Sinama.parcalariTut()
        const hedef = Sinama.dosyaAdresi("kesilen-indirme.epub")
        ekran.asliniKaydet(hedef)
        tryVerify(() => serit.visible && metin.text.startsWith("İndiriliyor: "))
        ekran.kitaplariEkle([Sinama.dosyaYaz("sirada.txt")])
        compare(metin.text, "İndiriliyor: kesilen-indirme.epub · %0")   // şerit hâlâ indirmeyi gösteriyor
        tryVerify(() => serit.height === serit.acikYukseklik)   // açılış canlandırması bitti
        mouseClick(findChild(serit, "eklemeIptalDugmesi"))
        tryVerify(() => !serit.visible)
        Sinama.parcaBirak(1)
        tryCompare(metin, "text", "Ekleniyor: sirada.txt · %0")
        tryVerify(() => serit.visible)   // yükseklik canlandırmasının ilk karesi yazıdan sonra gelebilir
        Sinama.parcaBirak(100)
        tryVerify(() => !serit.visible)
        compare(Sinama.cagrilar().adlar, ["sirada.txt"])
        compare(Sinama.cagrilar().kapatilanlar.length, 0)   // yükleme iptal edilmedi, bitti
        compare(Sinama.dosyaSha(hedef), "")
        compare(bildirimler.count, 0)
    }

    // Yükleme şeritteyken basılan İptal, sırada bekleyen "Aslını indir…"i düşürmez.
    function test_ekleme_iptali_indirmeyi_surdurur() {
        const ekran = hazirKitapliKutuphane()
        const asilSha = Sinama.gercekAsliAyarla()
        // Aslı indirilecek kitap menüden seçilir (asliniKaydet menünün kitabını indirir; A1 m7 kimliğe bakar).
        const menu = menuAc(ekran)
        menu.close()
        tryVerify(() => !menu.visible)
        const serit = findChild(ekran, "kitapEklemeSeridi")
        const metin = findChild(serit, "eklemeMetni")
        Sinama.parcalariTut()
        ekran.kitaplariEkle([Sinama.dosyaYaz("kesilen.txt", 9 * 1024 * 1024)])
        tryCompare(metin, "text", "Ekleniyor: kesilen.txt · %0")
        const hedef = Sinama.dosyaAdresi("bekleyen-indirme.epub")
        ekran.asliniKaydet(hedef)
        compare(metin.text, "Ekleniyor: kesilen.txt · %0")
        tryVerify(() => serit.height === serit.acikYukseklik)
        mouseClick(findChild(serit, "eklemeIptalDugmesi"))
        tryVerify(() => !serit.visible)
        Sinama.parcaBirak(100)
        tryVerify(() => Sinama.dosyaSha(hedef) === asilSha)
        tryCompare(Bildirim, "metin", m.ASLI_KAYDEDILDI)
        tryVerify(() => !serit.visible)
        compare(Sinama.cagrilar().kapatilanlar.length, 1)   // yükleme iptal edildi
    }

    // ---- Grupla paylaşma (Aşama 4) ----

    readonly property string grupKitabi: "u-435a4425b1fe4c9fa0a42dd99a1a8b20"   // fikstürün düz metin kitabı

    function menuOgesi(menu, ad) { return findChild(menu.contentItem, ad) }
    function gorunurMenuOgeleri(menu) {
        const l = []
        for (const ad of ["menuGruplaPaylas", "menuPaylasmayiBirak", "menuBilgiDuzenle", "menuAsliniIndir", "menuKitabiSil"]) {
            const o = menuOgesi(menu, ad)
            if (o && o.visible && o.height > 0)
                l.push(ad)
        }
        return l
    }
    // Kaydı ek alanlarla (paylasildi, ekleyen, kaynakBicimi) tohumlanmış kitabın kütüphanesi.
    function kitapliKutuphane(durum, yerel, ek) {
        const ekran = kutuphaneAc(true, true)
        verify(Sinama.kitaplarimTohumla(eklenen, durum, yerel, "", ek || {}))
        tryVerify(() => kart(ekran) !== null)
        waitForRendering(ekran)
        return ekran
    }
    function paylasPenceresiAc(ekran) {
        const menu = menuAc(ekran)
        tryVerify(() => menuOgesi(menu, "menuGruplaPaylas").visible, 5000, JSON.stringify(menu.kayit))
        mouseClick(menuOgesi(menu, "menuGruplaPaylas"))
        const p = ekran.paylasPenceresi
        tryVerify(() => p.opened)
        return p
    }
    function adYaz(metin) {
        const girdi = pencere("paylasAdGirdisi")
        girdi.forceActiveFocus()
        girdi.text = metin
    }
    // Gruptan kartı (rafın sonunda).
    function grupKarti(ekran, kimlik) {
        const liste = findChild(ekran, "kitapListesi")
        liste.positionViewAtEnd()
        liste.forceLayout()
        return canliOge(liste, "grupKarti_" + kimlik)
    }

    function test_paylas_penceresi() {
        const ekran = hazirKitapliKutuphane()
        compare(Sinama.grupCagrilari().paylasilanlar.length, 0)
        const p = paylasPenceresiAc(ekran)
        compare(Sinama.grupCagrilari().paylasilanlar.length, 0)   // pencere açılmadan ve açılınca istek yok
        compare(p.baslik, m.GRUPLA_PAYLAS)
        compare(pencere("paylasMetni").text, m.PAYLAS_METNI)
        // Önizleme kartın küçüğü: üstte "Grupta şöyle görünecek:", altında kalın başlık, biçim rozeti, soluk ad.
        compare(pencere("paylasGorunum").text, m.PAYLAS_GORUNUM.split("%1")[0].trim())
        compare(pencere("paylasOnizlemeBasligi").text, "Örnek Kitap")
        compare(pencere("paylasOnizlemeBicimi").text, "EPUB")
        compare(pencere("paylasOnizleme").Accessible.name.indexOf(m.PAYLAS_GORUNUM.split("%1").join("Örnek Kitap")), 0)
        compare(pencere("paylasAdEtiketi").text, m.PAYLAS_AD_ALANI)
        compare(pencere("paylasAdGirdisi").Accessible.name, m.PAYLAS_AD_ALANI)   // ekran okuyucu odaktaki öğeyi okur
        compare(pencere("paylasAdIpucu").text, m.PAYLAS_AD_IPUCU)
        compare(pencere("paylasDugmesi").text, m.PAYLAS)
        compare(pencere("paylasVazgecDugmesi").text, m.VAZGEC)
        verify(!pencere("paylasHataMetni").visible)
        // Önizleme yazılan adı gösterir (alan son paylaşımın adıyla dolu gelebilir; önce boşaltılır).
        adYaz("")
        compare(pencere("paylasOnizlemeAdi").text, m.PAYLASAN_ADSIZ)
        adYaz("  Ahmet   Bey ")
        compare(pencere("paylasOnizlemeAdi").text, "Ahmet Bey paylaştı")   // sunucuya gideceği gibi
        adYaz("Ahmet")
        compare(pencere("paylasOnizlemeAdi").text, "Ahmet paylaştı")
        // En çok 40 Unicode karakteri (UTF-16 birimi değil: iki birimlik karakter de bir sayılır).
        adYaz("Ş".repeat(45))
        compare(pencere("paylasAdGirdisi").text, "Ş".repeat(40))
        adYaz("\u{1F4D6}".repeat(45))
        compare(pencere("paylasAdGirdisi").text, "\u{1F4D6}".repeat(40))
        adYaz("Ahmet")
        mouseClick(pencere("paylasDugmesi"))
        tryVerify(() => !p.visible)
        compare(Sinama.grupCagrilari().paylasilanlar, [[eklenen, "Ahmet"]])
        compare(KitapVekili.sonPaylasimAdi, "Ahmet")
        // A4 I1: kayıt eşitlenmeden menü paylaşılmış hâlde; yerel bilgi düşünce kaydınki (paylaşılmamış) geçerli.
        const menu = menuAc(ekran)
        verify(menuOgesi(menu, "menuPaylasmayiBirak").visible)
        verify(!menuOgesi(menu, "menuGruplaPaylas").visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !menu.visible)
        Sinama.yerelPaylasimSuresi(1)

        // İkinci açılışta ad dolu; Vazgeç ve Esc istek yapmaz.
        const p2 = paylasPenceresiAc(ekran)
        compare(pencere("paylasAdGirdisi").text, "Ahmet")
        mouseClick(pencere("paylasVazgecDugmesi"))
        tryVerify(() => !p2.visible)
        paylasPenceresiAc(ekran)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !p2.visible)
        wait(100)
        compare(Sinama.grupCagrilari().paylasilanlar.length, 1)
    }

    // Ad sınırı sunucunun saydığı gibi (paylasimAdi: NFC, biçim karakterleri ve fazla boşluk sayılmaz) ve
    // karakter (grafem) bölünmeden; sınırdayken yazılan reddedilir, sondaki silinmez.
    function test_paylas_ad_birlesik_karakter() {
        const ekran = hazirKitapliKutuphane()
        const p = paylasPenceresiAc(ekran)
        const girdi = pencere("paylasAdGirdisi")
        // NFD (macOS dosya adları): "S" + birleşen çengel 40 "Ş" sayılır, harf işaretinden ayrılmaz.
        adYaz("S\u0327".repeat(45))
        compare(girdi.text, "Ş".repeat(40))
        compare(pencere("paylasOnizlemeAdi").text, "Ş".repeat(40) + " paylaştı")
        // Bayrak (iki bölge göstergesi) yarım kalmaz.
        adYaz("\u{1F1F9}\u{1F1F7}".repeat(25))
        compare(girdi.text, "\u{1F1F9}\u{1F1F7}".repeat(20))
        // Sunucunun saymadığı biçim karakteri (ZWJ) sınırdan yemez.
        adYaz("a\u200Db".repeat(25))
        compare(girdi.text, "a\u200Db".repeat(20))
        // Sınırdayken araya yazılan reddedilir: sondaki harf silinmez.
        adYaz("a".repeat(40))
        girdi.insert(5, "b")
        compare(girdi.text, "a".repeat(40))
        // Sığmayan yapıştırmanın sığan başı girer; öncesi ve sonrası durur, imleç girenin sonunda.
        adYaz("a".repeat(30) + "z")
        girdi.insert(30, "x".repeat(20))
        compare(girdi.text, "a".repeat(30) + "x".repeat(9) + "z")
        compare(girdi.cursorPosition, 39)
        // Ad değişince eski hata kalkar.
        adYaz("Ali")
        p.hata = "eski hata"
        girdi.forceActiveFocus()
        girdi.cursorPosition = 3
        keyClick(Qt.Key_X)
        compare(girdi.text, "Alix")
        compare(p.hata, "")
        // Kaydedilen son ad sunucuya gidenle aynı (NFC, boşlukları düzeltilmiş).
        adYaz("  S\u0327ükrü   Öztu\u0308rk ")
        mouseClick(pencere("paylasDugmesi"))
        tryVerify(() => !p.visible)
        compare(Sinama.grupCagrilari().paylasilanlar, [[eklenen, "Şükrü Öztürk"]])
        compare(KitapVekili.sonPaylasimAdi, "Şükrü Öztürk")
    }

    function test_paylas_ag_hatasi() {
        const ekran = hazirKitapliKutuphane()
        Sinama.cevrimdisi(true)
        const p = paylasPenceresiAc(ekran)
        adYaz("Ayşe")
        mouseClick(pencere("paylasDugmesi"))
        tryVerify(() => pencere("paylasHataMetni").visible)
        compare(pencere("paylasHataMetni").text, m.SUNUCUYA_ULASILAMADI)
        verify(p.opened)
        compare(pencere("paylasAdGirdisi").text, "Ayşe")
        verify(!pencere("paylasDugmesi").kapali)   // yeniden denenebilir
        compare(bildirimler.count, 0)              // hata pencerede; ayrıca bildirim yok
        // Yeniden deneme başarılı: pencere kapanır.
        Sinama.cevrimdisi(false)
        mouseClick(pencere("paylasDugmesi"))
        tryVerify(() => !p.visible)
        compare(Sinama.grupCagrilari().paylasilanlar.length, 2)
    }

    function test_cift_tiklama() {
        const ekran = hazirKitapliKutuphane()
        const p = paylasPenceresiAc(ekran)
        const dugme = pencere("paylasDugmesi")
        mouseClick(dugme)
        mouseClick(dugme)
        tryVerify(() => !p.visible)
        wait(200)
        compare(Sinama.grupCagrilari().paylasilanlar.length, 1)

        verify(Sinama.grupTohumla([{ kimlik: grupKitabi, baslik: "Ders notları", paylasan: "Veli" }]))
        tryVerify(() => grupKarti(ekran, grupKitabi) !== null)
        const ekle = findChild(grupKarti(ekran, grupKitabi), "kitapligimaEkleDugmesi")
        mouseClick(ekle)
        mouseClick(ekle)
        tryVerify(() => Sinama.grupCagrilari().eklenenler.length === 1)
        verify(ekle.kapali)   // kayıt gelene dek basılamaz
        wait(200)
        compare(Sinama.grupCagrilari().eklenenler, [grupKitabi])
    }

    function test_birak() {
        const ekran = kitapliKutuphane("hazir", "hazir", { paylasildi: true })
        const k = kart(ekran)
        verify(findChild(k, "paylasimRozeti").visible)
        compare(findChild(k, "paylasimRozeti").text, m.GRUPTA_PAYLASIYORSUN)
        const birak = ekran.birakPenceresi
        mouseClick(menuOgesi(menuAc(ekran), "menuPaylasmayiBirak"))
        tryVerify(() => birak.opened)
        compare(birak.baslik, m.PAYLASMAYI_BIRAK)
        compare(pencere("birakMetni").text, m.BIRAK_METNI)
        mouseClick(pencere("birakVazgecDugmesi"))
        tryVerify(() => !birak.visible)
        compare(Sinama.grupCagrilari().birakilanlar, [])

        // Ağ hatası pencerede kalır; ileti yok, rozet aynı.
        Sinama.cevrimdisi(true)
        mouseClick(menuOgesi(menuAc(ekran), "menuPaylasmayiBirak"))
        tryVerify(() => birak.opened)
        mouseClick(pencere("birakDugmesi"))
        tryVerify(() => pencere("birakHataMetni").visible)
        compare(pencere("birakHataMetni").text, m.SUNUCUYA_ULASILAMADI)
        verify(birak.opened)
        mouseClick(pencere("birakVazgecDugmesi"))
        tryVerify(() => !birak.visible)
        Sinama.cevrimdisi(false)
        compare(bildirimler.count, 0)
        verify(findChild(kart(ekran), "paylasimRozeti").visible)

        // A4 I1 (Android PaylasimDenetcisi + YerelPaylasimlar): başarıda ileti; rozet ve menü kayıt eşitlenmeden yeni
        // hâlde (kayıt hâlâ "paylaşılıyor" diyor).
        const oncekiIstekler = Sinama.grupCagrilari().birakilanlar.length   // ağ hatalı deneme de sayılır
        mouseClick(menuOgesi(menuAc(ekran), "menuPaylasmayiBirak"))
        tryVerify(() => birak.opened)
        mouseClick(pencere("birakDugmesi"))
        tryVerify(() => !birak.visible)
        compare(Sinama.grupCagrilari().birakilanlar.length, oncekiIstekler + 1)
        tryCompare(bildirimler, "count", 1)
        compare(bildirimler.signalArguments[0][0], m.PAYLASIM_BIRAKILDI)
        tryVerify(() => !findChild(kart(ekran), "paylasimRozeti").visible)
        const menu = menuAc(ekran)
        verify(menuOgesi(menu, "menuGruplaPaylas").visible)
        verify(!menuOgesi(menu, "menuPaylasmayiBirak").visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !ekran.kitapMenusu.visible)

        // Yeniden paylaşınca "paylaşıldı" iletisi ve rozet hemen.
        const p = paylasPenceresiAc(ekran)
        adYaz("Ahmet")
        mouseClick(pencere("paylasDugmesi"))
        tryVerify(() => !p.visible)
        tryCompare(bildirimler, "count", 2)
        compare(bildirimler.signalArguments[1][0], m.PAYLASILDI)
        tryVerify(() => findChild(kart(ekran), "paylasimRozeti").visible)

        // Başkası da paylaşıyor: "Gruptan rafında kalır" (bırakıldı değil), bir kez.
        Sinama.grupta(true)
        mouseClick(menuOgesi(menuAc(ekran), "menuPaylasmayiBirak"))
        tryVerify(() => birak.opened)
        mouseClick(pencere("birakDugmesi"))
        tryVerify(() => !birak.visible)
        tryCompare(bildirimler, "count", 3)
        compare(bildirimler.signalArguments[2][0], m.HALA_GRUPTA)
        tryCompare(Bildirim, "metin", m.HALA_GRUPTA)
        tryVerify(() => !findChild(kart(ekran), "paylasimRozeti").visible)

        // Yerel bilgi süresi dolunca düşer: kaydın değeri (paylaşılıyor) yeniden geçerli.
        Sinama.yerelPaylasimSuresi(1)
        tryVerify(() => findChild(kart(ekran), "paylasimRozeti").visible, 5000)
    }

    // Sıra (Android eklenenMenusu ile aynı): paylaşma öğesi, başlık düzenleme (EPUB/TXT; S39), Aslını indir, Kitabı sil.
    function test_menu_kurallari_data() {
        return [
            { tag: "kendi, hazır", durum: "hazir", yerel: "hazir", ek: {}, ogeler: ["menuGruplaPaylas", "menuBilgiDuzenle", "menuAsliniIndir", "menuKitabiSil"] },
            { tag: "hazır değil", durum: "donusturuluyor", yerel: "yok", ek: {}, ogeler: ["menuBilgiDuzenle", "menuAsliniIndir", "menuKitabiSil"] },
            { tag: "gruptan gelen", durum: "hazir", yerel: "hazir", ek: { ekleyen: "grup" }, ogeler: ["menuBilgiDuzenle", "menuAsliniIndir", "menuKitabiSil"] },
            { tag: "PDF", durum: "hazir", yerel: "hazir", ek: { kaynakBicimi: "pdf" }, ogeler: ["menuAsliniIndir", "menuKitabiSil"] },
            { tag: "paylaşılan", durum: "hazir", yerel: "hazir", ek: { paylasildi: true }, ogeler: ["menuPaylasmayiBirak", "menuBilgiDuzenle", "menuAsliniIndir", "menuKitabiSil"] },
            // G32: bırakma biçimden bağımsız (sahip PDF'i arşivden paylaşmış olabilir); G21 yalnız paylaşmayı kısıtlar.
            { tag: "paylaşılan PDF", durum: "hazir", yerel: "hazir", ek: { paylasildi: true, kaynakBicimi: "pdf" }, ogeler: ["menuPaylasmayiBirak", "menuAsliniIndir", "menuKitabiSil"] },
        ]
    }
    function test_menu_kurallari(veri) {
        const ekran = kitapliKutuphane(veri.durum, veri.yerel, veri.ek)
        const menu = menuAc(ekran)
        compare(gorunurMenuOgeleri(menu), veri.ogeler)
        compare(menuOgesi(menu, "menuGruplaPaylas").text, m.GRUPLA_PAYLAS)
        compare(menuOgesi(menu, "menuPaylasmayiBirak").text, m.PAYLASMAYI_BIRAK)
        // Klavyeyle gizli öğeye inilmez.
        keyClick(Qt.Key_Down)
        for (let i = 0; i < 7; ++i) {
            const secili = menu.itemAt(menu.currentIndex)
            verify(secili && secili.visible && secili.height > 0, "gizli öğe seçildi: " + menu.currentIndex)
            keyClick(Qt.Key_Down)
        }
        menu.close()
        tryVerify(() => !menu.visible)
        verify(findChild(kart(ekran), "paylasimRozeti").visible === (veri.ek.paylasildi === true))
    }

    // Sunucuda artık bulunmayan kitap (denetim C-1, Ö-1): kart "Yalnız bu cihazda" der ve açılır; menüde sunucu isteyen
    // öğe yok; silme sorusu gerçeği söyler ve sunucuya istek gitmez.
    function test_yalniz_bu_cihazdaki_kitap_data() {
        return [
            { tag: "EPUB, paylaşılıyordu", ek: { paylasildi: true } },
            { tag: "PDF", ek: { kaynakBicimi: "pdf" } },
        ]
    }
    function test_yalniz_bu_cihazdaki_kitap(veri) {
        const ekran = kitapliKutuphane("hazir", "hazir", veri.ek)
        verify(Sinama.sunucuBosalsin())
        tryVerify(() => kart(ekran) && kartDurumu(ekran).text === "Yalnız bu cihazda", 5000)
        const durum = kartDurumu(ekran)
        verify(!durum.truncated)
        verify(Qt.colorEqual(durum.color, Tema.soluk))
        verify(kart(ekran).Accessible.description.startsWith("Yalnız bu cihazda; sunucuda kopyası yok"))
        verify(!findChild(kart(ekran), "paylasimRozeti").visible)
        const menu = menuAc(ekran)
        compare(gorunurMenuOgeleri(menu), ["menuKitabiSil"])
        verify(!findChild(menu.contentItem, "menuPaylasmaAyraci") || !findChild(menu.contentItem, "menuPaylasmaAyraci").visible)
        mouseClick(menuOgesi(menu, "menuKitabiSil"))
        const sil = ekran.kitapSilPenceresi
        tryVerify(() => sil.opened)
        compare(pencere("kitapSilMetni").text, m.SIL_YALNIZ_BURADA_METNI)
        verify(m.SIL_YALNIZ_BURADA_METNI.length > 0)
        verify(!pencere("kitapSilPaylasilanEk").visible)
        mouseClick(pencere("kitapSilDugmesi"))
        tryVerify(() => kart(ekran) === null)
        compare(Sinama.cagrilar().silinenler.length, 0)
    }

    function test_paylasilan_silme_metni() {
        const ekran = kitapliKutuphane("hazir", "hazir", { paylasildi: true })
        const sil = ekran.kitapSilPenceresi
        mouseClick(menuOgesi(menuAc(ekran), "menuKitabiSil"))
        tryVerify(() => sil.opened)
        compare(pencere("kitapSilMetni").text, m.SIL_METNI)
        verify(pencere("kitapSilPaylasilanEk").visible)
        compare(pencere("kitapSilPaylasilanEk").text, m.SIL_PAYLASILAN_EK)
        mouseClick(pencere("kitapSilVazgecDugmesi"))
        tryVerify(() => !sil.visible)
        // Paylaşılmayan kitapta ek yok.
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir", "", { paylasildi: false }))
        mouseClick(menuOgesi(menuAc(ekran), "menuKitabiSil"))
        tryVerify(() => sil.opened)
        verify(!pencere("kitapSilPaylasilanEk").visible)
        mouseClick(pencere("kitapSilVazgecDugmesi"))
        tryVerify(() => !sil.visible)
    }

    // G2/G30: kitap onayı yokken Kitaplığıma ekle ve Paylaş onay penceresini açar; kabulde istek kendiliğinden sürer.
    function test_onaydan_sonra_ekleme_surer() {
        const ekran = kutuphaneAc(true, false)
        verify(Sinama.grupTohumla([{ kimlik: grupKitabi, baslik: "Ders notları", paylasan: "Veli" }]))
        tryVerify(() => grupKarti(ekran, grupKitabi) !== null)
        const ekle = findChild(grupKarti(ekran, grupKitabi), "kitapligimaEkleDugmesi")
        mouseClick(ekle)
        const onay = ekran.kitapOnayPenceresi
        tryVerify(() => onay.opened)
        compare(Sinama.grupCagrilari().eklenenler, [])
        verify(ekle.kapali)   // onay beklerken de basılamaz
        mouseClick(pencere("kitapOnayKabulDugmesi"))
        tryVerify(() => !onay.visible)
        tryVerify(() => Sinama.grupCagrilari().eklenenler.length === 1)
        compare(Sinama.grupCagrilari().eklenenler, [grupKitabi])
        compare(Sinama.cagrilar().onaylar, [true])
        compare(bildirimler.count, 0)
    }

    // G30: onay sorulurken paylaşma penceresi açık ve meşgul kalır; Vazgeç'te metin pencerede söylenir.
    function test_paylasma_onayi() {
        const ekran = kutuphaneAc(true, false)
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        tryVerify(() => kart(ekran) !== null)
        waitForRendering(ekran)
        const p = paylasPenceresiAc(ekran)
        mouseClick(pencere("paylasDugmesi"))
        const onay = ekran.kitapOnayPenceresi
        tryVerify(() => onay.opened)
        verify(p.opened)
        verify(pencere("paylasDugmesi").kapali)
        mouseClick(pencere("kitapOnayVazgecDugmesi"))
        tryVerify(() => !onay.visible)
        tryVerify(() => pencere("paylasHataMetni").visible)
        compare(pencere("paylasHataMetni").text, "Paylaşmak için kitap ekleme onayı gerekiyor.")
        verify(!pencere("paylasDugmesi").kapali)
        compare(Sinama.grupCagrilari().paylasilanlar.length, 0)
        // Yeniden: kabul edilince paylaşılır, pencere kapanır.
        mouseClick(pencere("paylasDugmesi"))
        tryVerify(() => onay.opened)
        mouseClick(pencere("kitapOnayKabulDugmesi"))
        tryVerify(() => !p.visible)
        compare(Sinama.grupCagrilari().paylasilanlar.length, 1)
    }

    function test_onay_geri_cek() {
        verify(Sinama.kitapSifirla(true, true))
        Gezgin.kok("AyarlarEkrani", { sekme: "esitleme" })
        tryVerify(() => findChild(yigin, "kitaplarimPaneli") !== null, 5000)
        const panel = findChild(yigin, "kitaplarimPaneli")
        tryVerify(() => panel.visible)
        compare(findChild(panel, "kitapAlaniSatiri").text, "Kitap alanı: 13 MB / 5 GB")
        const dugme = findChild(panel, "onayGeriCekDugmesi")
        compare(dugme.text, m.ONAY_GERI_CEK)
        waitForRendering(panel)
        const p = panel.geriCekPenceresi
        mouseClick(dugme)
        tryVerify(() => p.opened)
        compare(p.baslik, m.ONAY_GERI_CEK)
        compare(pencere("geriCekMetni").text, m.ONAY_GERI_CEK_METNI)
        mouseClick(pencere("geriCekVazgecDugmesi"))
        tryVerify(() => !p.visible)
        wait(100)
        compare(Sinama.cagrilar().onaylar, [])
        verify(panel.visible)

        mouseClick(dugme)
        tryVerify(() => p.opened)
        mouseClick(pencere("geriCekOnayDugmesi"))
        tryVerify(() => Sinama.cagrilar().onaylar.length === 1)
        compare(Sinama.cagrilar().onaylar, [false])
        tryVerify(() => !panel.visible)
    }

    // ---- M12 / R22: boş raf ipucu ----

    function ipucu(ekran) { return findChild(ekran, "kitaplarimIpucu") }
    function ipucuGorunur(ekran) { const i = ipucu(ekran); return i !== null && i.visible && i.height > 0 }
    // İpucu bütünüyle açıldı ve liste yerine oturdu. Açılırken (160 ms) boyu kısa ve kırpılıdır, liste başlığı da kayar:
    // o arada metnin ortasına giden tıklama boşa düşebilir. Ekran açıkken beliren ipucuna basmadan önce beklenir (eşitleme açıkken
    // kayıtlar ekrandan önce okunmuştur, ipucu canlanmadan tam boyda kurulur).
    function ipucuOtursun(ekran) {
        const liste = findChild(ekran, "kitapListesi")
        tryVerify(() => {
            const i = ipucu(ekran)
            return i !== null && i.visible && i.height === i.acikYukseklik && !isPolishScheduled(sinama.Window.window)
                   && Math.abs(liste.contentY - liste.headerItem.y) < 0.5
        })
    }

    function test_bos_raf_ipucu() {
        const ekran = kutuphaneAc(true, true)
        tryVerify(() => ipucuGorunur(ekran))
        const i = ipucu(ekran)
        compare(findChild(i, "kitaplarimIpucuMetni").text, m.KITAPLARIM_BOS)
        const satir = findChild(i, "kitaplarimIpucuSatiri")
        compare(satir.Accessible.name, m.KITAPLARIM_BOS)
        compare(satir.Accessible.role, Accessible.Button)
        const kapat = findChild(i, "ipucuKapatDugmesi")
        compare(kapat.Accessible.name, m.IPUCU_KAPAT)
        verify(kapat.activeFocusOnTab && satir.activeFocusOnTab)   // satır ve × iki ayrı odak
        verify(!findChild(satir, "ipucuKapatDugmesi"))
        // Yalnız "Tümü"de.
        mouseClick(findChild(ekran, "suzgec_okunuyor"))
        tryVerify(() => !ipucuGorunur(ekran))
        mouseClick(findChild(ekran, "suzgec_tumu"))
        ipucuOtursun(ekran)
        // Tıklama "Kitap ekle"yi açar (Markdown M11: önce Kitap ekle penceresi).
        mouseClick(findChild(i, "kitaplarimIpucuMetni"))
        tryVerify(() => ekran.kitapEklePenceresi.opened)
        verify(!ekran.kitapSecici.visible)
        ekran.kitapEklePenceresi.close()
        tryVerify(() => !ekran.kitapEklePenceresi.visible)
        verify(ipucuGorunur(ekran))   // pencerenin açılması bayrak koymaz
        verify(!Ayarlar.kitaplarimIpucuKapandi)
        // Klavyeyle de.
        sinama.Window.window.requestActivate()
        satir.forceActiveFocus()
        keyClick(Qt.Key_Space)
        tryVerify(() => ekran.kitapEklePenceresi.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !ekran.kitapEklePenceresi.visible)
        verify(!ekran.kitapSecici.visible)
    }

    function test_ipucu_esitleme_kapaliyken() {
        const ekran = kutuphaneAc(false, false)
        ipucuOtursun(ekran)
        mouseClick(findChild(ipucu(ekran), "kitaplarimIpucuMetni"))
        verify(!ekran.kitapSecici.visible)
        compare(Bildirim.metin, m.ESITLEME_KAPALI)
    }

    function test_ipucu_kapatilinca_kalici() {
        const ekran = kutuphaneAc(true, true)
        tryVerify(() => ipucuGorunur(ekran))
        waitForRendering(ekran)
        mouseClick(findChild(ipucu(ekran), "ipucuKapatDugmesi"))
        tryVerify(() => !ipucuGorunur(ekran))
        verify(Ayarlar.kitaplarimIpucuKapandi)
        verify(!ekran.kitapSecici.visible)   // × satırın tıklaması değil
        // Uygulama yeniden açılmış gibi: veri iş parçacığı yeniden başlar, ipucu dönmez.
        verify(Sinama.yenidenBaslat())
        Gezgin.kok("Kutuphane")
        tryVerify(() => findChild(yigin, "kutuphaneEkrani") !== null && findChild(yigin, "kutuphaneEkrani").model.yuklendi)
        wait(200)
        verify(!ipucuGorunur(findChild(yigin, "kutuphaneEkrani")))
        verify(!KitapVekili.rafIpucu)
    }

    // A1 kapanış m1(a): sayfa biraz aşağı kaydırılmışken × basılınca görünüm en üste atlamaz: "Rafım" satırı (süzgeç
    // düğmeleri) ekranda yerinde kalır, ipucu kapanır.
    function test_ipucu_kapaninca_gorunum_yerinde_data() {
        return [{ tag: "30 px (Rafım görünür)", kayma: 30 }, { tag: "100 px", kayma: 100 }]
    }
    function test_ipucu_kapaninca_gorunum_yerinde(veri) {
        Varlik.kulliyatGerek(sinama)
        sinama.height = 620
        try {
            const ekran = kutuphaneAc(true, true)
            tryVerify(() => ipucuGorunur(ekran))
            waitForRendering(ekran)
            const liste = findChild(ekran, "kitapListesi")
            liste.contentY = liste.originY + veri.kayma
            waitForRendering(ekran)
            const tumu = findChild(ekran, "suzgec_tumu")
            const once = tumu.mapToItem(ekran, 0, 0).y
            mouseClick(findChild(ipucu(ekran), "ipucuKapatDugmesi"))
            tryVerify(() => !ipucuGorunur(ekran))
            wait(300)   // kapanma canlandırması ve sonraki callLater'lar
            fuzzyCompare(tumu.mapToItem(ekran, 0, 0).y, once, 1)
        } finally {
            sinama.height = 900
        }
    }

    // A1 kapanış m1(b): ilk kitap Gruptan'dan klavyeyle eklenince odak yeni karta geçer; aynı anda ipucunun kapanma
    // canlandırması başlık boyunu kısaltsa da kart görünür alanda kalır.
    function test_ilk_gruptan_eklemede_kart_gorunur_kalir() {
        sinama.height = 620
        try {
            const ekran = kutuphaneAc(true, true)
            tryVerify(() => ipucuGorunur(ekran))
            verify(Sinama.grupTohumla([{ kimlik: grupKitabi, baslik: "Ders notları", paylasan: "Veli" }]))
            tryVerify(() => grupKarti(ekran, grupKitabi) !== null)
            const liste = findChild(ekran, "kitapListesi")
            sinama.Window.window.requestActivate()
            const dugme = findChild(grupKarti(ekran, grupKitabi), "kitapligimaEkleDugmesi")
            dugme.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            tryVerify(() => Sinama.grupCagrilari().eklenenler.length === 1)
            verify(Sinama.kitaplarimTohumla(grupKitabi, "hazir", "hazir", "", { ekleyen: "grup" }))
            tryVerify(() => !ipucuGorunur(ekran))
            let k = null
            tryVerify(() => {
                const o = sinama.Window.window.activeFocusItem
                return o && o.objectName === "kart_" + grupKitabi && (k = o) !== null
            }, 5000)
            wait(400)   // canlandırma bitsin
            const ust = k.mapToItem(liste, 0, 0).y
            verify(ust >= 0 && ust + k.height <= liste.height + 1, "kart görünür alanda değil: " + ust)
        } finally {
            sinama.height = 900
        }
    }

    // A1 kapanış m2: × (klavyeyle) ipucunu kapatınca odak pencere köküne düşmez, "Kitap ekle" düğmesine geçer.
    function test_ipucu_kapatinca_odak_kaybolmaz() {
        const ekran = kutuphaneAc(true, true)
        tryVerify(() => ipucuGorunur(ekran))
        waitForRendering(ekran)
        sinama.Window.window.requestActivate()
        const kapat = findChild(ipucu(ekran), "ipucuKapatDugmesi")
        kapat.forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Space)
        tryVerify(() => !ipucuGorunur(ekran))
        compare(sinama.Window.window.activeFocusItem, findChild(ekran, "kitapEkleDugmesi"))
    }

    // A1 kapanış m3: dar alanda ipucu metni "…" ile kesilmez, sarılır (Android gibi); satır metni taşır.
    function test_dar_alanda_ipucu_sarilir() {
        sinama.width = 640
        const ekran = kutuphaneAc(true, true)
        tryVerify(() => ipucuGorunur(ekran))
        waitForRendering(ekran)
        const metin = findChild(ipucu(ekran), "kitaplarimIpucuMetni")
        verify(!metin.truncated)
        verify(metin.lineCount >= 2)
        const satir = findChild(ipucu(ekran), "kitaplarimIpucuSatiri")
        verify(satir.height >= metin.height)
        verify(satir.height >= 52)
    }

    // Raf ilk kez dolu gelince (başka cihazdan ya da Gruptan) bayrak konur; raf sonra boşalsa da ipucu dönmez.
    function test_ilk_kitaptan_sonra_ipucu_donmez() {
        const ekran = kutuphaneAc(true, true)
        tryVerify(() => ipucuGorunur(ekran))
        verify(Sinama.kitaplarimTohumla(eklenen, "donusturuluyor", "yok"))
        tryVerify(() => !ipucuGorunur(ekran))
        verify(Ayarlar.kitaplarimIpucuKapandi)
        verify(Sinama.kitaplarimSil(eklenen))
        tryVerify(() => KitapVekili.kitaplar.length === 0)
        wait(100)
        verify(!ipucuGorunur(ekran))
    }

    // Yükleme sürerken şerit söyler (ipucu yok); ilk başarılı ekleme bayrağı kaydı beklemeden koyar.
    function test_eklemede_ipucu_kalkar() {
        const ekran = kutuphaneAc(true, true)
        tryVerify(() => ipucuGorunur(ekran))
        const serit = findChild(ekran, "kitapEklemeSeridi")
        Sinama.parcalariTut()
        ekran.kitaplariEkle([Sinama.dosyaYaz("ilk.txt", 9 * 1024 * 1024)])
        tryVerify(() => serit.visible)
        tryVerify(() => !ipucuGorunur(ekran))
        verify(!Ayarlar.kitaplarimIpucuKapandi)
        Sinama.parcaBirak(10)
        tryVerify(() => !serit.visible)
        verify(Ayarlar.kitaplarimIpucuKapandi)
        compare(KitapVekili.kitaplar.length, 0)   // kayıt daha gelmedi
        wait(100)
        verify(!ipucuGorunur(ekran))
    }

    // Kayıtlar okunmadan (veri servisi hazır değil) ipucu görünmez.
    function test_kayitlar_okunmadan_ipucu_yok() {
        const ekran = kutuphaneAc(true, true)
        tryVerify(() => KitapVekili.rafIpucu)
        Sinama.veriyiDurdur()
        verify(!KitapVekili.rafIpucu)
        verify(Sinama.kitapSifirla(true, true))
        tryVerify(() => KitapVekili.rafIpucu)
    }

    // ---- M13: "Kitaplarım'a eklendi" ----

    function kartGorunur(ekran, kimlik) {
        const liste = findChild(ekran, "kitapListesi")
        const k = canliOge(liste, "kart_" + kimlik)
        if (!k || !k.visible)
            return false
        const y = k.mapToItem(liste, 0, 0).y
        return y >= 0 && y + k.height <= liste.height
    }

    // Kısa eklemede raf kitaba geçer (Kitaplarım'daki kartı görünür olur), ileti çıkmaz.
    function test_kisa_eklemede_rafa_gecer() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(3000)
        ekran.kitaplariEkle([Sinama.dosyaYaz("kisa.txt")])
        tryVerify(() => KitapVekili.sonEklenen.length > 0)
        const kimlik = KitapVekili.sonEklenen
        verify(!kartGorunur(ekran, kimlik))
        verify(Sinama.kitaplarimTohumla(kimlik, "donusturuluyor", "yok"))
        tryVerify(() => kartGorunur(ekran, kimlik))
        compare(KitapVekili.sonEklenen, "")
        wait(3300)
        compare(bildirimler.count, 0)
    }

    // Uzun yüklemede (geçiş süresi doldu) ileti hemen çıkar, raf yerinde kalır.
    function test_uzun_yuklemede_ileti() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(200)
        Sinama.parcalariTut()
        ekran.kitaplariEkle([Sinama.dosyaYaz("uzun.txt", 9 * 1024 * 1024)])
        tryVerify(() => Sinama.cagrilar().yukleme === 1)
        wait(400)
        Sinama.parcaBirak(10)
        tryCompare(bildirimler, "count", 1)
        compare(bildirimler.signalArguments[0][0], "Kitaplarım'a eklendi: uzun.txt")
        compare(Bildirim.metin, "Kitaplarım'a eklendi: uzun.txt")
        compare(KitapVekili.sonEklenen, "")
    }

    // Raf süresinde kitaba geçmezse (kayıt gelmedi ya da Kütüphane önde değil) ileti o anda çıkar.
    function test_rafa_gecilmezse_ileti() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(300)
        ekran.kitaplariEkle([Sinama.dosyaYaz("gecmeyen.txt")])
        tryVerify(() => KitapVekili.sonEklenen.length > 0)
        compare(bildirimler.count, 0)
        tryCompare(bildirimler, "count", 1)
        compare(bildirimler.signalArguments[0][0], "Kitaplarım'a eklendi: gecmeyen.txt")
        compare(KitapVekili.sonEklenen, "")
    }

    // Art arda iki eklemede ikisi de söylenir: ikinci ileti birincisi daha ekrandayken gelirse ikisini birlikte anar.
    function test_art_arda_iki_eklemede_ikisi_de() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(300)
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.txt"), Sinama.dosyaYaz("iki.txt")])
        tryCompare(bildirimler, "count", 2)
        compare(bildirimler.signalArguments[0][0], "Kitaplarım'a eklendi: bir.txt")
        compare(bildirimler.signalArguments[1][0], "Kitaplarım'a eklendi: bir.txt, iki.txt")
        compare(Bildirim.metin, "Kitaplarım'a eklendi: bir.txt, iki.txt")
    }

    // A1 kapanış m4: birleşik ileti en çok son 3 adı anar.
    function test_eklendi_iletisi_en_cok_uc_ad() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(300)
        ekran.kitaplariEkle(["a", "b", "c", "d", "e"].map((x) => Sinama.dosyaYaz(x + ".txt")))
        tryCompare(bildirimler, "count", 5, 10000)
        compare(bildirimler.signalArguments[2][0], "Kitaplarım'a eklendi: a.txt, b.txt, c.txt")
        compare(bildirimler.signalArguments[4][0], "Kitaplarım'a eklendi: c.txt, d.txt, e.txt")
    }

    // A1 kapanış m4: araya vekilin başka bir iletisi (yükleme hatası) girince sonraki "eklendi" eski adı yeniden anmaz.
    function test_araya_baska_ileti_girince_eski_ad_anilmaz() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(1)   // raf geçmez: hemen söylenir
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.txt")])
        tryCompare(bildirimler, "count", 1)
        compare(bildirimler.signalArguments[0][0], "Kitaplarım'a eklendi: bir.txt")
        Sinama.yuklemeHatasi("cok_fazla_yukleme")
        ekran.kitaplariEkle([Sinama.dosyaYaz("hatali.txt")])
        tryCompare(bildirimler, "count", 2)
        Sinama.yuklemeHatasi("")
        ekran.kitaplariEkle([Sinama.dosyaYaz("iki.txt")])
        tryCompare(bildirimler, "count", 3)
        compare(bildirimler.signalArguments[2][0], "Kitaplarım'a eklendi: iki.txt")
    }

    // Eşlik düzeltme m7: ekrandaki "eklendi" iletisinin yerini vekil dışından bir ileti (Bildirim.goster: yer imi,
    // eşitleme, işaret) aldıysa da sonraki "eklendi" eski adı anmaz.
    function test_baska_bildirim_girince_eski_ad_anilmaz() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(1)
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.txt")])
        tryCompare(bildirimler, "count", 1)
        Bildirim.goster("Yer imi eklendi")
        ekran.kitaplariEkle([Sinama.dosyaYaz("iki.txt")])
        tryCompare(bildirimler, "count", 2)
        compare(bildirimler.signalArguments[1][0], "Kitaplarım'a eklendi: iki.txt")
    }

    // Raf geçince bekleyenlerin hepsi görülmüş sayılır (Kitaplarım hepsini gösterir).
    function test_rafa_gecince_bekleyenlerin_hepsi_goruldu() {
        const ekran = kutuphaneAc(true, true)
        Sinama.gecisSuresi(3000)
        ekran.kitaplariEkle([Sinama.dosyaYaz("bir.txt"), Sinama.dosyaYaz("iki.txt")])
        tryVerify(() => Sinama.cagrilar().yukleme === 2 && !findChild(ekran, "kitapEklemeSeridi").visible)
        tryVerify(() => KitapVekili.sonEklenen.length > 0)
        const kimlik = KitapVekili.sonEklenen
        verify(Sinama.kitaplarimTohumla(kimlik, "donusturuluyor", "yok"))
        tryVerify(() => kartGorunur(ekran, kimlik))
        wait(3300)
        compare(bildirimler.count, 0)
    }

    function test_onaysizken_ayarlarda_satir_yok() {
        verify(Sinama.kitapSifirla(true, false))
        Gezgin.kok("AyarlarEkrani", { sekme: "esitleme" })
        tryVerify(() => findChild(yigin, "kitaplarimPaneli") !== null, 5000)
        tryVerify(() => Sinama.cagrilar().toplam === 1)   // onay durumu soruldu
        wait(100)
        verify(!findChild(yigin, "kitaplarimPaneli").visible)
    }

    // ---- PDF kartı ve başlık düzenleme (Aşama 3, Görev 13) ----

    Component {
        id: sahteOkuma
        Item { objectName: "sahteOkuma"; property string kitap }
    }
    readonly property string yarida: "Çeviri yarıda kaldı; sunucu sahibi yeniden deneyecek."
    // Sahibin eklediği PDF kaydı: inmiş hâlde (yerel "hazir") paket fikstürden, özeti kayıtta.
    function pdfTohumla(durum, yerel, ek) {
        const tam = { kaynakBicimi: "pdf", pdf: { sayfa: 312, biten: 140, tahminiSn: 600 } }
        if (yerel === "hazir")
            tam.paketOzeti = Sinama.fiksturOzeti(eklenen)
        for (const a in (ek || {}))
            tam[a] = ek[a]
        verify(Sinama.kitaplarimTohumla(eklenen, durum, yerel, durum === "hata" ? yarida : "", tam))
    }
    function kartDurumu(ekran) { return findChild(kart(ekran), "kartDurumu") }

    // Kartın dört durumu: metin, renk (yalnız hata kırmızı; kontrol uyarısı soluk), rozet "PDF" ve ekran okuyucu adı.
    function test_pdf_kart_durumlari_data() {
        return [
            { tag: "dönüşüyor", durum: "donusturuluyor", yerel: "hazir", ek: {}, metin: "Dönüştürülüyor · 140/312 sayfa", hata: false, acilir: true },
            { tag: "durakladı", durum: "duraklatildi", yerel: "hazir", ek: { pdf: { sayfa: 312, biten: 200, neden: "kota" } }, metin: m.DURAKLADI, hata: false, acilir: true },
            { tag: "kontrol", durum: "hazir", yerel: "hazir", ek: { denetimOzeti: { kontrol: 2, denetlenemedi: 0, taranmis: false } }, metin: "2 sayfa kontrol edilmeli", hata: false, acilir: true },
            { tag: "hata", durum: "hata", yerel: "yok", ek: {}, metin: "Çeviri yarıda kaldı; sunucu sahibi yeniden deneyecek.", hata: true, acilir: false },
        ]
    }
    function test_pdf_kart_durumlari(veri) {
        const ekran = kutuphaneAc(true, true)
        pdfTohumla(veri.durum, veri.yerel, veri.ek)
        tryVerify(() => kart(ekran) !== null)
        tryCompare(kartDurumu(ekran), "text", veri.metin)
        const k = kart(ekran)
        compare(findChild(k, "bicimRozeti").text, "PDF")
        compare(k.acilabilir, veri.acilir)
        verify(Qt.colorEqual(kartDurumu(ekran).color, veri.hata ? Tema.hata : Tema.soluk), String(kartDurumu(ekran).color))
        compare(k.Accessible.name, "Örnek Kitap, PDF, " + veri.metin)
        compare(findChild(k, "kartKapagi").perde, !veri.acilir)
    }

    // A3-45: taranmış hazır PDF'in kartında kısa metin, kesilmeden (masaüstü hücresi 150–174 px: rozetin yanında en
    // çok iki satır); tam metin üstüne gelince ipucunda ve ekran okuyucunun açıklamasında (menü yolundan önce). Kısa
    // metni olmayan kartta ipucu yok.
    function test_pdf_taranmis_karti() {
        Varlik.kulliyatGerek(sinama)
        const ekran = kutuphaneAc(true, true)
        pdfTohumla("hazir", "hazir", { denetimOzeti: { kontrol: 2, denetlenemedi: 1, taranmis: true } })
        tryVerify(() => kart(ekran) !== null)
        tryCompare(kartDurumu(ekran), "text", m.PDF_TARANMIS_KART)
        const k = kart(ekran), durum = kartDurumu(ekran)
        verify(durum.lineCount <= 2, String(durum.lineCount))
        verify(!durum.truncated)
        verify(Qt.colorEqual(durum.color, Tema.soluk))
        compare(k.Accessible.name, "Örnek Kitap, PDF, " + m.PDF_TARANMIS_KART)
        compare(k.Accessible.description, m.PDF_TARANMIS + ". " + m.KITAP_MENUSU_IPUCU)
        compare(durum.ToolTip.text, m.PDF_TARANMIS)
        verify(!durum.ToolTip.visible)
        mouseMove(durum, 4, durum.height / 2)
        tryVerify(() => durum.ToolTip.visible, 3000)
        mouseMove(ekran, ekran.width / 2, 10)
        tryVerify(() => !durum.ToolTip.visible)
        // Kontrol uyarısında kısa/uzun ayrımı yok: ipucu yok, açıklama yalnız menü yolu.
        pdfTohumla("hazir", "hazir", { denetimOzeti: { kontrol: 2, denetlenemedi: 1, taranmis: false } })
        tryCompare(kartDurumu(ekran), "text", "2 sayfa kontrol edilmeli")
        compare(kart(ekran).Accessible.description, m.KITAP_MENUSU_IPUCU)
        compare(kartDurumu(ekran).ToolTip.text, "")
    }

    // PDF kartının menüsü yalnız "Aslını indir…" ve "Kitabı sil": çeviri başlatan, sürdüren ya da başlık düzenleyen
    // öğe yok (başlığı sahip düzeltir, S39). Silme sorusu PDF metniyle (kitap yeniden eklenemeyebilir).
    function test_pdf_kart_menusu_data() {
        return [
            { tag: "hazır", durum: "hazir", yerel: "hazir" },
            { tag: "dönüşüyor", durum: "donusturuluyor", yerel: "hazir" },
            { tag: "durakladı", durum: "duraklatildi", yerel: "yok" },
        ]
    }
    function test_pdf_kart_menusu(veri) {
        const ekran = kutuphaneAc(true, true)
        pdfTohumla(veri.durum, veri.yerel)
        tryVerify(() => kart(ekran) !== null)
        waitForRendering(ekran)
        const menu = menuAc(ekran)
        compare(gorunurMenuOgeleri(menu), ["menuAsliniIndir", "menuKitabiSil"])
        let gorunen = 0
        for (let i = 0; i < menu.count; ++i)
            if (menu.itemAt(i).visible && menu.itemAt(i).height > 0 && menu.itemAt(i).text)
                ++gorunen
        compare(gorunen, 2)   // listede olmayan başka öğe de yok
        const sil = ekran.kitapSilPenceresi
        mouseClick(menuOgesi(menu, "menuKitabiSil"))
        tryVerify(() => sil.opened)
        compare(pencere("kitapSilMetni").text, m.SIL_PDF_METNI)
        mouseClick(pencere("kitapSilVazgecDugmesi"))
        tryVerify(() => !sil.visible)
        compare(Sinama.cagrilar().silinenler.length, 0)
    }

    // En az bir bölümü inmiş PDF çeviri sürerken açılır; kart ilerlemeyi göstermeyi sürdürür. Hiç bölümü inmemişse karta
    // basmak okumayı açmaz, nedenini söyler.
    function test_kismi_kitap_acilir() {
        const ekran = kutuphaneAc(true, true)
        ekran.okumaEkrani = sahteOkuma
        pdfTohumla("donusturuluyor", "yok", { pdf: { sayfa: 312, biten: 0 } })
        tryVerify(() => kart(ekran) !== null)
        tryCompare(kartDurumu(ekran), "text", "Dönüştürülüyor · 0/312 sayfa")
        verify(!kart(ekran).acilabilir)
        mouseClick(kart(ekran), 20, 20)
        verify(Bildirim.acik)
        compare(Bildirim.metin, m.HENUZ_HAZIR_DEGIL)
        compare(yigin.depth, 1)

        pdfTohumla("donusturuluyor", "hazir", { pdf: { sayfa: 312, biten: 40 } })
        tryCompare(kartDurumu(ekran), "text", "Dönüştürülüyor · 40/312 sayfa")
        verify(kart(ekran).acilabilir)
        compare(KitapVekili.acilmazNedeni(eklenen), "")
        Bildirim.acik = false
        mouseClick(kart(ekran), 20, 20)
        tryCompare(yigin, "depth", 2)
        compare(yigin.currentItem.objectName, "sahteOkuma")
        compare(yigin.currentItem.kitap, eklenen)
        verify(!Bildirim.acik)
        tryVerify(() => !yigin.busy)
        yigin.pop()
        tryCompare(yigin, "depth", 1)
        tryVerify(() => !yigin.busy)   // geçiş bitmeden sınama biterse sonrakinin Kütüphane'si eski ekranla karışır
        // Duraklayınca da açılır.
        pdfTohumla("duraklatildi", "hazir", { pdf: { sayfa: 312, biten: 40, neden: "gunluk" } })
        tryCompare(kartDurumu(ekran), "text", m.DURAKLADI)
        compare(KitapVekili.acilmazNedeni(eklenen), "")
    }

    function bilgiPenceresiAc(ekran) {
        const menu = menuAc(ekran)
        tryVerify(() => menuOgesi(menu, "menuBilgiDuzenle").visible)
        compare(menuOgesi(menu, "menuBilgiDuzenle").text, m.BILGI_DUZENLE)
        mouseClick(menuOgesi(menu, "menuBilgiDuzenle"))
        const p = ekran.bilgiPenceresi
        tryVerify(() => p.opened)
        return p
    }
    function kartBasligi(ekran) { const k = kart(ekran); return k ? k.Accessible.name.split(", ")[0] : "" }

    // S20/S39: EPUB/TXT kitabında başlık ve yazar düzenlenir. Alanlar kaydın adıyla dolu; Enter kaydeder, Esc vazgeçer;
    // değişmeyen bilgi sunucuya gitmez; kaydedince kart kaydın yeni adını gösterir; boş bırakılan alan kitabın kendi
    // bilgisine döner. Alan en çok 200 karakter (sunucunun saydığı gibi).
    function test_bilgi_duzenle() {
        const ekran = hazirKitapliKutuphane()
        const p = bilgiPenceresiAc(ekran)
        compare(p.baslik, m.BILGI_DUZENLE)
        compare(pencere("bilgiBaslikEtiketi").text, m.BASLIK_ALANI)
        compare(pencere("bilgiYazarEtiketi").text, m.YAZAR_ALANI)
        compare(pencere("bilgiIpucu").text, m.BILGI_IPUCU)
        compare(pencere("bilgiKaydetDugmesi").text, m.KAYDET)
        compare(pencere("bilgiVazgecDugmesi").text, m.VAZGEC)
        verify(!pencere("bilgiHataMetni").visible)
        const baslik = pencere("bilgiBaslikGirdisi"), yazar = pencere("bilgiYazarGirdisi")
        compare(baslik.text, "Örnek Kitap")
        compare(yazar.text, "Örnek Yazar")
        tryVerify(() => baslik.activeFocus)
        // Ekran okuyucu odaktaki alanı adıyla, ipucuyla okur.
        compare(baslik.Accessible.name, m.BASLIK_ALANI)
        compare(yazar.Accessible.name, m.YAZAR_ALANI)
        compare(baslik.Accessible.description, m.BILGI_IPUCU)
        // Sekme sırası: başlık → yazar → Vazgeç → Kaydet → başlık.
        keyClick(Qt.Key_Tab)
        verify(yazar.activeFocus)
        keyClick(Qt.Key_Tab)
        verify(pencere("bilgiVazgecDugmesi").activeFocus)
        keyClick(Qt.Key_Tab)
        verify(pencere("bilgiKaydetDugmesi").activeFocus)
        keyClick(Qt.Key_Tab)
        verify(baslik.activeFocus)
        // Değişmeden Kaydet: istek yok, pencere kapanır.
        keyClick(Qt.Key_Return)
        tryVerify(() => !p.visible)
        wait(50)
        compare(Sinama.bilgiCagrilari().length, 0)

        // Esc vazgeçer: yazılan gitmez.
        bilgiPenceresiAc(ekran)
        baslik.text = "Vazgeçilen"
        keyClick(Qt.Key_Escape)
        tryVerify(() => !p.visible)
        compare(Sinama.bilgiCagrilari().length, 0)

        // Sınır: 200 karakter (iki birimlik karakter bir sayılır).
        bilgiPenceresiAc(ekran)
        compare(baslik.text, "Örnek Kitap")   // vazgeçilen yazı kalmadı
        baslik.text = "Ş".repeat(205)
        compare(baslik.text, "Ş".repeat(200))
        baslik.text = "\u{1F4D6}".repeat(205)
        compare(baslik.text, "\u{1F4D6}".repeat(200))

        // Enter kaydeder: kart kaydın yeni adını gösterir.
        baslik.text = "Fener Defteri"
        yazar.forceActiveFocus()
        yazar.text = "N. Kaya"
        keyClick(Qt.Key_Return)
        tryVerify(() => !p.visible)
        compare(Sinama.bilgiCagrilari(), [[eklenen, "Fener Defteri", "N. Kaya"]])
        tryVerify(() => kartBasligi(ekran) === "Fener Defteri", 5000, "kart yeni adı göstermedi")
        compare(bildirimler.count, 0)
        // Yeniden açılınca kaydın yeni adıyla.
        bilgiPenceresiAc(ekran)
        compare(baslik.text, "Fener Defteri")
        compare(yazar.text, "N. Kaya")
        // İkisi de boş: kitabın kendi bilgisi (sunucu kaydı özgün adla yazar).
        baslik.text = ""
        yazar.text = "   "
        mouseClick(pencere("bilgiKaydetDugmesi"))
        tryVerify(() => !p.visible)
        compare(Sinama.bilgiCagrilari()[1], [eklenen, "", "   "])
        tryVerify(() => kartBasligi(ekran) === "Örnek Kitap", 5000)
    }

    // Ağ hatasında pencere açık kalır, hata içinde söylenir (ayrıca bildirim yok), yazılan kaybolmaz; yazınca hata
    // kalkar; yeniden deneme başarılıysa kapanır.
    function test_bilgi_duzenle_ag_hatasi() {
        const ekran = hazirKitapliKutuphane()
        Sinama.bilgiUlasilamaz(true)
        const p = bilgiPenceresiAc(ekran)
        const baslik = pencere("bilgiBaslikGirdisi")
        baslik.text = "Yeni Ad"
        mouseClick(pencere("bilgiKaydetDugmesi"))
        tryVerify(() => pencere("bilgiHataMetni").visible)
        compare(pencere("bilgiHataMetni").text, m.SUNUCUYA_ULASILAMADI)
        compare(pencere("bilgiHataMetni").Accessible.role, Accessible.AlertMessage)
        verify(p.opened)
        compare(baslik.text, "Yeni Ad")
        compare(pencere("bilgiYazarGirdisi").text, "Örnek Yazar")
        verify(!pencere("bilgiKaydetDugmesi").kapali)
        compare(bildirimler.count, 0)
        baslik.forceActiveFocus()
        baslik.cursorPosition = baslik.text.length
        keyClick(Qt.Key_X)
        compare(baslik.text, "Yeni Adx")
        verify(!pencere("bilgiHataMetni").visible)
        Sinama.bilgiUlasilamaz(false)
        keyClick(Qt.Key_Return)
        tryVerify(() => !p.visible)
        compare(Sinama.bilgiCagrilari(), [[eklenen, "Yeni Ad", "Örnek Yazar"], [eklenen, "Yeni Adx", "Örnek Yazar"]])
    }

    // Kaydederken meşgul (durum vekilde): düğmeler kapalı, alanlar salt okunur, Esc ve ikinci basış bir şey yapmaz;
    // pencere kapatılıp yeniden açılsa da meşgul görünür. Yanıt gelince kapanır.
    function test_bilgi_duzenle_mesgul() {
        const ekran = hazirKitapliKutuphane()
        Sinama.parcalariTut()   // bilgi yanıtı da tutulur
        const p = bilgiPenceresiAc(ekran)
        const baslik = pencere("bilgiBaslikGirdisi")
        baslik.text = "Bekleyen Ad"
        mouseClick(pencere("bilgiKaydetDugmesi"))
        tryVerify(() => pencere("bilgiKaydetDugmesi").kapali)
        verify(pencere("bilgiVazgecDugmesi").kapali)
        verify(baslik.readOnly)
        compare(KitapVekili.bilgiYazilanlar, [eklenen])
        mouseClick(pencere("bilgiKaydetDugmesi"))
        keyClick(Qt.Key_Return)
        keyClick(Qt.Key_Escape)
        wait(100)
        verify(p.opened)
        Sinama.parcaBirak(1)
        tryVerify(() => !p.visible)
        tryCompare(KitapVekili, "bilgiYazilanlar", [])
        compare(Sinama.bilgiCagrilari().length, 1)
    }
}
