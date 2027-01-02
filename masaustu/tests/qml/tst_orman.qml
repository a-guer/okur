import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama

// Orman ekranı (masaüstü Orman Task 12): gerçek veri iş parçacığı (yardimci/qml_veri_main.cpp), `orman_gunu`
// tohumları, sabit saatli OrmanDenetleyici; eşitleme kapısı ve bugünün hâli sabitlenir. xvfb'de (OpenGL RHI).
TestCase {
    id: sinama
    name: "Orman"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string saat: "2026-12-05T14:00:00"
    property var kap: null

    Component {
        id: kayitEkrani
        Item {
            objectName: "kayitEkrani"
            property string sekme
            property string kitap
        }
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
        yigin.clear()
        kap = kapBileseni.createObject(sinama)
    }

    function cleanup() {
        yigin.clear(StackView.Immediate)
        wait(50)
        Sinama.ormanHazirSabitle(null)
        kap.destroy()
        kap = null
    }

    // 2026-12-04'te biten n gün; ilk `kuru` gün kuru.
    function gunler(n, kuru) {
        const g = {}
        for (let i = 0; i < n; ++i) {
            const t = new Date(Date.UTC(2026, 11, 4 - (n - 1 - i)))
            g[t.toISOString().slice(0, 10)] = i >= kuru
        }
        return g
    }

    // bugun: [atama, buyume, tamam] ya da verilmez (plan hesabı).
    function ekranAc(ormanGunleri, hazir, bugun) {
        verify(Sinama.planlarlaSifirla({ ormanGunleri: ormanGunleri }))
        Sinama.ormanHazirSabitle(hazir)
        const d = Sinama.ormanDenetleyici(saat, kap)
        verify(d)
        if (bugun)
            Sinama.ormanBugunuSabitle(d, bugun[0], bugun[1], bugun[2])
        Gezgin.kok("Orman", { denetleyici: d, planEkrani: kayitEkrani, ayarlarEkrani: kayitEkrani })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "ormanEkrani", 5000)
        tryVerify(() => !yigin.busy)
        const e = yigin.currentItem
        tryVerify(() => d.adaSahnesi !== undefined && !d.hesaplaniyor, 30000, "orman kurulmadı")
        waitForRendering(e)
        return e
    }

    function sayi(e, ad) {
        return findChild(findChild(e, "sayi_" + ad), "sayiDegeri").text
    }

    // Şerit: seçici ada/harita arasında geçer; sayılar ağaç · kuru · gün; ipucu yalnız haritada.
    function test_secici_ada_harita() {
        const e = ekranAc(gunler(14, 3), true, [true, 0.37, false])
        verify(findChild(e, "serit").visible)
        compare(sayi(e, "agac"), "11")
        compare(sayi(e, "kuru"), "3")
        compare(sayi(e, "gun"), "14")
        verify(findChild(e, "adaGorunumu").visible)
        verify(!findChild(e, "haritaGorunumu").visible)
        verify(!findChild(e, "ipucu").visible)
        verify(findChild(e, "secim_ada").Accessible.selected)

        mouseClick(findChild(e, "secim_harita"))
        compare(e.gorunum, "harita")
        verify(findChild(e, "haritaGorunumu").visible)
        verify(!findChild(e, "adaKabi").visible)
        verify(findChild(e, "ipucu").visible)
        tryVerify(() => e.orman.dunyaSahnesi !== undefined)
        verify(!findChild(e, "haritaBekleniyor").visible)

        findChild(e, "secim_ada").forceActiveFocus()
        keyClick(Qt.Key_Space)
        compare(e.gorunum, "ada")
        verify(findChild(e, "adaKabi").visible)
        verify(!findChild(e, "ipucu").visible)
    }

    // Bugün kartı: büyüyorken yüzde ve alt satır; Plan'a git Plan ekranını açar.
    function test_bugun_karti() {
        const e = ekranAc(gunler(14, 3), true, [true, 0.37, false])
        const kart = findChild(e, "bugunKarti")
        verify(kart.visible)
        compare(findChild(e, "bugunBasligi").text, "Bugün %37")
        const alt = findChild(e, "bugunAltSatiri")
        verify(alt.visible)
        compare(alt.text, "Bugünün ağacı büyüyor")
        compare(kart.x, 40)
        compare(kart.y + kart.height, e.height - 32)
        mouseClick(findChild(e, "planaGitBaglantisi"))
        tryVerify(() => yigin.currentItem.objectName === "kayitEkrani")
    }

    // Bugünün ağacı dikildi: başlık, alt satır yok, sayıya bugünün ağacı da girer.
    function test_bugun_dikildi() {
        const e = ekranAc(gunler(14, 3), true, [true, 0.5, true])
        compare(findChild(e, "bugunBasligi").text, "Bugünün ağacı dikildi")
        verify(!findChild(e, "bugunAltSatiri").visible)
        compare(sayi(e, "agac"), "12")
        compare(sayi(e, "gun"), "15")
    }

    // Boş: ağaç yok, plan yok, eşitleme açık. İlk ada + ortada kart; şerit ve bugün kartı yok.
    function test_bos_durum() {
        const e = ekranAc({}, true)
        const kart = findChild(e, "durumKarti")
        verify(kart.visible)
        compare(findChild(e, "durumBasligi").text, "Orman henüz boş")
        compare(findChild(e, "durumMetni").text, "Takip'ten okuma planı gelince orman büyümeye başlar.")
        verify(findChild(e, "bosSusu").visible)
        verify(!findChild(e, "esitlemeDugmesi").visible)
        verify(!findChild(e, "serit").visible)
        verify(!findChild(e, "bugunKarti").visible)
        compare(findChild(e, "adaKabi").opacity, 1)
        compare(kart.width, 520)
        fuzzyCompare(kart.x + kart.width / 2, e.width / 2, 1)
    }

    // Eşitleme kapalı: ilk ada süs (soluk), kart ve düğme Ayarlar > Eşitleme'yi açar.
    function test_esitleme_kapali_karti() {
        const e = ekranAc(gunler(14, 3), false)
        compare(findChild(e, "durumBasligi").text, "Eşitleme kapalı")
        compare(findChild(e, "durumMetni").text, "Ormanın telefondakiyle aynı olması için eşitleme gerekir.")
        verify(!findChild(e, "bosSusu").visible)
        verify(!findChild(e, "serit").visible)
        fuzzyCompare(findChild(e, "adaKabi").opacity, 0.32, 1e-6)
        verify(findChild(e, "adaKabi").layer.enabled)
        compare(e.orman.gunSayisi, 0)
        const d = findChild(e, "esitlemeDugmesi")
        verify(d.visible)
        compare(d.text, "Eşitlemeyi aç")
        mouseClick(d)
        tryVerify(() => yigin.currentItem.objectName === "kayitEkrani")
        compare(yigin.currentItem.sekme, "esitleme")
    }

    // Review Important 2: eşitleme açılınca yeni hesap gelene dek ada süs kalır; şerit, kart ve boş durum
    // eski (hazır değil) sonuçla hiçbir an görünmez; eşitleme kartı hemen kalkar.
    function test_esitleme_acilinca_bos_orman_gorunmez() {
        const e = ekranAc(gunler(300, 60), false)
        const serit = findChild(e, "serit")
        const kart = findChild(e, "bugunKarti")
        const durum = findChild(e, "durumKarti")
        const ada = findChild(e, "adaKabi")
        const gorulen = []
        const kayit = () => {
            if (serit.visible || kart.visible || durum.visible)
                gorulen.push([serit.visible, kart.visible, durum.visible, e.orman.gunSayisi])
        }
        serit.visibleChanged.connect(kayit)
        kart.visibleChanged.connect(kayit)
        durum.visibleChanged.connect(kayit)
        Sinama.ormanHazirSabitle(true)
        verify(!serit.visible)
        verify(!kart.visible)
        verify(!durum.visible)
        verify(ada.layer.enabled)
        tryVerify(() => serit.visible && !e.orman.hesaplaniyor, 30000)
        verify(!ada.layer.enabled)
        compare(sayi(e, "gun"), "300")
        for (const g of gorulen)
            compare(g[3], 300)
        serit.visibleChanged.disconnect(kayit)
        kart.visibleChanged.disconnect(kayit)
        durum.visibleChanged.disconnect(kayit)
    }

    // Üstüne ekran gelince denetleyici durur, dönünce sürer; menüde Orman etkin, Plan Plan'ı açar.
    function test_gorunurluk_ve_menu() {
        const e = ekranAc(gunler(5, 0), true, [true, 0.2, false])
        const d = e.orman
        verify(d.etkin)
        const orman = findChild(e, "ormanMenusu")
        verify(orman.etkin)
        verify(orman.Accessible.selected)
        mouseClick(findChild(e, "planMenusu"))
        tryVerify(() => yigin.currentItem.objectName === "kayitEkrani" && !yigin.busy)
        verify(!d.etkin)
        yigin.pop(null, StackView.Immediate)
        tryVerify(() => d.etkin)
        keyClick(Qt.Key_Escape)   // kökte geri bir şey yapmaz
        compare(yigin.depth, 1)
    }
}
