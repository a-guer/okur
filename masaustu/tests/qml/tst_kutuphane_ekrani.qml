import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Kütüphane ekranı: gerçek pencerede tuval düzeni (uyarısız), cam bağlantısı, soluk öğeler, süzgeçler, ızgara,
// kapak/gölge görüntüleri; sınama yığınında gezinme (arama, kitap, Ayarlar kısayolu, olmayan ekran).
TestCase {
    id: sinama
    name: "KutuphaneEkrani"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    function ekraniBekle(kok) {
        tryVerify(() => findChild(kok, "kutuphaneEkrani") !== null, 5000)
        const ekran = findChild(kok, "kutuphaneEkrani")
        tryVerify(() => ekran.model.yuklendi, 10000)
        return ekran
    }

    function grupKartlari(liste, kimlik) {
        return ogeler(liste, "grupKarti_" + kimlik)
    }

    // Görsel ağaçtaki adlı öğeler; liste reuseItems: havuzdaki satır (eski kartları ve başlığıyla) atlanır.
    function ogeler(kok, ad) {
        const l = []
        const gez = (o) => {
            if (o.havuzda === true)
                return
            if (o.objectName === ad)
                l.push(o)
            for (let i = 0; i < o.children.length; ++i)
                gez(o.children[i])
        }
        gez(kok)
        return l
    }

    function test_uygulamada_tuval_duzeni() {
        Varlik.kulliyatGerek(sinama)
        failOnWarning(/.*/)
        verify(Sinama.sifirla())
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            // Veri iş parçacığı çalışırken uygulama kapısı (hesapsız: Bağlan) yığını kurar; Kütüphane ondan sonra açılır.
            tryVerify(() => pencere.baglanti.kapi === "baglan" && Gezgin.yigin.currentItem !== null
                            && !Gezgin.yigin.busy, 5000)
            Gezgin.kok("Kutuphane")
            const ekran = ekraniBekle(pencere.contentItem)
            // minmax(150px, 1fr), aralık 24, yan boşluk 40: 1440 genişlikte 7 sütun, 173.7 px.
            compare(ekran.sutun, 7)
            fuzzyCompare(ekran.hucreGenisligi, (1360 - 6 * 24) / 7, 0.01)
            compare(ekran.model.sutun, 7)

            const arama = findChild(ekran, "kutuphaneAramasi")
            compare(arama.width, 350)
            compare(arama.height, 42)
            // Kelimeler artık bir ekran (Task 9): soluk değil, menü öğesi.
            verify(findChild(ekran, "solukKelimeler") === null)
            const kelimeler = findChild(ekran, "kelimelerMenusu")
            verify(kelimeler)
            compare(kelimeler.opacity, 1)
            compare(kelimeler.Accessible.name, "Kelimeler")
            // Notlar artık bir ekran (okuma araçları Task 7): menü öğesi.
            verify(findChild(ekran, "solukNotlar") === null)
            const notlar = findChild(ekran, "notlarMenusu")
            verify(notlar)
            compare(notlar.opacity, 1)
            compare(notlar.Accessible.name, "Notlar")
            // Plan artık bir ekran (okuma araçları Task 11): menü öğesi.
            verify(findChild(ekran, "solukPlan") === null)
            const plan = findChild(ekran, "planMenusu")
            verify(plan)
            compare(plan.opacity, 1)
            compare(plan.Accessible.name, "Plan")
            // Orman ekranı (masaüstü Orman Task 12): Plan'dan sonra.
            const orman = findChild(ekran, "ormanMenusu")
            verify(orman)
            compare(orman.Accessible.name, "Orman")
            verify(orman.mapToItem(ekran, 0, 0).x > plan.mapToItem(ekran, 0, 0).x + plan.width)
            for (const ad of ["solukSirada"]) {
                const s = findChild(ekran, ad)
                verify(s, ad)
                compare(s.opacity, 0.45)
                compare(s.Accessible.description, "Sonraki sürümde")
            }
            compare(findChild(ekran, "solukSirada").Accessible.name, "Sırada")

            // Durum yok: devam paneli gizli; üst çubuğun camı gerçek pencerede bağlı.
            verify(!findChild(ekran, "devamPaneli").visible)
            const ustCam = findChild(ekran, "camPanel")
            verify(ustCam)
            verify(findChild(ustCam, "cam").visible)
            verify(findChild(ustCam, "camKopyasi").sourceItem === pencere.arkaPlan)

            // Izgara: raf başlığı, kapak resmi (image://kapak) ve 9 parçalı gölge (image://golge).
            const liste = findChild(ekran, "kitapListesi")
            tryVerify(() => ogeler(liste, "rafBasligi").some(o => o.visible && o.text === "RİSALE-İ NUR"))
            tryVerify(() => ogeler(liste, "kapakResmi").some(r => r.status === Image.Ready), 5000)
            const resim = ogeler(liste, "kapakResmi").find(r => r.status === Image.Ready)
            verify(String(resim.source).startsWith("image://kapak/"))
            compare(resim.sourceSize.width, Math.round(ekran.hucreGenisligi))
            const golgeler = ogeler(liste, "kutuGolgesi")
            verify(golgeler.length >= 7)
            tryVerify(() => golgeler[0].status === BorderImage.Ready, 5000)
            verify(String(golgeler[0].source).startsWith("image://golge/18/16/6/"))
            // Gölge kaynağı paylaşılır: bütün kapaklar aynı adres (tek doku).
            verify(golgeler.every(g => String(g.source) === String(golgeler[0].source)))

            // Süzgeç: durum yokken "Okunuyor" boş; ileti görünür; seçili süzgeç birincil düğme.
            mouseClick(findChild(ekran, "suzgec_okunuyor"))
            compare(ekran.model.suzgec, "okunuyor")
            verify(findChild(ekran, "suzgec_okunuyor").birincil)
            verify(!findChild(ekran, "suzgec_tumu").birincil)
            tryVerify(() => liste.count === 0)
            tryVerify(() => findChild(liste, "bosMetin") && findChild(liste, "bosMetin").visible)
            compare(findChild(liste, "bosMetin").text, "Okumakta olduğun kitap yok.")
            mouseClick(findChild(ekran, "suzgec_tumu"))
            tryVerify(() => liste.count > 0)
            wait(50)
        } finally {
            pencere.destroy()
        }
    }

    StackView {
        id: yigin
        anchors.fill: parent
    }

    Component {
        id: kayitEkrani
        Item {
            property string sorgu
            property string kitap
        }
    }

    function test_gezinme() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        yigin.clear()
        Gezgin.kok("Kutuphane")
        const ekran = ekraniBekle(yigin)
        ekran.aramaEkrani = kayitEkrani
        ekran.okumaEkrani = kayitEkrani
        ekran.ayarlarEkrani = kayitEkrani
        ekran.kelimelerEkrani = kayitEkrani
        ekran.notlarEkrani = kayitEkrani

        // Üst menüde Plan → Plan ekranı (varsayılan ad: gerçek ekran açılır), fare ve klavye.
        compare(ekran.planEkrani, "Plan")
        mouseClick(findChild(ekran, "planMenusu"))
        tryCompare(yigin, "depth", 2)
        tryVerify(() => yigin.currentItem.objectName === "planEkrani")
        yigin.pop(null, StackView.Immediate)
        findChild(ekran, "planMenusu").forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryCompare(yigin, "depth", 2)
        compare(yigin.currentItem.objectName, "planEkrani")
        yigin.pop(null, StackView.Immediate)

        // Üst menüde Orman → Orman ekranı (fare ve klavye).
        ekran.ormanEkrani = kayitEkrani
        mouseClick(findChild(ekran, "ormanMenusu"))
        tryCompare(yigin, "depth", 2)
        yigin.pop(null, StackView.Immediate)
        findChild(ekran, "ormanMenusu").forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryCompare(yigin, "depth", 2)
        yigin.pop(null, StackView.Immediate)

        // Üst menüde Notlar → Notlar ekranı (fare ve klavye).
        mouseClick(findChild(ekran, "notlarMenusu"))
        tryCompare(yigin, "depth", 2)
        yigin.pop(null, StackView.Immediate)
        findChild(ekran, "notlarMenusu").forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryCompare(yigin, "depth", 2)
        yigin.pop(null, StackView.Immediate)

        // Üst menüde Kelimeler → Kelimeler ekranı (fare ve klavye).
        mouseClick(findChild(ekran, "kelimelerMenusu"))
        tryCompare(yigin, "depth", 2)
        yigin.pop(null, StackView.Immediate)
        findChild(ekran, "kelimelerMenusu").forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryCompare(yigin, "depth", 2)
        yigin.pop(null, StackView.Immediate)

        // Arama: Enter → arama ekranı sorguyla (boşluklar kırpılır; boş sorgu açmaz).
        const arama = findChild(ekran, "kutuphaneAramasi")
        arama.forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(yigin.depth, 1)
        arama.metin = "  hikmet "
        keyClick(Qt.Key_Return)
        tryCompare(yigin, "depth", 2)
        compare(yigin.currentItem.sorgu, "hikmet")
        yigin.pop(null, StackView.Immediate)

        // Kitap kartı → okuyucu, kitap kimliğiyle.
        const liste = findChild(ekran, "kitapListesi")
        tryVerify(() => findChild(liste, "kart_herkul:risale:asa-yi-musa") !== null)
        mouseClick(findChild(liste, "kart_herkul:risale:asa-yi-musa"))
        tryCompare(yigin, "depth", 2)
        compare(yigin.currentItem.kitap, "herkul:risale:asa-yi-musa")
        yigin.pop(null, StackView.Immediate)

        // Ayarlar: düğme ve kısayol (Ctrl+,).
        mouseClick(findChild(ekran, "ayarlarDugmesi"))
        tryCompare(yigin, "depth", 2)
        yigin.pop(null, StackView.Immediate)
        ekran.forceActiveFocus()
        keySequence("Ctrl+,")
        tryCompare(yigin, "depth", 2)
        // Ekran yığında değilken kısayol başka ekranı açmaz.
        keySequence("Ctrl+,")
        wait(50)
        compare(yigin.depth, 2)
        yigin.pop(null, StackView.Immediate)

        // Henüz olmayan ekran: yığına girmez, `Sonraki sürümde`.
        ekran.ayarlarEkrani = "YokEkran"
        Bildirim.acik = false
        mouseClick(findChild(ekran, "ayarlarDugmesi"))
        compare(yigin.depth, 1)
        compare(Bildirim.metin, "Sonraki sürümde")
        verify(Bildirim.acik)
        yigin.clear()
    }

    // Kaydırılmışken sütun sayısı, başka bir kitabın raf üyeliği ve başka bir kitabın ilerlemesi değişir: en üstte
    // görünen kitap aynı kalır (eşitleme turları okuyanı başa atmaz).
    function test_kaydirma_konumu_korunur() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.yigin = yigin
        yigin.anchors.fill = undefined
        yigin.width = 1440
        yigin.height = 900
        yigin.clear()
        Gezgin.kok("Kutuphane")
        const ekran = ekraniBekle(yigin)
        const liste = findChild(ekran, "kitapListesi")
        compare(ekran.sutun, 7)
        liste.contentY = 1500
        liste.forceLayout()
        // En üstteki kitap = en üstte görünen satırın (başlıksa sonrakinin) ilk kitabı; sonra o kitabın satırı
        // hâlâ en üstte görünen satır olmalı (sütun değişince satırın ortasına düşebilir).
        const ustSatir = () => ekran.model.kitapSatiri(ekran.model.satirKitabi(liste.indexAt(10, liste.contentY + 1)))
        const ilk = ekran.model.satirKitabi(liste.indexAt(10, liste.contentY + 1))
        verify(ilk.length > 0)
        const ustte = () => ekran.model.kitapSatiri(ilk) === ustSatir()

        yigin.width = 1000   // 7 → 5 sütun
        tryCompare(ekran, "sutun", 5)
        liste.forceLayout()
        verify(ustte(), ilk)

        // Yukarıdaki bir kitap telefondan raftan kaldırıldı (bu satırların hepsi kayar).
        ekran.model.durumAyarla("herkul:risale:asa-yi-musa", 0, 0, false)
        liste.forceLayout()
        verify(ustte(), ilk)
        // Görünen bir kitabın ilerlemesi değişti.
        ekran.model.durumAyarla(ilk, 0.3, Date.now(), true)
        liste.forceLayout()
        verify(ustte(), ilk)
        ekran.model.durumAyarla("herkul:risale:asa-yi-musa", 0, 0, true)
        liste.forceLayout()
        verify(ustte(), ilk)
        verify(liste.contentY > 500)

        // Çapa kitabının kendisi raftan kalkar: yerine aynı satırın sonraki kitabı en üstte kalır.
        const ikinci = ekran.model.satirKitaplari(ekran.model.kitapSatiri(ilk), 1)[1]
        verify(ikinci && ikinci !== ilk)
        ekran.model.durumAyarla(ilk, 0.3, Date.now(), false)
        liste.forceLayout()
        compare(ekran.model.kitapSatiri(ilk), -1)
        compare(ekran.model.kitapSatiri(ikinci), ustSatir(), ikinci)
        verify(liste.contentY > 500)
        ekran.model.durumAyarla(ilk, 0.3, Date.now(), true)
        liste.forceLayout()

        // Yalnız veri değişikliği (eşitleme turu) süren kaydırmayı durdurmaz: konum hiç ellenmez.
        const y = liste.contentY
        liste.flick(0, -1500)
        verify(liste.flicking || liste.moving)
        ekran.model.durumAyarla(ilk, 0.4, Date.now(), true)
        verify(liste.flicking || liste.moving, "veri değişikliği kaydırmayı durdurdu")
        tryVerify(() => liste.contentY !== y)
        liste.cancelFlick()
        tryVerify(() => !liste.moving)

        // Kullanıcının süzgeç değişikliği başa döndürebilir (düğme başlıkta: önce yukarı).
        liste.positionViewAtBeginning()
        liste.forceLayout()
        mouseClick(findChild(ekran, "suzgec_okunuyor"))
        compare(ekran.model.suzgec, "okunuyor")
        yigin.clear()
        yigin.anchors.fill = sinama
    }

    // ---- Kitaplarım rafı (eklenen kitaplar) ----

    readonly property string eklenen: "u-b830f1d3c6061c7bceef78e4cd036205"

    // Temiz veri, kaydı tohumlanmış kitap ve kütüphane; kitabın satırı görünüme getirilir. {ekran, liste, kart}
    function rafiAc(durum, yerelDurum, hata) {
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        verify(Sinama.sifirla())
        Gezgin.kok("Kutuphane")
        const ekran = ekraniBekle(yigin)
        const liste = findChild(ekran, "kitapListesi")
        compare(ekran.model.kitapSatiri(eklenen), -1)
        verify(Sinama.kitaplarimTohumla(eklenen, durum, yerelDurum, hata || ""))
        tryVerify(() => ekran.model.kitapSatiri(eklenen) === liste.count - 1)
        // İlk kitap boş raf ipucunu kapatır (R22); kapanma canlandırması bitmeden sona gidilirse liste sınıra döner.
        tryVerify(() => { const i = findChild(ekran, "kitaplarimIpucu"); return !i || !i.visible })
        liste.positionViewAtEnd()
        liste.forceLayout()
        tryVerify(() => ogeler(liste, "kart_" + eklenen).length === 1)
        verify(ogeler(liste, "rafBasligi").some(o => o.visible && o.text === "KİTAPLARIM"))
        return { ekran: ekran, liste: liste, kart: ogeler(liste, "kart_" + eklenen)[0] }
    }

    function test_donusturulen_kart_acilmaz() {
        const r = rafiAc("donusturuluyor", "yok")
        compare(findChild(r.kart, "kartDurumu").text, "Dönüştürülüyor…")
        compare(findChild(r.kart, "bicimRozeti").text, "EPUB")
        compare(r.kart.Accessible.name, "Örnek Kitap, EPUB, Dönüştürülüyor…")
        mouseClick(r.kart)
        compare(yigin.depth, 1)
        verify(Bildirim.acik)
        compare(Bildirim.metin, "Kitap henüz hazır değil.")
        // Klavye de açmaz.
        Bildirim.acik = false
        r.kart.forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(yigin.depth, 1)
        verify(Bildirim.acik)
        yigin.clear()
    }

    // Dönüştürülemeyen kitap nedenini söyler.
    function test_hatali_kart_nedenini_soyler() {
        const neden = "Bu EPUB kopya korumalı; açılamaz."
        const r = rafiAc("hata", "yok", neden)
        const durum = findChild(r.kart, "kartDurumu")
        compare(durum.text, "Dönüştürülemedi")
        verify(Qt.colorEqual(durum.color, Tema.hata))
        mouseClick(r.kart)
        compare(yigin.depth, 1)
        compare(Bildirim.metin, neden)
        yigin.clear()
    }

    function test_hazir_kart_acilir() {
        const r = rafiAc("hazir", "hazir")
        compare(findChild(r.kart, "kartDurumu").text, "Başlanmadı")
        mouseClick(r.kart)
        tryCompare(yigin, "depth", 2)
        tryVerify(() => yigin.currentItem.objectName === "okumaEkrani")
        compare(yigin.currentItem.kitap, eklenen)
        verify(!Bildirim.acik)
        tryVerify(() => yigin.currentItem.okuyucu.hazir, 10000)
        tryVerify(() => !yigin.busy)
        yigin.clear()
    }

    // Külliyat kartlarında rozet yok; dönüştürülen kitap açıkken hazır olunca kart yerinde değişir.
    function test_kart_yerinde_hazir_olur() {
        Varlik.kulliyatGerek(sinama)
        const r = rafiAc("donusturuluyor", "yok")
        verify(findChild(r.kart, "kapakPerdesi").visible)
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        tryVerify(() => findChild(r.kart, "kartDurumu").text === "Başlanmadı")   // aynı kart: satır yeniden kurulmadı
        compare(ogeler(r.liste, "kart_" + eklenen)[0], r.kart)
        verify(!findChild(r.kart, "kapakPerdesi").visible)
        r.liste.positionViewAtBeginning()
        r.liste.forceLayout()
        tryVerify(() => findChild(r.liste, "kart_herkul:risale:asa-yi-musa") !== null)
        verify(!findChild(findChild(r.liste, "kart_herkul:risale:asa-yi-musa"), "bicimRozeti").visible)
        yigin.clear()
    }

    // Perdeli (açılamayan) düz kapakta başlık ve yazar okunur: çizilen görüntüde yazı/zemin karşıtlığı her kapak
    // renginde, iki temada ≥ 4.5 (WCAG AA, küçük yazı).
    function test_perdeli_kapakta_yazi_okunur_data() {
        return [{ tag: "açık", tema: 0 }, { tag: "koyu", tema: 1 }]
    }
    function test_perdeli_kapakta_yazi_okunur(veri) {
        const eskiTema = Ayarlar.temaKipi
        Ayarlar.temaKipi = veri.tema
        try {
            const r = rafiAc("donusturuluyor", "yok")
            const kapak = findChild(r.kart, "kapakPerdesi").parent
            const isik = (g, x, y) => {
                const k = (v) => { v /= 255; return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) }
                return 0.2126 * k(g.red(x, y)) + 0.7152 * k(g.green(x, y)) + 0.0722 * k(g.blue(x, y))
            }
            // grabImage öğenin sahnedeki yerini değil kendi x/y'sini keser: bütün alan alınır, kapağın yerinden okunur.
            r.liste.contentY += Math.max(0, kapak.mapToItem(sinama, 0, kapak.height).y - sinama.height)   // başlıkta "Sözlüğe sor" da var
            const yer = kapak.mapToItem(sinama, 0, 0)
            verify(yer.y >= 80 && yer.y + kapak.height <= sinama.height, "kapak görünür alanda değil: " + yer.y)
            const gorulen = new Set()
            for (let i = 0; i < Tema.kapaklar.length; ++i) {
                kapak.sira = i
                waitForRendering(sinama, 200)
                const g = grabImage(sinama)
                const x0 = Math.round(yer.x), y0 = Math.round(yer.y)
                const ox = x0 + Math.round(kapak.width / 2), oy = y0 + Math.round(kapak.height * 0.6)
                gorulen.add(g.pixel(ox, oy).toString())
                verify(g.pixel(ox, oy).toString() !== Tema.kapaklar[i].toString(), "perde çizilmemiş")
                const zemin = isik(g, ox, oy)
                let yazi = 0
                for (let y = y0 + 14; y < y0 + 40; ++y)
                    for (let x = x0 + 14; x < x0 + kapak.width - 14; ++x)
                        yazi = Math.max(yazi, isik(g, x, y))
                const oran = (yazi + 0.05) / (zemin + 0.05)
                verify(oran >= 4.5, "renk " + i + ": " + oran.toFixed(2))
            }
            compare(gorulen.size, new Set(Tema.kapaklar.map(k => k.toString())).size)   // gerçekten bu kapak ölçüldü
        } finally {
            yigin.clear()
            Ayarlar.temaKipi = eskiTema
        }
    }

    // ---- Gruptan rafı (Aşama 4) ----

    readonly property string grupKitabi: "u-435a4425b1fe4c9fa0a42dd99a1a8b20"   // fikstürün düz metin kitabı

    // Eşitleme ve kitap onayı açık, Gruptan listesi tohumlanmış kütüphane; raf görünüme getirilir. {ekran, liste, kart}
    function grupRafiAc(liste) {
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        verify(Sinama.kitapSifirla(true, true))
        verify(Sinama.grupTohumla(liste))
        Gezgin.kok("Kutuphane")
        const ekran = ekraniBekle(yigin)
        const l = findChild(ekran, "kitapListesi")
        tryVerify(() => ekran.model.kitapSatiri(liste[0].kimlik) === l.count - 1)
        l.positionViewAtEnd()
        l.forceLayout()
        tryVerify(() => grupKartlari(l, liste[0].kimlik).length === 1)
        tryVerify(() => !yigin.busy)   // geçiş sürerken StackView fareyi geçirmez
        waitForRendering(ekran)
        verify(ogeler(l, "rafBasligi").some(o => o.visible && o.text === "GRUPTAN"))
        // Satır boyları kesinleşince yeniden sona: kartın düğmesi görünür alanda olsun (fare onu bulsun).
        const kart = grupKartlari(l, liste[0].kimlik)[0]
        const dugme = findChild(kart, "kitapligimaEkleDugmesi")
        tryVerify(() => {
            l.positionViewAtEnd()
            l.forceLayout()
            const y = dugme.mapToItem(l, 0, 0).y
            return y >= 0 && y + dugme.height <= l.height
        })
        return { ekran: ekran, liste: l, kart: kart }
    }

    // Kütüphane açılınca liste istenir (10 sn kuralı serviste).
    function test_kutuphane_acilinca_grup_istenir() {
        Gezgin.yigin = yigin
        yigin.clear()
        verify(Sinama.kitapSifirla(true, true))
        const once = Sinama.grupCagrilari().listeIstekleri
        Gezgin.kok("Kutuphane")
        ekraniBekle(yigin)
        tryVerify(() => Sinama.grupCagrilari().listeIstekleri > once)
        yigin.clear()
    }

    function test_gruptan_ekle() {
        const r = grupRafiAc([{ kimlik: grupKitabi, baslik: "Ders notları", yazar: "Veli Bey", bicim: "txt",
                                paylasan: "Ahmet" }])
        compare(findChild(r.kart, "paylasanMetni").text, "Ahmet paylaştı")
        compare(findChild(r.kart, "paylasanMetni").textFormat, Text.PlainText)
        compare(findChild(r.kart, "bicimRozeti").text, "TXT")
        const dugme = findChild(r.kart, "kitapligimaEkleDugmesi")
        compare(dugme.text, KitapVekili.metinler.KITAPLIGIMA_EKLE)
        verify(!dugme.kapali)
        mouseClick(dugme)
        tryVerify(() => Sinama.grupCagrilari().eklenenler.length === 1)
        compare(Sinama.grupCagrilari().eklenenler, [grupKitabi])
        verify(dugme.kapali)   // kayıt gelene dek
        // A4 I1 (Android GrupKitaplariIzgarasi): sürerken düğme ve erişilebilirlik adı "Ekleniyor…".
        compare(dugme.text, KitapVekili.metinler.GRUPTAN_EKLENIYOR)
        compare(dugme.Accessible.name, KitapVekili.metinler.GRUPTAN_EKLENIYOR)
        // Kayıt eşitlemeyle gelir: kart Gruptan'dan kalkar, Kitaplarım'da belirir; raf boşalınca başlığı da gider.
        verify(Sinama.kitaplarimTohumla(grupKitabi, "hazir", "hazir", "", { ekleyen: "grup" }))
        r.liste.positionViewAtEnd()
        r.liste.forceLayout()
        tryVerify(() => grupKartlari(r.liste, grupKitabi).length === 0)
        tryVerify(() => ogeler(r.liste, "kart_" + grupKitabi).length === 1)
        const basliklar = () => ogeler(r.liste, "rafBasligi").filter(o => o.visible).map(o => o.text)
        tryVerify(() => !basliklar().includes("GRUPTAN"))
        verify(basliklar().includes("KİTAPLARIM"))
        yigin.clear()
    }

    // Karta basmak ve Enter okumayı açmaz, düğmeye odak verir; erişilebilirlik adı "<başlık>, <paylaşan metni>".
    function test_gruptan_karti_okuma_acmaz() {
        const r = grupRafiAc([{ kimlik: grupKitabi, baslik: "Ders notları" }])
        compare(r.kart.Accessible.name, "Ders notları, " + KitapVekili.metinler.PAYLASAN_ADSIZ)
        const dugme = findChild(r.kart, "kitapligimaEkleDugmesi")
        mouseClick(r.kart, r.kart.width / 2, 40)
        compare(yigin.depth, 1)
        verify(!Bildirim.acik)
        verify(dugme.activeFocus)
        r.kart.forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(yigin.depth, 1)
        verify(dugme.activeFocus)
        wait(100)
        compare(Sinama.grupCagrilari().eklenenler, [])
        // Sağ tık menü açmaz (grup kitabının menüsü yok).
        mouseClick(r.kart, r.kart.width / 2, 40, Qt.RightButton)
        wait(50)
        verify(!r.ekran.kitapMenusu.visible)
        // Klavyeyle eklenir.
        keyClick(Qt.Key_Space)
        tryVerify(() => Sinama.grupCagrilari().eklenenler.length === 1)
        yigin.clear()
    }

    // Kaydırılmışken raf gelir ve gider: en üstte görünen kitap aynı kalır.
    function test_grup_rafi_gelince_kaydirma_durur() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.yigin = yigin
        yigin.clear()
        verify(Sinama.kitapSifirla(true, true))
        Gezgin.kok("Kutuphane")
        const ekran = ekraniBekle(yigin)
        const liste = findChild(ekran, "kitapListesi")
        liste.contentY = 1500
        liste.forceLayout()
        const ilk = ekran.model.satirKitabi(liste.indexAt(10, liste.contentY + 1))
        verify(ilk.length > 0)
        const ustSatir = () => ekran.model.kitapSatiri(ekran.model.satirKitabi(liste.indexAt(10, liste.contentY + 1)))
        const y = liste.contentY
        verify(Sinama.grupTohumla([{ kimlik: grupKitabi, baslik: "Ders notları" },
                                   { kimlik: "u-" + "1".repeat(32), baslik: "Başka" }]))
        tryVerify(() => ekran.model.kitapSatiri(grupKitabi) >= 0)
        liste.forceLayout()
        compare(ustSatir(), ekran.model.kitapSatiri(ilk))
        compare(liste.contentY, y)
        verify(Sinama.grupTohumla([]))
        tryVerify(() => ekran.model.kitapSatiri(grupKitabi) < 0)
        liste.forceLayout()
        compare(ustSatir(), ekran.model.kitapSatiri(ilk))
        compare(liste.contentY, y)
        yigin.clear()
    }

    // Sona kaydırılmışken Gruptan rafı gelir ve gider: en üstte görünen kitap ve konum aynı kalır.
    function test_grup_rafi_sondayken_kaydirma() {
        Gezgin.yigin = yigin
        yigin.clear()
        verify(Sinama.kitapSifirla(true, true))   // eşitleme açık: Gruptan listesi istenebilir
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        Gezgin.kok("Kutuphane")
        const ekran = ekraniBekle(yigin)
        const liste = findChild(ekran, "kitapListesi")
        tryVerify(() => ekran.model.kitapSatiri(eklenen) === liste.count - 1)
        // İlk kitap boş raf ipucunu kapatır (R22); kapanma canlandırması bitmeden sona gidilirse liste sınıra döner.
        tryVerify(() => { const i = findChild(ekran, "kitaplarimIpucu"); return !i || !i.visible })
        liste.positionViewAtEnd()
        liste.forceLayout()
        const ustKitap = () => ekran.model.satirKitabi(liste.indexAt(10, liste.contentY + 1))
        const ilk = ustKitap()
        verify(ilk.length > 0)
        const y = liste.contentY
        verify(Sinama.grupTohumla([{ kimlik: grupKitabi, baslik: "Ders notları" }]))
        tryVerify(() => ekran.model.kitapSatiri(grupKitabi) >= 0)
        liste.forceLayout()
        compare(ustKitap(), ilk)
        compare(liste.contentY, y)
        verify(Sinama.grupTohumla([]))
        tryVerify(() => ekran.model.kitapSatiri(grupKitabi) < 0)
        liste.forceLayout()
        compare(ustKitap(), ilk)
        compare(liste.contentY, y)
        yigin.clear()
    }

    // Klavyeyle eklenen kitabın kartı raftan kalkınca odak Kitaplarım'daki yeni kartına geçer (pencere köküne düşmez).
    function test_gruptan_eklenince_odak() {
        const r = grupRafiAc([{ kimlik: grupKitabi, baslik: "Ders notları" }])
        const dugme = findChild(r.kart, "kitapligimaEkleDugmesi")
        dugme.forceActiveFocus(Qt.TabFocusReason)   // klavye odağı (Tab ile gelinmiş gibi)
        keyClick(Qt.Key_Space)
        tryVerify(() => Sinama.grupCagrilari().eklenenler.length === 1)
        verify(Sinama.kitaplarimTohumla(grupKitabi, "hazir", "hazir", "", { ekleyen: "grup" }))
        tryVerify(() => grupKartlari(r.liste, grupKitabi).length === 0)
        tryVerify(() => ogeler(r.liste, "kart_" + grupKitabi).length === 1 && ogeler(r.liste, "kart_" + grupKitabi)[0].activeFocus)
        yigin.clear()
    }

    // A4 I1 (T6 N1): klavyeyle başlatılan ekleme düşünce (ağ, 404, onay reddi) odak hedefi kalmaz; kitap sonra başka
    // yoldan Kitaplarım'a gelince odak beklenmedik anda oraya atlamaz. Düğme yeniden "Kitaplığıma ekle".
    function test_gruptan_eklenemeyince_odak_hedefi_kalmaz() {
        const r = grupRafiAc([{ kimlik: grupKitabi, baslik: "Ders notları" }])
        Sinama.cevrimdisi(true)
        // Ara durum anlık değer değil olay sırasıyla denetlenir: çevrimdışı yanıt kitap iş parçacığından keyClick'in olay
        // işleyişi sırasında gelebilir (yük altında ara değer çoktan geçmiş olur; ileri-birlesme-2 raporu, m-1).
        const degerler = []
        const kaydet = () => degerler.push(r.ekran.eklenenOdak)
        r.ekran.eklenenOdakChanged.connect(kaydet)
        try {
            compare(r.ekran.eklenenOdak, "")
            const dugme = findChild(r.kart, "kitapligimaEkleDugmesi")
            dugme.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            tryVerify(() => degerler.length >= 2, 5000, JSON.stringify(degerler))
            compare(degerler, [grupKitabi, ""])   // önce hedef kuruldu, ekleme düşünce boşaldı
            tryVerify(() => !dugme.kapali)   // ekleme düştü
            compare(dugme.text, KitapVekili.metinler.KITAPLIGIMA_EKLE)
            compare(r.ekran.eklenenOdak, "")
            wait(50)
            compare(degerler.length, 2)   // sonradan yeniden kurulmadı
        } finally {
            r.ekran.eklenenOdakChanged.disconnect(kaydet)
            Sinama.cevrimdisi(false)
            yigin.clear()
        }
    }

    // Gruptaki (bu cihaza inmemiş) kitap aramada çıkmaz; Kitaplarım'a gelince aynı arama onu bulur.
    Component { id: aramaBileseni; AramaModeli {} }
    function test_grup_kitabi_aramada_yok() {
        grupRafiAc([{ kimlik: grupKitabi, baslik: "Iğdır notları" }])
        const arama = aramaBileseni.createObject(sinama, { sorgu: "ığdır çocuğu" })
        try {
            tryVerify(() => arama.hazir && arama.bosta(), 600000)
            verify(!arama.kitaplar.some(k => k.kimlik === grupKitabi))
            verify(Sinama.kitaplarimTohumla(grupKitabi, "hazir", "hazir", "", { ekleyen: "grup" }))
            tryVerify(() => arama.bosta() && arama.kitaplar.some(k => k.kimlik === grupKitabi), 20000)
        } finally {
            arama.destroy()
            yigin.clear()
        }
    }

    // Gerçek bileşen hatası (sözdizimi/içe aktarma) uyarılır, "Sonraki sürümde" diye gizlenmez.
    function test_bozuk_ekran_uyarilir() {
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        ignoreWarning(/Gezgin: ekran kurulamadı.*BozukEkran/)
        verify(Gezgin.ac(Qt.resolvedUrl("veri/BozukEkran.qml")) === null)
        compare(yigin.depth, 0)
        verify(!Bildirim.acik)
    }

    Component {
        id: kapakBileseni
        Kapak { width: 174; height: 261; baslik: "Sözler"; yazar: "Bediüzzaman Said Nursî" }
    }

    // Gerçek kapakta başlık/yazar yazıları kurulmaz; boyut değişince yeniden yüklenen resim eskisini tutar, kapak
    // değişince (satır yeniden kullanımı) tutmaz.
    function test_kapak_yazilari_ve_tutma() {
        Varlik.kulliyatGerek(sinama)
        const renkli = createTemporaryObject(kapakBileseni, sinama)
        verify(findChild(renkli, "kapakBasligi") !== null)

        Gezgin.yigin = yigin
        yigin.clear()
        Gezgin.kok("Kutuphane")
        const ekran = ekraniBekle(yigin)
        const liste = findChild(ekran, "kitapListesi")
        tryVerify(() => findChild(liste, "kart_herkul:risale:sozler") !== null || findChild(liste, "kart_herkul:risale:asa-yi-musa") !== null)
        const kart = findChild(liste, "kart_herkul:risale:asa-yi-musa")
        const kaynak = kart.kitap.kapak
        verify(String(kaynak).length > 0)

        const k = createTemporaryObject(kapakBileseni, sinama, { kaynak: kaynak })
        const resim = findChild(k, "kapakResmi")
        tryCompare(resim, "status", Image.Ready, 5000)
        compare(findChild(k, "kapakBasligi"), null)
        verify(!resim.retainWhileLoading)
        // Boyut yüzünden istenen yeni doku eskisini tutarak yüklenir (bayrak, sourceSize değiştiği anda açık).
        let tutuldu = false
        const bak = () => { if (resim.retainWhileLoading) tutuldu = true }
        resim.sourceSizeChanged.connect(bak)
        k.width = 200
        k.height = 300
        tryVerify(() => resim.sourceSize.width === 200, 1000)
        resim.sourceSizeChanged.disconnect(bak)
        verify(tutuldu)
        tryCompare(resim, "status", Image.Ready, 5000)
        // Yükleme bitince bayrak iner: sonraki kaynak değişimi (yeniden kullanım) eski dokuyu tutmaz.
        tryVerify(() => !resim.retainWhileLoading, 1000)
        k.width = 210
        k.height = 315
        tryVerify(() => resim.sourceSize.width === 210, 1000)
        tryCompare(resim, "status", Image.Ready, 5000)
        k.kaynak = findChild(liste, "kart_herkul:risale:barla-lahikasi").kitap.kapak
        verify(!resim.retainWhileLoading)
        yigin.clear()
    }
}
