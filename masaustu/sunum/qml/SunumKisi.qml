import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur
import OkurSunum

// Kişinin sayfası: solda okuması (bu kitapta süre, gün, kaldığı yer, okunan oran, son 30 gün; altında genel toplam), sağda
// Notlar ve Kelimeler. Okumadan açılınca okunan kitabın, kitaplıktan açılınca bütün kitapların izleri. Satıra basınca
// kitapta o yere gidilir ve iz açılır; yeri bulunamayan alıntısıyla durur.
// Kişi görünmez olunca (izin kalktı, seçim bırakıldı) sayfa kapanır; başka ekranın altındaysa üste çıkınca. Sunucuya
// ulaşılamıyorsa sayfa durur ama kişinin adı da verisi de görünmez (SunumVerisi.gizli); bağlantı dönünce geri gelir.
// Klavye: ← → sekme, ↑ ↓ satır, Enter gider, Esc geri.
FocusScope {
    id: ekran
    objectName: "sunumKisi"

    property string kimlik
    property string kitap                  // boş: bütün kitaplar
    property string kitapBasligi
    property Item okuyucuEkrani: null      // buradan açıldıysa yere onda gidilir
    readonly property bool okumaCercevesi: okuyucuEkrani !== null
    property var kisi: SunumVerisi.kisi(kimlik)
    property var sayilar: SunumVerisi.sayilar(kimlik, kitap)
    property var adetler: SunumVerisi.izSayisi(kimlik, kitap)   // sekmelerdeki sayılar
    readonly property bool okumaVar: (sayilar.gunler || []).some(g => g.oran > 0)   // son 30 günde
    readonly property bool bekliyor: kisi.hazir !== true
    readonly property color renk: KisiRengi.al(kisi.yuva)
    readonly property int punto: Math.max(19, Math.round(Ayarlar.punto * 1.05))   // satırlar not panelinin boyunda
    readonly property alias model: liste.model
    property bool kapandi: false

    focus: true
    function geri() { Gezgin.geri() }
    function denetle() {
        kisi = SunumVerisi.kisi(kimlik)
        sayilar = SunumVerisi.sayilar(kimlik, kitap)
        adetler = SunumVerisi.izSayisi(kimlik, kitap)
        if (kisi.secili !== true && !kapandi && StackView.status === StackView.Active) {
            kapandi = true
            Bildirim.goster("Bu kişinin izleri artık görünmüyor")
            geri()
        }
    }
    function git(yer) {
        if (yer.durum !== KisiListeModeli.Bulundu)
            return
        const hedef = { bolum: yer.bolum, ham: yer.bas, uzunluk: Math.max(0, yer.son - yer.bas),
                        iz: { kimlik: kimlik, anahtar: yer.anahtar } }
        if (okuyucuEkrani) {
            okuyucuEkrani.izeGit(yer.kitap, hedef)
            geri()
        } else {
            Gezgin.ac(Qt.resolvedUrl("SunumOkuma.qml"), { kitap: yer.kitap, hedef: hedef })
        }
    }
    function sekme(kelimeler) {
        liste.model.kelimeler = kelimeler
        liste.currentIndex = 0
        liste.positionViewAtBeginning()
    }

    StackView.onActivated: {
        liste.forceActiveFocus()
        denetle()
    }
    Connections {
        target: SunumVerisi
        function onGorunenlerDegisti() { ekran.denetle() }
        function onDurumDegisti() { ekran.denetle() }
        function onIstatistikHazir(kimlik, kitap) {
            if (kimlik === ekran.kimlik && kitap === ekran.kitap)
                ekran.sayilar = SunumVerisi.sayilar(kimlik, kitap)
        }
    }

    // Verisi listeden önce düşen kişi (kayıt ucu izni önce öğrenir) listeden çıkınca görünenler bir daha değişmez.
    Connections {
        target: SunumVerisi.kisiler
        function onSecimDegisti() { ekran.denetle() }
    }

    Keys.onPressed: (olay) => {
        if (olay.key === Qt.Key_Escape) ekran.geri()
        else if (olay.key === Qt.Key_Left) ekran.sekme(false)
        else if (olay.key === Qt.Key_Right) ekran.sekme(true)
        else return
        olay.accepted = true
    }

    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 10
        yanBosluk: 28
        RowLayout {
            width: parent.width
            spacing: 14
            IkinciDugme {
                objectName: "kisiGeri"
                focusPolicy: Qt.TabFocus
                simge: "geri"
                Accessible.name: "Geri"
                onClicked: ekran.geri()
            }
            KisiBenegi {
                Layout.alignment: Qt.AlignVCenter
                visible: ekran.kisi.etiket !== undefined
                boyut: 18
                yuva: ekran.kisi.yuva || 0
            }
            Yazi {
                objectName: "kisiAdi"
                Layout.fillWidth: true
                text: ekran.kisi.etiket || ""
                baslik: true
                punto: 26
                color: Tema.ustYazi
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
            }
            KisilerDugmesi {
                kitap: ekran.kitap
                onKapandi: liste.forceActiveFocus()
                onKisiAc: (kimlik) => {
                    ekran.kimlik = kimlik
                    ekran.denetle()
                    liste.currentIndex = 0
                }
            }
        }
    }

    // ---- Okuması ----
    component Sayi: Column {
        id: sayi
        property string ad
        property string deger
        property string ek
        width: parent.width
        spacing: 4
        Yazi {
            text: sayi.ad
            punto: 14
            color: Tema.soluk
        }
        Yazi {
            width: parent.width
            text: sayi.deger
            punto: 24
            agirlik: 700
            wrapMode: Text.Wrap
        }
        Yazi {
            visible: text.length > 0
            width: parent.width
            text: sayi.ek
            punto: 14
            color: Tema.soluk
            elide: Text.ElideRight
        }
    }
    component Baslikcik: Yazi {
        punto: 12
        agirlik: 700
        harfAraligi: 0.08
        color: Tema.soluk
        Accessible.role: Accessible.Heading
    }

    CamPanel {
        id: kart
        objectName: "okumaKarti"
        x: 28
        y: ust.height + 28
        width: Math.round(Math.max(300, Math.min(400, ekran.width * 0.28)))
        height: Math.min(icerik.height + 48, ekran.height - y - 28)
        KenarSolmasi { hedef: kartKaydirma }
        Flickable {
            id: kartKaydirma
            anchors.fill: parent
            anchors.margins: 24
            contentWidth: width
            contentHeight: icerik.height
            clip: contentHeight > height
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: icerik
                width: kartKaydirma.width
                spacing: ekran.height < 700 ? 13 : 18   // en küçük pencerede de bütünü görünsün
                opacity: ekran.bekliyor ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: 180 } }
                Column {
                    width: parent.width
                    spacing: 4
                    Baslikcik { text: ekran.kitap.length > 0 ? "BU KİTAPTA" : "BÜTÜN KİTAPLARDA" }
                    Yazi {
                        visible: ekran.kitap.length > 0
                        width: parent.width
                        text: ekran.kitapBasligi
                        punto: 16
                        agirlik: 600
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }
                Row {
                    width: parent.width
                    Sayi {
                        objectName: "sayiSure"
                        width: Math.round(parent.width * 0.6)
                        ad: "Okuma süresi"
                        deger: ekran.sayilar.sure || ""
                    }
                    Sayi {
                        objectName: "sayiGun"
                        width: parent.width - Math.round(parent.width * 0.6)
                        ad: "Okunan gün"
                        deger: ekran.sayilar.gun === undefined ? "" : ekran.sayilar.gun
                    }
                }
                Sayi {
                    objectName: "sayiYer"
                    visible: ekran.kitap.length > 0
                    ad: "Kaldığı yer"
                    deger: !ekran.sayilar.yerBelli ? "…" : ekran.sayilar.yer || "Açmamış"
                    ek: ekran.sayilar.bolum || ""
                }
                Column {
                    visible: ekran.kitap.length > 0
                    width: parent.width
                    spacing: 8
                    Item {
                        width: parent.width
                        height: oranYazisi.height
                        Yazi {
                            anchors.baseline: oranYazisi.baseline
                            text: "Okuduğu"
                            punto: 14
                            color: Tema.soluk
                        }
                        Yazi {
                            id: oranYazisi
                            objectName: "sayiOran"
                            anchors.right: parent.right
                            text: ekran.sayilar.yerBelli ? "%" + Math.floor(100 * ekran.sayilar.oran) : "…"
                            punto: 18
                            agirlik: 700
                        }
                    }
                    IlerlemeCubugu {
                        width: parent.width
                        kalinlik: 6
                        deger: ekran.sayilar.oran || 0
                        ad: "Kitabın okuduğu kısmı"
                    }
                }

                // Son 30 gün: gün başına bir çubuk; değeri üstüne gelince.
                Column {
                    width: parent.width
                    spacing: 8
                    Baslikcik { text: "SON 30 GÜN" }
                    Item {
                        id: cizim
                        objectName: "gunCubuklari"
                        readonly property var gunler: ekran.sayilar.gunler || []
                        readonly property real adim: width / 30
                        width: parent.width
                        height: 76
                        visible: ekran.okumaVar
                        Accessible.role: Accessible.Chart
                        Accessible.name: "Son 30 günde okuma: "
                                         + (gunler.filter(g => g.oran > 0).map(g => g.gun + " " + g.sure).join(", ") || "yok")
                        Rectangle {   // taban çizgisi
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: Tema.cizgi
                        }
                        Repeater {
                            model: cizim.gunler
                            Item {
                                id: gun
                                required property var modelData
                                required property int index
                                x: index * cizim.adim
                                width: cizim.adim
                                height: cizim.height
                                Item {   // alt köşeler tabanda düz kalsın
                                    visible: gun.modelData.oran > 0
                                    clip: true
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: parent.height - 1 - height
                                    width: Math.max(4, Math.min(12, Math.round(cizim.adim) - 2))
                                    height: Math.max(3, Math.round((parent.height - 6) * gun.modelData.oran))
                                    Rectangle {
                                        width: parent.width
                                        height: parent.height + radius
                                        radius: Math.min(4, parent.width / 2)
                                        color: ekran.renk
                                        opacity: gunFaresi.containsMouse ? 0.75 : 1
                                        antialiasing: true
                                    }
                                }
                                MouseArea {
                                    id: gunFaresi
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.NoButton
                                }
                                SunumIpucu {
                                    objectName: "gunIpucu"
                                    visible: gunFaresi.containsMouse
                                    delay: 150
                                    ustte: true
                                    text: gun.modelData.gun + "\n" + gun.modelData.sure
                                }
                            }
                        }
                    }
                    Yazi {
                        objectName: "gunlerBos"
                        visible: !ekran.okumaVar
                        width: parent.width
                        text: "Son 30 günde okuma yok"
                        punto: 16
                        wrapMode: Text.Wrap
                    }
                    Item {
                        visible: ekran.okumaVar
                        width: parent.width
                        height: ilkGun.height
                        Yazi {
                            id: ilkGun
                            text: cizim.gunler.length > 0 ? cizim.gunler[0].gun.replace(/ \d+$/, "") : ""
                            punto: 12
                            color: Tema.soluk
                        }
                        Yazi {
                            anchors.right: parent.right
                            text: "Bugün"
                            punto: 12
                            color: Tema.soluk
                        }
                    }
                }

                Column {
                    visible: ekran.kitap.length > 0
                    width: parent.width
                    spacing: 6
                    Rectangle {
                        width: parent.width
                        height: 1
                        color: Tema.cizgi
                    }
                    Item { width: 1; height: 4 }
                    Baslikcik { text: "GENEL TOPLAM" }
                    Yazi {
                        objectName: "genelToplam"
                        width: parent.width
                        text: (ekran.sayilar.genelSure || "") + " · " + (ekran.sayilar.genelGun || 0) + " gün"
                        punto: 18
                        agirlik: 600
                    }
                }
            }
        }
    }

    // ---- Notlar ve Kelimeler ----
    component Sekme: AbstractButton {
        id: sekme
        property bool secili: false
        property int adet: 0
        height: 44
        width: yazi.implicitWidth + 36
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.PageTab
        Accessible.name: text
        Accessible.selected: secili
        background: Rectangle {
            radius: height / 2
            color: sekme.secili ? Tema.vurgu
                                : Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b, sekme.down ? 0.12 : sekme.hovered ? 0.06 : 0)
            border.width: sekme.visualFocus ? 2 : 0
            border.color: Tema.murekkep
            antialiasing: true
            Behavior on color { ColorAnimation { duration: 140 } }
        }
        contentItem: Item {
            Yazi {
                id: yazi
                anchors.centerIn: parent
                text: sekme.text + (sekme.adet > 0 ? "  " + sekme.adet : "")
                punto: 17
                agirlik: 700
                color: sekme.secili ? Tema.vurguYazi : Tema.murekkep
            }
        }
    }

    CamPanel {
        id: sagKart
        x: kart.x + kart.width + 24
        y: kart.y
        width: ekran.width - x - 28
        height: ekran.height - y - 28

        Row {
            id: sekmeler
            x: 20
            y: 18
            spacing: 8
            Accessible.role: Accessible.PageTabList
            Sekme {
                objectName: "sekmeNotlar"
                text: "Notlar"
                adet: ekran.adetler.not
                secili: !liste.model.kelimeler
                onClicked: { ekran.sekme(false); liste.forceActiveFocus() }
            }
            Sekme {
                objectName: "sekmeKelimeler"
                text: "Kelimeler"
                adet: ekran.adetler.kelime
                secili: liste.model.kelimeler
                onClicked: { ekran.sekme(true); liste.forceActiveFocus() }
            }
        }

        KenarSolmasi { hedef: liste }

        ListView {
            id: liste
            objectName: "kisiSatirlari"
            x: 12
            y: sekmeler.y + sekmeler.height + 14
            width: parent.width - 24
            height: parent.height - y - 12
            clip: true
            focus: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            highlightMoveDuration: Yardimci.hareketAzalt ? 0 : 160
            highlightResizeDuration: 0
            reuseItems: true
            model: KisiListeModeli {
                kimlik: ekran.kimlik
                kitap: ekran.kitap
            }
            Keys.onReturnPressed: ekran.git(model.yer(currentIndex))
            Keys.onEnterPressed: ekran.git(model.yer(currentIndex))
            Keys.onSpacePressed: ekran.git(model.yer(currentIndex))
            ScrollBar.vertical: ScrollBar {
                id: kaydirmaCubugu
                policy: ScrollBar.AsNeeded
                contentItem: Rectangle {
                    implicitWidth: 6
                    radius: 3
                    color: Tema.soluk
                    opacity: kaydirmaCubugu.pressed ? 0.6 : kaydirmaCubugu.active ? 0.4 : 0
                    Behavior on opacity { NumberAnimation { duration: 200 } }
                }
            }
            delegate: AbstractButton {
                id: satir
                required property int index
                required property string tur
                required property string alinti
                required property string metin
                required property string gorunen
                required property var notlar
                required property string gun
                required property var yer
                required property var yerler
                readonly property bool kelime: tur === "kelime"
                // Kelimenin kitaplarda bulunan yerleri; birden çoksa her birine düğme.
                readonly property var bulunanlar: yerler.filter(y => y.durum === KisiListeModeli.Bulundu)
                readonly property bool gidilir: yer.durum === KisiListeModeli.Bulundu
                readonly property bool yersiz: yer.durum === KisiListeModeli.Bulunamadi || yer.durum === KisiListeModeli.KitapYok
                readonly property string ne: ({ vurgu: "Vurguladı", cizgi: "Altını çizdi", not: "Not aldı",
                                                bolum: "Bölüme not aldı" })[tur] || ""

                objectName: "kisiSatiri" + index
                width: liste.width
                height: satirIci.height + 32
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.name: [kelime ? gorunen : ne, alinti, kelime ? "" : metin, yer.metin || "", gun]
                                 .filter(s => s.length > 0).join(", ")
                onClicked: {
                    liste.currentIndex = index
                    ekran.git(yer)
                }
                HoverHandler { cursorShape: satir.gidilir ? Qt.PointingHandCursor : Qt.ArrowCursor }
                background: Rectangle {
                    radius: Math.min(Tema.yaricap, 12)
                    color: Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b,
                                   !satir.gidilir ? 0 : satir.down ? 0.1 : satir.hovered ? 0.05 : 0)
                    border.width: satir.ListView.isCurrentItem && liste.activeFocus ? 2 : 0
                    border.color: Tema.vurgu
                    antialiasing: true
                    Behavior on color { ColorAnimation { duration: 100 } }
                }
                contentItem: Item {
                    Column {
                        id: satirIci
                        x: 16
                        y: 16
                        width: parent.width - 32
                        spacing: 10
                        Yazi {
                            visible: satir.kelime
                            width: parent.width
                            text: satir.gorunen
                            baslik: true
                            punto: Math.max(24, ekran.punto + 3)
                            wrapMode: Text.Wrap
                        }
                        Yazi {
                            objectName: "satirAnlami"
                            visible: satir.kelime && text.length > 0
                            width: parent.width
                            text: satir.metin
                            punto: ekran.punto - 2
                            satirAraligi: 1.45
                            wrapMode: Text.Wrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                        NotAlintisi {
                            objectName: "satirAlintisi"
                            visible: text.length > 0
                            width: parent.width
                            palet: ({ soluk: satir.kelime || satir.metin.length > 0 ? Tema.soluk : Tema.murekkep, vurguCizgisi: Tema.vurgu })
                            cizgiRengi: ekran.renk
                            satirSayisi: satir.yersiz ? 1000 : satir.kelime ? 2 : 4
                            punto: ekran.punto - 2
                            text: satir.alinti
                        }
                        Yazi {
                            objectName: "satirNotu"
                            visible: !satir.kelime && text.length > 0
                            width: parent.width
                            text: satir.metin.length > 0 && !satir.kelime ? Yardimci.notMetni(satir.metin).replace(/\n\s*\n/g, "\n").trim() : ""
                            punto: ekran.punto
                            satirAraligi: 1.45
                            wrapMode: Text.Wrap
                            maximumLineCount: satir.yersiz ? 1000 : 6
                            elide: Text.ElideRight
                        }
                        Repeater {
                            model: satir.notlar
                            Yazi {
                                required property string modelData
                                width: satirIci.width
                                text: Yardimci.notMetni(modelData).trim()
                                punto: ekran.punto - 1
                                satirAraligi: 1.45
                                wrapMode: Text.Wrap
                            }
                        }
                        Yazi {
                            objectName: "satirYeri"
                            width: parent.width
                            text: [satir.yer.metin || "", satir.ne, satir.gun].filter(s => s.length > 0).join(" · ")
                            punto: Math.round(ekran.punto * 0.74)
                            wrapMode: Text.Wrap
                            color: Tema.soluk
                        }
                        Flow {
                            visible: satir.bulunanlar.length > 1
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: satir.bulunanlar.length > 1 ? satir.bulunanlar.slice(0, 12) : []
                                IkinciDugme {
                                    required property var modelData
                                    objectName: "yerDugmesi"
                                    yukseklik: 32
                                    punto: 14
                                    focusPolicy: Qt.NoFocus
                                    text: modelData.metin
                                    onClicked: ekran.git(modelData)
                                }
                            }
                        }
                    }
                }
            }
        }

        BosHal {
            readonly property bool geliyor: ekran.bekliyor || !liste.model.hazir
            readonly property bool sorun: geliyor && SunumVerisi.durumMetni.length > 0
            anchors.centerIn: liste
            width: Math.min(420, liste.width - 40)
            visible: liste.count === 0
            baslikAdi: "kisiListeBos"
            hatali: sorun
            simge: sorun ? "durumBulutYok" : geliyor ? "durumSaat" : liste.model.kelimeler ? "ara" : "kalem"
            baslik: sorun ? "Bağlantı yok" : geliyor ? "Geliyor…"
                    : liste.model.kelimeler ? (ekran.kitap.length > 0 ? "Bu kitapta kelimeye bakmamış" : "Henüz kelimeye bakmamış")
                                            : (ekran.kitap.length > 0 ? "Bu kitapta notu yok" : "Henüz notu yok")
            aciklama: sorun ? SunumVerisi.durumMetni : geliyor ? ""
                      : liste.model.kelimeler ? "Okurken anlamına baktığı kelimeler burada durur."
                                              : "Vurguladığı, altını çizdiği ve not aldığı yerler burada durur."
        }
    }
}
