import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes
import KelamOkur

// Orman (tuvaldeki EkranOrman; masaüstü Orman Task 12). Bütün pencere Android'in orman zemini (dikey geçiş: gündüz
// #DDF1E4→#F4FBF1, gece #10241B→#1B3A2B), üstünde Kütüphane'nin üst çubuğu (menüde Orman etkin; arama yok, en az
// 40 px). İçerik alanında orman (OrmanGorunumu; tuvalin çerçeve kuralı: modellerin kutusu x 40..G−40, y 100..Y−48
// dikdörtgenine sığar):
//   Dolu: üstte ortada şerit (52 px, yarıçap 26; seçici `Bugünün adası` / `Bütün orman` + ağaç · kuru · gün),
//     sol altta bugün kartı (300×132: 96 px halka, 11 px bant, `vurgu` dolgu + `boya` iz; 74 px diskte bugünün fidanı;
//     `Bugün %n` / `Bugünün ağacı büyüyor` ya da `Bugünün ağacı dikildi`; `Plan'a git →`), haritada sağ altta ipucu.
//   Boş (eşitleme açık, ağaç yok, plan yok): ilk ada + ortada 520 px kart (ağaçsız sütun süsü, `Orman henüz boş`).
//   Eşitleme kapalı: ilk ada süs olarak (opaklık .32, blur 3 px, doygunluk %70) + kart (`Eşitlemeyi aç` →
//     Ayarlar > Eşitleme).
// Cam: şerit, kart ve ipucu canlı ormanı (zemin + çizim) bulandırır; camlı temada gece camı zeminin koyu yeşili
// rgba(12,30,22,.55), gündüz `yuzey`. Durum kartı yoğun cam (gündüz beyaz .95, gece .88), blur 32 px, doygunluk yok.
// Tuvalden sapmalar (raporda): plan yokken ya da bugün hedef yokken bugün kartı Android'in durumlarını yazar
// (`Okuma planı yok`, `Bugün hedef yok`); harita ilk kez hesaplanırken ortada `Bütün orman hazırlanıyor…`.
//
// Denetleyici yalnız ekran görünürken çalışır (PlanDenetleyici gibi); sınamalar ve ekran görüntüsü sabit saatli
// denetleyici verir. Escape ve menüdeki Kütüphane geri döner.
FocusScope {
    id: ekran
    objectName: "ormanEkrani"

    property var planEkrani: "Plan"
    property var kelimelerEkrani: "Kelimeler"
    property var notlarEkrani: "Notlar"
    property var ayarlarEkrani: "AyarlarEkrani"
    property OrmanDenetleyici denetleyici: null
    readonly property OrmanDenetleyici orman: denetleyici ? denetleyici : varsayilanYukleyici.item
    // "ada" | "harita"
    property string gorunum: "ada"

    readonly property bool gorunur: visible && (StackView.view === null || StackView.status === StackView.Active)
    // Ekranın hazır hâli: eşitleme şimdi açık VE gösterilen sahne de hazırken kuruldu (sahneHazir). Kapı açılıp
    // kapanınca yeni hesap gelene dek ada süs kalır; eski sonucun sayıları ve boş hâli hiçbir an görünmez.
    readonly property bool hazir: orman !== null && orman.hazir && orman.sahneHazir
    readonly property bool bos: hazir && orman.bos
    readonly property bool dolu: hazir && !orman.bos && orman.adaSahnesi !== undefined
    readonly property bool harita: dolu && gorunum === "harita"
    readonly property int yuzde: orman ? Math.round(100 * orman.bugunBuyume) : 0

    // Orman camı (tuvalin `cam` / `durumCami`).
    readonly property color cam: Tema.koyu ? Qt.rgba(12 / 255, 30 / 255, 22 / 255, 0.55) : Tema.yuzey
    readonly property color durumCami: Tema.koyu ? Qt.rgba(12 / 255, 30 / 255, 22 / 255, 0.88) : Qt.rgba(1, 1, 1, 0.95)

    focus: true

    // Yığında hemen altındaki ekran istenen ekransa ona dönülür (Plan → Orman → Plan döngüsü yığını büyütmez).
    function altindaki() {
        const y = Gezgin.yigin
        return y && y.depth > 1 ? y.get(y.depth - 2) : null
    }
    function git(ekranAdi, nesneAdi, ozellikler) {
        const a = altindaki()
        if (a && a.objectName === nesneAdi)
            Gezgin.geri()
        else
            Gezgin.ac(ekranAdi, ozellikler)
    }
    function kutuphaneyeDon() {
        const y = Gezgin.yigin
        if (y && y.depth > 1)
            y.pop(null)
    }
    function planaGit() {
        git(planEkrani, "planEkrani")
    }
    function esitlemeyiAc() {
        Gezgin.ac(ayarlarEkrani, {
            sekme: "esitleme"
        })
    }

    onGorunurChanged: {
        if (orman)
            orman.etkin = gorunur
    }
    onOrmanChanged: {
        if (orman)
            orman.etkin = gorunur
    }
    Component.onCompleted: {
        if (orman)
            orman.etkin = gorunur
    }
    Component.onDestruction: {
        if (orman)
            orman.etkin = false
    }
    Keys.onEscapePressed: Gezgin.geri()

    Loader {
        id: varsayilanYukleyici
        active: ekran.denetleyici === null
        sourceComponent: Component {
            OrmanDenetleyici {
                objectName: "varsayilanDenetleyici"
            }
        }
    }

    // ---- Zemin ve orman (camların kaynağı) ----
    Item {
        id: sahneKatmani
        objectName: "sahneKatmani"
        anchors.fill: parent

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: Tema.koyu ? "#10241B" : "#DDF1E4"
                }
                GradientStop {
                    position: 1
                    color: Tema.koyu ? "#1B3A2B" : "#F4FBF1"
                }
            }
        }

        Item {
            id: icerik
            y: ust.height
            width: parent.width
            height: parent.height - ust.height
            clip: true

            // Eşitleme kapalıyken ilk ada yalnız süs: soluk ve yumuşak.
            Item {
                id: adaKabi
                objectName: "adaKabi"
                readonly property bool sus: !ekran.hazir
                anchors.fill: parent
                visible: !ekran.harita
                opacity: sus ? 0.32 : 1
                layer.enabled: sus
                layer.effect: MultiEffect {
                    blurEnabled: true
                    blurMax: Math.round(3 * 68 / 22)
                    blur: 1.0
                    saturation: -0.3
                }

                OrmanGorunumu {
                    id: adaGorunumu
                    objectName: "adaGorunumu"
                    anchors.fill: parent
                    sahne: ekran.orman ? ekran.orman.adaSahnesi : undefined
                    tur: OrmanGorunumu.Ada
                    etkin: ekran.gorunur && !adaKabi.sus
                    enabled: ekran.dolu
                    cerceveAlani: Qt.rect(40, 100, Math.max(0, width - 80), Math.max(0, height - 148))
                    Accessible.role: Accessible.Graphic
                    Accessible.name: ekran.hazir ? (ekran.dolu ? "Bugünün adası" : "İlk ada") : ""
                }
            }

            OrmanGorunumu {
                id: haritaGorunumu
                objectName: "haritaGorunumu"
                anchors.fill: parent
                visible: ekran.harita
                sahne: ekran.orman ? ekran.orman.dunyaSahnesi : undefined
                tur: OrmanGorunumu.Harita
                etkin: ekran.gorunur
                cerceveAlani: Qt.rect(40, 100, Math.max(0, width - 80), Math.max(0, height - 148))
                Accessible.role: Accessible.Graphic
                Accessible.name: "Bütün orman"
            }
        }
    }

    // ---- Üst çubuk ----
    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 18
        yanBosluk: 40
        camKaynagi: sahneKatmani

        RowLayout {
            width: parent.width
            height: 40
            spacing: 24

            Yazi {
                text: "Okur"
                baslik: true
                punto: 26
                color: Tema.ustYazi
                Accessible.role: Accessible.Heading
            }

            Row {
                spacing: 20
                Layout.alignment: Qt.AlignVCenter
                Accessible.role: Accessible.MenuBar
                Accessible.name: "Ana menü"

                MenuOgesi {
                    objectName: "kutuphaneMenusu"
                    metin: "Kütüphane"
                    onSecildi: ekran.kutuphaneyeDon()
                }
                MenuOgesi {
                    objectName: "kelimelerMenusu"
                    metin: "Kelimeler"
                    onSecildi: Gezgin.ac(ekran.kelimelerEkrani)
                }
                MenuOgesi {
                    objectName: "notlarMenusu"
                    metin: "Notlar"
                    onSecildi: Gezgin.ac(ekran.notlarEkrani, {
                        kitap: ""
                    })
                }
                MenuOgesi {
                    objectName: "planMenusu"
                    metin: "Plan"
                    onSecildi: ekran.planaGit()
                }
                MenuOgesi {
                    objectName: "ormanMenusu"
                    metin: "Orman"
                    etkin: true
                }
            }

            Item {
                Layout.fillWidth: true
            }
        }
    }

    // ---- Dolu: şerit, bugün kartı, ipucu ----
    CamPanel {
        id: serit
        objectName: "serit"
        visible: ekran.dolu
        x: Math.round((parent.width - width) / 2)
        y: ust.height + 24
        width: 6 + secici.width + 22 + sayilar.width + 24 + 2 * Tema.kalin
        height: 52
        yaricap: 26
        dolgu: ekran.cam
        kaynak: sahneKatmani
        canli: true

        // Seçici: yuzey2 zemin, 4 px iç boşluk, 2 px aralık; 36 px bölümler.
        Rectangle {
            id: secici
            objectName: "secici"
            x: Tema.kalin + 6
            anchors.verticalCenter: parent.verticalCenter
            width: seciciSirasi.width + 8
            height: 44
            radius: 22
            color: Tema.yuzey2
            Accessible.role: Accessible.PageTabList
            Accessible.name: "Görünüm"

            Row {
                id: seciciSirasi
                x: 4
                y: 4
                spacing: 2
                Repeater {
                    model: [
                        {
                            ad: "ada",
                            metin: "Bugünün adası"
                        },
                        {
                            ad: "harita",
                            metin: "Bütün orman"
                        }
                    ]
                    delegate: Item {
                        id: bolum
                        required property var modelData
                        readonly property bool secili: ekran.gorunum === modelData.ad
                        objectName: "secim_" + modelData.ad
                        width: bolumYazisi.implicitWidth + 36
                        height: 36
                        activeFocusOnTab: true
                        Accessible.role: Accessible.PageTab
                        Accessible.name: modelData.metin
                        Accessible.selected: secili
                        Accessible.onPressAction: ekran.gorunum = modelData.ad
                        Keys.onReturnPressed: ekran.gorunum = modelData.ad
                        Keys.onEnterPressed: ekran.gorunum = modelData.ad
                        Keys.onSpacePressed: ekran.gorunum = modelData.ad

                        Golge {
                            anchors.fill: parent
                            visible: bolum.secili
                            yaricap: 18
                            renk: Qt.rgba(Tema.vurgu.r, Tema.vurgu.g, Tema.vurgu.b, Tema.koyu ? 0.22 : 0.28)
                            oteleme: 2
                            bulanik: 8
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: 18
                            color: bolum.secili ? Tema.vurgu : "transparent"
                            antialiasing: true
                        }
                        Yazi {
                            id: bolumYazisi
                            anchors.centerIn: parent
                            text: bolum.modelData.metin
                            punto: 14
                            agirlik: 700
                            color: bolum.secili ? Tema.vurguYazi : bolumFare.containsMouse ? Tema.vurgu : Tema.murekkep
                        }
                        MouseArea {
                            id: bolumFare
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: ekran.gorunum = bolum.modelData.ad
                        }
                        Rectangle {
                            // klavye odağı
                            anchors.fill: parent
                            anchors.margins: -2
                            radius: 20
                            color: "transparent"
                            border.width: 2
                            border.color: Tema.vurgu
                            visible: bolum.activeFocus
                        }
                    }
                }
            }
        }

        // Sayılar: 17 px başlık yazısı sayı + 14 px soluk ad, ortak taban çizgisi; 5 px, gruplar 20 px arayla.
        Row {
            id: sayilar
            objectName: "sayilar"
            x: secici.x + secici.width + 22
            anchors.verticalCenter: parent.verticalCenter
            spacing: 20
            Accessible.role: Accessible.List
            Accessible.name: "Orman sayıları"
            Repeater {
                model: [
                    {
                        anahtar: "agac",
                        ad: "ağaç",
                        deger: ekran.orman ? ekran.orman.agacSayisi : 0
                    },
                    {
                        anahtar: "kuru",
                        ad: "kuru",
                        deger: ekran.orman ? ekran.orman.kuruSayisi : 0
                    },
                    {
                        anahtar: "gun",
                        ad: "gün",
                        deger: ekran.orman ? ekran.orman.gunSayisi : 0
                    }
                ]
                delegate: Item {
                    id: sayiOgesi
                    required property var modelData
                    objectName: "sayi_" + modelData.anahtar
                    readonly property string deger: String(modelData.deger)
                    width: sayiYazisi.implicitWidth + 5 + adYazisi.implicitWidth
                    height: sayiYazisi.implicitHeight
                    Accessible.role: Accessible.StaticText
                    Accessible.name: deger + " " + modelData.ad
                    Yazi {
                        id: sayiYazisi
                        objectName: "sayiDegeri"
                        text: sayiOgesi.deger
                        baslik: true
                        punto: 17
                    }
                    Yazi {
                        id: adYazisi
                        x: sayiYazisi.implicitWidth + 5
                        anchors.baseline: sayiYazisi.baseline
                        text: sayiOgesi.modelData.ad
                        punto: 14
                        color: Tema.soluk
                    }
                }
            }
        }
    }

    CamPanel {
        id: bugunKarti
        objectName: "bugunKarti"
        visible: ekran.dolu
        x: 40
        y: ekran.height - 32 - height
        width: 300
        height: 132
        dolgu: ekran.cam
        kaynak: sahneKatmani
        canli: true
        Accessible.role: Accessible.Grouping
        Accessible.name: bugunBasligi.text

        Item {
            id: halka
            objectName: "ormanHalkasi"
            readonly property real oran: ekran.orman ? Math.max(0, Math.min(1, ekran.orman.bugunBuyume)) : 0
            x: Tema.kalin + 18
            anchors.verticalCenter: parent.verticalCenter
            width: 96
            height: 96
            Accessible.role: Accessible.ProgressBar
            Accessible.name: ekran.orman && ekran.orman.bugunDikildi ? "Bugünün ağacı dikildi" : "Bugünün ağacı yüzde " + ekran.yuzde + " büyüdü"

            // 11 px bant (tuvaldeki konik dolgu + halka maskesi): tepeden saat yönünde vurgu, kalanı boya.
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: 11
                    strokeColor: Tema.boya
                    fillColor: "transparent"
                    capStyle: ShapePath.FlatCap
                    PathAngleArc {
                        centerX: 48
                        centerY: 48
                        radiusX: 42.5
                        radiusY: 42.5
                        startAngle: -90 + 360 * halka.oran
                        sweepAngle: 360 * (1 - halka.oran)
                    }
                }
                ShapePath {
                    strokeWidth: 11
                    strokeColor: halka.oran > 0 ? Tema.vurgu : "transparent"
                    fillColor: "transparent"
                    capStyle: ShapePath.FlatCap
                    PathAngleArc {
                        centerX: 48
                        centerY: 48
                        radiusX: 42.5
                        radiusY: 42.5
                        startAngle: -90
                        sweepAngle: 360 * halka.oran
                    }
                }
            }

            // İç disk (cam) ve bugünün fidanı, diske kırpılmış.
            Rectangle {
                id: disk
                x: 11
                y: 11
                width: 74
                height: 74
                radius: 37
                color: ekran.cam
                antialiasing: true
            }
            Item {
                id: fidanKabi
                x: 11
                y: 11
                width: 74
                height: 74
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: diskMaskesi
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1.0
                }
                OrmanGorunumu {
                    objectName: "fidanGorunumu"
                    anchors.fill: parent
                    sahne: ekran.orman ? ekran.orman.fidanSahnesi : undefined
                    tur: OrmanGorunumu.Fidan
                    etkin: ekran.gorunur && ekran.dolu
                    cerceveAlani: Qt.rect(2, 2, 70, 70)
                    cerceveCarpani: 1 + 0.4 * (1 - halka.oran)
                    cizilenOrtada: true
                }
            }
            Rectangle {
                id: diskMaskesi
                width: 74
                height: 74
                radius: 37
                visible: false
                layer.enabled: true
                antialiasing: true
            }
        }

        Column {
            x: halka.x + halka.width + 16
            width: parent.width - x - Tema.kalin - 18
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            Yazi {
                id: bugunBasligi
                objectName: "bugunBasligi"
                width: parent.width
                baslik: true
                punto: 18
                satirAraligi: 1.25
                wrapMode: Text.Wrap
                text: !ekran.orman ? "" : !ekran.orman.planVar && !ekran.orman.bugunDikildi ? "Okuma planı yok" : ekran.orman.bugunDikildi ? "Bugünün ağacı dikildi" : !ekran.orman.bugunAtama ? "Bugün hedef yok" : "Bugün %" + ekran.yuzde
                Accessible.role: Accessible.Heading
            }
            Yazi {
                objectName: "bugunAltSatiri"
                visible: text.length > 0
                width: parent.width
                punto: 13
                color: Tema.soluk
                elide: Text.ElideRight
                text: ekran.orman && ekran.orman.bugunAtama && !ekran.orman.bugunDikildi ? "Bugünün ağacı büyüyor" : ""
            }
            Item {
                // margin-top 6 (Column aralığına ek)
                width: planaGitBaglantisi.width
                height: planaGitBaglantisi.height + 6
                Yazi {
                    id: planaGitBaglantisi
                    y: 6
                    objectName: "planaGitBaglantisi"
                    text: "Plan'a git →"
                    punto: 14
                    agirlik: 700
                    color: Tema.vurgu
                    opacity: planaGitFaresi.containsMouse ? 0.8 : 1
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Link
                    Accessible.name: "Plan'a git"
                    Accessible.onPressAction: ekran.planaGit()
                    Keys.onReturnPressed: ekran.planaGit()
                    Keys.onEnterPressed: ekran.planaGit()
                    Keys.onSpacePressed: ekran.planaGit()
                    MouseArea {
                        id: planaGitFaresi
                        anchors.fill: parent
                        anchors.margins: -6
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.planaGit()
                    }
                    Rectangle {
                        // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: 4
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: planaGitBaglantisi.activeFocus
                    }
                }
            }
        }
    }

    CamPanel {
        id: ipucu
        objectName: "ipucu"
        visible: ekran.harita
        x: ekran.width - 40 - width
        y: ekran.height - 32 - height
        width: ipucuYazisi.implicitWidth + 28 + 2 * Tema.kalin
        height: 32
        yaricap: 16
        golgeli: false
        dolgu: ekran.cam
        kaynak: sahneKatmani
        canli: true
        Yazi {
            id: ipucuYazisi
            anchors.centerIn: parent
            text: "Sürükle: döndür · Tekerlek: yakınlaştır"
            punto: 13
            color: Tema.soluk
        }
    }

    // Harita ilk kez hesaplanırken.
    Yazi {
        objectName: "haritaBekleniyor"
        visible: ekran.harita && ekran.orman?.dunyaSahnesi === undefined
        x: Math.round((ekran.width - width) / 2)
        y: ust.height + Math.round((icerik.height - height) / 2)
        text: "Bütün orman hazırlanıyor…"
        punto: 15
        color: Tema.soluk
    }

    // ---- Boş / eşitleme kapalı: ortada durum kartı ----
    CamPanel {
        id: durumKarti
        objectName: "durumKarti"
        readonly property bool esitleme: ekran.orman !== null && !ekran.orman.hazir
        visible: esitleme || ekran.bos
        x: Math.round((ekran.width - width) / 2)
        y: ust.height + Math.round((icerik.height - height) / 2)
        width: 520
        height: durumKolonu.height + 64 + 2 * Tema.kalin
        dolgu: ekran.durumCami
        kaynak: sahneKatmani
        canli: true
        bulaniklik: 32
        doygunluk: 1
        Accessible.role: Accessible.Grouping
        Accessible.name: durumBasligi.text

        Column {
            id: durumKolonu
            x: Tema.kalin + 40
            y: Tema.kalin + 32
            width: parent.width - 2 * x
            spacing: 10

            // Ağaçsız sütun (boş geçmişin fidanı): çizilen kutusu 80 px'lik kutuda 75 px.
            Item {
                visible: !durumKarti.esitleme
                anchors.horizontalCenter: parent.horizontalCenter
                width: 80
                height: 82   // margin-bottom 2
                OrmanGorunumu {
                    objectName: "bosSusu"
                    width: 80
                    height: 80
                    sahne: ekran.orman ? ekran.orman.fidanSahnesi : undefined
                    tur: OrmanGorunumu.Fidan
                    etkin: ekran.gorunur && ekran.bos
                    cerceveAlani: Qt.rect(2.5, 2.5, 75, 75)
                    cizilenOrtada: true
                }
            }
            Yazi {
                id: durumBasligi
                objectName: "durumBasligi"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                baslik: true
                punto: 24
                color: Tema.kagitYazi
                wrapMode: Text.Wrap
                text: durumKarti.esitleme ? "Eşitleme kapalı" : "Orman henüz boş"
                Accessible.role: Accessible.Heading
            }
            Yazi {
                objectName: "durumMetni"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                punto: 15
                satirAraligi: 1.55
                color: Tema.kagitYazi
                wrapMode: Text.Wrap
                text: durumKarti.esitleme ? "Ormanın telefondakiyle aynı olması için eşitleme gerekir." : "Takip'ten okuma planı gelince orman büyümeye başlar."
            }
            Item {
                visible: durumKarti.esitleme
                width: parent.width
                height: esitlemeDugmesi.height + 12   // margin-top 12 (Column aralığına ek)
                Dugme {
                    id: esitlemeDugmesi
                    objectName: "esitlemeDugmesi"
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    text: "Eşitlemeyi aç"
                    yukseklik: 46
                    yatayBosluk: 24
                    punto: 15
                    agirlik: 700
                    implicitWidth: implicitContentWidth + leftPadding + rightPadding + 2 * Tema.kalin
                    focusPolicy: Qt.TabFocus
                    onClicked: ekran.esitlemeyiAc()
                }
            }
        }
    }
}
