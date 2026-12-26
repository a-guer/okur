import QtQuick
import QtTest
import KelamOkur

// OrmanGorunumu (masaüstü Orman Task 9): fare/tekerlek etkileşimi, rüzgâr karesinin görünürlüğe bağlılığı ve QRhi
// yokken cam kart. Sahne `ormanSahnesi` (yardimci/qml_orman_main.cpp: ada-doluyor fikstürünün adası).
// Ana girdi xvfb'de OpenGL RHI ile koşar; test_yazilim_arka_ucu ayrıca QT_QUICK_BACKEND=software girdisinde.
TestCase {
    id: sinama
    name: "OrmanGorunumu"
    width: 640
    height: 400
    visible: true
    when: windowShown

    readonly property bool yazilim: GraphicsInfo.api === GraphicsInfo.Software

    Component {
        id: bilesen
        Item {
            id: kap
            property alias gorunum: gorunumOgesi
            width: 640
            height: 400
            OrmanGorunumu {
                id: gorunumOgesi
                anchors.fill: parent
                sahne: ormanSahnesi
            }
        }
    }

    function kur(tur) {
        const kap = createTemporaryObject(bilesen, sinama)
        verify(kap)
        kap.gorunum.tur = tur
        return kap
    }

    function cizimi(g) {
        const c = findChild(g, "ormanCizimi")
        verify(c, "OrmanCizimi bulunamadı")
        return c
    }

    // Çizici ilk kamerayı kurunca seçtiği yüzü bildirir (20, 110, 200 ya da 290).
    function yuzuBekle(c) {
        tryVerify(function() { return [20, 110, 200, 290].indexOf(c.yuz) >= 0 }, 5000, "yüz bildirilmedi")
    }

    function kaydirmaYok(c) {
        fuzzyCompare(c.kaydirma.x, 0, 1e-6)
        fuzzyCompare(c.kaydirma.y, 0, 1e-6)
    }

    function rhiGerekir() {
        if (yazilim)
            skip("QRhi yok (yazılım arka ucu): orman çizilmez")
    }

    // Ada: yatay sürükleme döndürür (yaw −= dx / en × 180); dikey sürükleme bir şey yapmaz.
    function test_ada_surukleme_dondurur() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Ada).gorunum
        const c = cizimi(g)
        mouseDrag(g, 200, 200, 160, 0)
        fuzzyCompare(c.yaw, -45, 1e-4)
        mouseDrag(g, 200, 100, -320, 0)
        fuzzyCompare(c.yaw, 45, 1e-4)
        mouseDrag(g, 300, 100, 0, 150)
        fuzzyCompare(c.yaw, 45, 1e-4)
        compare(c.egim, 35)
        compare(c.yakinlik, 1)
        kaydirmaYok(c)
        // Tekerlek adada sayfaya kalır.
        mouseWheel(g, 320, 200, 0, 120)
        compare(c.yakinlik, 1)
    }

    // Harita: tekerlek yakınlaştırır, 0,8–6'ya kırpılır (sınırda tersine dönüş hemen başlar).
    function test_harita_tekerlek_sinir() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        for (let i = 0; i < 100; ++i)
            mouseWheel(g, 320, 200, 0, 120)
        compare(c.yakinlik, 6)
        for (let i = 0; i < 100; ++i)
            mouseWheel(g, 320, 200, 0, -120)
        fuzzyCompare(c.yakinlik, 0.8, 1e-6)
        // Ortadaki imleçle (hedef) kaydırma olmaz.
        fuzzyCompare(c.kaydirma.x, 0, 1e-3)
        fuzzyCompare(c.kaydirma.y, 0, 1e-3)
    }

    function uzaklik(p, x, y) {
        return Math.hypot(p.x - x, p.y - y)
    }

    // İmlecin altındaki zemin noktası tekerlekten sonra da imlecin altındadır (< 1,5 px); ileri ve geri, köşelerde.
    function test_harita_imlece_yakinlasir() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        yuzuBekle(c)
        c.yaw = 25
        c.egim = 50
        for (const [x, y, d] of [[480, 120, 120], [100, 330, 120], [560, 360, -120], [60, 60, -120]]) {
            const z0 = c.yakinlik
            const p = c.zeminNoktasi(x, y)
            verify(p, "zemin noktası yok")
            mouseWheel(g, x, y, 0, d)
            verify(c.yakinlik !== z0)
            const s = c.ekranNoktasi(p)
            verify(uzaklik(s, x, y) < 1.5, "imleç " + x + "," + y + " → " + s.x + "," + s.y)
        }
        verify(c.kaydirma.x !== 0 || c.kaydirma.y !== 0)
    }

    // Harita: sol sürükleme zemini parmağın altında kaydırır (Android ForestIsland MAP ile aynı dönüşüm).
    function test_harita_surukleme_kaydirir() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        yuzuBekle(c)
        c.yakinlik = 2
        const a = (c.yuz + c.yaw) * Math.PI / 180
        const u = 60 / 2 / 640
        const sag = [Math.cos(a), -Math.sin(a)]
        const geri = [-Math.sin(a), -Math.cos(a)]
        mouseDrag(g, 200, 200, 100, 40)
        fuzzyCompare(c.kaydirma.x, -(100 * sag[0] - 40 * geri[0]) * u, 1e-4)
        fuzzyCompare(c.kaydirma.y, -(100 * sag[1] - 40 * geri[1]) * u, 1e-4)
        compare(c.yaw, 0)
        compare(c.egim, 35)
    }

    // Harita: sağ tuş (ya da Shift + sol) yatayda döndürür, dikeyde eğer (15–70).
    function test_harita_sag_surukleme_doner_ve_eger() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        mouseDrag(g, 200, 200, 160, 0, Qt.RightButton)
        fuzzyCompare(c.yaw, -45, 1e-4)
        mouseDrag(g, 200, 200, -160, 0, Qt.LeftButton, Qt.ShiftModifier)
        fuzzyCompare(c.yaw, 0, 1e-4)
        kaydirmaYok(c)
        mouseDrag(g, 300, 100, 0, 40, Qt.RightButton)
        fuzzyCompare(c.egim, 35 + 40 / 400 * 90, 1e-4)
        mouseDrag(g, 300, 20, 0, 370, Qt.RightButton)
        compare(c.egim, 70)
        mouseDrag(g, 300, 390, 0, -370, Qt.RightButton)
        compare(c.egim, 15)
    }

    // Harita: iki parmak açılınca yakınlaşır, dönünce döndürür (dokunmatik; PinchHandler).
    // PinchHandler sürükleme eşiğinden sonra etkinleşir; eşiğe kadarki hareket sayılmaz ve bu pay ortama (Qt sürümü,
    // ölçek, sürükleme mesafesi) göre değişir. Bu yüzden yalnız etkinleşmeden SONRAKİ adımlar ölçülür: yakınlık parmak
    // arası uzaklıkla orantılı, yaw parmak açısının tersiyle bire bir değişmeli.
    function test_harita_iki_parmak() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)

        // Açma: parmaklar 100 px'ten 300 px'e, adım başına 10 px.
        let t = touchEvent(g)
        t.press(0, g, 270, 200).press(1, g, 370, 200).commit()
        const n = 20
        const z = [c.yakinlik]
        for (let i = 1; i <= n; ++i) {
            t.move(0, g, 270 - 5 * i, 200).move(1, g, 370 + 5 * i, 200).commit()
            z.push(c.yakinlik)
        }
        t.release(0, g, 270 - 5 * n, 200).release(1, g, 370 + 5 * n, 200).commit()
        let k = z.findIndex(v => v !== z[0])
        verify(k > 0 && k < n - 5, "açma jesti etkinleşmedi ya da çok geç etkinleşti (adım " + k + ")")
        const uzaklik = i => 100 + 10 * i
        fuzzyCompare(z[n] / z[k], uzaklik(n) / uzaklik(k), 0.02 * uzaklik(n) / uzaklik(k))
        verify(c.yakinlik > 1 && c.yakinlik <= 3.0001, "yakınlık " + c.yakinlik)
        fuzzyCompare(c.yaw, 0, 1e-3)

        // Döndürme: 100 px yarıçaplı çember üstünde saat yönünde 60°, adım başına 3°.
        const z0 = c.yakinlik
        t = touchEvent(g)
        t.press(0, g, 220, 200).press(1, g, 420, 200).commit()
        const yaw = [c.yaw]
        for (let i = 1; i <= n; ++i) {
            const a = i * 60 / n * Math.PI / 180
            t.move(0, g, 320 - 100 * Math.cos(a), 200 - 100 * Math.sin(a))
             .move(1, g, 320 + 100 * Math.cos(a), 200 + 100 * Math.sin(a)).commit()
            yaw.push(c.yaw)
        }
        t.release(0, g, 270, 200 - 100 * Math.sin(Math.PI / 3))
         .release(1, g, 370, 200 + 100 * Math.sin(Math.PI / 3)).commit()
        k = yaw.findIndex(v => v !== yaw[0])
        verify(k > 0 && k < n - 5, "döndürme jesti etkinleşmedi ya da çok geç etkinleşti (adım " + k + ")")
        // Saat yönü yaw'ı azaltır; dokunma noktaları tamsayıya yuvarlanır (≈ 0,5°).
        fuzzyCompare(yaw[n] - yaw[k], -(n - k) * 60 / n, 1.5)
        fuzzyCompare(c.yakinlik, z0, z0 * 0.01)   // dönüşte ölçek yalnız yuvarlama kadar oynar
    }

    // Eğim 15'ten 70'e sürüklenirken yüz (ve onunla güneş: isikDonusu = yüz − 45) değişmez. Sahne değişince o anki
    // eğimle, ilkGorunus'ta varsayılan eğimle yeniden seçilir. Bu ada 640×400'de serbest seçimde eğim 35 → 110,
    // eğim 20 → 290 (ölçüldü; Kotlin her karede yeniden seçer).
    function test_egim_yuzu_degistirmez() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        g.etkin = false   // rüzgâr yok: kareler karşılaştırılabilir
        const c = cizimi(g)
        yuzuBekle(c)
        const y0 = c.yuz
        compare(y0, 110)
        mouseDrag(g, 300, 380, 0, -360, Qt.RightButton)
        compare(c.egim, 15)
        for (let i = 0; i < 13; ++i) {
            mouseDrag(g, 300, 100, 0, 20, Qt.RightButton)   // +4,5° (son adım 70'e kırpılır)
            wait(40)
            compare(c.yuz, y0, "eğim " + c.egim)
        }
        compare(c.egim, 70)
        fuzzyCompare(c.yaw, 0, 1e-4)

        mouseDrag(g, 300, 380, 0, -330, Qt.RightButton)   // 70 − 74,25 → 15
        c.egim = 20
        // Çizici de sabit yüzü kullanır: aynı eğimde yeniden seçilen yüzün (290) karesi farklıdır.
        const sabitKare = grabImage(g)
        g.sahne = null
        g.sahne = ormanSahnesi
        tryCompare(c, "yuz", 290)
        verify(!grabImage(g).equals(sabitKare), "çizici sabit yüzü kullanmıyor")
        c.yaw = 180   // aynı bakış yönü (290 + 180 = 110 + 360), ama güneş yüzle döner: yine farklı
        verify(!grabImage(g).equals(sabitKare))
        c.yaw = 0
        g.ilkGorunus()
        compare(c.egim, 35)
        tryCompare(c, "yuz", 110)
    }

    // Dokunmatik yüzey (pixelDelta'lı tekerlek): haritada kaydırır; Ctrl/⌘ ile ve fare tekerleğiyle yakınlaştırır.
    function test_harita_dokunmatik_yuzey() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        yuzuBekle(c)
        const a = (c.yuz + c.yaw) * Math.PI / 180
        const u = 60 / 1 / 640
        olayUretici.tekerlek(g, 320, 200, 30, -20, 90, -60)
        compare(c.yakinlik, 1)
        fuzzyCompare(c.kaydirma.x, -(30 * Math.cos(a) + 20 * -Math.sin(a)) * u, 1e-4)
        fuzzyCompare(c.kaydirma.y, -(30 * -Math.sin(a) + 20 * -Math.cos(a)) * u, 1e-4)

        const p = c.zeminNoktasi(500, 300)
        olayUretici.tekerlek(g, 500, 300, 0, 40, 0, 120, Qt.ControlModifier)
        fuzzyCompare(c.yakinlik, 1.2, 1e-5)
        verify(uzaklik(c.ekranNoktasi(p), 500, 300) < 1.5)

        olayUretici.tekerlek(g, 320, 200, 0, 0, 0, 120)   // fare tekerleği
        fuzzyCompare(c.yakinlik, 1.44, 1e-5)
    }

    // Adada: dokunmatik yüzeyde yatay kaydırma döndürür; dikey kaydırma ve fare tekerleği sayfaya kalır.
    function test_ada_dokunmatik_yuzey() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Ada).gorunum
        const c = cizimi(g)
        olayUretici.tekerlek(g, 320, 200, 64, 5, 64, 5)
        fuzzyCompare(c.yaw, -18, 1e-4)
        wait(300)   // yeni hareket (eksen kilidi 200 ms sessizlikte çözülür)
        olayUretici.tekerlek(g, 320, 200, 3, 40, 0, 120)
        olayUretici.tekerlek(g, 320, 200, 0, 0, 0, 120)
        wait(300)
        olayUretici.tekerlek(g, 320, 200, 64, 0, 64, 0, Qt.ControlModifier)
        fuzzyCompare(c.yaw, -18, 1e-4)
        compare(c.yakinlik, 1)
        kaydirmaYok(c)
    }

    // Genel denetim (orman_gorunumu kararsızlığı): eksen kilidinin 200 ms sessizlikle çözülmesi olayların zamanına bakar,
    // zamanlayıcının tetiklenmesine değil. Yük altında (olay döngüsü meşgul) zamanlayıcı geç tetiklenir; 300 ms sonraki yeni
    // dikey hareket yine de eski yatay kilide takılıp döndürmemeli.
    function test_ada_eksen_kilidi_olay_zamanina_bakar() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Ada).gorunum
        const c = cizimi(g)
        olayUretici.tekerlek(g, 320, 200, 64, 5, 64, 5)
        fuzzyCompare(c.yaw, -18, 1e-4)
        const bas = Date.now()
        while (Date.now() - bas < 300) {}   // olay döngüsü meşgul: zamanlayıcı tetiklenemez
        olayUretici.tekerlek(g, 320, 200, 3, 40, 0, 120)
        fuzzyCompare(c.yaw, -18, 1e-4)
    }

    // Dar denetim m-e: sessizlik olayların kendi zaman damgasından ölçülür, işlendikleri andan değil. Olay döngüsü takılıp
    // eski hareketin son olayı ile 300 ms sonraki yeni hareketin ilki arka arkaya işlense de yeni (dikey) hareket eski
    // yatay kilide takılmaz.
    function test_ada_eksen_kilidi_olayin_kendi_zamanina_bakar() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Ada).gorunum
        const c = cizimi(g)
        olayUretici.tekerlek(g, 320, 200, 64, 5, 64, 5, 0, 50000000)
        fuzzyCompare(c.yaw, -18, 1e-4)
        olayUretici.tekerlek(g, 320, 200, 3, 40, 0, 120, 0, 50000300)
        fuzzyCompare(c.yaw, -18, 1e-4)
    }

    // Dar denetim m-i: hareketin ortasında zaman damgası taşımayan (sentetik) bir olay gelirse sessizlik iki ayrı saatten
    // (olay damgası ile işlenme anı) ölçülüp kilit yanlışlıkla çözülmez: aynı hareket yatay kilitte sürer.
    function test_ada_eksen_kilidi_damgasiz_olayda_cozulmez() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Ada).gorunum
        const c = cizimi(g)
        olayUretici.tekerlek(g, 320, 200, 64, 5, 64, 5, 0, 50000000)
        fuzzyCompare(c.yaw, -18, 1e-4)
        olayUretici.tekerlek(g, 320, 200, 3, 40, 3, 40, 0, 0)   // damgasız (0), hemen ardından
        fuzzyCompare(c.yaw, -18 - 3 * 18 / 64, 1e-4)
    }

    // Adada dokunmatik yüzeyin çapraz kaydırması hareket başında bir eksene kilitlenir: yatay başlayan hareket
    // dikeyleşse de döndürmeye devam eder; dikey başlayan hareket yatay kayma içerse de sayfaya kalır.
    function test_ada_capraz_kaydirma_kilitli() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Ada).gorunum
        const c = cizimi(g)
        // Gerçek dokunmatik yüzey olaylarında angleDelta da doludur (Qt Quick, angleDelta'sı boş ScrollUpdate'i
        // önceki olay kabul edildiyse uyumluluk kopyası sayıp yutar).
        olayUretici.tekerlek(g, 320, 200, 10, 2, 10, 2)
        olayUretici.tekerlek(g, 320, 200, 6, 8, 6, 8)
        olayUretici.tekerlek(g, 320, 200, 4, 9, 4, 9)
        fuzzyCompare(c.yaw, -20 / 640 * 180, 1e-4)
        wait(300)
        const once = c.yaw
        olayUretici.tekerlek(g, 320, 200, 1, 10, 1, 10)
        olayUretici.tekerlek(g, 320, 200, 8, 6, 8, 6)
        olayUretici.tekerlek(g, 320, 200, 9, 2, 9, 2)
        compare(c.yaw, once)
    }

    // macOS'ta fiziksel Ctrl Qt'de MetaModifier'dır: Ctrl + tekerlek de ⌘ gibi yakınlaştırır.
    function test_harita_meta_tekerlek_yakinlastirir() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        yuzuBekle(c)
        olayUretici.tekerlek(g, 320, 200, 0, 40, 0, 120, Qt.MetaModifier)
        fuzzyCompare(c.yakinlik, 1.2, 1e-5)
        fuzzyCompare(c.kaydirma.x, 0, 1e-3)   // ortadaki imleç: kaydırma yalnız yuvarlama
        fuzzyCompare(c.kaydirma.y, 0, 1e-3)
    }

    // Küçük titreme (eşik altı) görünüşü kımıldatmaz; eşiği aşan sürüklemenin tamamı uygulanır (titreme dahil).
    function test_surukleme_esigi() {
        rhiGerekir()
        for (const tur of [OrmanGorunumu.Ada, OrmanGorunumu.Harita]) {
            const g = kur(tur).gorunum
            const c = cizimi(g)
            yuzuBekle(c)
            mousePress(g, 200, 200)
            mouseMove(g, 202, 201)
            mouseMove(g, 199, 202)
            mouseRelease(g, 199, 202)
            compare(c.yaw, 0)
            kaydirmaYok(c)
            // Çift tık titremeli: ilk görünüş, kayma yok.
            c.yaw = 10
            mouseDoubleClickSequence(g, 300, 150)
            mousePress(g, 300, 150)
            mouseMove(g, 302, 151)
            mouseRelease(g, 302, 151)
            compare(c.yaw, 0)
            kaydirmaYok(c)
            if (tur === OrmanGorunumu.Ada) {
                mousePress(g, 200, 200)
                mouseMove(g, 203, 200)
                mouseMove(g, 240, 200)
                mouseRelease(g, 240, 200)
                fuzzyCompare(c.yaw, -40 / 640 * 180, 1e-4)
            }
        }
    }

    // Haritada kaydırma sahnenin sınırında durur (orman ekrandan sürüklenip kaybolmaz); sürükleme kaptırılmaz.
    function test_harita_kaydirma_sinirli() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        yuzuBekle(c)
        const s = c.sahneSiniri
        verify(s.width > 0 && s.height > 0)
        for (let i = 0; i < 30; ++i)
            mouseDrag(g, 600, 380, -580, -360)
        verify(Math.abs(c.kaydirma.x) <= s.width / 2 + 1e-4, "x " + c.kaydirma.x)
        verify(Math.abs(c.kaydirma.y) <= s.height / 2 + 1e-4, "z " + c.kaydirma.y)
        verify(Math.abs(c.kaydirma.x) > 0 || Math.abs(c.kaydirma.y) > 0)
        // Yakınlaştırma da sınırı aşamaz.
        for (let i = 0; i < 40; ++i)
            mouseWheel(g, 2, 2, 0, -120)
        verify(Math.abs(c.kaydirma.x) <= s.width / 2 + 1e-4)
        verify(Math.abs(c.kaydirma.y) <= s.height / 2 + 1e-4)
        compare(findChild(g, "ormanFaresi").preventStealing, true)
        g.tur = OrmanGorunumu.Ada
        compare(findChild(g, "ormanFaresi").preventStealing, false)
    }

    // Yerleşim (tuvalin çerçeve kuralı): ada cerceveAlani'na taşınır ve küçülür; sürükleme yerleşimi değiştirmez
    // (ilk görünüşe dönünce aynı yer); imleç altı yakınlaştırma yerleşimle de doğru.
    function test_cerceve_alani() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        yuzuBekle(c)
        const p = c.zeminNoktasi(320, 200)
        verify(p)
        g.cerceveAlani = Qt.rect(440, 260, 160, 100)
        tryVerify(function() {
            const s = c.ekranNoktasi(p)
            return s && s.x > 400 && s.x < 640 && s.y > 220 && s.y < 400
        }, 3000, "orta noktası alana taşınmadı")
        const yer = c.ekranNoktasi(p)
        mouseDrag(g, 300, 200, 80, 30)
        verify(uzaklik(c.ekranNoktasi(p), yer.x, yer.y) > 5)
        g.ilkGorunus()
        verify(uzaklik(c.ekranNoktasi(p), yer.x, yer.y) < 0.5)
        const q = c.zeminNoktasi(500, 300)
        mouseWheel(g, 500, 300, 0, 120)
        verify(uzaklik(c.ekranNoktasi(q), 500, 300) < 1.5)
        g.cerceveAlani = Qt.rect(0, 0, 0, 0)
        g.ilkGorunus()
        tryVerify(function() { return uzaklik(c.ekranNoktasi(p), 320, 200) < 0.5 }, 3000, "yerleşim kalkmadı")
    }

    // Dokunmatik yüzeyin yerel jestleri: sıkıştırma merkezine doğru yakınlaştırır, döndürme döndürür.
    function test_harita_yerel_jestler() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        yuzuBekle(c)
        const p = c.zeminNoktasi(450, 150)
        olayUretici.jest(g, Qt.ZoomNativeGesture, 0.5, 450, 150)
        fuzzyCompare(c.yakinlik, 1.5, 1e-4)
        const s = c.ekranNoktasi(p)
        verify(uzaklik(s, 450, 150) < 1.5, "jest merkezi → " + s.x + "," + s.y)
        olayUretici.jest(g, Qt.RotateNativeGesture, 20, 320, 200)
        fuzzyCompare(c.yaw, -20, 1e-3)   // dokunmatik döndürmeyle aynı işaret (PinchHandler'ın açısı)
    }

    // Çift tık ilk görünüşe döner (tür kalır); işlev de aynısını yapar.
    function test_cift_tik_ilk_gorunus() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        c.yaw = 30
        c.egim = 50
        c.yakinlik = 2
        c.kaydirma = Qt.vector2d(3, -4)
        mouseDoubleClickSequence(g, 320, 200)
        compare(c.yaw, 0)
        compare(c.egim, 35)
        compare(c.yakinlik, 1)
        kaydirmaYok(c)
        compare(c.tur, OrmanGorunumu.Harita)

        c.yaw = 10
        g.ilkGorunus()
        compare(c.yaw, 0)
    }

    // Fidan: etkileşim yok.
    function test_fidan_etkilesim_yok() {
        rhiGerekir()
        const g = kur(OrmanGorunumu.Fidan).gorunum
        const c = cizimi(g)
        c.yaw = 10
        mouseDrag(g, 200, 200, 160, 0)
        mouseDrag(g, 200, 200, 160, 0, Qt.RightButton)
        mouseWheel(g, 320, 200, 0, 120)
        mouseDoubleClickSequence(g, 320, 200)
        compare(c.yaw, 10)
        compare(c.yakinlik, 1)
        compare(c.egim, 35)
    }

    // Rüzgâr yalnız etkin ve görünürken kare ister (~30 kare/sn); gizliyken pencere hiç kare kurmaz.
    function test_gizliyken_animasyon_durur() {
        rhiGerekir()
        const kap = kur(OrmanGorunumu.Ada)
        const g = kap.gorunum
        const c = cizimi(g)
        let kareler = 0
        const say = function() { ++kareler }
        // Gizlenmenin kendi kareleri (yük altında gecikebilir) bitene dek: 250 ms karesiz geçene dek, en çok 3 sn. Kare akışı
        // sürüyorsa ardından gelen 500 ms'lik denetim düşer.
        const durulsun = function() {
            for (let i = 0; i < 12; ++i) {
                const a = kareler
                wait(250)
                if (kareler === a)
                    return
            }
        }
        sinama.Window.window.afterAnimating.connect(say)
        try {
            verify(g.cizilebilir)
            verify(c.canli)
            // Genel denetim (kararsızlık): yük altında 500 ms'de 5 kare çıkmayabilir; görünürken kare akışı süresiz beklenmez,
            // en çok 3 sn içinde gelmeli.
            tryVerify(function() { return kareler >= 5 }, 3000, "görünürken kare: " + kareler)

            g.visible = false
            verify(!c.canli)
            durulsun()
            let once = kareler
            wait(500)
            compare(kareler, once, "gizliyken kare kuruldu")

            g.visible = true
            tryVerify(function() { return kareler >= once + 5 }, 2000, "yeniden görününce rüzgâr sürmeli")

            g.etkin = false
            verify(!c.canli)
            durulsun()
            once = kareler
            wait(500)
            compare(kareler, once, "etkin değilken kare kuruldu")

            // Üst öğe gizlenince de durur (görünürlük kalıtılır).
            g.etkin = true
            verify(c.canli)
            kap.visible = false
            verify(!c.canli)
            durulsun()
            once = kareler
            wait(500)
            compare(kareler, once, "üst öğe gizliyken kare kuruldu")
        } finally {
            sinama.Window.window.afterAnimating.disconnect(say)
        }
    }

    // QRhi yokken (yazılım arka ucu) orman yerine cam kart; etkileşim çökertmez.
    function test_yazilim_arka_ucu() {
        if (!yazilim)
            skip("RHI'li arka uç: bu işlev orman_gorunumu_yazilim girdisinde koşar (QT_QUICK_BACKEND=software)")
        const g = kur(OrmanGorunumu.Harita).gorunum
        const c = cizimi(g)
        verify(grabImage(g).width > 0)   // yazılım çizicisiyle bir kare
        tryCompare(g, "cizilebilir", false)
        const kart = findChild(g, "cizilemiyorKarti")
        verify(kart, "kart bulunamadı")
        verify(kart.visible)
        verify(kart.width > 0 && kart.height > 0)
        compare(findChild(kart, "cizilemiyorYazisi").text,
                "Bu bilgisayarda orman çizilemiyor (grafik sürücüsü desteklemiyor).")
        verify(!c.visible)
        verify(!c.canli)
        mouseDrag(g, 200, 200, 100, 40)
        mouseWheel(g, 320, 200, 0, 120)
        mouseDoubleClickSequence(g, 320, 200)
        verify(grabImage(g).width > 0)
        verify(kart.visible)
    }
}
