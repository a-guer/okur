import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import KelamOkur

// İlk açılış (Okur'un Bağlan ekranının dilinde: marka, adım göstergesi, 520 px cam panel): 1 bağlantı dosyası, 2 sunum
// anahtarı. Dosya anahtarı da taşıyorsa (okur-sunum-baglanti.json) ikinci adım açılmaz. Kitaplıktaki "Bağlantı"
// düğmesi aynı ekranı `duzenleme` ile açar: eldekiler değiştirilebilir ya da bırakılır.
// Anahtar burada yalnız biçimce denetlenir; alan parola gibi gizlidir (ekran herkesin önünde), istenirse gösterilir.
FocusScope {
    id: ekran
    objectName: "sunumKurulumEkrani"

    property bool duzenleme: false
    property int adim: !duzenleme && SunumKurulumu.baglantiVar ? 1 : 0
    // Yalnız açılıştaki hâl: bağlantı dosyadan gelince ikinci adım kendiliğinden açılmasın (anahtarGerekli açar).
    Component.onCompleted: {
        adim = adim
        if (duzenleme)
            SunumKurulumu.hatayiSil()   // önceki denemeden kalan
    }
    readonly property real icBosluk: 36

    focus: true
    function bitir() {
        if (duzenleme)
            Gezgin.geri()
        // İlk kurulumda kitaplığı pencerenin kapısı açar (SunumMain.kapiyiUygula).
    }
    Keys.onEscapePressed: if (duzenleme) Gezgin.geri()
    Connections {
        target: SunumKurulumu
        function onAnahtarKaydedildi() { ekran.bitir() }
        function onAnahtarGerekli() { ekran.adim = 1 }
    }

    component Baslik: RowLayout {
        id: baslik
        property string simge
        property string metin
        spacing: 16
        Rectangle {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 48
            implicitHeight: 48
            radius: Tema.yaricap
            color: Tema.boya
            border.width: Tema.kalin
            border.color: Tema.cizgi
            Simge {
                anchors.centerIn: parent
                ad: baslik.simge
                boyut: 22
                renk: Tema.vurgu
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Yazi {
                text: "ADIM " + (ekran.adim + 1) + " / 2"
                punto: 12
                agirlik: 700
                harfAraligi: 0.08
                color: Tema.soluk
            }
            Yazi {
                objectName: "adimBasligi"
                Layout.fillWidth: true
                text: baslik.metin
                baslik: true
                punto: 26
                satirAraligi: 1.15
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }
        }
    }

    IkinciDugme {
        objectName: "kurulumGeriDugmesi"
        visible: ekran.duzenleme
        x: 40
        y: 18
        simge: "geri"
        Accessible.name: "Kitaplığa dön"
        onClicked: Gezgin.geri()
    }

    ColumnLayout {
        width: 520
        x: Math.round((ekran.width - width) / 2)
        y: Math.max(32, Math.round((ekran.height - implicitHeight) / 2))
        spacing: 22

        ColumnLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 14
            Yazi {
                Layout.alignment: Qt.AlignHCenter
                text: "Okur Sunum"
                baslik: true
                punto: 34
                color: Tema.ustYazi
                Accessible.role: Accessible.Heading
            }
            Row {
                Layout.alignment: Qt.AlignHCenter
                spacing: 6
                Accessible.role: Accessible.ProgressBar
                Accessible.name: "Adım " + (ekran.adim + 1) + " / 2"
                Repeater {
                    model: 2
                    Rectangle {
                        required property int index
                        width: index === ekran.adim ? 40 : 24
                        height: 6
                        radius: 3
                        color: index <= ekran.adim ? Tema.vurgu : Tema.soluk
                        opacity: index < ekran.adim ? 0.55 : index > ekran.adim ? 0.22 : 1
                        Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                    }
                }
            }
        }

        CamPanel {
            objectName: "kurulumPaneli"
            Layout.preferredWidth: 520
            Layout.preferredHeight: icerik.implicitHeight + 2 * ekran.icBosluk
            Loader {
                id: icerik
                x: ekran.icBosluk
                y: ekran.icBosluk
                width: parent.width - 2 * ekran.icBosluk
                focus: true
                sourceComponent: ekran.adim === 0 ? dosyaAdimi : anahtarAdimi
            }
        }
    }

    // ---- 1: bağlantı dosyası ----
    Component {
        id: dosyaAdimi
        ColumnLayout {
            id: dosya
            spacing: 14
            property bool eskisiVar: false   // adım açılırkenki hâl: içe aktarılırken düğme belirmesin
            Component.onCompleted: {
                eskisiVar = SunumKurulumu.baglantiVar
                kart.odakla()
            }
            BaglantiKarti {
                id: kart
                Layout.fillWidth: true
                genis: true
                ustSatir: "ADIM 1 / 2"
                eylemler: SunumKurulumu
                mesgul: SunumKurulumu.mesgul
                aciklama: "Sorumlunun verdiği okur-sunum-baglanti.json dosyasını içe aktar; başka bir şey gerekmez. "
                          + "Elinde okur-baglanti.json varsa o da olur, o zaman sunum anahtarı ayrıca sorulur. "
                          + "Bu bilgisayardaki Okur'un ayarı değişmez."
            }
            IkinciDugme {
                objectName: "dosyaKalsinDugmesi"
                Layout.fillWidth: true
                visible: dosya.eskisiVar
                kapali: SunumKurulumu.mesgul
                text: "Şimdiki bağlantı kalsın"
                yukseklik: 44
                punto: 14
                onClicked: ekran.adim = 1
            }
        }
    }

    // ---- 2: sunum anahtarı ----
    Component {
        id: anahtarAdimi
        ColumnLayout {
            id: anahtar
            spacing: 18
            readonly property bool gecerli: SunumKurulumu.anahtarGecerli(girdi.text)
            readonly property bool bicimHatasi: girdi.text.trim().length > 0 && !gecerli
            function gonder() {
                if (gecerli)
                    SunumKurulumu.anahtarKaydet(girdi.text)
            }
            Component.onCompleted: girdi.forceActiveFocus()

            Baslik {
                Layout.fillWidth: true
                simge: "anahtar"
                metin: "Sunum anahtarı"
            }
            Yazi {
                Layout.fillWidth: true
                text: "Sorumlunun bu bilgisayar için verdiği anahtarı yapıştır. Anahtar bilgisayarın anahtar zincirinde "
                      + "saklanır; ekranda bir daha gösterilmez."
                punto: 15
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                radius: Tema.yaricap
                color: Tema.yuzey
                border.width: girdi.activeFocus ? Tema.kalin + 1 : Tema.kalin
                border.color: girdi.activeFocus ? Tema.vurgu : Tema.cizgi
                opacity: SunumKurulumu.mesgul ? 0.6 : 1
                antialiasing: true
                TextInput {
                    id: girdi
                    objectName: "anahtarGirdisi"
                    anchors.verticalCenter: parent.verticalCenter
                    x: 16
                    width: goster.x - x - 8
                    clip: true
                    readOnly: SunumKurulumu.mesgul
                    echoMode: goster.acik ? TextInput.Normal : TextInput.Password
                    maximumLength: 256
                    color: Tema.murekkep
                    selectionColor: Tema.boya
                    selectedTextColor: Tema.murekkep
                    font.family: Tema.arayuzAilesi
                    font.pixelSize: 16
                    font.variableAxes: { "wght": 500 }
                    selectByMouse: true
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    Accessible.name: "Sunum anahtarı"
                    onTextEdited: SunumKurulumu.hatayiSil()
                    onAccepted: anahtar.gonder()
                }
                Yazi {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 16
                    visible: girdi.text.length === 0 && !girdi.preeditText
                    text: "Anahtarı buraya yapıştır"
                    punto: 16
                    color: Tema.yerTutucu
                }
                AbstractButton {
                    id: goster
                    objectName: "anahtariGoster"
                    property bool acik: false
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: gosterYazisi.implicitWidth + 20
                    height: 36
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: acik ? "Anahtarı gizle" : "Anahtarı göster"
                    onClicked: acik = !acik
                    background: Rectangle {
                        radius: Math.max(0, Tema.yaricap - 4)
                        color: Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b,
                                       goster.down ? 0.12 : goster.hovered ? 0.06 : 0)
                        border.width: goster.visualFocus ? 2 : 0
                        border.color: Tema.vurgu
                    }
                    contentItem: Item {
                        Yazi {
                            id: gosterYazisi
                            anchors.centerIn: parent
                            text: goster.acik ? "Gizle" : "Göster"
                            punto: 13
                            agirlik: 600
                            color: Tema.vurgu
                        }
                    }
                }
            }
            Yazi {
                objectName: "anahtarHatasi"
                Layout.fillWidth: true
                visible: text.length > 0
                text: SunumKurulumu.hata.length > 0 ? SunumKurulumu.hata
                      : anahtar.bicimHatasi ? "Bu bir sunum anahtarına benzemiyor. Baştan sona eksiksiz kopyalandığından emin ol."
                      : ""
                punto: 14
                satirAraligi: 1.45
                wrapMode: Text.Wrap
                color: Tema.hata
                Accessible.role: Accessible.AlertMessage
            }
            Dugme {
                objectName: "anahtarKaydetDugmesi"
                Layout.fillWidth: true
                Layout.topMargin: 4
                text: SunumKurulumu.mesgul ? "Kaydediliyor…" : "Kaydet"
                yukseklik: 48
                punto: 15
                agirlik: 600
                kapali: !anahtar.gecerli || SunumKurulumu.mesgul
                onClicked: anahtar.gonder()
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                IkinciDugme {
                    objectName: "dosyayaDonDugmesi"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    text: "Bağlantı dosyasını değiştir"
                    yukseklik: 44
                    punto: 14
                    onClicked: ekran.adim = 0
                }
                IkinciDugme {
                    objectName: "yenidenOkuDugmesi"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    visible: !SunumKurulumu.anahtarVar && SunumKurulumu.hata.length > 0
                    text: "Yeniden dene"
                    yukseklik: 44
                    punto: 14
                    onClicked: SunumKurulumu.anahtariOku()
                }
                IkinciDugme {
                    objectName: "anahtarKalsinDugmesi"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    visible: ekran.duzenleme && SunumKurulumu.anahtarVar
                    text: "Şimdiki anahtar kalsın"
                    yukseklik: 44
                    punto: 14
                    onClicked: ekran.bitir()
                }
            }
        }
    }
}
