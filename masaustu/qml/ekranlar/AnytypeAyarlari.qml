import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Ayarlar › Anytype (Eşitleme bölümünün dilinde: cam panel, iç boşluk 24, lejant 14 px 700). Tek panel:
//  - `Anytype` lejantı, durum simgesi ve metni (üst çubuktaki göstergenin simgeleri: tik Eşitli / oklar Eşitleniyor… / bulut
//    Çevrimdışı / ünlem Anytype'a bağlanılamıyor), kısa açıklama; hata durumunda `Yeniden dene`.
//  - Son çalışma hatası (I3, AnytypeVekili.sonHata) durum satırının altında; sayfası daha yeni Okur'la yazılmış kitap varsa
//    durum "Okur'u güncelle". Kelime şeması alanın eşitlenmesini uzun bekliyorsa soluk bilgi satırı (kelimeBeklemesi).
//  - `Hesaptan çık` (IkinciDugme) → soru penceresi: Okur bu bilgisayarda Anytype hesabından çıkar, Anytype'taki
//    sayfalara ve Okur'un notlarına dokunulmaz; onay AnytypeVekili.cikis()'ı çağırır. Servis çıkışı bitirince kapı
//    (Main.qml) kurulum ekranını açar. Gönderilmemiş değişiklik varsa (Okur'da bekleyen, motorun yüklemediği, çevrimdışı ya
//    da denetlenemedi; P48) doğrudan çıkış yoktur: "Gönderilene dek bekle" (ilerlemeyle bekler, gönderince çıkar; bağlantı
//    yoksa çıkmaz, bekler) ya da "Yine de çık" (neyin kaybolacağını söyleyen ikinci onay). Hesap ya da alan açılamıyorsa
//    (A2A-38) beklemek yerine nedeni söyler: "Yeniden dene", "Yine de çık", "Vazgeç".
//  - "Kitaplar" alanı beş dakikada bulunamazsa (P30, AnytypeVekili.alanSorunu): başlık, tek cümle, `Yeniden bak` ve
//    onaylı `Yeni alan aç`; Anytype'a bağlanılamıyorsa ikincisinin yerinde "Anytype'a bağlanılamıyor". Bekleme arkada sürer,
//    alan inerse bölüm kalkar. Hesapta iki "Kitaplar" varsa tek satırla söylenir.
//  - "Arapçayı Anytype'ta da Herkul hattıyla göster" anahtarı (Aşama 3 Görev 7b): bu bilgisayardaki Anytype uygulamasının
//    custom.css'i. Kendiliğinden açılmaz, lisans notu hep görünür; Anytype yoksa açılamaz (anahtar soluk) ama açık kalmışsa
//    kapatılabilir (A3-22); hatada eski yerinde kalır.
//  - Anahtar zinciri yoksa (P46) "Anahtar zinciri yok; ifade kaydedilmiyor" satırı.
//  - Altta lisans satırı: motorun adı, sürümü ve lisansı.
Item {
    id: bolum
    objectName: "anytypeBolumu"

    property real formGenisligi: 480
    property real aralik: 28
    readonly property alias cikisPenceresi: cikisPenceresiOgesi
    readonly property alias yeniAlanPenceresi: yeniAlanPenceresiOgesi

    // Kapı 6: hesap bu bilgisayara döndü, Okur eşitlemesi kapalı; "Eşitlemeyi aç" Eşitleme bölümüne götürür.
    readonly property bool okurKapali: AnytypeVekili.kurulu && AnytypeVekili.yazmaKapisi === 6
    signal esitlemeIstendi()

    readonly property int durum: AnytypeVekili.durum
    // Alan beklenirken servis Hazir'dır ama henüz bir şey eşitlenmez (minor 1): "Eşitli" denmez.
    readonly property bool alanBekleniyor: durum === AnytypeVekili.Hazir
                                           && (AnytypeVekili.alanSorunu > 0 || AnytypeVekili.aktarimBeklemesi > 0)
    // Simge üst çubuktaki göstergeninki (AnytypeVekili.gosterge, §7.11; tek yerde hesaplanır), yazı bu bölüme göre.
    readonly property string durumAdi: AnytypeVekili.gosterge
    // M-6: Okur sunucusuna ulaşılamıyorken (kapı 4) bekleyen değişiklik sayısı da söylenir.
    readonly property string bekleyenEki: AnytypeVekili.gostergeSayisi > 0 ? AnytypeVekili.gostergeSayisi + " değişiklik bekliyor"
                                                                          : "notların bu cihazda"
    readonly property string durumMetni: durumAdi === "esitli" ? "Eşitli"
                                         // M-2: kaydetmeyen kip (Okur öbür cihazda açık): "eşitli", "eşitleniyor" denmez.
                                         : durumAdi === "bekliyor" ? "Kaydedilmiyor · Okur " + AnytypeVekili.acikCihazAdi + " cihazında açık"
                                         : durumAdi === "esitleniyor" ? (durum === AnytypeVekili.Baslatiliyor ? "Anytype hazırlanıyor…"
                                                                         : alanBekleniyor ? "Henüz eşitlenmedi" : "Eşitleniyor…")
                                         // Y-m6: Anytype bağlı, Okur sunucusuna ulaşılamıyor (kapı 4): üst çubuğun ipucuyla aynı neden.
                                         : durumAdi === "cevrimdisi" ? (AnytypeVekili.yazmaKapisi === 4 && !AnytypeVekili.cevrimdisi
                                                                         && AnytypeVekili.alanSorunu !== 2
                                                                         ? "Okur sunucusuyla eşitlenemiyor · " + bekleyenEki
                                                                         : "Çevrimdışı · notların bu cihazda")
                                         : durumAdi === "bagliDegil" ? (AnytypeVekili.acilamiyor ? "Anytype şu an açılamıyor"
                                                                         : durum !== AnytypeVekili.Hata && AnytypeVekili.alanSorunu !== 1
                                                                         && AnytypeVekili.guncellemeGerekli ? "Okur'u güncelle"
                                                                         : AnytypeVekili.alanSorunu === 1 ? "Bağlı değil"
                                                                         // m2: Anytype eşitleme hatası veriyor (kapı 5)
                                                                         : durum !== AnytypeVekili.Hata && AnytypeVekili.yazmaKapisi === 5
                                                                         ? "Anytype eşitlenemiyor · " + bekleyenEki
                                                                         : durum !== AnytypeVekili.Hata && okurKapali
                                                                         ? "Okur eşitlemesi kapalı"
                                                                           + (AnytypeVekili.gostergeSayisi > 0 ? " · " + bekleyenEki : "")
                                                                         : "Anytype'a bağlanılamıyor")
                                         : "Hesap girilmedi"

    height: panel.height

    // Anytype uygulaması kurulmuş ya da menüsü değişmiş olabilir: bölüm gösterilince ve pencere öne gelince yeniden bakılır.
    onVisibleChanged: if (visible) AnytypeVekili.anytypeUygulamasiniYokla()
    Component.onCompleted: if (visible) AnytypeVekili.anytypeUygulamasiniYokla()
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (bolum.visible && Qt.application.state === Qt.ApplicationActive)
                AnytypeVekili.anytypeUygulamasiniYokla()
        }
    }

    CamPanel {
        id: panel
        objectName: "anytypePaneli"
        width: Math.min(bolum.formGenisligi, bolum.width)
        height: sutun.height + 2 * (24 + Tema.kalin)

        Column {
            id: sutun
            x: 24 + Tema.kalin
            y: 24 + Tema.kalin
            width: panel.width - 2 * x
            spacing: 14

            Yazi { leftPadding: 2; text: "Anytype"; punto: 14; agirlik: 700; Accessible.role: Accessible.Heading }

            Column {
                width: parent.width
                spacing: 8
                EsitlemeNoktasi {
                    objectName: "anytypeNoktasi"
                    yaziAdi: "anytypeDurumMetni"
                    durum: bolum.durumAdi
                    metin: bolum.durumMetni
                }
                // Son çalışma hatası (I3): kurulum ekranı dışında da görünür; Yeniden dene ve hazırlanıp Hazır olma temizler.
                // Durum satırı "Okur'u güncelle" derken servisin aynı anlamdaki ret iletisi ikinci kez yazılmaz (m1).
                Yazi {
                    id: sonHataYazisi
                    objectName: "anytypeSonHata"
                    visible: (AnytypeVekili.kurulu || AnytypeVekili.acilamiyor) && AnytypeVekili.sonHata.length > 0
                             && !(AnytypeVekili.guncellemeGerekli && AnytypeVekili.sonHata === AnytypeVekili.guncelleHatasi)
                    width: parent.width
                    text: AnytypeVekili.sonHata
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.hata
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                    onTextChanged: if (visible && text.length > 0) Accessible.announce(text)
                }
                Column {
                    objectName: "anytypeOkurKapali"
                    visible: bolum.okurKapali
                    width: parent.width
                    topPadding: 4
                    bottomPadding: 6
                    spacing: 12
                    Yazi {
                        objectName: "anytypeOkurKapaliMetni"
                        width: parent.width
                        text: "Bu bilgisayarda başka bir hesap kullanıldı. Burada saklanan notların ve vurguların geri geldi. "
                              + "Sunucuda başka notun varsa henüz inmedi; Anytype'tan silinmesin diye Okur oraya yazmıyor. Eşitlemeyi açınca Anytype kaldığı yerden sürer."
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.murekkep
                        wrapMode: Text.Wrap
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                    }
                    Dugme {
                        objectName: "anytypeEsitlemeyiAcDugmesi"
                        text: "Eşitlemeyi aç"
                        punto: 14
                        onClicked: bolum.esitlemeIstendi()
                    }
                }
                // Kelime şeması alanın eşitlenmesini uzun bekliyor (Görev 4 I5): hata değil, bilgi; şema açılınca kalkar.
                Yazi {
                    objectName: "anytypeKelimeBeklemesi"
                    visible: AnytypeVekili.kurulu && AnytypeVekili.kelimeBeklemesi
                    width: parent.width
                    text: AnytypeVekili.kelimeBeklemesiMetni
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
                // Birleştirilemeyen çift sayfalar (R15): her biri tek satır; kullanıcı Anytype'ta elle birleştirince kalkar.
                Repeater {
                    objectName: "anytypeCiftUyarilari"
                    model: AnytypeVekili.kurulu ? AnytypeVekili.ciftUyarilari : []
                    Yazi {
                        objectName: "anytypeCiftUyarisi"
                        width: parent.width
                        text: modelData
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.hata
                        wrapMode: Text.Wrap
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                }
                // Var olan kayıtların ilk aktarımı (ya da onu bekleyen alan eşitlemesi); yalnız o sırada görünür.
                Column {
                    objectName: "anytypeAktarimi"
                    // "Kitaplar" alanı bulunamadıysa aşağıdaki bölüm söyler (aynı şey iki kez yazılmaz).
                    // Kaydetmeyen kipte aktarım durur: "aktarılıyor" denmez (A2A-37); alanın eşitlenmesini bekleyen aktarım kalır.
                    visible: AnytypeVekili.aktarimMetni.length > 0 && AnytypeVekili.alanSorunu === 0
                             && (AnytypeVekili.kaydediyor || AnytypeVekili.aktarimBeklemesi > 0)
                    width: parent.width
                    topPadding: 4
                    bottomPadding: 4
                    spacing: 8
                    Yazi {
                        objectName: "anytypeAktarimMetni"
                        width: parent.width
                        text: AnytypeVekili.aktarimMetni
                        punto: 14
                        wrapMode: Text.Wrap
                    }
                    IlerlemeCubugu {
                        objectName: "anytypeAktarimCubugu"
                        visible: AnytypeVekili.aktarimBeklemesi === 0   // alanın eşitlenmesi beklenirken ilerleme yok
                        width: parent.width
                        kalinlik: 6
                        deger: AnytypeVekili.aktarimIlerlemesi
                        ad: AnytypeVekili.aktarimMetni
                    }
                }
                // "Kitaplar" alanı bulunamadı (P30): bekleme arkada sürer; alan inerse bölüm kalkar.
                Column {
                    objectName: "anytypeAlanBolumu"
                    visible: AnytypeVekili.alanSorunu > 0
                    width: parent.width
                    topPadding: 4
                    bottomPadding: 6
                    spacing: 8
                    Yazi {
                        objectName: "anytypeAlanBasligi"
                        width: parent.width
                        text: "Kitaplar alanı bulunamadı"
                        punto: 14
                        agirlik: 600
                        wrapMode: Text.Wrap
                    }
                    Yazi {
                        objectName: "anytypeAlanAciklamasi"
                        width: parent.width
                        text: AnytypeVekili.alanSorunu === 2
                              ? "Anytype'ta Okur'un Kitaplar alanı görünmüyor. Bağlanınca yeniden bakılacak."
                              : "Anytype'ta Okur'un Kitaplar alanı görünmüyor. Başka bir cihazda açtıysan inmesini bekleyebilir ya da burada yenisini açabilirsin."
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.soluk
                        wrapMode: Text.Wrap
                    }
                    Flow {
                        width: parent.width
                        spacing: 10
                        topPadding: 4
                        IkinciDugme {
                            objectName: "anytypeYenidenBakDugmesi"
                            simge: "esitle"
                            simgeBoyu: 16
                            text: "Yeniden bak"
                            punto: 14
                            onClicked: AnytypeVekili.alaniYenidenAra()
                        }
                        IkinciDugme {
                            objectName: "anytypeYeniAlanDugmesi"
                            visible: AnytypeVekili.alanSorunu === 1
                            text: "Yeni alan aç"
                            punto: 14
                            onClicked: yeniAlanPenceresiOgesi.open()
                        }
                        // Görünen bir alan çevrimdışı ya da bağlanıyor: çift alan riski en çok o zaman, düğme yok.
                        Yazi {
                            objectName: "anytypeBaglanilamiyor"
                            visible: AnytypeVekili.alanSorunu === 2
                            height: 40
                            verticalAlignment: Text.AlignVCenter
                            text: "Anytype'a bağlanılamıyor"
                            punto: 14
                            color: Tema.soluk
                        }
                    }
                }
                Yazi {
                    objectName: "anytypeIkiAlan"
                    visible: AnytypeVekili.ikiAlan
                    width: parent.width
                    text: "Anytype'ta iki Kitaplar alanı var; Okur birini kullanıyor."
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                    wrapMode: Text.Wrap
                }
                // P46: anahtar zinciri yoksa ifade diske yazılmaz; her açılışta yeniden girilir.
                Yazi {
                    objectName: "anytypeIfadeKaydedilmiyor"
                    visible: !AnytypeVekili.ifadeKaydediliyor
                    width: parent.width
                    text: "Anahtar zinciri yok; ifade kaydedilmiyor. Okur'u her açtığında 12 kelimeni yeniden gireceksin."
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.murekkep
                    wrapMode: Text.Wrap
                }
                Yazi {
                    width: parent.width
                    text: "Okur notlarını ve okuduklarını kendi Anytype hesabında tutar."
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                    wrapMode: Text.Wrap
                }
            }

            Row {
                spacing: 10
                IkinciDugme {
                    objectName: "anytypeYenidenDeneDugmesi"
                    visible: bolum.durum === AnytypeVekili.Hata || AnytypeVekili.acilamiyor
                    simge: "esitle"
                    simgeBoyu: 16
                    text: "Yeniden dene"
                    punto: 14
                    onClicked: AnytypeVekili.yenidenDene()
                }
                IkinciDugme {
                    objectName: "anytypeCikisDugmesi"
                    visible: !AnytypeVekili.acilamiyor   // kurulum okunamıyorken çıkılamaz
                    text: "Hesaptan çık"
                    punto: 14
                    onClicked: cikisPenceresiOgesi.open()
                }
            }

            Rectangle {
                width: parent.width
                height: Tema.kalin
                color: Tema.cizgi
            }

            // Eşitleme bölümündeki anahtar satırlarının düzeni: ad ve açıklama solda, anahtar sağda, adın ilk satırında.
            Item {
                width: parent.width
                height: Math.max(yaziTipiAnahtari.height, yaziTipiSutunu.height)
                Column {
                    id: yaziTipiSutunu
                    width: parent.width - yaziTipiAnahtari.width - 16
                    spacing: 4
                    Yazi {
                        objectName: "arapcaYaziTipiAdi"
                        width: parent.width
                        text: "Arapçayı Anytype'ta da Herkul hattıyla göster"
                        punto: 15
                        agirlik: 600
                        wrapMode: Text.Wrap
                    }
                    Yazi {
                        id: yaziTipiAciklamasi
                        objectName: "arapcaYaziTipiAciklamasi"
                        width: parent.width
                        text: "Yalnız bu bilgisayardaki Anytype uygulamasında. Anytype'ı yeniden başlatınca görünür."
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.soluk
                        wrapMode: Text.Wrap
                    }
                    Yazi {
                        id: yaziTipiDurumu
                        objectName: "arapcaYaziTipiDurumu"
                        readonly property bool yok: AnytypeVekili.anytypeUygulamasi === "yok"
                        visible: AnytypeVekili.anytypeUygulamasi !== "hazir"
                        width: parent.width
                        text: yok ? "Bu bilgisayarda Anytype uygulaması bulunamadı."
                                    + (AnytypeVekili.arapcaYaziTipi ? " Seçenek hâlâ açık; istersen kapatabilirsin." : "")
                                  : "Anytype'ta “Apply custom CSS” kapalı; menüden açınca görünür."
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.murekkep
                        wrapMode: Text.Wrap
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                    }
                    Yazi {
                        objectName: "arapcaYaziTipiHatasi"
                        // Açılamıyorsa (Anytype yok) nedenini durum satırı zaten söyler.
                        visible: text.length > 0 && yaziTipiAnahtari.enabled
                        width: parent.width
                        text: AnytypeVekili.arapcaYaziTipiHatasi
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.hata
                        wrapMode: Text.Wrap
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                        onTextChanged: if (visible && text.length > 0) Accessible.announce(text)
                    }
                    Yazi {
                        objectName: "arapcaYaziTipiNotu"
                        width: parent.width
                        topPadding: 4
                        text: "Herkul hattının (Shaikh Hamdullah Mushaf) lisansı belirsiz; Okur bu yüzden onu kendiliğinden açmaz. "
                              + "Açarsan yalnız bu bilgisayardaki Anytype'ta kullanılır."
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.soluk
                        wrapMode: Text.Wrap
                    }
                }
                Anahtar {
                    id: yaziTipiAnahtari
                    objectName: "arapcaYaziTipiAnahtari"
                    anchors.right: parent.right
                    y: 0
                    acik: AnytypeVekili.arapcaYaziTipi
                    enabled: !yaziTipiDurumu.yok || acik
                    opacity: enabled ? 1 : 0.5
                    Accessible.name: "Arapçayı Anytype'ta da Herkul hattıyla göster"
                    Accessible.description: yaziTipiAciklamasi.text
                    onIstendi: (ac) => AnytypeVekili.arapcaYaziTipiAyarla(ac)
                }
            }

            Rectangle {
                width: parent.width
                height: Tema.kalin
                color: Tema.cizgi
            }

            // Parçalar bir Flow'da: dar panelde satır iki parça arasında kırılır, "1.0" tek kalmaz. Ayraç "·" yalnız iki parça
            // tek satıra sığınca görünür (M-4: satır sonunda sarkmaz). Sığma örtük genişliklerden: görünürlük düzeni oynatmaz.
            Flow {
                id: lisansSatiri
                objectName: "anytypeLisansSatiri"
                readonly property string text: motorYazisi.text + " · " + lisansYazisi.text
                readonly property bool tekSatir: motorYazisi.implicitWidth + ayrac.implicitWidth + lisansYazisi.implicitWidth
                                                 + 2 * spacing <= width
                width: parent.width
                spacing: 5
                Yazi {
                    id: motorYazisi
                    text: "Anytype motoru: anytype-heart" + (AnytypeVekili.motorSurumu.length > 0 ? " " + AnytypeVekili.motorSurumu : "")
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                }
                Yazi {
                    id: ayrac
                    objectName: "anytypeLisansAyraci"
                    visible: lisansSatiri.tekSatir
                    text: "·"
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                    Accessible.ignored: true
                }
                Yazi {
                    id: lisansYazisi
                    text: "Any Source Available License 1.0"
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                }
            }
        }
    }

    IletiPenceresi {
        id: yeniAlanPenceresiOgesi
        objectName: "anytypeYeniAlanPenceresi"
        baslik: "Yeni alan açılsın mı?"

        Yazi {
            objectName: "anytypeYeniAlanMetni"
            width: parent.width
            text: "Kitaplar alanın başka bir cihazdaysa ve sonradan gelirse iki alanın olur. Notların silinmez."
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "anytypeYeniAlanVazgecDugmesi"
                text: "Vazgeç"
                punto: 14
                onClicked: yeniAlanPenceresiOgesi.close()
            },
            Dugme {
                objectName: "anytypeYeniAlanOnayDugmesi"
                text: "Yeni alan aç"
                punto: 14
                onClicked: {
                    yeniAlanPenceresiOgesi.close()
                    AnytypeVekili.yeniAlanAc()
                }
            }
        ]
    }

    IletiPenceresi {
        id: cikisPenceresiOgesi
        objectName: "anytypeCikisPenceresi"
        // Silinmeyip Okur'da kalanlar: şemasını bekleyen kelimeler de (C-I2; çıkış onları beklemez, `riskli` saymaz).
        readonly property int okurdaKalan: AnytypeVekili.bekleyenDegisiklik + AnytypeVekili.bekleyenKelime
        // P48: Anytype'a gitmemiş değişiklik var (Okur'da bekleyen ya da motorun yüklemediği) ya da bilinmiyor (çevrimdışı,
        // denetlenemedi): sessiz çıkış yok.
        readonly property bool riskli: AnytypeVekili.cevrimdisi || AnytypeVekili.bekleyenDegisiklik > 0
                                       || AnytypeVekili.yuklenmemisNesne > 0 || AnytypeVekili.yuklenmemisNesne === -1
        // A2A-38: hesap ya da "Kitaplar" alanı açılamıyor; beklemek sonuç vermez (servis beklemeyi bırakır, kendiliğinden
        // çıkılmaz). Yeniden denenirken (motor açılırken) sonuç gelene dek aynı pencere durur. C-I1: Okur eşitlemesi kapalıyken
        // (kapı 6) de; gidecek bir şey yoksa bu çıkışı ilgilendirmez.
        readonly property string engel: AnytypeVekili.durum === AnytypeVekili.Hata
                                        || (deneniyor && AnytypeVekili.durum === AnytypeVekili.Baslatiliyor) ? "hesap"
                                        : AnytypeVekili.alanSorunu > 0 ? "alan" : bolum.okurKapali && riskli ? "okurKapali" : ""
        readonly property bool acilamiyor: engel === "hesap" || engel === "alan"   // yeniden denenebilir
        property bool deneniyor: false
        function denemeyiBitir() {
            if (!denemeSaati.running && AnytypeVekili.durum !== AnytypeVekili.Baslatiliyor)
                deneniyor = false
        }
        // Engel kalkınca ilk soruya dönülür: o arada motora yazılanlar yeniden sorulur.
        onEngelChanged: {
            if (engel !== "")
                return
            denemeSaati.stop()
            deneniyor = false
            if (visible)
                AnytypeVekili.yuklenmemisiYokla()
        }
        readonly property bool bekleniyor: AnytypeVekili.cikisBekleniyor && engel === ""
        readonly property bool sorulur: !bekleniyor && engel === ""   // olağan soru: ne bekleniyor ne engel var
        // "Yine de çık": ikinci onay bu pencere tamamen kapanınca açılır (R2-m4, dal sonu). Hemen açılsaydı bu pencerenin kapanış
        // geçişi bitince odak arkadaki "Hesaptan çık" düğmesine dönüyor, onayda kalmıyordu: Esc onayı değil Ayarlar'ı kapatırdı.
        property bool yineDeAcilacak: false
        // "Eşitlemeyi aç": bölüm de pencere tamamen kapanınca değişir (aynı odak nedeni).
        property bool esitlemeAcilacak: false
        onClosed: {
            if (esitlemeAcilacak) {
                esitlemeAcilacak = false
                bolum.esitlemeIstendi()
            }
            if (yineDeAcilacak) {
                yineDeAcilacak = false
                yineDeCikPenceresiOgesi.open()
            }
        }
        // Beklemenin başındaki kalan (ilerleme çubuğu bundan azalır).
        property int ilkKalan: 1
        // 8b m6 (dal sonu): çubuk geri gitmez. Gönderilen yazım motorun yüklenmemiş sayacını artırabilir (kalan bir an büyür);
        // ilerleme beklemenin başında sıfırlanır, sonra yalnız artar.
        property real ilerleme: 0
        function ilerlemeyiGuncelle() {
            const k = AnytypeVekili.cikisKalan
            if (k >= 0)
                ilerleme = Math.max(ilerleme, 1 - k / Math.max(ilkKalan, 1))
        }
        baslik: engel === "hesap" ? "Anytype açılamadı" : engel === "alan" ? "Kitaplar alanı bulunamadı"
                : engel === "okurKapali" ? "Okur eşitlemesi kapalı"
                : bekleniyor ? "Gönderilene dek bekleniyor" : riskli ? "Gönderilmemiş değişiklikler var" : "Hesaptan çıkılsın mı?"
        // Beklerken Esc/dışarı basmak kapatmaz (bekleme arkada sessizce sürmesin): yalnız "Vazgeç".
        kapatilabilir: !bekleniyor
        // Motorun ağa henüz yüklemediği nesneler (K41) pencere açılırken yeniden sorulur.
        onAboutToShow: AnytypeVekili.yuklenmemisiYokla()

        // Yanıt hemen gelse de "Yeniden deneniyor…" okunacak kadar durur.
        Timer {
            id: denemeSaati
            interval: 3000
            onTriggered: cikisPenceresiOgesi.denemeyiBitir()
        }
        Connections {
            target: AnytypeVekili
            function onDurumDegisti() { cikisPenceresiOgesi.denemeyiBitir() }
            function onCikisBeklemesiDegisti() {
                if (!AnytypeVekili.cikisBekleniyor && cikisPenceresiOgesi.engel !== "") {
                    // Servis beklemeyi bıraktı: pencere nedeni söyler; açık ikinci onaydan da ona dönülür.
                    yineDeCikPenceresiOgesi.close()
                }
                else if (!AnytypeVekili.cikisBekleniyor && bolum.okurKapali) {
                    // Aynısı, ama gidecek bir şey görünmüyor: pencere sessizce kapanmaz, olağan soru güncel yanıtla sorulur.
                    yineDeCikPenceresiOgesi.close()
                    if (cikisPenceresiOgesi.visible)
                        AnytypeVekili.yuklenmemisiYokla()
                }
                else if (!AnytypeVekili.cikisBekleniyor) {
                    // Gönderip çıkıldı ya da bırakıldı: açık ikinci onay da kapanır, ilk pencereye dönülmez (Y-m4).
                    yineDeCikPenceresiOgesi.donulecek = false
                    cikisPenceresiOgesi.yineDeAcilacak = false
                    yineDeCikPenceresiOgesi.close()
                    cikisPenceresiOgesi.close()
                }
                else {
                    if (AnytypeVekili.cikisKalan > cikisPenceresiOgesi.ilkKalan)
                        cikisPenceresiOgesi.ilkKalan = AnytypeVekili.cikisKalan
                    cikisPenceresiOgesi.ilerlemeyiGuncelle()
                }
            }
        }

        // Beklerken: ilerleme ve kapının durumu (bağlantı ya da eşitleme bekleniyorsa çıkılmaz).
        Column {
            objectName: "anytypeCikisBeklemeAlani"
            visible: cikisPenceresiOgesi.bekleniyor
            width: parent.width
            spacing: 12
            Yazi {
                id: cikisBeklemeMetni
                objectName: "anytypeCikisBeklemeMetni"
                width: parent.width
                readonly property int kalan: AnytypeVekili.cikisKalan
                // m8: canlı bölge. Neden değişince (bağlantı → gönderiliyor) ekran okuyucuya duyurulur; her sayı azalışında değil.
                readonly property string neden: AnytypeVekili.yazmaKapisi + "|" + AnytypeVekili.kaydediyor + "|" + (kalan > 0)
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                onNedenChanged: if (cikisPenceresiOgesi.bekleniyor && visible) Qt.callLater(duyur)
                function duyur() { if (visible) Accessible.announce(text) }
                text: {
                    const k = kalan
                    const sayi = k > 0 ? " — " + k + " değişiklik kaldı. " : ". "
                    // Kapının gerçek nedeni (düzeltme 1): bağlantı, Anytype'ın ya da Okur'un ilk eşitlemesi, Okur sunucusu,
                    // öbür cihazın oturumu.
                    switch (AnytypeVekili.yazmaKapisi) {
                    case 1:
                        return "Bağlantı bekleniyor" + sayi + "Bağlanınca gönderilip hesaptan çıkılacak."
                    case 2:
                        return "Anytype eşitlemesi bekleniyor" + sayi + "Bitince gönderilip hesaptan çıkılacak."
                    case 3:
                        return "Okur eşitlemesi bekleniyor" + sayi + "Bitince gönderilip hesaptan çıkılacak."
                    case 4:
                        return "Okur sunucusuyla eşitlenemiyor" + sayi + "Eşitlenince gönderilip hesaptan çıkılacak."
                    case 5:
                        return "Anytype eşitleme hatası veriyor" + sayi + "Sorun çözülünce gönderilip hesaptan çıkılacak."
                    case 6:   // servis beklemeyi bırakır (C-I1): yalnız kapının ve bırakmanın iletileri arasında
                        return "Okur eşitlemesi kapalı" + sayi + "Eşitlemeyi açınca gönderilip hesaptan çıkılacak."
                    }
                    if (AnytypeVekili.acikCihazAdi !== "")
                        return "Okur şu an " + AnytypeVekili.acikCihazAdi + " cihazında açık" + sayi
                               + "Orada kapanınca gönderilip hesaptan çıkılacak."
                    return k > 0 ? "Gönderiliyor — " + k + " değişiklik kaldı. Bitince hesaptan çıkılacak."
                                 : "Son denetim yapılıyor. Bitince hesaptan çıkılacak."
                }
                punto: 14
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }
            IlerlemeCubugu {
                objectName: "anytypeCikisIlerlemesi"
                width: parent.width
                kalinlik: 6
                ad: "Gönderilen değişiklikler"
                deger: cikisPenceresiOgesi.ilerleme
            }
        }

        Yazi {
            objectName: "anytypeCikisEngeli"
            visible: cikisPenceresiOgesi.engel !== ""
            width: parent.width
            text: cikisPenceresiOgesi.engel === "alan"
                  ? "Anytype'ta Okur'un Kitaplar alanı açılamıyor. Açılana dek değişikliklerin gönderilemez."
                  : cikisPenceresiOgesi.engel === "okurKapali"
                  ? "Okur eşitlemesi açılana dek değişikliklerin Anytype'a gönderilemez."
                  : "Anytype şu an açılamıyor. Açılana dek değişikliklerin gönderilemez."
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            // Pencere açıkken (beklerken) doğan engel ekran okuyucuya duyurulur.
            onVisibleChanged: if (visible && cikisPenceresiOgesi.opened) Accessible.announce(cikisPenceresiOgesi.baslik + ". " + text)
        }
        Yazi {
            objectName: "anytypeCikisMetni"
            visible: cikisPenceresiOgesi.sorulur
            width: parent.width
            text: "Okur bu bilgisayarda Anytype hesabından çıkacak. Anytype'taki sayfaların silinmez; Okur'un kendi notları da silinmez."
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
        // I1: Anytype'a henüz gitmemiş değişiklikler silinmez, kuyrukta kalır; yeniden girişte gider.
        Yazi {
            objectName: "anytypeCikisBekleyen"
            visible: !cikisPenceresiOgesi.bekleniyor && cikisPenceresiOgesi.okurdaKalan > 0
            width: parent.width
            text: "Anytype'a henüz gitmemiş " + cikisPenceresiOgesi.okurdaKalan
                  + " değişiklik Okur'da kalır; hesabına yeniden girdiğinde gönderilir."
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
        // Motorun ağa göndermediği yazımlar bu bilgisayardaki Anytype verisiyle silinir: bağlanıp çıkmak daha güvenli.
        Yazi {
            objectName: "anytypeCikisCevrimdisi"
            visible: cikisPenceresiOgesi.sorulur && AnytypeVekili.cevrimdisi
            width: parent.width
            text: "Anytype şu an çevrimdışı. Son değişikliklerin henüz Anytype'a ulaşmamış olabilir; bağlanıp eşitlendikten sonra çıkman daha güvenli."
            punto: 14
            satirAraligi: 1.5
            color: Tema.hata
            wrapMode: Text.Wrap
        }
        // K41 (P48): çevrimiçiyken de motor bazı yazımları henüz ağa yüklememiş olabilir (pending_object_count) ya da gönderilmeyi
        // bekleyen değişiklik vardır; motor dizini çıkışta silinir. Çevrimdışıyken yukarıdaki uyarı yeter (tek kırmızı satır).
        Yazi {
            objectName: "anytypeCikisYuklenmemis"
            visible: cikisPenceresiOgesi.sorulur && !AnytypeVekili.cevrimdisi
                     && (AnytypeVekili.bekleyenDegisiklik > 0 || AnytypeVekili.yuklenmemisNesne > 0)
            width: parent.width
            // P48: motorun yüklemediği nesneler çıkışta silinir: sayısıyla söylenir.
            text: AnytypeVekili.yuklenmemisNesne > 0
                  ? "Anytype bu bilgisayardaki " + AnytypeVekili.yuklenmemisNesne + " değişikliği henüz yüklemedi; çıkarsan bunlar "
                    + "silinir. Gönderilmesini bekleyip çıkman daha güvenli."
                  : "Son değişikliklerin henüz Anytype'a ulaşmadı; eşitlenmesini bekleyip çıkman daha güvenli."
            punto: 14
            satirAraligi: 1.5
            color: Tema.hata
            wrapMode: Text.Wrap
        }
        // I4: eşitleme durumu okunamadı (ya da yanıt gelmedi): "yüklenmemiş yok" sayılmaz. Yukarıdaki uyarı zaten görünüyorsa
        // ikinci kırmızı satır olmaz.
        Yazi {
            objectName: "anytypeCikisDenetlenemedi"
            visible: cikisPenceresiOgesi.sorulur && !AnytypeVekili.cevrimdisi && AnytypeVekili.yuklenmemisNesne === -1 && AnytypeVekili.bekleyenDegisiklik === 0
            width: parent.width
            text: "Anytype'ın eşitleme durumu denetlenemedi; son değişikliklerin henüz Anytype'a ulaşmamış olabilir. "
                  + "Eşitlenmesini bekleyip çıkman daha güvenli."
            punto: 14
            satirAraligi: 1.5
            color: Tema.hata
            wrapMode: Text.Wrap
        }
        // Yanıt gelene dek (en çok birkaç saniye) çıkış onayı soluk.
        Yazi {
            objectName: "anytypeCikisDenetleniyor"
            visible: cikisPenceresiOgesi.sorulur && !AnytypeVekili.cevrimdisi && AnytypeVekili.yuklenmemisNesne === -2
            width: parent.width
            text: "Eşitleme durumu denetleniyor…"
            punto: 14
            satirAraligi: 1.5
            color: Tema.soluk
            wrapMode: Text.Wrap
        }
        Yazi {
            objectName: "anytypeCikisEngelUyarisi"
            visible: cikisPenceresiOgesi.engel !== ""
            width: parent.width
            text: "Çıkarsan Anytype'ın bu bilgisayarda henüz yüklemediği değişiklikler varsa silinir; Anytype'ta hiç görünmez."
            punto: 14
            satirAraligi: 1.5
            color: Tema.hata
            wrapMode: Text.Wrap
        }
        Yazi {
            objectName: "anytypeCikisDeneniyor"
            visible: cikisPenceresiOgesi.acilamiyor && cikisPenceresiOgesi.deneniyor
            width: parent.width
            text: "Yeniden deneniyor…"
            punto: 14
            satirAraligi: 1.5
            color: Tema.soluk
            wrapMode: Text.Wrap
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            onVisibleChanged: if (visible) Accessible.announce(text)
        }

        dugmeler: [
            IkinciDugme {
                objectName: "anytypeCikisVazgecDugmesi"
                text: "Vazgeç"
                punto: 14
                onClicked: {
                    if (cikisPenceresiOgesi.bekleniyor)
                        AnytypeVekili.cikisBeklemesiniBirak()
                    cikisPenceresiOgesi.close()
                }
            },
            IkinciDugme {
                objectName: "anytypeCikisYineDeDugmesi"
                visible: cikisPenceresiOgesi.riskli || cikisPenceresiOgesi.bekleniyor || cikisPenceresiOgesi.engel !== ""
                text: "Yine de çık"
                punto: 14
                // M-5 + dar denetim m-f (karar): yıkıcı seçenek her yerde uyarı renginde; bu pencerede hep kenarlı, dolu
                // kırmızı yalnız son onayda (yıkıcı eylem art arda iki birincil düğmeyle görünmez).
                renk: Tema.hata
                uyari: true
                // İkinci onay ilk pencerenin yerini alır (üst üste kayık görünmez); "Vazgeç" geri döner.
                onClicked: {
                    cikisPenceresiOgesi.yineDeAcilacak = true
                    cikisPenceresiOgesi.close()
                }
            },
            Dugme {
                objectName: "anytypeCikisBekleDugmesi"
                visible: cikisPenceresiOgesi.riskli && cikisPenceresiOgesi.sorulur
                text: "Gönderilene dek bekle"
                punto: 14
                onClicked: {
                    cikisPenceresiOgesi.ilkKalan = Math.max(1, AnytypeVekili.bekleyenDegisiklik
                                                               + Math.max(AnytypeVekili.yuklenmemisNesne, 0))
                    cikisPenceresiOgesi.ilerleme = 0
                    AnytypeVekili.cikisIcinBekle()
                }
            },
            Dugme {
                objectName: "anytypeCikisYenidenDeneDugmesi"
                visible: cikisPenceresiOgesi.acilamiyor
                enabled: !cikisPenceresiOgesi.deneniyor
                text: "Yeniden dene"
                punto: 14
                onClicked: {
                    const alan = cikisPenceresiOgesi.engel === "alan"
                    cikisPenceresiOgesi.deneniyor = true
                    denemeSaati.restart()
                    if (alan)
                        AnytypeVekili.alaniYenidenAra()
                    else
                        AnytypeVekili.yenidenDene()
                }
            },
            Dugme {
                objectName: "anytypeCikisEsitlemeyiAcDugmesi"
                visible: cikisPenceresiOgesi.engel === "okurKapali"
                text: "Eşitlemeyi aç"
                punto: 14
                onClicked: {
                    cikisPenceresiOgesi.esitlemeAcilacak = true
                    cikisPenceresiOgesi.close()
                }
            },
            Dugme {
                objectName: "anytypeCikisOnayDugmesi"
                visible: !cikisPenceresiOgesi.riskli && cikisPenceresiOgesi.sorulur
                text: "Hesaptan çık"
                punto: 14
                enabled: AnytypeVekili.cevrimdisi || AnytypeVekili.yuklenmemisNesne !== -2
                onClicked: {
                    cikisPenceresiOgesi.close()
                    AnytypeVekili.cikis()
                }
            }
        ]
    }

    // "Yine de çık" (P48): neyin kaybolacağını açıkça söyleyen ikinci onay. Motorun yüklemediği değişiklikler motor dizinle
    // silinir; Okur'da bekleyenler kalır ve yeniden girişte gönderilir.
    IletiPenceresi {
        id: yineDeCikPenceresiOgesi
        objectName: "anytypeYineDeCikPenceresi"
        baslik: "Değişiklikler gitmeden çıkılsın mı?"
        // Onaylanmadan kapanırsa ("Vazgeç", Esc, dışarı basmak) ilk pencereye dönülür: bekleme görünmeden sürmez, habersiz
        // çıkılmaz (Y-m4). Onaylanınca ya da bekleme bitince dönülmez.
        property bool donulecek: true
        // A2A-38: onay basıldığı andaki sayıyla kurulur: yüklenmemiş nesne her açılışta (beklerken de) yeniden sorulur, yanıt
        // gelmeden çıkılmaz. Sonradan motora yazılan (bekleyen sayısı değişti) yanıtı eskitir: sayı söylenmez.
        property int soruldugunda: 0
        readonly property bool denetleniyor: !AnytypeVekili.cevrimdisi && AnytypeVekili.yuklenmemisNesne === -2
        readonly property bool sayiGuncel: AnytypeVekili.yuklenmemisNesne > 0 && AnytypeVekili.bekleyenDegisiklik === soruldugunda
        // "Yine de çık"a çift tıklama onayı okunmadan geçmesin: düğme her açılışta 600 ms sonra çalışır.
        property bool onayHazir: false
        Timer {
            id: onayGecikmesi
            interval: 600
            onTriggered: yineDeCikPenceresiOgesi.onayHazir = true
        }
        onAboutToShow: {
            donulecek = true
            onayHazir = false
            onayGecikmesi.restart()
            soruldugunda = AnytypeVekili.bekleyenDegisiklik
            AnytypeVekili.yuklenmemisiYokla()
        }
        onClosed: if (donulecek) cikisPenceresiOgesi.open()

        Yazi {
            objectName: "anytypeYineDeDenetleniyor"
            visible: yineDeCikPenceresiOgesi.denetleniyor
            width: parent.width
            text: "Eşitleme durumu denetleniyor…"
            punto: 14
            satirAraligi: 1.5
            color: Tema.soluk
            wrapMode: Text.Wrap
        }
        // "Yüklenmemiş yok" yanıtına güvenilmez (motorun sayacı gecikir, yazımlar o arada motora geçer): uyarı hep durur.
        Yazi {
            objectName: "anytypeYineDeKaybolur"
            visible: !yineDeCikPenceresiOgesi.denetleniyor
            width: parent.width
            text: yineDeCikPenceresiOgesi.sayiGuncel
                  ? "Anytype'ın bu bilgisayarda henüz yüklemediği " + AnytypeVekili.yuklenmemisNesne
                    + " değişiklik silinir; Anytype'ta hiç görünmez."
                  : "Anytype'ın bu bilgisayarda henüz yüklemediği değişiklikler varsa silinir; Anytype'ta hiç görünmez."
            punto: 14
            satirAraligi: 1.5
            color: Tema.hata
            wrapMode: Text.Wrap
        }
        Yazi {
            objectName: "anytypeYineDeKalir"
            visible: cikisPenceresiOgesi.okurdaKalan > 0
            width: parent.width
            text: "Okur'da bekleyen " + cikisPenceresiOgesi.okurdaKalan
                  + " değişiklik silinmez; hesabına yeniden girdiğinde gönderilir."
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "anytypeYineDeVazgecDugmesi"
                text: "Vazgeç"
                punto: 14
                onClicked: yineDeCikPenceresiOgesi.close()   // ilk pencereye döner (onClosed)
            },
            Dugme {
                objectName: "anytypeYineDeOnayDugmesi"
                text: "Yine de çık"
                renk: Tema.hata
                punto: 14
                enabled: yineDeCikPenceresiOgesi.onayHazir && !yineDeCikPenceresiOgesi.denetleniyor
                onClicked: {
                    yineDeCikPenceresiOgesi.donulecek = false
                    cikisPenceresiOgesi.yineDeAcilacak = false
                    yineDeCikPenceresiOgesi.close()
                    cikisPenceresiOgesi.close()
                    AnytypeVekili.cikis()
                }
            }
        ]
    }
}
