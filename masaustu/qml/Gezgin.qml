pragma Singleton
import QtQuick

// Ekran gezgini: Main.qml'deki StackView'u (yigin) sürer. `ekran` bir ad ("Kutuphane" → ekranlar/Kutuphane.qml),
// bir URL ya da Component olabilir. Bileşen önce kurulur: dosyası olmayan ekran yığına bozuk girmez.
QtObject {
    id: gezgin

    property var yigin: null

    // Sözlük bağlantı nabzı yalnız yığının üstünde bir Okuma ekranı varken çalışır (üst çubuktaki "Sözlük bağlı"
    // noktası). Uygulama düzeyinde izlenir: kok() yığını boşaltırken Okuma ekranı (ve onun bağlantıları) yok olur,
    // ekranın kendisi durdurmayı göremezdi.
    readonly property bool okumaUstte: yigin !== null && yigin.currentItem !== null
                                       && yigin.currentItem.objectName === "okumaEkrani"
    onOkumaUstteChanged: {
        if (okumaUstte)
            SozlukVekili.nabizBaslat()
        else
            SozlukVekili.nabizDurdur()
    }

    // Çerçeve okuma temasını izler (Tema.okumaCercevesi): üstteki ekran Okuma ya da okumadan açılan İçindekiler / Notlar
    // (ekranın okumaCercevesi özelliği). Öteki ekranlar uygulamanın temasındadır.
    readonly property bool okumaCercevesi: yigin !== null && yigin.currentItem !== null
                                           && yigin.currentItem.okumaCercevesi === true
    onOkumaCercevesiChanged: Tema.okumaCercevesi = okumaCercevesi

    // Bağlantı dosyası içe aktarıldı (ör. okurken sözlük panelinin kartından): nabız baştan (bilinmiyor) ve hemen
    // yoklar; bağlantısız geçen sürenin "bağlı değil"i 20 sn kalmaz.
    readonly property Connections baglantiIzleyici: Connections {
        target: VeriVekili
        function onBaglantiDegisti() {
            if (gezgin.okumaUstte) {
                SozlukVekili.nabizDurdur()
                SozlukVekili.nabizBaslat()
            }
        }
    }

    function ekranAdresi(ekran) {
        if (typeof ekran === "string" && ekran.indexOf("/") < 0 && ekran.indexOf(".qml") < 0)
            return Qt.resolvedUrl("ekranlar/" + ekran + ".qml")
        return ekran
    }

    // Son bilesen() çağrısında ekran dosyası yok muydu (sonraki görevlerin ekranları)?
    property bool sonEkranYok: false

    // Ekranın bileşeni ya da null. Yalnız dosyası olmayan ekran "henüz yok" sayılır; gerçek hata (sözdizimi, içe
    // aktarma) uyarılır, gizlenmez.
    function bilesen(ekran) {
        sonEkranYok = false
        if (typeof ekran === "object" && ekran !== null && ekran.createObject !== undefined)
            return ekran
        const adres = ekranAdresi(ekran)
        // Dosya denetimi Qt'nin (çevrilebilen) hata metnine bakmaz.
        if (!Yardimci.dosyaVar(adres)) {
            sonEkranYok = true
            console.info("Gezgin: ekran henüz yok:", ekran)
            return null
        }
        const c = Qt.createComponent(adres)
        if (c.status !== Component.Error)
            return c
        console.warn("Gezgin: ekran kurulamadı:", ekran, c.errorString())
        return null
    }

    // Ekran yoksa (henüz yazılmamış) `Sonraki sürümde` bildirimi gösterilir.
    function ac(ekran, ozellikler) {
        if (!yigin) {
            console.warn("Gezgin: yığın yok")
            return null
        }
        const c = bilesen(ekran)
        if (!c) {
            if (sonEkranYok)
                Bildirim.goster("Sonraki sürümde")
            return null
        }
        return yigin.push(c, ozellikler || {})
    }

    // Yığını boşaltıp yalnız bu ekranı bırakır (ör. Bağlan → Kütüphane).
    function kok(ekran, ozellikler) {
        if (!yigin)
            return null
        const c = bilesen(ekran)
        if (!c)
            return null
        yigin.clear()
        return yigin.push(c, ozellikler || {})
    }

    function geri() {
        if (yigin && yigin.depth > 1)
            yigin.pop()
    }
}
