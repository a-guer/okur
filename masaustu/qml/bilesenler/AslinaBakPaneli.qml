import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import KelamOkur

// "Aslını göster" paneli (kitap ekleme Aşama 3 Görev 14; Android AslinaBakEkrani): PDF kitabın bir sayfasının aslı
// (sunucunun sayfa görüntüsü, KitapVekili.sayfaGoruntusuIste; 200 MB önbellek servisde). Okuma ekranı Lügat panelinin
// yerine koyar (sağda, kâğıtla aynı yükseklikte; ikisi hiç birlikte açık olmaz). Lügat'la aynı cam ve açılış (180 ms
// opaklık + 24 px kayma).
//   - başlık ASLINI_GOSTER, sağda kapat (RESMI_KAPAT; Esc de kapatır);
//   - ortada sayfa görüntüsü sahneye sığar; yakınlaştırma 1×–5×: tekerlek ve kıstırma imlecin altında, çift tık 2,5×
//     ile sığdır arasında, + / − / 0; yakınken sürükleyerek ve ↑ ↓ ile kaydırılır;
//   - altta önceki / sonraki (ONCEKI_SAYFA / SONRAKI_SAYFA; ← → de), "97 / 312" (erişilebilir adı SAYFA_SAYACI),
//     uzaklaştır / yakınlaştır (UZAKLASTIR / YAKINLASTIR); erişilebilir adların hepsi ortak sabitlerden (T14 m5);
//   - yüklenirken dönen gösterge (SAYFA_YUKLENIYOR); alınamazsa nedeni (404 SAYFA_GORUNTUSU_YOK, ağ SUNUCUYA_ULASILAMADI, eşitleme kapalı
//     ESITLEME_GEREKLI; çözülemeyen dosya SAYFA_GORUNTUSU_YOK) ve YENIDEN_DENE (A3-39).
// Açılınca klavye odağı paneldedir (← → panelin sayfasını çevirir); kapanınca `kapandi` (ekran odağı geri alır).
CamPanel {
    id: panel
    objectName: "aslinaBakPaneli"

    property string kitap
    property int toplam: 0               // kitabın PDF sayfa sayısı (meta.kaynakSayfaSayisi)
    property int sayfa: 0
    property bool acik: false
    readonly property var metinler: KitapVekili.metinler
    readonly property real ic: 20 + Tema.kalin
    readonly property real enCokOlcek: 5

    // Gelen sonuç: adres (file URL) ya da neden.
    property string yol
    property string hataMetni
    property bool yenidenDenenir: true   // "Yeniden dene" anlamlı (404'te, geçersiz ya da çözülemeyen görüntüde değil)
    property bool bekleniyor: false      // istek gitti, sonuç gelmedi
    property real olcek: 1
    property real kaymaX: 0
    property real kaymaY: 0
    // "yukleniyor" | "hazir" | "hata"
    readonly property string durum: hataMetni.length > 0 || resim.durum === KitapResmi.Hata ? "hata"
                                    : !bekleniyor && yol.length > 0 && resim.durum === KitapResmi.Hazir ? "hazir"
                                    : "yukleniyor"
    readonly property string gorunenHata: hataMetni.length > 0 ? hataMetni
                                          : resim.durum === KitapResmi.Hata ? metinler.SAYFA_GORUNTUSU_YOK : ""

    signal kapandi()

    function ac(yeniSayfa) {
        acik = true
        sayfa = -1   // aynı sayfa yeniden açılsa da istenir
        git(yeniSayfa)
        odak.forceActiveFocus()
    }
    function kapat() {
        if (!acik)
            return
        acik = false
        kapandi()
    }
    function git(yeni) {
        const s = Math.max(1, toplam > 0 ? Math.min(toplam, yeni) : yeni)
        if (s === sayfa || !(s >= 1))
            return
        sayfa = s
        olcek = 1
        kaymaX = 0
        kaymaY = 0
        iste()
    }
    function iste() {
        hataMetni = ""
        yenidenDenenir = true
        yol = ""
        bekleniyor = true
        KitapVekili.sayfaGoruntusuIste(kitap, sayfa)
    }
    // (px, py) sahne noktası yerinde kalarak yeni ölçek (ResimPenceresi'nin kuralı).
    function yakinlastir(yeni, px, py) {
        const o = Math.max(1, Math.min(enCokOlcek, yeni))
        if (o === olcek)
            return
        const cx = sahne.width / 2 + kaymaX, cy = sahne.height / 2 + kaymaY
        const k = o / olcek
        olcek = o
        kaymaX = (px - (px - cx) * k) - sahne.width / 2
        kaymaY = (py - (py - cy) * k) - sahne.height / 2
        sinirla()
    }
    function sigdir() {
        olcek = 1
        kaymaX = 0
        kaymaY = 0
    }
    function sinirla() {
        const mx = Math.max(0, (resim.width - sahne.width) / 2)
        const my = Math.max(0, (resim.height - sahne.height) / 2)
        kaymaX = Math.max(-mx, Math.min(mx, kaymaX))
        kaymaY = Math.max(-my, Math.min(my, kaymaY))
    }

    Connections {
        target: KitapVekili
        function onSayfaGoruntusu(kimlik, gelen, adres, hata, yeniden) {
            if (!panel.acik || kimlik !== panel.kitap || gelen !== panel.sayfa)
                return   // eski istek (başka sayfa ya da kitap): gösterilen değişmez
            panel.bekleniyor = false
            if (adres.length > 0) {
                panel.hataMetni = ""
                panel.yol = Yardimci.yerelYol(adres)
            } else {
                panel.yol = ""
                panel.hataMetni = hata && hata.length > 0 ? hata : panel.metinler.SAYFA_GORUNTUSU_YOK
                panel.yenidenDenenir = yeniden !== false
            }
        }
    }

    opacity: acik ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    transform: Translate {
        x: panel.acik ? 0 : 24
        Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    }

    Accessible.role: Accessible.Pane
    Accessible.name: metinler.ASLINI_GOSTER

    // Panelin boş yerine basmak ve tekerlek alttaki sayfaya geçmez.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: odak.forceActiveFocus()
        onWheel: (olay) => olay.accepted = true
    }

    FocusScope {
        id: odak
        objectName: "aslinaBakOdagi"
        anchors.fill: parent
        Keys.onPressed: (olay) => {
            const k = olay.key
            const adim = 48
            if (olay.modifiers & Qt.ControlModifier)
                return
            if (k === Qt.Key_Escape) panel.kapat()
            else if (k === Qt.Key_Left || k === Qt.Key_PageUp) panel.git(panel.sayfa - 1)
            else if (k === Qt.Key_Right || k === Qt.Key_PageDown) panel.git(panel.sayfa + 1)
            else if (k === Qt.Key_Plus || k === Qt.Key_Equal) panel.yakinlastir(panel.olcek * 1.25, sahne.width / 2, sahne.height / 2)
            else if (k === Qt.Key_Minus) panel.yakinlastir(panel.olcek / 1.25, sahne.width / 2, sahne.height / 2)
            else if (k === Qt.Key_0) panel.sigdir()
            else if (k === Qt.Key_Up) { panel.kaymaY += adim; panel.sinirla() }
            else if (k === Qt.Key_Down) { panel.kaymaY -= adim; panel.sinirla() }
            else if (k === Qt.Key_Home) panel.git(1)
            else if (k === Qt.Key_End) panel.git(panel.toplam)
            else return
            olay.accepted = true
        }

        // Başlık: ASLINI_GOSTER (20 px baslikFont), kapat düğmesi.
        Item {
            id: ust
            x: panel.ic
            y: panel.ic
            width: panel.width - 2 * panel.ic
            height: Math.max(baslik.height, kapatDugmesi.height)
            Yazi {
                id: baslik
                objectName: "asilBaslik"
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - kapatDugmesi.width - 8
                elide: Text.ElideRight
                text: panel.metinler.ASLINI_GOSTER
                baslik: true
                punto: 22
                Accessible.role: Accessible.Heading
            }
            AbstractButton {
                id: kapatDugmesi
                objectName: "asilKapat"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 32
                height: 32
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                Accessible.name: panel.metinler.RESMI_KAPAT
                onClicked: panel.kapat()
                background: Rectangle {
                    radius: 16
                    color: Tema.murekkep
                    opacity: kapatDugmesi.down ? 0.12 : kapatDugmesi.hovered ? 0.06 : 0
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -2
                        radius: 18
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: kapatDugmesi.visualFocus
                    }
                }
                contentItem: Item {
                    Simge {
                        anchors.centerIn: parent
                        ad: "kapat"
                        boyut: 16
                        renk: kapatDugmesi.hovered ? Tema.murekkep : Tema.soluk
                    }
                }
            }
        }

        // Görüntünün alanı: başlıkla alt çubuk arası; ince çerçeveli, hafif koyu zemin (beyaz sayfa kenarı seçilsin).
        Rectangle {
            id: sahneZemini
            x: panel.ic
            y: ust.y + ust.height + 14
            width: panel.width - 2 * panel.ic
            height: alt.y - 14 - y
            radius: Tema.yaricap
            color: Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b, 0.05)
            border.width: Tema.kalin
            border.color: Tema.cizgi
            antialiasing: true
        }
        Item {
            id: sahne
            objectName: "asilSahnesi"
            x: sahneZemini.x + 8
            y: sahneZemini.y + 8
            width: sahneZemini.width - 16
            height: sahneZemini.height - 16
            clip: true
            onWidthChanged: panel.sinirla()
            onHeightChanged: panel.sinirla()
            readonly property size dogal: Qt.size(resim.resimBoyutu.width, resim.resimBoyutu.height)
            readonly property real sigdir: dogal.width > 0 && dogal.height > 0
                                           ? Math.min(width / dogal.width, height / dogal.height) : 1

            KitapResmi {
                id: resim
                objectName: "asilResmi"
                yol: panel.yol
                olcek: panel.olcek
                istenen: Qt.size(Math.round(Screen.width * 2), Math.round(Screen.height * 2))
                visible: panel.durum === "hazir"
                width: Math.round(sahne.dogal.width * sahne.sigdir * panel.olcek)
                height: Math.round(sahne.dogal.height * sahne.sigdir * panel.olcek)
                x: Math.round((sahne.width - width) / 2 + panel.kaymaX)
                y: Math.round((sahne.height - height) / 2 + panel.kaymaY)
                Accessible.role: Accessible.Graphic
                Accessible.name: panel.metinler.ASLINI_GOSTER + ", "
                                 + panel.metinler.SAYFA_SAYACI.arg(panel.sayfa).arg(panel.toplam)
            }
            // Sayfanın kenarı: krem tarama sepya ve aydınlık zeminde de seçilsin (ince çizgi kenar).
            Rectangle {
                visible: resim.visible
                x: resim.x - Tema.kalin
                y: resim.y - Tema.kalin
                width: resim.width + 2 * Tema.kalin
                height: resim.height + 2 * Tema.kalin
                color: "transparent"
                border.width: Tema.kalin
                border.color: Tema.cizgi
            }

            // Yükleniyor: dönen gösterge.
            Simge {
                id: yukleniyor
                objectName: "asilYukleniyor"
                anchors.centerIn: parent
                visible: panel.acik && panel.durum === "yukleniyor"
                ad: "esitle"
                boyut: 28
                renk: Tema.soluk
                RotationAnimator on rotation {
                    running: yukleniyor.visible
                    from: 0
                    to: 360
                    duration: 1100
                    loops: Animation.Infinite
                }
                Accessible.role: Accessible.Animation
                Accessible.name: panel.metinler.SAYFA_YUKLENIYOR
            }

            // Alınamadı: neden ve Yeniden dene.
            Column {
                objectName: "asilHata"
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, 300)
                spacing: 14
                visible: panel.durum === "hata"
                Simge {
                    anchors.horizontalCenter: parent.horizontalCenter
                    ad: "sayfa"
                    boyut: 28
                    kalinlik: 1.75
                    renk: Tema.soluk
                }
                Yazi {
                    objectName: "asilHataMetni"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: panel.gorunenHata
                    punto: 14
                    color: Tema.murekkep
                    Accessible.role: Accessible.AlertMessage
                }
                IkinciDugme {
                    objectName: "asilYenidenDene"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: panel.metinler.YENIDEN_DENE
                    simge: "esitle"
                    // Çözülemeyen dosyada (hataMetni boş) ve sunucunun "yok" dediği sayfada yeniden denemek boşuna.
                    visible: panel.hataMetni.length > 0 && panel.yenidenDenenir
                    yukseklik: 36
                    focusPolicy: Qt.TabFocus
                    onClicked: panel.iste()
                }
            }

            WheelHandler {
                objectName: "asilTekerlegi"
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                enabled: panel.durum === "hazir"
                onWheel: (olay) => {
                    // İzleme dörtgeninin iki parmağı (piksel adımlı, Ctrl'siz) yakınken kaydırır; fare tekerleği ve
                    // Ctrl/kıstırma yakınlaştırır.
                    const piksel = olay.pixelDelta.x !== 0 || olay.pixelDelta.y !== 0
                    if (piksel && !(olay.modifiers & Qt.ControlModifier)) {
                        panel.kaymaX += olay.pixelDelta.x
                        panel.kaymaY += olay.pixelDelta.y
                        panel.sinirla()
                        return
                    }
                    const d = olay.angleDelta.y !== 0 ? olay.angleDelta.y : olay.pixelDelta.y * 4
                    panel.yakinlastir(panel.olcek * Math.pow(1.0018, d), point.position.x, point.position.y)
                }
            }
            PinchHandler {
                target: null
                enabled: panel.durum === "hazir"
                property real baslangic: 1
                onActiveChanged: if (active) baslangic = panel.olcek
                onActiveScaleChanged: panel.yakinlastir(baslangic * activeScale, centroid.position.x, centroid.position.y)
            }
            DragHandler {
                target: null
                enabled: panel.olcek > 1
                property real x0: 0
                property real y0: 0
                cursorShape: active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                onActiveChanged: if (active) { x0 = panel.kaymaX; y0 = panel.kaymaY }
                onTranslationChanged: {
                    panel.kaymaX = x0 + translation.x
                    panel.kaymaY = y0 + translation.y
                    panel.sinirla()
                }
            }
            TapHandler {
                enabled: panel.durum === "hazir"
                onDoubleTapped: (nokta) => {
                    if (panel.olcek > 1.01)
                        panel.sigdir()
                    else
                        panel.yakinlastir(2.5, nokta.position.x, nokta.position.y)
                }
            }
        }

        // Alt çubuk: önceki, "97 / 312", sonraki; sağda uzaklaştır / yakınlaştır.
        Item {
            id: alt
            x: panel.ic
            y: panel.height - panel.ic - height
            width: panel.width - 2 * panel.ic
            height: 36
            Row {
                spacing: 8
                anchors.verticalCenter: parent.verticalCenter
                IkinciDugme {
                    objectName: "asilOncekiDugmesi"
                    simge: "geri"
                    yukseklik: 36
                    focusPolicy: Qt.TabFocus
                    kapali: panel.sayfa <= 1
                    Accessible.name: panel.metinler.ONCEKI_SAYFA
                    onClicked: panel.git(panel.sayfa - 1)
                }
                Yazi {
                    objectName: "asilSayfaYazisi"
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(implicitWidth, 76)
                    horizontalAlignment: Text.AlignHCenter
                    text: panel.sayfa > 0 ? panel.sayfa + " / " + panel.toplam : ""
                    punto: 14
                    agirlik: 600
                    font.features: { "tnum": 1 }
                    Accessible.name: panel.metinler.SAYFA_SAYACI.arg(panel.sayfa).arg(panel.toplam)
                }
                IkinciDugme {
                    objectName: "asilSonrakiDugmesi"
                    simge: "ileri"
                    yukseklik: 36
                    focusPolicy: Qt.TabFocus
                    kapali: panel.toplam > 0 && panel.sayfa >= panel.toplam
                    Accessible.name: panel.metinler.SONRAKI_SAYFA
                    onClicked: panel.git(panel.sayfa + 1)
                }
            }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                IkinciDugme {
                    objectName: "asilUzaklastir"
                    simge: "kucult"
                    yukseklik: 36
                    focusPolicy: Qt.TabFocus
                    kapali: panel.durum !== "hazir" || panel.olcek <= 1.001
                    Accessible.name: panel.metinler.UZAKLASTIR
                    onClicked: panel.yakinlastir(panel.olcek / 1.25, sahne.width / 2, sahne.height / 2)
                }
                IkinciDugme {
                    objectName: "asilYakinlastir"
                    simge: "buyut"
                    yukseklik: 36
                    focusPolicy: Qt.TabFocus
                    kapali: panel.durum !== "hazir" || panel.olcek >= panel.enCokOlcek - 0.001
                    Accessible.name: panel.metinler.YAKINLASTIR
                    onClicked: panel.yakinlastir(panel.olcek * 1.25, sahne.width / 2, sahne.height / 2)
                }
            }
        }
    }
}
