import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur

// İçindekiler (Okur'un İçindekiler ekranının yerleşimi ve ölçüleri): solda bölüm listesi ve süzgeci, sağda bulunulan yer
// ile kitaptaki ilerleme. Yer imleri yok. Okuyucunun denetleyicisiyle çalışır; satıra basınca okumaya dönülür.
FocusScope {
    id: ekran
    objectName: "sunumIcindekiler"

    readonly property bool okumaCercevesi: true   // yalnız okumadan açılır: onun çerçevesinde (Gezgin)
    property SunumOkuyucusu denetleyici
    property Item okuyucuEkrani
    readonly property var satirlar: {
        const t = denetleyici ? denetleyici.icindekiler : []
        const s = denetleyici ? denetleyici.katliAnahtar(arama.metin) : ""
        const l = []
        for (let i = 0; i < t.length; ++i)
            if (s.length === 0 || t[i].katli.indexOf(s) >= 0)
                l.push(Object.assign({ satir: i }, t[i]))
        return l
    }

    focus: true
    function geri() { Gezgin.geri() }
    function git(satir) {
        denetleyici.icindekilerdenGit(satir)
        geri()
    }
    Keys.onEscapePressed: geri()
    StackView.onActivated: arama.forceActiveFocus()

    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 10
        yanBosluk: 28
        RowLayout {
            width: parent.width
            spacing: 12
            IkinciDugme {
                objectName: "icindekilerGeri"
                focusPolicy: Qt.TabFocus
                simge: "geri"
                Accessible.name: "Okumaya dön"
                onClicked: ekran.geri()
            }
            Yazi {
                Layout.maximumWidth: ekran.width * 0.6
                text: ekran.denetleyici ? ekran.denetleyici.kitapBasligi : ""
                punto: 14
                agirlik: 700
                color: Tema.ustYazi
                elide: Text.ElideRight
            }
            Yazi { text: "İçindekiler"; punto: 13; color: Tema.soluk }
            Item { Layout.fillWidth: true }
            KisilerDugmesi {
                kitap: ekran.denetleyici ? ekran.denetleyici.kitap : ""
                onKapandi: ekran.forceActiveFocus()
                onKisiAc: (kimlik) => {
                    const okuma = ekran.okuyucuEkrani
                    ekran.geri()
                    okuma.kisiAc(kimlik)
                }
            }
        }
    }

    CamPanel {
        id: panel
        objectName: "icindekilerPaneli"
        x: 28
        y: ust.height + 28
        width: Math.min(420, ekran.width / 2 - 42)
        height: ekran.height - y - 28
        Accessible.role: Accessible.Grouping
        Accessible.name: "İçindekiler"

        ColumnLayout {
            x: Tema.kalin + 24
            y: Tema.kalin + 24
            width: parent.width - 2 * x
            height: parent.height - 2 * y
            spacing: 16
            Column {
                Layout.fillWidth: true
                spacing: 4
                Yazi { text: "KİTAP"; punto: 12; harfAraligi: 0.08; color: Tema.soluk }
                Yazi {
                    width: parent.width
                    text: ekran.denetleyici ? ekran.denetleyici.kitapBasligi : ""
                    baslik: true
                    punto: 36
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
            }
            AramaAlani {
                id: arama
                objectName: "bolumArama"
                Layout.fillWidth: true
                yerTutucu: "Bölüm ara"
                yatayBosluk: 12
                focus: true
                onKabul: if (ekran.satirlar.length > 0) ekran.git(ekran.satirlar[0].satir)
            }
            ListView {
                id: liste
                objectName: "icindekilerListesi"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: ekran.satirlar
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1
                property bool konumlandi: false
                onHeightChanged: if (!konumlandi && height > 0) Qt.callLater(konumla)
                function konumla() {
                    konumlandi = true
                    const i = ekran.satirlar.findIndex((s) => s.durum === "okunuyor")
                    if (i >= 0)
                        positionViewAtIndex(Math.max(0, i - 2), ListView.Beginning)
                }
                ScrollBar.vertical: ScrollBar {
                    id: kaydirma
                    policy: ScrollBar.AsNeeded
                    contentItem: Rectangle {
                        implicitWidth: 6
                        radius: 3
                        color: Tema.soluk
                        opacity: kaydirma.pressed ? 0.6 : kaydirma.active ? 0.4 : 0
                        Behavior on opacity { NumberAnimation { duration: 200 } }
                    }
                }
                delegate: Item {
                    id: satir
                    required property var modelData
                    required property int index
                    readonly property bool secili: modelData.durum === "okunuyor"
                    readonly property bool gidilir: modelData.bolum >= 0
                    objectName: "icindekilerSatiri" + index
                    width: liste.width
                    height: 10 + ad.height + 10
                    activeFocusOnTab: gidilir
                    Accessible.role: Accessible.Link
                    Accessible.name: ad.text + (modelData.sayfa ? ", sayfa " + modelData.sayfa : "")
                    Accessible.onPressAction: if (gidilir) ekran.git(modelData.satir)
                    Keys.onReturnPressed: if (gidilir) ekran.git(modelData.satir)
                    Keys.onEnterPressed: if (gidilir) ekran.git(modelData.satir)
                    Rectangle {
                        anchors.fill: parent
                        radius: Tema.yaricap
                        antialiasing: true
                        color: satir.secili ? Tema.vurgu : Tema.murekkep
                        opacity: satir.secili ? 1 : fare.containsMouse && satir.gidilir ? 0.06 : 0
                    }
                    Yazi {
                        id: ad
                        x: 12 + Math.max(0, satir.modelData.derinlik - 1) * 14
                        y: 10
                        width: sayfaNo.x - 12 - x
                        text: (satir.modelData.derinlik > 0 ? "— " : "") + satir.modelData.baslik
                        punto: 15
                        agirlik: satir.secili ? 700 : 400
                        elide: Text.ElideRight
                        color: satir.secili ? Tema.vurguYazi : Tema.murekkep
                    }
                    Yazi {
                        id: sayfaNo
                        x: parent.width - 12 - width
                        anchors.verticalCenter: parent.verticalCenter
                        text: satir.modelData.sayfa
                        punto: 15
                        agirlik: satir.secili ? 700 : 400
                        color: satir.secili ? Tema.vurguYazi : Tema.murekkep
                    }
                    MouseArea {
                        id: fare
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: satir.gidilir
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.git(satir.modelData.satir)
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -2
                        radius: Tema.yaricap + 2
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: satir.activeFocus
                    }
                }
            }
        }
    }

    Column {
        x: panel.x + panel.width + 28
        y: panel.y
        width: ekran.width - x - 28
        spacing: 20
        KagitPanel {
            width: parent.width
            height: kartIcerik.height + 80 + 2 * Tema.kalin
            ColumnLayout {
                id: kartIcerik
                x: 48 + Tema.kalin
                y: 40 + Tema.kalin
                width: parent.width - 2 * x
                spacing: 0
                Yazi { text: "ŞU AN BURADASIN"; punto: 12; harfAraligi: 0.1; color: Tema.kagitSoluk }
                Yazi {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    text: ekran.denetleyici ? ekran.denetleyici.ustBaslik : ""
                    baslik: true
                    punto: 32
                    color: Tema.kagitYazi
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                Yazi {
                    Layout.fillWidth: true
                    Layout.topMargin: 18
                    text: ekran.denetleyici ? ekran.denetleyici.alinti : ""
                    govde: true
                    punto: Tema.metin
                    satirAraligi: Tema.satir
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    color: Tema.kagitYazi
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.topMargin: 24
                    spacing: 10
                    Dugme {
                        objectName: "okumayaDonDugmesi"
                        text: "Okumaya dön"
                        yukseklik: 44
                        yatayBosluk: 20
                        punto: 14
                        agirlik: 700
                        onClicked: ekran.geri()
                    }
                    IkinciDugme {
                        text: "Bölümün başına git"
                        yukseklik: 44
                        yatayBosluk: 20
                        punto: 14
                        onClicked: {
                            ekran.denetleyici.bolumBasinaGit()
                            ekran.geri()
                        }
                    }
                }
            }
        }
        CamPanel {
            width: parent.width
            height: 20 + ilerlemeIcerik.height + 20 + 2 * Tema.kalin
            Column {
                id: ilerlemeIcerik
                x: 24 + Tema.kalin
                y: 20 + Tema.kalin
                width: parent.width - 2 * x
                spacing: 10
                Item {
                    width: parent.width
                    height: yerAdi.height
                    Yazi { id: yerAdi; text: "Kitaptaki yer"; punto: 14 }
                    Yazi {
                        anchors.right: parent.right
                        text: ekran.denetleyici ? ekran.denetleyici.sayfaEtiketi : ""
                        punto: 14
                        color: Tema.soluk
                    }
                }
                IlerlemeCubugu {
                    width: parent.width
                    kalinlik: 8
                    deger: ekran.denetleyici ? ekran.denetleyici.ilerleme : 0
                    ad: "Kitaptaki yer"
                }
            }
        }
    }
}
