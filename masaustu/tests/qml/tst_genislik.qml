import QtQuick
import QtTest
import KelamOkur

// Okuma alanının kenar tutamağı (GenislikTutamagi) ve sürerken görünen kılavuz (GenislikOnizleme): hesap, vazgeçme, sınırlar.
// Okuma ekranındaki yeri ve ayara yazılması tst_okuma'dadır.
TestCase {
    id: sinama
    name: "Genislik"
    width: 1920
    height: 800
    visible: true
    when: windowShown

    Component {
        id: kapBileseni
        Item {
            property alias sol: solTutamak
            property alias sag: sagTutamak
            property alias kagit: kagitOgesi
            property int alttaki: 0
            property real carpan: 2
            property bool acik: true
            property real olcu: 660
            property real enCok: 1600
            width: 1920
            height: 800
            MouseArea {
                anchors.fill: parent
                onPressed: ++parent.alttaki
            }
            Rectangle {
                id: kagitOgesi
                anchors.centerIn: parent
                width: 828
                height: 700
            }
            GenislikTutamagi {
                id: solTutamak
                solda: true
                x: kagitOgesi.x - 8
                y: kagitOgesi.y
                height: kagitOgesi.height
                baslangic: parent.olcu
                carpan: parent.carpan
                enCok: parent.enCok
                acik: parent.acik
            }
            GenislikTutamagi {
                id: sagTutamak
                x: kagitOgesi.x + kagitOgesi.width - 4
                y: kagitOgesi.y
                height: kagitOgesi.height
                baslangic: parent.olcu
                carpan: parent.carpan
                enCok: parent.enCok
                acik: parent.acik
            }
        }
    }
    Component {
        id: onizlemeBileseni
        GenislikOnizleme { width: 1920; height: 800; ortaX: 960; disPay: 84; carpan: 2; px: -1; metin: "820 px · satırda ≈ 90 harf" }
    }
    SignalSpy { id: birakildi; signalName: "birakildi" }
    SignalSpy { id: otomatik; signalName: "otomatikIstendi" }

    function kur(ozellikler) {
        const kap = createTemporaryObject(kapBileseni, sinama, ozellikler ?? {})
        waitForRendering(kap)
        return kap
    }
    function dinle(t) {
        birakildi.target = t
        otomatik.target = t
        birakildi.clear()
        otomatik.clear()
    }
    function cleanup() {
        birakildi.target = null
        otomatik.target = null
        wait(Application.styleHints.mouseDoubleClickInterval + 20)   // sonraki sınamanın ilk basışı çift tık sayılmasın
    }
    // Sahne koordinatında: tutamak sabit, imleç ondan uzaklaşır.
    function bas(t) { const p = t.mapToItem(sinama, 6, 300); mousePress(sinama, p.x, p.y); return p }

    function test_surukle_data() {
        return [{ tag: "sağ, tek", yan: "sag", carpan: 2, dx: 100, px: 860 }, { tag: "sağ, çift", yan: "sag", carpan: 1, dx: 100, px: 760 },
                { tag: "sol, tek", yan: "sol", carpan: 2, dx: -100, px: 860 }, { tag: "sol, çift", yan: "sol", carpan: 1, dx: -100, px: 760 },
                { tag: "sağ daralt", yan: "sag", carpan: 2, dx: -30, px: 600 }, { tag: "sol daralt", yan: "sol", carpan: 2, dx: 30, px: 600 },
                { tag: "en dar", yan: "sag", carpan: 2, dx: -300, px: 560 }, { tag: "en geniş", yan: "sag", carpan: 2, dx: 900, px: 1600 }]
    }
    function test_surukle(veri) {
        const kap = kur({ carpan: veri.carpan }), t = kap[veri.yan]
        dinle(t)
        compare(t.yon, veri.yan === "sol" ? -1 : 1)
        compare(t.px, -1)
        const p = bas(t)
        verify(!t.suruyor)
        for (const oran of [0.2, 0.6, 1]) {
            mouseMove(sinama, p.x + veri.dx * oran, p.y + 20 * oran)
            verify(t.suruyor)
            verify(t.px >= 560 && t.px <= 1600)
        }
        compare(t.px, veri.px)
        compare(birakildi.count, 0)
        mouseRelease(sinama, p.x + veri.dx, p.y + 20)
        compare(birakildi.count, 1)
        compare(birakildi.signalArguments[0][0], veri.px)
        verify(!t.suruyor)
        compare(t.px, -1)
        compare(kap.alttaki, 0)   // basış alttaki sayfaya geçmez
    }

    // Başlangıç basışta alınır: sürerken ölçü değişse de önizleme sıçramaz.
    function test_baslangic_basista() {
        const kap = kur()
        const p = bas(kap.sag)
        mouseMove(sinama, p.x + 50, p.y)
        compare(kap.sag.px, 760)
        kap.olcu = 900
        compare(kap.sag.px, 760)
        mouseMove(sinama, p.x + 60, p.y)
        compare(kap.sag.px, 780)
        mouseRelease(sinama, p.x + 60, p.y)
    }

    function test_vazgec_data() {
        return [{ tag: "Esc", yap: (kap, t) => keyClick(Qt.Key_Escape) },
                { tag: "panel açıldı", yap: (kap, t) => { kap.acik = false } },
                { tag: "panel açılıp kapandı", yap: (kap, t) => { kap.acik = false; kap.acik = true } },
                { tag: "vazgec()", yap: (kap, t) => t.vazgec() },
                { tag: "pencere genişledi", yap: (kap, t) => { kap.kagit.anchors.horizontalCenterOffset = 40 } },
                { tag: "pencere daraldı", yap: (kap, t) => { kap.enCok = 1100 } },
                { tag: "sayfa düzeni değişti", yap: (kap, t) => { kap.carpan = 1 } }]
    }
    function test_vazgec(veri) {
        const kap = kur(), t = kap.sag
        dinle(t)
        const p = bas(t)
        mouseMove(sinama, p.x + 40, p.y)
        mouseMove(sinama, p.x + 80, p.y)
        verify(t.suruyor)
        veri.yap(kap, t)
        verify(!t.suruyor)
        compare(t.px, -1)
        // Fare hâlâ basılı: oynatmak da bırakmak da bir şey yapmaz.
        mouseMove(sinama, p.x + 120, p.y)
        verify(!t.suruyor)
        compare(t.px, -1)
        mouseRelease(sinama, p.x + 120, p.y)
        compare(birakildi.count, 0)
        // Yeni basış yeniden sürükler.
        kap.acik = true
        kap.carpan = 2
        const y = bas(t)
        mouseMove(sinama, y.x + 20, y.y)
        mouseMove(sinama, y.x + 40, y.y)
        compare(t.px, 740)
        mouseRelease(sinama, y.x + 40, y.y)
        compare(birakildi.count, 1)
    }

    function test_az_oynatma() {
        const kap = kur({ carpan: 1 }), t = kap.sag
        dinle(t)
        let p = bas(t)
        mouseMove(sinama, p.x + 2, p.y)   // eşiğin altında: sürükleme değil
        verify(!t.suruyor)
        mouseRelease(sinama, p.x + 2, p.y)
        compare(birakildi.count, 0)
        wait(Application.styleHints.mouseDoubleClickInterval + 20)
        p = bas(t)   // gidip geri gelmek: net fark 4 px
        mouseMove(sinama, p.x + 60, p.y)
        mouseMove(sinama, p.x + 4, p.y)
        verify(t.suruyor)
        mouseRelease(sinama, p.x + 4, p.y)
        compare(birakildi.count, 0)
        compare(otomatik.count, 0)
    }

    function test_cift_tik() {
        const kap = kur(), t = kap.sol
        dinle(t)
        const p = t.mapToItem(sinama, 6, 300)
        mouseDoubleClickSequence(sinama, p.x, p.y)
        compare(otomatik.count, 1)
        compare(birakildi.count, 0)
        compare(kap.alttaki, 0)
    }

    // Çift tıkın ikinci basışında el titrerse sürükleme sayılmaz: seçilen Otomatik'in üstüne ölçü yazılmaz.
    function test_cift_tik_titrek() {
        const kap = kur(), t = kap.sag
        dinle(t)
        const p = bas(t)
        findChild(t, "tutamakAlani").doubleClicked(null)   // olay sırası: basış, çift tık, oynama, bırakış
        compare(otomatik.count, 1)
        mouseMove(sinama, p.x + 4, p.y)
        mouseMove(sinama, p.x + 8, p.y)
        verify(!t.suruyor)
        compare(t.px, -1)
        mouseRelease(sinama, p.x + 8, p.y)
        compare(birakildi.count, 0)
    }

    function test_gorunus() {
        const kap = kur()
        for (const t of [kap.sol, kap.sag]) {
            mouseMove(sinama, 960, 400)
            compare(t.width, 12)
            const pul = findChild(t, "tutamakPulu"), uzeri = findChild(t, "tutamakUzeri")
            compare(pul.width, 4)
            compare(pul.height, 56)
            tryCompare(pul, "opacity", 0)   // fare uzakta: görünmez
            compare(uzeri.cursorShape, Qt.SizeHorCursor)
            // Kâğıdın kenarının ortasında.
            const kenar = t.solda ? kap.kagit.x : kap.kagit.x + kap.kagit.width
            const o = pul.mapToItem(kap, 2, 28)
            compare(o.x, kenar)
            compare(o.y, kap.kagit.y + kap.kagit.height / 2)
            const p = t.mapToItem(sinama, 6, 40)
            mouseMove(sinama, p.x, p.y)
            tryCompare(pul, "opacity", 1)
            verify(Qt.colorEqual(pul.color, Tema.vurgu))
            verify(!t.activeFocusOnTab)
            compare(t.Accessible.name, "Okuma alanının kenarı")
        }
        kap.acik = false
        verify(!kap.sag.visible)
    }

    function test_onizleme_data() {
        return [{ tag: "tek", px: 660, disPay: 84, carpan: 2, uzak: 414 }, { tag: "çift", px: 660, disPay: 106, carpan: 1, uzak: 766 },
                { tag: "tek geniş", px: 820, disPay: 84, carpan: 2, uzak: 494 }]
    }
    function test_onizleme(veri) {
        const o = createTemporaryObject(onizlemeBileseni, sinama)
        verify(!o.visible)
        o.disPay = veri.disPay
        o.carpan = veri.carpan
        o.px = veri.px
        verify(o.visible)
        const sol = findChild(o, "kilavuzSol"), sag = findChild(o, "kilavuzSag"), balon = findChild(o, "genislikBalonu")
        compare(sol.x + sol.width / 2, 960 - veri.uzak)
        compare(sag.x + sag.width / 2, 960 + veri.uzak)
        compare(sol.height, o.height)
        compare(findChild(balon, "genislikBalonuYazisi").text, o.metin)
        fuzzyCompare(balon.x + balon.width / 2, 960, 0.5)
        compare(balon.color.a, 1)   // altındaki metin yazıya karışmaz
        o.px = -1
        verify(!o.visible)
    }
}
