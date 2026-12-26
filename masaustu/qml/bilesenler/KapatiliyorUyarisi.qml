import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Tek cihazda açık (tasarım §5.5): bu cihazdan kapanması istendi. Uyarı AnytypeVekili.kapanisUyariMs (10 sn) gösterilir;
// bu sürede bekleyen yazımlar bitirilir, sonra oturum bırakılır ve uygulama kapanır (kapanışı Main.qml yapar). Bu pencere
// yalnız bilgidir: kapatılamaz, ama kimsenin bir şey yitirmeyeceği açıkça yazılır. Geri sayım çubuğu soldan sağa solar.
Popup {
    id: uyari
    objectName: "kapatiliyorUyarisi"

    property string cihazAdi: ""
    property int sureMs: 10000
    // Birleşme k5 (Ö-1): bu bilgisayarda saklanan, yazılabilecek kaydedilmemiş notlar (kelime notları ve Defter'in bekleyen
    // metni) ve adları. Hiç yazılamayacak kelime notları (Y1) bunlara katılmaz, ayrı söylenir.
    readonly property int saklananSayi: KelimeTaslaklari.bekleyenSayisi + DefterBekleyenleri.saklanan
    readonly property string saklananAdi: DefterBekleyenleri.saklanan > 0 && KelimeTaslaklari.bekleyenSayisi > 0
                                          ? "Defter ve kelime notların"
                                          : DefterBekleyenleri.saklanan > 0 ? "Defter notların" : "kelime notların"
    // Geri sayım çubuğunun doluluğu (1 → 0) ve kalan saniye (aşağı yuvarlanmış: yazı çubukla aynı yönde ilerler, 0'da biter).
    readonly property real kalan: sayac.kalanMs / Math.max(1, sureMs)
    readonly property int kalanSaniye: Math.floor(sayac.kalanMs / 1000)

    // Uyarının metni: yitecek Defter metni, bu bilgisayarda saklanan yazılabilecek notlar (Defter ve kelime; burada kaydetmeye
    // dönünce yazılır) ve hiç yazılamayacak kelime notları ayrı söylenir (Görev 9 düzeltme 3, Y1; birleşme k5 Ö-1); hiçbiri
    // yoksa "Notların kaydedildi".
    function metin(yitecek, saklanan, yazilamayan) {
        if (yitecek + saklanan + yazilamayan === 0)
            return "Okur başka bir cihazda (" + cihazAdi + ") açıldı. Notların kaydedildi; burada kapatılıyor."
        let m = "Okur başka bir cihazda (" + cihazAdi + ") açıldı; burada kapatılıyor."
        if (yitecek > 0)
            m += " Kaydedilemeyen bekleyen metinler var; uygulama kapanınca yitirilecek."
        if (saklanan > 0)
            m += yitecek > 0 ? " Kaydedilmemiş " + saklananAdi + " ise bu bilgisayarda saklanıyor."
                             : " Kaydedilmemiş " + saklananAdi + " bu bilgisayarda saklanıyor; Okur burada kaydetmeye dönünce yazılır."
        if (yazilamayan > 0)
            m += " " + KelimeTaslaklari.yazilamayanMetni(yazilamayan)
        return m
    }

    function baslat() {
        sayac.baslangic = Date.now()
        sayac.kalanMs = sureMs
        sayac.restart()
    }

    parent: Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(460, parent ? parent.width - 32 : 460)
    padding: 28 + Tema.kalin
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    Overlay.modal: Rectangle {
        color: Tema.koyu ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(20 / 255, 32 / 255, 43 / 255, 0.32)
    }
    onOpened: baslat()

    Timer {
        id: sayac
        property real baslangic: 0
        property real kalanMs: uyari.sureMs
        interval: 100
        repeat: true
        onTriggered: {
            kalanMs = Math.max(0, uyari.sureMs - (Date.now() - baslangic))
            if (kalanMs <= 0)
                stop()
        }
    }

    background: CamPanel {}

    contentItem: Column {
        spacing: 18
        Accessible.role: Accessible.AlertMessage
        Accessible.name: yazi.text

        Row {
            spacing: 12
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 10
                height: 10
                radius: 5
                color: Tema.vurgu
                antialiasing: true
            }
            Yazi {
                anchors.verticalCenter: parent.verticalCenter
                text: "Okur kapanıyor"
                baslik: true
                punto: 20
                Accessible.role: Accessible.Heading
            }
        }
        Yazi {
            id: yazi
            objectName: "uyariMetni"
            width: parent.width
            // Bekleyen metin varsa "kaydedildi" denmez (P25). Yitirilen yalnız yerel depoya gidemeyen Defter metnidir; kelime
            // notları (Görev 9 düzeltme 2) ve Defter'in bekleyen metni (birleşme k5 Ö-1) bu bilgisayarda saklanır; hiç
            // yazılamayacak kelime notları ayrı söylenir (düzeltme 3).
            text: uyari.metin(KelimeTaslaklari.yitecekSayi, uyari.saklananSayi, KelimeTaslaklari.yazilamayanSayisi)
            punto: 15
            wrapMode: Text.Wrap
            satirAraligi: 1.4
        }
        Column {
            width: parent.width
            spacing: 8
            Rectangle {   // geri sayım çubuğu
                objectName: "geriSayimCubugu"
                width: parent.width
                height: 4
                radius: 2
                color: Qt.rgba(Tema.vurgu.r, Tema.vurgu.g, Tema.vurgu.b, 0.18)
                Rectangle {
                    width: parent.width * uyari.kalan
                    height: parent.height
                    radius: 2
                    color: Tema.vurgu
                }
            }
            Yazi {
                objectName: "geriSayimYazisi"
                text: uyari.kalanSaniye + " sn içinde kapanacak"
                punto: 13
                color: Tema.soluk
            }
        }
    }
}
