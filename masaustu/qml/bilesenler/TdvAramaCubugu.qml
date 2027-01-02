import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// TDV maddesinin kutusu (BuyukPencere, başlığın altında; tasarım 2027-01-01 §3.1–3.2): yazdıkça maddede bulur, "Sor" sunucuya sorar.
// Altında "3 / 12  ‹ ›" ya da sorunun durumu: aranıyor, cevabın yerleri, başka maddeler, sözcüğe göre yakın yerler. Enter ne yapacağını
// düğme gösterir: "Sor" dolguluysa sorar, değilse sonraki yere gider; Shift+Enter önceki. Renkler kâğıdın (kagitYazi/kagitSoluk) renkleridir.
Column {
    id: cubuk

    required property SoruDenetleyici soru
    readonly property alias alan: girdi
    readonly property string durum: soru.soruDurumu
    readonly property bool iletili: durum !== "bos"
    // Sonuç ekran okuyucuya kendiliğinden okunur.
    onDurumChanged: if (iletili && visible) cubuk.Accessible.announce(soru.ileti)
    Accessible.role: Accessible.Grouping
    spacing: 8

    function odaklan() {
        girdi.forceActiveFocus(Qt.ShortcutFocusReason)
        girdi.selectAll()
    }

    Item {
        width: parent.width
        height: 42

        Item {
            id: kutu
            width: parent.width - (sorDugmesi.visible ? sorDugmesi.width + 8 : 0)
            height: parent.height

            Rectangle {
                anchors.fill: parent
                radius: Tema.yaricap
                color: Qt.rgba(Tema.kagitYazi.r, Tema.kagitYazi.g, Tema.kagitYazi.b, 0.05)
                border.width: girdi.activeFocus ? 2 : Tema.kalin
                border.color: girdi.activeFocus ? Tema.vurgu : Qt.rgba(Tema.kagitSoluk.r, Tema.kagitSoluk.g, Tema.kagitSoluk.b, 0.45)
                antialiasing: true
            }
            Simge {
                id: buyutec
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                ad: "ara"
                boyut: 18
                renk: Tema.kagitSoluk
            }
            TextInput {
                id: girdi
                objectName: "tdvAramaAlani"
                anchors.verticalCenter: parent.verticalCenter
                x: buyutec.x + buyutec.width + 10
                width: sil.x - x - 8
                clip: true
                topPadding: 4      // kırpma harflerin kuyruğunu (ğ, y, ç) kesmesin
                bottomPadding: 4
                maximumLength: 300   // sunucunun soru sınırı
                activeFocusOnTab: true
                selectByMouse: true
                color: Tema.kagitYazi
                selectionColor: Tema.boya
                selectedTextColor: Tema.kagitYazi
                font.family: Tema.arayuzAilesi
                font.pixelSize: 15
                font.variableAxes: { "wght": 400 }
                text: cubuk.soru.metin
                onTextEdited: cubuk.soru.metin = text
                Accessible.role: Accessible.EditableText
                Accessible.name: yerTutucu.text
                Keys.onPressed: (olay) => {
                    if (olay.key === Qt.Key_Return || olay.key === Qt.Key_Enter) {
                        olay.modifiers & Qt.ShiftModifier ? cubuk.soru.onceki() : cubuk.soru.gir()
                        olay.accepted = true
                    }
                }
                Yazi {
                    id: yerTutucu
                    objectName: "tdvAramaYerTutucu"
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    visible: girdi.text.length === 0 && girdi.preeditText.length === 0
                    text: cubuk.soru.sorVar ? "Maddede ara ya da soru sor" : "Maddede ara"
                    punto: 15
                    color: Tema.kagitSoluk
                    elide: Text.ElideRight
                }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                acceptedButtons: Qt.LeftButton
                z: -1
                onClicked: girdi.forceActiveFocus(Qt.MouseFocusReason)
            }
            KagitDugmesi {
                id: sil
                objectName: "tdvAramaSil"
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                visible: girdi.text.length > 0
                simge: "kapat"
                ad: "Kutuyu temizle"
                onClicked: {
                    cubuk.soru.temizle()
                    girdi.forceActiveFocus()
                }
            }
        }
        AbstractButton {
            id: sorDugmesi
            objectName: "sorDugmesi"
            readonly property bool dolgulu: cubuk.soru.enterSorar
            anchors.right: parent.right
            visible: cubuk.soru.sorVar
            enabled: cubuk.soru.araniyor && cubuk.durum !== "soruluyor"
            width: sorYazisi.implicitWidth + 40
            height: parent.height
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.name: "Sor"
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            onClicked: cubuk.soru.sor()
            background: Rectangle {
                radius: Tema.yaricap
                color: sorDugmesi.dolgulu ? (sorDugmesi.hovered ? Qt.darker(Tema.vurgu, 1.08) : Tema.vurgu)
                                          : Qt.rgba(Tema.kagitYazi.r, Tema.kagitYazi.g, Tema.kagitYazi.b, sorDugmesi.down ? 0.12 : sorDugmesi.hovered ? 0.06 : 0)
                border.width: sorDugmesi.visualFocus ? 2 : sorDugmesi.dolgulu ? 0 : Tema.kalin
                border.color: sorDugmesi.visualFocus ? Tema.kagitYazi : Qt.rgba(Tema.kagitSoluk.r, Tema.kagitSoluk.g, Tema.kagitSoluk.b, 0.45)
                antialiasing: true
            }
            contentItem: Item {
                Yazi {
                    id: sorYazisi
                    anchors.centerIn: parent
                    text: "Sor"
                    punto: 15
                    agirlik: 600
                    color: sorDugmesi.dolgulu ? Tema.vurguYazi : Tema.kagitYazi
                    opacity: sorDugmesi.enabled || cubuk.durum === "soruluyor" ? 1 : 0.45
                }
            }
        }
    }

    Row {
        id: sayac
        objectName: "tdvSayaci"
        visible: cubuk.soru.araniyor && !cubuk.iletili
        height: 32
        spacing: 4
        Yazi {
            id: sayacYazisi
            objectName: "tdvSayacYazisi"
            anchors.verticalCenter: parent.verticalCenter
            rightPadding: 8
            text: cubuk.soru.eslesmeSayisi === 0 ? "Maddede geçmiyor" : cubuk.soru.eslesmeSirasi + " / " + cubuk.soru.eslesmeSayisi
            punto: 13
            color: Tema.kagitSoluk
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        KagitDugmesi {
            objectName: "tdvOnceki"
            visible: cubuk.soru.eslesmeSayisi > 1
            simge: "geri"
            ad: "Önceki eşleşme"
            onClicked: cubuk.soru.onceki()
        }
        KagitDugmesi {
            objectName: "tdvSonraki"
            visible: cubuk.soru.eslesmeSayisi > 1
            simge: "ileri"
            ad: "Sonraki eşleşme"
            onClicked: cubuk.soru.sonraki()
        }
    }

    // ---- Soru ----
    // Sürerken: ince ilerleme çizgisi; madde okunmaya devam eder.
    IlerlemeCizgisi {
        objectName: "soruIlerlemesi"
        visible: cubuk.durum === "soruluyor"
        width: parent.width
        zemin: Tema.kagitSoluk
    }
    Flow {
        objectName: "soruSeridi"
        visible: cubuk.iletili
        width: parent.width
        spacing: 4
        // Başka maddedeyse iletinin kendisi o maddeyi (yeniden) açar.
        YaziDugmesi {
            objectName: "gosterilenMadde"
            visible: cubuk.durum === "baska"
            text: cubuk.soru.ileti
            kalin: true
            onClicked: cubuk.soru.yerSec(cubuk.soru.yerSirasi)
        }
        Yazi {
            objectName: "soruIletisi"
            visible: cubuk.durum !== "baska"
            width: Math.min(implicitWidth, parent.width)
            height: Math.max(32, implicitHeight)
            verticalAlignment: Text.AlignVCenter
            rightPadding: 8
            text: cubuk.soru.ileti
            wrapMode: Text.Wrap
            punto: 14
            agirlik: cubuk.durum === "madde" ? 600 : 400
            color: cubuk.durum === "madde" ? Tema.vurgu : cubuk.durum === "hata" ? Tema.kagitYazi : Tema.kagitSoluk
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        YaziDugmesi {
            objectName: "soruVazgec"
            visible: cubuk.durum === "soruluyor"
            text: "Vazgeç"
            onClicked: {
                cubuk.soru.vazgec()
                girdi.forceActiveFocus()
            }
        }
        YaziDugmesi {
            objectName: "soruYenidenDene"
            visible: cubuk.durum === "hata"
            text: "Yeniden dene"
            onClicked: cubuk.soru.sor()
        }
        Row {
            visible: cubuk.soru.yerSayaci.length > 0
            height: 32
            spacing: 4
            Yazi {
                objectName: "yerSayaci"
                anchors.verticalCenter: parent.verticalCenter
                rightPadding: 4
                text: cubuk.soru.yerSayaci
                punto: 14
                color: Tema.kagitSoluk
            }
            KagitDugmesi {
                objectName: "oncekiYer"
                simge: "geri"
                ad: "Önceki yer"
                onClicked: cubuk.soru.onceki()
            }
            KagitDugmesi {
                objectName: "sonrakiYer"
                simge: "ileri"
                ad: "Sonraki yer"
                onClicked: cubuk.soru.sonraki()
            }
        }
        Row {
            visible: ayricalar.count > 0
            height: 32
            Yazi {
                objectName: "ayricaYazisi"
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: 6
                text: "Ayrıca:"
                punto: 14
                color: Tema.kagitSoluk
            }
            Repeater {
                id: ayricalar
                model: cubuk.soru.ayrica
                YaziDugmesi {
                    required property var modelData
                    required property int index
                    objectName: "ayricaMadde" + index
                    text: modelData.baslik
                    onClicked: cubuk.soru.yerSec(modelData.yer)
                }
            }
        }
    }
    // Sözcüğe göre yakın yerler: basılınca gidilir.
    Column {
        id: yakinSutun
        visible: cubuk.durum === "kelime" && yakinlar.count > 0
        x: -10   // satırların yazısı iletiyle hizalı
        width: parent.width + 10
        Repeater {
            id: yakinlar
            model: cubuk.durum === "kelime" ? cubuk.soru.yerler : []
            YaziDugmesi {
                required property var modelData
                required property int index
                objectName: "yakinYer" + index
                width: Math.min(implicitWidth, yakinSutun.width)   // silinirken parent boştur
                text: modelData.yazi
                secili: cubuk.soru.yerSirasi === index
                onClicked: cubuk.soru.yerSec(index)
            }
        }
    }

    component YaziDugmesi: AbstractButton {
        id: yd
        property bool kalin: false
        property bool secili: false
        implicitWidth: ydYazi.implicitWidth + 20
        implicitHeight: 32
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.name: text
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
        background: Rectangle {
            radius: 10
            color: Qt.rgba(Tema.kagitYazi.r, Tema.kagitYazi.g, Tema.kagitYazi.b, yd.down ? 0.12 : yd.hovered || yd.secili ? 0.06 : 0)
            border.width: yd.visualFocus ? 2 : 0
            border.color: Tema.vurgu
        }
        contentItem: Item {
            Yazi {
                id: ydYazi
                anchors.verticalCenter: parent.verticalCenter
                x: 10
                width: Math.min(implicitWidth, parent.width - 20)
                elide: Text.ElideRight
                text: yd.text
                punto: 14
                agirlik: yd.kalin ? 600 : 500
                color: yd.down || yd.hovered || yd.secili ? Tema.gucluVurgu : Tema.vurgu   // koyulaşan zeminde de okunur
            }
        }
    }

    // Kâğıt üstünde yuvarlak, zeminsiz düğme (büyük pencerenin kapatma düğmesi gibi).
    component KagitDugmesi: AbstractButton {
        id: kd
        property string simge: ""
        property string ad: ""
        width: 32
        height: 32
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.name: ad
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
        background: Rectangle {
            radius: width / 2
            color: Qt.rgba(Tema.kagitYazi.r, Tema.kagitYazi.g, Tema.kagitYazi.b, kd.down ? 0.12 : kd.hovered ? 0.06 : 0)
            border.width: kd.visualFocus ? 2 : 0
            border.color: Tema.vurgu
        }
        contentItem: Item {
            Simge {
                anchors.centerIn: parent
                ad: kd.simge
                boyut: 16
                renk: kd.hovered ? Tema.kagitYazi : Tema.kagitSoluk
            }
        }
    }
}
