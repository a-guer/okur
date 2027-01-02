import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama

// Ayarlar › Anytype, "Arapçayı Anytype'ta da Herkul hattıyla göster" (Aşama 3 Görev 7b). Gerçek Main.qml; AnytypeVekili
// motorsuz, durumunu AnytypeSinama sürer: servis yanıtı gelmeden anahtar yerinden oynamaz.
TestCase {
    id: sinama
    name: "AnytypeAyarlari"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    property var pencere: null

    function init() {
        wait(60)   // önceki sınamanın (silinmeyi bekleyen) penceresi durum değişikliklerine karışmasın
        failOnWarning(/.*/)
        AnytypeSinama.sifirla()
        AnytypeSinama.durumAyarla(2, true, true, "0.51.15")   // Hazır
        AnytypeSinama.arapcaYaziTipiAyarla(false, "hazir", "")
    }

    function cleanup() {
        if (pencere)
            pencere.destroy()
        pencere = null
    }

    function bul(kok, ad) { return findChild(kok, ad) }

    // Uygulamayı açar, Ayarlar › Anytype'a gider; bölümü döner.
    function bolumuAc() {
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        pencere = bilesen.createObject(null, {})
        verify(pencere)
        const kok = pencere.contentItem
        tryVerify(() => bul(kok, "kutuphaneEkrani") !== null, 5000)
        Gezgin.ac("AyarlarEkrani", { sekme: "anytype" })
        tryVerify(() => bul(kok, "anytypeBolumu") !== null && bul(kok, "anytypeBolumu").visible, 5000)
        tryCompare(bul(kok, "yigin"), "busy", false)
        return bul(kok, "anytypeBolumu")
    }

    function test_varsayilan_kapali_ve_lisans_notu_gorunur() {
        const b = bolumuAc()
        const a = bul(b, "arapcaYaziTipiAnahtari")
        verify(a)
        compare(a.acik, false)
        compare(a.enabled, true)
        compare(a.Accessible.name, "Arapçayı Anytype'ta da Herkul hattıyla göster")
        compare(bul(b, "arapcaYaziTipiAdi").text, "Arapçayı Anytype'ta da Herkul hattıyla göster")
        compare(bul(b, "arapcaYaziTipiAciklamasi").text,
                "Yalnız bu bilgisayardaki Anytype uygulamasında. Anytype'ı yeniden başlatınca görünür.")
        const not = bul(b, "arapcaYaziTipiNotu")
        compare(not.text, "Herkul hattının (Shaikh Hamdullah Mushaf) lisansı belirsiz; Okur bu yüzden onu kendiliğinden açmaz. "
                + "Açarsan yalnız bu bilgisayardaki Anytype'ta kullanılır.")
        // Not her durumda okunur; hata ve durum satırı yalnız gerekince.
        for (const [acik, uygulama, hata] of [[false, "hazir", ""], [true, "hazir", ""], [true, "cssKapali", ""],
                                              [false, "yok", ""], [false, "hazir", "Yazılamadı."]]) {
            AnytypeSinama.arapcaYaziTipiAyarla(acik, uygulama, hata)
            verify(not.visible, uygulama)
            compare(not.opacity, 1)
            compare(bul(b, "arapcaYaziTipiDurumu").visible, uygulama !== "hazir", uygulama)
            compare(bul(b, "arapcaYaziTipiHatasi").visible, hata.length > 0, hata)
        }
    }

    // Basınca servise gider; anahtar ancak servis uygulayınca döner. Klavyeyle de çalışır.
    function test_acinca_servise_gider_uygulaninca_doner() {
        const b = bolumuAc()
        const a = bul(b, "arapcaYaziTipiAnahtari")
        mouseClick(a)
        compare(AnytypeSinama.cagrilar(), ["arapcaYaziTipiAyarla:true"])
        compare(a.acik, false)
        AnytypeSinama.arapcaYaziTipiAyarla(true, "hazir", "")
        compare(a.acik, true)
        compare(a.Accessible.checked, true)
        a.forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Space)
        compare(AnytypeSinama.cagrilar(), ["arapcaYaziTipiAyarla:true", "arapcaYaziTipiAyarla:false"])
    }

    function test_hatada_anahtar_eski_yerinde_kalir() {
        const b = bolumuAc()
        const a = bul(b, "arapcaYaziTipiAnahtari"), h = bul(b, "arapcaYaziTipiHatasi")
        mouseClick(a)
        AnytypeSinama.arapcaYaziTipiAyarla(false, "hazir", "Anytype'ın custom.css dosyasına yazılamadı.")
        compare(a.acik, false)
        compare(a.enabled, true)   // yeniden denenebilir
        verify(h.visible)
        compare(h.text, "Anytype'ın custom.css dosyasına yazılamadı.")
        compare(h.lineCount, 1)
        verify(Qt.colorEqual(h.color, Tema.hata))
        verify(!bul(b, "anytypeSonHata").visible)   // aynı hata iki yerde yazmaz
        AnytypeSinama.arapcaYaziTipiAyarla(true, "hazir", "")
        verify(!h.visible)
        compare(a.acik, true)
    }

    function test_anytype_yoksa_anahtar_soluk() {
        const b = bolumuAc()
        AnytypeSinama.arapcaYaziTipiAyarla(false, "yok", "")
        const a = bul(b, "arapcaYaziTipiAnahtari")
        compare(a.enabled, false)
        verify(a.opacity < 1)
        compare(bul(b, "arapcaYaziTipiDurumu").text, "Bu bilgisayarda Anytype uygulaması bulunamadı.")
        mouseClick(a)
        compare(AnytypeSinama.cagrilar(), [])
        // Açmaya çalışırken Anytype kaldırılmış: aynı cümle iki kez yazılmaz.
        AnytypeSinama.arapcaYaziTipiAyarla(false, "yok", "Bu bilgisayarda Anytype uygulaması bulunamadı.")
        verify(!bul(b, "arapcaYaziTipiHatasi").visible)
    }

    // A3-22: seçenek açıkken Anytype kaldırılmış. Anahtar canlı kalır, durum satırı kapatılabileceğini söyler; kapanınca söner.
    function test_anytype_yokken_acik_secenek_kapatilabilir() {
        const b = bolumuAc()
        AnytypeSinama.arapcaYaziTipiAyarla(true, "yok", "")
        const a = bul(b, "arapcaYaziTipiAnahtari"), d = bul(b, "arapcaYaziTipiDurumu"), h = bul(b, "arapcaYaziTipiHatasi")
        compare(a.enabled, true)
        compare(a.opacity, 1)
        verify(d.visible)
        compare(d.text, "Bu bilgisayarda Anytype uygulaması bulunamadı. Seçenek hâlâ açık; istersen kapatabilirsin.")
        mouseClick(a)
        compare(AnytypeSinama.cagrilar(), ["arapcaYaziTipiAyarla:false"])
        // Kalan dosya temizlenemedi: anahtar açık kalır, nedeni görünür.
        AnytypeSinama.arapcaYaziTipiAyarla(true, "yok", "Anytype'ın custom.css dosyası okunamadı.")
        compare(a.enabled, true)
        verify(h.visible)
        AnytypeSinama.arapcaYaziTipiAyarla(false, "yok", "")
        compare(a.acik, false)
        compare(a.enabled, false)
        verify(a.opacity < 1)
        verify(!h.visible)
        compare(d.text, "Bu bilgisayarda Anytype uygulaması bulunamadı.")
    }

    function test_css_kapaliysa_soylenir() {
        const b = bolumuAc()
        AnytypeSinama.arapcaYaziTipiAyarla(true, "cssKapali", "")
        const d = bul(b, "arapcaYaziTipiDurumu")
        verify(d.visible)
        compare(d.text, "Anytype'ta “Apply custom CSS” kapalı; menüden açınca görünür.")
        compare(bul(b, "arapcaYaziTipiAnahtari").enabled, true)
    }

    // Anytype kurulmuş ya da menüsü değişmiş olabilir: bölüm her gösterildiğinde yeniden bakılır, gizliyken bakılmaz.
    function test_bolum_gosterilince_anytype_yeniden_aranir() {
        const b = bolumuAc()
        const once = AnytypeSinama.uygulamaYoklamasi()
        verify(once >= 1)
        const ekran = bul(pencere.contentItem, "ayarlarEkrani")
        ekran.sekme = "gorunum"
        compare(AnytypeSinama.uygulamaYoklamasi(), once)
        ekran.sekme = "anytype"
        verify(b.visible)
        compare(AnytypeSinama.uygulamaYoklamasi(), once + 1)
    }

    // Dar pencerede uzun metinler panelin içinde kırılır; anahtar panelin sağ kenarında, adın ilk satırında kalır.
    function test_dar_pencerede_tasmaz() {
        const b = bolumuAc()
        ignoreWarning("This plugin does not support propagateSizeHints()")   // offscreen
        pencere.minimumWidth = 0
        AnytypeSinama.arapcaYaziTipiAyarla(true, "cssKapali", "Anytype'ın custom.css dosyasına yazılamadı.")
        const panel = bul(b, "anytypePaneli"), a = bul(b, "arapcaYaziTipiAnahtari")
        for (const w of [1000, 400]) {
            pencere.width = w
            tryCompare(panel, "width", Math.min(480, w - 64))
            for (const ad of ["Adi", "Aciklamasi", "Durumu", "Hatasi", "Notu"]) {
                const y = bul(b, "arapcaYaziTipi" + ad)
                verify(y.visible && y.contentWidth <= y.width + 0.5, ad + " taşıyor: " + w)
                const son = y.mapToItem(panel, y.width, y.height)
                verify(son.x <= panel.width - 24 && son.y <= panel.height - 24, ad + " panelden çıkıyor: " + w)
                if (ad === "Adi" || ad === "Aciklamasi")
                    verify(son.x <= a.mapToItem(panel, 0, 0).x - 12, ad + " anahtara biniyor: " + w)
            }
            verify(bul(b, "arapcaYaziTipiNotu").lineCount >= 3)
            fuzzyCompare(a.mapToItem(panel, a.width, 0).x, panel.width - 24 - Tema.kalin, 0.5)
        }
        ignoreWarning("This plugin does not support propagateSizeHints()")
        pencere.minimumWidth = 960
    }
}
