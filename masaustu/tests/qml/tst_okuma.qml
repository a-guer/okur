import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Okuma ve İçindekiler ekranları (gerçek külliyat, sınama yığını, gerçek veri iş parçacığı: qml_veri_main.cpp): Yer imi
// düğmesi ve İçindekiler'in Yer imleri sekmesi, klavyeyle çevirme, Aa paneli, çift sayfa düzeni, içindekilerden gitme ve
// süzgeç; uygulama penceresinde uyarısız açılış.
TestCase {
    id: sinama
    name: "Okuma"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"

    StackView {
        id: yigin
        anchors.fill: parent
    }

    function init() {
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
        verify(Sinama.sifirla())   // önceki sınamanın yer imleri kalmaz
    }

    function cleanup() {
        yigin.clear()
        Ayarlar.kagitDokusu = false
        sinama.width = 1440
        sinama.height = 900
        yigin.anchors.fill = sinama
    }

    function okumaAc(kitap) {
        if (!kitap || kitap.startsWith("herkul:"))
            Varlik.kulliyatGerek(sinama)
        Gezgin.kok("Okuma", { kitap: kitap || sozler })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir, 10000)
        tryVerify(() => !yigin.busy)
        return ekran
    }

    // Yer imi düğmesi (tek ve çift üst çubuk): basınca "Yer imi eklendi", simge Tema.vurgu; yeniden basınca "Yer imi
    // kaldırıldı". Ctrl+D aynısı. Çift sayfada kurdele yalnız yer imi varken. Yanında "Notlar".
    function test_yer_imi_dugmesi() {
        const ekran = okumaAc()
        verify(!findChild(ekran, "solukYerimi"))
        const d = findChild(ekran, "yerImiDugmesi")
        verify(d && d.visible)
        compare(d.simge, "yerimi")
        compare(d.Accessible.name, "Yer imi")
        compare(d.focusPolicy, Qt.TabFocus)
        verify(Qt.colorEqual(d.simgeRengi, Tema.murekkep))
        mouseClick(d)
        compare(Bildirim.metin, "Yer imi eklendi")
        verify(Bildirim.acik)
        verify(ekran.okuyucu.yerImi.length > 0)
        verify(Qt.colorEqual(d.simgeRengi, Tema.vurgu))
        mouseClick(d)
        compare(Bildirim.metin, "Yer imi kaldırıldı")
        compare(ekran.okuyucu.yerImi, "")
        verify(Qt.colorEqual(d.simgeRengi, Tema.murekkep))
        verify(ekran.activeFocus)
        keyClick(Qt.Key_D, Qt.ControlModifier)
        compare(Bildirim.metin, "Yer imi eklendi")
        verify(ekran.okuyucu.yerImi.length > 0)
        compare(findChild(ekran, "sayfaNotuDugmesi").text, "Sayfa notu")
        // Notlar: bu kitabın Notlar ekranı, Defter panelinden (okuyucudan açılır; Okumaya git ona döner).
        verify(findChild(ekran, "notlarDugmesi") === null)
        mouseClick(findChild(ekran, "defterDugmesi"))
        tryVerify(() => findChild(ekran, "defterPaneli").opacity === 1)
        mouseClick(findChild(ekran, "defterButunNotlar"))
        tryCompare(yigin, "depth", 2)
        tryVerify(() => !yigin.busy)
        compare(yigin.currentItem.objectName, "notlarEkrani")
        compare(yigin.currentItem.model.kitap, "herkul:risale:sozler")
        verify(yigin.currentItem.okuyucuEkrani === ekran)
        keyClick(Qt.Key_Escape)
        tryCompare(yigin, "depth", 1)
        tryVerify(() => !yigin.busy && ekran.activeFocus)
        mouseClick(findChild(ekran, "defterDugmesi"))
        // Çift sayfa: kurdele ve düğme yer imini gösterir.
        Ayarlar.ciftSayfa = true
        tryVerify(() => ekran.okuyucu.ciftSayfa && findChild(ekran, "ciftSayfa1").dolu, 10000)
        const cd = findChild(ekran, "ciftYerImiDugmesi")
        verify(cd && cd.visible)
        compare(findChild(ekran, "ciftSayfaNotuDugmesi").text, "Sayfa notu")
        verify(findChild(ekran, "kurdele").visible === (ekran.okuyucu.yerImi.length > 0))
        verify(Qt.colorEqual(cd.simgeRengi, ekran.okuyucu.yerImi.length > 0 ? Tema.vurgu : Tema.murekkep))
        mouseClick(cd)
        verify(findChild(ekran, "kurdele").visible === (ekran.okuyucu.yerImi.length > 0))
        verify(Qt.colorEqual(cd.simgeRengi, ekran.okuyucu.yerImi.length > 0 ? Tema.vurgu : Tema.murekkep))
        Ayarlar.ciftSayfa = false
        tryVerify(() => !ekran.okuyucu.ciftSayfa)
        // Dipnot cam penceresi: metni gösterir, Esc ile kapanır, ekran açık kalır.
        const dp = findChild(ekran, "dipnotPenceresi")
        dp.goster("<p>Bir dipnot metni: <span class=\"a\">بِسْمِ اللّٰهِ</span></p>", Qt.rect(700, 380, 20, 36), ekran.kagitAlani, "3")
        tryVerify(() => dp.opened)
        compare(findChild(dp.contentItem, "dipnotBasligi").text, "DİPNOT 3")   // numara başlıkta (sitede "Dipnot 1")
        const dm = findChild(dp.contentItem, "dipnotMetni")
        compare(dm.textFormat, Text.RichText)
        verify(dm.text.indexOf("Shaikh Hamdullah Mushaf") >= 0)   // Arapça Mushaf'la (ayrıntı tst_not_metni)
        verify(dm.text.indexOf(String(ekran.palet.vurgulu)) >= 0)   // eğik ve Arapça okuma temasının kırmızısında
        // Okuma temasının renkleri (çerçevenin değil).
        verify(Qt.colorEqual(dm.color, ekran.palet.govde))
        const zemin = findChild(dp.background, "dipnotZemini")
        verify(Qt.colorEqual(zemin.color, ekran.palet.yuzey))
        verify(Qt.colorEqual(zemin.border.color, ekran.palet.cizgi))
        Ayarlar.okumaTemasi = 2
        // Karanlıkta koyu kâğıt gölgeyi yutar: pencere kâğıttan bir kat açık (yükseltilmiş yüzey) ve kenarı seçilir.
        verify(Qt.colorEqual(zemin.color, "#202737"))
        verify(!Qt.colorEqual(zemin.color, ekran.palet.yuzey))
        verify(Qt.colorEqual(Qt.rgba(zemin.border.color.r, zemin.border.color.g, zemin.border.color.b, 1), ekran.palet.soluk))
        fuzzyCompare(zemin.border.color.a, 0.3, 0.01)
        verify(Qt.colorEqual(dm.color, Tema.okuyucuRisale.govde))
        verify(dm.text.indexOf(String(Tema.okuyucuRisale.vurgulu)) >= 0)
        Ayarlar.okumaTemasi = -1
        verify(dp.y > 400 && dp.x >= 16 && dp.x + dp.width <= ekran.width - 16)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !dp.visible)
        compare(yigin.depth, 1)
    }

    // Hapa basınca dipnot penceresi açılır; metni dipnot listesindekiyle aynıdır (Pırlanta: numarasıyla; bu
    // kitapta liste bölümün son sayfasındadır). Hapın
    // üstünde el imleci ve vurgulu hap; çıkınca söner.
    function test_hap_dipnotu_acar() {
        const ekran = okumaAc("herkul:pirlanta:kirik-testi1-kirik-testi-182")
        const sayfa = findChild(ekran, "tekSayfa")
        tryVerify(() => sayfa.dolu)
        let p = null
        for (let i = 0; i < 12 && !p; ++i) {
            for (let y = 4; y < findChild(ekran, "tekGorunum").height && !p; y += 5)
                for (let x = 2; x < sayfa.width && !p; x += 4)
                    if (sayfa.noktadaki(Qt.point(x, y + ekran.okuyucu.kaydirma)).tur === "dipnot")
                        p = Qt.point(x + 4, y + ekran.okuyucu.kaydirma + 2)
            if (!p) {
                ekran.okuyucu.sonraki()
                tryVerify(() => ekran.okuyucu.hazir)
                wait(50)
            }
        }
        verify(p, "hap yok")
        const n = sayfa.noktadaki(p)
        compare(n.tur, "dipnot")
        verify(n.hap >= 0)
        mouseMove(sayfa, p.x, p.y)
        compare(sayfa.vurguluHap, n.hap)
        compare(findChild(sayfa, "sayfaFaresi").cursorShape, Qt.PointingHandCursor)
        mouseClick(sayfa, p.x, p.y)
        const dp = findChild(ekran, "dipnotPenceresi")
        tryVerify(() => dp.opened)
        compare(dp.metin, n.html)
        verify(n.metin.length > 3)
        compare(findChild(dp.contentItem, "dipnotBasligi").text, "DİPNOT " + n.numara)
        // Pencere hapın satırının hemen altında ya da üstünde, satırı örtmez; kâğıdın içinde kalır.
        const satir = sayfa.mapToItem(ekran, n.hapYeri.x, n.hapYeri.y, n.hapYeri.width, n.hapYeri.height)
        verify(satir.height >= Ayarlar.punto && n.hapYeri.width > 8)
        verify(dp.y >= satir.y + satir.height || dp.y + dp.height <= satir.y, dp.y + " " + satir)
        verify(dp.y <= satir.y + satir.height + 12 || dp.y + dp.height >= satir.y - 12, dp.y + " " + satir)
        const alan = ekran.kagitAlani
        verify(dp.x >= alan.x + 16 && dp.x + dp.width <= alan.x + alan.width - 16, dp.x + " " + alan)
        // Gövde satırı 1.5 punto (yazının kendi yüksekliğiyle çarpılmaz).
        const dm = findChild(dp.contentItem, "dipnotMetni")
        fuzzyCompare(dm.contentHeight / dm.lineCount, 1.5 * dm.punto, 1.5)
        // Dizilen satırlarda aynısı bulunur.
        const bosluksuz = (t) => t.replace(/\s+/g, "")
        verify(bosluksuz(Sinama.dizilenMetin(ekran.okuyucu)).indexOf(bosluksuz(n.metin)) > 0, n.metin)
        dp.close()
        mouseMove(sayfa, 1, p.y + 60)
        tryCompare(sayfa, "vurguluHap", -1)
        // Kâğıdın kenarındaki hapta da içeride kalır (Arapça satırda hap soldadır).
        for (const x of [alan.x, alan.x + alan.width]) {
            dp.goster("Kısa not", Qt.rect(x, 300, 10, 50), alan)
            compare(dp.y, 356)
            verify(dp.x >= alan.x + 16 && dp.x + dp.width <= alan.x + alan.width - 16, dp.x + " " + alan)
            dp.close()
        }
        // Notu bulunamayan işaret boş pencere açmaz.
        tryVerify(() => !dp.visible)
        dp.goster("", Qt.rect(400, 300, 10, 50), alan)
        verify(!dp.visible)
    }

    // Pencereye sığmayan not (külliyatta en uzunu 6575 karakter): dipnot penceresi ekranın içinde kalır, hapın satırını
    // örtmez ve içi kayar (tekerlek, klavye, sürükleme); kesilen kenar solar. Sayfa arkada kıpırdamaz.
    function test_uzun_dipnot_kayar() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        const dp = findChild(ekran, "dipnotPenceresi")
        const alan = ekran.kagitAlani
        let uzun = ""
        for (let i = 0; i < 12; ++i)
            uzun += "<p class=\"d\">" + "İlâhî! İki dünyanın hayatını temin eden esasları istiyorum. ".repeat(9) + "</p>"
        const eskiPunto = Ayarlar.punto
        for (const punto of [eskiPunto, 27]) {
            Ayarlar.punto = punto
            for (const y of [60, 300, ekran.height - 120]) {
                dp.goster(uzun, Qt.rect(400, y, 14, 36), alan, "1")
                tryVerify(() => dp.opened)
                verify(dp.y >= 16 && dp.y + dp.height <= ekran.height - 16, punto + " " + y + ": " + dp.y + " " + dp.height)
                verify(dp.y >= y + 36 || dp.y + dp.height <= y, "satırı örtüyor: " + y + " " + dp.y + " " + dp.height)
                verify(dp.height >= 200, dp.height)
                const k = findChild(dp.contentItem, "dipnotKaydirma")
                verify(k.contentHeight > k.height + 100)
                compare(k.contentY, 0)
                verify(findChild(dp.contentItem, "dipnotGostergesi").visible)
                const solma = findChild(dp.contentItem, "kenarSolmasi")
                verify(solma.etkin && !solma.ustSolar && solma.altSolar)
                keyClick(Qt.Key_Down)
                tryVerify(() => k.contentY > 20)
                verify(solma.ustSolar && solma.altSolar)
                const ok = k.contentY
                keyClick(Qt.Key_PageDown)
                tryVerify(() => k.contentY > ok + k.height * 0.7)
                keyClick(Qt.Key_End)
                tryVerify(() => k.atYEnd)
                verify(!solma.altSolar)
                const dm = findChild(dp.contentItem, "dipnotMetni")
                fuzzyCompare(dm.mapToItem(k, 0, dm.height).y, k.height, 1)   // son satır görünür
                keyClick(Qt.Key_Home)
                tryCompare(k, "contentY", 0)
                mouseWheel(k, k.width / 2, k.height / 2, 0, -240)
                tryVerify(() => k.contentY > 0)
                tryVerify(() => !k.moving)
                const once = k.contentY
                touchEvent(k).press(1, k, 40, 150).commit()
                for (let i = 1; i <= 6; ++i)
                    touchEvent(k).move(1, k, 40, 150 - 20 * i).commit()
                touchEvent(k).release(1, k, 40, 30).commit()
                tryVerify(() => k.contentY > once)
                // Sonda çevrilen tekerlek alttaki sayfaya geçmez; oklar sayfa çevirmez.
                keyClick(Qt.Key_End)
                tryVerify(() => k.atYEnd && !k.moving)
                const kaydirma = d.kaydirma, sira = d.sira
                mouseWheel(k, k.width / 2, k.height / 2, 0, -240)
                keyClick(Qt.Key_Right)
                wait(50)
                compare(d.kaydirma, kaydirma)
                compare(d.sira, sira)
                keyClick(Qt.Key_Escape)
                tryVerify(() => !dp.visible)
            }
            // Kısa not metni kadardır, kaymaz ve baştan başlar.
            dp.goster("<p>Kısa not.</p>", Qt.rect(400, 300, 14, 36), alan, "2")
            tryVerify(() => dp.opened)
            const k = findChild(dp.contentItem, "dipnotKaydirma")
            compare(k.contentY, 0)
            verify(!findChild(dp.contentItem, "dipnotGostergesi").visible)   // kaymayan notta çubuk yok
            verify(!k.interactive && Math.abs(k.contentHeight - k.height) < 1)
            compare(dp.y, 342)
            verify(dp.height < 130, dp.height)
            dp.close()
            tryVerify(() => !dp.visible)
        }
        Ayarlar.punto = eskiPunto
    }

    function test_klavye_sag_ok_cevirir() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        compare(d.sira, 0)
        verify(ekran.activeFocus)
        keyClick(Qt.Key_Right)
        compare(d.sira, 1)
        keyClick(Qt.Key_PageDown)
        keyClick(Qt.Key_Right)
        compare(d.sira, 3)
        keyClick(Qt.Key_Left)
        keyClick(Qt.Key_PageUp)
        compare(d.sira, 1)
        keyClick(Qt.Key_End)
        tryCompare(d, "bolum", d.bolumSayisi - 1, 10000)
        keyClick(Qt.Key_Home)
        tryCompare(d, "sira", 0, 10000)
        // Sayfa etiketi ve üst başlık ekranda.
        compare(findChild(ekran, "sayfaEtiketi").text, d.sayfaEtiketi)
        verify(d.sayfaEtiketi.startsWith("s. 27 / "))
        compare(findChild(ekran, "ustBaslik").text, "Birinci Söz")
        compare(findChild(ekran, "tekEtiket").text, "BİRİNCİ SÖZ")
        // Sayfa öğesi geçerli sayfayı tutar; kâğıt 660 + 2 × 84.
        const sayfa = findChild(ekran, "tekSayfa")
        verify(sayfa.dolu)
        compare(findChild(ekran, "kagit").width, 828)
        compare(sayfa.width, 660)
        // Esc kütüphaneye (yığında önceki ekran) döner: burada yığın tek ekran, geri bir şey yapmaz.
        keyClick(Qt.Key_Escape)
        compare(yigin.depth, 1)
    }

    function aaAc(ekran) {
        mouseClick(findChild(ekran, "aaDugmesi"))
        const panel = findChild(ekran, "aaPaneli")
        tryVerify(() => panel.opened)
        waitForRendering(panel.contentItem)
        return panel
    }

    // Aa paneli: her düğme ayarını yazar ve seçili görünür, okunan yer her seçimden sonra görünür kalır.
    function test_aa_paneli() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        const sayfa = findChild(ekran, "tekSayfa")
        const kagit = findChild(ekran, "kagit")
        d.konumaGit(3, 0)
        tryVerify(() => d.bolum === 3 && Sinama.okuyucuBosta(d), 60000)
        for (let i = 0; i < 30 && d.icerikYuksekligi < d.gorunumYuksekligi + 300; ++i)
            d.sonraki()
        d.satirKaydir(4)
        tryVerify(() => Sinama.okuyucuBosta(d) && d.kaydirma > 0, 60000)
        const no = d.basiliNo
        const satir = Sinama.ustSatirHami(d)

        const panel = aaAc(ekran)
        const icerik = panel.contentItem
        compare(panel.width, 360)
        const bul = (ad) => { const o = findChild(icerik, ad); verify(o, ad); return o }
        const yerinde = (ad) => {
            tryVerify(() => Sinama.okuyucuBosta(d) && sayfa.uyumlu && sayfa.width === Ayarlar.metinOlcusu, 60000, ad)
            compare(d.basiliNo, no, ad)
            verify(Sinama.ustSatirHami(d) <= satir && Sinama.ustSatirHami(d) > satir - 150,
                   ad + ": " + Sinama.ustSatirHami(d) + " / " + satir)
        }
        // Gruptaki yalnız bir düğme seçili (ad boşsa hiçbiri).
        const gruplar = [["temaAydinlik", "temaSepya", "temaAdacayi", "temaKul", "temaParsomen", "temaKaranlik", "temaKestane",
                          "temaGece"], ["satirSik", "satirNormal", "satirFerah"],
                         ["genislikOtomatik", "genislikDar", "genislikNormal", "genislikGenis", "genislikTam"], ["yaziLora", "yaziLiterata", "yaziSouven"],
                         ["duzenTek", "duzenCift"]]
        const tekSecili = (ad, grup) => {
            for (const g of grup || gruplar.find(x => x.indexOf(ad) >= 0)) {
                compare(bul(g).secili, g === ad, g)
                compare(bul(g).Accessible.checked, g === ad, g)
            }
        }

        // Seçili tema etkin olandır: ayar −1 iken de (uygulama açık) Aydınlık.
        compare(Ayarlar.okumaTemasi, -1)
        tekSecili("temaAydinlik")
        Ayarlar.temaKipi = 2
        for (const [ad, okuma, renk] of [["temaSepya", 1, "#FBF5E9"], ["temaKaranlik", 2, "#171C28"], ["temaKestane", 6, "#211A14"],
                                         ["temaAdacayi", 4, "#EBF1E5"], ["temaAydinlik", 0, "#FFFFFF"]]) {
            mouseClick(bul(ad))
            compare(Ayarlar.okumaTemasi, okuma)
            compare(Ayarlar.temaKipi, 2)   // karar O12: uygulamanın teması ayrıdır, kütüphane değişmez
            compare(Tema.koyu, okuma === 2 || okuma === 6)   // çerçeve kâğıtla birlikte: koyu çubuk altında açık kâğıt olmaz
            // Bölüm adları (11 px) camın altında kâğıt da olsa sayfa zemini de okunur.
            const cam = Tema.yuzey
            for (const z of [ekran.palet.yuzey, ekran.palet.sayfa]) {
                const zemin = Qt.rgba(cam.r * cam.a + z.r * (1 - cam.a), cam.g * cam.a + z.g * (1 - cam.a),
                                      cam.b * cam.a + z.b * (1 - cam.a), 1)
                const k = kontrast(bul("aaBolumAdi").color, zemin)
                verify(k >= 4.5, ad + " bölüm adı " + k.toFixed(2))
            }
            tekSecili(ad)
            verify(Qt.colorEqual(kagit.color, renk), ad + " " + kagit.color)
            const ornek = bul(ad + "Ornegi")
            verify(Qt.colorEqual(ornek.color, renk), ad)
            compare(ornek.border.width, 2)
            verify(Qt.colorEqual(ornek.border.color, Tema.vurgu))
            yerinde(ad)
        }

        Ayarlar.temaKipi = 0

        // Boy: bir sonraki tek sayı; sınırda düğme kapanır, çubuk dolar.
        compare(Ayarlar.punto, 20)
        const dolu = () => bul("puntoBasamaklari").dolu
        compare(dolu(), 3)
        mouseClick(bul("puntoArti"))
        compare(Ayarlar.punto, 21)
        compare(dolu(), 4)
        Ayarlar.punto = 20
        mouseClick(bul("puntoEksi"))
        compare(Ayarlar.punto, 19)
        for (const p of [21, 23, 25, 27]) {
            mouseClick(bul("puntoArti"))
            compare(Ayarlar.punto, p)
        }
        compare(dolu(), 7)
        verify(!bul("puntoArti").enabled)
        compare(bul("puntoEksi").Accessible.description, "Şu an 27 piksel")
        verify(bul("puntoEksi").enabled)
        yerinde("27 px")
        Ayarlar.punto = 16
        mouseClick(bul("puntoEksi"))
        compare(Ayarlar.punto, 15)
        compare(dolu(), 1)
        verify(!bul("puntoEksi").enabled)
        Ayarlar.punto = 19

        // Satır aralığı: 1.8 hiçbiri değildir.
        tekSecili("", gruplar[1])
        for (const [ad, deger] of [["satirSik", 1.6], ["satirFerah", 2.15], ["satirNormal", 1.85]]) {
            mouseClick(bul(ad))
            compare(Ayarlar.satir, deger)
            tekSecili(ad)
            yerinde(ad)
        }

        tekSecili("genislikNormal")
        for (const [ad, deger, kg] of [["genislikGenis", 2, 948], ["genislikDar", 0, 728], ["genislikNormal", 1, 828]]) {
            mouseClick(bul(ad))
            compare(Ayarlar.sayfaGenisligi, deger)
            tryCompare(kagit, "width", kg)
            tekSecili(ad)
            yerinde(ad)
        }

        // Yazı tipi: satırlar alt alta, adları kendi yazısıyla.
        tekSecili("yaziLiterata")
        for (const [ad, deger, aile] of [["yaziSouven", 1, "Souvenir"], ["yaziLora", 2, "Lora"], ["yaziLiterata", 0, "Literata"]]) {
            compare(bul(ad + "Adi").font.family, aile)
            mouseClick(bul(ad))
            compare(Ayarlar.kitapYazisi, deger)
            compare(Tema.govdeAilesi, aile)
            tekSecili(ad)
            yerinde(ad)
        }
        verify(bul("yaziLora").mapToItem(icerik, 0, 0).y < bul("yaziLiterata").mapToItem(icerik, 0, 0).y)
        verify(bul("yaziLiterata").mapToItem(icerik, 0, 0).y < bul("yaziSouven").mapToItem(icerik, 0, 0).y)

        tekSecili("duzenTek")
        mouseClick(bul("duzenCift"))
        compare(Ayarlar.ciftSayfa, true)
        tekSecili("duzenCift")
        tryVerify(() => d.ciftSayfa && Sinama.okuyucuBosta(d), 60000)
        verify(!bul("ciftSayfaNotu").visible)   // pencere yeterince geniş
        mouseClick(bul("duzenTek"))
        compare(Ayarlar.ciftSayfa, false)
        yerinde("tek sayfa")

        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
        compare(yigin.depth, 1)   // Esc paneli kapattı, ekrandan çıkmadı
    }

    // Klavye: Sekme ve oklar bütün seçenekleri dolaşır, Boşluk ve Enter seçer; odak panelden çıkmaz, sayfa çevrilmez.
    function test_aa_paneli_klavye() {
        const ekran = okumaAc()
        const panel = aaAc(ekran)
        const sira = ekran.okuyucu.sira
        const temalar = ["temaAydinlik", "temaSepya", "temaAdacayi", "temaKul", "temaParsomen", "temaKaranlik", "temaKestane",
                         "temaGece"]
        const gerisi = ["dokuAnahtari", "puntoEksi", "puntoArti", "satirSik", "satirNormal", "satirFerah", "genislikOtomatik",
                        "genislikDar", "genislikNormal", "genislikGenis", "genislikTam", "genislikKaydirici", "yaziLora",
                        "yaziLiterata", "yaziSouven", "duzenTek", "duzenCift"]
        keyClick(Qt.Key_Backtab, Qt.ShiftModifier)   // ilk tuş geriye: sondan girer, arkadaki ekrana gitmez
        verify(findChild(panel.contentItem, "duzenCift").activeFocus)
        for (const tus of [Qt.Key_Tab, Qt.Key_Right, Qt.Key_Down]) {
            // ↓ arka plan ızgarasında satır atlar (tst_aa_paneli): orada Sekme ile geçilir.
            for (const ad of temalar.concat(gerisi)) {
                // İlk odak Sekme ile gelir; sonda baştan sürer. Kaydırıcıda ← → ölçüyü oynatır.
                const odak = panel.contentItem.Window.activeFocusItem.objectName
                keyClick(odak.length === 0 || odak === "genislikKaydirici" || (tus === Qt.Key_Down && temalar.includes(ad)) ? Qt.Key_Tab : tus)
                const o = findChild(panel.contentItem, ad)
                verify(o.activeFocus && o.visualFocus, "tuş " + tus + ", beklenen " + ad + ", odakta "
                       + panel.contentItem.Window.activeFocusItem)
                verify(o.Accessible.name.length > 0, ad)
                if (!["puntoEksi", "puntoArti", "dokuAnahtari", "genislikKaydirici"].includes(ad))   // düğmenin rolü denetimin kendisinden gelir (ekli özellikte görünmez)
                    compare(o.Accessible.role, Accessible.RadioButton, ad)
            }
        }
        keyClick(Qt.Key_Left)
        verify(findChild(panel.contentItem, "duzenTek").activeFocus)
        keyClick(Qt.Key_Tab)
        // Baştan geriye: sona geçer, panelden çıkmaz.
        for (const geri of [Qt.Key_Left, Qt.Key_Backtab]) {
            keyClick(Qt.Key_Tab)
            verify(findChild(panel.contentItem, "temaAydinlik").activeFocus)
            keyClick(geri, geri === Qt.Key_Backtab ? Qt.ShiftModifier : Qt.NoModifier)
            verify(findChild(panel.contentItem, "duzenCift").activeFocus)
        }
        keyClick(Qt.Key_Tab)
        keyClick(Qt.Key_Tab)
        keyClick(Qt.Key_Space)
        compare(Ayarlar.okumaTemasi, 1)
        keyClick(Qt.Key_Tab)
        keyClick(Qt.Key_Return)
        compare(Ayarlar.okumaTemasi, 4)   // üçüncü kutu Adaçayı
        // Sınıra gelip kapanan düğmenin odağı öbürüne geçer.
        Ayarlar.punto = 25
        findChild(panel.contentItem, "puntoArti").forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Space)
        compare(Ayarlar.punto, 27)
        verify(findChild(panel.contentItem, "puntoEksi").activeFocus)
        compare(ekran.okuyucu.sira, sira)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
        verify(ekran.activeFocus)
    }

    // Ekran okuyucu bir radyo düğmesine ilk eylem olarak "Toggle" sunar: bütün seçenekler onunla da seçilir.
    function test_aa_paneli_erisim_eylemi() {
        const ekran = okumaAc()
        const govde = aaAc(ekran).contentItem
        for (const [ad, ayar, deger] of [["temaSepya", "okumaTemasi", 1], ["temaKaranlik", "okumaTemasi", 2],
                                         ["temaAydinlik", "okumaTemasi", 0], ["satirSik", "satir", 1.6],
                                         ["satirFerah", "satir", 2.15], ["satirNormal", "satir", 1.85],
                                         ["genislikDar", "sayfaGenisligi", 0], ["genislikGenis", "sayfaGenisligi", 2],
                                         ["genislikNormal", "sayfaGenisligi", 1], ["temaGece", "okumaTemasi", 7],
                                         ["genislikTam", "metinGenisligi", -1], ["genislikOtomatik", "metinGenisligi", 0], ["yaziSouven", "kitapYazisi", 1],
                                         ["yaziLora", "kitapYazisi", 2], ["yaziLiterata", "kitapYazisi", 0],
                                         ["duzenCift", "ciftSayfa", true], ["duzenTek", "ciftSayfa", false]]) {
            const o = findChild(govde, ad)
            verify(Sinama.erisimEylemi(o, "Toggle"), ad)
            compare(Ayarlar[ayar], deger, ad)
            verify(o.secili, ad)
        }
    }

    // Aa düğmesi aç/kapadır: açıkken basılınca kapanır (basış paneli kapatıp bırakış yeniden açmaz); iki düğmede de. Panel
    // açıkken düğme basılı görünür.
    function test_aa_dugmesi_ac_kapa_data() { return [{ tag: "tek", cift: false }, { tag: "çift", cift: true }] }
    function test_aa_dugmesi_ac_kapa(veri) {
        Ayarlar.ciftSayfa = veri.cift
        const ekran = okumaAc()
        tryCompare(ekran, "cift", veri.cift)
        waitForRendering(ekran)
        const dugme = findChild(ekran, veri.cift ? "ciftAaDugmesi" : "aaDugmesi")
        const panel = findChild(ekran, "aaPaneli")
        verify(dugme && dugme.visible)
        for (const basili of [0, 200]) {   // hızlı ve yavaş basış (kapanış canlandırması 100 ms)
            mouseClick(dugme)
            tryVerify(() => panel.opened)
            verify(dugme.down)
            mousePress(dugme)
            wait(basili)
            mouseRelease(dugme)
            tryVerify(() => !panel.visible)
            wait(150)
            verify(!panel.visible, "ikinci basış yeniden açtı")
            verify(!dugme.down)
        }
        mouseClick(dugme)
        tryVerify(() => panel.opened)
        // Dışarı basınca kapanır, sonraki basış açar.
        mouseClick(ekran, 8, ekran.height - 8)
        tryVerify(() => !panel.visible)
        mouseClick(dugme)
        tryVerify(() => panel.opened)
        // Ekran okuyucunun basışı da (fare basışı olmadan) kapatır ve açar.
        verify(Sinama.erisimEylemi(dugme, "Press"))
        tryVerify(() => !panel.visible)
        verify(Sinama.erisimEylemi(dugme, "Press"))
        tryVerify(() => panel.opened)
    }

    // Çift sayfa düğmesinden açılış: panel çubuğun altında, düğmeyle hizalı, pencerenin içinde; tek sayfaya geçince açık ve
    // yerinde kalır; Esc'ten sonra odak ekrandadır.
    function test_aa_paneli_cift_sayfadan() {
        Ayarlar.ciftSayfa = true
        const ekran = okumaAc()
        tryCompare(ekran, "cift", true)
        waitForRendering(ekran)
        const dugme = findChild(ekran, "ciftAaDugmesi")
        const panel = findChild(ekran, "aaPaneli")
        mouseClick(dugme)
        tryVerify(() => panel.opened)
        const sag = dugme.mapToItem(ekran, dugme.width, 0).x
        fuzzyCompare(panel.x + panel.width, sag, 0.5)
        verify(panel.y > findChild(ekran, "ciftUstCubuk").height, "çubuğa biniyor: " + panel.y)
        verify(panel.y + panel.height <= ekran.height - 16)
        const x = panel.x
        mouseClick(findChild(panel.contentItem, "duzenTek"))
        tryCompare(ekran, "cift", false)
        waitForRendering(ekran)
        verify(panel.opened)
        compare(panel.x, x)   // seçenekler imlecin altından kaçmaz
        // Öbür düğme de açık paneli kapatır.
        mouseClick(findChild(ekran, "aaDugmesi"))
        tryVerify(() => !panel.visible)
        wait(150)
        verify(!panel.visible)
        mouseClick(findChild(ekran, "aaDugmesi"))
        tryVerify(() => panel.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
        verify(ekran.activeFocus)
    }

    // Tek sayfa görünümü yanlarda metin sütunundan geniş kırpar: satır ucundaki seçili kelimenin çerçevesi (kelimenin 3 px
    // dışına kadar) kesilmez (piksel sınaması tst_sayfa_cizimi::secili_halkasi_satir_ucunda_disarida).
    function test_tek_sayfa_yanlarda_kirpmaz() {
        const ekran = okumaAc()
        const gor = findChild(ekran, "tekGorunum")
        const sayfa = findChild(ekran, "tekSayfa")
        const pencere = findChild(ekran, "tekPencere")
        verify(pencere && pencere.clip)
        verify(!gor.clip)
        const sol = sayfa.mapToItem(pencere, 0, 0).x
        const sag = pencere.width - (sol + sayfa.width)
        verify(sol >= 3 && sag >= 3, "yan pay " + sol + " / " + sag)
        compare(sayfa.mapToItem(gor, 0, 0).x, 0)   // metin sütunu yerinde
        compare(sayfa.width, gor.width)
        compare(pencere.height, gor.height)
        compare(sayfa.mapToItem(pencere, 0, 0).y, -Math.round(ekran.okuyucu.kaydirma))
    }

    // Düğme panel açılırken (120 ms'lik canlandırma) de basılı görünür, kapanış başlar başlamaz söner.
    function test_aa_dugmesi_acilista_basili() {
        const ekran = okumaAc()
        waitForRendering(ekran)
        const dugme = findChild(ekran, "aaDugmesi")
        const panel = findChild(ekran, "aaPaneli")
        mouseClick(dugme)
        verify(!dugme.pressed)
        verify(!panel.opened, "canlandırma bitmiş: sınama erken anı göremiyor")
        verify(dugme.down, "açılış canlandırmasında basılı değil")
        tryVerify(() => panel.opened)
        verify(dugme.down)
        panel.close()
        verify(panel.visible)   // kapanış canlandırması sürüyor
        verify(!dugme.down, "kapanırken basılı")
        tryVerify(() => !panel.visible)
    }

    // Çift sayfa düğmesinden açılıp Tek'e geçilince açan düğme gizlenir; panel açıkken pencere boyu değişirse görünen
    // Aa düğmesini izler (gizli çubuğun bayat yerinde kalmaz).
    function test_aa_paneli_gizlenen_dugmeden_sonra_pencereyi_izler() {
        Ayarlar.ciftSayfa = true
        const ekran = okumaAc()
        tryCompare(ekran, "cift", true)
        waitForRendering(ekran)
        const panel = findChild(ekran, "aaPaneli")
        mouseClick(findChild(ekran, "ciftAaDugmesi"))
        tryVerify(() => panel.opened)
        mouseClick(findChild(panel.contentItem, "duzenTek"))
        tryCompare(ekran, "cift", false)
        waitForRendering(ekran)
        verify(panel.opened)
        yigin.anchors.fill = undefined
        try {
            for (const w of [1000, 1300]) {
                yigin.width = w
                waitForRendering(ekran)
                const dugme = findChild(ekran, "aaDugmesi")
                verify(dugme.visible)
                fuzzyCompare(panel.x + panel.width, dugme.mapToItem(ekran, dugme.width, 0).x, 0.5)
                verify(panel.x + panel.width <= w - 16)
            }
        } finally {
            yigin.anchors.fill = sinama
        }
    }

    // Panel açıkken pencere daralırsa düğmesini izler, sağdan taşmaz.
    function test_aa_paneli_pencereyi_izler() {
        const ekran = okumaAc()
        const panel = aaAc(ekran)
        yigin.anchors.fill = undefined
        try {
            for (const w of [1440, 1000, 1200]) {
                yigin.width = w
                waitForRendering(ekran)
                const dugme = findChild(ekran, "aaDugmesi")
                fuzzyCompare(panel.x + panel.width, dugme.mapToItem(ekran, dugme.width, 0).x, 0.5)
                verify(panel.x + panel.width <= w - 16)
            }
        } finally {
            yigin.anchors.fill = sinama
        }
    }

    // Panel pencereden taşmaz: 1000 px yüksekte kaydırmadan sığar; daha kısasında içi kayar, odaktaki seçenek görünür.
    function test_aa_paneli_sigar() {
        const ekran = okumaAc()
        Ayarlar.ciftSayfa = true   // notu da görünsün: en uzun hali
        yigin.anchors.fill = undefined
        try {
            for (const [w, h, kayar] of [[1000, 1000, false], [1000, 800, true], [960, 560, true]]) {
                yigin.width = w
                yigin.height = h
                waitForRendering(ekran)
                const panel = aaAc(ekran)
                const govde = panel.contentItem
                verify(panel.y + panel.height <= h - 16, h + ": " + (panel.y + panel.height))
                verify(panel.y > findChild(ekran, "tekUstCubuk").height, "çubuğa biniyor: " + panel.y)
                verify(panel.x >= 16 && panel.x + panel.width <= w - 16, w + ": " + panel.x)
                compare(govde.contentHeight > govde.height, kayar)
                const not = findChild(govde, "ciftSayfaNotu")
                verify(not.visible)
                compare(not.lineCount, 1)
                for (let i = 0; i < 25; ++i) {
                    keyClick(Qt.Key_Tab)
                    const o = govde.Window.activeFocusItem
                    const y = o.mapToItem(govde, 0, 0).y
                    verify(y >= 0 && y + o.height <= govde.height, o.objectName + " " + y)
                }
                keyClick(Qt.Key_Escape)
                tryVerify(() => !panel.visible)
            }
        } finally {
            yigin.anchors.fill = sinama
        }
    }

    function test_cift_sayfa_duzeni() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        verify(!d.ciftSayfa)
        Ayarlar.ciftSayfa = true
        tryVerify(() => d.ciftSayfa)
        verify(findChild(ekran, "kitapPaneli").visible)
        verify(!findChild(ekran, "kagit").visible)
        compare(findChild(ekran, "kitapPaneli").width, 1384)   // min(1440 − 56, 2 × (660 + 105) + 2)
        tryVerify(() => findChild(ekran, "ciftSayfa1").dolu, 10000)
        const sira = d.sira
        compare(sira % 2, 0)
        keyClick(Qt.Key_Right)
        compare(d.sira, sira + 2)
        // Dar pencerede çift sayfa olmaz (ayar açık kalır).
        yigin.anchors.fill = undefined
        yigin.width = 1100
        yigin.height = 900
        tryVerify(() => !d.ciftSayfa)
        verify(findChild(ekran, "kagit").visible)
        yigin.anchors.fill = sinama
        tryVerify(() => d.ciftSayfa)
        mouseClick(findChild(ekran, "tekSayfaDugmesi"))
        verify(!Ayarlar.ciftSayfa)
        tryVerify(() => !d.ciftSayfa)
    }

    function test_icindekilerden_gidilir() {
        const ekran = okumaAc("herkul:risale:lemalar")
        const d = ekran.okuyucu
        mouseClick(findChild(ekran, "icindekilerDugmesi"))
        tryCompare(yigin, "depth", 2)
        tryVerify(() => !yigin.busy)
        const ie = yigin.currentItem
        compare(ie.objectName, "icindekilerEkrani")
        compare(findChild(ie, "suAnBasligi").text, "Birinci Lem'a")
        verify(findChild(ie, "alinti").text.length > 50)
        // Süzgeç: "nukte" şapkasız ve küçük harfle "Nükte" satırlarını bulur.
        const arama = findChild(ie, "bolumArama")
        arama.metin = "ikinci nükte"
        tryVerify(() => ie.satirlar.length > 0)
        for (const s of ie.satirlar)
            verify(s.katli.indexOf("ikinci nükte") >= 0, s.baslik)
        arama.metin = ""
        const liste = findChild(ie, "icindekilerListesi")
        compare(liste.count, d.icindekiler.length)
        // 3. satır (İkinci Lem'a / Birinci Nükte, s. 32) → okumaya dönülür, o sayfa açılır.
        ie.git(2)
        tryCompare(yigin, "depth", 1)
        tryVerify(() => !yigin.busy)
        tryCompare(d, "basiliNo", 32, 10000)
        compare(d.simdikiIcindekiler, 2)
        // Yeniden açınca seçili satır "okunuyor"; "Bölümün başına git" bölümün ilk sayfasına götürür.
        mouseClick(findChild(ekran, "icindekilerDugmesi"))
        tryCompare(yigin, "depth", 2)
        tryVerify(() => !yigin.busy)
        compare(yigin.currentItem.satirlar[2].durum, "okunuyor")
        mouseClick(findChild(yigin.currentItem, "bolumBasinaGit"))
        tryCompare(yigin, "depth", 1)
        tryCompare(d, "basiliNo", 31, 10000)
    }

    // İçindekiler'de "İçindekiler | Yer imleri · N" sekmeleri; yer imi satırı (başlık, bölüm · tarih, Kaldır); satıra
    // basınca okumaya o sayfada dönülür; boşken "Henüz yer imi yok".
    function test_icindekiler_yer_imleri_sekmesi() {
        const ekran = okumaAc("herkul:risale:lemalar")
        const d = ekran.okuyucu
        keyClick(Qt.Key_Right)
        keyClick(Qt.Key_Right)
        tryVerify(() => d.hazir, 10000)
        const sira = d.sira
        const no = d.basiliNo
        verify(no > 0)
        mouseClick(findChild(ekran, "yerImiDugmesi"))
        verify(d.yerImi.length > 0)
        keyClick(Qt.Key_End)
        tryCompare(d, "bolum", d.bolumSayisi - 1, 10000)
        mouseClick(findChild(ekran, "icindekilerDugmesi"))
        tryCompare(yigin, "depth", 2)
        tryVerify(() => !yigin.busy)
        const ie = yigin.currentItem
        const s1 = findChild(ie, "icindekilerSekmesi")
        const s2 = findChild(ie, "yerImleriSekmesi")
        compare(s1.text, "İçindekiler")
        compare(s2.text, "Yer imleri · 1")
        verify(s1.birincil && !s2.birincil)
        compare(s1.height, 34)
        compare(s1.punto, 13)
        verify(findChild(ie, "icindekilerListesi").visible)
        mouseClick(s2)
        verify(s2.birincil && !s1.birincil)
        verify(!findChild(ie, "icindekilerListesi").visible)
        verify(!findChild(ie, "bolumArama").visible)
        const liste = findChild(ie, "yerImleriListesi")
        verify(liste.visible)
        tryCompare(liste, "count", 1)
        tryVerify(() => findChild(liste, "yerImiSatiri0") !== null)
        const satir = findChild(liste, "yerImiSatiri0")
        compare(findChild(satir, "yerImiBasligi").text, "s. " + no)
        compare(findChild(satir, "yerImiBasligi").font.pixelSize, 15)
        const alt = findChild(satir, "yerImiAlti")
        compare(alt.font.pixelSize, 12)
        const tarih = new Date().toLocaleDateString(Qt.locale("tr_TR"), "d MMMM")
        verify(alt.text.endsWith(" · " + tarih), alt.text)
        verify(alt.text.length > tarih.length + 3)
        compare(findChild(satir, "yerImiKaldir").text, "Kaldır")
        compare(findChild(satir, "yerImiKaldir").punto, 13)
        mouseClick(satir, 20, satir.height / 2)
        tryCompare(yigin, "depth", 1)
        tryVerify(() => !yigin.busy)
        tryCompare(d, "sira", sira, 10000)
        compare(d.basiliNo, no)
        verify(d.yerImi.length > 0)
        // Kaldır → boş hâl.
        mouseClick(findChild(ekran, "icindekilerDugmesi"))
        tryCompare(yigin, "depth", 2)
        tryVerify(() => !yigin.busy)
        const ie2 = yigin.currentItem
        mouseClick(findChild(ie2, "yerImleriSekmesi"))
        tryVerify(() => findChild(findChild(ie2, "yerImleriListesi"), "yerImiSatiri0") !== null)
        const satir2 = findChild(findChild(ie2, "yerImleriListesi"), "yerImiSatiri0")
        mouseClick(findChild(satir2, "yerImiKaldir"))
        compare(Bildirim.metin, "Yer imi kaldırıldı")
        tryCompare(findChild(ie2, "yerImleriSekmesi"), "text", "Yer imleri · 0")
        const bos = findChild(ie2, "yerImiYok")
        verify(bos.visible)
        compare(bos.text, "Henüz yer imi yok")
        compare(yigin.depth, 2)
    }

    // Veri iş parçacığı çalışırken uygulama kapısı (hesapsız: Bağlan) yığını kurar; Okuma ondan sonra açılır.
    function kapiyiBekle(pencere) {
        tryVerify(() => pencere.baglanti.kapi === "baglan" && Gezgin.yigin.currentItem !== null
                        && !Gezgin.yigin.busy, 5000)
    }

    function test_uygulamada_uyarisiz() {
        Varlik.kulliyatGerek(sinama)
        failOnWarning(/.*/)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            kapiyiBekle(pencere)
            Gezgin.ac("Okuma", { kitap: sozler })
            tryVerify(() => Gezgin.yigin.currentItem.objectName === "okumaEkrani", 5000)
            const ekran = Gezgin.yigin.currentItem
            tryVerify(() => ekran.okuyucu.hazir, 10000)
            const kagit = findChild(ekran, "kagit")
            // Tuval: üst çubuk 61, ana alan iç boşluğu 36 → kâğıt y 97; alt satır 46 → kâğıt 97..818.
            compare(kagit.y, 97)
            compare(kagit.y + kagit.height, 900 - 46 - 36)
            compare(kagit.x, Math.round((1440 - 828) / 2))
            Gezgin.ac("Icindekiler", { denetleyici: ekran.okuyucu })
            tryVerify(() => Gezgin.yigin.currentItem.objectName === "icindekilerEkrani", 5000)
            const panel = findChild(Gezgin.yigin.currentItem, "icindekilerPaneli")
            compare(panel.width, 420)
            Gezgin.geri()
        } finally {
            pencere.destroy()
            Gezgin.yigin = yigin
        }
    }

    // ---- Eklenen kitap (Kitaplarım) ----

    readonly property string eklenen: "u-b830f1d3c6061c7bceef78e4cd036205"

    // Kütüphanenin üstünde, hazır fikstür kitabı.
    function ekleneniAc() {
        verify(Sinama.kitaplarimTohumla(eklenen, "hazir", "hazir"))
        Gezgin.kok("Kutuphane")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kutuphaneEkrani", 5000)
        Gezgin.ac("Okuma", { kitap: eklenen })
        tryVerify(() => yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir && findChild(ekran, "tekSayfa").dolu, 10000)
        tryVerify(() => !yigin.busy)
        return ekran
    }

    // `kelime`nin sayfadaki yeri {x, y, sol, sag} (sayfa koordinatı) ya da null.
    function kelimeYeri(sayfa, kelime) {
        for (let y = 4; y < sayfa.height; y += 8)
            for (let x = 4; x < sayfa.width - 4; x += 6) {
                const d = sayfa.kelimeAt(Qt.point(x, y))
                if (d.kelime === kelime)
                    return { x: d.sinir.x + d.sinir.width / 2, y: d.sinir.y + d.sinir.height / 2,
                             sol: d.sinir.x + 2, sag: d.sinir.x + d.sinir.width - 2 }
            }
        return null
    }

    // "kalın söz"ü seçip vurgular (seçim çubuğu → Vurgula → ilk renk).
    function kalinSozuVurgula(ekran) {
        const sayfa = findChild(ekran, "tekSayfa")
        const a = kelimeYeri(sayfa, "kalın")
        const b = kelimeYeri(sayfa, "söz")
        verify(a && b && Math.abs(a.y - b.y) < 2 && b.sol > a.sag, "kalın söz bulunamadı")
        mousePress(sayfa, a.sol, a.y)
        mouseMove(sayfa, a.sol + 6, a.y, -1, Qt.LeftButton)
        mouseMove(sayfa, b.sag, b.y, -1, Qt.LeftButton)
        mouseRelease(sayfa, b.sag, b.y)
        const cubuk = findChild(ekran, "secimCubugu")
        verify(cubuk.acik)
        const bekle = () => {
            for (const ad of ["cubukIcerigi", "renkNoktalari", "cubukDugmeleri"])
                tryVerify(() => !isPolishScheduled(findChild(cubuk, ad)))
        }
        bekle()
        const sira = findChild(cubuk, "cubukDugmeleri")
        let vurgula = null
        for (let i = 0; i < sira.children.length; ++i)
            if (sira.children[i].visible && sira.children[i].text === "Vurgula")
                vurgula = sira.children[i]
        mouseClick(vurgula)   // tek basış: renk kendiliğinden (Görev 9b)
    }

    function test_eklenen_kitap_okunur() {
        const ekran = ekleneniAc()
        compare(ekran.okuyucu.kitapBasligi, "Örnek Kitap")
        compare(ekran.okuyucu.ustBaslik, "Birinci Bölüm")
        // Eğik parça eğik ve (yeni biçim, K16) vurgu kırmızısı; gövde dik.
        const egik = Sinama.yaziBicimi(ekran.okuyucu, "eğik söz")
        compare(egik.egik, true)
        verify(Qt.colorEqual(egik.renk, Tema.okuyucu.vurgulu))
        compare(Sinama.yaziBicimi(ekran.okuyucu, "çocuğu").egik, false)
        // Seçim + Vurgula: `not` kaydı eklenen kitabın kimliğiyle.
        compare(Sinama.isaretler(eklenen).length, 0)
        kalinSozuVurgula(ekran)
        compare(Sinama.isaretler(eklenen).length, 1)
        compare(Sinama.isaretler(eklenen)[0].kitap, eklenen)
        compare(Sinama.isaretler(eklenen)[0].tur, "highlight")
        compare(Sinama.isaretler(eklenen)[0].secili, "kalın söz")
        // Arapça satır Arapça yazı tipiyle.
        ekran.okuyucu.konumaGit(1, 0)
        tryVerify(() => ekran.okuyucu.hazir && ekran.okuyucu.ustBaslik === "Duâ ve Liste", 10000)
        tryVerify(() => Sinama.yaziBicimi(ekran.okuyucu, "بِسْمِ").aile !== undefined, 5000)
        const arapca = Sinama.yaziBicimi(ekran.okuyucu, "بِسْمِ")
        compare(arapca.aile, "Shaikh Hamdullah Mushaf")
        verify(Qt.colorEqual(arapca.renk, Tema.okuyucu.vurgulu))
    }

    // Açık kitap başka cihazdan silindi: söylenir, kütüphaneye dönülür; notlar ve vurgular kalır.
    function test_acik_kitap_silinince() {
        const ekran = ekleneniAc()
        kalinSozuVurgula(ekran)
        Bildirim.acik = false
        verify(Sinama.kitaplarimSil(eklenen))
        verify(Bildirim.acik)
        compare(Bildirim.metin, "Bu kitap silindi.")
        tryCompare(yigin, "depth", 1)
        tryVerify(() => !yigin.busy)
        compare(yigin.currentItem.objectName, "kutuphaneEkrani")
        compare(yigin.currentItem.model.kitapSatiri(eklenen), -1)
        compare(Sinama.isaretler(eklenen).length, 1)
    }

    // Üstünde başka ekran açıkken silinirse o ekran kapanınca dönülür; başka kitabın silinmesi okumayı etkilemez.
    function test_ustunde_ekran_varken_silinince() {
        const ekran = ekleneniAc()
        verify(Sinama.kitaplarimTohumla("u-435a4425b1fe4c9fa0a42dd99a1a8b20", "donusturuluyor", "yok"))
        Bildirim.acik = false
        verify(Sinama.kitaplarimSil("u-435a4425b1fe4c9fa0a42dd99a1a8b20"))
        wait(50)
        verify(!Bildirim.acik)
        compare(yigin.depth, 2)
        ekran.notlariAc()
        tryCompare(yigin, "depth", 3)
        tryVerify(() => !yigin.busy)
        verify(Sinama.kitaplarimSil(eklenen))
        wait(50)
        compare(yigin.depth, 3)
        keyClick(Qt.Key_Escape)
        tryCompare(yigin, "depth", 1)
        compare(Bildirim.metin, "Bu kitap silindi.")
        tryVerify(() => !yigin.busy)
        compare(yigin.currentItem.objectName, "kutuphaneEkrani")
    }

    // ---- Eklenen kitapta resim, tablo ve bağlantı (Görev 9; v2 fikstür kitabı) ----

    readonly property string resimli: "u-e3a00a1b3009423802bf8cd3c5057077"
    readonly property string disAdres: "https://ornek.org/kitap?a=1"

    // Resimli kitap kütüphanenin üstünde açılır; duzenle: açmadan önce paketin parçasında [aranan, yeni] değişiklikleri.
    function resimliAc(duzenle, hazirla) {
        if (hazirla)
            hazirla()
        else
            verify(Sinama.kitaplarimTohumla(resimli, "hazir", "hazir"))
        for (const d of (duzenle || []))
            verify(Sinama.kitaplarimDuzenle(resimli, d[0], d[1]), d[0])
        Gezgin.kok("Kutuphane")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kutuphaneEkrani", 5000)
        Gezgin.ac("Okuma", { kitap: resimli })
        tryVerify(() => yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir && findChild(ekran, "tekSayfa").dolu, 10000)
        tryVerify(() => !yigin.busy)
        return ekran
    }
    // noktadaki() koşulu sağlayan ilk nokta {x, y, n} (sayfa koordinatı) ya da null.
    function noktaBul(sayfa, kosul) {
        for (let y = 2; y < sayfa.height; y += 5)
            for (let x = 2; x < sayfa.width - 2; x += 5) {
                const n = sayfa.noktadaki(Qt.point(x, y))
                if (kosul(n))
                    return { x: x, y: y, n: n }
            }
        return null
    }
    // Tek sayfada sayfa y'si görünümün içine gelsin (kırpan pencerenin dışına tıklanmaz).
    function gorunurYap(ekran, y) {
        ekran.okuyucu.kaydirmaAyarla(Math.max(0, y - 120))
        wait(30)
    }
    function bolumeGit(ekran, bolum) {
        ekran.okuyucu.konumaGit(bolum, 0)
        tryVerify(() => ekran.okuyucu.hazir && ekran.okuyucu.bolum === bolum && findChild(ekran, "tekSayfa").bolum === bolum, 10000)
        tryVerify(() => Sinama.okuyucuBosta(ekran.okuyucu), 10000)
    }

    // Resim QSGImageNode'la çizilir: çözülene dek yer tutucu, sonra kalmaz; varlıksız resim yer tutucudur.
    function test_resim_cizilir() {
        const ekran = resimliAc()
        const sayfa = findChild(ekran, "tekSayfa")
        tryVerify(() => sayfa.resimSayisi >= 1, 5000)
        tryCompare(sayfa, "yerTutucuSayisi", 0)
        compare(sayfa.resimSayisi, 1)
        // 2. bölüm: bir resim ve bir varlıksız yer tutucu ("Çözülemeyen harita").
        bolumeGit(ekran, 1)
        tryCompare(sayfa, "resimSayisi", 1, 5000)
        compare(sayfa.yerTutucuSayisi, 1)
        // Koyu okuma temasında da çizilir (yeniden kurulum resimleri kaybetmez).
        Ayarlar.okumaTemasi = 2
        tryCompare(sayfa, "resimSayisi", 1, 5000)
        Ayarlar.okumaTemasi = -1
    }

    // Resme basınca tam ekran: alt yazısı altta, resim çözülür; Esc ve Kapat kapatır, okuma ekranında kalınır.
    function test_resme_basinca_tam_ekran() {
        const ekran = resimliAc()
        const sayfa = findChild(ekran, "tekSayfa")
        const p = noktaBul(sayfa, (n) => n.tur === "resim")
        verify(p, "resim bulunamadı")
        compare(p.n.alt, "Renk geçişi")
        verify(p.n.yol.endsWith(".png"))
        const pencere = findChild(ekran, "resimPenceresi")
        verify(!pencere.opened)
        gorunurYap(ekran, p.y)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        const resim = findChild(pencere.contentItem, "tamEkranResim")
        tryCompare(resim, "durum", KitapResmi.Hazir, 5000)
        compare(resim.resimBoyutu, Qt.size(40, 30))
        verify(resim.width > 40 && resim.width <= 160)          // küçük resim en çok 4 katına
        compare(resim.Accessible.name, "Renk geçişi")
        compare(findChild(pencere.contentItem, "resimAltYazisi").text, "Renk geçişi")
        const kapat = findChild(pencere.contentItem, "resmiKapatDugmesi")
        compare(kapat.text, "Kapat")
        compare(kapat.Accessible.name, "Kapat")
        // Yakınlaştırma 1×–6× (klavye), 0 sığdırır.
        keyClick(Qt.Key_Plus)
        verify(pencere.olcek > 1)
        verify(!resim.keskin)   // varsayılan sığdırma doğrusal (N-I1)
        for (let i = 0; i < 20; ++i)
            keyClick(Qt.Key_Plus)
        compare(pencere.olcek, 6)
        tryVerify(() => resim.keskin)   // 3×'i aşan yakınlaştırmada küçük resim keskin piksel
        keyClick(Qt.Key_0)
        compare(pencere.olcek, 1)
        tryVerify(() => !resim.keskin)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !pencere.visible)
        compare(yigin.depth, 2)
        tryVerify(() => ekran.activeFocus)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        mouseClick(kapat)
        tryVerify(() => !pencere.visible)
        compare(yigin.depth, 2)
        // Yalnız boşluk olan alt: ekran okuyucu RESIM okur, alt yazısı gösterilmez (Android resimAdi eşi).
        pencere.ac(p.n.yol, "   ")
        tryVerify(() => pencere.opened)
        compare(resim.Accessible.name, "Resim")
        verify(!findChild(pencere.contentItem, "resimAltYazisi").visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !pencere.visible)
    }

    // İç bağlantı: hedef bölüm yüklenir, sayfa hedef bloğu (tablo b_3_3) içerir.
    function test_ic_baglanti_gider() {
        const ekran = resimliAc()
        const sayfa = findChild(ekran, "tekSayfa")
        const p = noktaBul(sayfa, (n) => n.tur === "baglanti" && n.hedef === "#b_3_3")
        verify(p, "iç bağlantı bulunamadı")
        gorunurYap(ekran, p.y)
        mouseClick(sayfa, p.x, p.y)
        tryCompare(ekran.okuyucu, "bolum", 2, 10000)
        tryVerify(() => ekran.okuyucu.hazir && sayfa.bolum === 2, 10000)
        // Hedef blok (tablonun ilk hücresi "ad") görünümün en üstündedir (m4): kaydırma onu üste getirir.
        const hedefYeri = kelimeYeri(sayfa, "ad")
        verify(hedefYeri, "tablonun ilk hücresi bulunamadı")
        const enCok = ekran.okuyucu.icerikYuksekligi - ekran.okuyucu.gorunumYuksekligi
        if (enCok > hedefYeri.y)
            verify(ekran.okuyucu.kaydirma > 0)
        const ustten = hedefYeri.y - ekran.okuyucu.kaydirma
        verify(ustten >= 0 && ustten < 80, "hedef görünümün üstünde değil: " + ustten)
        const metin = Sinama.dizilenMetin(ekran.okuyucu)
        verify(metin.indexOf("Ölçümler") >= 0 && metin.indexOf("güneş") >= 0, metin)
        verify(!ekran.lugat.acik)   // bağlantı Lügat'ı açmaz
        // Hücredeki iç bağlantı ("başa dön" → b_1_0) 1. bölüme döner; biçimi bozuk ya da bölümü olmayan bağlantı gitmez.
        const q = noktaBul(sayfa, (n) => n.tur === "baglanti" && n.hedef === "#b_1_0")
        verify(q, "hücredeki bağlantı bulunamadı")
        gorunurYap(ekran, q.y)
        mouseClick(sayfa, q.x, q.y)
        tryCompare(ekran.okuyucu, "bolum", 0, 10000)
        verify(!ekran.okuyucu.icBaglantiyaGit("#b_9_0"))
        verify(!ekran.okuyucu.icBaglantiyaGit("#x"))
        verify(!ekran.okuyucu.icBaglantiyaGit("https://ornek.org/"))
        verify(ekran.okuyucu.icBaglantiyaGit("#b_2_999"))   // blok yoksa bölümün başı (Android gibi)
        tryCompare(ekran.okuyucu, "bolum", 1, 10000)
    }

    // Dış bağlantı: onay penceresi tam adresi ve ana makineyi gösterir; Vazgeç hiçbir şey açmaz, Aç (ve Enter) açar.
    function test_dis_baglanti_onay() {
        const ekran = resimliAc()
        const sayfa = findChild(ekran, "tekSayfa")
        const p = noktaBul(sayfa, (n) => n.tur === "baglanti" && n.hedef === disAdres)
        verify(p, "dış bağlantı bulunamadı")
        const pencere = findChild(ekran, "disBaglantiPenceresi")
        gorunurYap(ekran, p.y)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        verify(!ekran.lugat.acik)
        compare(findChild(pencere.contentItem, "pencereBasligi").text, "Bağlantıyı aç")
        compare(findChild(pencere.contentItem, "baglantiMetni").text, "Bu bağlantı tarayıcıda açılsın mı?")
        compare(findChild(pencere.contentItem, "baglantiAdresi").text, disAdres)
        compare(findChild(pencere.contentItem, "baglantiAnaMakinesi").text, "ornek.org")
        verify(!findChild(pencere.contentItem, "baglantiAcilmazMetni").visible)
        const ac = findChild(pencere.contentItem, "baglantiAcDugmesi")
        verify(ac.visible)
        compare(ac.text, "Aç")
        mouseClick(findChild(pencere.contentItem, "baglantiVazgecDugmesi"))
        tryVerify(() => !pencere.visible)
        compare(Sinama.acilanAdresler().length, 0)
        tryVerify(() => ekran.activeFocus)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        mouseClick(ac)
        tryVerify(() => !pencere.visible)
        compare(Sinama.acilanAdresler(), [disAdres])
        // Klavye: Enter Aç'tır; Esc kapatır.
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !pencere.visible)
        compare(Sinama.acilanAdresler().length, 1)
        compare(yigin.depth, 2)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        keyClick(Qt.Key_Return)
        tryVerify(() => !pencere.visible)
        compare(Sinama.acilanAdresler(), [disAdres, disAdres])
        // Tab Vazgeç'e geçer, orada Enter Vazgeç'tir.
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        keyClick(Qt.Key_Backtab)
        verify(findChild(pencere.contentItem, "baglantiVazgecDugmesi").activeFocus)
        keyClick(Qt.Key_Return)
        tryVerify(() => !pencere.visible)
        compare(Sinama.acilanAdresler().length, 2)
        // Çift sayfada da: bağlantı ve resim.
        Ayarlar.ciftSayfa = true
        const cs = findChild(ekran, "ciftSayfa0")
        tryVerify(() => ekran.okuyucu.ciftSayfa && cs.dolu && cs.uyumlu && Sinama.okuyucuBosta(ekran.okuyucu), 10000)
        const c = noktaBul(cs, (n) => n.tur === "baglanti" && n.hedef === disAdres)
        verify(c, "çift sayfada dış bağlantı bulunamadı")
        mouseClick(cs, c.x, c.y)
        tryVerify(() => pencere.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !pencere.visible)
        const r = noktaBul(cs, (n) => n.tur === "resim")
        verify(r, "çift sayfada resim bulunamadı")
        mouseClick(cs, r.x, r.y)
        const rp = findChild(ekran, "resimPenceresi")
        tryVerify(() => rp.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !rp.visible)
        Ayarlar.ciftSayfa = false
    }

    // Ana makinesinde IDNA sürümlerinin farklı okuduğu harf (ß) olan adres: ham gösterilir, Aç yok, nedeni söylenir.
    function test_sapma_karakterli_adres_acilmaz() {
        const ekran = resimliAc([[disAdres, "https://faß.de/kitap"]])
        const sayfa = findChild(ekran, "tekSayfa")
        const p = noktaBul(sayfa, (n) => n.tur === "baglanti" && n.hedef.indexOf("faß") >= 0)
        verify(p, "bağlantı bulunamadı")
        const pencere = findChild(ekran, "disBaglantiPenceresi")
        gorunurYap(ekran, p.y)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        compare(findChild(pencere.contentItem, "baglantiAnaMakinesi").text, "faß.de")
        compare(findChild(pencere.contentItem, "baglantiMetni").text, KitapVekili.metinler.BAGLANTI_METNI)
        verify(!findChild(pencere.contentItem, "baglantiAcDugmesi").visible)
        const neden = findChild(pencere.contentItem, "baglantiAcilmazMetni")
        verify(neden.visible)
        compare(neden.text, KitapVekili.metinler.BAGLANTI_ACILMAZ)
        verify(findChild(pencere.contentItem, "baglantiVazgecDugmesi").activeFocus)
        keyClick(Qt.Key_Return)   // odak Vazgeç'te: kapatır, açmaz
        tryVerify(() => !pencere.visible)
        verify(!KitapVekili.disBaglantiAc("https://faß.de/kitap"))
        compare(Sinama.acilanAdresler().length, 0)
        compare(yigin.depth, 2)
    }

    // m6: onay penceresi mailto alıcısını yüzde kodu çözülmüş gösterir (gerçek alan görünür); tam adres kutusu ham kalır.
    // Kodlu '#' / '@' taşıyan alıcı açılmaz (m4; Android'le aynı kural, ortak fikstür "baglantiAcilabilir").
    function test_mailto_alicisi_cozulmus_gosterilir_data() {
        return [{ tag: "gizli-alan", adres: "mailto:ali@banka.com.tr%2Ekotu.com", gorunen: "ali@banka.com.tr.kotu.com",
                  acilir: true },
                { tag: "kodlu-diyez", adres: "mailto:destek@kotu.com%23@banka.com.tr",
                  gorunen: "destek@kotu.com#@banka.com.tr", acilir: false },
                { tag: "kodlu-et", adres: "mailto:destek%40kotu.com@banka.com.tr",
                  gorunen: "destek@kotu.com@banka.com.tr", acilir: false },
                { tag: "bozuk-yuzde", adres: "mailto:ali%zz@ornek.org", gorunen: "ali%zz@ornek.org", acilir: false }]
    }
    function test_mailto_alicisi_cozulmus_gosterilir(veri) {
        const ekran = resimliAc([[disAdres, veri.adres]])
        const sayfa = findChild(ekran, "tekSayfa")
        const p = noktaBul(sayfa, (n) => n.tur === "baglanti" && n.hedef === veri.adres)
        verify(p, "bağlantı bulunamadı")
        const pencere = findChild(ekran, "disBaglantiPenceresi")
        gorunurYap(ekran, p.y)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => pencere.opened)
        compare(findChild(pencere.contentItem, "baglantiAnaMakinesi").text, veri.gorunen)
        compare(findChild(pencere.contentItem, "baglantiAdresi").text, veri.adres)
        // Eşlik düzeltme m3: e-posta uygulaması açılır, tarayıcı değil.
        compare(findChild(pencere.contentItem, "baglantiMetni").text, KitapVekili.metinler.BAGLANTI_METNI_EPOSTA)
        compare(findChild(pencere.contentItem, "baglantiAcDugmesi").visible, veri.acilir)
        compare(findChild(pencere.contentItem, "baglantiAcilmazMetni").visible, !veri.acilir)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !pencere.visible)
        if (!veri.acilir)
            verify(!KitapVekili.disBaglantiAc(veri.adres))
        compare(Sinama.acilanAdresler().length, 0)
    }

    // Eşlik düzeltme m4: yolunda bozuk yüzde dizisi olan http adresi ortak kurala göre açılabilir; açma kapısı da açar
    // (StrictMode reddetmez: "Aç" görünüp "Bağlantı açılamadı" demez).
    function test_bozuk_yuzde_kodlu_yol_acilir() {
        verify(KitapVekili.disBaglantiAc("https://ornek.org/a%zz"))
        compare(Sinama.acilanAdresler().length, 1)
        verify(!KitapVekili.disBaglantiAc("mailto:ali%zz@ornek.org"))
        compare(Sinama.acilanAdresler().length, 1)
    }

    // Pakette güvensiz şema (javascript:, file:): pencere açılmaz, hiçbir şey açılmaz, tık Lügat'a gider.
    function test_guvensiz_baglanti_acilmaz_data() {
        return [{ tag: "javascript", adres: "javascript:alert(1)" }, { tag: "file", adres: "file:///etc/passwd" }]
    }
    function test_guvensiz_baglanti_acilmaz(veri) {
        const ekran = resimliAc([[disAdres, veri.adres]])
        const sayfa = findChild(ekran, "tekSayfa")
        verify(noktaBul(sayfa, (n) => n.tur === "baglanti" && n.hedef === veri.adres) === null)
        const o = kelimeYeri(sayfa, "örnek")
        verify(o, "örnek bulunamadı")
        compare(sayfa.noktadaki(Qt.point(o.x, o.y)).tur, "")
        gorunurYap(ekran, o.y)
        mouseClick(sayfa, o.x, o.y)
        tryVerify(() => ekran.lugat.acik)
        compare(ekran.lugat.kelime, "örnek")
        verify(!findChild(ekran, "disBaglantiPenceresi").opened)
        compare(Sinama.acilanAdresler().length, 0)
        verify(!KitapVekili.disBaglantiAc(veri.adres))
        compare(KitapVekili.baglantiBilgisi(veri.adres).guvenli, false)
        // m8: mailto'da yüzde kodlu "?" ve satır sonu da açılmaz (istemcinin kendi ayrıştırıcısı).
        for (const a of ["mailto:a@b.c%3Fattach=/etc/passwd", "mailto:a@b.c%0D%0ABcc:x@y.z", "mailto:a@b.c%3fx",
                         "mailto:destek@kotu.com#@banka.com.tr"])
            verify(!KitapVekili.disBaglantiAc(a), a)
        compare(Sinama.acilanAdresler().length, 0)
    }

    // I1 (R12): çok resimli bölümde yalnız görünümün bir ekran üstü/altındaki resimler istenir; önbellek sınırı küçükken
    // bile tahliye–yeniden çözme döngüsü yok (çözme sayısı durulur), maliyet sınırda kalır, kaydırma düğüm kurmaz.
    function oturmasiniBekle() {
        tryVerify(() => {
            const c = Sinama.resimCozmeSayisi()
            wait(700)
            return c === Sinama.resimCozmeSayisi()
        }, 30000)
    }
    function test_cok_resimli_bolum_sinirli() {
        Sinama.resimSiniriAyarla(4 * 1024 * 1024)   // ~3 resimlik: görünür penceredekilerden az
        try {
            const once = Sinama.resimCozmeSayisi()
            const ekran = resimliAc(null, () => verify(Sinama.kitaplarimResimEkle(resimli, 40, 2000, 1500)))
            const sayfa = findChild(ekran, "tekSayfa")
            tryVerify(() => sayfa.resimSayisi > 0, 15000)
            oturmasiniBekle()
            const ilk = Sinama.resimCozmeSayisi() - once
            verify(ilk > 0 && ilk < 20, "ilk çözme sayısı: " + ilk)            // 41 resmin hepsi değil
            verify(sayfa.resimSayisi > 0 && sayfa.resimSayisi < 20, "elde: " + sayfa.resimSayisi)
            verify(Sinama.resimOnbellekMaliyeti() <= 4 * 1024 * 1024)
            const d = Sinama.dugumKurulumu(sayfa)
            ekran.okuyucu.kaydirmaAyarla(ekran.okuyucu.icerikYuksekligi / 2)
            oturmasiniBekle()
            const sonra = Sinama.resimCozmeSayisi() - once
            verify(sonra > ilk && sonra < 40, "kaydırınca çözme sayısı: " + sonra)
            verify(sayfa.resimSayisi > 0 && sayfa.resimSayisi < 20, "elde: " + sayfa.resimSayisi)
            compare(Sinama.dugumKurulumu(sayfa), d)
            verify(Sinama.resimOnbellekMaliyeti() <= 4 * 1024 * 1024)
        } finally {
            Sinama.resimSiniriAyarla(128 * 1024 * 1024)
        }
    }

    // n1: görünür pencere tek özellikle güncellenir: adım adım kaydırmada pencerede kalan resim bırakılıp yeniden
    // çözülmez. Önbellek tek resimlik (elde tutulan her şey önbellekten düşmüş): çözme sayısı, kaydırma boyunca
    // pencereye hiç girmiş resim sayısını aşmaz.
    function test_kaydirmada_resim_yeniden_cozulmez() {
        Sinama.resimSiniriAyarla(1024 * 1024)
        try {
            const ekran = resimliAc(null, () => verify(Sinama.kitaplarimResimEkle(resimli, 40, 2000, 1500)))
            const sayfa = findChild(ekran, "tekSayfa")
            tryVerify(() => sayfa.resimSayisi > 0, 15000)
            oturmasiniBekle()
            const h = findChild(ekran, "tekGorunum").height
            const once = Sinama.resimCozmeSayisi()
            const bas = ekran.okuyucu.kaydirma
            let son = bas
            for (let i = 1; i <= 8; ++i) {
                ekran.okuyucu.kaydirmaAyarla(bas + i * h / 3)
                wait(30)
                son = ekran.okuyucu.kaydirma
            }
            oturmasiniBekle()
            // Pencereye girmiş resimler: [bas − h, son + 2h] ile kesişenler; ilk pencerede olanlar zaten çözülmüştü.
            let yeniGiren = 0
            for (const k of Sinama.resimKutulari(sayfa))
                if (k.alt >= bas - h && k.ust <= son + 2 * h && !(k.alt >= bas - h && k.ust <= bas + 2 * h))
                    ++yeniGiren
            const cozulen = Sinama.resimCozmeSayisi() - once
            verify(cozulen <= yeniGiren, "çözülen " + cozulen + " > yeni giren " + yeniGiren)
        } finally {
            Sinama.resimSiniriAyarla(128 * 1024 * 1024)
        }
    }

    // m5: çözülemeyen (bozuk baytlı) resme basmak tam ekranı açmaz; yer tutucu yazısı çizilir.
    function test_bozuk_resim_tam_ekran_acmaz() {
        const ekran = resimliAc(null, () => verify(Sinama.kitaplarimResimEkle(resimli, 1, 400, 300, 1)))
        const sayfa = findChild(ekran, "tekSayfa")
        tryVerify(() => sayfa.resimSayisi === 1 && sayfa.yerTutucuSayisi === 1, 10000)   // b_1_2 çözüldü, bozuk yer tutucu
        verify(noktaBul(sayfa, (n) => n.tur === "resim" && n.alt === "Resim 1") === null)
        const p = noktaBul(sayfa, (n) => n.tur === "resim")
        verify(p && p.n.alt === "Renk geçişi")
    }

    // Birleşme k5 (I-1): önceki sürümün (kitap ekleme k5) kaydedilmemiş not taslağı açılışta yerel depoya taşınır ve Defter'in
    // başında durur; kitap açılınca bir kez, taslağın nerede olduğu söylenir (eskiden olmayan "Not ekle"ye yönlendiriyordu).
    // Söylemek taslağı silmez.
    function test_kaydedilmemis_not_acilista_soylenir() {
        verify(Sinama.kitaplarimTohumla(resimli, "hazir", "hazir"))
        Ayarlar.notTaslagiYaz(resimli, "Kaybolmasın bu not")
        verify(Sinama.yenidenBaslat())   // uygulama yeni sürümle açılmış gibi
        tryVerify(() => Ayarlar.notTaslagi(resimli) === "", 5000)   // yerel depoya taşındı
        compare(DefterBekleyenleri.eskiTaslak(resimli), "Kaybolmasın bu not")
        Bildirim.acik = false
        const ekran = resimliAc(null, () => {})
        tryCompare(Bildirim, "metin", KitapVekili.metinler.KAYDEDILMEMIS_NOT)
        compare(KitapVekili.metinler.KAYDEDILMEMIS_NOT, "Önceki sürümden kaydedilmemiş bir notun var; Defter'in başında duruyor.")
        compare(DefterBekleyenleri.eskiTaslak(resimli), "Kaybolmasın bu not")   // söylemek taslağı silmez
        DefterBekleyenleri.eskiTaslagiAt(resimli)
    }

    // R14 yer imi kapısı (birleşme k5 M-3): Okuma'nın üstünde başka ekran (Notlar) açıkken kitap güncellenirse okuma hemen
    // kapanamaz; o arada yer imi yazılmaz (yazılmadığı söylenir). Geri dönülünce KITAP_GUNCELLENDI söylenir ve okuma kapanır.
    function test_guncellenen_kitapta_yer_imi_yazilmaz() {
        const ekran = resimliAc()
        ekran.notlariAc()
        tryVerify(() => yigin.currentItem.objectName === "notlarEkrani" && !yigin.busy, 5000)
        Bildirim.acik = false
        KitapVekili.kitapGuncellendi(resimli)
        wait(50)
        compare(yigin.currentItem.objectName, "notlarEkrani")   // üstteki ekran kapanmaz
        verify(ekran.guncellendi)
        ekran.yerImiDegistir()
        compare(ekran.okuyucu.yerImi, "")
        compare(Bildirim.metin, "Kitap güncellendi; yeniden aç.")   // yazılmadığı söylenir
        Bildirim.acik = false
        Gezgin.geri()
        tryCompare(Bildirim, "metin", "Kitap güncellendi; yeniden aç.", 5000)
        tryVerify(() => !yigin.busy && yigin.currentItem.objectName === "kutuphaneEkrani", 5000)
    }

    // NotDuzenleyici'nin taslak kipi (A2 T9 m3 + Android m4 eşi; birleşmeden beri bileşen düzeyinde): taslakla açılan
    // düzenleyicide "Taslağı at" alanı boşaltır, "Taslak atıldı." ve "Geri al" çıkar, odak alana döner, silme sorulmaz;
    // Geri al metni geri koyar. Atma ve geri alma çağırana bildirilir (taslak hemen silinir / geri yazılır). Taslaksız ya
    // da salt okunur düzenleyicide düğme yok.
    function test_taslagi_at_geri_al() {
        const ekran = okumaAc()
        const nd = Qt.createQmlObject("import KelamOkur; NotDuzenleyici {}", ekran)
        let atilan = 0
        const geriAlinan = []
        nd.taslakAtildi.connect(() => ++atilan)
        nd.taslakGeriAlindi.connect((m) => geriAlinan.push(m))
        nd.ac("Işık gibi kalın söz", "Eski taslak", "", false, true)
        tryVerify(() => nd.opened)
        const alan = findChild(nd.contentItem, "defterNotAlani")
        const at = findChild(nd.contentItem, "notTaslagiAt")
        const atildi = findChild(nd.contentItem, "notTaslakAtildi")
        compare(alan.text, "Eski taslak")
        verify(at.visible)
        compare(at.text, KitapVekili.metinler.TASLAGI_AT)
        verify(!atildi.visible)
        mouseClick(at)
        compare(alan.text, "")
        compare(atilan, 1)   // çağıran taslağı hemen siler
        verify(!at.visible)
        verify(atildi.visible)
        compare(findChild(nd.contentItem, "notTaslakAtildiMetni").text, KitapVekili.metinler.TASLAK_ATILDI)
        verify(alan.activeFocus)
        wait(800)
        verify(!findChild(nd.contentItem, "silmeSorusu").visible)   // kaydı olmayan taslak: silme sorulmaz
        const geri = findChild(nd.contentItem, "notTaslakGeriAl")
        compare(geri.text, KitapVekili.metinler.GERI_AL)
        mouseClick(geri)
        compare(alan.text, "Eski taslak")
        compare(geriAlinan, ["Eski taslak"])   // Geri al geri yazdırır
        verify(at.visible && !atildi.visible)
        verify(alan.activeFocus)
        nd.close()
        tryVerify(() => !nd.visible)
        // Taslaksız düzenleyicide düğme yok; salt okunurda taslak kipi açılmaz.
        nd.ac("alıntı", "", "")
        tryVerify(() => nd.opened)
        verify(!at.visible)
        verify(!atildi.visible)
        nd.close()
        tryVerify(() => !nd.visible)
        nd.ac("alıntı", "Salt okunur", "", true, true)
        tryVerify(() => nd.opened)
        verify(!nd.taslakla)
        verify(!at.visible)
        nd.close()
        tryVerify(() => !nd.visible)
        nd.destroy()
    }

    // At + yeni metin + Kaydet: yeni metin kaydedilir (çağıran eski taslağı zaten silmişti).
    function test_taslagi_atip_yeni_not() {
        const ekran = okumaAc()
        const nd = Qt.createQmlObject("import KelamOkur; NotDuzenleyici {}", ekran)
        const kaydedilen = []
        nd.kaydet.connect((m, a) => kaydedilen.push([m, a]))
        nd.ac("Işık gibi kalın söz", "Eski taslak", "", false, true)
        tryVerify(() => nd.opened)
        mouseClick(findChild(nd.contentItem, "notTaslagiAt"))
        findChild(nd.contentItem, "defterNotAlani").text = "Yeni not"
        mouseClick(findChild(nd.contentItem, "notKaydet"))
        tryVerify(() => !nd.visible)
        compare(kaydedilen, [["Yeni not", ""]])
        nd.destroy()
    }

    // R14 uçtan uca (m3): bu cihazdaki paket değişir, servisin denetimi metni tutmayan kopyayı siler → servis → vekil
    // (nesil süzgeci) → okuma ekranı: KITAP_GUNCELLENDI, kütüphane, vurgu kaydı durur.
    function test_acik_kitap_guncellenince_uctan_uca() {
        const ekran = resimliAc()
        kalinSozuVurgula(ekran)
        compare(Sinama.isaretler(resimli).length, 1)
        Bildirim.acik = false
        verify(Sinama.kitaplarimPaketiDegisti(resimli, "Tablodan", "Tabloden"))
        tryCompare(yigin, "depth", 1, 5000)
        compare(Bildirim.metin, "Kitap güncellendi; yeniden aç.")
        tryVerify(() => !yigin.busy)
        compare(yigin.currentItem.objectName, "kutuphaneEkrani")
        compare(Sinama.isaretler(resimli).length, 1)
    }

    // Izgara tablonun hücresindeki kelime Lügat'ı açar.
    function test_tablo_hucresinde_lugat() {
        const ekran = resimliAc()
        bolumeGit(ekran, 2)
        const sayfa = findChild(ekran, "tekSayfa")
        const k = kelimeYeri(sayfa, "ışık")
        verify(k, "ışık bulunamadı")
        gorunurYap(ekran, k.y)
        mouseClick(sayfa, k.x, k.y)
        tryVerify(() => ekran.lugat.acik)
        compare(ekran.lugat.kelime, "ışık")
    }

    // İki hücreyi kapsayan sürükleme + Vurgula: kaydın aralığı iki hücreyi kapsar, vurgu iki hücrede de çizilir.
    function test_tablo_hucreleri_arasi_vurgu() {
        const ekran = resimliAc()
        bolumeGit(ekran, 2)
        const sayfa = findChild(ekran, "tekSayfa")
        const a = kelimeYeri(sayfa, "güneş")
        const b = kelimeYeri(sayfa, "ışık")
        verify(a && b && b.sol > a.sag, "hücreler bulunamadı")
        gorunurYap(ekran, Math.min(a.y, b.y))
        mousePress(sayfa, a.sol, a.y)
        mouseMove(sayfa, a.sol + 6, a.y, -1, Qt.LeftButton)
        mouseMove(sayfa, b.sag, b.y, -1, Qt.LeftButton)
        mouseRelease(sayfa, b.sag, b.y)
        const cubuk = findChild(ekran, "secimCubugu")
        verify(cubuk.acik)
        for (const ad of ["cubukIcerigi", "renkNoktalari", "cubukDugmeleri"])
            tryVerify(() => !isPolishScheduled(findChild(cubuk, ad)))
        const sira = findChild(cubuk, "cubukDugmeleri")
        let vurgula = null
        for (let i = 0; i < sira.children.length; ++i)
            if (sira.children[i].visible && sira.children[i].text === "Vurgula")
                vurgula = sira.children[i]
        mouseClick(vurgula)   // tek basış: renk kendiliğinden (Görev 9b)
        tryCompare(Sinama.isaretler(resimli), "length", 1)
        const secili = Sinama.isaretler(resimli)[0].secili
        verify(secili.indexOf("güneş") >= 0 && secili.indexOf("ışık") >= 0, secili)
        tryVerify(() => sayfa.isaretAt(Qt.point(a.x, a.y)).anahtar !== undefined)
        const anahtar = sayfa.isaretAt(Qt.point(a.x, a.y)).anahtar
        compare(sayfa.isaretAt(Qt.point(b.x, b.y)).anahtar, anahtar)
    }

    // R14: açık kitabın paketi değişti → KITAP_GUNCELLENDI, kütüphaneye dönülür, vurgu kaydı durur. Başka kitabınki
    // okumayı etkilemez.
    function test_acik_kitap_guncellenince() {
        const ekran = resimliAc()
        kalinSozuVurgula(ekran)
        compare(Sinama.isaretler(resimli).length, 1)
        Bildirim.acik = false
        KitapVekili.kitapGuncellendi("u-435a4425b1fe4c9fa0a42dd99a1a8b20")
        wait(50)
        verify(!Bildirim.acik)
        compare(yigin.depth, 2)
        KitapVekili.kitapGuncellendi(resimli)
        verify(Bildirim.acik)
        compare(Bildirim.metin, "Kitap güncellendi; yeniden aç.")
        tryCompare(yigin, "depth", 1)
        tryVerify(() => !yigin.busy)
        compare(yigin.currentItem.objectName, "kutuphaneEkrani")
        compare(Sinama.isaretler(resimli).length, 1)
    }

    // ---- PDF kitap (kitap ekleme Aşama 3 Görev 14; pdf fikstürü: kismi = 1. ve 3. bölüm hazır, 2. ve 4. bekliyor) ----
    readonly property string pdfKitabi: "u-2d011e5ceabbfd3e957e505227f3a535"
    readonly property string taranmisKitap: "u-2dae48907107d6bc4d2ee0614e7de53e"

    // PDF fikstürü ("kismi" | "tam" | "taranmis") kütüphanenin üstünde açılır.
    function pdfAc(agac) {
        const kimlik = Sinama.kitaplarimPdfTohumla(agac, agac === "kismi" ? "donusturuluyor" : "hazir")
        verify(kimlik.length > 0, agac)
        Gezgin.kok("Kutuphane")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kutuphaneEkrani", 5000)
        Gezgin.ac("Okuma", { kitap: kimlik })
        tryVerify(() => yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir && findChild(ekran, "tekSayfa").dolu, 10000)
        tryVerify(() => !yigin.busy)
        compare(ekran.okuyucu.pdf, true)
        return ekran
    }
    // Görüntü alınmış gibi: önbelleğe konur ve vekilin sinyali yayılır (sınamada kitap servisi yok).
    function goruntuGelsin(kimlik, sayfa) {
        const adres = Sinama.sayfaGoruntusuKoy(kimlik, sayfa)
        verify(adres.length > 0)
        KitapVekili.sayfaGoruntusu(kimlik, sayfa, adres, "", false)
    }

    // Sayfa denetim işareti ("Bu sayfa aslıyla tam eşleşmedi") metne girmez; basınca Aslını göster paneli o işaretin
    // PDF sayfasıyla Lügat'ın yerinde açılır (Lügat açılmaz); el imleci, ipucu. Esc kapatır, odak ekrana döner.
    function test_kontrol_isaretine_basinca() {
        const ekran = pdfAc("kismi")
        const sayfa = findChild(ekran, "tekSayfa")
        const p = noktaBul(sayfa, (n) => n.tur === "asil")
        verify(p, "denetim işareti bulunamadı")
        compare(p.n.sayfa, 2)
        const panel = ekran.aslinaBak
        verify(panel && !panel.acik && !panel.visible)
        gorunurYap(ekran, p.y)
        mouseMove(sayfa, p.x, p.y)
        tryVerify(() => findChild(sayfa, "sayfaFaresi").cursorShape === Qt.PointingHandCursor)
        mouseClick(sayfa, p.x, p.y)
        tryVerify(() => panel.acik)
        verify(!ekran.lugat.acik)
        compare(panel.sayfa, 2)
        compare(panel.toplam, 12)
        compare(panel.kitap, pdfKitabi)
        compare(findChild(panel, "asilSayfaYazisi").text, "2 / 12")
        // Sınamada eşitleme yok: gerçek yol (kitap servisi, önbellekte yok) ESITLEME_GEREKLI der; görüntü gelince çizilir.
        Sinama.sayfaGoruntuleriniSil(pdfKitabi)
        tryCompare(panel, "durum", "hata", 5000)
        compare(findChild(panel, "asilHataMetni").text, KitapVekili.metinler.ESITLEME_GEREKLI)
        goruntuGelsin(pdfKitabi, 2)
        tryCompare(panel, "durum", "hazir", 5000)
        const resim = findChild(panel, "asilResmi")
        compare(resim.resimBoyutu, Qt.size(600, 840))
        verify(resim.visible && resim.height <= findChild(panel, "asilSahnesi").height + 1)
        // Erişilebilir adlar (A3-39).
        compare(findChild(panel, "asilOncekiDugmesi").Accessible.name, KitapVekili.metinler.ONCEKI_SAYFA)
        compare(findChild(panel, "asilSonrakiDugmesi").Accessible.name, KitapVekili.metinler.SONRAKI_SAYFA)
        compare(findChild(panel, "asilKapat").Accessible.name, KitapVekili.metinler.RESMI_KAPAT)
        // T14 m5: paneldeki öteki adlar da ortak sabitlerden (elle yazılmış Türkçe yok).
        verify(KitapVekili.metinler.SAYFA_SAYACI.length > 0 && KitapVekili.metinler.YAKINLASTIR.length > 0
               && KitapVekili.metinler.UZAKLASTIR.length > 0 && KitapVekili.metinler.SAYFA_YUKLENIYOR.length > 0)
        compare(findChild(panel, "asilSayfaYazisi").Accessible.name, KitapVekili.metinler.SAYFA_SAYACI.arg(2).arg(12))
        compare(findChild(panel, "asilYakinlastir").Accessible.name, KitapVekili.metinler.YAKINLASTIR)
        compare(findChild(panel, "asilUzaklastir").Accessible.name, KitapVekili.metinler.UZAKLASTIR)
        compare(findChild(panel, "asilYukleniyor").Accessible.name, KitapVekili.metinler.SAYFA_YUKLENIYOR)
        compare(findChild(panel, "asilResmi").Accessible.name,
                KitapVekili.metinler.ASLINI_GOSTER + ", " + KitapVekili.metinler.SAYFA_SAYACI.arg(2).arg(12))
        // Klavye: + yakınlaştırır, 0 sığdırır, → sonraki sayfa, ← önceki.
        keyClick(Qt.Key_Plus)
        verify(panel.olcek > 1)
        keyClick(Qt.Key_0)
        compare(panel.olcek, 1)
        keyClick(Qt.Key_Right)
        compare(panel.sayfa, 3)
        compare(findChild(panel, "asilSayfaYazisi").text, "3 / 12")
        verify(findChild(panel, "asilYukleniyor").visible || panel.durum === "hata")
        tryCompare(panel, "durum", "hata", 5000)
        goruntuGelsin(pdfKitabi, 2)   // eski sayfanın sonucu gösterileni değiştirmez
        compare(panel.durum, "hata")
        mouseClick(findChild(panel, "asilOncekiDugmesi"))
        compare(panel.sayfa, 2)
        tryCompare(panel, "durum", "hazir", 5000)   // önbellekten (servis)
        // Kelimeye basınca Lügat panelin yerini alır; işarete yeniden basınca panel Lügat'ın yerine.
        const k = kelimeYeri(sayfa, "bekçisi")
        verify(k)
        gorunurYap(ekran, k.y)
        mouseClick(sayfa, k.x, k.y)
        tryVerify(() => ekran.lugat.acik)
        tryVerify(() => !panel.acik)
        const p2 = noktaBul(sayfa, (n) => n.tur === "asil")
        gorunurYap(ekran, p2.y)
        mouseClick(sayfa, p2.x, p2.y)
        tryVerify(() => panel.acik)
        tryVerify(() => !ekran.lugat.acik)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.acik)
        tryVerify(() => ekran.activeFocus)
        compare(yigin.depth, 2)
    }

    // T14 m8: denetim işaretine klavyeyle (Tab) ve ekran okuyucuyla ulaşılır: düğme rolü, adı işaretin metni, açıklaması
    // ASLINI_GOSTER; Enter (ve erişilebilirlik basma eylemi) o PDF sayfasıyla paneli açar. Odaktayken sayfa çevrilirse
    // odak ekrana döner (klavye ölü kalmaz). Görünmeyen (kaydırılmış) işaret sekme sırasına girmez.
    function test_denetim_isaretine_klavyeyle() {
        const ekran = pdfAc("kismi")
        const sayfa = findChild(ekran, "tekSayfa")
        const panel = ekran.aslinaBak
        const p = noktaBul(sayfa, (n) => n.tur === "asil")
        verify(p)
        gorunurYap(ekran, p.y)
        let isaret = findChild(sayfa, "asilIsareti")
        verify(isaret, "işaretin odak öğesi yok")
        tryVerify(() => isaret.visible)
        compare(isaret.activeFocusOnTab, true)
        compare(isaret.Accessible.role, Accessible.Button)
        compare(isaret.Accessible.name, KitapVekili.metinler.SAYFA_KONTROL)
        compare(isaret.Accessible.description, KitapVekili.metinler.ASLINI_GOSTER)
        compare(isaret.kaynakSayfa, 2)
        // İşaret, sayfadaki isabet kutusunun üstünde.
        verify(isaret.x <= p.x && p.x <= isaret.x + isaret.width && isaret.y <= p.y && p.y <= isaret.y + isaret.height)
        ekran.forceActiveFocus()
        for (let i = 0; i < 40 && !isaret.activeFocus; ++i)
            keyClick(Qt.Key_Tab)
        verify(isaret.activeFocus, "Tab işarete ulaşmadı")
        verify(findChild(isaret, "asilIsaretiOdagi").visible)   // görünür odak halkası
        keyClick(Qt.Key_Return)
        tryVerify(() => panel.acik)
        compare(panel.sayfa, 2)
        verify(!ekran.lugat.acik)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.acik)
        tryVerify(() => ekran.activeFocus)
        // Odak işaretteyken sayfa değişirse odak ekrana döner; ok tuşları çalışmaya devam eder.
        isaret = findChild(sayfa, "asilIsareti")
        isaret.forceActiveFocus()
        verify(isaret.activeFocus)
        const bolum = ekran.okuyucu.bolum
        ekran.okuyucu.konumaGit(2, 0)
        tryVerify(() => ekran.okuyucu.hazir && ekran.okuyucu.bolum === 2, 10000)
        tryVerify(() => ekran.activeFocus, 5000)
        // Kaydırılıp görünümden çıkan işaret sekme sırasında değil.
        bolumeGit(ekran, bolum)
        ekran.okuyucu.kaydirmaAyarla(0)
        const q = noktaBul(sayfa, (n) => n.tur === "asil")
        verify(q)
        const gorunum = findChild(ekran, "tekGorunum")
        if (q.y > gorunum.height + 40) {
            wait(30)
            verify(!findChild(sayfa, "asilIsareti").visible)
        }
    }

    // Üst çubuktaki "Aslını göster" (masaüstünde bölüm menüsünün yerine): görünen yerin PDF sayfasıyla açılır; çift
    // sayfa çubuğunda da var. Yeniden basınca kapanır.
    function test_menuden_aslini_goster() {
        const ekran = pdfAc("kismi")
        const d = findChild(ekran, "asliniGosterDugmesi")
        verify(d && d.visible)
        compare(d.text, KitapVekili.metinler.ASLINI_GOSTER)
        compare(d.focusPolicy, Qt.TabFocus)
        mouseClick(d)
        tryVerify(() => ekran.aslinaBak.acik)
        compare(ekran.aslinaBak.sayfa, 1)   // 1. bölümün başı: "i" işareti, PDF sayfa 1
        mouseClick(d)
        tryVerify(() => !ekran.aslinaBak.acik)
        // 3. bölüm (Eski Yazı) PDF sayfa 7'den başlar.
        bolumeGit(ekran, 2)
        mouseClick(d)
        tryVerify(() => ekran.aslinaBak.acik)
        compare(ekran.aslinaBak.sayfa, ekran.okuyucu.gorunenKaynakSayfa())
        verify(ekran.aslinaBak.sayfa >= 7 && ekran.aslinaBak.sayfa <= 9, ekran.aslinaBak.sayfa)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !ekran.aslinaBak.acik)
        Ayarlar.ciftSayfa = true
        tryVerify(() => ekran.okuyucu.ciftSayfa && findChild(ekran, "ciftSayfa1").dolu, 10000)
        const cd = findChild(ekran, "ciftAsliniGosterDugmesi")
        verify(cd && cd.visible)
        mouseClick(cd)
        tryVerify(() => ekran.aslinaBak.acik)
        verify(ekran.aslinaBak.sayfa >= 7)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !ekran.aslinaBak.acik)
        Ayarlar.ciftSayfa = false
    }

    // EPUB'da (ve külliyatta) Aslını göster yok: düğme gizli, işaret yok.
    function test_epubda_aslini_goster_yok() {
        const ekran = resimliAc()
        compare(ekran.okuyucu.pdf, false)
        compare(ekran.okuyucu.pdfSayfaSayisi, 0)
        verify(!findChild(ekran, "asliniGosterDugmesi").visible)
        verify(!findChild(ekran, "ciftAsliniGosterDugmesi").visible)
        verify(!noktaBul(findChild(ekran, "tekSayfa"), (n) => n.tur === "asil"))
        ekran.asliniGoster(3)
        verify(!ekran.aslinaBak.acik)
        const kulliyat = okumaAc()
        compare(kulliyat.okuyucu.pdf, false)
        verify(!findChild(kulliyat, "asliniGosterDugmesi").visible)
    }

    // Görüntü alınamazsa neden ve "Yeniden dene" (A3-39): 404 → SAYFA_GORUNTUSU_YOK, ağ → SUNUCUYA_ULASILAMADI. Düğme
    // yalnız yeniden denemenin anlamlı olduğu hatada (A3 genel denetim M3, Android asilHataYenidenDenenir): 404,
    // geçersiz numara, WebP olmayan yanıt ve çözülemeyen dosyada yok.
    function test_asil_sayfa_yoksa() {
        const ekran = pdfAc("kismi")
        const panel = ekran.aslinaBak
        Sinama.sayfaGoruntuleriniSil(pdfKitabi)
        ekran.asliniGoster(4)
        tryVerify(() => panel.acik)
        tryCompare(panel, "opacity", 1)   // açılış canlandırması
        compare(panel.sayfa, 4)
        const metin = findChild(panel, "asilHataMetni")
        const dene = findChild(panel, "asilYenidenDene")
        tryCompare(metin, "text", KitapVekili.metinler.ESITLEME_GEREKLI, 5000)
        compare(panel.durum, "hata")
        verify(dene.visible)
        compare(dene.text, KitapVekili.metinler.YENIDEN_DENE)
        verify(!findChild(panel, "asilResmi").visible)
        verify(!findChild(panel, "asilYukleniyor").visible)
        KitapVekili.sayfaGoruntusu(pdfKitabi, 4, "", KitapVekili.metinler.SAYFA_GORUNTUSU_YOK, false)
        compare(metin.text, KitapVekili.metinler.SAYFA_GORUNTUSU_YOK)
        verify(!dene.visible)
        KitapVekili.sayfaGoruntusu(pdfKitabi, 4, "", KitapVekili.metinler.SUNUCUYA_ULASILAMADI, true)
        compare(metin.text, KitapVekili.metinler.SUNUCUYA_ULASILAMADI)
        verify(dene.visible)
        // Başka kitabın ya da sayfanın sonucu gösterileni değiştirmez.
        KitapVekili.sayfaGoruntusu(resimli, 4, "", KitapVekili.metinler.SAYFA_GORUNTUSU_YOK, false)
        compare(metin.text, KitapVekili.metinler.SUNUCUYA_ULASILAMADI)
        verify(dene.visible)
        // Yeniden dene yeniden ister (gerçek yol: eşitleme yok); görüntü gelince hata gider.
        mouseClick(dene)
        verify(metin.text !== KitapVekili.metinler.SUNUCUYA_ULASILAMADI)
        tryCompare(metin, "text", KitapVekili.metinler.ESITLEME_GEREKLI, 5000)
        goruntuGelsin(pdfKitabi, 4)
        tryCompare(panel, "durum", "hazir", 5000)
        verify(!dene.visible)
        // Çözülemeyen dosya: SAYFA_GORUNTUSU_YOK.
        keyClick(Qt.Key_Right)
        compare(panel.sayfa, 5)
        tryCompare(metin, "text", KitapVekili.metinler.ESITLEME_GEREKLI, 5000)
        KitapVekili.sayfaGoruntusu(pdfKitabi, 5, "file:///yok/olmayan.webp", "", false)
        tryCompare(panel, "durum", "hata", 5000)
        compare(metin.text, KitapVekili.metinler.SAYFA_GORUNTUSU_YOK)
        verify(!dene.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.acik)
    }

    // Bekleyen bölüm: metni yok, ortada başlık ve BOLUM_BEKLIYOR; gezinme olağan; konum yazılmaz (kitap kaydı
    // değişmez); yer imi eklenmez (A3-40); İçindekiler'de soluk ve "Bekleniyor".
    function test_bekleyen_bolum() {
        const ekran = pdfAc("kismi")
        const d = ekran.okuyucu
        const sayfa = findChild(ekran, "tekSayfa")
        verify(!findChild(ekran, "bekleyenBolum").visible)
        const yazim = createTemporaryObject(spyBileseni, sinama, { target: d })
        bolumeGit(ekran, 2)   // hazır 3. bölüme gidiş okurun gezintisidir: konum yazılır (400 ms)
        tryVerify(() => yazim.count > 0, 5000)
        wait(100)
        const once = JSON.stringify(Sinama.kitapKaydi(pdfKitabi))
        yazim.clear()
        bolumeGit(ekran, 1)
        compare(d.bekliyor, true)
        const katman = findChild(ekran, "bekleyenBolum")
        verify(katman.visible)
        compare(findChild(katman, "bekleyenYazi").text, KitapVekili.metinler.BOLUM_BEKLIYOR)
        compare(findChild(katman, "bekleyenBaslik").text, "Ölçüler ve Listeler")
        verify(katman.Accessible.name.indexOf(KitapVekili.metinler.BOLUM_BEKLIYOR) >= 0)
        // Okuma temasının renkleri (sepya dahil).
        verify(Qt.colorEqual(findChild(katman, "bekleyenYazi").color, ekran.palet.soluk))
        Ayarlar.okumaTemasi = 1
        verify(Qt.colorEqual(findChild(katman, "bekleyenYazi").color, ekran.palet.soluk))
        Ayarlar.okumaTemasi = -1
        // Yer imi: düğme soluk, basınca neden; eklenmez.
        const y = findChild(ekran, "yerImiDugmesi")
        compare(y.opacity, 0.45)
        Bildirim.acik = false
        mouseClick(y)
        compare(ekran.okuyucu.yerImi, "")
        compare(Bildirim.metin, KitapVekili.metinler.BOLUM_BEKLIYOR)
        keyClick(Qt.Key_D, Qt.ControlModifier)
        compare(ekran.okuyucu.yerImi, "")
        wait(700)   // konum yazma süresi geçti: yazılmadı, kayıt değişmedi
        compare(yazim.count, 0)
        compare(JSON.stringify(Sinama.kitapKaydi(pdfKitabi)), once)
        // Gezinme: → sonraki bölüm (3., hazır), ← geri bekleyen.
        keyClick(Qt.Key_Right)
        tryVerify(() => d.bolum === 2 && d.hazir, 10000)
        compare(d.bekliyor, false)
        verify(!findChild(ekran, "bekleyenBolum").visible)
        tryVerify(() => yazim.count > 0, 5000)   // hazır bölüme geçiş yazılır
        yazim.clear()
        keyClick(Qt.Key_Left)
        tryVerify(() => d.bolum === 1 && d.hazir, 10000)
        verify(findChild(ekran, "bekleyenBolum").visible)
        wait(700)   // konum yazma süresi geçti
        tryVerify(() => Sinama.okuyucuBosta(d), 10000)
        compare(yazim.count, 0)   // bekleyene dönüş yazılmaz
        // İçindekiler: bekleyen satırlar soluk ve "Bekleniyor".
        ekran.icindekileriAc()
        tryVerify(() => yigin.currentItem.objectName === "icindekilerEkrani" && !yigin.busy, 5000)
        const liste = findChild(yigin.currentItem, "icindekilerListesi")
        verify(liste)
        let bekleyen = 0
        for (let i = 0; i < liste.count; ++i) {
            liste.positionViewAtIndex(i, ListView.Contain)
            const satir = liste.itemAtIndex(i)
            if (satir && satir.bekliyor) {
                ++bekleyen
                verify(findChild(satir, "bekleniyorIsareti").visible)
                verify(satir.Accessible.name.indexOf(KitapVekili.metinler.BOLUM_BEKLENIYOR_ISARETI) >= 0)
            }
        }
        compare(bekleyen, 2)
    }

    // Okurken paket büyür (paketBuyudu): kitap kapanmaz; açık hazır bölümde sayfa, kaydırma, seçim ve vurgu aynı kalır.
    // Bekleyen bölümdeyken o bölüm gelirse metni çizilir.
    function test_okurken_bolum_gelir() {
        let ekran = pdfAc("kismi")
        const sayfa = findChild(ekran, "tekSayfa")
        const a = kelimeYeri(sayfa, "eski")
        const b = kelimeYeri(sayfa, "bekçisi")
        verify(a && b && Math.abs(a.y - b.y) < 2, "eski bekçisi bulunamadı")
        // Vurgu.
        mousePress(sayfa, a.sol, a.y)
        mouseMove(sayfa, a.sol + 6, a.y, -1, Qt.LeftButton)
        mouseMove(sayfa, b.sag, b.y, -1, Qt.LeftButton)
        mouseRelease(sayfa, b.sag, b.y)
        const cubuk = findChild(ekran, "secimCubugu")
        verify(cubuk.acik)
        for (const ad of ["cubukIcerigi", "renkNoktalari", "cubukDugmeleri"])
            tryVerify(() => !isPolishScheduled(findChild(cubuk, ad)))
        const sira = findChild(cubuk, "cubukDugmeleri")
        for (let i = 0; i < sira.children.length; ++i)
            if (sira.children[i].visible && sira.children[i].text === "Vurgula") {
                mouseClick(sira.children[i])   // tek basış: renk kendiliğinden (anytype Görev 9b)
                break
            }
        tryCompare(Sinama.isaretler(pdfKitabi), "length", 1)
        tryVerify(() => !cubuk.visible)   // kapanan çubuk solarken (120 ms) altındaki sayfaya basış ona gider
        tryVerify(() => sayfa.isaretAt(Qt.point(a.x, a.y)).anahtar !== undefined)
        // Kaydırılmış görünüm ve açık seçim ("akşam"; kaydırma çubuğu kapatır: önce kaydırılır).
        ekran.okuyucu.kaydirmaAyarla(37)
        wait(30)
        const kayma = ekran.okuyucu.kaydirma
        const c = kelimeYeri(sayfa, "akşam")
        verify(c)
        mousePress(sayfa, c.sol, c.y)
        mouseMove(sayfa, c.sol + 6, c.y, -1, Qt.LeftButton)
        mouseMove(sayfa, c.sag, c.y, -1, Qt.LeftButton)
        mouseRelease(sayfa, c.sag, c.y)
        tryVerify(() => cubuk.acik)
        const secim = JSON.stringify(ekran.okuyucu.secim)
        verify(Object.keys(ekran.okuyucu.secim).length > 0, secim)
        const bolum = ekran.okuyucu.bolum
        const ekranSira = ekran.okuyucu.sira
        Bildirim.acik = false
        verify(Sinama.kitaplarimPdfBuyut())
        tryVerify(() => Sinama.okuyucuBosta(ekran.okuyucu), 10000)
        wait(100)
        compare(yigin.depth, 2)
        verify(yigin.currentItem === ekran)
        verify(!Bildirim.acik, Bildirim.metin)
        compare(ekran.okuyucu.bolum, bolum)
        compare(ekran.okuyucu.sira, ekranSira)
        compare(ekran.okuyucu.kaydirma, kayma)
        verify(cubuk.acik)
        compare(JSON.stringify(ekran.okuyucu.secim), secim)
        verify(sayfa.isaretAt(Qt.point(a.x, a.y)).anahtar !== undefined)
        // İçindekiler artık bekleyen göstermez; 2. bölüm metinli.
        for (const r of ekran.okuyucu.icindekiler)
            verify(r.bekliyor !== true, r.baslik)
        secimCubugu(ekran).kapat()
        bolumeGit(ekran, 1)
        compare(ekran.okuyucu.bekliyor, false)
        verify(!findChild(ekran, "bekleyenBolum").visible)
        tryVerify(() => kelimeYeri(sayfa, "Ölçüler") !== null, 5000)

        // Bekleyen bölümdeyken gelir: metni çizilir, kitap açık kalır.
        yigin.clear()
        ekran = pdfAc("kismi")
        bolumeGit(ekran, 1)
        verify(findChild(ekran, "bekleyenBolum").visible)
        verify(Sinama.kitaplarimPdfBuyut())
        tryVerify(() => !ekran.okuyucu.bekliyor && ekran.okuyucu.hazir, 10000)
        tryVerify(() => !findChild(ekran, "bekleyenBolum").visible)
        compare(ekran.okuyucu.bolum, 1)
        const yeni = findChild(ekran, "tekSayfa")
        tryVerify(() => kelimeYeri(yeni, "Ölçüler") !== null, 5000)
        compare(yigin.depth, 2)
    }
    function secimCubugu(ekran) { return findChild(ekran, "secimCubugu") }

    // Taranmış PDF: PDF_TARANMIS bandı bu cihazda bir kez; kapat düğmesiyle kapanır; yeniden açılınca gösterilmez.
    // Denetlenemedi işaretleri çizilmez (yalnız "Kontrol").
    function test_taranmis_uyarisi_bir_kez() {
        Sinama.taranmisUyarisiniSifirla(taranmisKitap)
        let ekran = pdfAc("taranmis")
        compare(ekran.okuyucu.taranmis, true)
        const bant = ekran.taranmisBandi
        tryVerify(() => bant.acik && bant.visible)
        compare(findChild(bant, "taranmisYazisi").text, KitapVekili.metinler.PDF_TARANMIS)
        compare(bant.Accessible.name, KitapVekili.metinler.PDF_TARANMIS)
        const kapat = findChild(bant, "taranmisKapat")
        compare(kapat.Accessible.name, KitapVekili.metinler.RESMI_KAPAT)
        verify(kapat.width >= 40 && bant.height >= 48)
        verify(Ayarlar.taranmisGosterildi(taranmisKitap))
        mouseClick(kapat)
        tryVerify(() => !bant.visible)
        // Denetlenemedi işareti çizilmez; kontrol işareti (sayfa 3) var.
        const s = findChild(ekran, "tekSayfa")
        const isaretler = []
        for (let y = 2; y < s.height; y += 5)
            for (let x = 2; x < s.width - 2; x += 5) {
                const n = s.noktadaki(Qt.point(x, y))
                if (n.tur === "asil" && isaretler.indexOf(n.sayfa) < 0)
                    isaretler.push(n.sayfa)
            }
        compare(isaretler, [3])
        // Yeniden açılış: gösterilmez.
        yigin.clear()
        ekran = pdfAc("taranmis")
        wait(300)
        verify(!ekran.taranmisBandi.acik)
        // Taranmamış PDF'te hiç yok.
        yigin.clear()
        ekran = pdfAc("kismi")
        compare(ekran.okuyucu.taranmis, false)
        wait(200)
        verify(!ekran.taranmisBandi.acik)
    }

    // İnceleme 5: üst çubuk, Aa ve alt satır düğmeleri tıklamayla odak almaz; ok tuşları ve Boşluk sayfa çevirmeye
    // devam eder.
    function test_dugmeler_odagi_almaz() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        mouseClick(findChild(ekran, "aaDugmesi"))
        const panel = findChild(ekran, "aaPaneli")
        tryVerify(() => panel.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
        compare(findChild(ekran, "aaDugmesi").activeFocus, false)
        keyClick(Qt.Key_Right)
        compare(d.sira, 1)
        mouseClick(findChild(ekran, "tekSonrakiDugmesi"))
        compare(d.sira, 2)
        compare(findChild(ekran, "tekSonrakiDugmesi").activeFocus, false)
        keyClick(Qt.Key_Left)
        compare(d.sira, 1)
        Ayarlar.ciftSayfa = true
        tryVerify(() => d.ciftSayfa && findChild(ekran, "ciftSayfa1").dolu, 10000)
        const s = d.sira
        mouseClick(findChild(ekran, "sonrakiDugmesi"))
        compare(d.sira, s + 2)
        compare(findChild(ekran, "sonrakiDugmesi").activeFocus, false)
        keyClick(Qt.Key_Space)
        compare(d.sira, s + 4)   // Boşluk düğmeye basmadı, sayfayı çevirdi (bir kez)
        const k = findChild(ekran, "sayfaKaydirici")
        mouseClick(k, k.width / 2, k.height / 2)
        compare(k.activeFocus, false)
        verify(ekran.activeFocus)
        for (const ad of ["geriDugmesi", "icindekilerDugmesi", "aaDugmesi", "yerImiDugmesi", "sayfaNotuDugmesi",
                          "oncekiDugmesi", "sonrakiDugmesi",
                          "tekSayfaDugmesi", "ciftSayfaDugmesi", "tekOncekiDugmesi", "tekSonrakiDugmesi"]) {
            const o = findChild(ekran, ad)
            verify(o, ad)
            compare(o.focusPolicy, Qt.TabFocus, ad)
        }
    }

    // Sabit satır ölçüsü: kâğıt = min(pencere − 56, ölçü + 168), yan boşluk = sınırla((kâğıt − ölçü) / 2, 28, 84), metin =
    // min(ölçü, kâğıt − 56). Pencere büyüyünce kâğıt büyümez. Dar / Normal / Geniş: 560 / 660 / 780.
    function test_tek_sayfa_genisligi() {
        const ekran = okumaAc()
        const kagit = findChild(ekran, "kagit")
        const sayfa = findChild(ekran, "tekSayfa")
        const gorunum = findChild(ekran, "tekGorunum")
        yigin.anchors.fill = undefined
        try {
            for (const [w, h, kg, metin, x] of [[1920, 1080, 828, 660, 546], [1440, 900, 828, 660, 306],
                                                [1000, 800, 828, 660, 86], [860, 800, 804, 660, 28],
                                                [700, 700, 644, 588, 28]]) {
                yigin.width = w
                yigin.height = h
                tryCompare(kagit, "width", kg)
                compare(sayfa.width, metin, w + " metin")
                compare(kagit.x, x, w + " x")
                compare(gorunum.x, (kg - metin) / 2, w + " yan boşluk")
                // P9: üst ve alt iç boşluk pencere yüksekliğiyle.
                compare(gorunum.y, Math.round(Math.max(40, Math.min(76, 0.085 * h))))
                compare(kagit.height - gorunum.y - gorunum.height, Math.round(Math.max(56, Math.min(92, 0.10 * h))))
                // Ekrandaki oklar kâğıdın iki yanında, sığdıkları yerde.
                compare(findChild(ekran, "tekSonrakiDugmesi").visible, x >= 44 + 28)
            }
            yigin.width = 1440
            yigin.height = 900
            for (const [secim, kg, metin] of [[0, 728, 560], [2, 948, 780], [1, 828, 660]]) {
                Ayarlar.sayfaGenisligi = secim
                tryCompare(kagit, "width", kg)
                compare(sayfa.width, metin)
                compare(kagit.x, Math.round((1440 - kg) / 2))
            }
            // Geniş ölçü, kâğıda tek sayıda piksel artan pencerelerde de eksilmez (961–1003 px'te 779 oluyordu).
            Ayarlar.sayfaGenisligi = 2
            for (const w of [960, 961, 975, 1001, 1003, 1004]) {
                yigin.width = w
                tryCompare(kagit, "width", Math.min(w - 56, 948))
                compare(gorunum.width, 780, w)
            }
            Ayarlar.sayfaGenisligi = 1
            yigin.width = 1440
            tryCompare(kagit, "width", 828)
            // Yalnız yükseklik değişince yeniden dizgi yok (yalnız genişlik dizgiye girer).
            tryVerify(() => Sinama.okuyucuBosta(ekran.okuyucu), 60000)
            const dizme = Sinama.toplamDizmeSayaci()
            yigin.height = 760
            tryVerify(() => gorunum.height < 500)
            wait(400)
            verify(Sinama.okuyucuBosta(ekran.okuyucu))
            compare(Sinama.toplamDizmeSayaci(), dizme)
        } finally {
            yigin.anchors.fill = sinama
        }
    }

    // ---- Okuma alanının eni (tasarım 2027-01-01-okuma-alani §2) ----

    // Ekran boyu; fareli sınamada pencere de büyür (`pencereyle`), yoksa yalnız ekran.
    function boyutla(w, h, pencereyle) {
        if (pencereyle) {
            sinama.width = w
            sinama.height = h
        }
        yigin.anchors.fill = undefined
        yigin.width = w
        yigin.height = h
        tryCompare(yigin.currentItem, "width", w)
        waitForRendering(yigin.currentItem)
    }
    // Yeniden dizgi, ön yükleme ve sayfa sayımı bitti; toplam dizgi sayacı.
    function durulsun(ekran) {
        wait(200)   // bekleyen dizgi saati (150 ms)
        tryVerify(() => Sinama.okuyucuBosta(ekran.okuyucu) && ekran.okuyucu.sayimBitti, 60000)
        return Sinama.toplamDizmeSayaci()
    }
    // Kitabın ortasında, görünümden uzun bir basılı sayfada kaydırılmış.
    function ortayaGit(ekran) {
        const d = ekran.okuyucu
        d.konumaGit(3, 0)
        tryVerify(() => d.bolum === 3 && Sinama.okuyucuBosta(d), 60000)
        for (let i = 0; i < 30 && d.icerikYuksekligi < d.gorunumYuksekligi + 300; ++i)
            d.sonraki()
        verify(d.icerikYuksekligi >= d.gorunumYuksekligi + 300)
        d.satirKaydir(4)
        durulsun(ekran)
        verify(d.kaydirma > 0 && !d.sonda)
    }
    // Sayfada bir kelimeye basar: Lügat açılır (bu sınamada sunucu yok, panel "ulaşılamadı" der).
    function lugatAc(ekran) {
        const sayfa = findChild(ekran, ekran.cift ? "ciftSayfa0" : "tekSayfa")
        const ust = ekran.cift ? 0 : ekran.okuyucu.kaydirma
        let k = null
        for (let y = ust + 120; y < ust + 400 && !k; y += 8)
            for (let x = 40; x < 400 && !k; x += 10) {
                const t = sayfa.kelimeAt(Qt.point(x, y))
                if (t.kelime && t.kelime.length > 3)
                    k = t.sinir
            }
        verify(k, "kelime yok")
        mouseClick(sayfa, k.x + k.width / 2, k.y + k.height / 2)
        tryVerify(() => ekran.lugat.acik)
        tryCompare(findChild(ekran, "lugatPaneli"), "opacity", 1)
        wait(260)   // kâğıdın kayması
    }
    function lugatKapat(ekran) {
        keyClick(Qt.Key_Escape)
        tryVerify(() => !findChild(ekran, "lugatPaneli").visible)
        wait(260)
    }
    function defterDegistir(ekran) {
        ekran.defteriDegistir()
        tryCompare(findChild(ekran, "defterPaneli"), "opacity", ekran.defterAcik ? 1 : 0)
        wait(260)
    }
    function tutamak(ekran, yan) { return findChild(ekran, yan === "sol" ? "genislikTutamagiSol" : "genislikTutamagiSag") }
    // Tutamağa basıp yatayda dx oynatır, bırakmaz. Dönen: bırakma işlevi.
    function surukle(ekran, yan, dx) {
        wait(Application.styleHints.mouseDoubleClickInterval + 20)   // önceki basışla çift tık sayılmasın
        const t = tutamak(ekran, yan)
        verify(t.visible && t.acik)
        const p = t.mapToItem(sinama, 6, 220)
        mousePress(sinama, p.x, p.y)
        mouseMove(sinama, p.x + dx / 2, p.y)
        mouseMove(sinama, p.x + dx, p.y)
        return () => mouseRelease(sinama, p.x + dx, p.y)
    }

    // Otomatik / Tam / kendi genişliğin: tasarım §2.1'in iki tablosu (Lora 19).
    function test_genislik_secenekleri() {
        Ayarlar.punto = 19
        Ayarlar.kitapYazisi = 2
        const ekran = okumaAc()
        const kagit = findChild(ekran, "kagit"), gorunum = findChild(ekran, "tekGorunum"), sayfa = findChild(ekran, "tekSayfa")
        //         pencere, metin: Otomatik, Tam, 1000
        for (const [w, otomatik, tam, kendi] of [[1000, 660, 780, 780], [1366, 660, 1054, 1000], [1600, 800, 1288, 1000],
                                                 [1920, 800, 1600, 1000], [2560, 900, 1600, 1000], [3440, 900, 1600, 1000]]) {
            boyutla(w, 900)
            for (const [g, metin] of [[0, otomatik], [-1, tam], [1000, kendi]]) {
                Ayarlar.metinGenisligi = g
                const ad = w + " / " + g
                compare(gorunum.width, metin, ad)
                compare(sayfa.width, metin, ad)
                const kg = Math.min(w - 56, metin + 168)
                compare(kagit.width, kg, ad)
                compare(kagit.x, Math.round((w - kg) / 2), ad)
                compare(ekran.gorunenOlcu, metin, ad)
                // İki yandaki oklara Tam'da da yer kalır (1092 px ve üstünde).
                compare(findChild(ekran, "tekSonrakiDugmesi").visible, w >= 1092 || metin === 660, ad)
            }
        }
        // Yazı büyüyünce Otomatik orantılı genişler, küçülünce 660'ta durur.
        boyutla(1920, 900)
        Ayarlar.metinGenisligi = 0
        for (const [punto, metin] of [[27, 1137], [15, 660], [19, 800]]) {
            Ayarlar.punto = punto
            compare(gorunum.width, metin, punto)
        }
        Ayarlar.ciftSayfa = true
        const kitap = findChild(ekran, "kitapPaneli"), sol = findChild(ekran, "ciftSayfa0")
        for (const [w, otomatik, tam, kendi] of [[1366, 549, 549, 549], [1600, 666, 666, 666], [1920, 800, 826, 826],
                                                 [2560, 900, 1146, 1000], [3440, 900, 1586, 1000]]) {
            boyutla(w, 900)
            tryCompare(ekran, "cift", true)
            for (const [g, metin] of [[0, otomatik], [-1, tam], [1000, kendi]]) {
                Ayarlar.metinGenisligi = g
                const ad = "çift " + w + " / " + g
                compare(sol.width, metin, ad)
                compare(kitap.width, 2 * (metin + 105) + 2, ad)
                compare(kitap.x, Math.round((w - kitap.width) / 2), ad)
                compare(ekran.gorunenOlcu, metin, ad)
            }
        }
    }

    // Otomatik genişlikte yan panelin yeri ayrılmıştır: Lügat ve Defter açılıp kapanınca metin yeniden dizilmez.
    function test_otomatik_panelde_dizilmez_data() { return [{ tag: "1600", w: 1600 }, { tag: "1920", w: 1920 }] }
    function test_otomatik_panelde_dizilmez(veri) {
        Ayarlar.metinGenisligi = 0
        const ekran = okumaAc()
        boyutla(veri.w, 900, true)
        ortayaGit(ekran)
        const kagit = findChild(ekran, "kagit"), gorunum = findChild(ekran, "tekGorunum")
        const en = gorunum.width, kaydirma = ekran.okuyucu.kaydirma
        verify(en > 780)
        const dizme = durulsun(ekran)
        for (const [ac, kapat] of [[lugatAc, lugatKapat], [defterDegistir, defterDegistir]]) {
            ac(ekran)
            verify(ekran.panelAcik)
            compare(gorunum.width, en)
            verify(kagit.x + gorunum.x + gorunum.width + 24 <= ekran.lugatX)
            verify(kagit.x + kagit.width + 24 <= ekran.lugatX)
            compare(durulsun(ekran), dizme)
            kapat(ekran)
            verify(!ekran.panelAcik)
            compare(durulsun(ekran), dizme)
        }
        compare(ekran.okuyucu.kaydirma, kaydirma)
    }

    // Tam genişlikte panel açılınca metin kalan alana dizilir, panelin altında kalmaz; kapanınca aynı en ve aynı satır.
    function test_tam_panelle_data() { return [{ tag: "1366", w: 1366 }, { tag: "1920", w: 1920 }] }
    function test_tam_panelle(veri) {
        Ayarlar.metinGenisligi = -1
        const ekran = okumaAc()
        boyutla(veri.w, 760, true)
        ortayaGit(ekran)
        const d = ekran.okuyucu
        const kagit = findChild(ekran, "kagit"), gorunum = findChild(ekran, "tekGorunum"), sayfa = findChild(ekran, "tekSayfa")
        const en = gorunum.width
        compare(en, veri.w === 1366 ? 1054 : 1600)
        const satir = Sinama.ustSatirHami(d), no = d.basiliNo
        for (const [ac, kapat] of [[lugatAc, lugatKapat], [defterDegistir, defterDegistir]]) {
            ac(ekran)
            durulsun(ekran)
            verify(gorunum.width < en)
            verify(kagit.x + gorunum.x + gorunum.width <= ekran.lugatX - 24, kagit.x + " " + gorunum.width)
            verify(kagit.x + kagit.width <= ekran.lugatX - 24)
            fuzzyCompare(gorunum.x, kagit.width - gorunum.x - gorunum.width, 1, "metin kâğıdın ortasında")
            verify(sayfa.uyumlu && sayfa.width === gorunum.width)
            compare(d.basiliNo, no)
            verify(!tutamak(ekran, "sag").visible && !tutamak(ekran, "sol").visible)
            kapat(ekran)
            durulsun(ekran)
            compare(gorunum.width, en)
            compare(d.basiliNo, no)
            compare(Sinama.ustSatirHami(d), satir)
        }
        compare(Ayarlar.metinGenisligi, -1)
    }

    // Art arda genişlik değişimi okunan yeri kaydırmaz; konum, vurgu, not ve yer imi yazılmaz, yerinde kalır.
    function test_ust_uste_genislik_yeri_kaydirmaz_data() { return [{ tag: "tek", cift: false }, { tag: "çift", cift: true }] }
    function test_ust_uste_genislik_yeri_kaydirmaz(veri) {
        const ekran = okumaAc()
        boyutla(1920, 760)
        ortayaGit(ekran)
        const d = ekran.okuyucu
        const bas = Sinama.ustSatirHami(d)
        verify(Sinama.isaretYaz(sozler, 3, bas + 20, bas + 60, "highlight", "").length > 0)
        verify(Sinama.isaretYaz(sozler, 3, bas + 80, bas + 120, "highlight", "Bir not").length > 0)
        ekran.yerImiDegistir()
        tryVerify(() => d.yerImi.length > 0)
        if (veri.cift) {
            Ayarlar.ciftSayfa = true
            tryVerify(() => d.ciftSayfa)
        }
        durulsun(ekran)
        wait(600)   // kaydırmanın konumu yazılsın (400 ms)
        const isaretler = () => JSON.stringify(Sinama.isaretler(sozler).map(i => [i.anahtar, i.tur, i.bolum, i.bas, i.son, i.not])
                                                                       .sort())
        compare(Sinama.isaretler(sozler).length, 2)   // yer imi ayrı: d.yerImi
        const once = [Sinama.ustSatirHami(d), d.basiliNo, d.ilerleme, d.yerImi, isaretler()]
        const yazim = createTemporaryObject(spyBileseni, sinama, { target: d })
        for (let tur = 0; tur < 2; ++tur)
            for (const g of [560, -1, 1000, 0, 660]) {
                Ayarlar.metinGenisligi = g
                durulsun(ekran)
                compare(d.basiliNo, once[1], g)
                compare(d.ilerleme, once[2], g)
            }
        wait(600)
        compare([Sinama.ustSatirHami(d), d.basiliNo, d.ilerleme, d.yerImi, isaretler()], once)
        compare(yazim.count, 0)
    }

    // Kaydırma ya da sayfa çevirme daha yazılmadan (400 ms) genişlik değişirse yazılan konum okurun bıraktığı yerdir.
    function test_yazilmamis_konum_genislikle_kaymaz_data() {
        return [{ tag: "tek", cift: false }, { tag: "çift", cift: true }]
    }
    function test_yazilmamis_konum_genislikle_kaymaz(veri) {
        Ayarlar.ciftSayfa = veri.cift
        const ekran = okumaAc()
        boyutla(1920, 760)
        const d = ekran.okuyucu
        if (veri.cift) {
            tryVerify(() => d.ciftSayfa)
            d.konumaGit(3, 0)
            tryVerify(() => d.bolum === 3)
            d.sonraki()
        } else {
            ortayaGit(ekran)
        }
        durulsun(ekran)
        const ileri = () => veri.cift ? d.sonraki() : d.satirKaydir(3)
        const geri = () => veri.cift ? d.onceki() : d.satirKaydir(-3)
        const kayit = () => JSON.stringify(Sinama.kitapKaydi(sozler))
        // Genişlik değişmeden yazılan konum ve ilerleme.
        ileri()
        wait(600)
        const beklenen = kayit()
        geri()
        wait(600)
        verify(kayit() !== beklenen)
        const yazim = createTemporaryObject(spyBileseni, sinama, { target: d })
        ileri()
        for (const tus of [Qt.Key_Right, Qt.Key_Right, Qt.Key_0, Qt.Key_Left])
            keyClick(tus, Qt.ControlModifier)
        durulsun(ekran)
        Ayarlar.metinGenisligi = -1
        wait(600)
        durulsun(ekran)
        compare(yazim.count, 1)
        compare(kayit(), beklenen)
        // Okur dokunmadan kapatınca da aynı.
        d.kapat()
        wait(100)
        compare(kayit(), beklenen)
    }

    // Kenardan sürükleme: sürerken metin ve ayar yerinde, kılavuz ve balon görünür; bırakınca bir kez dizilir, okunan satır kalır.
    function test_kenardan_surukle_data() {
        return [{ tag: "sağ", yan: "sag", dx: 70, olcu: 800, ayar: 800 }, { tag: "sol", yan: "sol", dx: -70, olcu: 800, ayar: 800 },
                { tag: "sağ daralt", yan: "sag", dx: -30, olcu: 600, ayar: 600 },
                { tag: "Geniş'e oturur", yan: "sag", dx: 57, olcu: 780, ayar: 780 },
                { tag: "sona: Tam", yan: "sol", dx: -280, olcu: 1128, ayar: -1 }]
    }
    function test_kenardan_surukle(veri) {
        const ekran = okumaAc()
        waitForRendering(ekran)
        ortayaGit(ekran)
        const d = ekran.okuyucu
        const gorunum = findChild(ekran, "tekGorunum"), kagit = findChild(ekran, "kagit")
        const onizleme = findChild(ekran, "genislikOnizleme")
        // Aynı geçişin bilinen dizgi sayısı (ayardan).
        let dizme = durulsun(ekran)
        Ayarlar.metinGenisligi = veri.ayar
        const birDizgi = durulsun(ekran) - dizme
        verify(birDizgi > 0)
        Ayarlar.metinGenisligi = 660
        dizme = durulsun(ekran)
        const satir = Sinama.ustSatirHami(d), no = d.basiliNo
        const degisti = createTemporaryQmlObject("import QtTest; SignalSpy { signalName: 'degisti' }", sinama)
        degisti.target = Ayarlar
        verify(!onizleme.visible)
        const birak = surukle(ekran, veri.yan, veri.dx)
        verify(tutamak(ekran, veri.yan).suruyor)
        verify(onizleme.visible)
        wait(300)
        compare(gorunum.width, 660)
        compare(kagit.width, 828)
        compare(Ayarlar.metinGenisligi, 660)
        compare(degisti.count, 0)
        compare(Sinama.toplamDizmeSayaci(), dizme)   // sürerken dizgi yok
        const sag = findChild(onizleme, "kilavuzSag"), sol = findChild(onizleme, "kilavuzSol")
        compare(sag.mapToItem(ekran, sag.width / 2, 0).x, 720 + veri.olcu / 2 + 84)
        compare(sol.mapToItem(ekran, sol.width / 2, 0).x, 720 - veri.olcu / 2 - 84)
        compare(onizleme.metin, veri.olcu + " px · satırda ≈ " + OkumaOlculeri.satirHarfi(veri.olcu, 20, 0) + " harf")
        birak()
        verify(!onizleme.visible)
        compare(Ayarlar.metinGenisligi, veri.ayar)
        compare(degisti.count, 1)
        compare(gorunum.width, veri.olcu)
        compare(durulsun(ekran) - dizme, birDizgi)
        compare(d.basiliNo, no)
        verify(Sinama.ustSatirHami(d) <= satir && Sinama.ustSatirHami(d) > satir - 200, Sinama.ustSatirHami(d) + " / " + satir)
        verify(ekran.activeFocus)
        // Çift tık Otomatik'e döndürür (1440 px'te 660).
        wait(Application.styleHints.mouseDoubleClickInterval + 20)
        const p = tutamak(ekran, veri.yan).mapToItem(sinama, 6, 220)
        mouseDoubleClickSequence(sinama, p.x, p.y)
        compare(Ayarlar.metinGenisligi, 0)
        compare(gorunum.width, 660)
    }

    // Çift sayfada kitabın dış kenarları: kenar ölçüyle birlikte 1 px = 1 px gider; sona dayanmak Tam seçmez.
    function test_kenardan_surukle_cift() {
        Ayarlar.ciftSayfa = true
        const ekran = okumaAc()
        boyutla(1920, 900, true)
        tryCompare(ekran, "cift", true)
        durulsun(ekran)
        const d = ekran.okuyucu, sayfa = findChild(ekran, "ciftSayfa0"), kitap = findChild(ekran, "kitapPaneli")
        const onizleme = findChild(ekran, "genislikOnizleme")
        const ham = Sinama.ustSatirHami(d), no = d.basiliNo
        compare(sayfa.width, 660)
        compare(tutamak(ekran, "sag").x + 4, kitap.x + kitap.width)
        compare(tutamak(ekran, "sol").x + 8, kitap.x)
        for (const [yan, dx, olcu, ayar] of [["sag", 60, 720, 720], ["sol", -20, 740, 740], ["sol", -300, 826, 830], ["sag", -265, 560, 560]]) {
            const birak = surukle(ekran, yan, dx)
            const sag = findChild(onizleme, "kilavuzSag")
            verify(onizleme.visible)
            compare(sag.mapToItem(ekran, sag.width / 2, 0).x, 960 + olcu + 106, yan + dx)
            verify(Ayarlar.metinGenisligi !== ayar)
            birak()
            compare(Ayarlar.metinGenisligi, ayar)
            compare(sayfa.width, olcu)
            durulsun(ekran)
            compare(d.basiliNo, no)
            verify(Sinama.ustSatirHami(d) <= ham)
        }
    }

    // Tutamak dar pencerede ve panel, açılır pencere ya da seçim çubuğu açıkken yoktur; sürerken açılırsa sürükleme bırakılır.
    function test_tutamak_gizli() {
        const ekran = okumaAc()
        const gorunur = (bekle) => {
            for (const yan of ["sol", "sag"])
                tryCompare(tutamak(ekran, yan), "visible", bekle, 2000, yan)
        }
        for (const [w, var_] of [[1092, true], [1091, false], [1440, true]]) {
            boyutla(w, 900)
            gorunur(var_)
        }
        const t = tutamak(ekran, "sag"), kagit = findChild(ekran, "kagit")
        compare(t.x + 4, kagit.x + kagit.width)
        compare(tutamak(ekran, "sol").x + 8, kagit.x)
        compare(t.y, kagit.y)
        compare(t.height, kagit.height)
        lugatAc(ekran)
        gorunur(false)
        lugatKapat(ekran)
        gorunur(true)
        defterDegistir(ekran)
        gorunur(false)
        defterDegistir(ekran)
        gorunur(true)
        const panel = aaAc(ekran)
        gorunur(false)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
        gorunur(true)
        ekran.sozlukteAra()
        gorunur(false)
        keyClick(Qt.Key_Escape)
        gorunur(true)
        findChild(ekran, "secimCubugu").ac("secim", Qt.rect(500, 400, 80, 30), "")
        gorunur(false)
        findChild(ekran, "secimCubugu").kapat()
        gorunur(true)
        // Sürerken Defter açılır.
        const birak = surukle(ekran, "sag", 60)
        verify(t.suruyor && findChild(ekran, "genislikOnizleme").visible)
        ekran.defteriDegistir()
        verify(!t.suruyor && !findChild(ekran, "genislikOnizleme").visible)
        birak()
        compare(Ayarlar.metinGenisligi, 660)
        defterDegistir(ekran)
        // Çift sayfada 1468 px'ten dar pencerede yok.
        Ayarlar.ciftSayfa = true
        for (const [w, var_] of [[1467, false], [1468, true]]) {
            boyutla(w, 900)
            tryCompare(ekran, "cift", true)
            gorunur(var_)
        }
    }

    // Sürerken Esc yalnız sürüklemeyi bırakır: ekran kapanmaz, ayar yazılmaz.
    function test_surerken_esc() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.kok("Kutuphane")
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "kutuphaneEkrani", 5000)
        Gezgin.ac("Okuma", { kitap: sozler })
        tryVerify(() => yigin.currentItem.objectName === "okumaEkrani" && !yigin.busy, 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir, 10000)
        waitForRendering(ekran)
        const birak = surukle(ekran, "sag", 60)
        verify(tutamak(ekran, "sag").suruyor)
        keyClick(Qt.Key_Escape)
        verify(!tutamak(ekran, "sag").suruyor)
        verify(!findChild(ekran, "genislikOnizleme").visible)
        keyClick(Qt.Key_Escape)   // telaşla ikinci basış da kitaptan çıkarmaz
        birak()
        wait(50)
        compare(yigin.depth, 2)
        compare(Ayarlar.metinGenisligi, 660)
        compare(findChild(ekran, "kagit").width, 828)
        wait(450)
        keyClick(Qt.Key_Escape)
        tryCompare(yigin, "depth", 1)
    }

    // Aa panelinin kaydırıcısı sürerken kâğıtta aynı kılavuz görünür, metin yerinde durur.
    function test_kaydirici_onizlemesi() {
        const ekran = okumaAc()
        const panel = aaAc(ekran)
        compare(panel.alanGenisligi, 1440)
        compare(findChild(panel.contentItem, "genislikDegeri").text,
                "660 px · satırda ≈ " + OkumaOlculeri.satirHarfi(660, 20, 0) + " harf")
        const k = findChild(panel.contentItem, "genislikKaydirici"), onizleme = findChild(ekran, "genislikOnizleme")
        mousePress(k, k.width * 0.6, k.height / 2)
        mouseMove(k, k.width * 0.7, k.height / 2)
        verify(panel.olcuOnizleme > 660)
        verify(onizleme.visible)
        compare(onizleme.px, panel.olcuOnizleme)
        compare(findChild(ekran, "kagit").width, 828)
        const px = panel.olcuOnizleme
        mouseRelease(k, k.width * 0.7, k.height / 2)
        verify(!onizleme.visible)
        compare(findChild(ekran, "tekGorunum").width, px)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !panel.visible)
        // Dar pencerede yan boşluk 84'ten küçüktür: kılavuz kâğıdın gideceği kenardadır, pencerenin dışında değil.
        Ayarlar.metinGenisligi = 660
        boyutla(860, 800)
        const dar = aaAc(ekran)
        const s = findChild(dar.contentItem, "genislikKaydirici")
        dar.contentItem.contentY = Math.min(dar.contentItem.contentHeight - dar.contentItem.height, 260)
        waitForRendering(dar.contentItem)
        mousePress(s, s.width - 4, s.height / 2)
        verify(onizleme.visible)
        compare(onizleme.px, 748)
        const sag = findChild(onizleme, "kilavuzSag")
        compare(sag.mapToItem(ekran, sag.width / 2, 0).x, 430 + 402)
        mouseRelease(s, s.width - 4, s.height / 2)
        compare(findChild(ekran, "kagit").width, 804)
    }

    // Ctrl+→ / Ctrl+← 40 px, Ctrl+0 Otomatik; balon ekrandaki ölçüyü ya da nedeni söyler.
    function test_genislik_tuslari() {
        const ekran = okumaAc()
        const balon = findChild(ekran, "tusBalonu"), gorunum = findChild(ekran, "tekGorunum")
        const d = ekran.okuyucu, sira = d.sira
        const yazi = (px) => px + " px · satırda ≈ " + OkumaOlculeri.satirHarfi(px, 20, 0) + " harf"
        verify(!balon.visible)
        for (const [tus, ayar, px] of [[Qt.Key_Right, 700, 700], [Qt.Key_Right, 740, 740], [Qt.Key_Left, 700, 700],
                                       [Qt.Key_0, 0, 660], [Qt.Key_Left, 620, 620], [Qt.Key_Left, 580, 580], [Qt.Key_Left, 560, 560]]) {
            keyClick(tus, Qt.ControlModifier)
            compare(Ayarlar.metinGenisligi, ayar)
            compare(gorunum.width, px)
            verify(balon.visible)
            compare(balon.metin, yazi(px))
        }
        keyClick(Qt.Key_Left, Qt.ControlModifier)
        compare(Ayarlar.metinGenisligi, 560)
        compare(balon.metin, "560 px · en dar genişlik")
        Ayarlar.metinGenisligi = 1100
        keyClick(Qt.Key_Right, Qt.ControlModifier)
        compare(Ayarlar.metinGenisligi, -1)   // 1440'ta son: 1128 px
        compare(balon.metin, yazi(1128))
        keyClick(Qt.Key_Right, Qt.ControlModifier)
        compare(Ayarlar.metinGenisligi, -1)
        compare(balon.metin, "1128 px · pencereye sığan en geniş hâli")
        compare(d.sira, sira)   // sayfa çevrilmedi
        tryVerify(() => !balon.visible, 2500)   // 1,2 sn
        // Alt ve Meta ile (pencere yöneticisinin tuşları) bir şey olmaz.
        keyClick(Qt.Key_Left, Qt.ControlModifier | Qt.AltModifier)
        compare(Ayarlar.metinGenisligi, -1)
        // 1366 px'te çift sayfada ölçü pencerenindir: ayar değişmez, balon nedenini söyler.
        Ayarlar.metinGenisligi = 660
        Ayarlar.ciftSayfa = true
        boyutla(1366, 768)
        tryCompare(ekran, "cift", true)
        for (const tus of [Qt.Key_Right, Qt.Key_Left]) {
            keyClick(tus, Qt.ControlModifier)
            compare(Ayarlar.metinGenisligi, 660)
            compare(balon.metin, "Çift sayfada metin pencereye sığdığı kadar geniştir.")
        }
    }

    // T sıradaki koyu, Üst+T sıradaki açık arka plan; uçta durur (Gece'den Aydınlık'a sıçramaz).
    function test_tema_tuslari() {
        const ekran = okumaAc()
        const balon = findChild(ekran, "tusBalonu")
        compare(Ayarlar.okumaTemasi, -1)
        keyClick(Qt.Key_T, Qt.ShiftModifier)
        compare(Ayarlar.okumaTemasi, -1)   // zaten en açıkta: uygulamayı izlemeye devam eder
        compare(balon.metin, "Aydınlık")
        for (const [tema, ad] of [[1, "Sepya"], [4, "Adaçayı"], [5, "Kül"], [3, "Parşömen"], [2, "Karanlık"], [6, "Kestane"],
                                  [7, "Gece"], [7, "Gece"]]) {
            keyClick(Qt.Key_T)
            compare(Ayarlar.okumaTemasi, tema)
            compare(Tema.okumaTemasi, tema)
            compare(balon.metin, ad)
        }
        keyClick(Qt.Key_T, Qt.ShiftModifier)
        compare(Ayarlar.okumaTemasi, 6)
        // −1'de etkin temadan başlar: uygulama koyuyken Karanlık → Kestane.
        Ayarlar.okumaTemasi = -1
        Ayarlar.temaKipi = 1
        compare(Tema.okumaTemasi, 2)
        keyClick(Qt.Key_T)
        compare(Ayarlar.okumaTemasi, 6)
        keyClick(Qt.Key_T, Qt.ControlModifier)
        compare(Ayarlar.okumaTemasi, 6)
    }

    // Not ve arama alanı odaktayken tuşlar alana gider: tema ve genişlik değişmez, yazılan silinmez (X11'de de).
    function test_tuslar_yazi_alaninda() {
        Ayarlar.okumaTemasi = 1
        const ekran = okumaAc()
        const balon = findChild(ekran, "tusBalonu")
        const dene = (ad) => {
            const alan = sinama.Window.activeFocusItem
            verify(alan.cursorPosition !== undefined, ad)
            for (const h of "at ta")
                keyClick(h)
            compare(alan.text, "at ta", ad)
            compare(alan.cursorPosition, 5, ad)
            keyClick(Qt.Key_Left, Qt.ControlModifier)
            compare(alan.cursorPosition, 3, ad)   // sözcük başı
            keyClick(Qt.Key_T, Qt.ShiftModifier)
            compare(alan.text.toLowerCase(), "at tta", ad)
            keyClick(Qt.Key_Backspace)
            for (const tus of [Qt.Key_Left, Qt.Key_Left, Qt.Key_Left, Qt.Key_Right, Qt.Key_Right, Qt.Key_Right, Qt.Key_0])
                keyClick(tus, Qt.ControlModifier)   // uçlarda da ekrana düşmez
            compare(alan.text, "at ta", ad)
            compare(alan.cursorPosition, 5, ad)
            compare(Ayarlar.okumaTemasi, 1, ad)
            compare(Ayarlar.metinGenisligi, 660, ad)
            verify(!balon.visible, ad)
        }
        keyClick(Qt.Key_N)
        tryVerify(() => { const o = sinama.Window.activeFocusItem; return o && o.objectName === "defterNotAlani" }, 20000)
        dene("sayfa notu")
        keyClick(Qt.Key_Escape)
        tryVerify(() => ekran.activeFocus)
        ekran.sozlukteAra()
        const kutu = findChild(ekran, "sozlukAramaKutusu")
        tryVerify(() => kutu.opened)
        verify(findChild(kutu.contentItem, "sozlukAramaAlani").activeFocus)
        dene("sözlük kutusu")
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        keyClick(Qt.Key_T)
        compare(Ayarlar.okumaTemasi, 4)   // okumaya dönünce yine çalışır
    }

    // Not yazarken Ctrl+K ile sözlüğe bakıp dönen okur yazmayı sürdürür: harfler sayfanın tuşu olmaz (T arka planı, Boşluk sayfayı
    // değiştirirdi).
    function test_sozluk_kutusundan_nota_donulur() {
        Ayarlar.okumaTemasi = 1
        sinama.Window.window.requestActivate()   // önceki sınama ayrı pencere kapattıysa kısayol etkin pencere bulamaz
        tryCompare(sinama.Window.window, "active", true)
        const ekran = okumaAc()
        keyClick(Qt.Key_N)
        tryVerify(() => { const o = sinama.Window.activeFocusItem; return o && o.objectName === "defterNotAlani" }, 20000)
        const alan = sinama.Window.activeFocusItem
        for (const h of "ab")
            keyClick(h)
        const sira = ekran.okuyucu.sira, kaydirma = ekran.okuyucu.kaydirma
        keyClick(Qt.Key_K, Qt.ControlModifier)
        const kutu = findChild(ekran, "sozlukAramaKutusu")
        tryVerify(() => kutu.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        tryVerify(() => alan.activeFocus)
        for (const h of " tn")
            keyClick(h)
        compare(alan.text, "ab tn")
        compare(Ayarlar.okumaTemasi, 1)
        compare([ekran.okuyucu.sira, ekran.okuyucu.kaydirma], [sira, kaydirma])
        // Nottan çıkılmışken açılan kutu okumaya döner.
        keyClick(Qt.Key_Escape)
        tryVerify(() => ekran.activeFocus)
        keyClick(Qt.Key_K, Qt.ControlModifier)
        tryVerify(() => kutu.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !kutu.visible)
        tryVerify(() => ekran.activeFocus)
    }

    // Genel denetim I1: üstüne başka kitap (ya da ekran) açılan okuma ekranı süre saymaz, pencereye dönüş yalnız üsttekini
    // sürdürür; geri dönülünce sayar.
    function test_altta_kalan_kitap_okunmuyor() {
        const a = okumaAc()
        verify(Sinama.okunuyor(a.okuyucu))
        a.konumaGit("herkul:risale:mektubat", 0, 0, 0)
        tryCompare(yigin, "depth", 2)
        const b = yigin.currentItem
        tryVerify(() => !yigin.busy && b.okuyucu.hazir, 10000)
        verify(!Sinama.okunuyor(a.okuyucu))
        verify(Sinama.okunuyor(b.okuyucu))
        for (const etkin of [false, true]) {   // pencere değiştirilip dönülüyor (Qt.application.onStateChanged)
            a.okuyucu.uygulamaEtkin(etkin)
            b.okuyucu.uygulamaEtkin(etkin)
        }
        verify(!Sinama.okunuyor(a.okuyucu))
        verify(Sinama.okunuyor(b.okuyucu))
        compare(Sinama.canliKitap(), "herkul:risale:mektubat")
        b.geri()
        tryVerify(() => yigin.depth === 1 && !yigin.busy)
        verify(Sinama.okunuyor(a.okuyucu))
        compare(Sinama.canliKitap(), sozler)
        a.icindekileriAc()
        tryVerify(() => yigin.depth === 2 && !yigin.busy)
        verify(!Sinama.okunuyor(a.okuyucu))
        Gezgin.geri()
        tryVerify(() => yigin.depth === 1 && !yigin.busy)
        verify(Sinama.okunuyor(a.okuyucu))
    }

    // Kitabın ortasında, kaydırılmışken sayfa genişliği ve okuma teması değişince okunan yer kaybolmaz.
    function test_genislik_ve_tema_degisince_konum_korunur() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        d.konumaGit(3, 0)
        tryVerify(() => d.bolum === 3 && Sinama.okuyucuBosta(d), 60000)
        for (let i = 0; i < 30 && d.icerikYuksekligi < d.gorunumYuksekligi + 300; ++i)
            d.sonraki()
        verify(d.icerikYuksekligi >= d.gorunumYuksekligi + 300)
        d.satirKaydir(4)
        tryVerify(() => Sinama.okuyucuBosta(d), 60000)
        verify(d.kaydirma > 0 && !d.sonda)
        const no = d.basiliNo
        const satir = Sinama.ustSatirHami(d)
        const kaydirma = d.kaydirma
        const sayfa = findChild(ekran, "tekSayfa")
        for (const g of [0, 2, 1]) {
            Ayarlar.sayfaGenisligi = g
            tryVerify(() => Sinama.okuyucuBosta(d) && sayfa.uyumlu && sayfa.width === Ayarlar.metinOlcusu, 60000)
            compare(d.basiliNo, no)
            // Üst satır korunan ofseti içerir: yeni satır en çok bir satır önce başlar.
            verify(Sinama.ustSatirHami(d) <= satir && Sinama.ustSatirHami(d) > satir - 120,
                   g + ": " + Sinama.ustSatirHami(d) + " / " + satir)
        }
        for (const t of [1, 2, 0]) {
            Ayarlar.okumaTemasi = t
            tryVerify(() => Sinama.okuyucuBosta(d), 60000)
            compare(d.basiliNo, no)
            compare(Sinama.ustSatirHami(d), satir)
        }
        // Korunan satır en üste oturur: kaydırma en çok bir (aralıklı) satır oynar.
        verify(Math.abs(d.kaydirma - kaydirma) < 2 * Ayarlar.punto * Ayarlar.satir, kaydirma + "→" + d.kaydirma)
    }

    // Kâğıt opaktır ve okuyucu paletinden boyanır; okuma teması yalnız kâğıdı ve zemini etkiler, çerçeve aydınlık kalır.
    function test_kagit_opak_ve_palet() {
        Varlik.kulliyatGerek(sinama)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        const pencere = bilesen.createObject(null)
        try {
            kapiyiBekle(pencere)
            compare(pencere.arkaPlan.okumaTemasi, -1)
            Gezgin.ac("Okuma", { kitap: sozler })
            tryVerify(() => Gezgin.yigin.currentItem.objectName === "okumaEkrani" && !Gezgin.yigin.busy, 5000)
            const ekran = Gezgin.yigin.currentItem
            tryVerify(() => ekran.okuyucu.hazir, 10000)
            verify(ekran.okuyucu.risale)
            compare(pencere.arkaPlan.okumaTemasi, 0)
            const kagit = findChild(ekran, "kagit")
            const denetle = (oge) => {
                verify(Qt.colorEqual(oge.color, ekran.palet.yuzey), oge.color)
                compare(oge.color.a, 1)
                compare(oge.radius, 3)
                compare(oge.border.width, 1)
                verify(Qt.colorEqual(oge.border.color, ekran.palet.cizgi))
                const g = findChild(oge, "golgeEtkisi")
                compare(g.oteleme, 24)
                compare(g.bulanik, 54)
                compare(g.yayilma, -28)
            }
            denetle(kagit)
            verify(Qt.colorEqual(ekran.palet.vurgu, Tema.okuyucuRisale.vurgu))   // Risale'nin sıcak tonu
            const baslik = findChild(ekran, "ustKitapBasligi")
            const ustYazi = String(Tema.ustYazi)
            verify(Qt.colorEqual(baslik.color, ustYazi))
            // Üst çubuğun camı zemini izler: okuma teması değişince kopya yeniden alınır.
            const cam = findChild(findChild(ekran, "tekUstCubuk"), "camPanel")
            verify(cam && cam.arkaPlan === pencere.arkaPlan)
            const yenileme = cam.yenilemeSayisi
            Ayarlar.okumaTemasi = 1
            verify(Qt.colorEqual(kagit.color, "#FBF5E9"))
            denetle(kagit)
            verify(Qt.colorEqual(Tema.ustYazi, ustYazi))
            verify(Qt.colorEqual(baslik.color, ustYazi))
            compare(pencere.arkaPlan.okumaTemasi, 1)
            verify(cam.yenilemeSayisi > yenileme)
            Ayarlar.okumaTemasi = 2
            verify(Qt.colorEqual(kagit.color, "#171C28"))
            denetle(findChild(ekran, "kitapPaneli"))
            fuzzyCompare(findChild(kagit, "golgeEtkisi").renk.a, 0.55, 0.005)
            // Yeni arka planlar: çerçeve de kâğıdın paletinden, cam her birinde yenilenir (Karanlık → Kestane → Gece dahil).
            for (const [t, renk] of [[6, "#211A14"], [7, "#0A0A0B"], [5, "#ECEDF0"], [4, "#EBF1E5"], [3, "#F4E9D0"]]) {
                const n = cam.yenilemeSayisi
                Ayarlar.okumaTemasi = t
                verify(Qt.colorEqual(kagit.color, renk), t + " " + kagit.color)
                denetle(kagit)
                denetle(findChild(ekran, "kitapPaneli"))
                verify(Qt.colorEqual(baslik.color, ekran.palet.murekkep), t)
                verify(Qt.colorEqual(Tema.vurgu, Tema.okuyucu.vurgu), t)
                compare(pencere.arkaPlan.okumaTemasi, t)
                verify(cam.yenilemeSayisi > n, t)
            }
            Ayarlar.okumaTemasi = 1
            Gezgin.geri()
            tryCompare(pencere.arkaPlan, "okumaTemasi", -1)
        } finally {
            pencere.destroy()
            Gezgin.yigin = yigin
        }
    }

    function parlaklik(c) {
        const d = (v) => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * d(c.r) + 0.7152 * d(c.g) + 0.0722 * d(c.b)
    }
    function kontrast(a, b) {
        const x = parlaklik(a), y = parlaklik(b)
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
    }

    // Karar O11: okuma ekranının çerçevesi uygulamanın değil etkin okuma temasının açık/koyu paletindedir; uygulama
    // açıkken Karanlık kâğıtta (ve tersinde) üst çubuk ve alt satır okunur. Sepya açık çerçeveyledir.
    function test_cerceve_okuma_temasini_izler_data() {
        const l = []
        for (const kip of [0, 1])
            for (const t of Tema.okumaTemalari)
                l.push({ tag: (kip ? "koyu+" : "açık+") + t.ad, kip: kip, okuma: t.tema })
        return l
    }
    function test_cerceve_okuma_temasini_izler(veri) {
        Ayarlar.temaKipi = veri.kip
        Ayarlar.okumaTemasi = veri.okuma
        const ekran = okumaAc()
        compare(Tema.koyu, [2, 6, 7].includes(veri.okuma))
        const zemin = ekran.palet.sayfa
        for (const ad of ["bolumEtiketi", "sayfaEtiketi", "bolumSonu"]) {
            const k = kontrast(findChild(ekran, ad).color, zemin)
            verify(k >= 4.5, ad + " " + k.toFixed(2))
        }
        const u = Tema.ust
        const cubuk = Qt.rgba(u.r * u.a + zemin.r * (1 - u.a), u.g * u.a + zemin.g * (1 - u.a),
                              u.b * u.a + zemin.b * (1 - u.a), 1)
        for (const ad of ["ustKitapBasligi", "ustBaslik"]) {
            const k = kontrast(findChild(findChild(ekran, "tekUstCubuk"), ad).color, cubuk)
            verify(k >= 4.5, ad + " " + k.toFixed(2))
        }
    }

    // Çerçeve okumadan açılan İçindekiler ve Notlar'da da okuma temasındadır, öteki ekranlarda uygulamanındır; her geçişte
    // palet en çok bir kez, zeminle aynı anda değişir (titreme olmaz).
    function test_cerceve_gecisleri() {
        Varlik.kulliyatGerek(sinama)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        const pencere = bilesen.createObject(null)
        const casus = createTemporaryQmlObject("import QtTest; SignalSpy { signalName: 'degisti' }", sinama)
        casus.target = Tema
        try {
            kapiyiBekle(pencere)
            Ayarlar.okumaTemasi = 2
            compare(Tema.koyu, false)
            casus.clear()
            const gec = (is, ad, koyu, degisim) => {
                is()
                compare(Tema.koyu, koyu, ad)   // aynı olay döngüsünde: ara kare yok
                compare(casus.count, degisim, ad)
                tryVerify(() => Gezgin.yigin.currentItem.objectName === ad && !Gezgin.yigin.busy, 5000, ad)
                compare(casus.count, degisim, ad)
                casus.clear()
            }
            gec(() => Gezgin.ac("Okuma", { kitap: sozler }), "okumaEkrani", true, 1)
            const ekran = Gezgin.yigin.currentItem
            tryVerify(() => ekran.okuyucu.hazir, 10000)
            gec(() => ekran.icindekileriAc(), "icindekilerEkrani", true, 0)
            gec(() => Gezgin.geri(), "okumaEkrani", true, 0)
            gec(() => ekran.notlariAc(), "notlarEkrani", true, 0)
            gec(() => Gezgin.geri(), "okumaEkrani", true, 0)
            gec(() => ekran.ara(), "aramaEkrani", false, 1)
            gec(() => Gezgin.geri(), "okumaEkrani", true, 1)
            gec(() => Gezgin.geri(), "baglanEkrani", false, 1)
            gec(() => Gezgin.ac("Notlar", { kitap: sozler }), "notlarEkrani", false, 0)
        } finally {
            pencere.destroy()
            Gezgin.yigin = yigin
        }
    }

    // Sayfa numarası: alt boşluğun ortasında, Lora 14, palet.cokSoluk. Alt satırda bölüm bilgisi, yanında kitap geneli.
    function test_yaprak_numarasi_ve_alt_satir() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        const kagit = findChild(ekran, "kagit")
        const no = findChild(ekran, "yaprakSayfaNo")
        const gorunum = findChild(ekran, "tekGorunum")
        compare(no.text, String(d.basiliNo))
        compare(no.text, "27")
        verify(Qt.colorEqual(no.color, ekran.palet.cokSoluk))
        compare(no.font.family, "Lora")
        compare(no.font.pixelSize, 14)
        fuzzyCompare(no.x + no.width / 2, kagit.width / 2, 1)
        const alt = gorunum.y + gorunum.height
        fuzzyCompare(no.y + no.height / 2, (alt + kagit.height) / 2, 1)
        verify(no.y >= alt && no.y + no.height <= kagit.height)
        const etiket = findChild(ekran, "bolumEtiketi")
        compare(etiket.text, d.bolumEtiketi)
        verify(etiket.text.startsWith("Bölüm 1 · Sayfa 1 / "))
        compare(etiket.font.pixelSize, 13)
        compare(etiket.agirlik, 600)
        verify(Qt.colorEqual(etiket.color, Tema.murekkep))
        const genel = findChild(ekran, "sayfaEtiketi")
        verify(genel.visible)
        verify(Qt.colorEqual(genel.color, ekran.palet.soluk))
        keyClick(Qt.Key_Right)
        compare(no.text, "28")
        verify(etiket.text.startsWith("Bölüm 1 · Sayfa 2 / "))
        // 1024 px: alt satırın öğeleri çakışmaz, hiçbiri sıkışmaz; ilerleme çubuğuna yer kalır.
        yigin.anchors.fill = undefined
        try {
            yigin.width = 1024
            yigin.height = 768
            tryCompare(kagit, "width", 828)
            waitForRendering(ekran)
            const cubuk = findChild(ekran, "tekIlerleme")
            let sag = 0
            for (const o of [etiket, genel, cubuk, findChild(ekran, "bolumSonu")]) {
                const x = o.mapToItem(ekran, 0, 0).x
                verify(x >= sag, o + " " + x + " < " + sag)
                sag = x + o.width
                if (o !== cubuk)
                    verify(o.width >= o.implicitWidth - 0.5)
            }
            verify(cubuk.width > 200)
            verify(sag <= 1024 - 27)
        } finally {
            yigin.anchors.fill = sinama
        }
        // Basılı numarası olmayan kitap: bölüm içi sıra; kitap geneli (bölümü yineler) gizli.
        const sayfasiz = Sinama.sayfasizKitap()
        verify(sayfasiz.length > 0)
        const ekran2 = okumaAc(sayfasiz)
        const d2 = ekran2.okuyucu
        compare(d2.basiliNo, 0)
        compare(d2.sonBasiliNo, 0)
        verify(!d2.risale)
        verify(Qt.colorEqual(ekran2.palet.vurgu, Tema.okuyucu.vurgu))
        keyClick(Qt.Key_Right)
        tryVerify(() => d2.hazir, 10000)
        compare(findChild(ekran2, "yaprakSayfaNo").text, String(d2.bolumIciSira))
        verify(d2.bolumIciSira >= 1)
        verify(!findChild(ekran2, "sayfaEtiketi").visible)
        verify(findChild(ekran2, "bolumEtiketi").visible)
        // Çift sayfada da numara boş kalmaz.
        Ayarlar.ciftSayfa = true
        tryVerify(() => d2.ciftSayfa && findChild(ekran2, "ciftSayfa0").dolu, 10000)
        compare(findChild(ekran2, "ciftSayfaNo0").text, String(d2.bolumIciSira))
        compare(findChild(ekran2, "ciftSayfaNo0").font.family, "Lora")
    }

    // Task 8b: tek sayfada basılı sayfa içinde dikey kaydırma (↑/↓, Boşluk, tekerlek), sonda "sonraki sayfa →"
    // ipucu (tıklanınca çevirir), kaydırma göstergesi ve ekrandaki oklar.
    function test_tek_sayfa_kaydirma_ve_ipucu() {
        const ekran = okumaAc()
        const d = ekran.okuyucu
        const sayfa = findChild(ekran, "tekSayfa")
        const gosterge = findChild(ekran, "kaydirmaGostergesi")
        const ipucu = findChild(ekran, "sonrakiIpucu")
        const tutamak = findChild(ekran, "kaydirmaTutamagi")
        verify(gosterge && ipucu && tutamak)
        // Görünümden uzun bir basılı sayfa bul (tek sayfa: her sayfa bir basılı sayfa).
        let bulundu = false
        for (let i = 0; i < 60 && !bulundu; ++i) {
            if (d.icerikYuksekligi > d.gorunumYuksekligi + 200)
                bulundu = true
            else
                keyClick(Qt.Key_Right)
            tryVerify(() => d.hazir, 10000)
        }
        verify(bulundu, "uzun sayfa yok")
        const sira = d.sira
        compare(d.kaydirma, 0)
        compare(sayfa.height, d.icerikYuksekligi)
        verify(gosterge.visible)
        compare(ipucu.opacity, 0)
        tryCompare(tutamak, "opacity", 0, 1500)   // dinlenirken görünmez
        const L = Ayarlar.punto * Ayarlar.satir
        keyClick(Qt.Key_Down)
        compare(d.kaydirma, L)
        tryVerify(() => tutamak.opacity > 0.2, 500)
        tryCompare(sayfa, "y", -Math.round(L))   // yumuşak kaydırma biter
        tryCompare(tutamak, "opacity", 0, 1500)
        // Yeniden dizgi (okuma teması, sayfa genişliği) kaydırma değildir: tutamak belirmez.
        for (const degistir of [() => Ayarlar.okumaTemasi = 1, () => Ayarlar.sayfaGenisligi = 0,
                                () => Ayarlar.sayfaGenisligi = 1]) {
            const dizme = Sinama.toplamDizmeSayaci()
            let enCok = 0   // sayım sürerken belirip sönmesi de yakalanır
            degistir()
            tryVerify(() => {
                enCok = Math.max(enCok, tutamak.opacity)
                return Sinama.toplamDizmeSayaci() > dizme && Sinama.okuyucuBosta(d)
            }, 60000)
            verify(d.kaydirma > 0)
            wait(100)
            compare(Math.max(enCok, tutamak.opacity), 0)
        }
        d.kaydirmaAyarla(L)   // yeniden dizgi üst satırı en üste oturtur: satır adımına dön
        keyClick(Qt.Key_Up)
        compare(d.kaydirma, 0)
        keyClick(Qt.Key_Space)
        compare(d.kaydirma, Math.min(d.icerikYuksekligi - d.gorunumYuksekligi, d.gorunumYuksekligi - L))
        compare(d.sira, sira)
        keyClick(Qt.Key_Space, Qt.ShiftModifier)
        compare(d.kaydirma, 0)
        mouseWheel(sayfa, 100, 100, 0, -120)
        compare(d.kaydirma, 3 * L)
        compare(d.sira, sira)
        tryVerify(() => gosterge.tutamakY > 0)
        // Sonda tekerlek çevirmez; ipucu görünür ve tıklanınca sonraki basılı sayfa en üstte açılır.
        d.kaydirmaAyarla(1e6)
        verify(d.sonda)
        mouseWheel(sayfa, 100, 100, 0, -120)
        compare(d.sira, sira)
        tryCompare(ipucu, "opacity", 1)
        tryCompare(sayfa, "y", -Math.round(d.icerikYuksekligi - d.gorunumYuksekligi))   // tam piksele oturur
        mouseClick(ipucu)
        compare(d.sira, sira + 1)
        compare(d.kaydirma, 0)
        compare(sayfa.y, 0)   // sayfa değişimi canlandırılmaz
        // Ekrandaki oklar çevirir.
        mouseClick(findChild(ekran, "tekOncekiDugmesi"))
        compare(d.sira, sira)
        compare(d.kaydirma, 0)
        mouseClick(findChild(ekran, "tekSonrakiDugmesi"))
        compare(d.sira, sira + 1)
        verify(ekran.activeFocus)
    }

    // İnceleme 8: pencere kapanınca (ApplicationWindow closing) son konum tam bir kez yazılır.
    function test_pencere_kapaninca_konum_bir_kez_yazilir() {
        Varlik.kulliyatGerek(sinama)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        const pencere = bilesen.createObject(null)
        try {
            kapiyiBekle(pencere)
            Gezgin.ac("Okuma", { kitap: sozler })
            tryVerify(() => Gezgin.yigin.currentItem.objectName === "okumaEkrani", 5000)
            const ekran = Gezgin.yigin.currentItem
            tryVerify(() => ekran.okuyucu.hazir, 10000)
            const yazim = createTemporaryObject(spyBileseni, sinama, { target: ekran.okuyucu })
            ekran.okuyucu.sonraki()
            ekran.okuyucu.sonraki()
            compare(yazim.count, 0)   // 400 ms dolmadı
            pencere.close()
            compare(yazim.count, 1)
            verify(JSON.parse(yazim.signalArguments[0][0]).textPosition > 0)
            wait(500)
            compare(yazim.count, 1)
        } finally {
            pencere.destroy()
            Gezgin.yigin = yigin
        }
    }

    Component {
        id: spyBileseni
        SignalSpy { signalName: "konumYazildi" }
    }
}
