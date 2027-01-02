import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur

// Bağlan ekranı (Task 11): paylaşım onayı → kod adımı; kod alanı yalnız rakam, "1234 5678" biçiminde; 8 hane
// olmadan Bağlan kapalı. Bu süreçte veri iş parçacığı yok: sunucuya hiçbir istek gitmez.
TestCase {
    id: sinama
    name: "BaglanEkrani"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    Component {
        id: ekranBileseni
        Item {
            anchors.fill: parent
            property alias denetleyici: d
            property alias ekran: e
            BaglanDenetleyici { id: d }
            Baglan { id: e; anchors.fill: parent; denetleyici: d }
        }
    }

    function kur() {
        const k = createTemporaryObject(ekranBileseni, sinama)
        verify(k)
        return k
    }

    function test_paylasim_onayi_metinleri() {
        failOnWarning(/.*/)
        const k = kur()
        compare(k.denetleyici.adim, 0)
        compare(findChild(k.ekran, "adimBasligi").text, "Okuma verilerinin paylaşımı")
        const ogeler = findChild(k.ekran, "onayOgeleri")
        const satirlar = []
        for (let i = 0; i < ogeler.children.length; ++i)
            if (ogeler.children[i].objectName === "onayOgesi")
                satirlar.push(ogeler.children[i].text)
        // Ruling 12a: yalnız masaüstünün gönderdikleri; sözlük sunucusu da sayılır. Task 14: Takip raporu (eşitleme
        // açıkken) ve canlı paylaşım maddeleri; sonuncusu ayrıca sorulan okuma süreleri ve hata özetleri (kayıt planı).
        compare(satirlar.length, 7)
        verify(satirlar[6].startsWith("• Ayrıca sorulur, yalnız sen açarsan"))
        compare(satirlar[1], "• Cihazlar arasında eşitlemeyi açarsan bu bilgisayardaki okuma verilerin: notlar, "
                + "vurgular, yer imleri, okuduğun bölümler, kitaplarda kaldığın yerler, okuma kayıtları, baktığın "
                + "kelimeler (geçtiği yer "
                + "ve çevresindeki metinle), kelime notların, sözlükte madde açma sayıların, listeden çıkardığın maddeler ve "
                + "ayarlar")
        compare(satirlar[3], "• Bir kelimeye ya da seçtiğin kısa bir metne baktığında: o kelime ya da metin ve iki yanındaki en çok 40'ar harflik metin, anlamı "
                + "bulunsun diye sözlük sunucusuna gider; hesabın ve cihaz kimliğin gitmez. Bir sözlük maddesini açınca "
                + "(Kelimeler ekranından da) o maddenin kimliği sözlük sunucusuna gider. Sözlük sunucusu kelimeyi ya da "
                + "metni yanındaki birkaç harfle ve bulduğu anlamla saklar; doğru maddeyi ve cümledeki anlamı "
                + "seçmek için gerekirse baktığın kelimeyi ya da metni iki yanındaki o metinle birlikte bir yapay zekâ "
                + "hizmetine sorar. Yapay zekâ yalnız doğru maddeyi bulmaya yarar; anlam yazmaz, gösterilen metin "
                + "sözlüğün kendisidir. Sözlükte ararken yazdığın harfler ve sözlüğe sorduğun soru (bir TDV maddesinin içinde "
                + "sorduysan o maddenin kimliğiyle birlikte) sözlük sunucusuna gider. Sunucu soruyu, cevabın yazılı olduğu yeri bulması için yapay zekâ "
                + "hizmetine sorar; sorunun metnini saklamaz. Sözlük sunucusu bulduğu maddenin kaynak sayfasını (TDV ya da Lügatim) bir kez "
                + "açar; bu ziyarette senden bir bilgi gitmez.")
        compare(satirlar[4], "• Eşitleme açıkken sorumluna: okuma ormanın, okuma planlarının durumu, kitap başına "
                + "günlük okuma sürelerin ve \"Notlarımı sorumlumla paylaş\" açıksa kitap notların, vurguların, kelime "
                + "notların ve favori kelimelerin (sorumlunun anahtarıyla şifreli; yalnız sorumlun açabilir)")
        compare(satirlar[5], "• \"Şu an okuduğum kitabı paylaş\"ı açarsan sorumluna: o an okuduğun kitap, kaç "
                + "dakikadır okuduğun ve günün hangi saatlerinde okuduğun")
        const neZaman = findChild(k.ekran, "onayNeZaman")
        verify(neZaman, "onayNeZaman")
        verify(neZaman.text.startsWith("Bu bilgisayar da telefon gibi okuma ormanını"), neZaman.text)
        verify(neZaman.text.indexOf("göndermez") < 0)
        compare(findChild(k.ekran, "onayGerekli").text, "Çıkış yapabilirsin; kitapların ve notların cihazda kalır.")
        compare(findChild(k.ekran, "kabulDugmesi").text, "Kabul ediyorum")
        compare(findChild(k.ekran, "vazgecDugmesi").text, "Vazgeç")
        const panel = findChild(k.ekran, "baglanPaneli")
        compare(panel.width, 520)
        // Uzayan sözlük maddesiyle de panel 900 px'e sığar.
        verify(panel.y >= 0 && panel.y + panel.height <= k.ekran.height, panel.y + " + " + panel.height)
        compare(findChild(k.ekran, "marka").text, "Okur")
    }

    function test_vazgec_ekranda_tutar() {
        const k = kur()
        mouseClick(findChild(k.ekran, "vazgecDugmesi"))
        compare(k.denetleyici.adim, 0)
        const bilgi = findChild(k.ekran, "bilgiMetni")
        tryVerify(() => bilgi.visible)
        compare(bilgi.text, "Bağlanmadan uygulama açılmaz.")
        verify(findChild(k.ekran, "kabulDugmesi").visible)
    }

    function test_kabul_kod_adimina_gecer() {
        failOnWarning(/.*/)
        const k = kur()
        mouseClick(findChild(k.ekran, "kabulDugmesi"))
        compare(k.denetleyici.adim, 1)
        tryVerify(() => findChild(k.ekran, "kodAlani") && findChild(k.ekran, "kodAlani").visible)
        compare(findChild(k.ekran, "adimBasligi").text, "Bağlan")
        compare(findChild(k.ekran, "kodAciklamasi").text, "Orman Takip'te bu cihaz için gösterilen 8 haneli kodu gir.")
        compare(findChild(k.ekran, "kodYardimi").text, "Kodu yöneticinden iste.")
        compare(findChild(k.ekran, "kodYerTutucu").text, "1234 5678")
        compare(findChild(k.ekran, "baglanDugmesi").text, "Bağlan")
        tryVerify(() => findChild(k.ekran, "kodGirdisi").activeFocus)
    }

    function test_kod_8_hane_degilse_dugme_kapali() {
        const k = kur()
        k.denetleyici.paylasimiKabulEt()
        tryVerify(() => findChild(k.ekran, "kodGirdisi") && findChild(k.ekran, "kodGirdisi").visible)
        const girdi = findChild(k.ekran, "kodGirdisi")
        const dugme = findChild(k.ekran, "baglanDugmesi")
        girdi.forceActiveFocus()
        verify(dugme.kapali)
        for (const c of "1234567")
            keyClick(c)
        compare(girdi.text, "1234 567")
        verify(dugme.kapali)
        keyClick(Qt.Key_Return)   // 7 hanede Enter da göndermez
        compare(k.denetleyici.adim, 1)
        keyClick("a")             // rakam dışı yazılmaz
        keyClick("-")
        compare(girdi.text, "1234 567")
        keyClick("8")
        compare(girdi.text, "1234 5678")
        verify(!dugme.kapali)
        keyClick("9")             // 8 haneden fazlası yazılmaz
        compare(girdi.text, "1234 5678")
        keyClick(Qt.Key_Backspace)
        compare(girdi.text, "1234 567")
        verify(dugme.kapali)
    }

    function test_yapistirilan_kod_bicimlenir() {
        const k = kur()
        k.denetleyici.paylasimiKabulEt()
        tryVerify(() => findChild(k.ekran, "kodGirdisi") && findChild(k.ekran, "kodGirdisi").visible)
        const girdi = findChild(k.ekran, "kodGirdisi")
        girdi.forceActiveFocus()
        girdi.insert(0, "8765-4321")
        compare(girdi.text, "8765 4321")
        verify(!findChild(k.ekran, "baglanDugmesi").kapali)
        // İnceleme 5: yapıştırılan NBSP, ince boşluk, en tire ve uzun metin de rakamlara indirgenir.
        for (const yapisan of ["1234\u00A05678", "1234\u20095678", "1234\u20135678", " 1234 – 5678 "]) {
            girdi.text = ""
            girdi.insert(0, yapisan)
            compare(girdi.text, "1234 5678", yapisan)
            verify(!findChild(k.ekran, "baglanDugmesi").kapali)
        }
        verify(girdi.maximumLength <= 32)
    }

    // K25: hesap değişimi sorusu. Dışarı basmak yanıtlamaz; Esc ve Vazgeç bırakır; metin düz yazıdır.
    function test_hesap_degisimi_sorusu() {
        failOnWarning(/.*/)
        const k = kur()
        k.ekran.hesapDegisimiMetni = "Bu cihazda eski hesaba henüz gönderilmemiş 3 not var. <b>x</b>"
        const p = findChild(k.ekran, "hesapDegisimiPenceresi")
        verify(p)
        tryVerify(() => p.opened)
        compare(p.baslik, "Hesap değiştirilsin mi?")
        const metin = findChild(p.contentItem, "hesapDegisimiMetni")
        compare(metin.text, "Bu cihazda eski hesaba henüz gönderilmemiş 3 not var. <b>x</b>")
        compare(metin.textFormat, Text.PlainText)
        const vazgec = findChild(p.contentItem, "hesapDegisimiVazgecDugmesi")
        const degistir = findChild(p.contentItem, "hesapDegisimiOnayDugmesi")
        compare(vazgec.text, "Vazgeç")
        compare(degistir.text, "Yine de değiştir")
        tryVerify(() => vazgec.activeFocus)   // Enter silmesin
        const yanit = createTemporaryQmlObject("import QtTest; SignalSpy { signalName: 'yanitlandi' }", sinama)
        yanit.target = p
        mouseClick(sinama, 5, 5)
        wait(200)
        verify(p.opened)
        compare(yanit.count, 0)
        mouseClick(degistir)
        compare(yanit.count, 1)
        compare(yanit.signalArguments[0][0], true)
        tryVerify(() => !p.visible)

        k.ekran.hesapDegisimiMetni = ""
        k.ekran.hesapDegisimiMetni = "Soru"
        tryVerify(() => p.opened)
        keyClick(Qt.Key_Escape)
        compare(yanit.count, 2)
        compare(yanit.signalArguments[1][0], false)
        tryVerify(() => !p.visible)
        // Soru denetleyiciden kalkınca (yanıtlandı) pencere yanıt üretmeden kapanır.
        k.ekran.hesapDegisimiMetni = ""
        k.ekran.hesapDegisimiMetni = "Soru"
        tryVerify(() => p.opened)
        k.ekran.hesapDegisimiMetni = ""
        tryVerify(() => !p.visible)
        compare(yanit.count, 2)
        // Not arada artmış: yanıttan hemen sonra, pencere daha kapanırken yeni soru gelir.
        k.ekran.hesapDegisimiMetni = "Soru 1"
        tryVerify(() => p.opened)
        mouseClick(degistir)
        k.ekran.hesapDegisimiMetni = ""
        k.ekran.hesapDegisimiMetni = "Soru 2"
        compare(yanit.count, 3)
        wait(300)   // kapanma ve açılma canlandırmaları
        verify(p.opened)
        compare(metin.text, "Soru 2")
        mouseClick(degistir)
        compare(yanit.count, 4)
        compare(yanit.signalArguments[3][0], true)
        k.ekran.hesapDegisimiMetni = ""
        tryVerify(() => !p.visible)
    }

    // Masaüstü 6: bağlantı dosyası yokken kod adımında form yerine "Bağlantı dosyası gerekli" kartı (adım başlığının
    // dilinde, geniş biçim); düğmesi dosya penceresini açar. İçe aktarılınca (baglantiVar) aynı adımda kod formu açılır.
    function test_baglanti_dosyasi_yokken_kart() {
        failOnWarning(/.*/)
        const k = kur()
        k.ekran.baglantiVar = false
        mouseClick(findChild(k.ekran, "kabulDugmesi"))
        compare(k.denetleyici.adim, 1)
        tryVerify(() => findChild(k.ekran, "baglantiKarti") !== null)
        const kart = findChild(k.ekran, "baglantiKarti")
        verify(kart.visible && kart.genis)
        verify(!findChild(k.ekran, "kodAlani"))
        compare(findChild(kart, "baglantiKartiBasligi").text, "Bağlantı dosyası gerekli")
        compare(findChild(kart, "baglantiKartiAciklamasi").Accessible.name,
                "Eşitleme, sözlük ve okuma planları için sorumlunun verdiği okur-baglanti.json dosyasını içe aktar.")
        const dugme = findChild(kart, "baglantiKartiDugmesi")
        compare(dugme.text, "İçe aktar…")
        compare(dugme.height, 48)
        compare(dugme.width, kart.width)
        tryVerify(() => dugme.activeFocus)
        const panel = findChild(k.ekran, "baglanPaneli")
        verify(panel.y >= 0 && panel.y + panel.height <= k.ekran.height)

        const p = kart.dosyaPenceresi
        mouseClick(dugme)
        tryVerify(() => p.visible)
        compare(p.nameFilters, ["Bağlantı dosyası (*.json)"])
        p.close()
        tryVerify(() => !p.visible)
        sinama.Window.window.requestActivate()

        // İçe aktarma baglantiVar'ı çağrının içinde çevirir (gerçek VeriVekili: baglantiYenile → baglantiDegisti); Loader
        // kartı iceAktar sürerken söker; uyarısız kalmalı.
        const sahte = Qt.createQmlObject("import QtQuick; QtObject { property Item ekran; "
            + "function baglantiIceAktar(adres) { ekran.baglantiVar = true; return \"\" } }", sinama)
        sahte.ekran = k.ekran
        kart.eylemler = sahte
        kart.dosyaPenceresi.iceAktar("file:///tmp/okur-baglanti.json")
        compare(Bildirim.metin, "Bağlantı dosyası içe aktarıldı")
        Bildirim.acik = false
        tryVerify(() => findChild(k.ekran, "kodAlani") !== null && findChild(k.ekran, "kodAlani").visible)
        compare(findChild(k.ekran, "adimBasligi").text, "Bağlan")
        sahte.destroy()
    }
}
