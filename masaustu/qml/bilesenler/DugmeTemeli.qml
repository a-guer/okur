import QtQuick
import QtQuick.Controls.Basic

// Dugme (birincil) ve IkinciDugme ortak gövdesi. Tuvalde:
//   dugme:  background vurgu; color vurguYazi; border kalin solid vurgu; border-radius yaricap; box-shadow golge
//   dugme2: background yuzey; color murekkep; border kalin solid cizgi; border-radius yaricap (gölgesiz)
// Boyutlar kullanıldığı yerdeki gibi verilir (ör. height 40, padding 0 14px, font-size 13px). Yalnız simgeli
// düğme (metin boş) tuvaldeki gibi 44 px genişliktedir. `kapali`: tıklanamaz ve soluk (opaklık 0.5); bir
// SolukOge içindeki düğme ise görünüşü değişmeden yalnız devre dışı kalır. `palet`: renk rolleri (yuzey, murekkep,
// soluk, cizgi, vurgu, vurguYazi) varsayılan uygulama temasından; okuyucu kâğıdı üstündeki düğme o yüzeyin paletini
// verir (Tema.okuyucu; ör. Bağlantı taslağının Vazgeç/Tamam'ı), iki palet karışmaz.
Button {
    id: dugme

    property bool birincil: true
    property real yukseklik: 40
    property real yatayBosluk: 14
    property real punto: 13
    property int agirlik: 400
    property string simge: ""
    property real simgeBoyu: 18
    property bool kapali: false
    // Birincil düğmenin dolgu/kenar rengi (varsayılan vurgu; ör. sunucudaki veriyi silen eylemde Tema.hata — yazı
    // vurguYazi kalır: açıkta beyaz / #B42318, koyuda #0B1020 / #FF9C8F, ikisi de ≥ 4.5 kontrast).
    property var palet: Tema
    property color renk: palet.vurgu
    // İkincil düğmede yıkıcı seçenek (M-5; ör. "Yine de çık"): yazı ve kenar Tema.hata (yüzey üstünde ≥ 4.5 kontrast). Okuyucu
    // paletinde hata rengi yok: uyarı düğmesi uygulama yüzeyinde kullanılır.
    property bool uyari: false
    readonly property color yaziRengi: birincil ? palet.vurguYazi : uyari ? Tema.hata : palet.murekkep
    readonly property color dolguRengi: birincil ? renk : palet.yuzey
    readonly property color kenarRengi: birincil ? renk : uyari ? Tema.hata : palet.cizgi
    readonly property color odakRengi: palet.vurgu
    // Simgenin çizgi ve dolgu rengi (varsayılan yazı rengi, dolgusuz; ör. yer imi varken Tema.vurgu ve dolu).
    property color simgeRengi: yaziRengi
    property color simgeDolgusu: "transparent"
    // İş sürerken simge döner (ör. "esitle" ile meşgul düğme).
    property bool simgeDonuyor: false
    // Meşgul (kapali ile birlikte): basılamaz ama soluklaşmaz; ikincil düğmede yazı ve simge soluk renkte (okunur,
    // "kapalı" değil "sürüyor" gibi görünür).
    property bool mesgul: false
    readonly property bool solukYazi: mesgul && !birincil

    enabled: !kapali
    opacity: kapali && !mesgul ? 0.5 : 1
    implicitHeight: yukseklik
    implicitWidth: text.length > 0 ? implicitContentWidth + leftPadding + rightPadding : 44
    leftPadding: text.length > 0 ? yatayBosluk : 0
    rightPadding: text.length > 0 ? yatayBosluk : 0
    topPadding: 0
    bottomPadding: 0
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.name: text

    contentItem: Item {
        implicitWidth: satir.implicitWidth
        implicitHeight: satir.implicitHeight
        Row {
            id: satir
            anchors.centerIn: parent
            spacing: 8
            Simge {
                id: dugmeSimgesi
                anchors.verticalCenter: parent.verticalCenter
                visible: dugme.simge.length > 0
                ad: dugme.simge
                boyut: dugme.simgeBoyu
                renk: dugme.solukYazi ? dugme.palet.soluk : dugme.simgeRengi
                dolgu: dugme.simgeDolgusu
                RotationAnimator on rotation {
                    running: dugme.simgeDonuyor && dugmeSimgesi.visible
                    from: 0
                    to: 360
                    duration: 1100
                    loops: Animation.Infinite
                    onRunningChanged: if (!running) dugmeSimgesi.rotation = 0
                }
            }
            Yazi {
                anchors.verticalCenter: parent.verticalCenter
                visible: dugme.text.length > 0
                text: dugme.text
                color: dugme.solukYazi ? dugme.palet.soluk : dugme.yaziRengi
                punto: dugme.punto
                agirlik: dugme.agirlik
            }
        }
    }

    background: Item {
        implicitHeight: dugme.yukseklik
        KartGolgesi {
            anchors.fill: parent
            visible: dugme.birincil
        }
        Rectangle {
            anchors.fill: parent
            radius: Tema.yaricap
            color: dugme.dolguRengi
            antialiasing: true
        }
        Rectangle {   // basma/üstüne gelme geri bildirimi (tuvalde yok; ince tutulur)
            anchors.fill: parent
            radius: Tema.yaricap
            color: dugme.yaziRengi
            opacity: dugme.down ? 0.12 : dugme.hovered ? 0.06 : 0
            antialiasing: true
        }
        Rectangle {
            anchors.fill: parent
            radius: Tema.yaricap
            color: "transparent"
            border.width: Tema.kalin
            border.color: dugme.kenarRengi
            antialiasing: true
        }
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -3
            radius: Tema.yaricap + 3
            color: "transparent"
            border.width: 2
            border.color: dugme.odakRengi
            visible: dugme.visualFocus
            antialiasing: true
        }
    }
}
