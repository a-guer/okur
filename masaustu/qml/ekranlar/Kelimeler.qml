import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kelimeler (tuvaldeki EkranKelimeler): üst çubuk (iç boşluk 16 28, aralık 16): `Kelimeler` (28 px baslikFont),
// sekmeler (36 px, iç boşluk 0 14, 14 px, aralık 6; seçili Dugme 700, öbürleri IkinciDugme): `TDV Listesi · N`,
// `Kelimelerim · N`, `Tekrar · N` (bugün sorulacak kelime kartları: TekrarGorunumu; liste, sağ sütun ve arama gizlenir); sağda
// `Ara` alanı (flex 0 1 280 + iç boşluk 12 + kenar = 306 × 42; dar pencerede sekmelere yer verip daralır). Altta (iç boşluk 24 28, aralık 24): solda liste paneli (cam;
// flex 999 1 520, sayfanın altına dek): `Sırala:` satırı (12 18, 13 px, aralık 12; seçili 700 vurgu, öbürleri
// soluk; alt kenar), satırlar (14 18; başlık 18 px baslikFont, tanım 14 px soluk tek satır, alt 12 px soluk, üstte
// 2; alt kenar; seçili satır boya). Sağda (flex 1 1 360, en çok 460, aralık 16): kâğıt kart (iç boşluk 28, aralık 14:
// `TEKRAR KARTI` 12 px 700 .08em vurgu; seçili kelime 44 px baslikFont; tanım gövde yazısı 17 px satır 1.6; ilk
// bakışın alıntısı (sol kenar 3 px vurgu, 12 14, 15 px satır 1.5) ve kaynağı (12 px kagitSoluk, üstte 6);
// `Tekrar sor` / `Biliyorum` 44 px: seçili sözcüğün kartına Tekrar sekmesindeki kural (kapatılmışsa yerlerinde `Yeniden sor`); altında ne zaman sorulacağı) ve altında cam panel (16 20, aralık 8).
// Tuvalden sapmalar (raporda): üst çubukta solda geri düğmesi (Arama ekranındaki gibi; tuvalde ekrandan dönüş yok);
// alttaki panelde tuvaldeki "Satıra uzun bas" (dokunmatik ipucu) yerine `Kelime notu` ve notlar (her not düzenlenebilir
// alan + `Sil`, `Not ekle`) ve seçili TDV satırında `Listeden çıkar`; liste ve sağ sütun kendi içinde kayar.
// Anytype (Aşama 2 Görev 9, K30; Android Karar 6): Anytype'ta düz metinle gösterilemeyen not (AnytypeVekili.
// kelimeNotuSaltOkunur) salt okunurdur: alan düzenlenmez, Sil yok, altında "Bu not Anytype'ta düzenlenmiş; orada düzenle".
// Yazarken salt okunura dönerse (düzeltme 1, I1) yazılmamış metin hemen yazılır (Görev 7: Anytype'ta notun altına ayrı
// sürüm; kaydetmeyen kipte bellekte bekler) ve bildirim söyler. Not alanı odak aldığından beri değişmediyse yazılmaz:
// odaktayken uzaktan gelen değişiklik eski metinle ezilmez, odak bırakılınca alan güncel notu gösterir.
//
// Davranış: tek tık seçer; çift tık ya da Enter büyük pencereyi açar (sayılmaz: Kelimeler'den açılış saymaz); sağ tık
// TDV satırında `Listeden çıkar` menüsü; ↑/↓ seçimi gezer; arama 300 ms sonra süzer (KelimelerModeli). Esc geri döner.
FocusScope {
    id: ekran
    objectName: "kelimelerEkrani"

    readonly property alias model: kelimeler
    readonly property alias buyukPencere: buyukPencereOgesi

    // Tuval ölçüleri (1440'ta sağ sütun 360.5, liste 999.5).
    readonly property real yan: 28
    readonly property real aralik: 24
    readonly property real sagGenislik: Math.min(460, 360 + Math.max(0, width - 2 * yan - 520 - 360 - aralik) / 1000)
    readonly property real sagX: width - yan - sagGenislik

    focus: true

    // Tekrar sekmesi açık (model bölümü TDV Listesi ya da Kelimelerim'de kalır).
    property bool tekrarAcik: false
    onTekrarAcikChanged: sureyiAyarla()
    readonly property alias tekrar: tekrarDenetleyicisi
    // bolum: 0 TDV Listesi, 1 Kelimelerim, 2 Tekrar.
    function bolumAc(bolum) {
        liste.forceActiveFocus()   // açık not alanı önce kendi kelimesine yazılır
        tekrarAcik = bolum === 2
        if (tekrarAcik)
            tekrarGorunumu.odaklan()
        else
            kelimeler.bolum = bolum
    }
    // Kart yazıldı: bildirimde ne zaman sorulacağı ve Geri al (Ctrl+Z).
    function basisiBildir() { Bildirim.goster(tekrarDenetleyicisi.basisMetni(), 6000, "Geri al", ekran.tekrarGeriAl) }
    function tekrarGeriAl() {
        if (!yazabilir())
            return
        if (tekrarDenetleyicisi.geriAl())
            Bildirim.eylemiKapat()
        else
            Bildirim.goster("Kart başka bir cihazda değişti; geri alınamadı.", 4000)
    }
    // Okuma süreleri: Tekrar'dayken arkadaki listenin kartına bakılmıyor.
    property bool ustte: true
    function sureyiAyarla() { kelimeler.ustteAyarla(ustte && !tekrarAcik) }

    function geri() { Gezgin.geri() }
    // Tek cihazda açık (§5.5): kaydetmeyen kipte kelime notu yazılmaz/silinmez, kelime listeden çıkarılmaz (veri kapısı
    // zaten yazmaz; yazılmış sanılan metin sessizce yitmesin diye düğmeler soluktur, alanlar salt okunur ve basınca
    // açıklama gösterilir).
    readonly property bool kaydetmiyor: !AnytypeVekili.kaydediyor
    function yazabilir() {
        if (AnytypeVekili.kaydediyor)
            return true
        Bildirim.goster(AnytypeVekili.kaydetmiyorMetni(), 4000)
        return false
    }
    // Kaydetmeyen kipte yazılamayan metin yitmez: KelimeTaslaklari'nda (Okur'un yerel deposunda kalıcı) tutulur, alanda
    // görünür; kaydetmeye dönünce (bu ekran kapalı da olsa) KelimeTaslaklari bir kez yazar (Görev 9 düzeltme 2).
    readonly property string bekletmeMetni: " Notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır."
    // Dar denetim I-a: düzenlenen not başka cihazda silinmiş ve kelimesinin kaydı da yok / not yazılamadı (yeniden denenecek).
    readonly property string silinenNotMetni: "Bu not ve kelimesi başka bir cihazda silinmiş. Yazdığın metin bu bilgisayarda saklanıyor; Yazılamayan notlar'dan kopyalayabilirsin."
    readonly property string yazilamadiMetni: "Notun şu an yazılamadı; bu bilgisayarda saklanıyor, yeniden denenecek."
    readonly property string saltOkunurMetni: "Bu not Anytype'ta düzenlenmiş; orada düzenle"
    readonly property string saltOkunurYazildiMetni: "Bu not Anytype'ta düzenlenmiş. Yazdığın metin kaydedildi; Anytype'ta notun altında ayrı bir sürüm olarak durur."
    // Salt okunur kelime notlarının kümesi değişince satırlar yeniden sorar (AnytypeVekili.kelimeNotlariDegisti).
    property int saltOkunurSurumu: 0
    Connections {
        target: AnytypeVekili
        function onKelimeNotlariDegisti() { ++ekran.saltOkunurSurumu }
    }
    // taban: alanın düzenleme başında gösterdiği metin; kayit: notun kayıtlı metni (bekleyen düzenleme yazılırken not arada
    // değişmişse üstüne yazılmaz, yeni not olur); sozcuk: notun kendi sözcüğü (not arada silindiyse metin ona yeni not olur;
    // sözcüğün kaydı da yoksa taslak olarak kalır, "Yazılamayan notlar"da görünür; dar denetim I-a).
    function notYaz(anahtar, metin, taban, kayit, sozcuk) {
        // Notun sözcüğü: özetteki (not hâlâ varsa) ya da satırın taşıdığı (not arada silindiyse; dal sonu m-g).
        const notSozcugu = SozlukVekili.notBilgisi(anahtar).sozcuk || sozcuk || ""
        if (AnytypeVekili.kaydediyor) {
            KelimeTaslaklari.duzenlemeSil(anahtar)
            if (!kelimeler.notKaydet(anahtar, metin, kayit, sozcuk || "")) {
                // m-h: notSozcugu boşsa (satır sözcük taşımıyor ve not özette yok; seciliNotlar hep sözcük verdiği için
                // ulaşılmaz) metin "" anahtarlı taslak olur: yitmez, Yazılamayan notlar'da "Bilinmeyen kelime" diye görünür.
                KelimeTaslaklari.taslakKoy(notSozcugu, metin, "")
                Bildirim.goster(KelimeTaslaklari.kayitYok(notSozcugu) ? silinenNotMetni : yazilamadiMetni, 6000)
            }
        } else {
            const birlesti = KelimeTaslaklari.duzenlemeKoy(anahtar, metin, notSozcugu, taban, kayit)
            Bildirim.goster(birlesti ? KelimeTaslaklari.birlestiMetni
                                     : AnytypeVekili.kaydetmiyorMetni() + bekletmeMetni, 4000)
        }
    }
    // Alanda gösterilecek metin: yazılamamış düzenleme varsa o, yoksa kayıtlı metin.
    function notMetni(anahtar, metin) {
        const d = KelimeTaslaklari.duzenlemeler
        return anahtar in d ? d[anahtar] : metin
    }
    // Bekleyen taslak KelimeTaslaklari'nca yazıldı: açık taslak ikinci kez yazılmasın diye kapanır.
    Connections {
        target: KelimeTaslaklari
        function onTaslaklarYazildi(sozcukler) {
            if (notPaneli.taslakAcik && sozcukler.indexOf(notPaneli.taslakSozcuk) >= 0)
                notPaneli.taslakKapat()
        }
        function onTaslaklarChanged() {
            if (ekran.kaydetmiyor)
                notPaneli.taslakGeriYukle()   // yerel depodan sonradan yüklendi
        }
    }
    // Ekrandan çıkarken (geri, yığının boşaltılması, pencerenin kapanması) odaktaki not alanlarının yazılmamış metni
    // ve açık taslak yazılır. Odak kaybı bunu çoğunlukla zaten yapar; ekran yok edilirken ya da pencere kapanırken
    // gelmeyebilir. Yazım eşit metinde etkisiz, taslak bir kez biter: iki yol birlikte çalışsa da çift yazım olmaz.
    function notlariYaz() { notPaneli.notlariYaz() }
    StackView.onRemoved: { notlariYaz(); Bildirim.eylemiKapat() }
    Connections {
        target: ekran.Window.window
        function onClosing() { ekran.notlariYaz() }
    }
    function ac(satir) {
        kelimeler.secili = satir
        kelimeler.satirAc(satir)
    }
    // Seçili satırın odak halkası yalnız klavyeyle gezinilince (fareyle seçimde çizilmez).
    property bool klavyeyle: false
    function sec(satir) {
        klavyeyle = false
        liste.forceActiveFocus()   // açık not alanı önce yazılır (seçili kayda)
        kelimeler.secili = satir
    }
    function kaydir(fark) {
        const yeni = Math.max(0, Math.min(liste.count - 1, kelimeler.secili + fark))
        klavyeyle = true
        if (liste.count > 0) {
            kelimeler.secili = yeni
            liste.positionViewAtIndex(yeni, ListView.Contain)
        }
    }
    // "Sözlükte" bölümünün ilk satırına geçer; sonuç yoksa false.
    function sozlugeIn() {
        const ilk = sozlukAramasi.sonuclar.length > 0 && liste.footerItem ? liste.footerItem.oneriler.satir(0) : null
        if (ilk)
            ilk.forceActiveFocus(Qt.TabFocusReason)
        return ilk !== null
    }
    function goster(oge) {
        const y = oge.mapToItem(liste.contentItem, 0, 0).y
        if (y < liste.contentY)
            liste.contentY = y
        else if (y + oge.height > liste.contentY + liste.height)
            liste.contentY = y + oge.height - liste.height
    }
    function menuAc(satir, oge, x, y) {
        sec(satir)
        if (kelimeler.bolum === 0)
            satirMenusu.popup(oge, x, y)
    }

    Keys.onEscapePressed: geri()
    StackView.onActivated: tekrarAcik ? tekrarGorunumu.odaklan() : liste.forceActiveFocus()
    // Okuma süreleri: seçilen satırın kartına bakmak maddeye bakmaktır; not yazarken işlemez.
    StackView.onActivating: { ustte = true; sureyiAyarla() }
    StackView.onDeactivating: { ustte = false; sureyiAyarla() }
    Component.onCompleted: {
        SureIzleyici.bolgeAyarla(kart, SureIzleyici.Sozluk)
        SureIzleyici.bolgeAyarla(notPaneli, SureIzleyici.Not)
        liste.forceActiveFocus()
        KelimeTaslaklari.hepsiniYaz(false)
    }

    KelimelerModeli {
        id: kelimeler
        onMaddeAcIstendi: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, false)
    }

    TekrarDenetleyici { id: tekrarDenetleyicisi }

    // Kutuya yazılan, kayıtlı kelimelerle birlikte sözlükte de aranır (listenin altındaki "Sözlükte" bölümü).
    SozlukAramasi {
        id: sozlukAramasi
        metin: ekran.tekrarAcik ? "" : ara.metin
    }

    // ---- Üst çubuk ----
    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 16
        yanBosluk: ekran.yan

        Item {
            width: parent.width
            height: ara.height

            Row {
                id: ustSol
                spacing: 16
                height: parent.height

                IkinciDugme {
                    id: geriDugmesi
                    objectName: "geriDugmesi"
                    anchors.verticalCenter: parent.verticalCenter
                    simge: "geri"
                    yukseklik: ara.height
                    width: ara.height
                    focusPolicy: Qt.TabFocus
                    Accessible.name: "Geri"
                    onClicked: ekran.geri()
                }

                Yazi {
                    objectName: "kelimelerBasligi"
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Kelimeler"
                    baslik: true
                    punto: 28
                    color: Tema.ustYazi
                    Accessible.role: Accessible.Heading
                }

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Accessible.role: Accessible.PageTabList
                    Accessible.name: "Bölüm"

                    Repeater {
                        model: [{ ad: "sekme_tdv", bolum: 0 }, { ad: "sekme_kelimelerim", bolum: 1 }, { ad: "sekme_tekrar", bolum: 2 }]
                        DugmeTemeli {
                            required property var modelData
                            objectName: modelData.ad
                            birincil: (ekran.tekrarAcik ? 2 : kelimeler.bolum) === modelData.bolum
                            text: modelData.bolum === 0 ? "TDV Listesi · " + kelimeler.tdvSayisi
                                  : modelData.bolum === 1 ? "Kelimelerim · " + kelimeler.kelimeSayisi
                                                          : "Tekrar · " + tekrarDenetleyicisi.bugun
                            yukseklik: 36
                            yatayBosluk: 14
                            punto: 14
                            agirlik: birincil ? 700 : 400
                            focusPolicy: Qt.TabFocus
                            Accessible.role: Accessible.PageTab
                            Accessible.selected: birincil
                            onClicked: ekran.bolumAc(modelData.bolum)
                        }
                    }
                }
            }

            AramaAlani {
                id: ara
                objectName: "kelimeAramasi"
                visible: !ekran.tekrarAcik
                x: parent.width - width
                width: Math.max(160, Math.min(280 + 2 * yatayBosluk + 2 * kenar, parent.width - ustSol.width - 16))
                yatayBosluk: 12
                yerTutucu: "Ara"
                ad: "Kelime ara"
                onMetinChanged: kelimeler.ara = metin
                Keys.onDownPressed: if (liste.count > 0 || !ekran.sozlugeIn()) liste.forceActiveFocus()
                Keys.onEscapePressed: {
                    if (metin.length > 0)
                        metin = ""
                    else
                        ekran.geri()
                }
            }
        }
    }

    // ---- Sol: liste paneli (flex 999 1 520px; satırlar sayfanın altına dek, kendi içinde kayar) ----
    CamPanel {
        id: listePaneli
        objectName: "listePaneli"
        visible: !ekran.tekrarAcik
        x: ekran.yan
        y: ust.height + ekran.aralik
        width: ekran.sagX - ekran.aralik - x
        height: ekran.height - y - ekran.aralik
        Accessible.role: Accessible.Grouping
        Accessible.name: kelimeler.bolum === 0 ? "TDV listesi" : "Kelimelerim"

        // Görev 9 düzeltme 3 (Y1): hiç yazılamayacak bekleyen kelime notları (sözlükte bulunamayan kelimenin notu, kaydı başka
        // cihazda silinmiş sözcüğün notu) panelin üstünde ince bir şeritte söylenir; `Göster` onları listeler (kopyala, sil).
        // Renk KaydetmeyenKipSeridi'ninki (vurgu üstüne zemin); üst köşeler panelin köşesine uyar.
        Item {
            id: yazilamayanSeridi
            objectName: "yazilamayanSeridi"
            readonly property int sayi: KelimeTaslaklari.yazilamayanSayisi
            x: Tema.kalin
            y: Tema.kalin
            width: parent.width - 2 * Tema.kalin
            height: visible ? Math.max(seritYazisi.height, gosterDugmesi.height) + 20 + Tema.kalin : 0
            visible: sayi > 0
            Accessible.role: Accessible.AlertMessage
            Accessible.name: seritYazisi.text

            Item {   // tek yarı saydam yüzey (üst üste binen iki dikdörtgen rengi koyulaştırırdı); alt köşeler kırpılarak düz
                anchors.fill: parent
                clip: true
                Rectangle {
                    width: parent.width
                    height: parent.height + radius
                    radius: Math.max(0, Tema.yaricap - Tema.kalin)
                    color: Qt.rgba(Tema.vurgu.r, Tema.vurgu.g, Tema.vurgu.b, Tema.koyu ? 0.16 : 0.09)
                    antialiasing: true
                }
            }
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: Tema.kalin
                color: Tema.cizgi
            }
            Simge {
                id: seritSimgesi
                x: 18
                y: (parent.height - Tema.kalin - height) / 2
                ad: "durumUnlem"
                boyut: 16
                renk: Tema.vurgu
            }
            Yazi {
                id: seritYazisi
                objectName: "yazilamayanSeritYazisi"
                x: seritSimgesi.x + seritSimgesi.width + 10
                y: (parent.height - Tema.kalin - height) / 2
                width: gosterDugmesi.x - x - 12
                text: yazilamayanSeridi.sayi + " kelime notu yazılamıyor; bu bilgisayarda saklanıyor."
                punto: 13
                agirlik: 500
                wrapMode: Text.Wrap
                color: Tema.murekkep
            }
            IkinciDugme {
                id: gosterDugmesi
                objectName: "yazilamayanGosterDugmesi"
                x: parent.width - width - 12
                y: (parent.height - Tema.kalin - height) / 2
                text: "Göster"
                yukseklik: 32
                punto: 13
                Accessible.name: "Yazılamayan notları göster"
                onClicked: yazilamayanPenceresi.open()
            }
        }

        Item {
            id: siraSatiri
            x: Tema.kalin
            y: yazilamayanSeridi.y + yazilamayanSeridi.height
            width: parent.width - 2 * Tema.kalin
            height: siralar.height + 24 + Tema.kalin

            Row {
                id: siralar
                objectName: "siralar"
                x: 18
                y: 12
                spacing: 12
                Yazi {
                    objectName: "siralaEtiketi"
                    text: "Sırala:"
                    punto: 13
                    color: Tema.soluk
                }
                Repeater {
                    model: 3
                    Yazi {
                        id: sira
                        required property int index
                        readonly property bool secili: kelimeler.siralama === index
                        objectName: "sira_" + index
                        text: index === 0 ? (kelimeler.bolum === 0 ? "Eklenme tarihi" : "Son bakış")
                              : index === 1 ? "Alfabe" : "En çok bakılan"
                        punto: 13
                        agirlik: secili ? 700 : 400
                        color: secili ? Tema.vurgu : siraFare.containsMouse ? Tema.murekkep : Tema.soluk
                        activeFocusOnTab: true
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: text
                        Accessible.checked: secili
                        Accessible.onPressAction: kelimeler.siralama = index
                        Keys.onReturnPressed: kelimeler.siralama = index
                        Keys.onEnterPressed: kelimeler.siralama = index
                        Keys.onSpacePressed: kelimeler.siralama = index
                        MouseArea {
                            id: siraFare
                            anchors.fill: parent
                            anchors.margins: -4
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: kelimeler.siralama = sira.index
                        }
                        Rectangle {   // klavye odağı
                            anchors.fill: parent
                            anchors.margins: -4
                            radius: 4
                            color: "transparent"
                            border.width: 2
                            border.color: Tema.vurgu
                            visible: sira.activeFocus
                        }
                    }
                }
            }
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: Tema.kalin
                color: Tema.cizgi
            }
        }

        ListView {
            id: liste
            objectName: "kelimeListesi"
            x: Tema.kalin
            y: siraSatiri.y + siraSatiri.height
            width: parent.width - 2 * Tema.kalin
            height: parent.height - y - Tema.kalin
            clip: true
            model: kelimeler
            // Önbellek tamponu yok (Kütüphane'deki gibi: Qt 6.8'de sıfırlanan modelde DelegateModel::cancel uyarısı).
            cacheBuffer: 0
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: false
            currentIndex: kelimeler.secili
            highlightFollowsCurrentItem: false
            bottomMargin: Tema.yaricap > 0 ? 8 : 0   // son satırın dolgusu yuvarlak köşeye taşmasın
            Accessible.role: Accessible.List
            Accessible.name: listePaneli.Accessible.name
            Keys.onUpPressed: ekran.kaydir(-1)
            Keys.onDownPressed: if (kelimeler.secili < count - 1 || !ekran.sozlugeIn()) ekran.kaydir(1)
            Keys.onReturnPressed: ekran.ac(kelimeler.secili)
            Keys.onEnterPressed: ekran.ac(kelimeler.secili)
            Keys.onMenuPressed: if (kelimeler.secili >= 0 && currentItem) ekran.menuAc(kelimeler.secili, currentItem, 18, 18)
            // Yeni sıra / bölüm baştan gösterilir.
            Connections {
                target: kelimeler
                function onModelReset() { liste.positionViewAtBeginning() }
            }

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

            // Kayıtlı kelimelerin altında, yazılan harflerle başlayan maddeler: kayıtta olmayan kelimeye de buradan bakılır.
            footer: Column {
                objectName: "sozlukteBolumu"
                width: liste.width
                visible: sozlukAramasi.durum !== "bos"
                height: visible ? implicitHeight : 0
                topPadding: liste.count === 0 ? bosMetin.height + 28 : 0
                readonly property alias oneriler: sozlukOnerileri
                Item {
                    width: parent.width
                    height: sozlukteBasligi.height + 26
                    Yazi {
                        id: sozlukteBasligi
                        objectName: "sozlukteBasligi"
                        x: 18
                        y: 18
                        text: "Sözlükte"
                        punto: 13
                        agirlik: 700
                        color: Tema.soluk
                        Accessible.role: Accessible.Heading
                    }
                }
                SozlukOnerileri {
                    id: sozlukOnerileri
                    width: parent.width
                    arama: sozlukAramasi
                    ayracli: true
                    onSecildi: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, true)
                    onUstundenCikildi: liste.count > 0 ? liste.forceActiveFocus() : ara.forceActiveFocus()
                    onOdaklandi: (satir) => ekran.goster(satir)
                }
            }

            delegate: Item {
                id: satir
                required property int index
                required property string baslik
                required property string tanim
                required property string alt
                readonly property bool secili: index === kelimeler.secili

                objectName: "satir"
                width: liste.width
                height: kolon.height + 28 + Tema.kalin
                Accessible.role: Accessible.ListItem
                Accessible.name: baslik + ", " + alt
                Accessible.selected: secili
                Accessible.onPressAction: ekran.ac(index)

                Rectangle {
                    anchors.fill: parent
                    color: satir.secili ? Tema.boya : Tema.murekkep
                    opacity: satir.secili ? 1 : satirFare.containsMouse ? 0.04 : 0
                }
                Column {
                    id: kolon
                    x: 18
                    y: 14
                    width: parent.width - 36
                    Yazi {
                        width: parent.width
                        text: satir.baslik
                        baslik: true
                        punto: 18
                        elide: Text.ElideRight
                    }
                    Yazi {
                        width: parent.width
                        visible: satir.tanim.length > 0
                        text: satir.tanim
                        punto: 14
                        color: Tema.soluk
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                    Item { width: 1; height: 2 }
                    Yazi {
                        width: parent.width
                        text: satir.alt
                        punto: 12
                        color: Tema.soluk
                        elide: Text.ElideRight
                    }
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: Tema.kalin
                    color: Tema.cizgi
                }
                MouseArea {
                    id: satirFare
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (fare) => ekran.sec(satir.index)
                    onClicked: (fare) => {
                        if (fare.button === Qt.RightButton)
                            ekran.menuAc(satir.index, satir, fare.x, fare.y)
                    }
                    onDoubleClicked: (fare) => {
                        if (fare.button === Qt.LeftButton)
                            ekran.ac(satir.index)
                    }
                }
                Rectangle {   // klavye odağı (liste odaktayken seçili satır)
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: 4
                    color: "transparent"
                    border.width: 2
                    border.color: Tema.vurgu
                    visible: satir.secili && liste.activeFocus && ekran.klavyeyle
                }
            }
        }
        KenarSolmasi { hedef: liste }

        Yazi {
            id: bosMetin
            objectName: "bosMetin"
            x: 18 + Tema.kalin
            y: liste.y + 14
            width: parent.width - 2 * x
            visible: liste.count === 0
            text: kelimeler.bosMetin
            punto: 15
            color: Tema.soluk
            wrapMode: Text.Wrap
        }
    }

    Menu {
        id: satirMenusu
        objectName: "satirMenusu"
        MenuItem {
            objectName: "menuListedenCikar"
            text: "Listeden çıkar"
            opacity: ekran.kaydetmiyor ? 0.5 : 1
            onTriggered: if (ekran.yazabilir()) kelimeler.listedenCikar(kelimeler.secili)
        }
    }

    // ---- Tekrar: kelime kartları ----
    TekrarGorunumu {
        id: tekrarGorunumu
        y: ust.height
        width: parent.width
        height: parent.height - y
        visible: ekran.tekrarAcik
        tekrar: tekrarDenetleyicisi
        kaydetmiyor: ekran.kaydetmiyor
        yazabilir: ekran.yazabilir
        yan: ekran.yan
        onBasildi: ekran.basisiBildir()
        onGeriAlIstendi: ekran.tekrarGeriAl()
        onKelimelereDonIstendi: ekran.bolumAc(1)
        onMaddeAcIstendi: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, false)
    }

    // ---- Sağ: tekrar kartı ve notlar (kendi içinde kayar; kart gölgeleri kırpılmasın diye kenarlara taşar) ----
    Flickable {
        id: sag
        objectName: "sagSutun"
        readonly property real pay: 44
        x: ekran.sagX - pay
        y: ust.height
        width: ekran.width - x
        height: ekran.height - y
        contentWidth: width
        contentHeight: sagKolon.height
        topMargin: ekran.aralik
        bottomMargin: ekran.aralik
        clip: contentHeight + topMargin + bottomMargin > height
        interactive: clip
        boundsBehavior: Flickable.StopAtBounds
        visible: kelimeler.secili >= 0 && !ekran.tekrarAcik
        ScrollBar.vertical: ScrollBar {
            id: sagKaydirma
            policy: ScrollBar.AsNeeded
            contentItem: Rectangle {
                implicitWidth: 6
                radius: 3
                color: Tema.soluk
                opacity: sagKaydirma.pressed ? 0.6 : sagKaydirma.active ? 0.4 : 0
            }
        }

        Column {
            id: sagKolon
            x: sag.pay
            width: ekran.sagGenislik
            spacing: 16

            KagitPanel {
                id: kart
                objectName: "tekrarKarti"
                readonly property var veri: kelimeler.seciliKart
                readonly property real ic: 28 + Tema.kalin
                width: parent.width
                height: kartKolonu.height + 2 * ic
                visible: sag.visible
                Accessible.role: Accessible.Grouping
                Accessible.name: "Tekrar kartı"

                Column {
                    id: kartKolonu
                    x: kart.ic
                    y: kart.ic
                    width: parent.width - 2 * x
                    spacing: 14

                    Yazi {
                        objectName: "kartEtiketi"
                        text: "TEKRAR KARTI"
                        punto: 12
                        agirlik: 700
                        harfAraligi: 0.08
                        color: Tema.vurgu
                        Accessible.name: "Tekrar kartı"
                    }
                    Yazi {
                        objectName: "kartBasligi"
                        width: parent.width
                        text: kart.veri.baslik || ""
                        baslik: true
                        punto: 44
                        wrapMode: Text.Wrap
                        color: Tema.kagitYazi
                        Accessible.role: Accessible.Heading
                    }
                    Yazi {
                        objectName: "kartTanimi"
                        width: parent.width
                        visible: text.length > 0
                        text: kart.veri.tanim || ""
                        govde: true
                        punto: 17
                        satirAraligi: 1.6
                        wrapMode: Text.Wrap
                        color: Tema.kagitYazi
                    }
                    Item {
                        width: parent.width
                        height: alintiKolonu.height + 24
                        visible: (kart.veri.alinti || "").length > 0
                        Rectangle {
                            width: 3
                            height: parent.height
                            color: Tema.vurgu
                        }
                        Column {
                            id: alintiKolonu
                            x: 3 + 14
                            y: 12
                            width: parent.width - x - 14
                            spacing: 6
                            Yazi {
                                objectName: "kartAlintisi"
                                width: parent.width
                                text: kart.veri.alinti || ""
                                punto: 15
                                satirAraligi: 1.5
                                wrapMode: Text.Wrap
                                color: Tema.kagitYazi
                            }
                            Yazi {
                                objectName: "kartKaynagi"
                                width: parent.width
                                visible: text.length > 0
                                text: kart.veri.kaynak || ""
                                punto: 12
                                satirAraligi: 1.5   // blockquote'un line-height'ı (tuval)
                                color: Tema.kagitSoluk
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Row {
                        id: kartDugmeleri
                        spacing: 8
                        readonly property real dugmeGenisligi: (kartKolonu.width - spacing) / 2
                        // surum: kayıt ya da gün değişince yeniden sorulur.
                        readonly property var bilgi: tekrarDenetleyicisi.surum >= 0
                                                     ? tekrarDenetleyicisi.sozcukBilgisi(kelimeler.seciliSozcuk) : ({})
                        function bas(dugme) {
                            if (ekran.yazabilir() && tekrarDenetleyicisi.sozcugeBas(kelimeler.seciliSozcuk, dugme))
                                ekran.basisiBildir()
                        }
                        // Kapatılmış kelimede öbür ikisinin yerinde durur.
                        IkinciDugme {
                            objectName: "kartYenidenSor"
                            text: "Yeniden sor"
                            width: kartKolonu.width
                            yukseklik: 44
                            punto: 14
                            visible: kartDugmeleri.bilgi.kapali === true
                            opacity: ekran.kaydetmiyor ? 0.5 : 1
                            focusPolicy: Qt.TabFocus
                            Accessible.description: "Kelimenin kartı kaldığı yerden yine sorulur"
                            onClicked: kartDugmeleri.bas(TekrarDenetleyici.YenidenSor)
                        }
                        IkinciDugme {
                            objectName: "kartTekrarSor"
                            visible: kartDugmeleri.bilgi.kapali !== true
                            text: "Tekrar sor"
                            width: kartDugmeleri.dugmeGenisligi
                            yukseklik: 44
                            punto: 14
                            kapali: !kartDugmeleri.bilgi.kartVar
                            opacity: kapali || ekran.kaydetmiyor ? 0.5 : 1
                            focusPolicy: Qt.TabFocus
                            onClicked: kartDugmeleri.bas(TekrarDenetleyici.TekrarSor)
                        }
                        Dugme {
                            objectName: "kartBiliyorum"
                            visible: kartDugmeleri.bilgi.kapali !== true
                            text: "Biliyorum"
                            width: kartDugmeleri.dugmeGenisligi
                            yukseklik: 44
                            punto: 14
                            agirlik: 700
                            kapali: !kartDugmeleri.bilgi.kartVar
                            opacity: kapali || ekran.kaydetmiyor ? 0.5 : 1
                            focusPolicy: Qt.TabFocus
                            onClicked: kartDugmeleri.bas(TekrarDenetleyici.Biliyorum)
                        }
                    }
                    Yazi {
                        objectName: "kartTekrarBilgisi"
                        width: parent.width
                        visible: text.length > 0
                        text: kartDugmeleri.bilgi.metin || ""
                        punto: 12
                        satirAraligi: 1.5
                        wrapMode: Text.Wrap
                        color: Tema.kagitSoluk
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                    }
                }
            }

            CamPanel {
                id: notPaneli
                objectName: "notPaneli"
                readonly property real yatayIc: 20 + Tema.kalin
                readonly property real dikeyIc: 16 + Tema.kalin
                property bool taslakAcik: false
                property string taslakSozcuk   // taslağın açıldığı kelime: yeni not ona yazılır
                property string taslakTabani   // taslağın son konan/geri yüklenen metni (ikinci kurtarma birleşir)
                width: parent.width
                height: notKolonu.height + 2 * dikeyIc
                visible: sag.visible
                Accessible.role: Accessible.Grouping
                Accessible.name: "Kelime notu"

                function taslakAc() {
                    if (!ekran.yazabilir())
                        return
                    taslakSozcuk = kelimeler.seciliSozcuk
                    taslakAcik = true
                    yeniNot.forceActiveFocus()
                }
                function taslakKapat() {
                    taslakAcik = false
                    taslakSozcuk = ""
                    taslakTabani = ""
                    yeniNot.text = ""
                }
                function taslakBitir() {
                    if (!taslakAcik)
                        return
                    const sozcuk = taslakSozcuk
                    const metin = yeniNot.text
                    if (metin.trim().length > 0 && !AnytypeVekili.kaydediyor) {
                        // Kaydetmeyen kip: taslak açık kalır, metin yerinde; yerel depoda tutulur (seçim değişse, ekrandan
                        // çıkılsa, uygulama kapansa da), kaydetmeye dönünce yazılır.
                        const birlesti = KelimeTaslaklari.taslakKoy(sozcuk, metin, taslakTabani)
                        taslakTabani = KelimeTaslaklari.taslaklar[sozcuk] || ""
                        if (birlesti)
                            yeniNot.text = taslakTabani
                        Bildirim.goster(birlesti ? KelimeTaslaklari.birlestiMetni
                                                 : AnytypeVekili.kaydetmiyorMetni() + ekran.bekletmeMetni, 4000)
                        return
                    }
                    taslakKapat()
                    KelimeTaslaklari.taslakSil(sozcuk)
                    kelimeler.notEkle(sozcuk, metin)
                }
                // Seçili kelimenin bekleyen taslağı varsa yeniden açılır.
                function taslakGeriYukle() {
                    const t = KelimeTaslaklari.taslaklar
                    const sozcuk = kelimeler.seciliSozcuk
                    if (taslakAcik || !(sozcuk in t))
                        return
                    taslakSozcuk = sozcuk
                    taslakTabani = t[sozcuk]
                    yeniNot.text = t[sozcuk]
                    taslakAcik = true
                }
                // seciliNotlar → notModeli (anahtarla eşlenir; yazılan alan yeniden kurulmaz, imleci kaçmaz). Seçim
                // başka kelimeye geçince (sekme, uzak özet) giden satırdaki yazılmamış düzenleme kendi notuna yazılır.
                function notlariEsle() {
                    const l = kelimeler.seciliNotlar
                    const bekleyen = []
                    for (let i = notModeli.count - 1; i >= 0; --i) {
                        let var_ = false
                        for (let j = 0; j < l.length; ++j)
                            var_ = var_ || l[j].anahtar === notModeli.get(i).anahtar
                        if (!var_) {
                            const oge = notTekrari.itemAt(i)
                            if (oge && oge.yazilacakMi())
                                bekleyen.push({ anahtar: notModeli.get(i).anahtar, metin: oge.alanMetni,
                                                taban: oge.odakMetni, kayit: oge.kayitTabani(),
                                                sozcuk: notModeli.get(i).sozcuk })
                            notModeli.remove(i)
                        }
                    }
                    for (let j = 0; j < l.length; ++j) {
                        let k = -1
                        for (let i = j; i < notModeli.count; ++i)
                            if (k < 0 && notModeli.get(i).anahtar === l[j].anahtar)
                                k = i
                        if (k < 0) {
                            notModeli.insert(j, { anahtar: l[j].anahtar, metin: l[j].metin, sozcuk: l[j].sozcuk || "" })
                        } else {
                            if (k !== j)
                                notModeli.move(k, j, 1)
                            if (notModeli.get(j).metin !== l[j].metin)
                                notModeli.setProperty(j, "metin", l[j].metin)
                        }
                    }
                    for (let k = 0; k < bekleyen.length; ++k)
                        ekran.notYaz(bekleyen[k].anahtar, bekleyen[k].metin, bekleyen[k].taban, bekleyen[k].kayit,
                                     bekleyen[k].sozcuk)
                }
                // Görünen alanlardaki yazılmamış düzenlemeler kendi notlarına, açık taslak kendi kelimesine.
                function notlariYaz() {
                    for (let i = 0; i < notModeli.count; ++i) {
                        const oge = notTekrari.itemAt(i)
                        if (oge && oge.yazilacakMi()) {
                            ekran.notYaz(notModeli.get(i).anahtar, oge.alanMetni, oge.odakMetni, oge.kayitTabani(),
                                         notModeli.get(i).sozcuk)
                            oge.yazildi()
                        }
                    }
                    taslakBitir()
                }
                ListModel { id: notModeli }
                Connections {
                    target: kelimeler
                    function onSeciliDegisti() {
                        notPaneli.notlariEsle()
                        // Taslak açıkken seçim başka kelimeye geçerse taslak kendi kelimesine yazılıp kapanır.
                        if (notPaneli.taslakAcik && kelimeler.seciliSozcuk !== notPaneli.taslakSozcuk) {
                            const odakta = yeniNot.activeFocus
                            notPaneli.taslakBitir()
                            if (notPaneli.taslakAcik)
                                notPaneli.taslakKapat()   // yazılamadı: bellekte bekler, kelimesine dönünce açılır
                            if (odakta)
                                liste.forceActiveFocus()
                        }
                        notPaneli.taslakGeriYukle()
                    }
                }
                Component.onCompleted: {
                    notlariEsle()
                    taslakGeriYukle()
                }

                Column {
                    id: notKolonu
                    x: notPaneli.yatayIc
                    y: notPaneli.dikeyIc
                    width: parent.width - 2 * x
                    spacing: 8

                    Yazi {
                        objectName: "notBasligi"
                        text: "Kelime notu"
                        punto: 13
                        color: Tema.soluk
                    }
                    Yazi {
                        objectName: "kaydetmiyorAciklamasi"
                        width: parent.width
                        visible: ekran.kaydetmiyor
                        text: AnytypeVekili.kaydetmiyorMetni(AnytypeVekili.oturumDurumu, AnytypeVekili.baskaCihazAdi)
                              + (KelimeTaslaklari.bekleyenSayisi > 0
                                 ? " Kaydedilmemiş notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır." : "")
                        punto: 13
                        wrapMode: Text.Wrap
                        color: Tema.vurgu
                    }

                    Repeater {
                        id: notTekrari
                        model: notModeli
                        Column {
                            id: notSatiri
                            required property string anahtar
                            required property string metin
                            required property string sozcuk
                            readonly property string alanMetni: notAlani.text
                            readonly property bool saltOkunur: ekran.saltOkunurSurumu >= 0
                                                               && AnytypeVekili.kelimeNotuSaltOkunur(anahtar)
                            // Alanın odak alındığındaki (ya da son yazılan) metni: farklıysa kullanıcı yazdı.
                            property string odakMetni
                            // Odak alındığında notun kayıtlı metni (Görev 9 düzeltme 3, m4; Lügat'taki gibi): bekleyen düzenleme
                            // yazılırken not arada (başka cihazdan) değişmişse üstüne yazılmaz, yeni not olur.
                            property string odakKaydi
                            function kayitTabani() { return notAlani.activeFocus ? odakKaydi : metin }
                            // Odaktayken yazıldı (notlariYaz, salt okunura dönüş): tabanlar yazılan metne ilerler. Kaydederken kayıt
                            // da odur (sonraki yazım kendi yazdığını "arada değişmiş" sanıp yeni not açmasın; I-3); kaydetmeyen
                            // kipte kayıt tabanı değişmez (bekleyen düzenleme hâlâ odak anındaki kayda göre birleşir).
                            function yazildi() {
                                if (!notAlani.activeFocus)
                                    return
                                odakMetni = notAlani.text
                                if (AnytypeVekili.kaydediyor)
                                    odakKaydi = notAlani.text.trim()
                            }
                            // Yazılacak metin var mı: odaktaysa odaktan beri yazılmış mı; değilse alanda kayıttan farklı (bekleyen)
                            // metin mi. Odakta değişmeyen metin yazılmaz: arada uzaktan gelen değişiklik ezilmez.
                            function yazilacakMi() {
                                return notAlani.activeFocus ? notAlani.text !== odakMetni : notAlani.text !== metin
                            }
                            // Yazarken salt okunura döndü: yazılmamış metin hemen yazılır (kaydetmeyen kipte bekler).
                            onSaltOkunurChanged: {
                                if (!saltOkunur || !notAlani.activeFocus || notAlani.text === odakMetni)
                                    return
                                const taban = odakMetni
                                ekran.notYaz(anahtar, notAlani.text, taban, odakKaydi, sozcuk)
                                yazildi()
                                if (AnytypeVekili.kaydediyor)
                                    Bildirim.goster(ekran.saltOkunurYazildiMetni, 4000)
                            }
                            width: notKolonu.width
                            spacing: 6
                            // Bekleyen (kaydetmeyen kipte yazılamamış) düzenleme varsa alan onu gösterir. Satır tamamlanınca
                            // açıkça konur: bağlamanın ilk değerlendirmesi zorunlu özellikler yerleşmeden yapılabiliyor
                            // (sınamada ara sıra kayıtlı metin göründü).
                            Component.onCompleted: notAlani.text = ekran.notMetni(anahtar, metin)
                            onMetinChanged: if (!notAlani.activeFocus) notAlani.text = ekran.notMetni(anahtar, metin)
                            // Bekleyen düzenleme yazıldı ya da sonradan yüklendi: odakta olmayan alan güncellenir.
                            Connections {
                                target: KelimeTaslaklari
                                function onDuzenlemelerChanged() {
                                    if (!notAlani.activeFocus)
                                        notAlani.text = ekran.notMetni(notSatiri.anahtar, notSatiri.metin)
                                }
                            }

                            Row {
                                width: parent.width
                                spacing: 8
                                NotAlani {
                                    id: notAlani
                                    objectName: "notAlani"
                                    width: parent.width - (silDugmesi.visible ? silDugmesi.width + parent.spacing : 0)
                                    text: notSatiri.metin
                                    readOnly: ekran.kaydetmiyor || notSatiri.saltOkunur
                                    saltOkunur: notSatiri.saltOkunur
                                    Accessible.description: notSatiri.saltOkunur ? ekran.saltOkunurMetni : ""
                                    onActiveFocusChanged: {
                                        if (activeFocus) {
                                            notSatiri.odakMetni = text
                                            notSatiri.odakKaydi = notSatiri.metin
                                        } else if (text !== notSatiri.odakMetni) {
                                            const taban = notSatiri.odakMetni
                                            notSatiri.odakMetni = text
                                            ekran.notYaz(notSatiri.anahtar, text, taban, notSatiri.odakKaydi,
                                                         notSatiri.sozcuk)
                                        } else {
                                            text = ekran.notMetni(notSatiri.anahtar, notSatiri.metin)   // bayat kalmasın
                                        }
                                    }
                                }
                                IkinciDugme {
                                    id: silDugmesi
                                    objectName: "notSilDugmesi"
                                    visible: !notSatiri.saltOkunur
                                    text: "Sil"
                                    yukseklik: 40
                                    punto: 14
                                    Accessible.name: "Notu sil"
                                    opacity: ekran.kaydetmiyor ? 0.5 : 1
                                    onClicked: if (ekran.yazabilir()) notSilPenceresi.sor(notSatiri.anahtar, notSatiri.metin)
                                }
                            }
                            Yazi {
                                objectName: "saltOkunurAciklamasi"
                                visible: notSatiri.saltOkunur
                                width: parent.width
                                text: ekran.saltOkunurMetni
                                punto: 13
                                satirAraligi: 1.4
                                wrapMode: Text.Wrap
                                color: Tema.murekkep
                            }
                        }
                    }

                    NotAlani {
                        id: yeniNot
                        objectName: "yeniNotAlani"
                        width: parent.width
                        visible: notPaneli.taslakAcik
                        readOnly: ekran.kaydetmiyor
                        enAzSatir: 3
                        placeholderText: "Bu kelime için bir not yaz"
                        onActiveFocusChanged: if (!activeFocus) notPaneli.taslakBitir()
                    }

                    Row {
                        spacing: 8
                        IkinciDugme {
                            objectName: "notEkleDugmesi"
                            text: "Not ekle"
                            yukseklik: 40
                            punto: 14
                            opacity: ekran.kaydetmiyor ? 0.5 : 1
                            onClicked: notPaneli.taslakAc()
                        }
                        IkinciDugme {
                            objectName: "listedenCikarDugmesi"
                            visible: kelimeler.bolum === 0
                            text: "Listeden çıkar"
                            yukseklik: 40
                            punto: 14
                            opacity: ekran.kaydetmiyor ? 0.5 : 1
                            onClicked: if (ekran.yazabilir()) kelimeler.listedenCikar(kelimeler.secili)
                        }
                    }
                }
            }
        }
    }
    KenarSolmasi { hedef: sag }

    // Not silme onayı (Android KelimeSayfasi: "Not silinsin mi?", notun ilk üç satırı, Sil / Vazgeç).
    IletiPenceresi {
        id: notSilPenceresi
        objectName: "notSilPenceresi"
        property string anahtar
        property string metin
        function sor(a, m) {
            anahtar = a
            metin = m
            open()
        }
        baslik: "Not silinsin mi?"
        onClosed: liste.forceActiveFocus()

        Yazi {
            objectName: "notSilMetni"
            width: parent.width
            text: notSilPenceresi.metin
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }

        dugmeler: [
            IkinciDugme {
                objectName: "notSilVazgec"
                text: "Vazgeç"
                punto: 14
                onClicked: notSilPenceresi.close()
            },
            Dugme {
                objectName: "notSilOnay"
                text: "Sil"
                punto: 14
                onClicked: {
                    if (ekran.yazabilir())
                        kelimeler.notSil(notSilPenceresi.anahtar)
                    notSilPenceresi.close()
                }
            }
        ]
    }

    // Görev 9 düzeltme 3 (Y1): yazılamayan notlar. Her biri: kelime, neden ("Sözlükte bulunamadı" / "Kelimenin kaydı silinmiş"),
    // metin (seçilebilir); `Kopyala` panoya koyar, `Sil` satırda sorar (Bu not silinsin mi? · Vazgeç / Sil). Liste uzarsa
    // pencerenin içinde kayar; sonuncusu silinince pencere kapanır.
    IletiPenceresi {
        id: yazilamayanPenceresi
        objectName: "yazilamayanNotlarPenceresi"
        baslik: "Yazılamayan notlar"
        width: Math.min(560, parent ? parent.width - 32 : 560)
        // G9 N1c (dal sonu): açık silme sorusu satırın dışında tutulur ("tür:anahtar"); liste yeniden kurulunca kapanmaz.
        property string sorulan: ""
        onAboutToShow: sorulan = ""
        onClosed: liste.forceActiveFocus()
        Connections {
            target: KelimeTaslaklari
            function onYazilamayanSayisiChanged() {
                if (KelimeTaslaklari.yazilamayanSayisi === 0)
                    yazilamayanPenceresi.close()
            }
        }

        Yazi {
            id: yazilamayanAciklamasi
            width: parent.width
            text: "Bu notlar Anytype'a yazılamaz: kelimesi sözlükte yok ya da kaydı başka bir cihazda silinmiş. Yalnız bu"
                  + " bilgisayarda saklanıyorlar; metni kopyalayıp başka bir yere koyabilir ya da silebilirsin."
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
            color: Tema.soluk
        }
        Flickable {
            id: yazilamayanKaydirma
            width: parent.width
            height: Math.min(yazilamayanKolonu.height,
                             Math.max(180, ekran.height - 64 - yazilamayanPenceresi.cerceveYuksekligi
                                           - yazilamayanAciklamasi.height - 12))
            contentWidth: width
            contentHeight: yazilamayanKolonu.height
            clip: contentHeight > height
            interactive: clip
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                contentItem: Rectangle {
                    implicitWidth: 6
                    radius: 3
                    color: Tema.soluk
                    opacity: parent.pressed ? 0.6 : parent.active ? 0.4 : 0
                }
            }

            Column {
                id: yazilamayanKolonu
                width: parent.width
                Repeater {
                    model: KelimeTaslaklari.yazilamayanlar()
                    Column {
                        id: yazilamayan
                        objectName: "yazilamayanSatir"
                        required property var modelData
                        required property int index
                        readonly property string metin: modelData.metin
                        readonly property string kimlik: modelData.tur + ":" + modelData.anahtar
                        readonly property bool soruluyor: yazilamayanPenceresi.sorulan === kimlik
                        property bool kopyalandi: false
                        function sor(acik) { yazilamayanPenceresi.sorulan = acik ? kimlik : "" }
                        // N1a: soru açılınca odak güvenli seçeneğe ("Vazgeç") geçer ve soru duyurulur; kapanınca "Sil"e döner.
                        // N1c: yeniden kurulan satırda da (modelData gelince soruluyor true olur) odak yine "Vazgeç"e geçer.
                        onSoruluyorChanged: {
                            if (soruluyor) {
                                silVazgec.forceActiveFocus(Qt.TabFocusReason)
                                silSorusu.Accessible.announce(silSorusu.Accessible.name)
                            } else if (silVazgec.activeFocus) {
                                silDugmesi.forceActiveFocus(Qt.TabFocusReason)
                            }
                        }
                        width: yazilamayanKolonu.width
                        topPadding: index === 0 ? 4 : 0
                        bottomPadding: 16
                        spacing: 10
                        Accessible.role: Accessible.Grouping
                        Accessible.name: modelData.baslik + ", " + modelData.neden

                        Rectangle {   // satırlar arası çizgi
                            visible: yazilamayan.index > 0
                            width: parent.width
                            height: Tema.kalin
                            color: Tema.cizgi
                        }
                        Item {
                            width: parent.width
                            height: Math.max(satirBasligi.height, satirNedeni.height)
                            Yazi {
                                id: satirBasligi
                                objectName: "yazilamayanBaslik"
                                width: Math.min(implicitWidth, parent.width - satirNedeni.width - 12)
                                text: yazilamayan.modelData.baslik
                                punto: 16
                                agirlik: 700
                                elide: Text.ElideRight
                            }
                            Yazi {
                                id: satirNedeni
                                objectName: "yazilamayanNeden"
                                anchors.right: parent.right
                                anchors.baseline: satirBasligi.baseline
                                text: yazilamayan.modelData.neden
                                punto: 13
                                color: Tema.soluk
                            }
                        }
                        Rectangle {
                            width: parent.width
                            height: satirMetni.height + 20
                            radius: Tema.yaricap
                            color: Tema.yuzey2
                            border.width: Tema.kalin
                            border.color: Tema.cizgi
                            antialiasing: true
                            TextEdit {
                                id: satirMetni
                                objectName: "yazilamayanMetin"
                                x: 12
                                y: 10
                                width: parent.width - 24
                                text: yazilamayan.metin
                                readOnly: true
                                selectByMouse: true
                                selectByKeyboard: true
                                textFormat: TextEdit.PlainText
                                wrapMode: TextEdit.Wrap
                                color: Tema.murekkep
                                selectionColor: Tema.boya
                                selectedTextColor: Tema.murekkep
                                font.family: Tema.arayuzAilesi
                                font.pixelSize: 14
                                Accessible.role: Accessible.StaticText
                                Accessible.name: text
                            }
                        }
                        Item {
                            width: parent.width
                            height: 36
                            Row {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8
                                visible: !yazilamayan.soruluyor
                                IkinciDugme {   // N1d: genişlik iki metnin genişine göre; "Kopyalandı" deyince "Sil" kaymaz
                                    id: kopyalaDugmesi
                                    objectName: "yazilamayanKopyala"
                                    text: yazilamayan.kopyalandi ? "Kopyalandı" : "Kopyala"
                                    yukseklik: 34
                                    punto: 13
                                    width: Math.max(implicitWidth, kopyalandiOlcusu.implicitWidth)
                                    IkinciDugme {
                                        id: kopyalandiOlcusu
                                        visible: false
                                        text: "Kopyalandı"
                                        yukseklik: 34
                                        punto: 13
                                    }
                                    Accessible.name: yazilamayan.modelData.baslik + " notunu kopyala"   // N1b: hangi not
                                    onClicked: {
                                        satirMetni.selectAll()
                                        satirMetni.copy()
                                        satirMetni.deselect()
                                        yazilamayan.kopyalandi = true
                                        kopyaZamani.restart()
                                    }
                                    Timer {
                                        id: kopyaZamani
                                        interval: 1600
                                        onTriggered: yazilamayan.kopyalandi = false
                                    }
                                }
                                IkinciDugme {
                                    id: silDugmesi
                                    objectName: "yazilamayanSil"
                                    text: "Sil"
                                    yukseklik: 34
                                    punto: 13
                                    Accessible.name: yazilamayan.modelData.baslik + " notunu sil"
                                    onClicked: yazilamayan.sor(true)
                                }
                            }
                            Row {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8
                                visible: yazilamayan.soruluyor
                                Yazi {
                                    id: silSorusu
                                    objectName: "yazilamayanSilSorusu"
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "Bu not silinsin mi?"
                                    punto: 13
                                    agirlik: 500
                                    Accessible.role: Accessible.AlertMessage
                                    Accessible.name: yazilamayan.modelData.baslik + " notu silinsin mi?"
                                }
                                IkinciDugme {
                                    id: silVazgec
                                    objectName: "yazilamayanSilVazgec"
                                    visible: yazilamayan.soruluyor
                                    text: "Vazgeç"
                                    yukseklik: 34
                                    punto: 13
                                    onClicked: yazilamayan.sor(false)
                                }
                                Dugme {
                                    objectName: "yazilamayanSilOnay"
                                    visible: yazilamayan.soruluyor
                                    text: "Sil"
                                    yukseklik: 34
                                    punto: 13
                                    Accessible.name: yazilamayan.modelData.baslik + " notunu sil, eminim"
                                    onClicked: {
                                        const tur = yazilamayan.modelData.tur, anahtar = yazilamayan.modelData.anahtar
                                        yazilamayanPenceresi.sorulan = ""
                                        KelimeTaslaklari.yazilamayaniSil(tur, anahtar)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        dugmeler: [
            Dugme {
                objectName: "yazilamayanKapat"
                text: "Kapat"
                punto: 14
                onClicked: yazilamayanPenceresi.close()
            }
        ]
    }

    BuyukPencere {
        id: buyukPencereOgesi
        onClosed: ekran.tekrarAcik ? tekrarGorunumu.odaklan() : liste.forceActiveFocus()
    }

    // Not alanı (tuvalin `alan` biçimi; Lügat panelindeki not alanıyla aynı): 14 px, iç boşluk 10, odakta vurgu kenarı.
    component NotAlani: TextArea {
        id: alan
        property int enAzSatir: 1
        property bool saltOkunur: false   // Anytype'ta biçimli not: yazılır gibi görünmez
        height: Math.max(enAzSatir * olcu.height + topPadding + bottomPadding, implicitHeight)
        padding: 10 + Tema.kalin
        wrapMode: TextEdit.Wrap
        textFormat: TextEdit.PlainText   // eşitlenen not: etiket yorumlanmaz
        placeholderTextColor: Tema.yerTutucu
        color: Tema.murekkep
        selectionColor: Tema.boya
        selectedTextColor: Tema.murekkep
        font.family: Tema.arayuzAilesi
        font.pixelSize: 14
        font.variableAxes: { "wght": 400 }
        selectByMouse: true
        selectByKeyboard: true   // salt okunurken de klavyeyle seçilip kopyalanır
        // Salt okunur alanın işlemediği tuşlar (End, harfler) arkadaki ekrana sızmaz: okumada End kitabın sonuna
        // atlardı. Esc ve Tab geçer (panel kapanır, odak ilerler).
        Keys.priority: Keys.AfterItem
        Keys.onPressed: (olay) => {
            if (readOnly && olay.key !== Qt.Key_Escape && olay.key !== Qt.Key_Tab && olay.key !== Qt.Key_Backtab)
                olay.accepted = true
        }
        Accessible.name: "Kelime notu"
        background: Rectangle {
            radius: Tema.yaricap
            color: alan.saltOkunur ? Tema.yuzey2 : Tema.yuzey
            border.width: alan.activeFocus ? Tema.kalin + 1 : Tema.kalin
            border.color: alan.activeFocus ? (alan.saltOkunur ? Tema.soluk : Tema.vurgu) : Tema.cizgi
            antialiasing: true
        }
        FontMetrics {
            id: olcu
            font: alan.font
        }
    }
}
