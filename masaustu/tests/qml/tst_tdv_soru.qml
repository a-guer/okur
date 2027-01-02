import QtQuick
import QtQuick.Controls.Basic
import QtTest
import KelamOkur
import KelamSinama

// TDV maddesinde soru: büyük pencerede "Sor", iletiler, cevabın başka maddesini açan ikinci pencere. Yapay zekâ yok: sahte sunucu.
TestCase {
    id: sinama
    name: "TdvSoru"
    width: 1200
    height: 900
    visible: true
    when: windowShown

    property var bp: null
    property int ilk: 0   // önceki sınamaların soruları

    Component {
        id: pencereBileseni
        BuyukPencere {}
    }

    function init() {
        failOnWarning(/TypeError|ReferenceError|Binding loop/)
        Sinama.sifirla()
        ilk = Sinama.istekSayisi("/v1/tdv-sor")
        bp = createTemporaryObject(pencereBileseni, sinama)
    }
    function cleanup() {
        bp.close()
        tryVerify(() => !bp.visible)
        Tema.okumaCercevesi = false
        Ayarlar.okumaTemasi = -1
    }

    function maddeAc(ad) {
        bp.ac("tdv", ad, false)
        tryVerify(() => bp.opened)
        hazir(bp)
    }
    function hazir(p) {
        tryCompare(p.madde, "durum", "hazir", 5000)
        tryVerify(() => parca("tdvListesi", p).count > 0)
    }
    function parca(ad, p) { return findChild((p || bp).contentItem, ad) }
    function yaz(metin) {
        for (const h of metin)
            keyClick(h)
    }
    function sorVar() { tryVerify(() => parca("sorDugmesi").visible, 5000) }
    function durum(p) { return (p || bp).soru.soruDurumu }
    function vurgulu(p) {
        const v = p.soru.vurgu
        const o = v.oge === undefined ? null : parca("tdvListesi", p).itemAtIndex(v.oge)
        return o ? o.children[0].selectedText.replace(/\u00a0/g, " ") : ""
    }
    // Ekrandaki bütün yazılar.
    function yazilar(oge, l) {
        if (oge.visible && typeof oge.text === "string")
            l.push(oge.getText ? oge.getText(0, oge.length) : oge.text)
        for (let i = 0; i < oge.children.length; ++i)
            yazilar(oge.children[i], l)
        return l
    }

    function test_eski_sunucuda_sor_yok() {
        maddeAc("degirmenci")
        wait(300)
        verify(!parca("sorDugmesi").visible)
        compare(parca("tdvAramaYerTutucu").text, "Maddede ara")
        parca("tdvAramaAlani").forceActiveFocus()
        yaz("kim acar?")
        keyClick(Qt.Key_Return)
        wait(200)
        compare(Sinama.istekSayisi("/v1/tdv-sor"), ilk)
        compare(durum(), "bos")
    }

    function test_enter_sorar_cevap_vurgulanir() {
        Sinama.soruDurumu = "madde"
        Sinama.soruGecikmesi = 400
        maddeAc("degirmenci")
        sorVar()
        const dugme = parca("sorDugmesi"), alan = parca("tdvAramaAlani")
        compare(parca("tdvAramaYerTutucu").text, "Maddede ara ya da soru sor")
        verify(!dugme.enabled)
        alan.forceActiveFocus()
        yaz("aday")
        verify(dugme.enabled && !dugme.dolgulu)   // maddede geçen söz: Enter sonraki eşleşme
        keyClick(Qt.Key_Return)
        compare(Sinama.istekSayisi("/v1/tdv-sor"), ilk)
        alan.clear()
        bp.soru.metin = ""
        yaz("nasil secilir?")
        verify(dugme.dolgulu)
        keyClick(Qt.Key_Return)
        compare(durum(), "soruluyor")
        verify(parca("soruIlerlemesi").visible)
        compare(parca("soruIletisi").text, "Aranıyor…")
        verify(parca("soruVazgec").visible)
        verify(!parca("tdvSayaci").visible)
        tryCompare(bp.soru, "soruDurumu", "madde", 5000)
        compare(Sinama.sonSoru().soru, "nasil secilir?")
        compare(Sinama.sonSoru().slug, "degirmenci")
        compare(parca("soruIletisi").text, "Cevap bu bölümde")
        compare(parca("yerSayaci").text, "1 / 3")
        verify(vurgulu(bp).startsWith("Değirmenci, köyün yaşlıları"))
        mouseClick(parca("sonrakiYer"))
        compare(parca("yerSayaci").text, "2 / 3")
        tryVerify(() => vurgulu(bp) === "Seçim günü taş yeniden bilenir.")
        keyClick(Qt.Key_F3)
        compare(parca("yerSayaci").text, "3 / 3")
        // Esc önce kutuyu (ve cevabı) temizler.
        keyClick(Qt.Key_Escape)
        compare(durum(), "bos")
        compare(vurgulu(bp), "")
        verify(bp.visible)
    }

    function test_vazgec() {
        Sinama.soruDurumu = "madde"
        Sinama.soruGecikmesi = 500
        maddeAc("degirmenci")
        sorVar()
        bp.soru.metin = "kim?"
        mouseClick(parca("sorDugmesi"))
        compare(durum(), "soruluyor")
        waitForRendering(bp.contentItem)
        mouseClick(parca("soruVazgec"))
        compare(durum(), "bos")
        wait(800)
        compare(durum(), "bos")
        compare(bp.soru.metin, "kim?")
    }

    function test_iletiler_data() {
        return [{ tag: "yok", ileti: "TDV İslâm Ansiklopedisi'nde bu sorunun cevabı bulunamadı.", yer: 0 },
                { tag: "kelime", ileti: "Yapay zekâya şu an ulaşılamadı. Kelimelere göre yakın yerler:", yer: 3 },
                { tag: "sinir", ileti: "Bugünkü soru hakkı doldu. Kelimelere göre yakın yerler:", yer: 2 },
                { tag: "emin-degil", ileti: "Yakın görünen bölüm (emin değil)", yer: 0 },
                { tag: "hata", ileti: "Sunucuya ulaşılamadı.", yer: 0 },
                { tag: "kaldirildi", ileti: "Sunucuya ulaşılamadı.", yer: 0 }]
    }
    function test_iletiler(veri) {
        Sinama.soruDurumu = veri.tag
        maddeAc("degirmenci")
        sorVar()
        bp.soru.metin = "kim?"
        const y = parca("tdvListesi").contentY
        mouseClick(parca("sorDugmesi"))
        tryVerify(() => durum() !== "soruluyor", 5000)
        compare(parca("soruIletisi").text, veri.ileti)
        for (let i = 0; i < 3; ++i)
            compare(parca("yakinYer" + i) !== null, i < veri.yer)
        compare(parca("soruYenidenDene").visible, veri.tag === "hata" || veri.tag === "kaldirildi")
        if (veri.tag !== "emin-degil") {
            wait(300)
            compare(parca("tdvListesi").contentY, y)   // kendiliğinden kaymaz
            compare(bp.altta, false)
        }
        if (veri.tag === "kelime") {
            compare(parca("yakinYer0").text, "DEĞİRMENCİ · Ücreti")
            mouseClick(parca("yakinYer1"))
            tryVerify(() => vurgulu(bp).startsWith("Irmağın suyu sabah"))
            verify(parca("yakinYer1").secili)
        } else if (veri.tag === "sinir") {
            mouseClick(parca("yakinYer1"))   // başka madde: ikinci pencere
            tryVerify(() => bp.altta)
            hazir(bp.ustteki)
            compare(bp.ustteki.madde.maddeId, "ornek-irmak")
            tryCompare(bp.ustteki.soru.vurgu, "oge", 1)
            compare(durum(bp.ustteki), "bos")
            bp.ustteki.close()
            tryVerify(() => !bp.altta)
        }
    }

    // Yakın yerler ve iletiler sekiz okuma arka planının çerçevesinde okunur (seçili satırın zemini biraz koyudur).
    function parlaklik(r) {
        const d = (v) => v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * d(r.r) + 0.7152 * d(r.g) + 0.0722 * d(r.b)
    }
    function karsitlik(a, b) {
        const x = parlaklik(a), y = parlaklik(b)
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
    }
    function ustune(s, z) { return Qt.rgba(s.r * s.a + z.r * (1 - s.a), s.g * s.a + z.g * (1 - s.a), s.b * s.a + z.b * (1 - s.a), 1) }
    function test_arka_planlarda_okunur() {
        Sinama.soruDurumu = "kelime"
        maddeAc("degirmenci")
        sorVar()
        Tema.okumaCercevesi = true
        bp.soru.metin = "kim?"
        mouseClick(parca("sorDugmesi"))
        tryVerify(() => durum() === "kelime", 5000)
        mouseClick(parca("yakinYer1"))
        for (const t of Tema.okumaTemalari) {
            Ayarlar.okumaTemasi = t.tema
            for (const ad of ["yakinYer0", "yakinYer1"]) {
                const dugme = parca(ad), yazi = dugme.contentItem.children[0]
                const zemin = ustune(dugme.background.color, Tema.kagit)
                verify(karsitlik(yazi.color, zemin) >= 4.5, t.ad + " " + ad + " " + karsitlik(yazi.color, zemin))
            }
            const ileti = parca("soruIletisi"), yer = parca("tdvAramaYerTutucu"), sor = parca("sorDugmesi")
            verify(karsitlik(ileti.color, Tema.kagit) >= 4.5, t.ad)
            verify(karsitlik(yer.color, ustune(Qt.rgba(Tema.kagitYazi.r, Tema.kagitYazi.g, Tema.kagitYazi.b, 0.05), Tema.kagit)) >= 4.5, t.ad)
            verify(karsitlik(Tema.vurguYazi, Tema.vurgu) >= 4.5, t.ad)
            verify(sor.dolgulu)
        }
    }

    function test_cevap_baska_maddede_ikinci_pencere() {
        Sinama.soruDurumu = "baska"
        maddeAc("degirmenci")
        sorVar()
        compare(parca("ikinciPencere").item, null)   // gerekmedikçe kurulmaz
        const liste = parca("tdvListesi")
        liste.contentY = liste.originY + 40
        const y = liste.contentY
        bp.soru.metin = "kim?"
        mouseClick(parca("sorDugmesi"))
        tryVerify(() => bp.ustteki !== null && bp.ustteki.opened, 5000)
        const ust = bp.ustteki
        hazir(ust)
        compare(ust.ikinci, true)
        compare(ust.width, bp.width - 24)
        compare(ust.madde.maddeId, "degirmen")
        tryVerify(() => vurgulu(ust).startsWith("Değirmenci, köyün yaşlıları"))
        compare(parca("soruIletisi", ust).text, "Cevap bu bölümde")
        compare(SozlukVekili.acilisSayisi("tdv", "degirmen"), 0)   // okur açmadı
        compare(parca("gosterilenMadde").text, "Bu maddede yok. Gösterilen: DEĞİRMEN ›")
        compare(parca("ayricaMadde0").text, "IRMAK")
        verify(!parca("maddeGeri", ust).visible)
        compare(parca("ikinciPencere", ust).item, null)   // özyineleme yok

        // Üsttekinde sorulan sorunun başka maddedeki cevabı aynı pencerede açılır; "Geri" öncekine, gösterdiği yere döner.
        mouseClick(parca("ayricaMadde1", ust))
        tryCompare(ust.madde, "maddeId", "ornek-tasci")
        hazir(ust)
        tryVerify(() => vurgulu(ust) === "Taşçı, seçim gününde değirmencinin yanında durur.")
        compare(parca("ikinciPencere", ust).item, null)
        const geri = parca("maddeGeri", ust)
        tryVerify(() => geri.visible)
        waitForRendering(ust.contentItem)
        mouseClick(geri)
        tryCompare(ust.madde, "maddeId", "degirmen")
        hazir(ust)
        tryVerify(() => vurgulu(ust).startsWith("Değirmenci, köyün yaşlıları"))
        verify(!geri.visible)

        // Esc: önce üstteki. Alttaki bıraktığı yerdedir ve klavyeyi geri alır.
        keyClick(Qt.Key_Escape)
        tryVerify(() => !ust.visible)
        verify(bp.visible)
        compare(liste.contentY, y)
        compare(durum(), "baska")
        // İletiye basınca yeniden açılır; dışına basınca yalnız o kapanır.
        mouseClick(parca("gosterilenMadde"))
        tryVerify(() => ust.opened)
        hazir(ust)
        mouseClick(sinama, 5, 5)
        tryVerify(() => !ust.visible)
        wait(200)
        verify(bp.visible)
        keyClick(Qt.Key_Escape)   // kutu
        compare(bp.soru.metin, "")
        verify(bp.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !bp.visible)
    }

    // Yapay zekânın hiçbir sözü ekrana çıkmaz: cevap yalnız maddenin kendi metnindeki vurgudur; maddede olmayan "alıntı" vurgulanmaz.
    function test_yapay_zeka_sozu_gosterilmez() {
        Sinama.soruDurumu = "zehir"
        maddeAc("degirmenci")
        sorVar()
        bp.soru.metin = "kim?"
        mouseClick(parca("sorDugmesi"))
        tryCompare(bp.soru, "soruDurumu", "madde", 5000)
        wait(300)
        const hepsi = yazilar(bp.contentItem, [])
        verify(hepsi.length > 10)
        for (const t of hepsi)
            verify(t.indexOf("YAPAYZEKA") < 0, t)
        compare(vurgulu(bp), "")
    }

    function test_kisa_tanimda_ve_kapaninca() {
        Sinama.soruDurumu = "madde"
        maddeAc("degirmenci")
        sorVar()
        bp.soru.metin = "kim?"
        bp.soru.sor()
        tryCompare(bp.soru, "soruDurumu", "madde", 5000)
        bp.close()
        tryVerify(() => !bp.visible)
        maddeAc("uzun")
        compare(durum(), "bos")
        compare(bp.soru.metin, "")
    }
}
