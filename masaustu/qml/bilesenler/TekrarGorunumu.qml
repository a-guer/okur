import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kelime kartları (Kelimeler ekranının Tekrar sekmesi; tasarım docs/superpowers/specs/2026-12-26-kelime-kartlari-design.md).
// Ortada tek kart (en çok 720): kâğıtta `TEKRAR KARTI` (yeni kelimede `· YENİ`), sağında `Bu kelimeyi sorma`; kelime 44 px
// baslikFont; kitapta geçtiği cümle (kelime boyalı) ve kaynağı, sağdaki kartın alıntı biçimiyle. `Manayı göster`den sonra
// kartın altında cam panelde sözlüğün metni (Lügat panelinin satırları, SozlukSatiri). Düğmeler içeriğin hemen altında; içerik
// sığmazsa pencerenin altında sabit durur ve içerik onların üstünde kayar (mana açılınca görünecek kadar kendiliğinden kayar;
// alçak pencerede kart sıkışır). Pencerenin en altındaki pay bildirimindir: Geri al görünürken düğmeleri örtmez, o sırada
// yerindeki tuş ipucu gizlenir.
//
// Klavye: Boşluk/Enter manayı gösterir; 1 Tekrar sor, 2 Biliyorum (yalnız mana açıkken); ↑/↓, PageUp/PageDown kaydırır; Ctrl+Z
// geri alır. Basılı tutulan tuş yinelenmez. Yeni kart sağdan kayarak, mana alttan belirerek gelir (hareket azaltılmışsa hemen).
FocusScope {
    id: gorunum
    objectName: "tekrarGorunumu"

    required property TekrarDenetleyici tekrar
    property bool kaydetmiyor: false
    // Kaydetmeyen kipte açıklamayı gösterip false döndürür.
    property var yazabilir: () => true
    property real yan: 28
    signal basildi()          // kart yazıldı: Geri al bildirimi
    signal geriAlIstendi()
    signal kelimelereDonIstendi()
    signal maddeAcIstendi(string site, string maddeId)   // büyük pencerede; kapanınca odaklan()

    readonly property bool cevap: tekrar.durum === TekrarDenetleyici.Cevap
    readonly property bool kartVar: cevap || tekrar.durum === TekrarDenetleyici.Soru
    readonly property real genislik: Math.min(720, width - 2 * yan)
    readonly property int gecis: Yardimci.hareketAzalt ? 0 : 200
    readonly property real bildirimPayi: 84
    readonly property bool alcak: height < 640

    function goster() {
        if (tekrar.durum === TekrarDenetleyici.Soru)
            tekrar.goster()
    }
    function bas(dugme) {
        if (!kartVar || (dugme !== TekrarDenetleyici.Sorma && !cevap) || !yazabilir())
            return
        if (tekrar.bas(dugme))
            basildi()
        odaklan()
    }
    // Düğme gizlenince odağı yitmesin: tuşlar hep çalışır.
    function odaklan() { kap.forceActiveFocus() }

    property int gorulenKart: 0
    Connections {
        target: gorunum.tekrar
        function onDegisti() {
            if (gorunum.gorulenKart === gorunum.tekrar.kartNo)
                return
            gorunum.gorulenKart = gorunum.tekrar.kartNo
            kaydirma.basaDon()
            if (gorunum.visible)
                kartGelisi.restart()
        }
    }

    Item {
        id: kap
        objectName: "tekrarKabi"
        anchors.fill: parent
        focus: true

        Keys.onPressed: (olay) => {
            const goster = olay.key === Qt.Key_Space || olay.key === Qt.Key_Return || olay.key === Qt.Key_Enter
            if (olay.matches(StandardKey.Undo)) {
                if (!olay.isAutoRepeat && gorunum.tekrar.geriAlinabilir)
                    gorunum.geriAlIstendi()
            } else if (olay.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) {
                return
            } else if (goster || olay.key === Qt.Key_1 || olay.key === Qt.Key_2) {
                if (!olay.isAutoRepeat) {
                    if (goster)
                        gorunum.goster()
                    else
                        gorunum.bas(olay.key === Qt.Key_1 ? TekrarDenetleyici.TekrarSor : TekrarDenetleyici.Biliyorum)
                }
            } else if (olay.key === Qt.Key_Down || olay.key === Qt.Key_Up) {
                kaydirma.kaydir(olay.key === Qt.Key_Down ? 60 : -60)
            } else if (olay.key === Qt.Key_PageDown || olay.key === Qt.Key_PageUp) {
                kaydirma.kaydir((olay.key === Qt.Key_PageDown ? 0.9 : -0.9) * kaydirma.height)
            } else {
                return
            }
            olay.accepted = true
        }

        // ---- Kart ve mana ----
        Flickable {
            id: kaydirma
            objectName: "tekrarKaydirma"
            readonly property real golgePayi: 44   // kart gölgesi kırpılmasın
            readonly property real enAlt: Math.max(-topMargin, contentHeight + bottomMargin - height)
            onEnAltChanged: Qt.callLater(manayaKay)   // mana açıldı ya da geldi ve yerleşti (yükseklikler çizimden önce kurulur)
            property bool elle: false   // okur kaydırdı: içerik değişince yeri oynamaz
            onMovementStarted: elle = true
            function kaydir(fark) {
                elle = true
                manayaKayma.stop()
                contentY = Math.max(-topMargin, Math.min(enAlt, contentY + fark))
            }
            function basaDon() {
                elle = false
                manayaKayma.stop()
                contentY = -topMargin
            }
            // Mana sığmıyorsa görünür alanın üst üçte birine dek yukarı alınır; kelime ve cümle elden geldiğince kalır.
            function manayaKay() {
                const hedef = Math.min(enAlt, icerik.y + manaPaneli.y - height * 0.35)
                if (!gorunum.cevap || elle || hedef <= contentY)
                    return
                manayaKayma.to = hedef
                manayaKayma.restart()
            }
            NumberAnimation { id: manayaKayma; target: kaydirma; property: "contentY"; duration: gorunum.gecis; easing.type: Easing.OutCubic }
            visible: gorunum.kartVar
            x: Math.round((parent.width - gorunum.genislik) / 2) - golgePayi
            width: gorunum.genislik + 2 * golgePayi
            height: Math.max(0, dugmeler.enAltY - 8)
            topMargin: 28
            bottomMargin: 12
            contentWidth: width
            contentHeight: icerik.y + icerik.height
            clip: contentHeight + topMargin + bottomMargin > height
            interactive: clip
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                id: cubuk
                policy: ScrollBar.AsNeeded
                contentItem: Rectangle {
                    implicitWidth: 6
                    radius: 3
                    color: Tema.soluk
                    opacity: cubuk.pressed ? 0.6 : cubuk.active ? 0.4 : 0
                    Behavior on opacity { NumberAnimation { duration: 200 } }
                }
            }

            Column {
                id: icerik
                objectName: "tekrarIcerigi"
                x: kaydirma.golgePayi
                // Yüksek pencerede kart biraz aşağıda durur; mana açılınca yeri değişmez.
                y: Math.round(Math.max(0, Math.min(44, (kap.height - 700) / 4)))
                width: gorunum.genislik
                spacing: 16
                transform: Translate { id: kartKaymasi }

                ParallelAnimation {
                    id: kartGelisi
                    NumberAnimation { target: icerik; property: "opacity"; from: 0; to: 1; duration: gorunum.gecis; easing.type: Easing.OutCubic }
                    NumberAnimation { target: kartKaymasi; property: "x"; from: 36; to: 0; duration: gorunum.gecis; easing.type: Easing.OutCubic }
                }

                KagitPanel {
                    id: kart
                    objectName: "soruKarti"
                    readonly property var veri: gorunum.tekrar.kart
                    readonly property real ic: (gorunum.alcak ? 20 : 28) + Tema.kalin
                    width: parent.width
                    height: kartKolonu.height + 2 * ic
                    Accessible.role: Accessible.Grouping
                    Accessible.name: "Tekrar kartı: " + (veri.baslik || "")

                    Column {
                        id: kartKolonu
                        x: kart.ic
                        y: kart.ic
                        width: parent.width - 2 * x
                        spacing: gorunum.alcak ? 8 : 14

                        Item {
                            width: parent.width
                            height: Math.max(etiket.height, sormaBaglantisi.height)
                            Yazi {
                                id: etiket
                                objectName: "soruEtiketi"
                                anchors.verticalCenter: parent.verticalCenter
                                text: kart.veri.yeni ? "TEKRAR KARTI · YENİ" : "TEKRAR KARTI"
                                punto: 12
                                agirlik: 700
                                harfAraligi: 0.08
                                color: Tema.vurgu
                                Accessible.role: Accessible.StaticText
                                Accessible.name: kart.veri.yeni ? "Yeni kelime" : "Tekrar kartı"
                            }
                            AbstractButton {
                                id: sormaBaglantisi
                                objectName: "sormaDugmesi"
                                anchors.right: parent.right
                                anchors.rightMargin: -8
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Bu kelimeyi sorma"
                                opacity: gorunum.kaydetmiyor ? 0.5 : 1
                                focusPolicy: Qt.TabFocus
                                hoverEnabled: true
                                padding: 8
                                topPadding: 6
                                bottomPadding: 6
                                Accessible.name: text
                                contentItem: Yazi {
                                    text: sormaBaglantisi.text
                                    punto: 13
                                    color: sormaBaglantisi.hovered || sormaBaglantisi.visualFocus ? Tema.vurgu : Tema.kagitSoluk
                                }
                                background: Rectangle {
                                    radius: Tema.yaricap
                                    color: "transparent"
                                    border.width: 2
                                    border.color: Tema.vurgu
                                    visible: sormaBaglantisi.visualFocus
                                    antialiasing: true
                                }
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                onClicked: gorunum.bas(TekrarDenetleyici.Sorma)
                            }
                        }
                        Yazi {
                            objectName: "soruKelimesi"
                            width: parent.width
                            text: kart.veri.baslik || ""
                            baslik: true
                            punto: gorunum.alcak ? 34 : 44
                            wrapMode: Text.Wrap
                            color: Tema.kagitYazi
                            Accessible.role: Accessible.Heading
                            Accessible.name: text
                        }
                        Item {
                            width: parent.width
                            height: cumleKolonu.height + 24
                            visible: cumle.text.length > 0
                            Rectangle {
                                width: 3
                                height: parent.height
                                color: Tema.vurgu
                            }
                            Column {
                                id: cumleKolonu
                                x: 3 + 14
                                y: 12
                                width: parent.width - x
                                spacing: 8
                                Item {
                                    width: parent.width
                                    height: cumle.height
                                    FontMetrics { id: cumleOlcusu; font: cumle.font }
                                    // Kelimenin boyası, yazının altında (cümle düz metindir; etiket yorumlanmaz).
                                    Repeater {
                                        model: cumle.width > 0 && kart.veri.kelime
                                               ? Yardimci.metinAraliklari(cumle.text, cumle.font, cumle.width, false, cumle.cssSatir,
                                                                          kart.veri.once.length, kart.veri.kelime.length)
                                               : []
                                        Rectangle {
                                            required property var modelData
                                            objectName: "kelimeBoyasi"
                                            x: cumle.leftPadding + modelData.x - 3
                                            // Satırın yeri Yazi'den: metinAraliklari'nın tabanı sabit satır yüksekliğinde alta yaslıdır.
                                            y: Math.round(cumle.topPadding + modelData.satir * cumle.cssSatir) - 1
                                            width: modelData.genislik + 6
                                            height: Math.ceil(cumleOlcusu.ascent + cumleOlcusu.descent) + 2
                                            radius: 4
                                            color: Tema.boya
                                            antialiasing: true
                                        }
                                    }
                                    Yazi {
                                        id: cumle
                                        objectName: "soruCumlesi"
                                        width: parent.width
                                        text: (kart.veri.once || "") + (kart.veri.kelime || "") + (kart.veri.sonra || "")
                                        govde: true
                                        punto: 18
                                        satirAraligi: 1.6
                                        wrapMode: Text.Wrap
                                        color: Tema.kagitYazi
                                        Accessible.role: Accessible.StaticText
                                        Accessible.name: "Kitapta geçtiği yer: " + text
                                    }
                                }
                                Yazi {
                                    objectName: "soruKaynagi"
                                    width: parent.width
                                    text: kart.veri.kaynak || ""   // geç gelir: satırı baştan ayrılır, kart zıplamaz
                                    punto: 12
                                    satirAraligi: 1.5
                                    color: Tema.kagitSoluk
                                    elide: Text.ElideRight
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: text
                                }
                            }
                        }
                    }
                }

                CamPanel {
                    id: manaPaneli
                    objectName: "manaPaneli"
                    readonly property int durum: gorunum.tekrar.manaDurumu
                    readonly property real ic: 16 + Tema.kalin
                    width: parent.width
                    height: manaKolonu.height + 2 * ic
                    visible: gorunum.cevap
                    onVisibleChanged: if (visible) manaGelisi.restart()
                    Accessible.role: Accessible.Grouping
                    Accessible.name: "Mana"
                    Accessible.description: {
                        const l = []
                        for (const s of gorunum.tekrar.mana)
                            l.push(s.etiket + ": " + (s.anlamlar.length > 0 ? s.anlamlar.join(" ") : s.metin))
                        if (manaIletisi.visible)
                            l.push(manaIletisi.text)
                        return l.join(" ")
                    }
                    transform: Translate { id: manaKaymasi }
                    ParallelAnimation {
                        id: manaGelisi
                        NumberAnimation { target: manaPaneli; property: "opacity"; from: 0; to: 1; duration: gorunum.gecis; easing.type: Easing.OutCubic }
                        NumberAnimation { target: manaKaymasi; property: "y"; from: 16; to: 0; duration: gorunum.gecis; easing.type: Easing.OutCubic }
                    }

                    Column {
                        id: manaKolonu
                        x: manaPaneli.ic
                        y: manaPaneli.ic
                        width: parent.width - 2 * x
                        spacing: 12

                        Repeater {
                            model: gorunum.tekrar.mana
                            SozlukSatiri {
                                required property var modelData
                                width: manaKolonu.width
                                veri: modelData
                                tiklanir: modelData.maddeId !== undefined   // yalnız "… maddesinin içinde geçiyor"
                                onTiklandi: gorunum.maddeAcIstendi(modelData.site, modelData.maddeId)
                            }
                        }
                        Item {
                            width: parent.width
                            height: Math.max(manaIletisi.height, yenidenDugmesi.visible ? yenidenDugmesi.height : 0)
                            visible: manaPaneli.durum !== TekrarDenetleyici.ManaHazir
                            Yazi {
                                id: manaIletisi
                                objectName: "manaIletisi"
                                visible: manaPaneli.durum !== TekrarDenetleyici.ManaHazir
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - (yenidenDugmesi.visible ? yenidenDugmesi.width + 12 : 0)
                                text: manaPaneli.durum === TekrarDenetleyici.ManaYukleniyor ? "Aranıyor…"
                                      : manaPaneli.durum === TekrarDenetleyici.ManaYok ? "Mana için bağlantı gerekiyor"
                                      : manaPaneli.durum === TekrarDenetleyici.ManaEksik ? "Öbür sözlüğün manası için bağlantı gerekiyor"
                                      : "Bu kelimenin manası sözlükte bulunamadı"
                                punto: 15
                                satirAraligi: 1.4
                                wrapMode: Text.Wrap
                                color: Tema.soluk
                            }
                            IkinciDugme {
                                id: yenidenDugmesi
                                objectName: "manaYenidenDene"
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                visible: manaPaneli.durum === TekrarDenetleyici.ManaYok || manaPaneli.durum === TekrarDenetleyici.ManaEksik
                                text: "Yeniden dene"
                                yukseklik: 36
                                focusPolicy: Qt.TabFocus
                                onClicked: { gorunum.tekrar.yenidenDene(); gorunum.odaklan() }
                            }
                        }
                    }
                }
            }
        }
        KenarSolmasi { hedef: kaydirma }

        // ---- Düğmeler ----
        Item {
            id: dugmeler
            objectName: "tekrarDugmeleri"
            readonly property real enAltY: parent.height - 48 - gorunum.bildirimPayi
            visible: gorunum.kartVar
            x: Math.round((parent.width - width) / 2)
            y: Math.min(enAltY, Math.round(kaydirma.topMargin + icerik.y + icerik.height + 20))
            width: gorunum.genislik
            height: 48 + 10 + ipucu.height

            Dugme {
                objectName: "manayiGoster"
                visible: !gorunum.cevap
                width: parent.width
                yukseklik: 48
                punto: 15
                agirlik: 700
                text: "Manayı göster"
                focusPolicy: Qt.TabFocus
                onClicked: { gorunum.goster(); gorunum.odaklan() }
            }
            IkinciDugme {
                objectName: "tekrarSorDugmesi"
                visible: gorunum.cevap
                opacity: gorunum.kaydetmiyor ? 0.5 : 1
                width: (parent.width - 12) / 2
                yukseklik: 48
                punto: 15
                text: "Tekrar sor"
                focusPolicy: Qt.TabFocus
                Accessible.description: "Bugün yeniden sorulur"
                onClicked: gorunum.bas(TekrarDenetleyici.TekrarSor)
            }
            Dugme {
                objectName: "biliyorumDugmesi"
                visible: gorunum.cevap
                opacity: gorunum.kaydetmiyor ? 0.5 : 1
                anchors.right: parent.right
                width: (parent.width - 12) / 2
                yukseklik: 48
                punto: 15
                agirlik: 700
                text: "Biliyorum"
                focusPolicy: Qt.TabFocus
                Accessible.description: "Birkaç gün sonra sorulur"
                onClicked: gorunum.bas(TekrarDenetleyici.Biliyorum)
            }
            Yazi {
                id: ipucu
                objectName: "tekrarIpucu"
                y: 48 + 10
                visible: !(Bildirim.acik && dugmeler.y + y + height > gorunum.height - gorunum.bildirimPayi)
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: gorunum.cevap ? "1 tekrar sor  ·  2 biliyorum" : "Boşluk manayı gösterir"
                punto: 12
                color: Tema.soluk
                Accessible.ignored: true
            }
        }

        // ---- Bitti / hiç kart yok ----
        KagitPanel {
            id: durumKarti
            objectName: "tekrarDurumKarti"
            readonly property bool bitti: gorunum.tekrar.durum === TekrarDenetleyici.Bitti
            visible: bitti || gorunum.tekrar.durum === TekrarDenetleyici.Bos
            onVisibleChanged: if (visible) durumGelisi.restart()
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(28, Math.round((parent.height - height) * 0.4))
            width: Math.min(480, gorunum.genislik)
            height: durumKolonu.height + 2 * (36 + Tema.kalin)
            NumberAnimation { id: durumGelisi; target: durumKarti; property: "opacity"; from: 0; to: 1; duration: gorunum.gecis; easing.type: Easing.OutCubic }
            Accessible.role: Accessible.Grouping
            Accessible.name: durumBasligi.text + ". " + durumMetni.text

            Column {
                id: durumKolonu
                x: 36 + Tema.kalin
                y: x
                width: parent.width - 2 * x
                spacing: 14

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 60
                    height: 60
                    radius: 30
                    color: Tema.boya
                    antialiasing: true
                    Simge {
                        anchors.centerIn: parent
                        ad: durumKarti.bitti ? "tamam" : "defter"
                        boyut: 28
                        renk: Tema.vurgu
                    }
                }
                Yazi {
                    id: durumBasligi
                    objectName: "tekrarDurumBasligi"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: durumKarti.bitti ? "Bugünlük bitti" : "Henüz kart yok"
                    baslik: true
                    punto: 28
                    wrapMode: Text.Wrap
                    color: Tema.kagitYazi
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Yazi {
                    id: durumMetni
                    objectName: "tekrarDurumMetni"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: !durumKarti.bitti ? "Kitapta bir kelimeye bastıkça kartların burada birikir."
                          : gorunum.tekrar.yarin > 0 ? "Yarın " + gorunum.tekrar.yarin + " kart sorulacak."
                                                     : "Yarın sorulacak kart yok."
                    punto: 15
                    satirAraligi: 1.5
                    wrapMode: Text.Wrap
                    color: Tema.kagitSoluk
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
                Item {
                    width: parent.width
                    height: donDugmesi.height + 6
                    visible: durumKarti.bitti
                    IkinciDugme {
                        id: donDugmesi
                        objectName: "kelimelerimeDon"
                        y: 6
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Kelimelerim"
                        yatayBosluk: 20
                        punto: 14
                        focusPolicy: Qt.TabFocus
                        Accessible.description: "Kelime listesine döner"
                        onClicked: gorunum.kelimelereDonIstendi()
                    }
                }
            }
        }
    }
}
