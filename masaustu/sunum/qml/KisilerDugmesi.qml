import QtQuick
import QtQuick.Controls.Basic
import KelamOkur
import OkurSunum

// Sağ üstteki "Kişiler" düğmesi ve menüsü: sunumda görünmeye izin verenler, renkleri ve adlarıyla; basınca izleri kâğıda
// gelir ya da gider. Satırın sağındaki ok kişinin sayfasını açar (`kisiAc`). Düğmede seçili kişi sayısı durur.
// Klavye: ↑ ↓ gezer, Boşluk ya da Enter seçer, → sayfasını açar, Esc kapatır.
IkinciDugme {
    id: dugme
    objectName: "kisilerDugmesi"

    property real panelBoslugu: 16   // düğme ile panel arası (üst çubuğun altına insin)
    property string kitap            // okunan kitap: satırlarda oradaki not ve kelime sayısı; boşsa bütün kitaplardaki
    signal kapandi()                 // panel kapandı: ekran odağını geri alır
    signal kisiAc(string kimlik)

    readonly property var kisiler: SunumVerisi.kisiler
    readonly property int durum: SunumVerisi.durum
    readonly property bool sorunlu: durum === SunumVerisi.AnahtarGecersiz || durum === SunumVerisi.SunucuEski
                                    || durum === SunumVerisi.Ulasilamiyor || durum === SunumVerisi.CokIstek

    text: kisiler.seciliSayisi > 0 ? "Kişiler · " + kisiler.seciliSayisi : "Kişiler"
    simge: sorunlu ? "durumUnlem" : "kisiler"
    simgeRengi: sorunlu ? Tema.hata : yaziRengi
    simgeBoyu: 17
    focusPolicy: Qt.TabFocus
    down: pressed || panel.visible
    Accessible.name: "Kişiler" + (kisiler.seciliSayisi > 0 ? ", " + kisiler.seciliSayisi + " kişi seçili" : "")
                     + (sorunlu ? ". " + SunumVerisi.durumMetni : "")
    // Basış açık paneli zaten kapatır (CloseOnPressOutside): aynı tıklama yeniden açmasın.
    property bool basisKapatti: false
    onPressed: basisKapatti = panel.visible
    onClicked: {
        if (!basisKapatti)
            panel.open()
        basisKapatti = false
    }

    Popup {
        id: panel
        objectName: "kisilerPaneli"
        x: dugme.width - width
        y: dugme.height + dugme.panelBoslugu
        width: 400
        padding: 12
        topPadding: 18
        margins: 12
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
        property string acilacak
        function kisininSayfasi(kimlik) {
            acilacak = kimlik
            close()
        }
        onAboutToShow: {
            liste.currentIndex = liste.count > 0 ? 0 : -1
            liste.forceActiveFocus()
        }
        onClosed: {
            dugme.kapandi()
            if (acilacak.length > 0)
                dugme.kisiAc(acilacak)
            acilacak = ""
        }
        background: CamPanel {}
        contentItem: Column {
            spacing: 10
            Accessible.role: Accessible.Pane
            Accessible.name: "Kişiler"

            Item {
                width: parent.width
                height: Math.max(baslik.height, hepsi.height)
                Yazi {
                    id: baslik
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: "KİŞİLER"
                    punto: 12
                    agirlik: 700
                    harfAraligi: 0.14
                    color: Tema.soluk
                    Accessible.role: Accessible.Heading
                }
                IkinciDugme {
                    id: hepsi
                    objectName: "hepsiniSecDugmesi"
                    readonly property bool hepsiSecili: dugme.kisiler.seciliSayisi === dugme.kisiler.sayi
                    anchors.right: parent.right
                    visible: liste.count > 1
                    yukseklik: 32
                    punto: 13
                    focusPolicy: Qt.TabFocus
                    text: hepsiSecili ? "Hepsini bırak" : "Hepsini seç"
                    onClicked: SunumVerisi.hepsiniSec(!hepsiSecili)
                }
            }

            // Liste varken kısa uyarı: son bilinen kişiler duruyor, yenisi gelmiyor.
            Row {
                visible: dugme.sorunlu && liste.count > 0
                x: 12
                width: parent.width - 24
                spacing: 8
                Simge {
                    y: 2
                    ad: "durumUnlem"
                    boyut: 16
                    renk: Tema.hata
                }
                Yazi {
                    objectName: "kisilerUyarisi"
                    width: parent.width - 24
                    text: SunumVerisi.durumMetni
                    wrapMode: Text.Wrap
                    punto: 13
                    satirAraligi: 1.4
                    color: Tema.soluk
                }
            }

            ListView {
                id: liste
                objectName: "kisiListesi"
                width: parent.width
                height: Math.min(contentHeight, Math.max(160, dugme.Window.height - 240))
                visible: count > 0
                clip: true
                focus: true
                model: SunumVerisi.gizli ? null : dugme.kisiler   // ulaşılamıyorken adlar da görünmez
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: true
                highlightMoveDuration: 0
                Keys.onSpacePressed: if (currentItem) currentItem.clicked()
                Keys.onReturnPressed: if (currentItem) currentItem.clicked()
                Keys.onEnterPressed: if (currentItem) currentItem.clicked()
                Keys.onRightPressed: if (currentItem && currentItem.secili) panel.kisininSayfasi(currentItem.kimlik)
                delegate: AbstractButton {
                    id: satir
                    required property string kimlik
                    required property string etiket
                    required property int yuva
                    required property bool secili
                    required property bool hazir
                    required property int index
                    property var sayi: ({ not: 0, kelime: 0 })
                    function say() { sayi = SunumVerisi.izSayisi(kimlik, dugme.kitap) }
                    onHazirChanged: say()
                    onSeciliChanged: say()
                    Component.onCompleted: say()
                    Connections {
                        target: SunumVerisi
                        function onGorunenlerDegisti() { satir.say() }
                    }
                    readonly property string altYazi: {
                        if (!secili)
                            return ""
                        if (!hazir)
                            return "Geliyor…"
                        const l = []
                        if (sayi.not > 0)
                            l.push(sayi.not + " not")
                        if (sayi.kelime > 0)
                            l.push(sayi.kelime + " kelime")
                        return l.length > 0 ? l.join(", ") : dugme.kitap.length > 0 ? "Bu kitapta izi yok" : "Henüz izi yok"
                    }

                    objectName: "kisi_" + kimlik
                    width: liste.width
                    height: Math.max(60, yazilar.height + 18)
                    hoverEnabled: true
                    focusPolicy: Qt.NoFocus
                    checkable: false
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: etiket
                    Accessible.checkable: true
                    Accessible.checked: secili
                    Accessible.description: altYazi
                    onHoveredChanged: if (hovered) liste.currentIndex = index
                    onClicked: SunumVerisi.sec(kimlik, !secili)
                    background: Rectangle {
                        radius: Math.min(Tema.yaricap, 10)
                        color: Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b,
                                       satir.down ? 0.12 : satir.ListView.isCurrentItem && (liste.activeFocus || satir.hovered) ? 0.06 : 0)
                        Behavior on color { ColorAnimation { duration: 100 } }
                    }
                    contentItem: Item {
                        // Seçim dairesi kişinin renginde: seçiliyken dolu ve onaylı, değilken yalnız çemberi.
                        Rectangle {
                            id: daire
                            objectName: "kisiDairesi"
                            readonly property color renk: KisiRengi.al(satir.yuva)
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            width: 26
                            height: 26
                            radius: 13
                            color: satir.secili ? renk : "transparent"
                            border.width: 2
                            border.color: renk
                            antialiasing: true
                            Behavior on color { ColorAnimation { duration: 140 } }
                            Simge {
                                anchors.centerIn: parent
                                ad: "tamam"
                                boyut: 14
                                kalinlik: 3
                                renk: Tema.koyu ? "#14161c" : "white"
                                opacity: satir.secili ? 1 : 0
                                Behavior on opacity { NumberAnimation { duration: 140 } }
                            }
                        }
                        Column {
                            id: yazilar
                            anchors.verticalCenter: parent.verticalCenter
                            x: 52
                            width: parent.width - x - (sayfa.visible ? sayfa.width + 12 : 12)
                            spacing: 2
                            Yazi {
                                width: parent.width
                                text: satir.etiket
                                punto: 18
                                agirlik: 600
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }
                            Yazi {
                                objectName: "kisiAltYazisi"
                                visible: text.length > 0
                                width: parent.width
                                text: satir.altYazi
                                punto: 13
                                color: Tema.soluk
                                elide: Text.ElideRight
                            }
                        }
                        AbstractButton {
                            id: sayfa
                            objectName: "kisiSayfasi_" + satir.kimlik
                            visible: satir.secili
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            width: 40
                            height: 40
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            Accessible.name: satir.etiket + " sayfası"
                            onClicked: panel.kisininSayfasi(satir.kimlik)
                            background: Rectangle {
                                radius: 20
                                color: Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b,
                                               sayfa.down ? 0.14 : sayfa.hovered ? 0.08 : 0)
                            }
                            contentItem: Item {
                                Simge {
                                    anchors.centerIn: parent
                                    ad: "ileri"
                                    boyut: 18
                                    renk: Tema.soluk
                                }
                            }
                        }
                    }
                }
            }

            // Liste boş: kimse yok, liste alınamadı ya da kişiler gizlendi.
            BosHal {
                readonly property bool bekliyor: dugme.durum === SunumVerisi.Baglaniyor || dugme.durum === SunumVerisi.Kapali
                objectName: "kisilerBosAlani"
                visible: liste.count === 0
                width: parent.width
                topPadding: 8
                bottomPadding: 14
                baslikAdi: "kisilerBos"
                hatali: dugme.sorunlu
                simge: dugme.durum === SunumVerisi.AnahtarGecersiz ? "anahtar"
                       : dugme.durum === SunumVerisi.Ulasilamiyor ? "durumBulutYok"
                       : dugme.sorunlu ? "durumUnlem" : "kisiler"
                baslik: dugme.durum === SunumVerisi.AnahtarGecersiz ? "Anahtar geçerli değil"
                        : dugme.durum === SunumVerisi.Ulasilamiyor ? "Bağlantı yok"
                        : dugme.durum === SunumVerisi.CokIstek ? "Biraz bekleniyor"
                        : dugme.durum === SunumVerisi.SunucuEski ? "Sunucu güncel değil"
                        : bekliyor ? "Bağlanıyor…" : "Henüz kimse izin vermedi"
                aciklama: bekliyor ? "" : dugme.sorunlu ? SunumVerisi.durumMetni
                                                        : "Okur’da “Sunumda görünsün” iznini açanlar burada görünür."
                IkinciDugme {
                    objectName: dugme.durum === SunumVerisi.AnahtarGecersiz ? "anahtarDegistirDugmesi" : "yenidenDeneDugmesi"
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: dugme.sorunlu && dugme.durum !== SunumVerisi.CokIstek
                    focusPolicy: Qt.TabFocus
                    punto: 14
                    text: dugme.durum === SunumVerisi.AnahtarGecersiz ? "Anahtarı değiştir" : "Yeniden dene"
                    onClicked: {
                        if (dugme.durum === SunumVerisi.AnahtarGecersiz) {
                            panel.close()
                            Gezgin.ac(Qt.resolvedUrl("SunumKurulum.qml"), { duzenleme: true })
                        } else {
                            SunumVerisi.yenidenDene()
                        }
                    }
                }
            }
            SekmeCiti { pencere: panel }
        }
    }
}
