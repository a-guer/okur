import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Sözlükte aramanın sonuçları (SozlukAramasi): satırlar "TDV  ŞEFKAT" / "KUBBEALTI  ŞEFKATLİ" ve tek iletisi (aranıyor, yok, hata +
// "Yeniden dene"; sözlük kapalıysa "Sözlüğü aç"). Okuma ekranının kutusu ve Kelimeler ekranının "Sözlükte" bölümü kullanır. Yeni harfler
// aranırken önceki sonuçlar soluk durur. `secili` klavyeyle seçilen satır (kutuda); satırlar Tab ile de gezilir.
Column {
    id: oneriler

    required property SozlukAramasi arama
    property real yan: 18
    property int secili: -1
    property bool sessiz: false    // "Aranıyor…" ve "madde yok" yazılmaz (kutuda soru yazılırken); hata yazılır
    property bool ayracli: false   // satırların altında ince çizgi (Kelimeler listesi gibi)
    readonly property int sayi: arama.sonuclar.length
    signal secildi(string site, string maddeId)
    signal odaklandi(Item satir)   // klavyeyle gelinen satır (kaydırıp göstermek kullanana kalır)
    signal ustundenCikildi()       // ilk satırda yukarı ok

    function satir(i) { return satirlar.itemAt(i) }
    function ac(i) {
        const s = arama.sonuclar[i]
        if (s)
            secildi(s.site, s.id)
    }

    Repeater {
        id: satirlar
        model: oneriler.arama.sonuclar
        AbstractButton {
            id: oneri
            required property var modelData
            required property int index
            readonly property bool secili: index === oneriler.secili
            objectName: "sozlukOnerisi" + index
            width: oneriler.width
            implicitHeight: 44
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            opacity: oneriler.arama.durum === "araniyor" ? 0.5 : 1
            Accessible.role: Accessible.ListItem
            Accessible.name: kaynak.text + ", " + modelData.baslik
            Accessible.selected: secili
            onClicked: oneriler.ac(index)
            onActiveFocusChanged: if (activeFocus) oneriler.odaklandi(oneri)
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            Keys.onDownPressed: if (index + 1 < oneriler.sayi) oneriler.satir(index + 1).forceActiveFocus(Qt.TabFocusReason)
            Keys.onUpPressed: index > 0 ? oneriler.satir(index - 1).forceActiveFocus(Qt.BacktabFocusReason) : oneriler.ustundenCikildi()
            background: Item {
                Rectangle {
                    anchors.fill: parent
                    radius: oneriler.ayracli ? 0 : 12
                    color: oneri.secili ? Tema.boya : Tema.murekkep
                    opacity: oneri.secili ? 1 : oneri.down ? 0.08 : oneri.hovered ? 0.04 : 0
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    visible: oneriler.ayracli
                    height: Tema.kalin
                    color: Tema.cizgi
                }
                Rectangle {   // klavye odağı
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: oneriler.ayracli ? 4 : 10
                    color: "transparent"
                    border.width: 2
                    border.color: Tema.vurgu
                    visible: oneri.visualFocus
                }
            }
            contentItem: Item {
                Yazi {
                    id: kaynak
                    objectName: "oneriKaynagi"
                    x: oneriler.yan
                    anchors.verticalCenter: parent.verticalCenter
                    width: 92
                    text: oneri.modelData.site === "tdv" ? "TDV" : "KUBBEALTI"
                    punto: 11
                    agirlik: 700
                    harfAraligi: 0.05
                    color: oneri.secili ? Tema.murekkep : Tema.soluk
                }
                Yazi {
                    objectName: "oneriBasligi"
                    x: kaynak.x + kaynak.width + 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - oneriler.yan
                    text: oneri.modelData.baslik
                    punto: 16
                    agirlik: 500
                    elide: Text.ElideRight
                }
            }
        }
    }

    Item {
        width: parent.width
        visible: oneriler.arama.ileti.length > 0 && oneriler.sayi === 0 && (!oneriler.sessiz || oneriler.arama.durum === "hata")
        height: visible ? iletiSutunu.height + 28 : 0
        Column {
            id: iletiSutunu
            x: oneriler.yan
            y: 14
            width: parent.width - 2 * oneriler.yan
            spacing: 12
            Yazi {
                objectName: "sozlukAramaIletisi"
                width: parent.width
                text: oneriler.arama.ileti
                wrapMode: Text.Wrap
                punto: 15
                satirAraligi: 1.4
                color: oneriler.arama.durum === "hata" ? Tema.murekkep : Tema.soluk
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            IkinciDugme {
                objectName: "sozlukAramaYenidenDene"
                visible: oneriler.arama.durum === "hata" && (oneriler.arama.kapali || !SozlukVekili.onayBekliyor)
                focusPolicy: Qt.TabFocus
                text: oneriler.arama.kapali ? "Sözlüğü aç" : "Yeniden dene"
                onClicked: oneriler.arama.kapali ? SozlukVekili.sozluguAc() : oneriler.arama.yenidenDene()
            }
        }
    }
}
