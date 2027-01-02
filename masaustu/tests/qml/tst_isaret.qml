import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama
import "varlik.js" as Varlik

// Okuma araçları (okuma araçları Task 6): sürükleme seçimi, seçim çubuğu, tek basışta vurgu ve vurgu menüsü (Görev 9b: not
// işareti, renkler, silme sorusu, R3-m1 çift sayfa, R3-m4 dokunarak seçim), Not al (Görev 9:
// Defter, 📓 işaretleri), Lügat ve Kopyala; Esc sırası; sayfa çevirince çubuk kapanır. Gerçek okuma ekranı (Sözler), gerçek veri
// ve sözlük iş parçacıkları (qml_lugat_main.cpp; her sınamadan önce boş dizinlerle yeniden başlar), sahte sözlük
// sunucusu.
TestCase {
    id: sinama
    name: "Isaret"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    readonly property string sozler: "herkul:risale:sozler"

    Component {
        id: bosEkran
        Item { objectName: "bosEkran" }
    }

    StackView {
        id: yigin
        anchors.fill: parent
    }

    function init() {
        Ayarlar.punto = 20
        Ayarlar.satir = 1.8
        Ayarlar.kitapYazisi = 0
        Ayarlar.ciftSayfa = false
        Ayarlar.sayfaGenisligi = 1
        Gezgin.yigin = yigin
        Bildirim.parent = sinama
        Bildirim.acik = false
        yigin.clear()
        Sinama.sifirla()
    }

    function cleanup() {
        yigin.clear()
        Ayarlar.sayfaGenisligi = 1
    }

    // Okuma ekranı (altında boş ekran: Esc geri dönebilsin), ikinci sayfada (ilki kısa başlık sayfası olabilir).
    function okumaAc() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.kok(bosEkran)
        Gezgin.ac("Okuma", { kitap: sozler })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        tryVerify(() => ekran.okuyucu.hazir && findChild(ekran, "tekSayfa").dolu, 10000)
        tryVerify(() => !yigin.busy)
        keyClick(Qt.Key_Right)
        tryVerify(() => ekran.okuyucu.hazir && findChild(ekran, "tekSayfa").dolu, 10000)
        return ekran
    }

    // Sayfanın görünen bir satırındaki ardışık kelimeler (≥ 4 harf, aynı satırda): [{x, y, bas, son, kelime}]
    // (sayfa öğesi koordinatı, kelimenin ortası).
    function satirKelimeleri(sayfa, en) {
        for (let y = 40; y < Math.min(sayfa.height, 500); y += 9) {
            const l = []
            let son = -1
            for (let x = 4; x < sayfa.width - 4; x += 4) {
                const d = sayfa.kelimeAt(Qt.point(x, y))
                if (!d.kelime || d.bas === son)
                    continue
                son = d.bas
                const r = d.sinir
                if (r.height > 40 || Math.abs(r.y + r.height / 2 - y) > r.height / 2)
                    continue
                if (d.kelime.length < 4 || d.kelime.indexOf("­") >= 0)
                    continue
                if (l.length > 0 && Math.abs(l[l.length - 1].y - (r.y + r.height / 2)) > 2)
                    break
                l.push({ x: r.x + r.width / 2, y: r.y + r.height / 2, sol: r.x + 2, sag: r.x + r.width - 2,
                         bas: d.bas, son: d.son, kelime: d.kelime, anlam: d.anlam })
            }
            if (l.length >= en)
                return l
        }
        return []
    }

    // a. kelimenin başından b. kelimenin sonuna sürükler.
    function surukle(sayfa, k, a, b) {
        mousePress(sayfa, k[a].sol, k[a].y)
        mouseMove(sayfa, k[a].sol + 6, k[a].y, -1, Qt.LeftButton)
        mouseMove(sayfa, (k[a].sol + k[b].sag) / 2, k[b].y, -1, Qt.LeftButton)
        mouseMove(sayfa, k[b].sag, k[b].y, -1, Qt.LeftButton)
        mouseRelease(sayfa, k[b].sag, k[b].y)
    }

    function hazirla(en) {
        const ekran = okumaAc()
        const sayfa = findChild(ekran, "tekSayfa")
        const k = satirKelimeleri(sayfa, en || 4)
        verify(k.length >= (en || 4), "satırda kelime yok")
        return { ekran: ekran, sayfa: sayfa, k: k, cubuk: findChild(ekran, "secimCubugu"),
                 oku: ekran.okuyucu }
    }

    // Çubuğun görünen düğmelerinin metinleri (soldan sağa).
    function dugmeMetinleri(cubuk) {
        const sira = findChild(cubuk, "cubukDugmeleri")
        const l = []
        for (let i = 0; i < sira.children.length; ++i) {
            const c = sira.children[i]
            if (c.visible && c.text !== undefined && c.text.length > 0)
                l.push(c.text)
        }
        return l
    }

    function dugme(cubuk, metin) {
        yerles(cubuk)
        const sira = findChild(cubuk, "cubukDugmeleri")
        for (let i = 0; i < sira.children.length; ++i)
            if (sira.children[i].visible && sira.children[i].text === metin)
                return sira.children[i]
        return null
    }

    function isaretler() { return Sinama.isaretler(sozler) }

    // Kip değişince çubuğun satırları bir sonraki cilada yerleşir (genişlik → ortalanmış x): basmadan önce beklenir.
    function yerles(cubuk) {
        for (const ad of ["cubukIcerigi", "renkNoktalari", "cubukDugmeleri"])
            tryVerify(() => !isPolishScheduled(findChild(cubuk, ad)))
    }
    function bas(cubuk, ad) {
        yerles(cubuk)
        mouseClick(findChild(cubuk, ad))
    }

    // Seçim: sürükleyip bırakınca çubuk seçimin 12 px üstünde, ortalı; dört düğme tuvaldeki sırayla.
    function test_surukleme_secim_cubugu_acar() {
        const o = hazirla()
        verify(!o.cubuk.acik)
        surukle(o.sayfa, o.k, 0, 2)
        compare(o.oku.secim.bas, o.k[0].bas)
        compare(o.oku.secim.son, o.k[2].son)
        verify(o.cubuk.acik)
        compare(o.cubuk.kip, "secim")
        compare(dugmeMetinleri(o.cubuk), ["Vurgula", "Not al", "Lügat", "Kopyala"])
        verify(dugme(o.cubuk, "Not ekle") === null)
        // Görsel: zemin murekkep, yazı zemin; düğmeler 36 px, 13 px; iç boşluk 6, aralık 4.
        const zemin = findChild(o.cubuk, "cubukZemini")
        verify(Qt.colorEqual(zemin.color, Tema.murekkep))
        compare(zemin.radius, Tema.yaricap)
        const v = dugme(o.cubuk, "Vurgula")
        compare(v.height, 36)
        compare(v.punto, 13)
        verify(Qt.colorEqual(v.yaziRengi, Tema.zemin))
        compare(v.background.radius, Tema.yaricap)   // tuvaldeki aracDugme
        compare(findChild(o.cubuk, "cubukDugmeleri").spacing, 4)
        tryCompare(o.cubuk, "opacity", 1)
        const s = o.sayfa.mapToItem(o.ekran, o.oku.secim.sinir.x, o.oku.secim.sinir.y,
                                    o.oku.secim.sinir.width, o.oku.secim.sinir.height)
        verify(Math.abs(o.cubuk.y + o.cubuk.height - (s.y - 12)) <= 0.5)
        verify(Math.abs(o.cubuk.x + o.cubuk.width / 2 - (s.x + s.width / 2)) <= 1)
        // Kâğıdın içinde.
        const kagit = findChild(o.ekran, "kagit")
        verify(o.cubuk.x >= kagit.x && o.cubuk.x + o.cubuk.width <= kagit.x + kagit.width)
        // Sürüklemesiz tıklama çubuğu kapatır (seçim de gider) ve Lügat'ı açmaz.
        mouseClick(o.sayfa, o.k[3].x, o.k[3].y)
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        verify(!o.ekran.lugat.acik)
    }

    // Görev 9b (§7.10): Vurgula tek basıştır. Renk noktaları açılmaz; renk kendiliğinden (sayfanın kullanılmayan ilk yuvası):
    // ilk vurgu yuva 0, aynı sayfadaki ikincisi yuva 1. Seçim gider, çubuk kapanır.
    function test_vurgula_tek_basista() {
        const o = hazirla(6)
        surukle(o.sayfa, o.k, 0, 1)
        const secili = o.oku.secim.metin
        verify(!findChild(o.cubuk, "renkNoktalari").visible)   // seçim çubuğunda renk yok
        verify(!findChild(o.cubuk, "cubukNotIsareti").visible)
        mouseClick(dugme(o.cubuk, "Vurgula"))
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        compare(isaretler().length, 1)
        compare(isaretler()[0].renk, "@highlight-slot:0:40")
        compare(isaretler()[0].tur, "highlight")
        compare(isaretler()[0].secili, secili)
        // Çapalanınca sayfada çizilir: kelimeye basınca işaret bulunur.
        tryVerify(() => o.sayfa.isaretAt(Qt.point(o.k[1].x, o.k[1].y)).anahtar === isaretler()[0].anahtar, 5000)
        tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        surukle(o.sayfa, o.k, 3, 4)
        tryVerify(() => o.cubuk.acik)
        mouseClick(dugme(o.cubuk, "Vurgula"))
        tryCompare(isaretler(), "length", 2)
        const ikinci = isaretler().filter(i => i.bas === o.k[3].bas)
        compare(ikinci.length, 1)
        compare(ikinci[0].renk, "@highlight-slot:1:40")
    }

    function yaz(metin) {
        for (const h of metin)
            keyClick(h)
    }
    // Odaktaki öğe (penceredeki).
    function odaktaki(o) { return o.ekran.Window.window.activeFocusItem }
    // Defter'de odaktaki not alanı (yoksa null).
    function defterAlani(o) {
        const f = odaktaki(o)
        return f && f.objectName === "defterNotAlani" ? f : null
    }

    // Görev 9, Not al (§5.2, §7.1): çubuk kapanır, seçim gider; Defter açılır, yeni notun boş alanı odakta ("Notunu yaz"),
    // kayıt henüz yok; not noktasının (seçimin bittiği cümlenin sonu) üstünde 📓 belirir. Yazılınca kayıt doğar: seçimin
    // alıntısıyla, metni boyamadan (NOT_RENGI); 📓 kaydın, erişilebilir adı notun ilk satırı, basma alanı en az 24 px.
    function test_not_al_defter_acar() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 1, 2)
        const secili = o.oku.secim.metin
        mouseClick(dugme(o.cubuk, "Not al"))
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        tryVerify(() => o.ekran.defterGorunur)
        tryVerify(() => defterAlani(o) !== null, 10000)
        const alan = defterAlani(o)
        compare(alan.text, "")
        compare(alan.placeholderText, "Notunu yaz")
        compare(isaretler().length, 0)
        tryVerify(() => o.sayfa.notIsaretleri.length === 1)
        const nokta = o.sayfa.notIsaretleri[0]
        // Nokta seçimin sonunda ya da ilerisinde (cümle sonu): aynı satırda sağında, ya da aşağıda.
        verify(nokta.satirUst > o.k[2].y || (nokta.satirAlt > o.k[2].y && nokta.kutu.x >= o.k[2].sag - 2),
               JSON.stringify(nokta))
        yaz("bir")
        tryVerify(() => isaretler().length === 1, 5000)
        const i = isaretler()[0]
        compare(i.not, "bir")
        compare(i.secili, secili)
        compare(i.renk, "#40D6C58D")
        compare(i.tur, "highlight")
        // Metin boyanmaz: kelimeye basmak işaret bulmaz (vurgu menüsü açılmaz).
        // Taslakla kayıt aynı anahtarda: 📓 kayıt bu okuyucuya ulaşınca notun yazısını taşır (R2-m2: arada kalkmaz).
        tryVerify(() => o.sayfa.notIsaretleri.length === 1 && o.sayfa.notIsaretleri[0].anahtar === i.anahtar
                        && o.sayfa.notIsaretleri[0].metin === "bir", 5000)
        compare(o.sayfa.isaretAt(Qt.point(o.k[1].x, o.k[1].y)).anahtar, undefined)
        const isaret = findChild(o.sayfa, "defterIsareti")
        verify(isaret && isaret.visible)
        compare(isaret.Accessible.name, "Not: bir")
        verify(isaret.width >= 24 && isaret.height >= 24)
        compare(isaret.anahtar, i.anahtar)
    }

    // Boş bırakılan Not al kayıt bırakmaz: odak okumaya dönünce taslak ve 📓'ü kalkar.
    function test_not_al_bos_birakilinca_iz_kalmaz() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 1, 2)
        mouseClick(dugme(o.cubuk, "Not al"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        tryVerify(() => o.sayfa.notIsaretleri.length === 1)
        keyClick(Qt.Key_Escape)   // not için açılan panel tek Esc'le kapanır
        tryVerify(() => o.ekran.activeFocus)
        verify(!o.ekran.defterGorunur)
        tryVerify(() => o.sayfa.notIsaretleri.length === 0)
        wait(300)
        compare(isaretler().length, 0)
    }

    // Menü açıkken eşitleme vurguya not getirirse Sil sormadan silmez: karar menü açılırkenki hâle değil kayda bakar.
    function test_menu_acikken_gelen_not_sorulmadan_silinmez_data() {
        return [{ tag: "Sil", tusla: false }, { tag: "Delete", tusla: true }]
    }
    function test_menu_acikken_gelen_not_sorulmadan_silinmez(veri) {
        const o = hazirla(6)
        const anahtar = vurgulaVeAc(o, 1, 2)
        compare(o.cubuk.kip, "isaret")
        const sil = dugme(o.cubuk, "Sil")
        verify(Sinama.isaretNotuDegistir(sozler, anahtar, "telefondan gelen not"))
        // Beklenmez: 📓 için yeniden dizgi menüyü birazdan kendiliğinden kapatır; tehlikeli olan o ana kadarki basış.
        veri.tusla ? keyClick(Qt.Key_Delete) : mouseClick(sil)
        compare(isaretler().length, 1)
        compare(isaretler()[0].not, "telefondan gelen not")
        compare(o.cubuk.kip, "silSorusu")
    }

    // Sayfaya not (tasarım 2026-12-24 N9): çubuktaki kalem ya da seçim yokken N; Defter o sayfanın notunda, imleç hazır.
    function test_sayfaya_not_data() {
        return [{ tag: "dugme", tusla: false }, { tag: "N", tusla: true }]
    }
    function test_sayfaya_not(veri) {
        const o = hazirla()
        const d = findChild(o.ekran, "sayfaNotuDugmesi"), derinlik = yigin.depth
        compare(d.text, "Sayfa notu")   // yalnız simge değil: ne olduğu okunur
        verify(!d.Accessible.checked)
        veri.tusla ? keyClick(Qt.Key_N) : mouseClick(d)
        verify(o.ekran.defterGorunur)
        const panel = findChild(o.ekran, "defterPaneli")
        tryVerify(() => defterAlani(o) !== null, 10000)
        const alan = defterAlani(o)
        compare(alan.text, "")
        compare(alan.placeholderText, "Notunu yaz")
        compare(isaretler().length, 0)
        compare(yigin.depth, derinlik)   // okuma sayfasından çıkılmaz
        verify(findChild(o.ekran, "kagit").visible)
        tryVerify(() => panel.opacity === 1 && panel.x > sinama.width / 2)
        // Panel hangi sayfanın notu olduğunu söyler.
        compare(findChild(panel, "defterNotYeri").text, "Not · s. " + o.oku.basiliNo)
        verify(d.Accessible.checked && Qt.colorEqual(d.simgeRengi, Tema.vurgu))
        yaz("nun")   // N burada harftir
        compare(alan.text, "nun")
        tryVerify(() => isaretler().length === 1, 5000)   // kendiliğinden kaydolur
        const i = isaretler()[0]
        compare(i.not, "nun")
        compare(i.renk, "#40D6C58D")
        compare(i.tur, "highlight")
        verify(i.secili.length > 0)
        // Yazarken tek Esc paneli kapatır, odak okumada; hızla ikinci kez basılan Esc kitaptan çıkarmaz.
        verify(alan.activeFocus)
        keyClick(Qt.Key_Escape)
        verify(!o.ekran.defterGorunur && o.ekran.activeFocus)
        keyClick(Qt.Key_Escape)
        compare(yigin.depth, derinlik)
        verify(!d.Accessible.checked)
        // Notlu sayfada yenisi açılmaz: var olan not, imleç sonda; geçici 📓 çizilmez.
        tryVerify(() => o.sayfa.notIsaretleri.length === 1 && Sinama.okuyucuBosta(o.oku), 10000)
        veri.tusla ? keyClick(Qt.Key_N) : mouseClick(d)
        compare(o.sayfa.notIsaretleri.length, 1)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "nun", 10000)
        compare(defterAlani(o).cursorPosition, 3)
        // Yazarken aynı düğme kapatır; son yazılan da kaydolur.
        yaz(" son")
        wait(Qt.styleHints.mouseDoubleClickInterval + 100)
        mouseClick(d)
        verify(!o.ekran.defterGorunur && o.ekran.activeFocus)
        tryVerify(() => isaretler().length === 1 && isaretler()[0].not === "nun son", 5000)
    }

    // Okuma süreleri (kayıt planı Görev 10): not panelinde yazarken sayfa durur, sayfaya dönünce aynı görünüm sürer.
    function test_sureler_not_paneli() {
        const o = hazirla()
        const kagit = findChild(o.ekran, "kagit"), panel = findChild(o.ekran, "defterPaneli")
        const yer = o.oku.kitap + "/" + o.oku.bolum + "/" + o.oku.basiliNo
        verify(o.oku.basiliNo > 0)
        sinama.Window.window.requestActivate()   // offscreen: önceki sınamanın penceresi kapanınca etkinleşmez
        tryVerify(() => sinama.Window.window.active)
        Sinama.sureBaslat(sinama.Window.window)
        Sinama.sureGec(10)
        mouseClick(findChild(o.ekran, "sayfaNotuDugmesi"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        Sinama.sureGec(2)   // daha yazmadı: sayfa ekranda
        yaz("ilk")
        Sinama.sureGec(100)
        mouseWheel(kagit, 100, 100, 0, -120)   // yazarken metne baktı
        Sinama.sureGec(5)
        yaz("x")
        Sinama.sureGec(100)
        mouseClick(kagit, 8, kagit.height - 8)
        Sinama.sureGec(3)
        mouseClick(panel, panel.width / 2, 20)
        Sinama.sureGec(100)
        mouseClick(findChild(o.ekran, "defterDugmesi"))   // panel kapandı
        verify(!o.ekran.defterGorunur)
        Sinama.sureGec(4)
        yigin.clear()   // ekran olay döngüsünde yok edilir: süren görünüm o zaman yazılır
        tryVerify(() => Object.keys(Sinama.sureler()).length > 0)
        const s = Sinama.sureler()
        Sinama.sureBitir()
        verify(s[yer] !== undefined, yer + " " + JSON.stringify(s))
        compare(s[yer], 10 + 2 + 5 + 3 + 4)
        compare(Object.keys(s).length, 1)
    }

    // Notun alanı daha gelmeden panel odağı alır: açmak sayfayı durdurmaz, tutucuya düşen ilk tuş (ölü tuş ve giriş yöntemi de)
    // durdurur; beklenen not gelmeyince odakla birlikte okur da sayfaya döner. Pencere o sırada arkadaysa da.
    function test_sureler_tutucu_data() {
        return [{ tag: "tus" }, { tag: "harf" }, { tag: "bitmemis" }, { tag: "kesin" }, { tag: "arkada" }]
    }
    function test_sureler_tutucu(veri) {
        const o = hazirla()
        const pencere = sinama.Window.window, panel = o.ekran.defter
        const yer = o.oku.kitap + "/" + o.oku.bolum + "/" + o.oku.basiliNo
        mouseClick(findChild(o.ekran, "defterDugmesi"))
        tryVerify(() => panel.model.hazir, 10000)
        pencere.requestActivate()
        tryVerify(() => pencere.active)
        Sinama.sureBaslat(pencere)
        Sinama.sureGec(10)
        panel.beklemeSuresi = 1500
        panel.notaGitBekle("olmayan")
        verify(findChild(panel, "defterTutucu").activeFocus)
        Sinama.sureGec(2)   // daha yazmadı
        if (veri.tag === "harf")
            Sinama.harfYaz("ğ")
        else if (veri.tag === "bitmemis")
            Sinama.girisYontemi("^", "")
        else if (veri.tag === "kesin")
            Sinama.girisYontemi("", "ê")
        else
            keyClick(Qt.Key_A)
        Sinama.sureGec(100)
        if (veri.tag === "arkada") {
            const baska = createTemporaryObject(baskaPencere, null)
            baska.requestActivate()
            tryVerify(() => !pencere.active)
            Sinama.sureGec(50)
            tryVerify(() => !panel.bekliyor, 5000)
            baska.close()
            pencere.requestActivate()
            tryVerify(() => pencere.active)
        }
        tryVerify(() => odaktaki(o) === o.ekran, 5000)
        Sinama.sureGec(3)
        yigin.clear()
        tryVerify(() => Sinama.sureler()[yer] >= 10 + 2 + 3)   // arkaya geçerken ilk parça zaten yazılmıştı
        const s = Sinama.sureler()
        Sinama.sureBitir()
        compare(s[yer], 10 + 2 + 3)
        compare(Object.keys(s).length, 1)
    }
    Component {
        id: baskaPencere
        Window { width: 200; height: 100; visible: true }
    }

    // Panel açıkken okumaya dönüp N: kapatmaz, imleci yeniden nota koyar. Sayfa çevrilince düğme yeni sayfanın notunu açar.
    // Bütün defter panelde, Notlar listesi panelin bağlantısında.
    function test_sayfaya_not_panel_acikken() {
        const o = hazirla()
        const d = findChild(o.ekran, "sayfaNotuDugmesi"), panel = findChild(o.ekran, "defterPaneli")
        const derinlik = yigin.depth
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("ilk")
        const kagit = findChild(o.ekran, "kagit")
        mouseClick(kagit, 8, kagit.height - 8)
        verify(o.ekran.activeFocus && o.ekran.defterGorunur)
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "ilk", 10000)
        verify(o.ekran.defterGorunur)
        mouseClick(kagit, 8, kagit.height - 8)
        const sira = o.oku.sira, no = o.oku.basiliNo
        while (o.oku.basiliNo === no) {
            const s = o.oku.sira
            keyClick(Qt.Key_Right)
            tryVerify(() => o.oku.sira > s && Sinama.okuyucuBosta(o.oku), 10000)
        }
        verify(!d.Accessible.checked)
        mouseClick(d)
        verify(o.ekran.defterGorunur)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "", 10000)
        tryCompare(findChild(panel, "defterNotYeri"), "text", "Not · s. " + o.oku.basiliNo)
        // "Bütün notlar": Notlar listesi; dönünce panel ve sayfa yerinde.
        verify(panel.liste.count > 1)
        mouseClick(findChild(panel, "defterButunNotlar"))
        tryCompare(yigin, "depth", derinlik + 1)
        tryVerify(() => !yigin.busy)
        compare(yigin.currentItem.objectName, "notlarEkrani")
        verify(yigin.currentItem.okuyucuEkrani === o.ekran)
        keyClick(Qt.Key_Escape)
        tryCompare(yigin, "depth", derinlik)
        tryVerify(() => !yigin.busy)
        verify(o.ekran.defterGorunur)
        verify(o.oku.sira > sira)
    }

    // Defter düğmesiyle açılmış defterde not alanından Esc bugünkü gibi yalnız odağı verir; defter açık kalır.
    function test_defter_acikken_sayfa_notu_esc() {
        const o = hazirla()
        mouseClick(findChild(o.ekran, "defterDugmesi"))
        verify(o.ekran.defterGorunur && o.ekran.activeFocus)
        mouseClick(findChild(o.ekran, "sayfaNotuDugmesi"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        keyClick(Qt.Key_Escape)
        verify(o.ekran.activeFocus && o.ekran.defterGorunur)
    }

    // Kayıtlı sayfa notu N ile yeniden açılıp yazısı silinir; dönen: silme sorusu.
    function sayfaNotunuBosalt(o) {
        mouseClick(findChild(o.ekran, "sayfaNotuDugmesi"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("eski not")
        tryVerify(() => isaretler().length === 1 && isaretler()[0].not === "eski not", 5000)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !o.ekran.defterGorunur)
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "eski not", 10000)
        const alan = defterAlani(o)
        alan.selectAll()
        keyClick(Qt.Key_Delete)
        compare(alan.text, "")
        return findChild(alan.parent, "silmeSorusu")
    }

    // Var olan not boşaltılıp panel kapatılırsa soru açık panelde, klavye onda sorulur; kapanışı yanıt bitirir.
    function test_bosalan_not_kapanista_sorulur_data() {
        const l = []
        for (const yol of ["esc", "sayfaNotuDugmesi", "defterKapat", "defterDugmesi"])
            for (const yanit of ["evet", "hayir", "esc"])
                l.push({ tag: yol + " " + yanit, yol: yol, yanit: yanit })
        return l
    }
    function test_bosalan_not_kapanista_sorulur(veri) {
        const o = hazirla()
        const soru = sayfaNotunuBosalt(o)
        if (veri.yol === "esc") {
            keyClick(Qt.Key_Escape)
            keyClick(Qt.Key_Escape)   // hızlı ikinci basış soruyu görülmeden kapatmaz
        } else {
            wait(Qt.styleHints.mouseDoubleClickInterval + 100)
            mouseClick(findChild(o.ekran, veri.yol))
        }
        verify(o.ekran.defterGorunur && soru.visible)
        compare(odaktaki(o).objectName, "notuSil")
        verify(odaktaki(o).visualFocus)
        compare(isaretler()[0].not, "eski not")
        if (veri.yanit === "evet") {
            keyClick(Qt.Key_Return)
            tryVerify(() => isaretler().length === 0, 5000)
        } else if (veri.yanit === "hayir") {
            keyClick(Qt.Key_Tab)
            compare(odaktaki(o).objectName, "silmektenVazgec")
            keyClick(Qt.Key_Return)
        } else {
            wait(450)
            keyClick(Qt.Key_Escape)
            keyClick(Qt.Key_Escape)   // hızlı ikinci basış kitaptan çıkarmaz
        }
        verify(!o.ekran.defterGorunur)
        verify(odaktaki(o) === o.ekran)
        compare(yigin.depth, 2)
        if (veri.yanit === "evet")
            return
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "eski not", 10000)
        compare(isaretler()[0].not, "eski not")
    }

    // Soru sorulmuşken yeniden yazılırsa kapanış düşer; yazılan kaydolur.
    function test_kapanis_sorusunda_yeniden_yazilir() {
        const o = hazirla()
        const soru = sayfaNotunuBosalt(o)
        keyClick(Qt.Key_Escape)
        verify(soru.visible)
        keyClick(Qt.Key_Tab, Qt.ShiftModifier)
        tryVerify(() => defterAlani(o) !== null)
        yaz("yeni")
        verify(!soru.visible && o.ekran.defterGorunur)
        tryVerify(() => isaretler()[0].not === "yeni", 5000)
        verify(o.ekran.defterGorunur)
        keyClick(Qt.Key_Escape)
        verify(!o.ekran.defterGorunur)
    }

    // Sayfa çevrilince, pencere kapanırken ve kitaptan çıkınca sorulmadan silinmez; not eski hâliyle durur.
    function test_bosalan_not_sorulmadan_silinmez() {
        let o = hazirla()
        const soru = sayfaNotunuBosalt(o)
        o.ekran.okumayaOdaklan()
        const ilk = o.oku.basiliNo
        keyClick(Qt.Key_Right)
        tryVerify(() => o.oku.basiliNo !== ilk && Sinama.okuyucuBosta(o.oku), 10000)
        o.ekran.notlariYaz()   // pencere kapanırken
        compare(isaretler()[0].not, "eski not")
        verify(o.ekran.defterGorunur)
        keyClick(Qt.Key_Escape)   // başka sayfadayken kapatmak da sorar
        verify(o.ekran.defterGorunur && soru.visible)
        compare(odaktaki(o).objectName, "notuSil")
        o.ekran.geri()
        tryCompare(yigin, "depth", 1)
        wait(300)
        compare(isaretler()[0].not, "eski not")
        o = hazirla()
        mouseClick(findChild(o.ekran, "defterDugmesi"))
        const panel = findChild(o.ekran, "defterPaneli")
        tryVerify(() => panel.model.notaKay(isaretler()[0].anahtar) >= 0, 10000)
        panel.notaGit(isaretler()[0].anahtar)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "eski not", 5000)
    }

    // Yazmadan kapatınca kayıt ve 📓 kalmaz; oklar sayfa çevirir.
    function test_sayfaya_not_bos_birakilinca() {
        const o = hazirla()
        mouseClick(findChild(o.ekran, "sayfaNotuDugmesi"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        tryVerify(() => o.sayfa.notIsaretleri.length === 1)
        keyClick(Qt.Key_Escape)
        verify(o.ekran.activeFocus && !o.ekran.defterGorunur)
        tryVerify(() => o.sayfa.notIsaretleri.length === 0 && Sinama.okuyucuBosta(o.oku), 10000)
        const sira = o.oku.sira
        keyClick(Qt.Key_Right)
        tryVerify(() => o.oku.sira === sira + 1)
        wait(300)
        compare(isaretler().length, 0)
    }

    // Defter ilk açılışta kitabı okur: notun alanı bir an sonra gelir. O arada basılan tuşlar okumaya (V vurgu menüsü, Geri sil
    // vurguyu siler, Boşluk kaydırır) değil sırasıyla nota gider.
    function test_alan_gelmeden_yazilan_nota_gider_data() {
        return [{ tag: "N", yol: "N" }, { tag: "dugme", yol: "dugme" }, { tag: "secim", yol: "secim" },
                { tag: "notlu sayfa", yol: "isaret" }]
    }
    function test_alan_gelmeden_yazilan_nota_gider(veri) {
        const o = hazirla(6)
        let onceki = ""
        if (veri.yol === "isaret") {
            onceki = "eski"
            const nokta = o.k[2]
            verify(Sinama.isaretYaz(o.oku, o.sayfa.kelimeAt(Qt.point(nokta.x, nokta.y)).bolum, nokta.bas, nokta.son, "highlight",
                                    onceki).length > 0)
            tryVerify(() => o.sayfa.notIsaretleri.length === 1 && Sinama.okuyucuBosta(o.oku), 10000)
        } else {
            surukle(o.sayfa, o.k, 4, 5)
            mouseClick(dugme(o.cubuk, "Vurgula"))
            tryVerify(() => isaretler().length === 1 && Sinama.okuyucuBosta(o.oku), 10000)
        }
        const n = isaretler().length, sira = o.oku.sira
        if (veri.yol === "N") {
            keyClick(Qt.Key_N)
        } else if (veri.yol === "dugme") {
            mouseClick(findChild(o.ekran, "sayfaNotuDugmesi"))
        } else if (veri.yol === "secim") {
            surukle(o.sayfa, o.k, 1, 2)
            mouseClick(dugme(o.cubuk, "Not al"))
        } else {
            mouseClick(findChild(o.sayfa, "defterIsareti"))
        }
        verify(o.ekran.defterGorunur)
        verify(o.ekran.defter.odakta, "odak panelde")
        compare(defterAlani(o), null)   // alan daha yok
        yaz("ve")
        keyClick(Qt.Key_Backspace)
        yaz("Bu s")
        Sinama.harfYaz("ığüşöçİâ")
        Sinama.girisYontemi("^", "")
        Sinama.girisYontemi("", "ê")
        keyClick(Qt.Key_Return)
        keyClick(Qt.Key_Tab)   // yazı değil; odak kaçmaz
        keyClick(Qt.Key_Down)
        yaz("n v")
        const beklenen = onceki + "vBu sığüşöçİâê\nn v"
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === beklenen, 10000)
        compare(defterAlani(o).cursorPosition, beklenen.length)
        yaz("x")
        compare(defterAlani(o).text, beklenen + "x")
        tryVerify(() => isaretler().some(i => i.not === beklenen + "x"), 5000)
        compare(isaretler().length, veri.yol === "isaret" ? n : n + 1)   // vurgu yerinde, tek yeni not
        compare(o.oku.sira, sira)
        verify(!o.cubuk.acik)
    }

    // Bitmemiş yazı (ölü tuş, giriş yöntemi) sürerken odak değişmez: harf bozulmadan nota geçer.
    function test_alan_gelirken_bitmemis_yazi_bozulmaz() {
        const o = hazirla()
        keyClick(Qt.Key_N)
        Sinama.girisYontemi("^", "")
        tryVerify(() => o.ekran.defter.model.hazir, 10000)
        wait(400)
        compare(defterAlani(o), null)
        Sinama.girisYontemi("", "â")
        tryVerify(() => defterAlani(o) !== null, 5000)
        compare(defterAlani(o).text, "â")
    }

    // Not açılmadan kapatılan panel iz bırakmaz: taslak kurulmaz, sayfadaki geçici 📓 kalkar, odak geri çalınmaz.
    function test_alan_gelmeden_kapatinca_iz_kalmaz_data() {
        return [{ tag: "Esc", yol: "Esc" }, { tag: "Defter dugmesi", yol: "defterDugmesi" }, { tag: "panel", yol: "defterKapat" }]
    }
    function test_alan_gelmeden_kapatinca_iz_kalmaz(veri) {
        const o = hazirla()
        const derinlik = yigin.depth, model = o.ekran.defter.model
        keyClick(Qt.Key_N)
        yaz("abc")
        compare(defterAlani(o), null)
        if (veri.yol === "Esc")
            keyClick(Qt.Key_Escape)
        else
            mouseClick(findChild(o.ekran, veri.yol))
        verify(!o.ekran.defterGorunur && odaktaki(o) === o.ekran)
        compare(yigin.depth, derinlik)
        tryVerify(() => model.hazir, 10000)
        wait(300)
        verify(odaktaki(o) === o.ekran)
        tryVerify(() => o.sayfa.notIsaretleri.length === 0 && Sinama.okuyucuBosta(o.oku), 10000)
        compare(isaretler().length, 0)
        // Bırakılan yazı sonraki nota karışmaz.
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null, 10000)
        compare(defterAlani(o).text, "")
        compare(o.sayfa.notIsaretleri.length <= 1, true)
    }

    // Beklerken kelimeye basıp Lügat açılırsa kapalı panelde taslak kurulmaz; Lügat kapanınca not yerine gelir.
    function test_kapali_panelde_taslak_kurulmaz() {
        const o = hazirla()
        const model = o.ekran.defter.model
        keyClick(Qt.Key_N)
        tryVerify(() => o.sayfa.notIsaretleri.length === 1)
        const taslak = o.sayfa.notIsaretleri[0].anahtar
        o.ekran.kelimeAc(o.sayfa.kelimeAt(Qt.point(o.k[1].x, o.k[1].y)))
        verify(o.ekran.lugat.acik && !o.ekran.defterGorunur)
        tryVerify(() => model.hazir, 10000)
        wait(300)
        compare(model.notaKay(taslak), -1)
        keyClick(Qt.Key_Escape)
        verify(o.ekran.defterGorunur)
        tryVerify(() => defterAlani(o) !== null, 10000)
        compare(defterAlani(o).text, "")
    }

    // Gelmeyen not (o arada silindi): bekleme bitince odak okumaya döner, tuşlar yutulup kalmaz.
    function test_gelmeyen_notta_odak_okumaya_doner() {
        const o = hazirla()
        const panel = o.ekran.defter
        panel.beklemeSuresi = 400
        mouseClick(findChild(o.ekran, "defterDugmesi"))
        tryVerify(() => panel.model.hazir, 10000)
        panel.notaGitBekle("olmayan")
        verify(panel.odakta)
        yaz("a")
        tryVerify(() => !panel.odakta, 5000)
        verify(odaktaki(o) === o.ekran)
        verify(Bildirim.acik)   // yazılan yazının nota geçmediği söylenir
        verify(o.ekran.defterGorunur)
    }

    // Düğmeye çift basmak paneli kapatmaz; tek not, tek 📓.
    function test_sayfa_notu_dugmesine_cift_basinca_acik_kalir() {
        const o = hazirla()
        const d = findChild(o.ekran, "sayfaNotuDugmesi"), ara = Qt.styleHints.mouseDoubleClickInterval + 100
        mouseDoubleClickSequence(d)
        verify(o.ekran.defterGorunur && o.ekran.defter.odakta)
        yaz("a")
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "a", 10000)
        tryVerify(() => isaretler().length === 1 && isaretler()[0].not === "a", 5000)
        tryVerify(() => o.sayfa.notIsaretleri.length === 1 && o.sayfa.notIsaretleri[0].anahtar === isaretler()[0].anahtar, 5000)
        wait(ara)
        mouseClick(d)
        verify(!o.ekran.defterGorunur)
        // Defter artık hazır: alan ikinci basıştan önce de gelebilir. Boş not sayfası.
        keyClick(Qt.Key_Right)
        const ilk = o.oku.basiliNo
        while (o.oku.basiliNo === ilk || !Sinama.okuyucuBosta(o.oku)) {
            keyClick(Qt.Key_Right)
            tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        }
        wait(ara)
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null, 10000)
        mouseClick(d)
        verify(o.ekran.defterGorunur)
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("b")
        tryVerify(() => isaretler().length === 2, 5000)
    }

    // Alan açıkken düğmeye çift basıp hemen yazınca bütün harfler bu sayfanın notuna gider, komşu sayfanın notu değişmez.
    function test_acik_sayfa_notunda_cift_basip_yazinca_komsu_not_degismez_data() {
        return [{ tag: "hızlı", ara: 0 }, { tag: "yavaş", ara: 60 }]
    }
    function test_acik_sayfa_notunda_cift_basip_yazinca_komsu_not_degismez(v) {
        const o = hazirla()
        const d = findChild(o.ekran, "sayfaNotuDugmesi"), ara = Qt.styleHints.mouseDoubleClickInterval + 100
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("a")
        tryVerify(() => isaretler().length === 1 && isaretler()[0].not === "a", 5000)
        wait(ara)
        mouseClick(d)
        verify(!o.ekran.defterGorunur)
        const ilk = o.oku.basiliNo
        while (o.oku.basiliNo === ilk || !Sinama.okuyucuBosta(o.oku)) {
            keyClick(Qt.Key_Right)
            tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        }
        wait(ara)
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null, 10000)
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null, 10000)
        for (const h of "bcdefgh") {
            keyClick(h)
            if (v.ara > 0)
                wait(v.ara)
        }
        tryVerify(() => isaretler().length === 2, 5000)
        tryCompare(defterAlani(o), "text", "bcdefgh")
        tryVerify(() => isaretler().map(i => i.not).sort().join() === "a,bcdefgh", 5000)
    }

    // Panelden uzun not: açılınca ve yazarken imleç görünür alanda kalır (telefon denetiminde çıkan hata).
    function test_uzun_sayfa_notunda_imlec_gorunur() {
        const o = hazirla()
        const d = findChild(o.ekran, "sayfaNotuDugmesi"), panel = findChild(o.ekran, "defterPaneli")
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("x")
        tryVerify(() => isaretler().length === 1, 5000)
        keyClick(Qt.Key_Escape)
        const satirlar = []
        for (let i = 1; i <= 90; ++i)
            satirlar.push("satır " + i)
        verify(Sinama.isaretNotuDegistir(sozler, isaretler()[0].anahtar, satirlar.join("\n")))
        const imlecGorunur = () => {
            const a = defterAlani(o)
            if (!a)
                return false
            const r = a.mapToItem(panel.liste, a.cursorRectangle)
            return r.y >= 0 && r.y + r.height <= panel.liste.height
        }
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).height > panel.liste.height, 10000)
        const alan = defterAlani(o)
        compare(alan.cursorPosition, alan.length)
        tryVerify(imlecGorunur)
        wait(300)   // geç yerleşim kaydırmayı bozmasın
        verify(imlecGorunur(), "açılınca")
        for (let i = 0; i < 6; ++i) {
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_A)
            verify(imlecGorunur(), "sonda yazarken " + i)
        }
        wait(700)   // kaydolunca satır yeniden kurulsa da
        verify(imlecGorunur(), "kayıttan sonra")
        keyClick(Qt.Key_Home, Qt.ControlModifier)
        verify(imlecGorunur(), "başa gidince")
        keyClick(Qt.Key_B)
        verify(imlecGorunur(), "başta yazarken")
        keyClick(Qt.Key_End, Qt.ControlModifier)
        verify(imlecGorunur(), "sona dönünce")
    }

    // Sayfa çevrilince yazı eski sayfada kalır: yazılan not ilk sayfanın, ikinci sayfanın notu ayrı kayıt.
    function test_sayfaya_not_baska_sayfaya_yazilmaz() {
        const o = hazirla()
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("ilk")
        keyClick(Qt.Key_Escape)   // kaydı beklemeden
        tryVerify(() => o.ekran.activeFocus)
        const sira = o.oku.sira
        keyClick(Qt.Key_Right)
        tryVerify(() => o.oku.sira === sira + 1 && Sinama.okuyucuBosta(o.oku), 10000)
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "", 10000)
        yaz("iki")
        tryVerify(() => isaretler().length === 2 && isaretler().every(i => i.not.length === 3), 5000)
        const l = isaretler().slice().sort((a, b) => a.bas - b.bas)
        compare(l.map(i => i.not), ["ilk", "iki"])
    }

    // N seçim varken bugünkü "Not al"dır (seçimin alıntısıyla); Ctrl/Alt+N ve silme sorusu açıkken N bir şey yapmaz.
    function test_n_secimde_not_al() {
        const o = hazirla(6)
        keyClick(Qt.Key_N, Qt.ControlModifier)
        keyClick(Qt.Key_N, Qt.AltModifier)
        verify(!o.ekran.defterGorunur)
        surukle(o.sayfa, o.k, 1, 2)
        const secili = o.oku.secim.metin
        keyClick(Qt.Key_N)
        verify(!o.cubuk.acik)
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("bir")
        tryVerify(() => isaretler().length === 1, 5000)
        compare(isaretler()[0].secili, secili)
        keyClick(Qt.Key_Escape)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !o.ekran.defterGorunur)
        const vurgu = vurgulaVeAc(o, 4, 5)
        o.cubuk.kip = "silSorusu"
        keyClick(Qt.Key_N)
        verify(!o.ekran.defterGorunur)
        compare(o.cubuk.kip, "silSorusu")
        compare(isaretler().length, 2)
        verify(vurgu.length > 0)
    }

    // Çift sayfada (Defter'in sığmadığı 1440'ta da) sayfalar yerinde kalır: tek sayfaya düşülmez, yeniden dizilmez. Not son
    // basılan sayfanın, basılmadıysa solun; sağ sayfanın notunda kitap sola kayar ki sayfa panelin altında kalmasın.
    function test_sayfaya_not_cift_sayfada_data() {
        return [{ tag: "basılmadan: sol", bas: -1, sag: false }, { tag: "sola basınca", bas: 0, sag: false },
                { tag: "sağa basınca", bas: 1, sag: true }]
    }
    function test_sayfaya_not_cift_sayfada(veri) {
        const o = hazirla()
        Ayarlar.ciftSayfa = true
        tryVerify(() => o.oku.ciftSayfa && findChild(o.ekran, "ciftSayfa1").dolu && Sinama.okuyucuBosta(o.oku), 10000)
        // Aynı basılı sayfa iki yaprağa bölünmüşse notu da birdir: numaraları farklı iki yaprak aranır.
        const no = (i) => findChild(o.ekran, "ciftSayfaNo" + i).text
        for (let i = 0; i < 20 && (no(0) === no(1) || no(1) === ""); ++i) {
            const s = o.oku.sira
            keyClick(Qt.Key_Right)
            tryVerify(() => o.oku.sira > s && Sinama.okuyucuBosta(o.oku), 10000)
        }
        verify(no(0) !== no(1) && no(1) !== "", no(0) + " / " + no(1))
        const sagSayfa = findChild(o.ekran, "ciftSayfa1"), kitap = findChild(o.ekran, "kitapPaneli")
        const panel = findChild(o.ekran, "defterPaneli")
        const k = satirKelimeleri(sagSayfa, 1)
        verify(k.length > 0)
        if (veri.bas >= 0)   // sayfanın boş kenarına
            mouseClick(kitap, veri.bas === 0 ? 10 : kitap.width - 10, kitap.height - 10)
        const d = findChild(o.ekran, "ciftSayfaNotuDugmesi")
        compare(d.text, "Sayfa notu")
        compare(d.height, findChild(o.ekran, "ciftDefterDugmesi").height)
        const sira = o.oku.sira
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null, 10000)
        verify(o.oku.ciftSayfa && o.oku.sira === sira)
        tryVerify(() => !o.ekran.kagitKayiyor && panel.opacity === 1)
        const hedef = findChild(o.ekran, veri.sag ? "ciftSayfa1" : "ciftSayfa0")
        verify(hedef.mapToItem(o.ekran, 0, 0).x >= 0)
        verify(hedef.mapToItem(o.ekran, hedef.width, 0).x <= panel.x, "not alınan sayfa panelin altında")
        compare(findChild(panel, "defterNotYeri").text, "Not · s. " + findChild(o.ekran, veri.sag ? "ciftSayfaNo1" : "ciftSayfaNo0").text)
        yaz("not")
        tryVerify(() => isaretler().length === 1, 5000)
        compare(isaretler()[0].bas >= k[0].bas, veri.sag)
        // Öbür sayfaya basınca düğme kapatmaz, o sayfanın notunu açar; aynı düğme sonra kapatır.
        const obur = findChild(o.ekran, veri.sag ? "ciftSayfa0" : "ciftSayfa1")
        const yer = kitap.mapToItem(o.ekran, veri.sag ? kitap.width / 2 - 10 : kitap.width / 2 + 10, kitap.height - 10)
        verify(d.Accessible.checked)
        mouseClick(o.ekran, yer.x, yer.y)
        verify(!d.Accessible.checked)
        mouseClick(d)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "" && !o.ekran.kagitKayiyor, 10000)
        tryCompare(findChild(panel, "defterNotYeri"), "text",
                   "Not · s. " + findChild(o.ekran, veri.sag ? "ciftSayfaNo0" : "ciftSayfaNo1").text)
        verify(obur.mapToItem(o.ekran, obur.width, 0).x <= panel.x && obur.mapToItem(o.ekran, 0, 0).x >= 0)
        wait(Qt.styleHints.mouseDoubleClickInterval + 100)
        mouseClick(d)
        verify(!o.ekran.defterGorunur)
        tryVerify(() => Math.abs(kitap.x - (o.ekran.width - kitap.width) / 2) <= 1)
        verify(o.oku.ciftSayfa && o.oku.sira === sira)
        Ayarlar.ciftSayfa = false
    }

    // Dar pencerede (Main.qml en az 960) üst çubuk taşmaz, kitabın adı görünür kalır.
    function test_dar_pencerede_cubuk_tasmaz() {
        const o = hazirla()
        sinama.width = 960
        const l = findChild(o.ekran, "sayfaNotuDugmesi")
        tryVerify(() => o.ekran.width === 960 && l.mapToItem(o.ekran, l.width, 0).x <= 960 - 28 + 0.5, 3000)
        const geri = findChild(o.ekran, "geriDugmesi"), baslik = findChild(o.ekran, "ustKitapBasligi")
        verify(geri.mapToItem(o.ekran, 0, 0).x >= 28 - 0.5)
        verify(baslik.width >= 120, "başlık " + baslik.width)
        // Panel sayfanın yanında: metin örtülmez.
        mouseClick(l)
        tryVerify(() => defterAlani(o) !== null && !o.ekran.kagitKayiyor && Sinama.okuyucuBosta(o.oku), 10000)
        verify(o.sayfa.mapToItem(o.ekran, o.sayfa.width, 0).x <= findChild(o.ekran, "defterPaneli").x)
        keyClick(Qt.Key_Escape)
        sinama.width = 1440
    }

    // 📓'e basmak: Defter (kapalıysa açılır) o nota kayar, imleç notun sonunda. Klavyeyle de (Enter).
    function test_not_isaretine_basinca_defter_o_notta() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 1, 2)
        mouseClick(dugme(o.cubuk, "Not al"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("ilk soz")
        tryVerify(() => isaretler().length === 1, 5000)
        keyClick(Qt.Key_Escape)   // odak okumaya
        keyClick(Qt.Key_Escape)   // Defter kapanır
        tryVerify(() => !o.ekran.defterGorunur)
        const isaret = findChild(o.sayfa, "defterIsareti")
        tryVerify(() => isaret && isaret.visible)
        mouseClick(isaret)
        tryVerify(() => o.ekran.defterGorunur)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "ilk soz", 10000)
        compare(defterAlani(o).cursorPosition, "ilk soz".length)
        compare(o.ekran.defter.liste.currentIndex, o.ekran.defter.model.notaKay(isaretler()[0].anahtar))
        // Klavye: Enter.
        keyClick(Qt.Key_Escape)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !o.ekran.defterGorunur)
        isaret.forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "ilk soz", 10000)
    }

    // Not al ile "bir" yazılmış not, Defter kapalı; 📓 öğesini döndürür.
    function notluSayfa(o) {
        surukle(o.sayfa, o.k, 1, 2)
        mouseClick(dugme(o.cubuk, "Not al"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("bir")
        tryVerify(() => isaretler().length === 1, 5000)
        keyClick(Qt.Key_Escape)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !o.ekran.defterGorunur)
        let isaret = null
        tryVerify(() => (isaret = findChild(o.sayfa, "defterIsareti")) !== null && isaret.visible
                        && isaret.anahtar === isaretler()[0].anahtar && isaret.metin === "bir"
                        && Sinama.okuyucuBosta(o.oku), 10000)
        waitForRendering(o.sayfa)
        return isaret
    }

    // Düzeltme turu 1, I1 (P40): 📓 dipnot hapı gibi yer tutan kutucuk (en az 20 px, simge 14–16 px, yumuşak vurgu zemin);
    // basma alanı kendisi: hemen sağındaki kelimeye basmak Lügat'i açar, Defter'i değil.
    function test_not_isareti_sonraki_kelimeyi_ortmez() {
        const o = hazirla()
        const isaret = notluSayfa(o)
        verify(isaret.width >= 24 && isaret.height === isaret.width)
        const simge = findChild(isaret, "defterIsaretiSimgesi")
        verify(simge.boyut >= 14 && simge.boyut <= 16)
        verify(Qt.colorEqual(findChild(isaret, "defterIsaretiKutusu").color, o.ekran.palet.yumusakVurgu))
        // Kutunun sağındaki ilk kelime (aynı satır), gövdesinin ortasından.
        const y = isaret.y + isaret.height - 4
        let x = -1
        for (let dx = isaret.width + 1; dx < isaret.width + 60 && x < 0; dx += 2)
            if (o.sayfa.kelimeAt(Qt.point(isaret.x + dx, y)).kelime)
                x = isaret.x + dx + 3
        if (x < 0)
            skip("cümle satır sonunda bitiyor: sağda kelime yok")
        verify(!isaret.contains(isaret.mapFromItem(o.sayfa, x, y)))
        mouseClick(o.sayfa, x, y)
        tryVerify(() => o.ekran.lugat.acik, 3000)
        verify(!o.ekran.defterGorunur)
    }

    // İpucu notun ilk satırını satırın altında gösterir: üst satırı örtmez.
    function test_not_isareti_ipucu_ust_satiri_ortmez() {
        const o = hazirla()
        let isaret = notluSayfa(o)
        let ipucu = null
        tryVerify(() => {
            isaret = findChild(o.sayfa, "defterIsareti")
            mouseMove(isaret, isaret.width / 2 + 1, isaret.height / 2)
            ipucu = findChild(isaret, "defterIsaretiIpucu")
            return ipucu && ipucu.opened
        }, 5000)
        compare(ipucu.text, "bir")
        const ust = isaret.mapToItem(o.sayfa, 0, ipucu.y).y
        verify(ust >= isaret.veri.satirAlt, ust + " < " + isaret.veri.satirAlt)
    }

    // Düzeltme turu 2 (P41a): dokunmatik basma payı yalnız yukarı ve son harfe doğru; sonraki kelimenin üstüne taşmaz.
    // Sağdan sola satırda aynalanır (pay sağda, son harfin üstünde).
    Component {
        id: isaretBileseni
        DefterIsareti {}
    }
    function test_not_isareti_dokunma_payi_aynalanir() {
        for (const rtl of [false, true]) {
            const i = createTemporaryObject(isaretBileseni, sinama, {
                veri: { anahtar: "a", kutu: Qt.rect(200, 100, 22, 22), satirUst: 92, satirAlt: 130, metin: "x",
                        sagdanSola: rtl } })
            const p = findChild(i, "defterIsaretiDokunma")
            const r = p.mapToItem(sinama, 0, 0, p.width, p.height)
            // İleri yön (sonraki kelime): düğmenin kenarını geçmez; geri yön (son harf): en çok 8 px.
            if (rtl) {
                verify(r.x >= i.x - 0.5, "sağdan sola: pay sola taşıyor " + r.x)
                verify(r.x + r.width > i.x + i.width + 2 && r.x + r.width <= i.x + i.width + 8.5)
            } else {
                verify(r.x + r.width <= i.x + i.width + 0.5, "soldan sağa: pay sağa taşıyor " + (r.x + r.width))
                verify(r.x < i.x - 2 && r.x >= i.x - 8.5)
            }
            verify(r.y < i.y - 6)                          // yukarı (satır arası)
            verify(r.y + r.height <= i.y + i.height + 0.5)   // aşağı (alt satır) yok
        }
    }

    // P41a gerçek sayfada: 📓'ün sağındaki kelimenin başına (4 px içine) parmakla basmak Lügat'i açar, Defter'i değil.
    function test_not_isareti_dokunma_sonraki_kelimeye_tasmaz() {
        const o = hazirla()
        const isaret = notluSayfa(o)
        // Sağdaki ilk kelime (kutusu işaretin sağ kenarından sonra başlar); basış onun sol kenarının 4 px içine.
        let w = null
        for (let dx = isaret.width; dx < isaret.width + 60 && !w; dx += 1) {
            const d = o.sayfa.kelimeAt(Qt.point(isaret.x + dx, isaret.y + isaret.height - 4))
            if (d.kelime && d.sinir.x >= isaret.x + isaret.width - 0.5)
                w = d
        }
        if (!w)
            skip("cümle satır sonunda bitiyor: sağda kelime yok")
        const x = w.sinir.x + 4, y = w.sinir.y + w.sinir.height / 2
        const pay = findChild(isaret, "defterIsaretiDokunma")
        verify(!pay.contains(pay.mapFromItem(o.sayfa, x, y)))
        const t = touchEvent(o.sayfa)
        t.press(0, o.sayfa, x, y)
        t.commit()
        t.release(0, o.sayfa, x, y)
        t.commit()
        const tani = "çubuk " + o.cubuk.acik + " kip " + o.cubuk.kip + " işaret '" + o.sayfa.isaretAt(Qt.point(x, y)).anahtar
                     + "' nokta " + o.sayfa.noktadaki(Qt.point(x, y)).tur + " kelime " + o.sayfa.kelimeAt(Qt.point(x, y)).kelime
        tryVerify(() => o.ekran.lugat.acik, 5000, "Lügat açılmadı: " + w.kelime + " / " + tani)
        verify(!o.ekran.defterGorunur)
    }

    // Düzeltme turu 3 (R2-m3): dokunuş basılıyken farenin düğmesiz konumu gelir (pencerenin kare başında yinelediği eski
    // fare yeri; test_not_isareti_dokunma_sonraki_kelimeye_tasmaz'ın 30 koşuda bir düşmesinin nedeni): sürükleme sayılmaz,
    // seçim ve çubuk açılmaz; dokunuş Lügat'ı açar.
    function test_dokunus_sirasinda_dugmesiz_fare_surukleme_degil() {
        const o = hazirla()
        const a = o.k[0], z = o.k[3]
        const x = (a.sol + a.sag) / 2
        const t = touchEvent(o.sayfa)
        t.press(0, o.sayfa, x, a.y)
        t.commit()
        mouseMove(o.sayfa, z.sag, z.y)
        t.release(0, o.sayfa, x, a.y)
        t.commit()
        tryVerify(() => o.ekran.lugat.acik, 5000, "Lügat açılmadı; çubuk " + o.cubuk.acik)
        verify(!o.cubuk.acik)
        verify(o.oku.secim.sinir === undefined)
    }

    // P41b: ipucu geçici katman (alt satırı örtebilir) ama kâğıdın içinde kalır: yatayda kâğıt kenarlarına (8 px)
    // kıstırılır, sayfa düğmesine değmez; kâğıdın altına sığmazsa satırın üstünde açılır.
    function test_not_isareti_ipucu_kagitta_kalir() {
        const o = hazirla()
        const kagit = findChild(o.ekran, "kagit")
        const dugme = findChild(o.ekran, "tekSonrakiDugmesi")
        verify(o.sayfa.ipucuKabi !== null)
        const alan = o.sayfa.ipucuKabi.mapToItem(null, o.sayfa.ipucuAlani.x, o.sayfa.ipucuAlani.y,
                                                o.sayfa.ipucuAlani.width, o.sayfa.ipucuAlani.height)
        const k = kagit.mapToItem(null, 0, 0, kagit.width, kagit.height)
        fuzzyCompare(alan.x, k.x, 1)
        fuzzyCompare(alan.width, k.width, 1)
        const uzun = "Bu notun ilk satırı ipucuna sığmayacak kadar uzun, iki satıra bölünür ve sonunda üç nokta olur."
        // İşaretler metin sütununun (kırpan pencere) içinde: sağ ucunda, sol ucunda ve görünen alt kenarında.
        const pencere = findChild(o.ekran, "tekPencere")
        const g = pencere.mapToItem(null, 0, 0, pencere.width, pencere.height)
        const yerler = [o.sayfa.mapFromItem(null, g.x + g.width - 30, g.y + 120),
                        o.sayfa.mapFromItem(null, g.x + 6, g.y + 120),
                        o.sayfa.mapFromItem(null, g.x + g.width / 2, g.y + g.height - 60)]
        for (const p of yerler) {
            const i = createTemporaryObject(isaretBileseni, o.sayfa, {
                veri: { anahtar: "a", kutu: Qt.rect(p.x, p.y, 22, 22), satirUst: p.y - 8, satirAlt: p.y + 30,
                        metin: uzun, sagdanSola: false },
                palet: o.ekran.palet, ipucuKabi: o.sayfa.ipucuKabi, ipucuAlani: o.sayfa.ipucuAlani })
            const ipucu = findChild(i, "defterIsaretiIpucu")
            tryVerify(() => {
                mouseMove(i, i.width / 2 + 1, i.height / 2)
                return ipucu.opened
            }, 5000)
            const r = i.mapToItem(null, ipucu.x, ipucu.y, ipucu.width, ipucu.height)
            verify(r.x >= k.x + 8 - 0.5 && r.x + r.width <= k.x + k.width - 8 + 0.5,
                   "yatayda kâğıt dışı: " + r.x + "–" + (r.x + r.width) + " / " + k.x + "–" + (k.x + k.width))
            verify(r.y >= k.y + 8 - 0.5 && r.y + r.height <= k.y + k.height - 8 + 0.5,
                   "dikeyde kâğıt dışı: " + r.y + "–" + (r.y + r.height) + " / " + k.y + "–" + (k.y + k.height))
            if (dugme.visible) {
                const d = dugme.mapToItem(null, 0, 0, dugme.width, dugme.height)
                verify(r.x + r.width < d.x || r.x > d.x + d.width || r.y + r.height < d.y || r.y > d.y + d.height)
            }
            mouseMove(o.sayfa, 2, 2)
            tryVerify(() => !ipucu.visible)
            i.destroy()
            wait(0)
        }
    }

    // Düzeltme turu 3 (R2-m1): seçim çubuğu açıkken eşitlemeyle aynı bölüme (aynı satıra) notlu vurgu gelir: bölüm
    // yerinde yeniden dizilir, seçim durur, çubuk kapanmaz ve seçimin yeni yerine taşınır.
    function test_uzak_not_gelince_secim_cubugu_kalir() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 2, 3)
        tryVerify(() => o.cubuk.acik)
        const once = o.oku.secim
        verify(once.sinir !== undefined)
        verify(Sinama.isaretYaz(o.oku, o.oku.bolum, o.k[0].bas, o.k[0].son, "highlight", "telefondan") !== "")
        tryVerify(() => {
            const s = o.oku.secim
            return Sinama.okuyucuBosta(o.oku) && s.sinir !== undefined && findChild(o.sayfa, "defterIsareti") !== null
                   && (Math.abs(s.sinir.x - once.sinir.x) > 1 || Math.abs(s.sinir.y - once.sinir.y) > 1)
        }, 10000)
        verify(o.cubuk.acik)
        compare(o.oku.secim.bas, once.bas)
        compare(o.oku.secim.son, once.son)
        const r = o.ekran.ekranda(o.sayfa, o.oku.secim.sinir)
        tryVerify(() => Math.abs(o.cubuk.hedef.x - r.x) < 1 && Math.abs(o.cubuk.hedef.y - r.y) < 1, 3000,
                  "çubuk eski yerde: " + o.cubuk.hedef.x + "," + o.cubuk.hedef.y + " / " + r.x + "," + r.y)
    }

    // R3-m1 (Görev 9b): çift sayfada seçim (📓 satırı uzatınca) öbür sayfaya kaymış olabilir: yerinde dizgiden sonra çubuk
    // seçimin gösterildiği sayfa öğesinden yerleşir (eski öğeden değil). Seçim sağ sayfada, eski öğe sol.
    SignalSpy { id: yerindeCasusu; signalName: "yerindeDizildi" }
    function test_uzak_not_cift_sayfada_cubuk_secimin_sayfasinda() {
        const o = hazirla()
        Ayarlar.ciftSayfa = true
        tryVerify(() => o.oku.ciftSayfa && findChild(o.ekran, "ciftSayfa1").dolu, 10000)
        tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        const sol = findChild(o.ekran, "ciftSayfa0"), sag = findChild(o.ekran, "ciftSayfa1")
        const k = satirKelimeleri(sag, 3)
        verify(k.length >= 3, "sağ sayfada satır yok")
        surukle(sag, k, 1, 2)
        tryVerify(() => o.cubuk.acik && o.cubuk.kip === "secim")
        compare(o.oku.secim.sira, o.oku.sira + 1)
        o.ekran.secimOgesi = sol   // 📓 kaydırmasından önceki (yanlış) öğe
        yerindeCasusu.target = o.oku
        yerindeCasusu.clear()
        const ks = satirKelimeleri(sol, 2)
        verify(Sinama.isaretYaz(o.oku, o.oku.bolum, ks[0].bas, ks[0].son, "highlight", "telefondan") !== "")
        tryVerify(() => yerindeCasusu.count > 0 && Sinama.okuyucuBosta(o.oku), 10000)
        verify(o.cubuk.acik)
        compare(o.ekran.secimOgesi, o.oku.secim.sira === o.oku.sira ? sol : sag)
        const r = o.ekran.ekranda(o.ekran.secimOgesi, o.oku.secim.sinir)
        tryVerify(() => Math.abs(o.cubuk.hedef.x - r.x) < 1 && Math.abs(o.cubuk.hedef.y - r.y) < 1, 3000,
                  "çubuk " + o.cubuk.hedef.x + "," + o.cubuk.hedef.y + " / seçim " + r.x + "," + r.y)
        verify(o.cubuk.hedef.x >= o.ekran.ekranda(sag, Qt.rect(0, 0, 1, 1)).x - 1, "çubuk sağ sayfada değil")
        Ayarlar.ciftSayfa = false
    }

    // R3-m1: açık vurgu menüsü, eşitlemeyle komşu bölüme (bellekteki ± 1) not gelince kapanmaz; kendi bölümüne gelince
    // kapanır (işaretin yeri değişmiş olabilir).
    function test_komsu_bolume_not_gelince_vurgu_menusu_kalir() {
        const o = hazirla()
        const anahtar = vurgulaVeAc(o, 1, 2)
        const b = o.oku.bolum
        yerindeCasusu.target = o.oku
        yerindeCasusu.clear()
        const komsu = b + 1
        verify(Sinama.isaretYaz(o.oku, komsu, 40, 60, "highlight", "komşuya telefondan") !== "")
        tryVerify(() => yerindeCasusu.count > 0 && Sinama.okuyucuBosta(o.oku), 10000, "komşu bölüm dizilmedi")
        compare(yerindeCasusu.signalArguments[0][0], komsu)
        verify(o.cubuk.acik)
        compare(o.cubuk.kip, "isaret")
        compare(o.cubuk.isaretAnahtari, anahtar)
        yerindeCasusu.clear()
        verify(Sinama.isaretYaz(o.oku, b, o.k[3].bas, o.k[3].son, "highlight", "aynı bölüme") !== "")
        tryVerify(() => yerindeCasusu.count > 0, 10000)
        verify(!o.cubuk.acik)
    }

    // R3-m4: dokunarak sürükleme seçim yapar (dokunuştan üretilen fare hareketi sol düğme taşır): çubuk seçim kipinde açılır,
    // seçim ilk kelimenin başından son kelimenin sonuna.
    function test_dokunarak_surukleyince_secim_olur() {
        const o = hazirla()
        const a = o.k[0], z = o.k[3]
        const t = touchEvent(o.sayfa)
        t.press(0, o.sayfa, a.sol, a.y)
        t.commit()
        for (let i = 1; i <= 4; ++i) {
            t.move(0, o.sayfa, a.sol + (z.sag - a.sol) * i / 4, a.y + (z.y - a.y) * i / 4)
            t.commit()
        }
        t.release(0, o.sayfa, z.sag, z.y)
        t.commit()
        tryVerify(() => o.cubuk.acik, 3000, "çubuk açılmadı")
        compare(o.cubuk.kip, "secim")
        compare(o.oku.secim.bas, a.bas)
        compare(o.oku.secim.son, z.son)
        verify(!o.ekran.lugat.acik)
    }

    // Düzeltme turu 3 (P42): bölüm notunun 📓'ü bölüm başlığının sonunda; basınca Defter o notta. Notlar'ın "Yeni not"u
    // (IsaretlerModeli.yeniNot; kitabın kayıtlı konumunun bölümünde) ve eşitlemeyle gelen bölüm notu.
    Component {
        id: isaretlerModeliBileseni
        IsaretlerModeli {}
    }
    function bolumNotuIsareti(o, anahtar) {
        let isaret = null
        tryVerify(() => (isaret = findChild(o.sayfa, "defterIsareti")) !== null && isaret.visible
                        && isaret.anahtar === anahtar && Sinama.okuyucuBosta(o.oku), 10000)
        return isaret
    }
    function test_bolum_notu_isaretine_basinca_defter_o_notta() {
        const o = hazirla()
        const m = createTemporaryObject(isaretlerModeliBileseni, sinama, { kitap: sozler })
        m.yeniNot("yeni bölüm notu")
        let bolumNotlari = []
        tryVerify(() => (bolumNotlari = isaretler().filter(i => i.tur === "section")).length === 1, 5000)
        const a = bolumNotlari[0].anahtar
        o.oku.bolumBasinaGit()
        let isaret = bolumNotuIsareti(o, a)
        verify(isaret.y < 160, "başlıkta değil: y " + isaret.y)
        mouseClick(isaret)
        tryVerify(() => o.ekran.defterGorunur)
        tryVerify(() => o.ekran.defter.liste.currentIndex === o.ekran.defter.model.notaKay(a), 10000)
        keyClick(Qt.Key_Escape)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !o.ekran.defterGorunur)
        // Eşitlemeyle gelen bölüm notu, sonraki bölüm.
        const sonraki = o.oku.bolum + 1
        o.oku.konumaGit(sonraki, 0)
        tryVerify(() => o.oku.bolum === sonraki && Sinama.okuyucuBosta(o.oku), 10000)
        const b = Sinama.isaretYaz(o.oku, sonraki, 50, 50, "section", "telefondan bölüm notu")
        verify(b !== "")
        isaret = bolumNotuIsareti(o, b)
        verify(isaret.y < 160, "başlıkta değil: y " + isaret.y)
        compare(isaret.metin, "telefondan bölüm notu")
    }

    // Düzeltme turu 1, Mi-1: pencere etkinliğini yitirince (Alt-Tab) boş taslak bırakılmaz; dönünce odak taslakta.
    function test_pencere_odagi_gidince_taslak_kalir() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 1, 2)
        mouseClick(dugme(o.cubuk, "Not al"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        tryVerify(() => o.sayfa.notIsaretleri.length === 1)
        const pencere = sinama.Window.window
        const baska = Qt.createQmlObject("import QtQuick; Window { width: 120; height: 80; visible: true }", sinama)
        baska.requestActivate()
        let gecti = false
        for (let i = 0; i < 40 && !gecti; ++i) {
            wait(50)
            gecti = !pencere.active
        }
        if (!gecti) {
            baska.destroy()
            pencere.requestActivate()   // sonraki sınamalar etkin pencerede (etkin değilken boş taslak bilerek kalır)
            skip("bu platformda pencere etkinliği değişmiyor")
        }
        wait(200)
        compare(o.sayfa.notIsaretleri.length, 1)
        verify(o.ekran.defter.model.notaKay(o.sayfa.notIsaretleri[0].anahtar) >= 0)
        pencere.requestActivate()
        tryVerify(() => pencere.active, 3000)
        tryVerify(() => defterAlani(o) !== null, 3000)
        baska.destroy()
    }

    // Aynı kitap sayfasında not varken Not al yeni kayıt açmaz (§7.9): o notun sonunda yazılır.
    function test_not_al_ayni_sayfada_notun_devami() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 0, 1)
        mouseClick(dugme(o.cubuk, "Not al"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("bir")
        tryVerify(() => isaretler().length === 1, 5000)
        keyClick(Qt.Key_Escape)
        tryVerify(() => o.ekran.activeFocus)
        surukle(o.sayfa, o.k, 2, 3)
        mouseClick(dugme(o.cubuk, "Not al"))
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "bir", 10000)
        compare(defterAlani(o).cursorPosition, 3)
        yaz(" iki")
        tryVerify(() => isaretler().length === 1 && isaretler()[0].not === "bir iki", 5000)
        // Yeni seçimin geçici 📓'ü kalmaz: tek not, tek işaret.
        tryVerify(() => o.sayfa.notIsaretleri.length === 1 && o.sayfa.notIsaretleri[0].anahtar === isaretler()[0].anahtar)
    }

    // Sürüklemeden sonra araç ipucu: fare altındaki söz bırakışta yenilenir, çubuk açıkken ipucu gösterilmez.
    function test_surukleme_sonrasi_ipucu_yok() {
        const o = hazirla()
        const fare = findChild(o.sayfa, "sayfaFaresi")
        const anlam = (x, y) => o.sayfa.noktadaki(Qt.point(x, y)).anlam
        let m = -1
        for (let i = 0; i + 1 < o.k.length && m < 0; ++i)
            if (anlam(o.k[i].x, o.k[i].y).length > 0 && anlam(o.k[i].x, o.k[i].y) !== anlam(o.k[i + 1].sag, o.k[i + 1].y))
                m = i
        verify(m >= 0, "anlamlı söz yok")
        // Önceki sınamanın üstüne gelme durumu kalabiliyor: önce başka bir öğenin üstüne (üst köşe), sonra söze.
        mouseMove(sinama, 2, 2)
        mouseMove(o.sayfa, o.k[m].x, o.k[m].y)
        compare(fare.alti.anlam, anlam(o.k[m].x, o.k[m].y))
        verify(fare.containsMouse, "containsMouse")
        verify(fare.ipucuGorunur)
        surukle(o.sayfa, o.k, m, m + 1)
        verify(o.cubuk.acik)
        compare(fare.alti.anlam, anlam(o.k[m + 1].sag, o.k[m + 1].y))
        fuzzyCompare(fare.anlamNoktasi.x, o.k[m + 1].sag, 3)   // ipucunun yeri de bırakılan söz
        fuzzyCompare(fare.anlamNoktasi.y, o.k[m + 1].y, 3)
        verify(!fare.ipucuGorunur)
        keyClick(Qt.Key_Escape)
        verify(!o.cubuk.acik)
        mouseMove(o.sayfa, o.k[m].x, o.k[m].y)
        verify(fare.ipucuGorunur)
    }

    // Üst çubuğa ya da Lügat paneline basmak çubuğu kapatır; çubuk Lügat panelinin üstüne çıkmaz (kâğıdın panelin
    // bıraktığı kısmına sıkışır).
    function test_cubuk_ust_cubuk_ve_lugat_paneli() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 0, 1)
        verify(o.cubuk.acik)
        mouseClick(findChild(o.ekran, "ustBaslik"))
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        // Lügat paneli: kelimeye basınca açılır; çubuk açıkken panele basmak kapatır.
        mouseClick(o.sayfa, o.k[2].x, o.k[2].y)
        tryVerify(() => o.ekran.lugat.acik)
        const panel = findChild(o.ekran, "lugatPaneli")
        tryCompare(panel, "opacity", 1, 2000)
        tryVerify(() => !o.ekran.kagitKayiyor)
        const k = satirKelimeleri(o.sayfa, 2)
        surukle(o.sayfa, k, 0, 1)
        verify(o.cubuk.acik)
        mouseClick(panel, panel.width / 2, panel.height - 20)
        verify(!o.cubuk.acik)
        verify(o.ekran.lugat.acik)
        // Çift sayfada panel kitabın üstündedir: çubuk panelin solunda kalır.
        Ayarlar.ciftSayfa = true
        tryVerify(() => o.oku.ciftSayfa && findChild(o.ekran, "ciftSayfa1").dolu, 10000)
        tryVerify(() => !o.ekran.kagitKayiyor)
        verify(o.ekran.kagitAlani.x + o.ekran.kagitAlani.width <= panel.x)
        o.cubuk.ac("secim", Qt.rect(panel.x + 40, 300, 60, 24), "")
        yerles(o.cubuk)
        verify(o.cubuk.x + o.cubuk.width <= panel.x - 8, (o.cubuk.x + o.cubuk.width) + " > " + panel.x)
        o.cubuk.kapat()
        Ayarlar.ciftSayfa = false
    }

    // Tıklama sırası: dipnot işareti çizilen işaretten önce gelir (işaretin içindeki dipnot açılır, menü açılmaz).
    function test_dipnot_isaretten_once() {
        Varlik.kulliyatGerek(sinama)
        Gezgin.kok(bosEkran)
        Gezgin.ac("Okuma", { kitap: sozler })
        tryVerify(() => yigin.currentItem && yigin.currentItem.objectName === "okumaEkrani", 5000)
        const ekran = yigin.currentItem
        const sayfa = findChild(ekran, "tekSayfa")
        tryVerify(() => ekran.okuyucu.hazir && sayfa.dolu, 10000)
        tryVerify(() => !yigin.busy)
        const cubuk = findChild(ekran, "secimCubugu")
        const dipnotlar = []
        for (let y = 4; y < sayfa.height && dipnotlar.length < 200; y += 3)
            for (let x = 2; x < sayfa.width; x += 2)
                if (sayfa.noktadaki(Qt.point(x, y)).tur === "dipnot")
                    dipnotlar.push(Qt.point(x, y))
        verify(dipnotlar.length > 0, "dipnot işareti yok")
        // İşaret: dipnot işaretini ve önceki birkaç harfi kapsar.
        const h = sayfa.hamAt(dipnotlar[0])
        verify(h >= 0)
        ekran.okuyucu.secimAyarla(sayfa.bolum, Math.max(0, h - 12), h + 1)
        cubuk.isaretci.vurgula(0)
        // İşaret çapalanınca dipnot işaretinin yanında (işaretin kendi harfinde) bulunur; dipnot işareti de aralığında.
        const p = dipnotlar[0]
        let yan = null
        tryVerify(() => {
            for (let dx = 2; dx < 80 && !yan; dx += 2)
                if (sayfa.isaretAt(Qt.point(p.x + dx, p.y)).anahtar !== undefined)
                    yan = Qt.point(p.x + dx, p.y)
            return yan !== null
        }, 5000, "işaret çizilmedi")
        compare(isaretler().length, 1)
        verify(isaretler()[0].bas <= h && h < isaretler()[0].son, "dipnot işareti işaretin dışında")
        mouseClick(sayfa, p.x, p.y)
        const dp = findChild(ekran, "dipnotPenceresi")
        tryVerify(() => dp.opened)
        verify(!cubuk.acik)
        dp.close()
        tryVerify(() => !dp.visible)
        // İşaretin dipnot olmayan yeri menüyü açar.
        mouseClick(sayfa, yan.x, yan.y)
        verify(cubuk.acik)
        compare(cubuk.kip, "isaret")
        verify(!dp.visible)
    }

    // Vurguyu (tek basışla) yapar, çapalanınca üstüne basıp vurgu menüsünü açar. İşaretin anahtarı.
    function vurgulaVeAc(o, a, b) {
        surukle(o.sayfa, o.k, a, b)
        tryVerify(() => o.cubuk.acik)
        mouseClick(dugme(o.cubuk, "Vurgula"))
        const anahtar = isaretler().filter(i => i.bas === o.k[a].bas)[0].anahtar
        menuAc(o, a, anahtar)
        return anahtar
    }
    function menuAc(o, a, anahtar) {
        tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        tryVerify(() => o.sayfa.isaretAt(Qt.point(o.k[a].x, o.k[a].y)).anahtar === anahtar, 5000)
        mouseClick(o.sayfa, o.k[a].x, o.k[a].y)
        tryVerify(() => o.cubuk.acik && o.cubuk.kip === "isaret")
        yerles(o.cubuk)
    }

    // Vurguya basınca (§7.10): not işareti (notsuzda çizgi, notluda dolu defter) · 6 renk (mevcut yuva halkalı) · Lügat ·
    // Kopyala · Sil. Renk yerinde değişir. Not işareti → Defter vurgunun notunda (kendi kaydı, renk kalır), imleç sonda.
    function test_vurguya_basinca_not_isareti() {
        const o = hazirla()
        const anahtar = vurgulaVeAc(o, 1, 2)
        compare(o.cubuk.isaretAnahtari, anahtar)
        verify(!o.ekran.lugat.acik)   // işaret kelimeden önce gelir
        compare(dugmeMetinleri(o.cubuk), ["Lügat", "Kopyala", "Sil"])
        const isaret = findChild(o.cubuk, "cubukNotIsareti")
        verify(isaret.visible)
        verify(!isaret.dolu)
        compare(isaret.Accessible.name, "Vurguya not yaz")
        verify(isaret.width >= 36 && isaret.height >= 36)
        // Sıra: not işareti, renkler, düğmeler (soldan sağa).
        const n0 = findChild(o.cubuk, "renkNoktasi0")
        verify(isaret.mapToItem(o.cubuk, 0, 0).x < n0.mapToItem(o.cubuk, 0, 0).x)
        verify(n0.mapToItem(o.cubuk, 0, 0).x < dugme(o.cubuk, "Lügat").mapToItem(o.cubuk, 0, 0).x)
        for (let i = 0; i < 6; ++i)
            compare(findChild(o.cubuk, "renkNoktasi" + i).secili, i === 0, "yuva " + i)
        compare(n0.halka.border.width, 2)
        verify(Qt.colorEqual(n0.halka.border.color, Tema.zemin))
        compare(n0.Accessible.name, "Sarı, seçili")
        compare(findChild(o.cubuk, "renkNoktasi3").Accessible.name, "Mavi")
        // Renk değişimi: aynı anahtar, yuva 4.
        bas(o.cubuk, "renkNoktasi4")
        verify(!o.cubuk.acik)
        compare(isaretler().length, 1)
        compare(isaretler()[0].anahtar, anahtar)
        compare(isaretler()[0].renk, "@highlight-slot:4:40")
        menuAc(o, 1, anahtar)
        compare(findChild(o.cubuk, "renkNoktasi4").secili, true)
        compare(o.oku.secim.bas, isaretler()[0].bas)
        compare(o.oku.secim.son, isaretler()[0].son)
        mouseClick(findChild(o.cubuk, "cubukNotIsareti"))
        verify(!o.cubuk.acik)
        tryVerify(() => defterAlani(o) !== null, 10000)
        compare(defterAlani(o).text, "")
        yaz("not")
        tryVerify(() => isaretler()[0].not === "not", 5000)
        compare(isaretler().length, 1)
        compare(isaretler()[0].anahtar, anahtar)
        compare(isaretler()[0].renk, "@highlight-slot:4:40")
        keyClick(Qt.Key_Escape)
        tryVerify(() => o.ekran.activeFocus)
        menuAc(o, 1, anahtar)
        verify(findChild(o.cubuk, "cubukNotIsareti").dolu)
        compare(findChild(o.cubuk, "cubukNotIsareti").Accessible.name, "Vurgunun notu")
        mouseClick(findChild(o.cubuk, "cubukNotIsareti"))
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "not", 10000)
        compare(defterAlani(o).cursorPosition, 3)   // imleç notun sonunda
    }

    // İşaretten yazılan not Defter'de vurgunun renginde: kenar doygun ton, zemin aynı rengin açığı, yazı mürekkep; üstünde
    // alıntının ilk satırı; ekran okuyucu rengi adıyla söyler. Renk değişince notun rengi de değişir.
    function test_isaretten_yazilan_not_dogru_renkte() {
        const o = hazirla(6)
        surukle(o.sayfa, o.k, 0, 0)   // ilk vurgu yuva 0 olur; notu ikincisine
        mouseClick(dugme(o.cubuk, "Vurgula"))
        tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        const anahtar = vurgulaVeAc(o, 2, 3)
        compare(isaretler().filter(i => i.anahtar === anahtar)[0].renk, "@highlight-slot:1:40")
        mouseClick(findChild(o.cubuk, "cubukNotIsareti"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("renkli not")
        tryVerify(() => isaretler().filter(i => i.anahtar === anahtar)[0].not === "renkli not", 5000)
        const d = o.ekran.defter
        let satir = null
        tryVerify(() => (satir = d.liste.itemAtIndex(d.model.notaKay(anahtar))) !== null && satir.renkYuvasi === 1, 5000)
        const zemin = findChild(satir, "notAlaniZemini")
        verify(Qt.colorEqual(zemin.border.color, d.palet.vurguKenarlari[1]), "" + zemin.border.color)
        verify(Qt.colorEqual(zemin.color, d.palet.vurguZeminleri[1]), "" + zemin.color)
        verify(Qt.colorEqual(defterAlani(o).color, d.palet.govde))   // yazı mürekkep renginde, renkli değil
        verify(Qt.colorEqual(findChild(satir, "notSimgesi").renk, d.palet.vurguKenarlari[1]))
        const alinti = findChild(satir, "notAlintisi")
        verify(alinti.visible)
        compare(alinti.satirSayisi, 1)
        verify(Qt.colorEqual(alinti.cizgiRengi, d.palet.vurguKenarlari[1]))
        verify(defterAlani(o).Accessible.name.startsWith("Gül vurgunun notu, "), defterAlani(o).Accessible.name)
        keyClick(Qt.Key_Escape)
        tryVerify(() => o.ekran.activeFocus)
        menuAc(o, 2, anahtar)
        bas(o.cubuk, "renkNoktasi3")
        tryVerify(() => (satir = d.liste.itemAtIndex(d.model.notaKay(anahtar))) !== null && satir.renkYuvasi === 3, 5000)
        tryVerify(() => Qt.colorEqual(findChild(satir, "notAlaniZemini").border.color, d.palet.vurguKenarlari[3]))
        // Vurgusuz not renksiz kalır.
        surukle(o.sayfa, o.k, 5, 5)
        mouseClick(dugme(o.cubuk, "Not al"))
        tryVerify(() => defterAlani(o) !== null && defterAlani(o).text === "", 10000)
        yaz("duz")
        tryVerify(() => isaretler().some(i => i.not === "duz"), 5000)
    }

    // Notlu vurguyu silmede soru (§7.10): "Bu vurgunun notu da silinecek. Silinsin mi?" Hayır menüye döner (vurgu ve not
    // durur), Evet ikisini siler. Notsuz vurgu sormadan silinir. Klavye: Delete sorar, Esc hayır, Enter evet.
    function test_notlu_vurguyu_silmede_soru() {
        const o = hazirla(6)
        const anahtar = vurgulaVeAc(o, 0, 1)
        mouseClick(findChild(o.cubuk, "cubukNotIsareti"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("kalsin mi")
        tryVerify(() => isaretler().length === 1 && isaretler()[0].not === "kalsin mi", 5000)
        keyClick(Qt.Key_Escape)
        tryVerify(() => o.ekran.activeFocus)
        menuAc(o, 0, anahtar)
        mouseClick(dugme(o.cubuk, "Sil"))
        verify(o.cubuk.acik)
        compare(o.cubuk.kip, "silSorusu")
        compare(findChild(o.cubuk, "cubukSilSorusuMetni").text, "Bu vurgunun notu da silinecek. Silinsin mi?")
        verify(!findChild(o.cubuk, "renkNoktalari").visible && !findChild(o.cubuk, "cubukDugmeleri").visible)
        compare(findChild(o.cubuk, "cubukSilEvet").Accessible.name, "Evet, vurguyu ve notunu sil")
        compare(isaretler().length, 1)
        bas(o.cubuk, "cubukSilHayir")
        compare(o.cubuk.kip, "isaret")
        verify(o.cubuk.acik)
        compare(isaretler().length, 1)
        // Klavye: Delete → soru (ekran okuyucuya duyurulur), Esc → menü; Enter varsayılan Vazgeç (m5); E → silinir.
        keyClick(Qt.Key_Delete)
        compare(o.cubuk.kip, "silSorusu")
        compare(o.cubuk.sonDuyuru, "Bu vurgunun notu da silinecek. Silinsin mi? Evet için E, vazgeçmek için Enter ya da Esc.")
        keyClick(Qt.Key_Escape)
        compare(o.cubuk.kip, "isaret")
        verify(o.cubuk.acik)
        keyClick(Qt.Key_Delete)
        keyClick(Qt.Key_Return)
        compare(o.cubuk.kip, "isaret")
        compare(isaretler().length, 1)
        keyClick(Qt.Key_Delete)
        keyClick(Qt.Key_E)
        verify(!o.cubuk.acik)
        tryCompare(isaretler(), "length", 0)
        // Notsuz vurgu sormadan.
        tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        const notsuz = vurgulaVeAc(o, 3, 4)
        mouseClick(dugme(o.cubuk, "Sil"))
        verify(!o.cubuk.acik)
        tryCompare(isaretler(), "length", 0)
        tryVerify(() => o.sayfa.isaretAt(Qt.point(o.k[3].x, o.k[3].y)).anahtar === undefined, 5000)
        // Klavyeyle renk ve not: 3 → yuva 2; N → Defter.
        const k2 = vurgulaVeAc(o, 3, 4)
        keyClick(Qt.Key_3)
        verify(!o.cubuk.acik)
        tryVerify(() => isaretler().length === 1 && isaretler()[0].renk === "@highlight-slot:2:40")
        menuAc(o, 3, k2)
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null, 10000)
    }

    // m6 (düzeltme turu 1): vurgu menüsüne klavyeyle ulaşılır. V gösterilen sayfanın vurgularında sırayla gezer (metin
    // sırasıyla, sonda başa döner), menüyü açar ve vurguyu ekran okuyucuya duyurur.
    function test_klavyeyle_vurgu_menusu() {
        const o = hazirla(6)
        surukle(o.sayfa, o.k, 0, 0)
        mouseClick(dugme(o.cubuk, "Vurgula"))
        tryVerify(() => Sinama.okuyucuBosta(o.oku), 10000)
        surukle(o.sayfa, o.k, 3, 4)
        mouseClick(dugme(o.cubuk, "Vurgula"))
        tryVerify(() => Sinama.okuyucuBosta(o.oku) && o.sayfa.isaretAt(Qt.point(o.k[3].x, o.k[3].y)).anahtar !== undefined, 10000)
        const ilk = isaretler().filter(i => i.bas === o.k[0].bas)[0].anahtar
        const ikinci = isaretler().filter(i => i.bas === o.k[3].bas)[0].anahtar
        o.ekran.forceActiveFocus()
        keyClick(Qt.Key_V)
        tryVerify(() => o.cubuk.acik && o.cubuk.kip === "isaret")
        compare(o.cubuk.isaretAnahtari, ilk)
        verify(o.cubuk.sonDuyuru.startsWith("Sarı vurgu"), o.cubuk.sonDuyuru)
        keyClick(Qt.Key_V)
        tryCompare(o.cubuk, "isaretAnahtari", ikinci)
        verify(o.cubuk.sonDuyuru.startsWith("Gül vurgu"), o.cubuk.sonDuyuru)
        keyClick(Qt.Key_V)
        tryCompare(o.cubuk, "isaretAnahtari", ilk)   // başa döner
        keyClick(Qt.Key_N)
        tryVerify(() => defterAlani(o) !== null, 10000)
    }

    // m9: notlu vurgunun 📓'ü vurgunun renginde (kutucuğun zemini açık ton, simge doygun kenar rengi); "Not al"ın 📓'ü
    // okuma temasının vurgusunda kalır. m7: renkli not kartında odak ayrıca dış halkayla belli.
    function test_vurgu_notunun_isareti_vurgu_renginde() {
        const o = hazirla(6)
        const anahtar = vurgulaVeAc(o, 1, 2)   // yuva 0
        mouseClick(findChild(o.cubuk, "cubukNotIsareti"))
        tryVerify(() => defterAlani(o) !== null, 10000)
        yaz("renk")
        tryVerify(() => isaretler()[0].not === "renk", 5000)
        // m7: odaktaki renkli kartın halkası.
        const d = o.ekran.defter
        let satir = null
        tryVerify(() => (satir = d.liste.itemAtIndex(d.model.notaKay(anahtar))) !== null && satir.renkYuvasi === 0, 5000)
        const halka = findChild(satir, "notAlaniOdakHalkasi")
        verify(halka && halka.visible)
        verify(Qt.colorEqual(halka.border.color, d.palet.vurguKenarlari[0]))
        keyClick(Qt.Key_Escape)
        tryVerify(() => o.ekran.activeFocus)
        verify(!halka.visible)
        let isaret = null
        tryVerify(() => (isaret = findChild(o.sayfa, "defterIsareti")) !== null && isaret.anahtar === anahtar, 10000)
        const p = o.ekran.palet
        // İşaret, çubuktaki düğmede kalan farenin altına denk gelebilir; üstüne gelince renkler terstir.
        mouseMove(o.sayfa, 2, 2)
        tryVerify(() => Qt.colorEqual(findChild(isaret, "defterIsaretiSimgesi").renk, p.vurguKenarlari[0]))
        tryVerify(() => Qt.colorEqual(findChild(isaret, "defterIsaretiKutusu").color, p.vurguZeminleri[0]))
    }

    // Lügat: seçimin dokunuşuyla panel açılır ("Aranıyor…"), çubuk kapanır; çok uzun seçimde panel nedenini söyler.
    function test_lugat_dugmesi_paneli_acar() {
        Sinama.bakGecikmesi = 2000
        const o = hazirla()
        // Herkul anlamı olmayan bir kelime (anlamlıda panelin ilk satırı anlamdır).
        let n = 0
        while (n < o.k.length && o.k[n].anlam)
            ++n
        verify(n < o.k.length, "anlamsız kelime yok")
        surukle(o.sayfa, o.k, n, n)
        compare(o.oku.secim.metin, o.k[n].kelime)
        const l = dugme(o.cubuk, "Lügat")
        verify(!l.kapali)
        mouseClick(l)
        verify(!o.cubuk.acik)
        verify(o.ekran.lugat.acik)
        compare(o.ekran.lugat.kelime, o.k[n].kelime)
        const panel = findChild(o.ekran, "lugatPaneli")
        tryVerify(() => panel.visible)
        tryVerify(() => findChild(panel, "lugatIleti") !== null && findChild(panel, "lugatIleti").text === "Aranıyor…")
        compare(o.ekran.lugat.durum, "araniyor")
        // 64 kod noktasından uzun seçim sözlüğe sorulmaz; Lügat bunu söyler (tasarım 2026-12-24 §5).
        o.ekran.lugat.kapat()
        compare(o.oku.secim.bas, undefined)
        mousePress(o.sayfa, 6, o.k[0].y)
        mouseMove(o.sayfa, 30, o.k[0].y + 60, -1, Qt.LeftButton)
        mouseMove(o.sayfa, o.sayfa.width - 6, o.k[0].y + 120, -1, Qt.LeftButton)
        mouseRelease(o.sayfa, o.sayfa.width - 6, o.k[0].y + 120)
        verify(o.cubuk.acik)
        verify(o.oku.secim.metin.length > 64)
        const istek = Sinama.istekSayisi("/v1/")
        verify(!dugme(o.cubuk, "Lügat").kapali)
        mouseClick(dugme(o.cubuk, "Lügat"))
        tryVerify(() => findChild(panel, "lugatIleti") !== null
                        && findChild(panel, "lugatIleti").text === "Seçim uzun. En çok 6 kelime seçin.")
        wait(100)
        compare(Sinama.istekSayisi("/v1/"), istek)
    }

    // Kopyala: seçimin düz metni panoya, çubuk kapanır. Ctrl+C seçim varken kopyalar.
    function test_kopyala() {
        const o = hazirla()
        Sinama.panoyaYaz("eski")
        surukle(o.sayfa, o.k, 0, 3)
        const secili = o.oku.secim.metin
        verify(secili.length > 0)
        mouseClick(dugme(o.cubuk, "Kopyala"))
        compare(Sinama.pano(), secili)
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        keyClick(Qt.Key_C, Qt.ControlModifier)   // seçim yok: dokunmaz
        compare(Sinama.pano(), secili)
        Sinama.panoyaYaz("eski")
        surukle(o.sayfa, o.k, 1, 2)
        keyClick(Qt.Key_C, Qt.ControlModifier)
        compare(Sinama.pano(), o.oku.secim.metin)
        verify(o.cubuk.acik)
    }

    // Esc sırası: çubuk (seçim de) → büyük pencere → Lügat paneli → Defter → geri.
    function test_esc_sirasi() {
        const o = hazirla()
        compare(yigin.depth, 2)
        surukle(o.sayfa, o.k, 0, 1)
        verify(o.cubuk.acik)
        verify(o.oku.secim.bas !== undefined)
        keyClick(Qt.Key_Escape)
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        compare(yigin.depth, 2)
        // Lügat paneli ve büyük pencere.
        mouseClick(o.sayfa, o.k[2].x, o.k[2].y)
        tryCompare(o.ekran.lugat, "durum", "sonuc", 10000)
        const panel = findChild(o.ekran, "lugatPaneli")
        tryCompare(panel, "opacity", 1, 2000)
        mouseClick(findChild(panel, "kart_tdv"))
        const bp = findChild(o.ekran, "buyukPencere")
        tryVerify(() => bp.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
        verify(o.ekran.lugat.acik)
        keyClick(Qt.Key_Escape)
        verify(!o.ekran.lugat.acik)
        compare(yigin.depth, 2)
        keyClick(Qt.Key_Escape)
        tryCompare(yigin, "depth", 1)
    }

    // Sayfa çevirmek ve kaydırmak seçimi ve çubuğu kapatır.
    function test_sayfa_cevirmek_secimi_kapatir() {
        const o = hazirla()
        surukle(o.sayfa, o.k, 0, 2)
        verify(o.cubuk.acik)
        keyClick(Qt.Key_Right)
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        keyClick(Qt.Key_Left)
        tryVerify(() => o.oku.hazir && o.sayfa.dolu, 10000)
        const k = satirKelimeleri(o.sayfa, 3)
        surukle(o.sayfa, k, 0, 2)
        verify(o.cubuk.acik)
        // Menü de: vurguya tıklayıp çevirince kapanır.
        mouseClick(dugme(o.cubuk, "Vurgula"))
        tryVerify(() => o.sayfa.isaretAt(Qt.point(k[1].x, k[1].y)).anahtar !== undefined, 5000)
        mouseClick(o.sayfa, k[1].x, k[1].y)
        verify(o.cubuk.acik)
        compare(o.cubuk.kip, "isaret")
        keyClick(Qt.Key_PageDown)
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
        // Kaydırma (tek sayfa, uzun sayfada): kapatır.
        let bulundu = false
        for (let i = 0; i < 40 && !bulundu; ++i) {
            if (o.oku.icerikYuksekligi > o.oku.gorunumYuksekligi + 200)
                bulundu = true
            else
                keyClick(Qt.Key_Right)
            tryVerify(() => o.oku.hazir && o.sayfa.dolu, 10000)
        }
        verify(bulundu, "uzun sayfa yok")
        const k2 = satirKelimeleri(o.sayfa, 3)
        surukle(o.sayfa, k2, 0, 1)
        verify(o.cubuk.acik)
        keyClick(Qt.Key_Down)
        verify(!o.cubuk.acik)
        compare(o.oku.secim.bas, undefined)
    }
}
