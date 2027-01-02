import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Seçim çubuğu ve vurgu menüsü (tuvaldeki EkranNotlar `arac` araç çubuğu): zemin Tema.murekkep, yazı Tema.zemin, köşe
// yaricap, gölge 0 10 24 rgba(0,0,0,.25), iç boşluk 6, aralık 4; düğmeler 36 px, 0/12 iç boşluk, 13 px, saydam
// (üstüne gelince ince Tema.zemin örtü, köşe yaricap). Seçimin (hedef) 12 px üstünde ortalanır; sığmazsa altında;
// kâğıdın (alan) içinde kırpılır. Ekranın (Okuma) üstünde bir öğedir; sayfa koordinatları ekranınkine çevrilmiş verilir.
//   kip "secim":  Vurgula · Not al · Lügat · Kopyala (tasarım §5.2; Not al eski "Not ekle"nin ve "Deftere yaz"ın yerinde:
//                 Defter açılır, seçim boyanmaz); Lügat seçimin dokunuşu boşsa edilgin. Vurgula tek basıştır (§7.10, Görev
//                 9b): renk kendiliğinden (sayfanın kullanılmayan ilk rengi, IsaretDenetleyici.vurgula()), çubuk kapanır.
//   kip "isaret": çizilen işarete basınca (Android'de yok; plan Karar 4; §7.10): not işareti (defter simgesi; vurgunun
//                 notu varsa dolu) → Defter'de vurgunun notu, imleç sonda; bölüm notu değilse paletin 6 rengi (20 px,
//                 1 px kenar: zemin %30, aralık 8; mevcut yuva 2 px Tema.zemin halkalı) → renkDegistir; Lügat; Kopyala;
//                 Sil. Menü açılırken işaretin (çözülmüş) aralığı genişletmeden seçilir: Lügat ve Kopyala onunla çalışır.
//   kip "silSorusu": notlu vurguda Sil önce sorar: "Bu vurgunun notu da silinecek. Silinsin mi?" Evet (siler) / Hayır
//                 (menüye döner).
// Kapanınca seçim temizlenir. Düğmeler odak almaz (klavye okuyucuda kalır: Esc, Ctrl+C); açıkken okuma ekranı tuşları
// `tus`a verir: menüde N not, 1–6 renk, Delete sil; soruda E evet, Enter/Esc/H hayır (Enter vazgeçer). Soru açılınca ekran
// okuyucuya duyurulur. Okuma ekranında V, gösterilen sayfanın vurgularında sırayla gezip menüyü açar.
Item {
    id: cubuk
    objectName: "secimCubugu"

    required property IsaretDenetleyici isaretci
    property var hedef: null   // seçimin/işaretin sınırı (rect, ebeveyn koordinatı)
    property rect alan: Qt.rect(0, 0, parent ? parent.width : 0, parent ? parent.height : 0)   // kâğıt
    property string kip: "secim"
    property string isaretAnahtari: ""
    property var bilgi: ({})   // isaretci.isaret(isaretAnahtari)
    property bool lugatVar: false
    property bool acik: false
    // Açıkken geçici olarak görünmez (not düzenleyici üstteyken: karartmanın altında soluk bir levha kalmasın).
    property bool gizli: false
    // Tek cihazda açık (§5.5): kaydetmeyen kipte Vurgula, renk noktaları, Not al ve Sil soluktur; basınca
    // kaydetmiyorIstendi gelir (açıklamayı okuma ekranı gösterir). Lügat ve Kopyala etkilenmez.
    property bool kaydetmiyor: false
    readonly property OkuyucuDenetleyici okuyucu: isaretci.okuyucu
    readonly property bool notlu: (kip === "isaret" || kip === "silSorusu") && bilgi.not !== undefined
                                  && bilgi.not.trim().length > 0
    // Renklerin ekran okuyucu adları (yuva sırasıyla; renk tek bilgi taşıyıcı değil: ad da söylenir). Tek kaynak: okuyucu
    // paleti (IsaretRenkleri VURGU_RENK_ADLARI).
    readonly property var renkAdlari: Tema.okuyucu.vurguAdlari
    // Ekran okuyucuya son duyurulan (sınamalar okur): soru açılınca ve vurgu klavyeyle seçilince.
    property string sonDuyuru: ""
    function duyur(metin) {
        sonDuyuru = metin
        cubuk.Accessible.announce(metin)
    }

    signal lugatIstendi()
    signal notIstendi(string anahtar)
    signal kaydetmiyorIstendi()

    function ac(yeniKip, sinir, anahtar) {
        kip = yeniKip
        isaretAnahtari = anahtar || ""
        bilgi = isaretAnahtari.length > 0 ? isaretci.isaret(isaretAnahtari) : {}
        if (kip === "isaret" && bilgi.anahtar !== undefined)
            okuyucu.secimAyarla(bilgi.bolum, bilgi.bas, bilgi.son, false)   // tam işaretin aralığı (genişlemez)
        hedef = sinir
        lugatVar = okuyucu.secimDokunusu().kelime !== undefined
        acik = true
    }
    function kapat() {
        acik = false
        if (okuyucu)
            okuyucu.secimTemizle()
    }
    function renkSecildi(yuva) {
        if (kaydetmiyor) {
            kaydetmiyorIstendi()
            return
        }
        isaretci.renkDegistir(isaretAnahtari, yuva)
        kapat()
    }
    function vurgula() {
        if (kaydetmiyor) {
            kaydetmiyorIstendi()
            return
        }
        isaretci.vurgula()   // renk kendiliğinden (§7.10)
        kapat()
    }
    function notaGit() {
        if (kaydetmiyor)
            kaydetmiyorIstendi()
        else
            notIstendi(kip === "secim" ? "" : isaretAnahtari)
    }
    // Sil: notlu vurguda önce sorar (§7.10). Karar kaydın şimdiki hâliyle verilir: menü açıkken eşitleme not getirmiş olabilir.
    function silIstendi() {
        if (kaydetmiyor) {
            kaydetmiyorIstendi()
            return
        }
        bilgi = isaretci.isaret(isaretAnahtari)
        if (notlu && kip === "isaret") {
            kip = "silSorusu"
            // Düğmeler odak almaz: soru ekran okuyucuya duyurulur (m5).
            duyur("Bu vurgunun notu da silinecek. Silinsin mi? Evet için E, vazgeçmek için Enter ya da Esc.")
            return
        }
        isaretci.sil(isaretAnahtari)
        kapat()
    }
    function silmeyiOnayla(evet) {
        if (evet) {
            isaretci.sil(isaretAnahtari)
            kapat()
        } else {
            kip = "isaret"
        }
    }
    // Okuma ekranından gelen tuş (çubuk açıkken): işlendiyse true.
    function tus(k) {
        if (!acik)
            return false
        if (kip === "silSorusu") {
            if (k === Qt.Key_E) {
                silmeyiOnayla(true)
                return true
            }
            // Enter varsayılan olarak vazgeçer (yıkıcı seçenek yalnız açık E ile, m5).
            if (k === Qt.Key_Escape || k === Qt.Key_H || k === Qt.Key_Return || k === Qt.Key_Enter) {
                silmeyiOnayla(false)
                return true
            }
            return false
        }
        if (kip !== "isaret")
            return false
        if (k === Qt.Key_N) {
            notaGit()
            return true
        }
        if (k === Qt.Key_Delete || k === Qt.Key_Backspace) {
            silIstendi()
            return true
        }
        if (k >= Qt.Key_1 && k <= Qt.Key_6 && noktalar.visible) {
            renkSecildi(k - Qt.Key_1)
            return true
        }
        return false
    }

    readonly property real hedefOrtaX: hedef ? hedef.x + hedef.width / 2 : 0
    readonly property real ustY: hedef ? hedef.y - 12 - height : 0
    readonly property real altY: hedef ? hedef.y + hedef.height + 12 : 0
    x: Math.round(Math.max(alan.x + 8, Math.min(hedefOrtaX - width / 2, alan.x + alan.width - width - 8)))
    y: Math.round(ustY >= alan.y + 8 ? ustY : Math.max(alan.y + 8, Math.min(altY, alan.y + alan.height - height - 8)))
    width: icerik.width + 12
    height: 36 + 12

    readonly property bool gorunur: acik && !gizli
    opacity: gorunur ? 1 : 0
    visible: gorunur || opacity > 0
    Behavior on opacity { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
    transform: Translate {
        y: cubuk.gorunur ? 0 : 4
        Behavior on y { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
    }

    Accessible.role: Accessible.ToolBar
    Accessible.name: kip === "silSorusu" ? "Vurguyu silme sorusu" : kip === "isaret" ? "Vurgu" : "Seçim araçları"

    Golge {
        anchors.fill: parent
        yaricap: Tema.yaricap
        renk: Qt.rgba(0, 0, 0, 0.25)
        oteleme: 10
        bulanik: 24
    }
    Rectangle {
        objectName: "cubukZemini"
        anchors.fill: parent
        radius: Tema.yaricap
        color: Tema.murekkep
        antialiasing: true
    }
    // Çubuğun boş yerine basmak ve tekerlek alttaki sayfaya geçmez.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: (olay) => olay.accepted = true
    }

    component AracDugmesi: Button {
        id: dugme
        property real punto: 13
        property bool kapali: false
        property bool soluk: false   // basılabilir ama soluk (kaydetmeyen kip: basınca açıklama)
        readonly property color yaziRengi: Tema.zemin
        enabled: !kapali && cubuk.gorunur
        opacity: kapali ? 0.4 : soluk ? 0.5 : 1
        height: 36
        implicitHeight: 36
        implicitWidth: implicitContentWidth + leftPadding + rightPadding
        leftPadding: 12
        rightPadding: 12
        topPadding: 0
        bottomPadding: 0
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        Accessible.name: text
        contentItem: Item {
            implicitWidth: yazi.implicitWidth
            implicitHeight: yazi.implicitHeight
            Yazi {
                id: yazi
                anchors.centerIn: parent
                text: dugme.text
                punto: dugme.punto
                color: dugme.yaziRengi
            }
        }
        background: Rectangle {
            radius: Tema.yaricap
            color: Tema.zemin
            opacity: dugme.down ? 0.2 : dugme.hovered ? 0.1 : 0
            antialiasing: true
        }
    }

    Row {
        id: icerik
        objectName: "cubukIcerigi"
        x: 6
        y: 6
        height: 36
        spacing: 4

        // Not işareti (vurgu menüsünün başında, §7.10): vurgunun notu varsa dolu defter, yoksa çizgi defter. Basınca Defter
        // vurgunun notunda açılır, imleç notun sonunda.
        AbstractButton {
            id: notIsareti
            objectName: "cubukNotIsareti"
            visible: cubuk.kip === "isaret"
            enabled: cubuk.gorunur
            width: 40
            height: 36
            focusPolicy: Qt.NoFocus
            hoverEnabled: true
            opacity: cubuk.kaydetmiyor ? 0.5 : 1
            readonly property bool dolu: cubuk.notlu
            Accessible.role: Accessible.Button
            Accessible.name: dolu ? "Vurgunun notu" : "Vurguya not yaz"
            Accessible.description: "Defter'de aç (N)"
            Accessible.onPressAction: cubuk.notaGit()
            onClicked: cubuk.notaGit()
            background: Rectangle {
                radius: Tema.yaricap
                color: Tema.zemin
                opacity: notIsareti.down ? 0.2 : notIsareti.hovered ? 0.1 : 0
                antialiasing: true
            }
            contentItem: Item {
                Simge {
                    objectName: "cubukNotIsaretiSimgesi"
                    anchors.centerIn: parent
                    ad: "defter"
                    boyut: 18
                    kalinlik: 1.8
                    renk: Tema.zemin
                    dolgu: notIsareti.dolu ? Tema.zemin : "transparent"
                }
                Simge {   // dolu defterin sırtı ve satırları çubuğun renginde: dolu da defter gibi okunur
                    anchors.centerIn: parent
                    visible: notIsareti.dolu
                    yol: "M9.5 4.5v15M12.5 8h4M12.5 11.5h4"
                    boyut: 18
                    kalinlik: 1.6
                    renk: Tema.murekkep
                }
            }
        }

        Rectangle {   // not işaretiyle renkler arası ince ayraç
            visible: notIsareti.visible && noktalar.visible
            anchors.verticalCenter: parent.verticalCenter
            width: Tema.kalin
            height: 20
            color: Tema.zemin
            opacity: 0.25
        }

        // Renk noktaları (20 px, aralık 8; basma alanı 28 × 36).
        Row {
            id: noktalar
            objectName: "renkNoktalari"
            visible: cubuk.kip === "isaret" && cubuk.bilgi.tur !== "section"
            height: 36
            leftPadding: 10
            rightPadding: 10
            spacing: 8
            Repeater {
                model: cubuk.isaretci.palet
                delegate: Item {
                    id: nokta
                    required property int index
                    required property string modelData
                    readonly property bool secili: cubuk.kip === "isaret" && cubuk.bilgi.yuva === index
                    property alias color: daire.color
                    property alias halka: halkaOgesi
                    property alias kenar: daire.border
                    objectName: "renkNoktasi" + index
                    opacity: cubuk.kaydetmiyor ? 0.45 : 1
                    width: 20
                    height: 36
                    Accessible.role: Accessible.Button
                    Accessible.name: cubuk.renkAdlari[index] + (secili ? ", seçili" : "")
                    Accessible.description: "Vurgunun rengi (" + (index + 1) + ")"
                    Accessible.onPressAction: cubuk.renkSecildi(index)
                    Rectangle {
                        id: halkaOgesi
                        anchors.centerIn: parent
                        width: 28
                        height: 28
                        radius: 14
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.zemin
                        visible: nokta.secili
                        antialiasing: true
                    }
                    Rectangle {
                        id: daire
                        anchors.centerIn: parent
                        width: 20
                        height: 20
                        radius: 10
                        color: nokta.modelData
                        // Soluk renkler açık (koyu temada) çubukta da seçilsin: çubuğun yazı rengi (zemin), %30. Tema.cizgi
                        // iki temada da beyaz: koyu temanın açık çubuğunda görünmezdi.
                        // Kenar: yuvanın doygun tonu, çubuğun zeminine (Tema.murekkep) göre: aydınlık temanın koyu çubuğunda
                        // açık ton, karanlık temanın açık çubuğunda koyu ton; kahve ile gri gibi yakın soluk renkler de ayrılır
                        // (m8; dal denetimi M1).
                        border.width: 2
                        border.color: Tema.okuyucu.koyu ? Tema.okuyucu.vurguKenarlariKoyu[nokta.index]
                                                        : Tema.okuyucu.vurguKenarlariAcik[nokta.index]
                        scale: fare.containsMouse ? 1.12 : 1
                        Behavior on scale { NumberAnimation { duration: 100 } }
                        antialiasing: true
                    }
                    MouseArea {
                        id: fare
                        x: -4
                        width: 28
                        height: 36
                        hoverEnabled: true
                        enabled: cubuk.acik
                        cursorShape: Qt.PointingHandCursor
                        onClicked: cubuk.renkSecildi(nokta.index)
                    }
                }
            }
        }

        Rectangle {   // noktalarla düğmeler arası ince ayraç (vurgu menüsü)
            visible: noktalar.visible && dugmeler.visible
            anchors.verticalCenter: parent.verticalCenter
            width: Tema.kalin
            height: 20
            color: Tema.zemin
            opacity: 0.25
        }

        Row {
            id: dugmeler
            objectName: "cubukDugmeleri"
            visible: cubuk.kip === "secim" || cubuk.kip === "isaret"
            spacing: 4
            AracDugmesi {
                objectName: "cubukVurgula"
                text: "Vurgula"
                visible: cubuk.kip === "secim"
                soluk: cubuk.kaydetmiyor
                Accessible.description: "Sayfanın sıradaki rengiyle vurgular"
                onClicked: cubuk.vurgula()
            }
            AracDugmesi {
                objectName: "cubukNot"
                text: "Not al"
                visible: cubuk.kip === "secim"
                soluk: cubuk.kaydetmiyor
                onClicked: cubuk.notaGit()
            }
            AracDugmesi {
                objectName: "cubukLugat"
                text: "Lügat"
                kapali: !cubuk.lugatVar
                onClicked: cubuk.lugatIstendi()
            }
            AracDugmesi {
                objectName: "cubukKopyala"
                text: "Kopyala"
                onClicked: {
                    cubuk.isaretci.kopyala()
                    cubuk.kapat()
                }
            }
            AracDugmesi {
                objectName: "cubukSil"
                text: "Sil"
                visible: cubuk.kip === "isaret"
                soluk: cubuk.kaydetmiyor
                Accessible.description: cubuk.notlu ? "Vurguyu ve notunu siler; önce sorar" : "Vurguyu siler"
                onClicked: cubuk.silIstendi()
            }
        }

        // Notlu vurguyu silme sorusu (§7.10).
        Row {
            id: soru
            objectName: "cubukSilSorusu"
            visible: cubuk.kip === "silSorusu"
            height: 36
            spacing: 4
            Yazi {
                objectName: "cubukSilSorusuMetni"
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: 12
                rightPadding: 8
                text: "Bu vurgunun notu da silinecek. Silinsin mi?"
                punto: 13
                color: Tema.zemin
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            AracDugmesi {
                objectName: "cubukSilEvet"
                text: "Evet"
                Accessible.name: "Evet, vurguyu ve notunu sil"
                onClicked: cubuk.silmeyiOnayla(true)
            }
            AracDugmesi {
                objectName: "cubukSilHayir"
                text: "Hayır"
                Accessible.name: "Hayır, kalsın"
                onClicked: cubuk.silmeyiOnayla(false)
            }
        }
    }
}
