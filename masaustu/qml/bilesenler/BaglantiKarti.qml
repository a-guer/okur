import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// "Bağlantı dosyası gerekli" kartı (masaüstü 6): bağlantı dosyası yokken (VeriVekili.baglantiVar false) Bağlan
// ekranında kod formunun, sözlük panelinde sonuçların yerine çıkar. Ev sahibinin dilinde iki biçim:
//  - `genis` (Bağlan'ın 520 px cam paneli; çerçeveyi panel verir): Bağlan adımlarının başlığı gibi 48 px simge rozeti
//    (boya dolgu, kalin cizgi kenar, yaricap; `dosya` simgesi vurgu) + `ustSatir` (12 px 700 .08em soluk, ör.
//    "ADIM 2 / 4") + başlık 26 px baslikFont; aralık 18; açıklama 15 px satır 1.5; tam genişlikte 48 px birincil
//    "İçe aktar…" (15 px 600), kod adımının "Bağlan" düğmesi gibi.
//  - dar (Lügat paneli): paneldeki sözlük kartlarının (SozlukSatiri `kart`) biçimi: yuzey2 dolgu, kalin cizgi kenar,
//    yaricap, iç boşluk 14/16, aralık 6; başlık kart etiketi gibi 12 px 700 .05em vurgu büyük harf; açıklama 15 px
//    satır 1.5; 10 px sonra 38 px birincil "İçe aktar…" (14 px).
// `mesgul` (Okur Sunum: dosyadaki anahtar saklanıyor): düğme "Kaydediliyor…" der ve basılamaz.
// Hata (BaglantiDosyasiPenceresi.hata) düğmenin üstünde Tema.hata ile; yeni seçim başlayınca silinir.
Item {
    id: kart
    objectName: "baglantiKarti"

    property bool genis: false
    property bool mesgul: false
    property string ustSatir
    property alias eylemler: pencereOgesi.eylemler
    readonly property alias dosyaPenceresi: pencereOgesi
    readonly property string baslik: "Bağlantı dosyası gerekli"
    property string aciklama: "Eşitleme, sözlük ve okuma planları için sorumlunun verdiği "
                                       + "okur-baglanti.json dosyasını içe aktar."
    signal iceAktarildi()

    function iceAktarAc() {
        pencereOgesi.hata = ""
        pencereOgesi.open()
    }
    function odakla() { dugme.forceActiveFocus() }

    implicitWidth: 360
    implicitHeight: sutun.implicitHeight + (genis ? 0 : 2 * (14 + Tema.kalin))
    Accessible.role: Accessible.Grouping
    Accessible.name: baslik

    // Dar biçimin kartı: dolgu ve (CSS'teki gibi dolgunun üstünde) kenar.
    Rectangle {
        anchors.fill: parent
        visible: !kart.genis
        radius: Tema.yaricap
        color: Tema.yuzey2
        antialiasing: true
    }
    Rectangle {
        anchors.fill: parent
        visible: !kart.genis
        radius: Tema.yaricap
        color: "transparent"
        border.width: Tema.kalin
        border.color: Tema.cizgi
        antialiasing: true
    }

    Column {
        id: sutun
        x: kart.genis ? 0 : 16 + Tema.kalin
        y: kart.genis ? 0 : 14 + Tema.kalin
        width: kart.width - 2 * x
        spacing: kart.genis ? 18 : 6

        // Geniş başlık: rozet + üst satır + başlık (Bağlan'ın adım başlığı).
        Row {
            visible: kart.genis
            width: parent.width
            spacing: 16
            Rectangle {
                id: rozet
                width: 48
                height: 48
                radius: Tema.yaricap
                color: Tema.boya
                border.width: Tema.kalin
                border.color: Tema.cizgi
                antialiasing: true
                Simge {
                    anchors.centerIn: parent
                    ad: "dosya"
                    boyut: 22
                    renk: Tema.vurgu
                }
            }
            Column {
                width: parent.width - rozet.width - parent.spacing
                spacing: 4
                Yazi {
                    visible: kart.ustSatir.length > 0
                    text: kart.ustSatir
                    punto: 12
                    agirlik: 700
                    harfAraligi: 0.08
                    color: Tema.soluk
                }
                Yazi {
                    objectName: "baglantiKartiBasligi"
                    width: parent.width
                    text: kart.baslik
                    baslik: true
                    punto: 26
                    satirAraligi: 1.15
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.Heading
                }
            }
        }

        // Dar başlık: sözlük kartının etiketi.
        Yazi {
            objectName: "baglantiKartiEtiketi"
            visible: !kart.genis
            width: parent.width
            text: Yardimci.buyukHarf(kart.baslik)
            punto: 12
            agirlik: 700
            harfAraligi: 0.05
            color: Tema.vurgu
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
            Accessible.name: kart.baslik
        }

        Yazi {
            objectName: "baglantiKartiAciklamasi"
            width: parent.width
            // Dosya adı satır sonunda tireden bölünmez (U+2060 WORD JOINER: genişliksiz, okunmaz).
            text: kart.aciklama.replace(/okur-(sunum-)?baglanti/g, ad => ad.replace(/-/g, "-\u2060"))
            Accessible.name: kart.aciklama
            punto: 15
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        Yazi {
            objectName: "baglantiKartiHatasi"
            width: parent.width
            visible: text.length > 0
            topPadding: kart.genis ? 0 : 4
            text: pencereOgesi.hata
            punto: kart.genis ? 14 : 13
            satirAraligi: 1.45
            color: Tema.hata
            wrapMode: Text.Wrap
            Accessible.role: Accessible.AlertMessage
        }

        Item {   // dar biçimde düğmenin üstünde 10 px (aralık 6 + 4)
            visible: !kart.genis
            width: 1
            height: 4
        }

        Dugme {
            id: dugme
            objectName: "baglantiKartiDugmesi"
            width: kart.genis ? parent.width : implicitWidth
            text: kart.mesgul ? "Kaydediliyor…" : "İçe aktar…"
            kapali: kart.mesgul
            simge: "dosya"
            simgeBoyu: kart.genis ? 18 : 16
            yukseklik: kart.genis ? 48 : 38
            yatayBosluk: kart.genis ? 14 : 16
            punto: kart.genis ? 15 : 14
            agirlik: 600
            focusPolicy: kart.genis ? Qt.StrongFocus : Qt.TabFocus
            onClicked: kart.iceAktarAc()
        }
    }

    BaglantiDosyasiPenceresi {
        id: pencereOgesi
        onIceAktarildi: kart.iceAktarildi()
    }
}
