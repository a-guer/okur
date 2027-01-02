import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import QtTest
import KelamOkur

TestCase {
    id: sinama
    name: "Bilesenler"
    width: 800
    height: 600
    visible: true
    when: windowShown

    Component {
        id: solukBileseni
        SolukOge {
            Text { text: "Kelimeler"; width: 120; height: 30 }
        }
    }

    // Basic denetimleri devre dışıyken kendi solukluklarını ekler (RoundButton arka planı 0.3): SolukOge
    // içindekiler etkin kalmalı, girdiyi SolukOge almalı.
    Component {
        id: solukDenetimBileseni
        SolukOge {
            property alias yuvarlak: yuvarlakOgesi
            property alias kutu: kutuOgesi
            Row {
                RoundButton { id: yuvarlakOgesi; text: "Sırada"; hoverEnabled: true }
                CheckBox { id: kutuOgesi; text: "Bakılan kelimelerin altını çiz"; hoverEnabled: true }
            }
        }
    }

    function etkinOpaklik(oge, kok) {
        let o = 1
        for (let p = oge; p; p = p.parent) {
            o *= p.opacity
            if (p === kok)
                break
        }
        return o
    }

    Component {
        id: camBileseni
        CamPanel { width: 300; height: 200 }
    }

    Component {
        id: kagitBileseni
        KagitPanel { width: 300; height: 200 }
    }

    Component {
        id: anahtarBileseni
        Anahtar {}
    }

    // Açık anahtar ilk çiziminde yerinde: tutamak sağda, soldan kayarak gelmez (Takip profil denetimi: Ayarlar › Eşitleme
    // açılırken "Notlarımı sorumlumla paylaş" izi dolu, tutamağı solda bir kare göründü — açık mı kapalı mı belirsiz).
    // Yalnız basınca kayar; iki uçta da iz ve tutamak aynı hâli söyler.
    function test_anahtar_acilista_yerinde() {
        const a = createTemporaryObject(anahtarBileseni, sinama, {acik: true})
        const t = findChild(a, "anahtarTutamagi")
        verify(t)
        const sag = a.width - t.width - 3
        compare(a.width, 44)
        let konumlar = [t.x]
        t.xChanged.connect(() => konumlar.push(t.x))
        for (let i = 0; i < 6; ++i) {
            waitForRendering(a)
            wait(20)
        }
        compare(konumlar.filter(x => x !== sag), [], "açılışta tutamak kaydı: " + konumlar.join(", "))
        a.acik = false
        tryCompare(t, "x", 3, 1000)
        compare(t.color, Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b, 0.7))
        a.acik = true
        tryCompare(t, "x", sag, 1000)
        compare(t.color, Tema.vurguYazi)
    }

    // QML'deki Ayarlar tekili C++'taki Ayarlar::ornek()'tir: QML'in yazdığı ayar Tema'ya (ve okuyucuya) ulaşır.
    // (Varsayılan kurucusu varken Qt create() yerine ayrı bir örnek kuruyordu.)
    function test_ayarlar_tekili_cpp_ile_ayni() {
        const eski = Ayarlar.kitapYazisi
        Ayarlar.kitapYazisi = 1
        verify(Tema.govdeAilesi.indexOf("Souvenir") >= 0, Tema.govdeAilesi)
        Ayarlar.kitapYazisi = 0
        compare(Tema.govdeAilesi, "Literata")
        Ayarlar.kitapYazisi = eski
    }

    function test_soluk_oge_bildirim_gosterir() {
        Bildirim.parent = sinama   // uygulamada Main.qml bildirim katmanına koyar
        const soluk = createTemporaryObject(solukBileseni, sinama)
        verify(soluk)
        compare(soluk.opacity, 0.45)
        compare(soluk.Accessible.description, "Sonraki sürümde")
        verify(soluk.width >= 120 && soluk.height >= 30)
        verify(!Bildirim.visible)
        mouseClick(soluk)
        compare(Bildirim.metin, "Sonraki sürümde")
        verify(Bildirim.visible)
        wait(1500)
        verify(Bildirim.visible)
        wait(600)   // 2100 ms
        verify(!Bildirim.visible)
    }

    function test_soluk_oge_denetimi_soldurmaz_girdiyi_alir() {
        Bildirim.parent = sinama
        const soluk = createTemporaryObject(solukDenetimBileseni, sinama)
        verify(soluk)
        // İçteki Basic denetimler etkin kalır: ek soluklaşma yok, etkin opaklık tam 0.45.
        verify(soluk.yuvarlak.enabled && soluk.kutu.enabled)
        fuzzyCompare(etkinOpaklik(soluk.yuvarlak.background, soluk), 0.45, 1e-6)
        fuzzyCompare(etkinOpaklik(soluk.kutu.contentItem, soluk), 0.45, 1e-6)
        // Erişilebilirlik: ad içerikteki ilk metinden, açıklama bildirim.
        compare(soluk.Accessible.name, "Sırada")
        compare(soluk.Accessible.description, "Sonraki sürümde")
        // Fare: üstüne gelme ve tıklama içe geçmez; tıklama bildirimi gösterir.
        mouseMove(soluk.kutu, soluk.kutu.width / 2, soluk.kutu.height / 2)
        verify(!soluk.kutu.hovered && !soluk.yuvarlak.hovered)
        Bildirim.acik = false
        mouseClick(soluk.kutu)
        verify(!soluk.kutu.checked)
        compare(Bildirim.metin, "Sonraki sürümde")
        verify(Bildirim.visible)
        // Klavye: içteki denetimler Tab zincirinde değil; SolukOge'nin kendisi odak alır.
        verify(!soluk.yuvarlak.activeFocusOnTab && !soluk.kutu.activeFocusOnTab)
        compare(soluk.yuvarlak.focusPolicy, Qt.NoFocus)
        verify(soluk.activeFocusOnTab)
    }

    function test_cam_panel_etkisi() {
        const panel = createTemporaryObject(camBileseni, sinama)
        verify(panel)
        const etki = findChild(panel, "camEtkisi")
        verify(etki)
        verify(etki instanceof MultiEffect)
        verify(etki.blurEnabled)
        compare(etki.saturation, 0.5)
        // Kart gölgesi herkul.org gibi iki katmandır (y 2 / 4 px ve y 6 / 16 px); MultiEffect shadowColor'ı öncül
        // çarpımlı sayar: renk opak, alfa shadowOpacity'de olmalı (yoksa gölge arka planı açar).
        const kart = findChild(panel, "kartGolgesi")
        verify(kart)
        const golgeler = []
        for (let i = 0; i < kart.children.length; ++i)
            if (kart.children[i].objectName === "golgeEtkisi")
                golgeler.push(kart.children[i])
        compare(golgeler.length, 2)
        for (let i = 0; i < 2; ++i) {
            const g = golgeler[i], katman = Tema.kartGolgesi[i]
            verify(g.shadowEnabled)
            compare(g.shadowVerticalOffset, katman.y)
            compare(g.shadowColor.a, 1)
            fuzzyCompare(g.shadowOpacity, katman.renk.a, 0.002)
            verify(g.maskEnabled && g.maskInverted)   // CSS: gölge kutunun içine düşmez
        }
        compare(findChild(panel, "camDolgusu").color, Tema.yuzey)

        const kagit = createTemporaryObject(kagitBileseni, sinama)
        compare(findChild(kagit, "camDolgusu").color, Tema.kagit)
        compare(findChild(kagit, "camDolgusu").color.a, 1)   // kâğıt opak
        compare(Tema.kagit.a, 1)
        compare(findChild(kagit, "camKenari").border.color, Tema.cizgi)
        compare(findChild(kagit, "camKenari").radius, Tema.yaricap)
        compare(kagit.camli, false)   // düz kâğıt: yazının arkasında bulanıklık yok
    }

    Component {
        id: golgeBileseni
        Golge { width: 100; height: 60 }
    }

    // Bulanıklık eşlemesi: blurMax 64 × shadowBlur 0.85 ≈ CSS 32 px; 48 px'e kadar blurMax büyür.
    function test_golge_bulanikligi() {
        const g32 = createTemporaryObject(golgeBileseni, sinama, {bulanik: 32})
        compare(g32.blurMax, 64)
        fuzzyCompare(g32.shadowBlur, 0.85, 0.001)
        const g48 = createTemporaryObject(golgeBileseni, sinama, {bulanik: 48})
        compare(g48.blurMax, 82)
        compare(g48.shadowBlur, 1)
        const g16 = createTemporaryObject(golgeBileseni, sinama, {bulanik: 16})
        compare(g16.blurMax, 64)
        fuzzyCompare(g16.shadowBlur, 0.425, 0.001)
    }

    // CSS spread: eksi yayılmada gölgenin kaynağı kutudan her yanda o kadar küçüktür; içi silen maske kutu boyunda kalır.
    function test_golge_yayilmasi() {
        const g = createTemporaryObject(golgeBileseni, sinama, {yayilma: -28, yaricap: 3})
        const kaynak = findChild(g, "golgeKaynagi")
        const maske = findChild(g, "golgeMaskesi")
        compare(kaynak.x, 28)
        compare(kaynak.y, 28)
        compare(kaynak.width, 100 - 56)
        compare(kaynak.height, 60 - 56)
        compare(kaynak.radius, 0)
        verify(g.source !== maske)
        compare(g.source.width, 100)   // doku etkinin kutusuna gerilir: kap kutu boyunda
        compare(g.source.height, 60)
        compare(maske.width, 100)
        compare(maske.height, 60)
        compare(maske.radius, 3)
        verify(g.maskSource === maske && g.maskInverted)
        // Maske etkinin payını da kapsar; yoksa paya gerilir ve gölge hiç görünmez.
        tryVerify(() => g.itemRect.y < 0 && g.itemRect.height > 60)
        tryCompare(maske.layer, "sourceRect", g.itemRect)
        // Varsayılan: yayılma yok, kaynak kutunun kendisi.
        const d = createTemporaryObject(golgeBileseni, sinama)
        compare(d.yayilma, 0)
        verify(d.source === findChild(d, "golgeMaskesi"))
    }

    Component {
        id: okumaKagidiBileseni
        OkumaKagidi {
            width: 300
            height: 200
            Text { objectName: "kagittakiYazi"; text: "Yazı" }
        }
    }

    // Kâğıt dokusu yalnız ayarla; yazının altında, kâğıdın kenar çizgisinin içinde. Adres Goruntuler'den: sağlayıcıyı o kurar
    // (elle yazılan adres, tekile daha önce dokunulmamış pencerede boş kalırdı).
    function test_kagit_dokusu() {
        verify(!Ayarlar.kagitDokusu)
        const k = createTemporaryObject(okumaKagidiBileseni, sinama)
        const doku = findChild(k, "kagitDokusu")
        verify(doku)
        verify(!doku.visible)
        compare(String(doku.source), "")
        try {
            Ayarlar.okumaTemasi = 0
            Ayarlar.kagitDokusu = true
            tryCompare(doku, "status", Image.Ready)
            verify(doku.visible)
            const acik = String(doku.source)
            compare(acik, Goruntuler.kagitDokusuAdresi(false))
            compare(doku.sourceSize.width, 256)
            compare(doku.fillMode, Image.Tile)
            compare(Qt.rect(doku.x, doku.y, doku.width, doku.height), Qt.rect(1, 1, 298, 198))
            const sira = Array.from(k.children)
            verify(sira.indexOf(doku) > sira.indexOf(findChild(k, "golgeEtkisi")))
            verify(sira.indexOf(doku) < sira.indexOf(findChild(k, "kagittakiYazi")))
            for (const tema of [2, 6, 7]) {
                Ayarlar.okumaTemasi = tema
                compare(String(doku.source), Goruntuler.kagitDokusuAdresi(true))
                verify(String(doku.source) !== acik)
                tryCompare(doku, "status", Image.Ready)
                compare(findChild(k, "golgeEtkisi").renk, Qt.rgba(0, 0, 0, 0.55))
            }
            Ayarlar.okumaTemasi = 4
            compare(String(doku.source), acik)
            compare(findChild(k, "golgeEtkisi").renk, Qt.rgba(18 / 255, 28 / 255, 58 / 255, 0.35))
        } finally {
            Ayarlar.kagitDokusu = false
            Ayarlar.okumaTemasi = -1
        }
        compare(String(doku.source), "")
    }

    Component {
        id: hepsiBileseni
        Column {
            property alias alan: alanOgesi
            property alias vurgulu: vurguluOgesi
            property alias cubuk: cubukOgesi
            property alias secim: secimOgesi
            property alias dugme: dugmeOgesi
            UstCubuk { width: 600; Row { Yazi { text: "Okur"; baslik: true; punto: 26 } } }
            Dugme { id: dugmeOgesi; text: "Devam et"; yukseklik: 48 }
            IkinciDugme { simge: "geri" }
            IlerlemeCubugu { id: cubukOgesi; width: 200; deger: 0.41; kalinlik: 6 }
            AramaAlani { id: alanOgesi; yerTutucu: "Kitap ya da cümle ara" }
            AramaAlani { id: vurguluOgesi; width: 500; vurgulu: true; metin: "hikmet" }
            Secim { id: secimOgesi; width: 300; model: ["Literata", "Herkul Souven"] }
            Simge { ad: "ayarlar" }
            KagitPanel { width: 100; height: 50 }
        }
    }

    function test_bilesenler_uyarisiz_yuklenir() {
        failOnWarning(/.*/)
        const k = createTemporaryObject(hepsiBileseni, sinama)
        verify(k)
        compare(k.alan.height, 42)       // tuvalde <label> content-box: 40 + 2 × kalin
        compare(k.alan.width, 350)       // flex: 0 1 320px + 2 × 14 + 2 × kalin (varsayılan)
        compare(k.vurgulu.height, 56)    // 52 + 2 × (kalin + 1)
        compare(k.dugme.height, 48)      // <button> border-box
        compare(k.secim.height, 44)
        compare(k.secim.displayText, "Literata")
        k.alan.metin = "ışık"
        compare(k.alan.metin, "ışık")
        let kabul = ""
        k.vurgulu.kabul.connect(m => kabul = m)
        k.vurgulu.forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(kabul, "hikmet")
        wait(50)
    }

    Component {
        id: camliEkran
        Item {
            CamPanel { objectName: "denenenCam"; x: 40; y: 120; width: 400; height: 230 }
        }
    }

    // Gerçek pencerede cam paneli ArkaPlan'a bağlanır: kopya ArkaPlan'ın panel bölgesini (her yanda `pay`) alır,
    // bulanıklık değerleri ölçülen eşlemede; ekran değişince kopya yenilenir.
    function test_uygulama_cam_paneli_bagli() {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            Gezgin.kok(camliEkran)
            tryVerify(() => findChild(pencere.contentItem, "denenenCam") !== null)
            const panel = findChild(pencere.contentItem, "denenenCam")
            const cam = findChild(panel, "cam")
            const kopya = findChild(panel, "camKopyasi")
            const etki = findChild(panel, "camEtkisi")
            verify(cam && kopya && etki)
            verify(cam.visible)
            verify(kopya.sourceItem === pencere.arkaPlan)
            compare(etki.blurMax, 68)
            compare(etki.blur, 1.0)
            compare(panel.pay, 72)
            tryVerify(() => {
                const r = panel.mapToItem(pencere.arkaPlan, -panel.pay, -panel.pay,
                                          panel.width + 2 * panel.pay, panel.height + 2 * panel.pay)
                const k = kopya.sourceRect
                return k.x === r.x && k.y === r.y && k.width === r.width && k.height === r.height
            })
            // Pencere kenarında: ArkaPlan taşma payı sayesinde kopya ArkaPlan'ın içinde kalır.
            verify(kopya.sourceRect.x >= 0 && kopya.sourceRect.y >= 0)
            const once = panel.yenilemeSayisi
            pencere.screenChanged()
            compare(panel.yenilemeSayisi, once + 1)
        } finally {
            pencere.destroy()
        }
    }

    Component {
        id: iletiBileseni
        IletiPenceresi { baslik: "Deneme"; Yazi { text: "Metin" } }
    }

    // Soru penceresi kapanıp yeniden açılınca camın kopyası yeniden alınır: gizliyken istenen yenileme (ör. tema
    // değişince) çizilmez ve kopya boş kalıyordu (koyu temada pencerenin arkasındaki kapaklar görünüyordu).
    function test_cam_yeniden_gorununce_yenilenir() {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            const p = iletiBileseni.createObject(pencere.contentItem)
            verify(p)
            p.open()
            tryVerify(() => p.opened)
            compare(p.background.objectName, "camPanel")
            verify(findChild(p.background, "cam").visible)
            p.close()
            tryVerify(() => !p.visible)
            const once = p.background.yenilemeSayisi
            p.open()
            tryVerify(() => p.opened)
            verify(p.background.yenilemeSayisi > once)
            p.close()
            tryVerify(() => !p.visible)
            p.destroy()
        } finally {
            pencere.destroy()
        }
    }

    Component {
        id: yazilarBileseni
        Column {
            property alias normal13: n13
            property alias normal14: n14
            property alias baslik34: b34
            property alias kapak19: k19
            property alias sinirli: snr
            Yazi { id: n13; text: "OKUMAYA DEVAM ET"; punto: 13; agirlik: 700 }
            Yazi { id: n14; text: "Sayfa 312 / 760"; punto: 14 }
            Yazi { id: b34; text: "Sözler · Yirmi Üçüncü Söz"; baslik: true; punto: 34; satirAraligi: 1.1 }
            Yazi { id: k19; width: 140; text: "Sikke-i Tasdîk-ı Gaybî Mesnevî-i Nûriye"; baslik: true; punto: 19
                   satirAraligi: 1.15; wrapMode: Text.Wrap }
            // Yüksekliği sınırlı, sonu kesilen çok satırlı başlık (kapak): iç boşluk döngüye girmemeli.
            Yazi { id: snr; width: 120; height: 50; text: "İman ve Küfür Muvazeneleri Asâ-yı Mûsâ Kastamonu Lâhikası";
                   baslik: true; punto: 19; satirAraligi: 1.15; wrapMode: Text.Wrap; elide: Text.ElideRight }
        }
    }

    // Yazi'nın satır kutusu CSS'teki gibi: normal = yuvarlanmış yükselim + iniş (Chrome), line-height katsayısıyla
    // n × kutu; taban çizgisi yarım aralıkla.
    function test_yazi_css_satir_kutusu() {
        failOnWarning(/.*/)
        const y = createTemporaryObject(yazilarBileseni, sinama)
        verify(y)
        compare(y.normal13.height, 16)
        compare(y.normal14.height, 18)
        fuzzyCompare(y.baslik34.height, 37.4, 0.01)
        fuzzyCompare(y.baslik34.baselineOffset, 32.2, 0.02)   // (37.4 − (35 + 8)) / 2 + 35
        verify(y.kapak19.lineCount >= 2)
        fuzzyCompare(y.kapak19.height, y.kapak19.lineCount * 19 * 1.15, 0.01)
        fuzzyCompare(y.kapak19.baselineOffset, (21.85 - 24) / 2 + 20, 0.02)
        compare(y.sinirli.height, 50)
        y.sinirli.text = y.sinirli.text + " Sözler"
        y.sinirli.width = 100
        wait(20)
    }

    function test_uygulama_acilir() {
        failOnWarning(/.*/)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            verify(findChild(pencere.contentItem, "yigin"))
            verify(pencere.arkaPlan)
            compare(Gezgin.yigin, findChild(pencere.contentItem, "yigin"))
            compare(Bildirim.parent, findChild(pencere.contentItem, "bildirimKatmani"))
            wait(100)
        } finally {
            pencere.destroy()
        }
    }

    // Bir kerelik sözlük bildirimi (sözlüksüz 0.1.0'la bağlanmış kurulum): cam panelli soru penceresi, iki temada;
    // güncel sözlük maddesi; Esc kapatmaz; iki düğme sürümü yazar, "Sözlüğü kapalı tut" ağı kapalı tutar.
    Component {
        id: sozlukOnayBileseni
        SozlukOnayPenceresi {}
    }

    function test_sozluk_onay_penceresi_data() {
        return [
            { tag: "Tamam · açık tema", tema: 0, dugme: "sozlukTamamDugmesi", kapali: false },
            { tag: "Sözlüğü kapalı tut · koyu tema", tema: 1, dugme: "sozlukKapaliTutDugmesi", kapali: true }
        ]
    }

    function test_sozluk_onay_penceresi(veri) {
        const eskiTema = Ayarlar.temaKipi
        Ayarlar.temaKipi = veri.tema
        Ayarlar.sozlukOnaySurumu = 0
        Ayarlar.sozlukKapali = false
        try {
            const p = createTemporaryObject(sozlukOnayBileseni, sinama, { bekliyor: true })
            verify(p)
            tryVerify(() => p.opened)
            compare(Tema.koyu, veri.tema === 1)
            compare(p.background.objectName, "camPanel")
            compare(findChild(p.contentItem, "pencereBasligi").text, "Sözlük sunucusuna gidenler")
            compare(findChild(p.contentItem, "sozlukOnayGirisi").text,
                    "Sözlükte giden bilgiler değişti. Sözlüğü kullandığında bu bilgisayardan yalnız şunlar gider:")
            const metin = findChild(p.contentItem, "sozlukOnayMetni").text
            verify(metin.startsWith("Bir kelimeye ya da seçtiğin kısa bir metne baktığında: o kelime ya da metin ve iki yanındaki en çok 40'ar harflik metin"))
            verify(metin.indexOf("Bir sözlük maddesini açınca (Kelimeler ekranından da) o maddenin kimliği") > 0)
            verify(metin.indexOf("Sözlükte ararken yazdığın harfler ve sözlüğe sorduğun soru") > 0)
            verify(metin.endsWith("20 saniyede bir içi boş bir yoklama yapılır."))
            compare(findChild(p.contentItem, "sozlukTamamDugmesi").text, "Tamam")
            compare(findChild(p.contentItem, "sozlukKapaliTutDugmesi").text, "Sözlüğü kapalı tut")
            // Seçim yapılmalı: Esc kapatmaz.
            keyClick(Qt.Key_Escape)
            wait(50)
            verify(p.opened)
            compare(Ayarlar.sozlukOnaySurumu, 0)
            mouseClick(findChild(p.contentItem, veri.dugme))
            tryVerify(() => !p.visible)
            compare(Ayarlar.sozlukOnaySurumu, 3)
            compare(Ayarlar.sozlukKapali, veri.kapali)
            compare(SozlukVekili.agKapali, veri.kapali)
        } finally {
            Ayarlar.sozlukKapali = false
            Ayarlar.temaKipi = eskiTema
        }
    }

    // Güncel onay metninden önce bağlanmış kuruluma bir kerelik hesap bildirimi (Task 14): cam panel, iki temada; Takip
    // raporu metni, plan bildirimini görmemiş kurulumda (sürüm 0) plan sorgusu da; canlı paylaşım sorusu. "Aç" canlı
    // paylaşımı açar; "Şimdi değil" ve Esc kapalı bırakır; üçü de sürümü yazar. Gereksiz kalıp kendiliğinden
    // kapanırsa yazılmaz. Final inceleme I2: "Notlarımı da sorumlumla paylaş" anahtarı Ayarlar'daki değer (varsayılan
    // açık) ne olursa olsun kapalı başlar; yanıt (Esc dahil) anahtarın hâlini yazar.
    Component {
        id: hesapOnayBileseni
        HesapOnayPenceresi { denetleyici: BaglanDenetleyici {} }
    }

    function test_hesap_onay_penceresi_data() {
        return [
            { tag: "Aç · notlar açıldı · açık tema · sürüm 1", tema: 0, surum: 1, yol: "ac", notlar: true },
            { tag: "Şimdi değil · notlar kapalı · koyu tema · sürüm 1", tema: 1, surum: 1, yol: "simdiDegil",
              notlar: false },
            { tag: "Esc · notlar açıldı · açık tema · sürüm 0", tema: 0, surum: 0, yol: "esc", notlar: true }
        ]
    }

    function test_hesap_onay_penceresi(veri) {
        const eskiTema = Ayarlar.temaKipi
        const eskiSurum = Ayarlar.hesapOnaySurumu
        const eskiCanli = Ayarlar.canliPaylasimOnaySurumu
        const eskiNot = Ayarlar.notPaylasimi
        Ayarlar.temaKipi = veri.tema
        Ayarlar.hesapOnaySurumu = veri.surum
        Ayarlar.canliPaylasim = false
        Ayarlar.notPaylasimi = true
        try {
            const p = createTemporaryObject(hesapOnayBileseni, sinama, { bekliyor: true })
            verify(p)
            tryVerify(() => p.opened)
            compare(Tema.koyu, veri.tema === 1)
            compare(p.background.objectName, "camPanel")
            compare(findChild(p.contentItem, "pencereBasligi").text, "Sorumluna giden raporlar")
            const metin = findChild(p.contentItem, "hesapOnayMetni").text
            verify(metin.startsWith("Bu bilgisayar da telefon gibi okuma ormanını, okuma planlarının durumunu ve okuma "
                                    + "sürelerini sorumluna gönderir; not paylaşımı açıksa notlarını da (sorumlunun "
                                    + "anahtarıyla şifreli)."), metin)
            verify(metin.indexOf("yalnız cihazlar arasında eşitleme açıkken") > 0)
            const plan = findChild(p.contentItem, "hesapOnayPlanMetni")
            compare(plan.visible, veri.surum < 1)
            verify(plan.text.indexOf("yalnız bu bilgisayarın bağlantı kimliği gider") > 0)
            compare(findChild(p.contentItem, "hesapOnayCanliSorusu").text,
                    "Şu an okuduğun kitabı da paylaşmak ister misin?")
            verify(findChild(p.contentItem, "hesapOnayCanliMetni").text.indexOf("o an bu bilgisayarda okuduğun kitabı") >= 0)
            compare(findChild(p.contentItem, "hesapOnaySimdiDegilDugmesi").text, "Şimdi değil")
            compare(findChild(p.contentItem, "hesapOnayAcDugmesi").text, "Aç")
            verify(metin.indexOf("başlangıçta açık") < 0, metin)
            compare(findChild(p.contentItem, "hesapOnayNotAdi").text, "Notlarımı da sorumlumla paylaş")
            verify(findChild(p.contentItem, "hesapOnayNotMetni").text.indexOf("yalnız sorumlun açabilir") > 0)
            // Uzun bildirim küçük pencerede (sınama 800 × 600; uygulamanın en küçüğü 960 × 640) sığar: yalnız gövde kayar
            // (çubuk ve alt kenarda solma); karar sorusu ve açıklaması kaymaz, düğmelerin hemen üstünde tam görünür.
            const ortu = p.parent
            verify(p.y >= 16 && p.y + p.height <= ortu.height - 16, `${p.y} + ${p.height} / ${ortu.height}`)
            const govde = findChild(p.contentItem, "hesapOnayGovdeKaydirici")
            verify(govde.kayar, `${govde.height} / ${govde.contentHeight}`)   // 600'de iki sürümde de
            verify(findChild(p.contentItem, "hesapOnayKaydirmaCubugu").visible)
            const solma = findChild(p.contentItem, "kenarSolmasi")
            verify(solma && solma.etkin && solma.altSolar && !solma.ustSolar)
            const soru = findChild(p.contentItem, "hesapOnayCanliSorusu")
            const karar = findChild(p.contentItem, "hesapOnayKararBolumu")
            const acDugmesi = findChild(p.contentItem, "hesapOnayAcDugmesi")
            const soruUstu = soru.mapToItem(ortu, 0, 0).y
            const kararAlti = karar.mapToItem(ortu, 0, karar.height).y
            const dugmeUstu = acDugmesi.mapToItem(ortu, 0, 0).y
            const govdeAlti = govde.mapToItem(ortu, 0, govde.height).y
            verify(soruUstu >= govdeAlti, `soru ${soruUstu} gövdenin altı ${govdeAlti}`)   // kaydırılan alanın dışında
            verify(kararAlti <= dugmeUstu && dugmeUstu - kararAlti <= 24, `${kararAlti} / ${dugmeUstu}`)
            verify(acDugmesi.mapToItem(ortu, 0, acDugmesi.height).y <= ortu.height - 16)
            const notAnahtari = findChild(p.contentItem, "hesapOnayNotAnahtari")
            verify(!notAnahtari.acik)   // Ayarlar'da açık olsa da
            if (veri.notlar) {
                // Anahtar kaydırılan gövdenin sonunda: önce oraya kaydırılır (sonda alt solma kalkar, üstte başlar).
                govde.contentY = govde.contentHeight - govde.height
                tryVerify(() => govde.atYEnd)
                verify(!solma.altSolar && solma.ustSolar)
                mouseClick(notAnahtari)
                verify(notAnahtari.acik)
                verify(Ayarlar.hesapOnaySurumu < 2)   // anahtar tek başına yanıt değildir
            }
            if (veri.yol === "esc")
                keyClick(Qt.Key_Escape)
            else if (veri.yol === "ac")
                mouseClick(findChild(p.contentItem, "hesapOnayAcDugmesi"))
            else
                mouseClick(findChild(p.contentItem, "hesapOnaySimdiDegilDugmesi"))
            tryVerify(() => !p.visible)
            compare(Ayarlar.hesapOnaySurumu, 2)
            compare(Ayarlar.canliPaylasim, veri.yol === "ac")
            compare(Ayarlar.notPaylasimi, veri.notlar)
            compare(p.planMetniGerekli, veri.surum < 1)   // kapanırken paragraf kaybolmaz (sürüm yazılsa da)
            // Kendiliğinden kapanma (kapı değişti) yanıtlanmış sayılmaz.
            Ayarlar.hesapOnaySurumu = 1
            Ayarlar.canliPaylasim = false
            const q = createTemporaryObject(hesapOnayBileseni, sinama, { bekliyor: true })
            tryVerify(() => q.opened)
            q.etkin = false
            tryVerify(() => !q.visible)
            compare(Ayarlar.hesapOnaySurumu, 1)
            verify(!Ayarlar.canliPaylasim)
            compare(Ayarlar.notPaylasimi, veri.notlar)
        } finally {
            Ayarlar.hesapOnaySurumu = eskiSurum
            Ayarlar.canliPaylasimOnaySurumu = eskiCanli
            Ayarlar.notPaylasimi = eskiNot
            Ayarlar.temaKipi = eskiTema
        }
    }

    // Okuma süreleri ve hata özetleri izni (kayıt tasarımı §5). Üç yol da ayrı hesapla: seçim hesabındır.
    Component {
        id: kayitOnayBileseni
        KayitOnayPenceresi {}
    }

    // "Tamam" kaydedilemezse okur açtığını sanmasın.
    function test_kayit_onayi_kaydedilemedi() {
        const p = createTemporaryObject(kayitOnayBileseni, sinama)
        KayitPaylasimi.durumAyarla("KK-ilk", ["sure1"], true)
        KayitPaylasimi.surePaylas(true)
        try {
            if (!AyarDosyasi.yazilabilir(false))
                skip("bu kullanıcı salt okunur dosyaya da yazıyor")
            kayitDurumu("KK-dolu disk")
            tryVerify(() => p.opened)
            p.sure = true
            Bildirim.acik = false
            mouseClick(findChild(p.contentItem, "kayitOnayTamamDugmesi"))
            tryVerify(() => !p.visible)
            verify(!KayitPaylasimi.sureAcik && KayitPaylasimi.sureKaydedilemedi)
            verify(Bildirim.acik)
            compare(Bildirim.metin, KayitPaylasimi.metinler.kaydedilemedi)
        } finally {
            AyarDosyasi.yazilabilir(true)
            Bildirim.acik = false
            KayitPaylasimi.durumAyarla("", [], false)
        }
    }

    function kayitDurumu(hesap) { KayitPaylasimi.durumAyarla(hesap, ["sure1", "hata1"], true) }

    function test_kayit_onay_penceresi_data() {
        return [
            { tag: "Tamam · süre açıldı · açık tema", tema: 0, yol: "tamam", sure: true, hata: false },
            { tag: "Tamam · dokunmadan · koyu tema", tema: 1, yol: "tamam", sure: false, hata: false },
            { tag: "Esc · ikisi açıldı", tema: 0, yol: "esc", sure: true, hata: true },
            { tag: "Dışarı basmak", tema: 1, yol: "disari", sure: false, hata: true }
        ]
    }

    function test_kayit_onay_penceresi(veri) {
        const eskiTema = Ayarlar.temaKipi
        const hesap = "KK-" + veri.tag
        Ayarlar.temaKipi = veri.tema
        try {
            const p = createTemporaryObject(kayitOnayBileseni, sinama)
            verify(!p.visible)   // bağlı hesap yok
            kayitDurumu(hesap)
            tryVerify(() => p.opened)
            compare(p.background.objectName, "camPanel")
            const bul = ad => findChild(p.contentItem, ad)
            compare(bul("pencereBasligi").text, KayitPaylasimi.metinler.baslik)
            compare(bul("kayitOnayGirisi").text, KayitPaylasimi.metinler.giris)
            compare(bul("kayitOnaySureAdi").text, "Okuma sürelerimi paylaş")
            compare(bul("kayitOnaySureMetni").text, KayitPaylasimi.metinler.sureMetni)
            compare(bul("kayitOnayHataAdi").text, "Hata özetlerini gönder")
            compare(bul("kayitOnayHataMetni").text, KayitPaylasimi.metinler.hataMetni)
            compare(bul("kayitOnaySonra").text, KayitPaylasimi.metinler.sonra)
            const sure = bul("kayitOnaySureAnahtari"), hata = bul("kayitOnayHataAnahtari")
            compare(sure.Accessible.name, "Okuma sürelerimi paylaş")
            compare(sure.Accessible.description, KayitPaylasimi.metinler.sureMetni)
            verify(!sure.acik && !hata.acik)
            // Pencere ekrana sığar, "Tamam" görünür; sığmayan metin kayar ve anahtara sekmeyle gidilince görünür.
            const ortu = p.parent
            verify(p.y >= 16 && p.y + p.height <= ortu.height - 16, `${p.y} + ${p.height} / ${ortu.height}`)
            const govde = bul("kayitOnayGovdeKaydirici")
            const gorunur = o => {
                const y = o.mapToItem(govde, 0, 0).y
                return y >= -0.5 && y + o.height <= govde.height + 0.5
            }
            const dokun = o => {
                o.forceActiveFocus(Qt.TabFocusReason)
                verify(gorunur(o))
                mouseClick(o)
                verify(o.acik)
            }
            if (veri.sure)
                dokun(sure)
            if (veri.hata)
                dokun(hata)
            verify(!KayitPaylasimi.sureAcik && !KayitPaylasimi.hataAcik)   // anahtar tek başına yanıt değildir
            if (veri.yol === "tamam")
                mouseClick(bul("kayitOnayTamamDugmesi"))
            else if (veri.yol === "esc")
                keyClick(Qt.Key_Escape)
            else
                mouseClick(ortu, 4, 4)
            tryVerify(() => !p.visible)
            const yanit = veri.yol === "tamam"
            compare(KayitPaylasimi.sureAcik, yanit && veri.sure)
            compare(KayitPaylasimi.hataAcik, yanit && veri.hata)
            compare(KayitPaylasimi.soran, "")   // yanıtlandı ya da bu açılışta bir daha sorulmaz
            wait(50)
            verify(!p.visible)
        } finally {
            KayitPaylasimi.durumAyarla("", [], false)
            Ayarlar.temaKipi = eskiTema
        }
    }

    // Açıkken hesap değişti: kendiliğinden kapanır (yanıt değil), yeni hesaba anahtarları kapalı kendi penceresi açılır.
    function test_kayit_onay_penceresi_hesap_degisir() {
        const p = createTemporaryObject(kayitOnayBileseni, sinama)
        kayitDurumu("KK-A")
        tryVerify(() => p.opened)
        mouseClick(findChild(p.contentItem, "kayitOnaySureAnahtari"))
        verify(p.sure)
        kayitDurumu("KK-B")
        tryVerify(() => p.opened && p.hesap === "KK-B")
        verify(!p.sure)
        mouseClick(findChild(p.contentItem, "kayitOnayTamamDugmesi"))
        tryVerify(() => !p.visible)
        kayitDurumu("KK-A")
        verify(!KayitPaylasimi.sureAcik)
        tryVerify(() => p.opened && p.hesap === "KK-A")
        // Okuma ekranı açıldı: kapanır, kapatılmış sayılmaz; dönünce yeniden açılır.
        p.etkin = false
        tryVerify(() => !p.visible)
        compare(KayitPaylasimi.soran, "KK-A")
        p.etkin = true
        tryVerify(() => p.opened)
        KayitPaylasimi.durumAyarla("", [], false)
        tryVerify(() => !p.visible)
    }

    // Açılırken (geçiş sürerken) Ayarlar'dan yanıtlandı: açık kalmaz.
    function test_kayit_onay_penceresi_acilirken_yanitlanir() {
        const p = createTemporaryObject(kayitOnayBileseni, sinama)
        kayitDurumu("KK-D")
        verify(p.visible && !p.opened)
        KayitPaylasimi.hataPaylas(true)
        tryVerify(() => !p.visible)
        verify(KayitPaylasimi.hataAcik && !KayitPaylasimi.sureAcik)
        KayitPaylasimi.durumAyarla("", [], false)
    }

    // Öbür bildirim açıkken bekler, o kapanınca açılır.
    function test_kayit_onay_penceresi_sirasini_bekler() {
        const eskiSurum = Ayarlar.hesapOnaySurumu
        const once = createTemporaryObject(hesapOnayBileseni, sinama, { bekliyor: true })
        tryVerify(() => once.opened)
        const p = createTemporaryObject(kayitOnayBileseni, sinama)
        kayitDurumu("KK-C")
        wait(50)
        verify(!p.visible)
        once.etkin = false
        tryVerify(() => p.opened)
        KayitPaylasimi.durumAyarla("", [], false)
        tryVerify(() => !p.visible)
        Ayarlar.hesapOnaySurumu = eskiSurum
    }

    // Bekleyen bildirim yoksa (ya da Bağlan ekranındayken) açılmaz.
    function test_sozluk_onay_penceresi_gerekmezse_acilmaz() {
        const a = createTemporaryObject(sozlukOnayBileseni, sinama, { bekliyor: false })
        const b = createTemporaryObject(sozlukOnayBileseni, sinama, { bekliyor: true, etkin: false })
        wait(100)
        verify(!a.opened && !a.visible)
        verify(!b.opened && !b.visible)
        b.etkin = true
        tryVerify(() => b.opened)
        b.bekliyor = false
        tryVerify(() => !b.visible)
    }

    // ---- BaglantiKarti (masaüstü 6) ----

    Component {
        id: baglantiKartiBileseni
        Item {
            width: 420
            height: 420
            property alias kart: kartOgesi
            property alias sahte: sahteOgesi
            // VeriVekili yerine: baglantiIceAktar'ın dönüşü ve sunucu uyarısı ayarlanır, adresler kaydedilir.
            QtObject {
                id: sahteOgesi
                property string donus: ""
                property bool sunucuDegissin: false
                property var adresler: []
                signal baglantiSunucuDegisti()
                function baglantiIceAktar(adres) {
                    adresler = adresler.concat([String(adres)])
                    if (donus.length === 0 && sunucuDegissin)
                        baglantiSunucuDegisti()
                    return donus
                }
            }
            BaglantiKarti {
                id: kartOgesi
                width: parent.width
                eylemler: sahteOgesi
            }
        }
    }

    readonly property string baglantiAciklamasi:
        "Eşitleme, sözlük ve okuma planları için sorumlunun verdiği okur-baglanti.json dosyasını içe aktar."

    // Dar (sözlük paneli: kart etiketi büyük harf, 38 px düğme, yuzey2 kart) ve geniş (Bağlan: 26 px başlık, tam
    // genişlikte 48 px düğme, çerçevesiz) biçimlerin metinleri.
    function test_baglanti_karti_metinleri_data() {
        return [ { tag: "dar", genis: false }, { tag: "geniş", genis: true } ]
    }
    function test_baglanti_karti_metinleri(veri) {
        failOnWarning(/.*/)
        const k = createTemporaryObject(baglantiKartiBileseni, sinama)
        verify(k)
        k.kart.genis = veri.genis
        k.kart.ustSatir = "ADIM 2 / 4"
        waitForRendering(k)
        compare(k.kart.baslik, "Bağlantı dosyası gerekli")
        const baslik = findChild(k.kart, "baglantiKartiBasligi")
        const etiket = findChild(k.kart, "baglantiKartiEtiketi")
        compare(baslik.visible, veri.genis)
        compare(etiket.visible, !veri.genis)
        compare(baslik.text, "Bağlantı dosyası gerekli")
        compare(etiket.text, "BAĞLANTI DOSYASI GEREKLİ")
        compare(baslik.font.pixelSize, 26)
        const aciklama = findChild(k.kart, "baglantiKartiAciklamasi")
        compare(aciklama.Accessible.name, baglantiAciklamasi)
        compare(aciklama.text.replace("\u2060", ""), baglantiAciklamasi)   // dosya adı tireden bölünmez
        compare(aciklama.font.pixelSize, 15)
        const dugme = findChild(k.kart, "baglantiKartiDugmesi")
        compare(dugme.text, "İçe aktar…")
        compare(dugme.height, veri.genis ? 48 : 38)
        if (veri.genis)
            compare(dugme.width, k.kart.width)
        else
            verify(dugme.width < k.kart.width / 2)
        verify(!findChild(k.kart, "baglantiKartiHatasi").visible)
        // Kart içeriğini taşır (dar: iç boşluk 14 + kalin).
        verify(dugme.mapToItem(k.kart, 0, 0).y + dugme.height <= k.kart.implicitHeight - (veri.genis ? 0 : 14))
    }

    // Düğme `Bağlantı dosyası (*.json)` süzgeçli dosya açma penceresini açar.
    function test_baglanti_karti_dugmesi_pencereyi_acar() {
        const k = createTemporaryObject(baglantiKartiBileseni, sinama)
        const p = k.kart.dosyaPenceresi
        verify(!p.visible)
        mouseClick(findChild(k.kart, "baglantiKartiDugmesi"))
        tryVerify(() => p.visible)
        compare(p.fileMode, 0)   // FileDialog.OpenFile
        compare(p.nameFilters, ["Bağlantı dosyası (*.json)"])
        compare(p.title, "Bağlantı dosyasını içe aktar")
        p.close()
        tryVerify(() => !p.visible)
        sinama.Window.window.requestActivate()   // offscreen: pencere kapanınca ana pencere etkinleşmez
        compare(k.sahte.adresler, [])
    }

    // Seçilen dosya içe aktarılır: hata Tema.hata ile kartta görünür; başarı onu siler, iceAktarildi ve bildirim;
    // sunucu değiştiyse bildirim uyarıyı söyler.
    function test_baglanti_karti_hata_ve_basari() {
        Bildirim.parent = sinama
        const k = createTemporaryObject(baglantiKartiBileseni, sinama)
        let aktarildi = 0
        k.kart.iceAktarildi.connect(() => ++aktarildi)
        const hata = findChild(k.kart, "baglantiKartiHatasi")
        waitForRendering(k)
        const yukseklik = k.kart.implicitHeight

        k.sahte.donus = "Bağlantı dosyasındaki yönetici anahtarı geçersiz."
        k.kart.dosyaPenceresi.iceAktar("file:///tmp/okur-baglanti.json")
        compare(k.sahte.adresler, ["file:///tmp/okur-baglanti.json"])
        verify(hata.visible)
        compare(hata.text, "Bağlantı dosyasındaki yönetici anahtarı geçersiz.")
        verify(Qt.colorEqual(hata.color, Tema.hata))
        compare(hata.Accessible.role, Accessible.AlertMessage)
        tryVerify(() => k.kart.implicitHeight > yukseklik)   // sütun yerleşimi (polish) sonra
        compare(aktarildi, 0)

        k.sahte.donus = ""
        k.kart.dosyaPenceresi.iceAktar("file:///tmp/okur-baglanti.json")
        verify(!hata.visible)
        tryCompare(k.kart, "implicitHeight", yukseklik)
        compare(aktarildi, 1)
        compare(Bildirim.metin, "Bağlantı dosyası içe aktarıldı")
        verify(!k.kart.dosyaPenceresi.sunucuDegisti)

        k.sahte.sunucuDegissin = true
        k.kart.dosyaPenceresi.iceAktar("file:///tmp/yeni.json")
        compare(aktarildi, 2)
        verify(k.kart.dosyaPenceresi.sunucuDegisti)
        compare(Bildirim.metin, "Sunucu değişti; hesabını yeniden bağlaman gerekecek")
        Bildirim.acik = false
    }
}
