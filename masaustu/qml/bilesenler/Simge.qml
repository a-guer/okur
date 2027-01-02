import QtQuick
import QtQuick.Shapes

// Tuvaldeki çizgi simgeleri (24×24 viewBox, stroke-width 2, yuvarlak uç/birleşim; currentColor = renk).
// `ad` bilinen simgelerden biri ya da `yol` doğrudan SVG yol verisi.
Item {
    id: simge
    property string ad
    property string yol: yollar[ad] || ""
    property color renk: Tema.murekkep
    property color dolgu: "transparent"   // kapalı yolların içi (ör. dolu yer imi)
    property real boyut: 18
    property real kalinlik: 2

    readonly property var yollar: ({
        "geri": "M15 18l-6-6 6-6",
        "ileri": "M9 18l6-6-6-6",
        "ara": "M18 11a7 7 0 1 1-14 0a7 7 0 1 1 14 0M20 20l-3.5-3.5",
        "yerimi": "M6 3h12v18l-6-4-6 4z",
        "asagi": "M6 9l6 6 6-6",
        "tamam": "M20 6L9 17l-5-5",
        "defter": "M6 3h11a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H6zM9.5 3v18M4 7.5h3M4 12h3M4 16.5h3",
        "yildiz": "M12 3v18M4.2 7.5l15.6 9M19.8 7.5l-15.6 9",
        "katman": "M12 3l9 5-9 5-9-5zM3 13l9 5 9-5",
        "ekle": "M12 5v14M5 12h14",
        "paylas": "M21 5a3 3 0 1 1-6 0a3 3 0 1 1 6 0M9 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0M21 19a3 3 0 1 1-6 0a3 3 0 1 1 6 0M8.59 13.51l6.83 3.98M15.41 6.51l-6.82 3.98",
        "paylasmayiBirak": "M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2M13 7a4 4 0 1 1-8 0a4 4 0 1 1 8 0M22 11h-6",
        "kisiler": "M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2M13 7a4 4 0 1 1-8 0a4 4 0 1 1 8 0M22 21v-2a4 4 0 0 0-3-3.87M16 3.13a4 4 0 0 1 0 7.75",
        "ucnokta": "M5 12h.01M12 12h.01M19 12h.01",
        "indir": "M12 3v12M7 10.5l5 5 5-5M5 21h14",
        "kalem": "M12 20h9M16.5 3.5a2.12 2.12 0 0 1 3 3L7 19l-4 1 1-4z",
        "cop": "M3 6h18M8 6V4.5A1.5 1.5 0 0 1 9.5 3h5A1.5 1.5 0 0 1 16 4.5V6M19 6l-1 13a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6M10 11v6M14 11v6",
        "kapat": "M18 6L6 18M6 6l12 12",
        "kopya": "M11 9h9a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2h-9a2 2 0 0 1-2-2v-9a2 2 0 0 1 2-2zM5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1",
        "kumSaati": "M6 2h12M6 22h12M7 2v3.5a5 5 0 0 0 2 4L12 12l3-2.5a5 5 0 0 0 2-4V2M7 22v-3.5a5 5 0 0 1 2-4L12 12l3 2.5a5 5 0 0 1 2 4V22",
        "sayfa": "M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8zM14 2v6h6M8 13h8M8 17h5",
        "buyut": "M11 4a7 7 0 1 1 0 14a7 7 0 1 1 0-14M21 21l-4.35-4.35M11 8v6M8 11h6",
        "kucult": "M11 4a7 7 0 1 1 0 14a7 7 0 1 1 0-14M21 21l-4.35-4.35M8 11h6",
        "taranmis": "M3 7V5a2 2 0 0 1 2-2h2M17 3h2a2 2 0 0 1 2 2v2M21 17v2a2 2 0 0 1-2 2h-2M7 21H5a2 2 0 0 1-2-2v-2M7 12h10",
        "anahtar": "M21 2l-2 2m-7.61 7.61a5.5 5.5 0 1 1-7.778 7.778 5.5 5.5 0 0 1 7.777-7.777zm0 0L15.5 7.5m0 0l3 3L22 7l-3-3m-3.5 3.5L19 4",
        "dosya": "M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8zM14 2v6h6M12 18v-6M9 15l3 3 3-3",
        "kalkan": "M12 22s8-4 8-10V5l-8-3-8 3v7c0 6 8 10 8 10z",
        "esitle": "M23 4v6h-6M1 20v-6h6M3.51 9a9 9 0 0 1 14.85-3.36L23 10M1 14l4.64 4.36A9 9 0 0 0 20.49 15",
        // Durum simgeleri (§7.11; DurumSimgesi): aynı optik boy (r = 9 daire ya da onun kutusu), biçimleri ayrı (renk körlüğü).
        "durumTik": "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0M8.4 12.3l2.5 2.5 4.8-5.1",
        "durumOklar": "M20.8 5.6v4.8h-4.8M3.2 18.4v-4.8h4.8M5.21 9.6a7.2 7.2 0 0 1 11.88-2.69L20.8 10.4M3.2 13.6l3.71 3.49A7.2 7.2 0 0 0 18.79 14.4",
        "durumBulutYok": "M21.55 16.45A4.5 4.5 0 0 0 17.4 10.2h-1.13a7.2 7.2 0 0 0-6.35-5.4M5.7 5.7a7.2 7.2 0 0 0 3.6 13.5h8.1a4.5 4.5 0 0 0 1.53-.27M3 3l18 18",
        "durumUnlem": "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0M12 7.6v5.2M12 16.3v.1",
        "durumArti": "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0M12 8.4v7.2M8.4 12h7.2",
        "durumSaat": "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0M12 7.2v4.8l3.2 2.4",
        "ayarlar": "M15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 0 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 0 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 0 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 0 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 0 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z"
    })

    implicitWidth: boyut
    implicitHeight: boyut
    Accessible.ignored: true

    Shape {
        width: 24
        height: 24
        scale: simge.boyut / 24
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: simge.renk
            strokeWidth: simge.kalinlik
            fillColor: simge.dolgu
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: simge.yol }
        }
    }
}
