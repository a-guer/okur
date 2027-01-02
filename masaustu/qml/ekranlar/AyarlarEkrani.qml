import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Ayarlar (tuvaldeki EkranAyarlar). Dosya adı AyarlarEkrani: `Ayarlar` C++ tekilinin (görünüm ayarları) adıdır;
// aynı adlı bir QML türü ekranlar/ içindeki dosyalarda (ör. Okuma.qml'in `Ayarlar.ciftSayfa`'sı) tekili gölgelerdi.
//
// Üst çubuk (iç boşluk 16 32): geri düğmesi (tuvalde yok; Arama'daki gibi), `Ayarlar` (26 px baslikFont), sekmeler
// (14 px, aralık 18, başlıktan 24 sonra): `Görünüm` | soluk `Sözlük` | soluk `Sesli okuma` | `Eşitleme`; seçili
// sekme 700 ve altında 3 px boşlukla 2 px vurgu çizgisi.
// Görünüm (iç boşluk 28 32, aralık 28): solda form cam paneli (flex 1 1 380, en çok 480, border-box; iç boşluk 24,
// aralık 22): Tema (4 sütunlu ızgara, aralık 10; 56 px örnek + 6 + 13 px ad; seçili örnek kalin + 1 vurgu kenar):
// `Açık` (t04 kâğıdı), `Koyu` (t11 kâğıdı), `Sistem` (iki yarım); `Kitap yazısı` seçimi (Lora, Literata, Herkul Souven);
// `Yazı boyutu` 15–27 (`<n> px`) ve `Satır aralığı` 1.2–2.2 adım 0.05 kaydırıcıları (etiket 14 px 700, değer
// 400 soluk; kaydırıcı 2 px içeride); `Okuma` grubu: `İki yana yasla`, `Bakılan kelimelerin altını çiz`
// (Ayarlar.boyama; alt proje 3'ten beri gerçek ayar), `Geniş ekranda çift sayfa`. Tema kartı seçilince okuma teması da
// uygulamayı izlemeye döner (Ayarlar.temaKipiSec).
// Sağda `Önizleme` (flex 1 1 420; iç boşluk 40 44) okuyucunun kâğıdıdır (OkumaKagidi, etkin okuma temasının Tema.okuyucu
// renkleri): `ÖNİZLEME` (12 px 700, 0.08em), `Okumanın sabrı` (30 px baslikFont), tuvaldeki iki paragraf canlı ayarlarla
// (kitap yazısı, boyut, satır aralığı, iki yana); `tefekkür` okuyucudaki gibi kesik alt çizgili. Dar pencerede (< 992 px)
// önizleme formun altına iner (flex-wrap); içerik kendi içinde kayar.
// Eşitleme: EsitlemeAyarlari. Anytype: AnytypeAyarlari (durum noktası, Hesaptan çık, lisans satırı).
FocusScope {
    id: ekran
    objectName: "ayarlarEkrani"

    property string sekme: "gorunum"   // "gorunum" | "esitleme" | "anytype"
    // Sınamalar Eşitleme bölümüne sahte durum/eylem verebilir (EsitlemeAyarlari'na geçer).
    property alias esitleme: esitlemeBolumu

    readonly property real yanBosluk: 32
    readonly property real formGenisligi: 480
    readonly property real aralik: 28
    readonly property bool yanYana: icerik.width - 2 * yanBosluk >= formGenisligi + aralik + 420

    function geri() { Gezgin.geri() }

    focus: true
    Keys.onEscapePressed: geri()
    StackView.onActivated: forceActiveFocus()   // Esc yığından açılınca da geri döner

    // ---- Üst çubuk ----
    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 16
        yanBosluk: ekran.yanBosluk

        Row {
            spacing: 12

            IkinciDugme {
                objectName: "geriDugmesi"
                simge: "geri"
                yukseklik: baslik.height
                width: baslik.height
                anchors.verticalCenter: parent.verticalCenter
                focusPolicy: Qt.TabFocus
                Accessible.name: "Geri"
                onClicked: ekran.geri()
            }

            Yazi {
                id: baslik
                text: "Ayarlar"
                baslik: true
                punto: 26
                color: Tema.ustYazi
                Accessible.role: Accessible.Heading
            }

            Row {
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: 24
                spacing: 18
                Accessible.role: Accessible.PageTabList
                Accessible.name: "Ayar bölümleri"

                Sekme {
                    objectName: "sekme_gorunum"
                    text: "Görünüm"
                    secili: ekran.sekme === "gorunum"
                    onSecildi: ekran.sekme = "gorunum"
                }
                SolukOge {
                    objectName: "sekme_sozluk"
                    ad: "Sözlük"
                    Sekme { text: "Sözlük" }
                }
                SolukOge {
                    objectName: "sekme_sesli"
                    ad: "Sesli okuma"
                    Sekme { text: "Sesli okuma" }
                }
                Sekme {
                    objectName: "sekme_esitleme"
                    text: "Eşitleme"
                    secili: ekran.sekme === "esitleme"
                    onSecildi: ekran.sekme = "esitleme"
                }
                Sekme {
                    objectName: "sekme_anytype"
                    text: "Anytype"
                    secili: ekran.sekme === "anytype"
                    onSecildi: ekran.sekme = "anytype"
                }
            }
        }
    }

    // ---- İçerik ----
    Flickable {
        id: icerik
        objectName: "ayarIcerigi"
        anchors.top: ust.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentWidth: width
        contentHeight: Math.max(gorunum.visible ? gorunum.height : 0,
                                esitlemeBolumu.visible ? esitlemeBolumu.height : 0,
                                anytypeBolumu.visible ? anytypeBolumu.height : 0) + 2 * ekran.aralik
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar { policy: icerik.contentHeight > icerik.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

        // Görünüm
        Item {
            id: gorunum
            objectName: "gorunumBolumu"
            visible: ekran.sekme === "gorunum"
            x: ekran.yanBosluk
            y: ekran.aralik
            width: icerik.width - 2 * ekran.yanBosluk
            height: ekran.yanYana ? Math.max(form.height, onizleme.height)
                                  : form.height + ekran.aralik + onizleme.height

            CamPanel {
                id: form
                objectName: "gorunumFormu"
                width: Math.min(ekran.formGenisligi, gorunum.width)
                height: formSutunu.height + 2 * (24 + Tema.kalin)

                Column {
                    id: formSutunu
                    x: 24 + Tema.kalin
                    y: 24 + Tema.kalin
                    width: form.width - 2 * x
                    spacing: 22

                    // Tema
                    Column {
                        width: parent.width
                        spacing: 10
                        Lejant { text: "Tema" }
                        Row {
                            id: temaIzgarasi
                            width: parent.width
                            spacing: 10
                            Accessible.role: Accessible.Grouping
                            Accessible.name: "Tema"
                            TemaOrnegi { objectName: "tema_acik"; ad: "Açık"; kip: 0; sol: Tema.ornekler.acik; sag: Tema.ornekler.acik }
                            TemaOrnegi { objectName: "tema_koyu"; ad: "Koyu"; kip: 1; sol: Tema.ornekler.koyu; sag: Tema.ornekler.koyu }
                            TemaOrnegi { objectName: "tema_sistem"; ad: "Sistem"; kip: 2; sol: Tema.ornekler.acik; sag: Tema.ornekler.koyu }
                        }
                    }

                    // Kitap yazısı
                    Column {
                        width: parent.width
                        spacing: 8
                        Yazi { text: "Kitap yazısı"; punto: 14; agirlik: 700 }
                        Secim {
                            objectName: "kitapYazisiSecimi"
                            width: parent.width
                            // Sıra Lora, Literata, Herkul Souven; kitapYazisi değerleri 2, 0, 1.
                            readonly property var degerler: [2, 0, 1]
                            model: ["Lora", "Literata", "Herkul Souven"]
                            currentIndex: degerler.indexOf(Ayarlar.kitapYazisi)
                            Accessible.name: "Kitap yazısı"
                            onActivated: (i) => Ayarlar.kitapYazisi = degerler[i]
                        }
                    }

                    AyarKaydirici {
                        objectName: "yaziBoyutu"
                        ad: "Yazı boyutu"
                        deger: Ayarlar.punto + " px"
                        kaydirici.objectName: "puntoKaydirici"
                        kaydirici.from: 15
                        kaydirici.to: 27
                        kaydirici.stepSize: 1
                        hedef: Ayarlar.punto
                        onDegisti: (v) => Ayarlar.punto = Math.round(v)
                    }

                    AyarKaydirici {
                        objectName: "satirAraligi"
                        ad: "Satır aralığı"
                        deger: Number(Ayarlar.satir).toLocaleString(Qt.locale("tr_TR"), "f", 2)
                        kaydirici.objectName: "satirKaydirici"
                        kaydirici.from: 1.2
                        kaydirici.to: 2.2
                        kaydirici.stepSize: 0.05
                        hedef: Ayarlar.satir
                        onDegisti: (v) => Ayarlar.satir = v
                    }

                    // Okuma
                    Column {
                        width: parent.width
                        spacing: 10
                        Lejant { text: "Okuma" }
                        OnayKutusu {
                            objectName: "ikiYanaKutusu"
                            text: "İki yana yasla"
                            checked: Ayarlar.ikiYana
                            onToggled: Ayarlar.ikiYana = checked
                        }
                        OnayKutusu {
                            objectName: "solukBoyaKutusu"
                            text: "Bakılan kelimelerin altını çiz"
                            checked: Ayarlar.boyama
                            onToggled: Ayarlar.boyama = checked
                        }
                        // Kelimelerin boyası kapalıyken solacak renk yok: kutu soluk, seçimi durur.
                        Column {
                            width: parent.width
                            spacing: 2
                            OnayKutusu {
                                id: solmaKutusu
                                objectName: "solmaKutusu"
                                text: "Okudukça renk solsun"
                                enabled: Ayarlar.boyama
                                opacity: enabled ? 1 : 0.5
                                checked: Ayarlar.solma
                                Accessible.description: solmaAciklamasi.text
                                onToggled: Ayarlar.solma = checked
                            }
                            Yazi {
                                id: solmaAciklamasi
                                objectName: "solmaAciklamasi"
                                x: 35
                                width: parent.width - x
                                text: "Yeniden bakmadan okuduğun kelimenin rengi günden güne azalır; bakınca koyulaşır."
                                punto: 13
                                color: Tema.soluk
                                opacity: solmaKutusu.opacity
                                wrapMode: Text.Wrap
                                Accessible.ignored: true
                            }
                        }
                        OnayKutusu {
                            objectName: "ciftSayfaKutusu"
                            text: "Geniş ekranda çift sayfa"
                            checked: Ayarlar.ciftSayfa
                            onToggled: Ayarlar.ciftSayfa = checked
                        }
                    }
                }
            }

            OkumaKagidi {
                id: onizleme
                objectName: "onizleme"
                x: ekran.yanYana ? form.width + ekran.aralik : 0
                y: ekran.yanYana ? 0 : form.height + ekran.aralik
                width: ekran.yanYana ? gorunum.width - x : gorunum.width
                height: onizlemeSutunu.height + 2 * (40 + Tema.kalin)
                Accessible.role: Accessible.Section
                Accessible.name: "Önizleme"

                Column {
                    id: onizlemeSutunu
                    x: 44 + Tema.kalin
                    y: 40 + Tema.kalin
                    width: onizleme.width - 2 * x

                    Yazi {
                        objectName: "onizlemeEtiketi"
                        text: "ÖNİZLEME"
                        punto: 12
                        agirlik: 700
                        harfAraligi: 0.08
                        color: onizleme.palet.soluk
                        Accessible.ignored: true
                    }
                    Item { width: 1; height: 18 }
                    Yazi {
                        objectName: "onizlemeBasligi"
                        width: parent.width
                        text: "Okumanın sabrı"
                        baslik: true
                        punto: 30
                        color: onizleme.palet.murekkep
                        wrapMode: Text.Wrap
                    }
                    Item { width: 1; height: 16 }
                    OnizlemeParagrafi {
                        id: bakilanParagraf
                        objectName: "onizlemeParagraf1"
                        text: "Okumak, bir harfin ardından gelen manayı sabırla beklemektir. Kelime göze çarpar, mana "
                              + "kalbe iner; arada kalan zaman tefekkürün zamanıdır."
                        // Bakılan kelimenin kesik alt çizgisi, okuyucudaki gibi (1 px, 3 dolu 2 boş, yazının inişinin altında):
                        // sözcüğün satır başına aralıklarından (Yardimci.metinAraliklari, aynı düzen).
                        readonly property string bakilan: "tefekkür"
                        readonly property var cizgiler: width > 0 && Ayarlar.boyama
                            ? Yardimci.metinAraliklari(text, font, width, Ayarlar.ikiYana, cssSatir,
                                                       text.indexOf(bakilan), bakilan.length)
                            : []
                        FontMetrics { id: onizlemeOlcusu; font: bakilanParagraf.font }
                        // Renk soluyorsa çizgi yerine dolgu (okuyucudaki tam renk).
                        Repeater {
                            model: Ayarlar.solma ? bakilanParagraf.cizgiler : []
                            Rectangle {
                                required property var modelData
                                required property int index
                                objectName: "onizlemeDolgusu" + index
                                z: -1
                                x: bakilanParagraf.leftPadding + modelData.x
                                y: Math.round(bakilanParagraf.topPadding + modelData.taban - onizlemeOlcusu.ascent) - 2
                                width: modelData.genislik
                                height: Math.round(onizlemeOlcusu.ascent + onizlemeOlcusu.descent) + 4
                                radius: 3
                                color: Tema.okuyucu.solma
                            }
                        }
                        Repeater {
                            model: Ayarlar.solma ? [] : bakilanParagraf.cizgiler
                            Item {
                                id: cizgi
                                required property var modelData
                                required property int index
                                objectName: "onizlemeCizgisi" + index
                                x: bakilanParagraf.leftPadding + modelData.x
                                y: Math.round(bakilanParagraf.topPadding + modelData.taban + onizlemeOlcusu.descent)
                                width: modelData.genislik
                                height: 1
                                clip: true
                                Repeater {
                                    model: Math.ceil(cizgi.width / 5)
                                    Rectangle {
                                        required property int index
                                        objectName: "kesik" + index
                                        x: 5 * index
                                        width: 3
                                        height: 1
                                        color: Tema.okuyucu.anlamCizgisi
                                    }
                                }
                            }
                        }
                    }
                    Item { width: 1; height: 16 }
                    OnizlemeParagrafi {
                        objectName: "onizlemeParagraf2"
                        text: "Acele eden göz, satırların üstünden kayıp gider. Duran göz ise bir kelimenin içinde bir âlem bulur."
                    }
                }
            }
        }

        EsitlemeAyarlari {
            id: esitlemeBolumu
            objectName: "esitlemeBolumu"
            visible: ekran.sekme === "esitleme"
            x: ekran.yanBosluk
            y: ekran.aralik
            width: icerik.width - 2 * ekran.yanBosluk
            formGenisligi: ekran.formGenisligi
            aralik: ekran.aralik
        }

        AnytypeAyarlari {
            id: anytypeBolumu
            visible: ekran.sekme === "anytype"
            onEsitlemeIstendi: ekran.sekme = "esitleme"
            x: ekran.yanBosluk
            y: ekran.aralik
            width: icerik.width - 2 * ekran.yanBosluk
            formGenisligi: ekran.formGenisligi
            aralik: ekran.aralik
        }
    }

    // ---- Parçalar ----

    // Üst çubuk sekmesi: 14 px; seçiliyken 700 ve 3 px altta 2 px vurgu çizgisi (tuvalde 18 + 3 + 2 = 23 px).
    component Sekme: Item {
        id: sekmeOgesi
        property alias text: sekmeYazisi.text
        property bool secili: false
        signal secildi()

        implicitWidth: sekmeYazisi.implicitWidth
        implicitHeight: sekmeYazisi.height + 3 + 2
        activeFocusOnTab: true
        Accessible.role: Accessible.PageTab
        Accessible.name: text
        Accessible.selected: secili
        Accessible.onPressAction: secildi()
        Keys.onSpacePressed: secildi()
        Keys.onReturnPressed: secildi()

        Yazi {
            id: sekmeYazisi
            punto: 14
            agirlik: sekmeOgesi.secili ? 700 : 400
            color: Tema.ustYazi
        }
        Rectangle {
            y: sekmeYazisi.height + 3
            width: parent.width
            height: 2
            color: Tema.vurgu
            visible: sekmeOgesi.secili
        }
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -4
            radius: 6
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: sekmeOgesi.activeFocus
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: sekmeOgesi.secildi()
        }
    }

    // <legend>: 14 px 700; tarayıcı lejantın iki yanına 2 px iç boşluk verir.
    component Lejant: Yazi {
        leftPadding: 2
        punto: 14
        agirlik: 700
    }

    // Tema örneği: 56 px kutu (sol/sağ yarım renkleri; aynıysa düz) + 6 + 13 px ad, ortalı.
    component TemaOrnegi: Item {
        id: ornek
        property string ad
        property int kip
        property color sol
        property color sag
        readonly property bool secili: Ayarlar.temaKipi === kip

        width: (parent.width - 3 * 10) / 4   // 4 sütun, aralık 10 (satır içi bileşen dış id'leri göremez)
        height: 56 + 6 + adYazisi.height
        activeFocusOnTab: true
        Accessible.role: Accessible.RadioButton
        Accessible.name: ad
        Accessible.checked: secili
        Accessible.onPressAction: Ayarlar.temaKipiSec(kip)
        Keys.onSpacePressed: Ayarlar.temaKipiSec(kip)
        Keys.onReturnPressed: Ayarlar.temaKipiSec(kip)

        Item {
            id: kutu
            width: parent.width
            height: 56
            Rectangle {
                anchors.fill: parent
                radius: Tema.yaricap
                color: ornek.sol
                antialiasing: true
            }
            Item {   // sağ yarım (Sistem): yuvarlatılmış kutunun sağ yarısı
                x: parent.width / 2
                width: parent.width / 2
                height: parent.height
                clip: true
                visible: ornek.sol !== ornek.sag
                Rectangle {
                    x: -parent.width
                    width: kutu.width
                    height: kutu.height
                    radius: Tema.yaricap
                    color: ornek.sag
                    antialiasing: true
                }
            }
            Rectangle {
                anchors.fill: parent
                radius: Tema.yaricap
                color: "transparent"
                border.width: ornek.secili ? Tema.kalin + 1 : Tema.kalin
                border.color: ornek.secili ? Tema.vurgu : Tema.cizgi
                antialiasing: true
            }
            Rectangle {   // klavye odağı
                anchors.fill: parent
                anchors.margins: -3
                radius: Tema.yaricap + 3
                color: "transparent"
                border.width: 2
                border.color: Tema.vurgu
                visible: ornek.activeFocus
                antialiasing: true
            }
        }
        Yazi {
            id: adYazisi
            objectName: ornek.objectName + "Adi"
            y: 56 + 6
            anchors.horizontalCenter: parent.horizontalCenter
            text: ornek.ad
            punto: 13
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: Ayarlar.temaKipiSec(ornek.kip)
        }
    }

    // Etiket + değer satırı (18 px) ve 8 px altında kaydırıcı (2 px içeride, tuvaldeki <input type="range">).
    // Değer Ayarlar'dan bağlanır; kaydırınca `degisti` (Ayarlar sınırlar ve adıma yuvarlar).
    component AyarKaydirici: Column {
        id: ayar
        property string ad
        property string deger
        property real hedef
        property alias kaydirici: kaydiriciOgesi
        signal degisti(real deger)

        width: parent.width
        spacing: 8

        Item {
            width: parent.width
            height: adYazisi.height
            Yazi { id: adYazisi; text: ayar.ad; punto: 14; agirlik: 700 }
            Yazi {
                objectName: ayar.objectName + "Degeri"
                anchors.right: parent.right
                text: ayar.deger
                punto: 14
                color: Tema.soluk
            }
        }
        Item {
            width: parent.width
            height: 16 + 2 + 2
            KaydiriciTemeli {
                id: kaydiriciOgesi
                x: 2
                y: 2
                width: parent.width - 4
                snapMode: Slider.SnapAlways
                Accessible.name: ayar.ad
                onMoved: ayar.degisti(value)
                // Kaydırma ya da klavye değeri doğrudan yazar (düz bağlama kopardı); Ayarlar değişince yeniden.
                Binding on value { value: ayar.hedef; when: !kaydiriciOgesi.pressed; restoreMode: Binding.RestoreNone }
            }
        }
    }

    // Önizleme paragrafı: kitap yazısı, Ayarlar'daki boyut ve satır aralığı, iki yana yaslama.
    // RichText (boya dolgulu `tefekkür` için; StyledText arka plan rengi tanımaz). Qt'nin zengin metni FixedHeight
    // satırında yazıyı satırın dibine oturtur (taban = satır − iniş), düz metindeki gibi tepeye değil; Yazi'nin CSS
    // yarım aralık hesabı bunu bilmez (5 px aşağıda kalıyordu). CSS tabanı (satır − içerik) / 2 + yükselim olduğundan
    // üst boşluk −(satır − içerik) / 2 (ölçüldü: tuvalle ±1 px). Satırlar contentHeight'ta doğru ölçülür (2 × 36 = 72)
    // ama örtük yükseklik son satırı doğal boyda sayar (66): yükseklik contentHeight.
    component OnizlemeParagrafi: Yazi {
        width: parent.width
        height: Math.ceil(contentHeight)
        topPadding: -(cssSatir - cssIcerik) / 2
        bottomPadding: -topPadding
        textFormat: Text.RichText
        govde: true
        punto: Ayarlar.punto
        satirAraligi: Ayarlar.satir
        wrapMode: Text.Wrap
        horizontalAlignment: Ayarlar.ikiYana ? Text.AlignJustify : Text.AlignLeft
        color: Tema.okuyucu.govde
    }
}
