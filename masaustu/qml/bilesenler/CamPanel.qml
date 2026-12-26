import QtQuick
import QtQuick.Effects

// Buzlu cam paneli: tuvaldeki `panel` / `kagit` stili —
//   background: yuzey|kagit; border: kalin solid cizgi; border-radius: yaricap; box-shadow: golge;
//   backdrop-filter: blur(22px) saturate(150%)
// Katmanlar (alttan üste):
//   1. KartGolgesi: herkul.org'un iki katmanlı CSS gölgesi, yalnız kutunun dışında.
//   2. Cam: pencerenin ArkaPlan'ının bu bölgesinin kopyası (ShaderEffectSource, live: false; bölge/boyut/tema
//      değişince yenilenir) → MultiEffect bulanıklık + doygunluk, yuvarlatılmış maskeyle kırpılır. Kopya her yanda
//      `pay` kadar geniş alınır: bulanıklık panel kenarında şeffafa düşmez (ArkaPlan da pencereden taşar).
//   3. Dolgu (yuzey/kagit), 4. kenar (CSS'teki gibi dolgunun üstünde), 5. içerik.
// Bulanıklık eşlemesi ölçümle (keskin kenarın profili, Mesa llvmpipe, Qt 6.10): blur 1.0 × blurMax 68 ≈ Gauss
// σ 22 = CSS blur(22px) (CSS blur değeri σ'dır). Doygunluk: MultiEffect saturation 0.5 = CSS saturate(150%)
// (8 tema rengi ile ±2 ölçüldü).
// ArkaPlan, pencerenin `arkaPlan` özelliğinden bulunur (Main.qml); yoksa (ör. sınama penceresi) cam katmanı
// çizilmez, panel düz dolguyla görünür. `kaynak` verilirse (masaüstü Orman Task 12: ormanın zemini ve çizimi) cam
// pencerenin ArkaPlan'ı yerine onu bulandırır; panel kaynağın çocuğu olmamalı (kendini kopyalamaz). `canli`: kaynak
// her değiştiğinde (ör. rüzgârda salınan orman) kopya kendiliğinden yenilenir. `bulaniklik` (CSS blur px) ve
// `doygunluk` (CSS saturate oranı) temanınkinden farklı verilebilir (Orman'ın durum kartı: blur(32px), doygunluk yok).
// İçerik: panel içine konan öğeler paneli dolduran bir kaba girer; iç boşluğu kullanan verir. Tuvaldeki
// bölümler çoğunlukla content-box'tır: dış boyut = içerik + iç boşluk + 2 × kalin (ör. "Okumaya devam et"
// 172 + 56 + 2 = 230 px); box-sizing: border-box yazılanlarda (ör. Ayarlar formu 480) dış boyut verilendir.
Item {
    id: panel
    objectName: "camPanel"

    property bool kagit: false
    property real yaricap: Tema.yaricap
    property color dolgu: kagit ? Tema.kagit : Tema.yuzey
    property bool golgeli: true
    property bool kenarli: true
    property color kenarRengi: Tema.cizgi
    property bool camli: true
    readonly property color yaziRengi: kagit ? Tema.kagitYazi : Tema.murekkep
    property Item kaynak: null
    property bool canli: false
    property real bulaniklik: Tema.bulaniklik
    property real doygunluk: Tema.doygunluk
    readonly property Item arkaPlan: kaynak ? kaynak
                                            : Window.window && Window.window.arkaPlan !== undefined
                                              ? Window.window.arkaPlan : null
    default property alias icerik: icerikKabi.data

    // Bulanık kopyanın her yandaki payı (bulanıklık yarıçapını karşılar).
    readonly property real pay: Math.ceil(camEtkisi.blurMax) + 4
    // Kopyanın kaç kez yeniden istendiği (sınamalar için).
    property int yenilemeSayisi: 0

    function yenile() {
        kopya.scheduleUpdate()
        ++yenilemeSayisi
    }

    function konumla() {
        if (!arkaPlan || !cam.visible)
            return
        const r = panel.mapToItem(arkaPlan, -pay, -pay, width + 2 * pay, height + 2 * pay)
        const eski = kopya.sourceRect
        if (r.x !== eski.x || r.y !== eski.y || r.width !== eski.width || r.height !== eski.height) {
            kopya.sourceRect = r
            yenile()
        }
    }

    onWidthChanged: konumla()
    onHeightChanged: konumla()
    onXChanged: konumla()
    onYChanged: konumla()
    onArkaPlanChanged: konumla()
    Component.onCompleted: konumla()
    // Gizliyken (ör. kapalı soru penceresi) istenen yenileme çizilmez ve kopya boş kalabilir (tema değişip pencere
    // yeniden açılınca cam şeffaf görünüyordu): her görünüşte kopya yeniden alınır.
    onVisibleChanged: if (visible) { konumla(); yenile() }

    // Üst öğeler kayınca (kaydırma, geçiş) panelin pencere konumu değişir; her karede bir kez denetlenir.
    // Pencere başka ekrana geçince (aygıt piksel oranı değişebilir) kopya yeniden alınır.
    Connections {
        target: panel.Window.window
        enabled: cam.visible
        function onAfterAnimating() { panel.konumla() }
        function onScreenChanged() { panel.yenile() }
    }
    Connections {
        target: panel.arkaPlan
        function onWidthChanged() { panel.konumla(); panel.yenile() }
        function onHeightChanged() { panel.konumla(); panel.yenile() }
    }
    // ArkaPlan'ın okuma teması (okuma ekranı açılınca/kapanınca, Sepya seçilince) zemini yeniden boyar.
    Connections {
        target: panel.arkaPlan
        ignoreUnknownSignals: true   // `kaynak` başka bir öğe olabilir
        function onOkumaTemasiDegisti() { panel.yenile() }
    }
    // Yalnız renkler (açık/koyu) değişince; kitap yazısı değişikliği ayrı sinyaldir (Tema.kitapYazisiDegisti).
    Connections {
        target: Tema
        function onDegisti() { panel.yenile() }
    }

    KartGolgesi {
        anchors.fill: parent
        yaricap: panel.yaricap
        visible: panel.golgeli
    }

    Item {
        id: cam
        objectName: "cam"
        x: -panel.pay
        y: -panel.pay
        width: panel.width + 2 * panel.pay
        height: panel.height + 2 * panel.pay
        visible: panel.camli && panel.arkaPlan !== null
        onVisibleChanged: panel.konumla()

        ShaderEffectSource {
            id: kopya
            objectName: "camKopyasi"
            anchors.fill: parent
            sourceItem: cam.visible ? panel.arkaPlan : null
            live: panel.canli
            hideSource: false
            visible: false
        }

        Item {
            id: maske
            anchors.fill: parent
            visible: false
            layer.enabled: true
            Rectangle {
                x: panel.pay
                y: panel.pay
                width: panel.width
                height: panel.height
                radius: panel.yaricap
                color: "black"
                antialiasing: true
            }
        }

        MultiEffect {
            id: camEtkisi
            objectName: "camEtkisi"
            anchors.fill: parent
            source: kopya
            autoPaddingEnabled: false
            blurEnabled: true
            // 68, belgelenen anlamlı aralığın (2–64) dışında; bilerek. Keskin kenar profilinden ölçülen Gauss σ
            // (Mesa llvmpipe, Qt 6.10, 1×; Task 6 kalibre*.png):
            //   blurMax 64 × blur 0.7 → σ 11.9 (CSS'in yarısı)     64 × 1.0 → σ 20.0 (2σ ölçüsü 22.8)
            //   blurMax 68 × 1.0      → σ 22.0 (2σ ölçüsü 23.1) = CSS blur(22px)
            //   64 × 1.0 + blurMultiplier 0.1 → σ 21.8 ama 2σ ölçüsü 25.8 (kuyruk Gauss değil)
            // 68 sınırlanmıyor (64'ten farklı ölçüldü). Qt 6.8'de görsel ölçüm yapılmadı (ev sunucusunda GL yok): Task 13.
            blurMax: Math.round(panel.bulaniklik * 68 / 22)
            blur: 1.0
            saturation: panel.doygunluk - 1
            maskEnabled: true
            maskSource: maske
        }
    }

    Rectangle {
        objectName: "camDolgusu"
        anchors.fill: parent
        radius: panel.yaricap
        color: panel.dolgu
        antialiasing: true
    }

    Rectangle {
        objectName: "camKenari"
        anchors.fill: parent
        radius: panel.yaricap
        color: "transparent"
        border.width: Tema.kalin
        border.color: panel.kenarRengi
        antialiasing: true
        visible: panel.kenarli
    }

    Item {
        id: icerikKabi
        anchors.fill: parent
    }
}
