import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import KelamOkur

// Okuma planı (tuvaldeki EkranPlan). Üst çubuk (iç boşluk 24 36, alta hizalı, aralık 16): `Okuma planı` (13 px soluk)
// ve başlık (36 px baslikFont, üstte 4); sağda `Okumaya başla` (Dugme 46 px, 0 22, 15 px 700). Gövde (iç boşluk 28 36,
// aralık 22): üç panel ızgarası (repeat(auto-fit, minmax(300px, 1fr)), aralık 22; panel iç boşluk 24, aralık 16,
// başlıklar 18 px): Bugünkü hedef (120 px halka: başlangıcı tepede, saat yönünde `vurgu` dolgu + `yuzey2` iz, 92 px
// `yuzey` iç daire, 22 px 700 yazı; yanında 14 px satırlar aralık 6, üçüncüsü soluk; arası 20), Bu hafta (7 sütun aralık
// 8, yükseklik 124, çubuklar alta hizalı, etiket 12 px soluk, çubukla arası 6), Okuma serisi (`vurgu` dolgu, `vurguYazi`
// yazı, aralık 8, `<n> gün` 52 px baslikFont); altta tam genişlikte Plandaki kitaplar (aralık 14; sütunlar
// minmax(140px, 1.4fr) 3fr minmax(110px, .8fr), aralık 12 20, 14 px, ad 700, iz 8 px `yuzey2`, dolgu `vurgu`, tempo
// soluk). Bütün değerler PlanDenetleyici'den (cekirdek/plan/PlanHesabi türetmeleri).
// Tuvalden sapmalar (raporda): sol üstte geri düğmesi (Kelimeler/Notlar gibi); plan yoksa yalnız başlık (`Okuma planı
// yok`) ve Android'in boş metni, düğme ve paneller gizli; ilk hesap gelene dek gövde boş (yanıp sönme yok); geride
// planın tempo yazısı (`<n> gün geride`) `Tema.hata` renginde; uzun kitap adı sarar; içerik taşarsa gövde kayar.
// Masaüstü Orman Task 12: Bugünkü hedef panelinin başlık satırının sağında `Orman →` bağlantısı (14 px 700 vurgu,
// Orman ekranının `Plan'a git →` bağlantısının eşi; tuvalde yok).
//
// Denetleyici yalnız ekran görünürken çalışır (dakika saati, plan isteği): StackView'da üstüne başka ekran gelince
// (okuyucu) etkin(false), geri dönülünce etkin(true). Sınamalar ve ekran görüntüsü sabit saatli denetleyici verir.
FocusScope {
    id: ekran
    objectName: "planEkrani"

    property var okumaEkrani: "Okuma"
    property var ormanEkrani: "Orman"
    // Verilmezse ekranın kendi denetleyicisi (VeriVekili, ortak külliyat, duvar saati) yalnız o zaman kurulur. İlk
    // bağlamalar onu kurulmadan görür: `plan` kısa bir an null olabilir (bağlamalar ?. ile).
    property PlanDenetleyici denetleyici: null
    readonly property PlanDenetleyici plan: denetleyici ? denetleyici : varsayilanYukleyici.item

    // Tuval ölçüleri
    readonly property real yan: 36
    readonly property real aralik: 22
    readonly property real enAzPanel: 300
    readonly property real ic: 24 + Tema.kalin            // panel iç boşluğu (kenar dahil)
    readonly property real icGenislik: Math.max(0, width - 2 * yan)
    // auto-fit: sığan sütun sayısı, en çok panel sayısı (boş izler çöker).
    readonly property int sutun: Math.max(1, Math.min(3, Math.floor((icGenislik + aralik) / (enAzPanel + aralik))))
    readonly property real panelGenisligi: (icGenislik - (sutun - 1) * aralik) / sutun

    readonly property bool gorunur: visible && (StackView.view === null || StackView.status === StackView.Active)
    readonly property bool icerik: plan !== null && plan.hazir && plan.planVar

    focus: true

    function geri() { Gezgin.geri() }
    // Orman'dan gelindiyse ona dönülür (Plan → Orman → Plan döngüsü yığını büyütmez).
    function ormaniAc() {
        const y = Gezgin.yigin
        if (y && y.depth > 1 && y.get(y.depth - 2) && y.get(y.depth - 2).objectName === "ormanEkrani")
            Gezgin.geri()
        else
            Gezgin.ac(ormanEkrani)
    }
    function okumayaBasla() {
        const k = plan ? plan.baslaKitabi() : ""
        if (k.length > 0)
            Gezgin.ac(okumaEkrani, { kitap: k })
    }

    onGorunurChanged: {
        if (plan)
            plan.etkin(gorunur)
    }
    // Varsayılan denetleyici (Loader) bu noktada kurulmuştur: çocukların componentComplete'i önce gelir.
    Component.onCompleted: {
        if (gorunur && plan)
            plan.etkin(true)
    }
    Component.onDestruction: {
        if (plan)
            plan.etkin(false)
    }
    Keys.onEscapePressed: geri()

    Loader {
        id: varsayilanYukleyici
        active: ekran.denetleyici === null
        sourceComponent: Component {
            PlanDenetleyici { objectName: "varsayilanDenetleyici" }
        }
    }

    // ---- Üst çubuk ----
    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 24
        yanBosluk: ekran.yan

        Item {
            width: parent.width
            height: Math.max(baslikKolonu.height, baslaDugmesi.height)

            IkinciDugme {
                id: geriDugmesi
                objectName: "geriDugmesi"
                y: baslikKolonu.y + planBasligi.y + (planBasligi.height - height) / 2
                simge: "geri"
                yukseklik: 40
                width: 40
                focusPolicy: Qt.TabFocus
                Accessible.name: "Geri"
                onClicked: ekran.geri()
            }

            Column {
                id: baslikKolonu
                x: geriDugmesi.width + 16
                y: parent.height - height
                width: Math.max(0, parent.width - x - (baslaDugmesi.visible ? baslaDugmesi.width + 16 : 0))
                Yazi {
                    objectName: "ekranAltBasligi"
                    text: "Okuma planı"
                    punto: 13
                    color: Tema.soluk
                }
                Item { width: 1; height: 4 }
                Yazi {
                    id: planBasligi
                    objectName: "planBasligi"
                    width: parent.width
                    text: ekran.plan?.baslik ?? ""
                    baslik: true
                    punto: 36
                    color: Tema.ustYazi
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
            }

            Dugme {
                id: baslaDugmesi
                objectName: "okumayaBaslaDugmesi"
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                visible: ekran.icerik && ekran.plan.basla
                text: "Okumaya başla"
                yukseklik: 46
                yatayBosluk: 22
                punto: 15
                agirlik: 700
                // Tuvaldeki CSS kenarı (kalin) genişliğe eklenir: yazı + 2 × 22 + 2 × kalın.
                implicitWidth: implicitContentWidth + leftPadding + rightPadding + 2 * Tema.kalin
                focusPolicy: Qt.TabFocus
                onClicked: ekran.okumayaBasla()
            }
        }
    }

    // ---- Gövde ----
    Flickable {
        id: govde
        objectName: "planGovdesi"
        anchors.top: ust.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentWidth: width
        contentHeight: 28 + (ekran.icerik ? kitaplarPaneli.y + kitaplarPaneli.height : bosMetin.height) + 28
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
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

        Yazi {
            id: bosMetin
            objectName: "bosMetin"
            x: ekran.yan
            y: 28
            width: Math.min(640, ekran.icGenislik)
            visible: (ekran.plan?.hazir ?? false) && !ekran.plan.planVar
            text: "Henüz okuma planın yok. Sorumlun Orman Takip'ten plan atayınca burada görünür."
            punto: 16
            satirAraligi: 1.5
            color: Tema.soluk
            wrapMode: Text.Wrap
        }

        Item {
            id: izgara
            x: ekran.yan
            y: 28
            width: ekran.icGenislik
            visible: ekran.icerik
            readonly property var paneller: [hedefPaneli, haftaPaneli, seriPaneli]
            // Satır yüksekliği: satırdaki panellerin en yükseği (grid'in stretch'i).
            function satirYuksekligi(satir) {
                let h = 0
                for (let i = satir * ekran.sutun; i < Math.min(3, (satir + 1) * ekran.sutun); ++i)
                    h = Math.max(h, paneller[i].icerikYuksekligi + 2 * ekran.ic)
                return h
            }
            function panelY(i) {
                let y = 0
                for (let s = 0; s < Math.floor(i / ekran.sutun); ++s)
                    y += satirYuksekligi(s) + ekran.aralik
                return y
            }
            height: panelY(2) + satirYuksekligi(Math.floor(2 / ekran.sutun))

            // -- Bugünkü hedef --
            CamPanel {
                id: hedefPaneli
                objectName: "hedefPaneli"
                readonly property int sira: 0
                readonly property real icerikYuksekligi: hedefBasligi.height + 16 + hedefSatiri.height
                x: (sira % ekran.sutun) * (ekran.panelGenisligi + ekran.aralik)
                y: izgara.panelY(sira)
                width: ekran.panelGenisligi
                height: izgara.satirYuksekligi(Math.floor(sira / ekran.sutun))
                Accessible.role: Accessible.Grouping
                Accessible.name: "Bugünkü hedef"

                Yazi {
                    id: hedefBasligi
                    objectName: "hedefBasligi"
                    x: ekran.ic
                    y: ekran.ic
                    text: "Bugünkü hedef"
                    baslik: true
                    punto: 18
                    Accessible.role: Accessible.Heading
                }

                // Ormana bağlantı: başlıkla aynı taban çizgisinde, sağda.
                Yazi {
                    id: ormanBaglantisi
                    objectName: "ormanBaglantisi"
                    anchors.right: parent.right
                    anchors.rightMargin: ekran.ic
                    anchors.baseline: hedefBasligi.baseline
                    text: "Orman →"
                    punto: 14
                    agirlik: 700
                    color: Tema.vurgu
                    opacity: ormanFaresi.containsMouse ? 0.8 : 1
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Link
                    Accessible.name: "Orman"
                    Accessible.onPressAction: ekran.ormaniAc()
                    Keys.onReturnPressed: ekran.ormaniAc()
                    Keys.onEnterPressed: ekran.ormaniAc()
                    Keys.onSpacePressed: ekran.ormaniAc()
                    MouseArea {
                        id: ormanFaresi
                        anchors.fill: parent
                        anchors.margins: -6
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.ormaniAc()
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: 4
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: ormanBaglantisi.activeFocus
                    }
                }

                Item {
                    id: hedefSatiri
                    x: ekran.ic
                    y: hedefBasligi.y + hedefBasligi.height + 16
                    width: parent.width - 2 * ekran.ic
                    height: Math.max(halka.height, hedefYazilari.height)

                    Item {
                        id: halka
                        objectName: "halka"
                        readonly property real oran: Math.max(0, Math.min(1, Number(ekran.plan?.hedef.halka) || 0))
                        readonly property real dolguAcisi: 360 * oran
                        readonly property real izAcisi: 360 - dolguAcisi
                        anchors.verticalCenter: parent.verticalCenter
                        width: 120
                        height: 120
                        Accessible.role: Accessible.ProgressBar
                        Accessible.name: "Bugünkü hedefin yüzde " + Math.round(100 * oran) + "'i tamam"

                        // İki dilim (tuvaldeki conic-gradient): merkezden tepeye, saat yönünde yay, merkeze.
                        Shape {
                            anchors.fill: parent
                            preferredRendererType: Shape.CurveRenderer
                            ShapePath {
                                strokeWidth: -1
                                fillColor: Tema.vurgu
                                startX: 60; startY: 60
                                PathAngleArc {
                                    centerX: 60; centerY: 60
                                    radiusX: 60; radiusY: 60
                                    startAngle: -90
                                    sweepAngle: halka.dolguAcisi
                                    moveToStart: false
                                }
                                PathLine { x: 60; y: 60 }
                            }
                            ShapePath {
                                strokeWidth: -1
                                fillColor: Tema.yuzey2
                                startX: 60; startY: 60
                                PathAngleArc {
                                    centerX: 60; centerY: 60
                                    radiusX: 60; radiusY: 60
                                    startAngle: -90 + halka.dolguAcisi
                                    sweepAngle: halka.izAcisi
                                    moveToStart: false
                                }
                                PathLine { x: 60; y: 60 }
                            }
                        }
                        Rectangle {
                            objectName: "halkaIci"
                            anchors.centerIn: parent
                            width: 92
                            height: 92
                            radius: 46
                            color: Tema.yuzey
                            antialiasing: true
                        }
                        Yazi {
                            objectName: "halkaYazisi"
                            anchors.centerIn: parent
                            text: ekran.plan?.hedef.halkaYazisi || ""
                            punto: 22
                            agirlik: 700
                        }
                    }

                    Column {
                        id: hedefYazilari
                        x: halka.width + 20
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(0, parent.width - x)
                        spacing: 6
                        Yazi {
                            objectName: "hedefKitapSatiri"
                            width: parent.width
                            text: ekran.plan?.hedef.kitapSatiri || ""
                            punto: 14
                            wrapMode: Text.Wrap
                        }
                        Yazi {
                            objectName: "hedefAralikSatiri"
                            width: parent.width
                            visible: text.length > 0
                            text: ekran.plan?.hedef.aralikSatiri || ""
                            punto: 14
                            wrapMode: Text.Wrap
                        }
                        Yazi {
                            objectName: "hedefBitisSatiri"
                            width: parent.width
                            text: ekran.plan?.hedef.bitisSatiri || ""
                            punto: 14
                            color: Tema.soluk
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            // -- Bu hafta --
            CamPanel {
                id: haftaPaneli
                objectName: "haftaPaneli"
                readonly property int sira: 1
                readonly property real icerikYuksekligi: haftaBasligi.height + 16 + haftaCubuklari.height
                x: (sira % ekran.sutun) * (ekran.panelGenisligi + ekran.aralik)
                y: izgara.panelY(sira)
                width: ekran.panelGenisligi
                height: izgara.satirYuksekligi(Math.floor(sira / ekran.sutun))
                Accessible.role: Accessible.Grouping
                Accessible.name: "Bu hafta"

                Yazi {
                    id: haftaBasligi
                    objectName: "haftaBasligi"
                    x: ekran.ic
                    y: ekran.ic
                    text: "Bu hafta"
                    baslik: true
                    punto: 18
                    Accessible.role: Accessible.Heading
                }

                Item {
                    id: haftaCubuklari
                    objectName: "haftaCubuklari"
                    x: ekran.ic
                    y: haftaBasligi.y + haftaBasligi.height + 16
                    width: parent.width - 2 * ekran.ic
                    height: 124
                    readonly property real sutunGenisligi: (width - 6 * 8) / 7

                    Repeater {
                        model: ekran.plan?.hafta ?? []
                        Item {
                            id: gunSutunu
                            required property var modelData
                            required property int index
                            x: index * (haftaCubuklari.sutunGenisligi + 8)
                            width: haftaCubuklari.sutunGenisligi
                            height: haftaCubuklari.height
                            Accessible.role: Accessible.StaticText
                            Accessible.name: modelData.ad

                            Yazi {
                                id: gunAdi
                                objectName: "gunAdi_" + gunSutunu.index
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: parent.height - height
                                text: gunSutunu.modelData.ad
                                punto: 12
                                color: Tema.soluk
                            }
                            Rectangle {
                                objectName: "cubuk_" + gunSutunu.index
                                width: parent.width
                                height: gunSutunu.modelData.yukseklik
                                y: gunAdi.y - 6 - height
                                radius: Math.min(Tema.yaricap, width / 2, height / 2)
                                color: gunSutunu.modelData.dolu ? Tema.vurgu : Tema.yuzey2
                                opacity: gunSutunu.modelData.opaklik
                                antialiasing: true
                            }
                        }
                    }
                }
            }

            // -- Okuma serisi --
            CamPanel {
                id: seriPaneli
                objectName: "seriPaneli"
                readonly property int sira: 2
                readonly property real icerikYuksekligi: seriKolonu.height
                x: (sira % ekran.sutun) * (ekran.panelGenisligi + ekran.aralik)
                y: izgara.panelY(sira)
                width: ekran.panelGenisligi
                height: izgara.satirYuksekligi(Math.floor(sira / ekran.sutun))
                dolgu: Tema.vurgu
                camli: false
                kenarli: false   // tuvalde kenar dolguyla aynı renk (vurgu)
                Accessible.role: Accessible.Grouping
                Accessible.name: "Okuma serisi"

                Column {
                    id: seriKolonu
                    x: ekran.ic
                    y: ekran.ic
                    width: parent.width - 2 * ekran.ic
                    spacing: 8
                    Yazi {
                        objectName: "seriBasligi"
                        text: "Okuma serisi"
                        baslik: true
                        punto: 18
                        color: Tema.vurguYazi
                        Accessible.role: Accessible.Heading
                    }
                    Yazi {
                        objectName: "seriSayisi"
                        text: (ekran.plan?.seri ?? 0) + " gün"
                        baslik: true
                        punto: 52
                        color: Tema.vurguYazi
                    }
                    Yazi {
                        objectName: "seriSatiri"
                        width: parent.width
                        text: ekran.plan?.seriSatiri ?? ""
                        punto: 14
                        color: Tema.vurguYazi
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        // -- Plandaki kitaplar --
        CamPanel {
            id: kitaplarPaneli
            objectName: "kitaplarPaneli"
            x: ekran.yan
            y: izgara.y + izgara.height + ekran.aralik
            width: ekran.icGenislik
            height: kitaplarBasligi.height + 14 + kitapSatirlari.height + 2 * ekran.ic
            visible: ekran.icerik
            Accessible.role: Accessible.Grouping
            Accessible.name: "Plandaki kitaplar"

            // Sütunlar: minmax(140px, 1.4fr) minmax(0, 3fr) minmax(110px, .8fr), aralık 20. En azının altına düşen
            // esnek iz en azında sabitlenir, kalan pay öbürlerine (CSS'in esnek iz çözümü).
            readonly property real serbest: Math.max(0, width - 2 * ekran.ic - 40)
            readonly property var sutunlar: {
                let fr = 5.2, kalan = serbest
                let s1 = false, s3 = false
                for (let tur = 0; tur < 2; ++tur) {
                    const u = Math.max(0, kalan / fr)
                    if (!s1 && 1.4 * u < 140) { s1 = true; kalan -= 140; fr -= 1.4; continue }
                    if (!s3 && 0.8 * u < 110) { s3 = true; kalan -= 110; fr -= 0.8; continue }
                    break
                }
                const u = Math.max(0, kalan / fr)
                const c1 = s1 ? 140 : 1.4 * u
                const c3 = s3 ? 110 : 0.8 * u
                return [c1, Math.max(0, serbest - c1 - c3), c3]
            }

            Yazi {
                id: kitaplarBasligi
                objectName: "kitaplarBasligi"
                x: ekran.ic
                y: ekran.ic
                text: "Plandaki kitaplar"
                baslik: true
                punto: 18
                Accessible.role: Accessible.Heading
            }

            Column {
                id: kitapSatirlari
                x: ekran.ic
                y: kitaplarBasligi.y + kitaplarBasligi.height + 14
                width: parent.width - 2 * ekran.ic
                spacing: 12

                Repeater {
                    model: ekran.plan?.kitaplar ?? []
                    Item {
                        id: kitapSatiri
                        required property var modelData
                        required property int index
                        readonly property var s: kitaplarPaneli.sutunlar
                        width: kitapSatirlari.width
                        height: Math.max(kitapAdi.height, tempoYazisi.height, 8)
                        Accessible.role: Accessible.ProgressBar
                        Accessible.name: modelData.ad + ", yüzde " + modelData.yuzde + ", " + modelData.tempo

                        Yazi {
                            id: kitapAdi
                            objectName: "kitapAdi_" + kitapSatiri.index
                            anchors.verticalCenter: parent.verticalCenter
                            width: kitapSatiri.s[0]
                            text: kitapSatiri.modelData.ad
                            punto: 14
                            agirlik: 700
                            wrapMode: Text.Wrap
                        }
                        Rectangle {
                            objectName: "kitapIzi_" + kitapSatiri.index
                            x: kitapSatiri.s[0] + 20
                            anchors.verticalCenter: parent.verticalCenter
                            width: kitapSatiri.s[1]
                            height: 8
                            radius: Math.min(Tema.yaricap, 4)
                            color: Tema.yuzey2
                            antialiasing: true
                            Rectangle {
                                objectName: "kitapDolgusu_" + kitapSatiri.index
                                width: parent.width * Math.max(0, Math.min(100, kitapSatiri.modelData.yuzde)) / 100
                                height: parent.height
                                radius: parent.radius
                                color: Tema.vurgu
                                antialiasing: true
                            }
                        }
                        Yazi {
                            id: tempoYazisi
                            objectName: "kitapTemposu_" + kitapSatiri.index
                            x: kitapSatiri.s[0] + kitapSatiri.s[1] + 40
                            anchors.verticalCenter: parent.verticalCenter
                            width: kitapSatiri.s[2]
                            text: kitapSatiri.modelData.tempo
                            punto: 14
                            color: kitapSatiri.modelData.geride ? Tema.hata : Tema.soluk
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
