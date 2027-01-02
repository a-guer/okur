import QtQuick
import QtQuick.Controls.Basic

// Lügat panelinin bir satırı (LugatDenetleyici.satirlar / MaddeDenetleyici.kucukPencere.satirlar haritası), tuval
// EkranLugat'taki biçimiyle:
//   - tdv / kubbealti / herkul: kart (`kart`: yuzey2 dolgu, kalin cizgi kenar, yaricap; iç boşluk 14/16; aralık 6):
//     etiket 12 px 700 .05em vurgu ("TDV · İHLÂS"), sağda rozet (vurgu/vurguYazi, en az 26 × 22, köşe 11, 12 px;
//     sayı 0 ise yok); gövde 15 px (metinPuntosu) satır 1.5 (Kubbealtı: her anlam ayrı satır); TDV kartının altında
//     "Büyük pencerede aç ›" 13 px soluk (kelime kartında, anlam yerine ileti yazan Kubbealtı kartında
//     "Maddeyi aç ›");
//   - parca (söz öbeğinin parçası): aynı kart; etiketin sağında "›" (maddesi varsa), kısa anlam en çok 3 satır; maddesi yoksa
//     etiket kelimenin kendisi, metin ileti (soluk), kart düğme değil;
//   - kok (basılan kelimenin sözlükteki kökü; ötekilerin altında): aynı kart; etiket "Kökü: ŞEFKAT" / "Onun kökü: …", sağında "›",
//     altında anlamları (kapalı bağda yalnız etiket);
//   - söz öbeğinin maddesinde (veri.buyukBaslik) etiket yalnız sözlüğün adı, bulunan başlık altında 18 px 600; anlamı cümleyle
//     karşılaştırılamadıysa kartın altında veri.dipnot (13 px soluk); başka bir başlığın göndermesiyle bulunduysa başlığın
//     altında veri.yonlendirme (13 px soluk; baskaAnlam'da da);
//   - obekDurumu (15 px; aranırken dönen simgeyle, soluk), parcalarBasligi (13 px 600), sozlukteYok (13 px soluk);
//   - kelimeBasligi (üstteki mananın altındaki kelimenin adı): kalin cizgi ayraç, altında baslikFont 19 px; düğme değil;
//   - baskaAnlam: ileti 14 px (varsa), altında basılan başlık ("KUBBEALTI · … ›");
//   - ayrinti (TDV kartının altında; tanımın yazısı başka maddede): tıklanan satır 14 px ("Ayrıntısı: el-HİDÂYE ›");
//   - ilgiliTdv: tıklanan satır 14 px ("İlgili TDV maddesi: ZAMAN ›", rozetli) ve digerMadde ("TDV’de aynı adlı 2. madde: … ›"); eminDegil: 13 px soluk; ileti: 15 px soluk.
// `tiklanir` (panelde TDV, Kubbealtı ve ilgili TDV) ise kart düğmedir: `tiklandi`. Tıklama odak almaz (okuyucunun
// klavyesi sürer); Tab ile erişilir.
AbstractButton {
    id: satir

    required property var veri
    property bool tiklanir: false
    property real metinPuntosu: 15   // kart gövdesi (Okur Sunum kitap yazısıyla büyütür)
    readonly property string tur: veri ? veri.tur : ""
    readonly property bool baskaAnlam: tur === "baskaAnlam"
    readonly property bool duzDugme: tur === "ilgiliTdv" || tur === "ayrinti" || tur === "digerMadde" || baskaAnlam
    readonly property bool parca: tur === "parca"
    readonly property bool kok: tur === "kok"
    readonly property bool kelimeBasligi: tur === "kelimeBasligi"
    readonly property bool araniyor: tur === "obekDurumu" && veri.araniyor === true
    readonly property string buyukBaslik: veri && veri.buyukBaslik === true ? veri.baslik : ""
    readonly property string dipnot: veri && veri.dipnot ? veri.dipnot : ""
    readonly property string yonlendirme: veri && veri.yonlendirme ? veri.yonlendirme : ""
    readonly property bool parcaAcilir: parca && veri.acilir === true
    readonly property bool kart: tur === "tdv" || tur === "kubbealti" || tur === "herkul" || parca || kok
    readonly property bool dugme: tiklanir && (tur === "tdv" || tur === "kubbealti" || kok || duzDugme || parcaAcilir)
    readonly property var anlamlar: veri && veri.anlamlar ? veri.anlamlar : []
    readonly property string ayirt: veri && veri.ayirt ? veri.ayirt : ""
    // İleti art arda satırların ilkinde yazılır; erişilebilir ad her satırda söyler.
    readonly property string baskaIletisi: "Sözlükte var, ama bu cümledeki anlamı farklı."
    signal tiklandi()

    objectName: "kart_" + tur
    enabled: dugme
    hoverEnabled: dugme
    focusPolicy: dugme ? Qt.TabFocus : Qt.NoFocus
    padding: kart ? Tema.kalin : 0
    leftPadding: kart ? 16 + Tema.kalin : 0
    rightPadding: leftPadding
    topPadding: kart ? 14 + Tema.kalin : duzDugme ? 8 : 0
    bottomPadding: topPadding
    implicitWidth: 300
    implicitHeight: topPadding + bottomPadding + (kart ? kartIcerik.implicitHeight : duzYukseklik)
    readonly property real duzYukseklik: duzIcerik.y + duzIcerik.implicitHeight + (duzYonlendirme.visible ? duzYonlendirme.height + 2 : 0)
                                          + (duzAyirt.visible ? duzAyirt.height + 2 : 0)
    Accessible.role: dugme ? Accessible.Button : tur === "parcalarBasligi" || kelimeBasligi ? Accessible.Heading : Accessible.StaticText
    Accessible.name: !veri ? "" : kelimeBasligi ? veri.baslik : buyukBaslik.length > 0 ? [veri.etiket + ": " + buyukBaslik, yonlendirme, ayirt, dipnot].filter(s => s.length > 0).join(", ")
                            : baskaAnlam ? [veri.etiket, yonlendirme, ayirt, baskaIletisi].filter(s => s.length > 0).join(", ")
                            : parca ? veri.etiket + ": " + veri.metin + (veri.emin ? "" : " (emin değil)")
                                    : (veri.etiket || veri.metin || "") + (ayirt.length > 0 ? ", " + ayirt : "")
    onClicked: satir.tiklandi()

    background: Item {
        // Tuvaldeki `kart`: dolgu yuzey2, kenar CSS'teki gibi dolgunun üstünde (CamPanel'deki gibi iki katman; tek
        // Rectangle'da yarı saydam kenar dolguya binmez, koyu temada sönük kalır).
        Rectangle {
            objectName: "kartDolgusu"
            anchors.fill: parent
            visible: satir.kart
            radius: Tema.yaricap
            color: Tema.yuzey2
            border.width: 0
            antialiasing: true
        }
        Rectangle {
            objectName: "kartKenari"
            anchors.fill: parent
            visible: satir.kart
            radius: Tema.yaricap
            color: "transparent"
            border.width: Tema.kalin
            border.color: Tema.cizgi
            antialiasing: true
        }
        Rectangle {   // basma/üstüne gelme geri bildirimi (tuvalde yok; ince)
            anchors.fill: parent
            visible: satir.kart
            radius: Tema.yaricap
            color: Tema.murekkep
            opacity: satir.down ? 0.08 : satir.hovered ? 0.04 : 0
            antialiasing: true
        }
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -3
            radius: Tema.yaricap + 3
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: satir.visualFocus
            antialiasing: true
        }
    }

    contentItem: Item {
        implicitHeight: satir.kart ? kartIcerik.implicitHeight : satir.duzYukseklik

        // ---- Kart (tdv, kubbealti, herkul) ----
        Column {
            id: kartIcerik
            visible: satir.kart
            width: parent.width
            spacing: 6

            Item {   // etiket satırı: rozetle ortalanır (flex align-items: center)
                width: parent.width
                height: Math.max(etiket.height, rozet.visible ? rozet.height : 0)
                Yazi {
                    objectName: "parcaOku"
                    visible: (satir.parcaAcilir || satir.kok) && satir.tiklanir
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: "›"
                    punto: 16
                    color: satir.hovered ? Tema.vurgu : Tema.soluk
                }
                Yazi {
                    id: etiket
                    objectName: satir.kart ? "kartEtiketi_" + satir.tur : ""   // kart değilse adı duzYazi taşır
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - (rozet.visible ? rozet.width + 8 : 0) - (satir.parcaAcilir || satir.kok ? 16 : 0)
                    elide: Text.ElideRight
                    text: satir.veri ? satir.veri.etiket : ""
                    punto: 12
                    agirlik: 700
                    harfAraligi: satir.parca && !satir.parcaAcilir ? 0 : 0.05
                    color: satir.parca && !satir.parcaAcilir ? Tema.murekkep : Tema.vurgu
                }
                Rozet {
                    id: rozet
                    objectName: "kartRozeti_" + satir.tur
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    sayi: satir.veri ? satir.veri.sayi : 0
                }
            }
            Yazi {
                objectName: "kartBasligi_" + satir.tur
                visible: text.length > 0
                width: parent.width
                text: satir.buyukBaslik
                wrapMode: Text.Wrap
                punto: Math.max(18, satir.metinPuntosu + 2)
                agirlik: 600
                satirAraligi: 1.25
            }
            Yonlendirme { objectName: "kartYonlendirmesi_" + satir.tur }
            Ayirt { objectName: "kartAyirt_" + satir.tur }
            Yazi {
                objectName: "kartMetni_" + satir.tur
                width: parent.width
                visible: text.length > 0 && (satir.tur !== "kubbealti" || satir.anlamlar.length === 0)
                text: satir.veri ? satir.veri.metin : ""
                wrapMode: Text.Wrap
                maximumLineCount: satir.parca ? 3 : 2147483647
                elide: satir.parca ? Text.ElideRight : Text.ElideNone
                punto: satir.metinPuntosu
                satirAraligi: 1.5
                color: satir.parca && !satir.parcaAcilir ? Tema.soluk : Tema.murekkep
            }
            Yazi {
                objectName: "parcaEminDegil"
                visible: text.length > 0
                width: parent.width
                text: satir.parcaAcilir && !satir.veri.emin ? "(emin değil)" : ""
                wrapMode: Text.Wrap
                punto: 13
                satirAraligi: 1.4
                color: Tema.soluk
            }
            Repeater {
                model: satir.tur === "kubbealti" || satir.kok ? satir.anlamlar : []
                Yazi {
                    required property string modelData
                    objectName: "kubbealtiAnlami"
                    width: kartIcerik.width
                    text: modelData
                    wrapMode: Text.Wrap
                    punto: satir.metinPuntosu
                    satirAraligi: 1.5
                }
            }
            Yazi {
                objectName: "kartDipnotu"
                visible: text.length > 0
                width: parent.width
                text: satir.dipnot
                wrapMode: Text.Wrap
                punto: 13
                satirAraligi: 1.4
                color: Tema.soluk
            }
            Yazi {
                objectName: "buyukPenceredeAc"
                visible: satir.tiklanir && (satir.tur === "tdv" || (satir.tur === "kubbealti" && satir.veri.metin.length > 0))
                text: satir.tur === "tdv" ? "Büyük pencerede aç ›" : "Maddeyi aç ›"
                punto: 13
                color: satir.hovered ? Tema.vurgu : Tema.soluk
            }
        }

        // ---- Kart olmayanlar ----
        Rectangle {
            id: kelimeAyraci
            objectName: "kelimeAyraci"
            visible: satir.kelimeBasligi
            width: parent.width
            height: Tema.kalin
            color: Tema.cizgi
        }
        Yazi {
            id: baskaMetni
            objectName: "baskaAnlamIletisi"
            visible: satir.baskaAnlam && text.length > 0
            width: parent.width
            text: satir.baskaAnlam ? satir.veri.metin : ""
            wrapMode: Text.Wrap
            punto: 14
            satirAraligi: 1.4
            color: Tema.soluk
        }
        Ayirt {
            id: duzAyirt
            objectName: "duzAyirt_" + satir.tur
            visible: !satir.kart && text.length > 0
            y: duzIcerik.y + duzIcerik.height + 2 + (duzYonlendirme.visible ? duzYonlendirme.height + 2 : 0)
        }
        Yonlendirme {
            id: duzYonlendirme
            objectName: "duzYonlendirme"
            visible: !satir.kart && text.length > 0
            y: duzIcerik.y + duzIcerik.height + 2
        }
        Row {
            id: duzIcerik
            visible: !satir.kart
            y: baskaMetni.visible ? baskaMetni.height + 6 : satir.kelimeBasligi ? kelimeAyraci.height + 14 : 0
            width: parent.width
            spacing: 8
            Simge {
                id: araniyorSimgesi
                objectName: "obekAraniyor"
                anchors.verticalCenter: parent.verticalCenter
                visible: satir.araniyor
                ad: "esitle"
                boyut: 16
                renk: Tema.soluk
                RotationAnimator on rotation {
                    // Parça geldikçe satırlar yeniden kurulur: dönüş saatten sürer, baştan başlamaz.
                    readonly property real basla: (Date.now() % 1100) / 1100 * 360
                    running: araniyorSimgesi.visible
                    from: basla
                    to: basla + 360
                    duration: 1100
                    loops: Animation.Infinite
                }
            }
            Yazi {
                id: duzYazi
                objectName: satir.duzDugme ? "kartEtiketi_" + satir.tur
                                           : satir.tur === "ileti" ? "lugatIleti" : satir.tur
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, duzIcerik.width - (ilgiliRozet.visible ? ilgiliRozet.width + 8 : 0)
                                - (ok.visible ? ok.width + 8 : 0) - (satir.araniyor ? araniyorSimgesi.width + 8 : 0))
                wrapMode: Text.Wrap
                text: !satir.veri ? "" : satir.kelimeBasligi ? satir.veri.baslik : satir.duzDugme ? satir.veri.etiket
                                       : satir.tur === "eminDegil" ? satir.veri.etiket || satir.veri.metin
                                                                    : satir.veri.metin
                baslik: satir.kelimeBasligi
                punto: satir.kelimeBasligi ? 19 : satir.duzDugme ? 14 : satir.tur === "ileti" || satir.tur === "obekDurumu" ? 15 : 13
                agirlik: satir.kelimeBasligi ? Tema.baslikAgirlik : satir.tur === "parcalarBasligi" ? 600 : 400
                satirAraligi: satir.tur === "obekDurumu" ? 1.4 : 0
                color: satir.duzDugme ? (satir.hovered ? Tema.vurgu : Tema.murekkep)
                       : satir.tur === "parcalarBasligi" || satir.kelimeBasligi || (satir.tur === "obekDurumu" && !satir.araniyor) ? Tema.murekkep : Tema.soluk
            }
            Rozet {
                id: ilgiliRozet
                anchors.verticalCenter: parent.verticalCenter
                visible: satir.tur === "ilgiliTdv" && sayi > 0
                sayi: satir.veri && satir.tur === "ilgiliTdv" ? satir.veri.sayi : 0
            }
            Yazi {
                id: ok
                anchors.verticalCenter: parent.verticalCenter
                visible: satir.duzDugme && satir.tiklanir
                text: "›"
                punto: 14
                color: duzYazi.color
            }
        }
    }

    // Maddeyi bulduran göndermeyi söyleyen satır, başlığın altında.
    component Yonlendirme: Yazi {
        visible: text.length > 0
        width: parent.width
        text: satir.yonlendirme
        wrapMode: Text.Wrap
        punto: 13
        satirAraligi: 1.4
        color: Tema.soluk
    }

    // Aynı adlı maddeleri ayıran satır (sunucunun `ayirt`ı), başlığın altında.
    component Ayirt: Yazi {
        visible: text.length > 0
        width: parent.width
        text: satir.ayirt
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
        punto: 13
        satirAraligi: 1.4
        color: Tema.soluk
    }

    // Açılış sayısı rozeti (0 ise yok). Tuvalde `min-width: 26px; padding: 0 7px` content-box'tır: en az 40 geniş;
    // yazı etiketin 700 ağırlığını miras alır.
    component Rozet: Rectangle {
        property int sayi: 0
        visible: sayi > 0
        width: Math.max(26, rozetYazisi.implicitWidth) + 14
        height: 22
        radius: 11
        color: Tema.vurgu
        antialiasing: true
        Yazi {
            id: rozetYazisi
            objectName: "rozetYazisi"
            anchors.centerIn: parent
            text: parent.sayi
            punto: 12
            agirlik: 700
            color: Tema.vurguYazi
        }
    }
}
