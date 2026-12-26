import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Notlar ekranının not düzenleyicisi (Görev 9; okuma ekranında not Defter'de yazılır): pencerenin ortasında 460 px CamPanel,
// iç boşluk 20, aralık 12; başlık `Not` 18 px baslikFont; alıntı (“…”) 14 px gövde yazısı soluk, en çok 3 satır; yazı alanı
// Defter'inkiyle aynı NotAlani (düz metin biçimi: "# " başlık, "- " madde, `**kalın**`; satır başında `/` biçim menüsü,
// Ctrl+B / Ctrl+I), en az 140 px, yazı uzadıkça 300 px'e dek büyür, sonra kayar; sağa dayalı `Vazgeç` (IkinciDugme) +
// `Kaydet` (Dugme 700). Arkası koyulaşır.
//   - Var olan not (`anahtar`, metin Defter'deki biçimli hâli: DefterModeli.notDurumu): Kaydet `kaydet(metin, anahtar)`; okuma
//     ekranı onu Defter'in yazım yoluyla kaydeder. Bütün yazısı silinirse alanın altında "Bu not silinsin mi?" (Evet / Hayır,
//     §7.3): Evet `silinsin(anahtar)`, Hayır yazıyı geri getirir; boşken Kaydet kapalı.
//   - Yeni not (anahtar boş ya da notsuz vurgu): boşken kaydedilmez.
//   - Salt okunur not (Okur'un gösteremediği biçim, `saltOkunur`): biçimiyle gösterilir, açıklaması altında; Kaydet yok,
//     Vazgeç "Kapat" olur.
// Esc ya da Vazgeç kapatır (dışarı basmak yazılanı yitirmesin diye kapatmaz); Ctrl+Enter kaydeder; Sekme alan → Vazgeç →
// Kaydet arasında gezer (metne sekme yazılmaz). Renkler uygulama temasından (Notlar ekranı okuma kâğıdı değil).
// Kaydedilmemiş not taslağıyla açılınca (`ac(..., taslaklaAcildi = true)`, yalnız yeni notta; kitap ekleme A2 Görev 9 eşliği)
// solda kırmızı "Taslağı at" (TASLAGI_AT): alanı boşaltır, yerine "Taslak atıldı." + "Geri al" çıkar, odak alana döner, ekran
// okuyucuya duyurulur. Taslak hemen silinir (`taslakAtildi`; uygulama düzenleyici açıkken kapansa da atılmış kalır); Geri al
// metni geri koyar, taslağı geri yazar (`taslakGeriAlindi`). Android NoteInputSheet ile aynı. Altyapıdır: birleşmeden
// (kitap-k5 → anytype) beri hiçbir ekran bu kipi açmaz (Notlar `ac`'i taslaksız çağırır); önceki sürümün taslağı Defter'in
// başındaki kartta gösterilir, atılır (DefterPaneli, birleşme k5 I-1).
Popup {
    id: duzenleyici
    objectName: "notDuzenleyici"

    property string alinti
    property string anahtar
    property string ilkMetin   // açılırken var olan not (düzenleme metni)
    property bool saltOkunur: false
    // Yeni not: işaret yok ya da işaretin notu yok (notsuz vurguya "Not ekle"); boşken kaydedilmez.
    readonly property bool yeni: anahtar.length === 0 || ilkMetin.trim().length === 0
    readonly property bool bos: alan.yazi.trim().length === 0
    readonly property bool kaydedilir: !saltOkunur && !bos && (yeni || alan.yazi !== ilkMetin)
    // Tek cihazda açık (§5.5): düzenleyici açıkken oturum kaydetmeyen kipe düşerse yazılan metin yitmesin: pencere
    // açık kalır, Kaydet engellenir ve nedeni yanında yazar (kaydetmeye dönünce yeniden kaydedilebilir).
    readonly property bool kaydetmiyor: !AnytypeVekili.kaydediyor
    readonly property alias alan: alan
    readonly property var metinler: KitapVekili.metinler
    property bool taslakla: false   // kaydedilmemiş not taslağıyla açıldı: "Taslağı at" görünür
    property bool atildi: false     // "Taslağı at" basıldı; Geri al'a dek atilanMetin saklanır
    property string atilanMetin
    // NotAlani'nin uygulama temasındaki paleti (okuma paletinin adlarıyla).
    readonly property var palet: ({ yuzey: Tema.yuzey, ic: Tema.icYuzey, cizgi: Tema.cizgi, vurgu: Tema.vurgu, soluk: Tema.soluk,
                                    govde: Tema.murekkep, murekkep: Tema.murekkep, vurguCizgisi: Tema.vurguCizgisi,
                                    yumusakVurgu: Tema.yumusakVurgu })

    signal kaydet(string metin, string anahtar)
    signal silinsin(string anahtar)
    // "Taslağı at" basıldı: çağıran taslağı hemen siler. Geri al: çağıran [metin]'i yeniden taslak yazar.
    signal taslakAtildi()
    signal taslakGeriAlindi(string metin)

    function ac(yeniAlinti, metin, yeniAnahtar, salt, taslaklaAcildi) {
        alinti = yeniAlinti || ""
        anahtar = yeniAnahtar || ""
        ilkMetin = metin || ""
        saltOkunur = salt === true
        taslakla = taslaklaAcildi === true && anahtar.length === 0 && !saltOkunur
        atildi = false
        atilanMetin = ""
        alan.dolduydu = false
        alan.soruGorunur = false
        alan.metin = ilkMetin
        alan.metniAl()
        if (ilkMetin.trim().length > 0)
            alan.dolduydu = true
        open()
        alan.odakla(false)
    }
    function kaydetVeKapat() {
        if (kaydedilir && !kaydetmiyor) {
            kaydet(alan.yazi, anahtar)
            close()
        }
    }
    function taslagiAt() {
        atilanMetin = alan.yazi
        alan.metin = ""
        alan.metniAl()
        atildi = true
        taslakAtildi()
        alan.odakla(false)
        atildiSatiri.Accessible.announce(metinler.TASLAK_ATILDI)
    }
    function geriAl() {
        taslakGeriAlindi(atilanMetin)
        alan.metin = atilanMetin
        alan.metniAl()
        atildi = false
        atilanMetin = ""
        alan.odakla(false)
    }
    onClosed: {
        atildi = false
        atilanMetin = ""
    }

    // Düz yazılı düğme (Taslağı at, Geri al): 40 px satır yüksekliği, üstüne gelince altı çizili, Tab'la odak halkası.
    component MetinDugmesi: AbstractButton {
        id: md
        property color renk: Tema.vurgu
        implicitHeight: 40
        implicitWidth: mdYazi.implicitWidth + 12
        leftPadding: 6
        rightPadding: 6
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        Accessible.role: Accessible.Button
        Accessible.name: text
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        contentItem: Yazi {
            id: mdYazi
            text: md.text
            punto: 14
            agirlik: 600
            color: md.renk
            font.underline: md.hovered
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Tema.yaricap
            color: md.down ? Qt.alpha(md.renk, 0.12) : "transparent"
            border.width: md.visualFocus ? 2 : 0
            border.color: Tema.vurgu
        }
    }

    parent: Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(460, parent ? parent.width - 32 : 460)
    padding: 20 + Tema.kalin
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140; easing.type: Easing.OutCubic }
        NumberAnimation { property: "scale"; from: 0.98; to: 1; duration: 140; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    Overlay.modal: Rectangle {
        color: Tema.koyu ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(18 / 255, 28 / 255, 58 / 255, 0.22)
    }

    background: CamPanel {}

    contentItem: Column {
        spacing: 12
        Accessible.role: Accessible.Dialog
        Accessible.name: "Not"

        Yazi {
            objectName: "notBasligi"
            width: parent.width
            text: "Not"
            baslik: true
            punto: 18
            Accessible.role: Accessible.Heading
        }
        Yazi {
            objectName: "notAlintisi"
            width: parent.width
            visible: duzenleyici.alinti.length > 0
            // Soldan sağa satır (LRM) ve yalıtılmış alıntı (FSI … PDI): Arapça alıntıda tırnaklar doğru uçlarda.
            // Kod noktasıyla kurulur: qmlcachegen'in ürettiği C++'ta çıplak yön karakterleri -Wbidi-chars hatası verir.
            text: String.fromCharCode(0x200E, 0x201C, 0x2068) + duzenleyici.alinti + String.fromCharCode(0x2069, 0x201D)
            govde: true
            punto: 14
            satirAraligi: 1.5
            color: Tema.soluk
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Flickable {
            id: kaydirma
            objectName: "notAlani"
            width: parent.width
            height: Math.min(300, Math.max(140, alan.height))
            contentWidth: width
            contentHeight: alan.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            ScrollIndicator.vertical: ScrollIndicator { visible: kaydirma.interactive }
            function gorunurKil(k) {
                const r = alan.mapToItem(kaydirma.contentItem, k.x, k.y, k.width, k.height)
                if (r.y < contentY)
                    contentY = Math.max(0, r.y - 8)
                else if (r.y + r.height > contentY + height)
                    contentY = Math.min(contentHeight - height, r.y + r.height - height + 8)
            }
            NotAlani {
                id: alan
                objectName: "notMetni"
                width: kaydirma.width
                enAzYukseklik: 140
                palet: duzenleyici.palet
                saltOkunur: duzenleyici.saltOkunur
                // Taslakla açılan yeni not (kaydı yok): boşalınca (Taslağı at) silme sorulmaz, boşken "Notunu yaz" der.
                devam: duzenleyici.taslakla
                taslak: duzenleyici.taslakla
                kaydetmiyor: false   // kaydetmiyorken de yazılır: Kaydet beklenir (açıklaması aşağıda)
                erisimAdi: "Not"
                onImlecOynadi: (k) => kaydirma.gorunurKil(k)
                onSilinsin: {
                    // Kaydetmeyen kipte silinmez: pencere açık kalır, nedeni söylenir (düzeltme turu 1, Mi-3).
                    if (duzenleyici.kaydetmiyor) {
                        Bildirim.goster(AnytypeVekili.kaydetmiyorMetni(), 4000)
                        return
                    }
                    duzenleyici.silinsin(duzenleyici.anahtar)
                    duzenleyici.close()
                }
                onVazgecildi: {
                    alan.metniAl()   // yazı geri gelir
                    alan.odakla(false)
                }
                onOdakBirakildi: duzenleyici.close()   // Esc
                Keys.onPressed: (olay) => {
                    if ((olay.key === Qt.Key_Return || olay.key === Qt.Key_Enter) && (olay.modifiers & Qt.ControlModifier)) {
                        duzenleyici.kaydetVeKapat()
                        olay.accepted = true
                    }
                }
            }
        }
        Yazi {
            objectName: "notKaydetmiyorAciklamasi"
            width: parent.width
            visible: duzenleyici.kaydetmiyor && !duzenleyici.saltOkunur
            text: AnytypeVekili.kaydetmiyorMetni(AnytypeVekili.oturumDurumu, AnytypeVekili.baskaCihazAdi) + " Notun burada duruyor; kaydetmeye dönünce Kaydet çalışır; uygulamayı kapatırsan yitirilir."
            punto: 13
            wrapMode: Text.Wrap
            color: Tema.vurgu
        }
        Item {
            width: parent.width
            height: 40
            // Sekme sırası öğe sırasıdır: alan → Taslağı at / Geri al (görünürse) → Vazgeç → Kaydet.
            MetinDugmesi {
                id: atDugmesi
                objectName: "notTaslagiAt"
                anchors.left: parent.left
                anchors.leftMargin: -6   // yazı alanın sol kenarıyla hizalı
                anchors.verticalCenter: parent.verticalCenter
                visible: duzenleyici.taslakla && !duzenleyici.atildi
                text: duzenleyici.metinler.TASLAGI_AT || ""
                renk: Tema.hata
                onClicked: duzenleyici.taslagiAt()
            }
            Row {
                id: atildiSatiri
                objectName: "notTaslakAtildi"
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                visible: duzenleyici.atildi
                spacing: 2
                Accessible.role: Accessible.StaticText
                Accessible.name: duzenleyici.metinler.TASLAK_ATILDI || ""
                Yazi {
                    objectName: "notTaslakAtildiMetni"
                    anchors.verticalCenter: parent.verticalCenter
                    text: duzenleyici.metinler.TASLAK_ATILDI || ""
                    punto: 14
                    color: Tema.soluk
                }
                MetinDugmesi {
                    id: geriAlDugmesi
                    objectName: "notTaslakGeriAl"
                    anchors.verticalCenter: parent.verticalCenter
                    text: duzenleyici.metinler.GERI_AL || ""
                    onClicked: duzenleyici.geriAl()
                }
            }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                IkinciDugme {
                    id: vazgecDugmesi
                    objectName: "notVazgec"
                    text: duzenleyici.saltOkunur ? "Kapat" : "Vazgeç"
                    punto: 14
                    focusPolicy: Qt.TabFocus
                    onClicked: duzenleyici.close()
                }
                Dugme {
                    id: kaydetDugmesi
                    objectName: "notKaydet"
                    visible: !duzenleyici.saltOkunur
                    text: "Kaydet"
                    punto: 14
                    agirlik: 700
                    focusPolicy: Qt.TabFocus
                    kapali: !duzenleyici.kaydedilir || duzenleyici.kaydetmiyor
                    onClicked: duzenleyici.kaydetVeKapat()
                }
            }
        }
    }
}
