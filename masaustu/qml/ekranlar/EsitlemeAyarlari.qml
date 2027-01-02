import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Ayarlar › Eşitleme (tuvalde yok; Görünüm'ün dilinde: iki cam panel, iç boşluk 24, lejant 14 px 700). Metinler
// VeriVekili.metinler'den (C++ sabitleri; Android EsitlemeMetinleri ile aynı olanlar birebir).
//  - Solda `Eşitleme`: `Cihazlar arasında eşitle` anahtarı ve durum satırı (VeriVekili.esitlemeSatiri:
//    kapalı / başka cihazda kapandı / alan doldu / desteklenmiyor / henüz yok / `Son eşitleme: 2 Ara 14:05`);
//    açıkken `Şimdi eşitle` (çalışırken `Eşitleniyor…`, basılamaz).
//    Anahtarı açmak: eşitleme onayı penceresi (Task 11 metni; `Kabul et` → esitlemeyiAc = onayVer + döngü,
//    `Şimdi değil` → hiçbir şey). Bağlan'ın 3–4. adımları arasında uygulama kapanmışsa onay hiç sorulmamış olur;
//    eşitleme buradan açılır.
//    Anahtarı kapatmak (Ruling 12b): `Eşitleme kapatılsın mı?` penceresinde iki seçenek, önce ve varsayılan olarak
//    `Yalnız bu bilgisayarda kapat` (onayiReddet: sunucuya dokunulmaz, öbür cihazlar eşitlemeyi sürdürür; bekleyen
//    değişiklik varsa sayısı açıklamada ve `Önce eşitle` düğmesi), sonra `Bütün cihazlarımda kapat` (Android'in tek
//    seçeneği; onayiGeriAl: sunucudaki eşitleme verisi silinir, her cihazda kapanır; sonuç gelene dek pencere
//    bekler, sunucuya ulaşılamazsa hata gösterir). Onay düğmesi seçimin adını taşır: `Yalnız burada kapat` (vurgu)
//    ya da `Her cihazda kapat` (Tema.hata); sunucuyu silen eylem hep açık bir seçim ve adıyla basış ister.
//    Ok tuşları seçimi iki seçenek arasında taşır. `Vazgeç`.
//  - Sağda `Bağlantı`: `<hesap> · <cihaz adı>`, `Anahtar parmak izi: …`, sırların yeri (anahtar zinciri / 0600 dosya /
//    yalnız bu oturum) ve `Çıkış yap` (pencere: `Çıkış yapılsın mı?`, CikisMetinleri.metin(bekleyen),
//    `Çıkış yap` / `Vazgeç`; kapı Bağlan ekranına döner).
//  - İkinci satırda solda `Sorumlunla paylaşım` (masaüstü Orman Task 14; dar pencerede en altta): her zaman gidenlerin
//    açıklaması, `Notlarımı sorumlumla paylaş` (Ayarlar.notPaylasimi; açıklaması hâline göre) ve `Şu an okuduğum
//    kitabı paylaş` (Ayarlar.canliPaylasim; açıklaması canlı paylaşım metni: anahtarı açmak onu kabul etmektir).
//    İkisi de onaysız açılır/kapanır; değişiklik sonraki rapordan geçerli (OrmanRaporcu hemen bir rapor ister).
//    Altlarında, sunucu alıyorsa (KayitPaylasimi), hesabın `Okuma sürelerimi paylaş` ve `Hata özetlerini gönder`
//    anahtarları: kapalı başlar, dokunmak izin penceresinin yanıtı sayılır, kapatmak sunucudaki kopyayı da siler.
//  - Eşitleme panelinin en üstünde `Bağlantı dosyası` satırı (masaüstü 6; anahtar satırının biçiminde, altında ince
//    çizgi): durum `Yüklü · <sunucu>` ya da `Yüklü değil` ve sağda `İçe aktar…` (dosya yokken birincil düğme;
//    BaglantiDosyasiPenceresi; dosya simgeli). Ortam değişkeni dosyanın önüne geçiyorsa durum
//    `Kullanılan · <sunucu> (ortam değişkeni)`. İçe aktarma hatası satırın altında Tema.hata ile; hesabın sunucusu
//    etkin kayıt sunucusundan farklıyken (VeriVekili.baglantiSunucusuFarkli; kalıcı) altında sakin bir ipucu:
//    `Hesabın başka bir sunucuya bağlı; yeni sunucuyu kullanmak için çıkış yapıp yeniden bağlan.`
//    Dosya yokken (eski hesap) eşitleme "açık ve yolunda" görünmez: durum satırı dosyanın eksik olduğunu söyler,
//    `Şimdi eşitle` gizlenir, anahtar yalnız kapatmak için açıktır (açmak sunucu ister).
//  - `Sorumlunla paylaşım`ın yanında `Kitaplarım` (kitap ekleme Task 9; dar pencerede altında; yalnız kitap ekleme onayı
//    varken): kullanılan alan ve `Kitap ekleme onayını geri çek` (pencere: ONAY_GERI_CEK_METNI; sunucu bütün eklenen
//    kitapları siler). Onay durumu bölüm her göründüğünde sorulur.
//  - Sağ sütunda, varsa Kitaplarım'ın altında `Sunum` (Okur Sunum tasarımı §3; dar pencerede en altta; yalnız sunucu
//    alıyorsa, VeriVekili.sunum): `Sunumda görünsün` anahtarı. Açmak SunumPenceresi'ni sorar (metin, ad, `Aç`); sunucu
//    onaylamadan açık görünmez. Eşitleme ya da bağlantı dosyası yokken açılamaz, nedeni yazar; açık izin o hâlde de
//    kapatılabilir. Kapatmak sorulmaz; ulaşana dek `Kapatılıyor, bağlantı bekleniyor` (kapandı denmez). Açmanın sonucu
//    bilinmiyorsa (`belirsiz`) `Kapalı` yerine yanıt alınamadığı yazar. Çıkış sorusu bekleyen kapatmayı ve açık (ya da
//    belirsiz) kalacak izni söyler. Açıkken bu bilgisayarda yazılan ad ve `Adı değiştir…`.
// Sınamalar `durum`, `hesap`, `sunum`, `eylemler` (VeriVekili yerine sahte nesne), `baglantiVar`, `baglantiSunucusu`,
// `baglantiOrtamdan` ve `sunucuFarkli`yı verebilir.
Item {
    id: bolum

    property var durum: VeriVekili.esitlemeDurumu
    property var hesap: VeriVekili.hesap
    property var sunum: VeriVekili.sunum
    property var eylemler: VeriVekili
    readonly property var metinler: VeriVekili.metinler
    property bool baglantiVar: VeriVekili.baglantiVar
    property string baglantiSunucusu: VeriVekili.baglantiSunucusu
    property bool baglantiOrtamdan: VeriVekili.baglantiOrtamdan
    property bool sunucuFarkli: VeriVekili.baglantiSunucusuFarkli
    readonly property alias baglantiPenceresi: baglantiPenceresiOgesi
    property real formGenisligi: 480
    property real aralik: 28

    readonly property bool yanYana: width >= 2 * formGenisligi + aralik
    readonly property bool acik: durum.acik === true
    readonly property bool calisiyor: durum.calisiyor === true || elleBekliyor
    property bool elleBekliyor: false
    property bool calistiGoruldu: false

    function anahtarIstendi(ac) {
        if (ac)
            onayPenceresi.open()
        else
            kapatPenceresi.ac()
    }
    function simdiEsitle() {
        if (calisiyor)
            return
        elleBekliyor = true
        calistiGoruldu = false
        elleZamanAsimi.restart()
        eylemler.esitle("elle")
    }
    function sirSatiri(tur) {
        if (tur === "anahtarZinciri")
            return metinler.sirAnahtarZinciri
        if (tur === "dosya")
            return metinler.sirDosya
        if (tur === "oturum")
            return metinler.sirOturum
        return ""
    }

    readonly property real ilkSatirYuksekligi: yanYana ? Math.max(esitlemePaneli.height, baglantiPaneli.height)
                                                       : esitlemePaneli.height + aralik + baglantiPaneli.height
    // Kitaplarım ve Sunum: yan yanayken sağ sütun, değilse Sorumlunla paylaşım'ın altı. Görünenlerin toplam yüksekliği.
    readonly property real sagSutunYuksekligi: (kitaplarimPaneli.visible ? kitaplarimPaneli.height : 0)
                                               + (kitaplarimPaneli.visible && sunumPaneli.visible ? aralik : 0)
                                               + (sunumPaneli.visible ? sunumPaneli.height : 0)
    height: ilkSatirYuksekligi + aralik
            + (sagSutunYuksekligi === 0 ? paylasimPaneli.height
               : yanYana ? Math.max(paylasimPaneli.height, sagSutunYuksekligi)
                         : paylasimPaneli.height + aralik + sagSutunYuksekligi)

    // Başka cihazda değişmiş olabilecekler: kitap ekleme onayı ve (gelen kutusuyla) Sunum izni.
    function yenile() {
        KitapVekili.onayiYenile()
        eylemler.planlariYenile()
    }
    onVisibleChanged: if (visible) yenile()
    Component.onCompleted: if (visible) yenile()

    // "Şimdi eşitle" basıldı ama döngünün `calisiyor`u henüz gelmedi: çift basış iki döngü istemesin. Döngü bitince
    // (ya da hiç başlamazsa, ör. kimlik yok, 15 sn sonra) düğme yeniden açılır.
    onDurumChanged: {
        if (!elleBekliyor)
            return
        if (durum.calisiyor === true)
            calistiGoruldu = true
        else if (calistiGoruldu)
            elleBekliyor = false
    }
    Timer { id: elleZamanAsimi; interval: 15000; onTriggered: bolum.elleBekliyor = false }

    // ---- Eşitleme ----
    CamPanel {
        id: esitlemePaneli
        objectName: "esitlemePaneli"
        width: Math.min(bolum.formGenisligi, bolum.width)
        // Yan yanayken iki panel aynı boyda (kart sırası); içerik üstte.
        height: Math.max(esitlemeSutunu.height, bolum.yanYana ? baglantiSutunu.height : 0) + 2 * (24 + Tema.kalin)

        Column {
            id: esitlemeSutunu
            x: 24 + Tema.kalin
            y: 24 + Tema.kalin
            width: esitlemePaneli.width - 2 * x
            spacing: 14

            Yazi { leftPadding: 2; text: "Eşitleme"; punto: 14; agirlik: 700; Accessible.role: Accessible.Heading }

            // Bağlantı dosyası: ad + durum, sağda İçe aktar… (satırın dikey ortasında).
            Column {
                width: parent.width
                spacing: 10
                Item {
                    width: parent.width
                    height: Math.max(iceAktarDugmesi.height, dosyaSutunu.height)
                    Column {
                        id: dosyaSutunu
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - iceAktarDugmesi.width - 16
                        spacing: 4
                        Yazi {
                            width: parent.width
                            text: "Bağlantı dosyası"
                            punto: 15
                            agirlik: 600
                            wrapMode: Text.Wrap
                        }
                        Yazi {
                            objectName: "baglantiDosyasiDurumu"
                            width: parent.width
                            // Ortam değişkeni dosyanın önüne geçiyorsa dosyanınki değil, kullanılan sunucu.
                            text: bolum.baglantiSunucusu.length === 0 ? "Yüklü değil"
                                  : bolum.baglantiOrtamdan ? "Kullanılan · " + bolum.baglantiSunucusu + " (ortam değişkeni)"
                                  : "Yüklü · " + bolum.baglantiSunucusu
                            punto: 13
                            satirAraligi: 1.45
                            color: Tema.soluk
                            elide: Text.ElideRight
                        }
                    }
                    DugmeTemeli {
                        id: iceAktarDugmesi
                        objectName: "iceAktarDugmesi"
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        // Dosya yokken çağrı düğmesi (birincil); yüklüyken yenilemek için ikincil.
                        birincil: bolum.baglantiSunucusu.length === 0
                        text: "İçe aktar…"
                        simge: "dosya"
                        simgeBoyu: 16
                        yukseklik: 36
                        punto: 14
                        onClicked: {
                            baglantiPenceresiOgesi.hata = ""
                            baglantiPenceresiOgesi.open()
                        }
                    }
                }
                Yazi {
                    objectName: "baglantiHatasi"
                    width: parent.width
                    visible: text.length > 0
                    text: baglantiPenceresiOgesi.hata
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.hata
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.AlertMessage
                }
                // Hesap başka bir kayıt sunucusuna bağlı (baglantiSunucusuFarkli: kalıcı, yeniden açılışta da). Sakin
                // ipucu: hata değil, eşitleme hesabın sunucusunda sürer.
                Yazi {
                    objectName: "sunucuFarkliSatiri"
                    width: parent.width
                    visible: bolum.sunucuFarkli
                    text: "Hesabın başka bir sunucuya bağlı; yeni sunucuyu kullanmak için çıkış yapıp yeniden bağlan."
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.murekkep
                    wrapMode: Text.Wrap
                }
            }

            Rectangle {
                width: parent.width
                height: Tema.kalin
                color: Tema.cizgi
            }

            Item {
                width: parent.width
                height: Math.max(anahtar.height, anahtarSutunu.height)
                Column {
                    id: anahtarSutunu
                    width: parent.width - anahtar.width - 16
                    spacing: 4
                    Yazi {
                        width: parent.width
                        text: bolum.metinler.anahtar
                        punto: 15
                        agirlik: 600
                        wrapMode: Text.Wrap
                    }
                    Yazi {
                        objectName: "esitlemeDurumSatiri"
                        width: parent.width
                        text: bolum.baglantiVar ? bolum.eylemler.esitlemeSatiri(bolum.durum)
                              : bolum.acik ? "Bağlantı dosyası yüklü değil; eşitleme, dosyayı içe aktarınca sürer."
                                           : "Bağlantı dosyası yüklü değil; eşitlemeyi açmak için önce onu içe aktar."
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.soluk
                        wrapMode: Text.Wrap
                    }
                }
                Anahtar {
                    id: anahtar
                    objectName: "esitlemeAnahtari"
                    anchors.right: parent.right
                    y: 0
                    acik: bolum.acik
                    // Bağlantı dosyası yokken açılamaz (onay sunucuya gider); kapatmak yerel olduğundan açık kalır.
                    enabled: bolum.baglantiVar || bolum.acik
                    opacity: enabled ? 1 : 0.5
                    Accessible.name: bolum.metinler.anahtar
                    onIstendi: (ac) => bolum.anahtarIstendi(ac)
                }
            }

            IkinciDugme {
                objectName: "simdiEsitleDugmesi"
                visible: bolum.acik && bolum.baglantiVar
                simge: "esitle"
                simgeBoyu: 16
                text: bolum.calisiyor ? bolum.metinler.esitleniyor : bolum.metinler.simdiEsitle
                punto: 14
                kapali: bolum.calisiyor
                onClicked: bolum.simdiEsitle()
            }
        }
    }

    // ---- Bağlantı ----
    CamPanel {
        id: baglantiPaneli
        objectName: "baglantiPaneli"
        x: bolum.yanYana ? esitlemePaneli.width + bolum.aralik : 0
        y: bolum.yanYana ? 0 : esitlemePaneli.height + bolum.aralik
        width: Math.min(bolum.formGenisligi, bolum.width)
        height: Math.max(baglantiSutunu.height, bolum.yanYana ? esitlemeSutunu.height : 0) + 2 * (24 + Tema.kalin)

        Column {
            id: baglantiSutunu
            x: 24 + Tema.kalin
            y: 24 + Tema.kalin
            width: baglantiPaneli.width - 2 * x
            spacing: 14

            Yazi { leftPadding: 2; text: "Bağlantı"; punto: 14; agirlik: 700; Accessible.role: Accessible.Heading }

            Column {
                width: parent.width
                spacing: 6
                Yazi {
                    objectName: "hesapSatiri"
                    width: parent.width
                    text: bolum.hesap.satir || ""
                    punto: 16
                    agirlik: 600
                    wrapMode: Text.Wrap
                }
                Yazi {   // Takip adı verdiyse hesap kimliği ayrıca (Android "Kimlik: …"); ad henüz kimlikse yinelenmez
                    objectName: "kimlikSatiri"
                    width: parent.width
                    visible: (bolum.hesap.kullanici || "").length > 0 && bolum.hesap.ad !== bolum.hesap.kullanici
                    text: "Kimlik: " + (bolum.hesap.kullanici || "")
                    punto: 13
                    color: Tema.soluk
                    font.features: { "tnum": 1 }
                    wrapMode: Text.Wrap
                }
                Yazi {
                    objectName: "parmakIziSatiri"
                    width: parent.width
                    visible: (bolum.hesap.parmakIzi || "").length > 0
                    text: bolum.eylemler.parmakIziSatiri(bolum.hesap.parmakIzi || "")
                    punto: 13
                    color: Tema.soluk
                    font.features: { "tnum": 1 }
                    wrapMode: Text.Wrap
                }
                Yazi {
                    objectName: "sirSatiri"
                    width: parent.width
                    visible: text.length > 0
                    text: bolum.sirSatiri(bolum.hesap.sirDeposu || "")
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                    wrapMode: Text.Wrap
                }
            }

            IkinciDugme {
                objectName: "cikisDugmesi"
                text: bolum.metinler.cikisYap
                punto: 14
                onClicked: cikisPenceresi.open()
            }
        }
    }

    // ---- Sorumlunla paylaşım ----
    CamPanel {
        id: paylasimPaneli
        objectName: "paylasimPaneli"
        y: bolum.ilkSatirYuksekligi + bolum.aralik
        width: Math.min(bolum.formGenisligi, bolum.width)
        height: paylasimSutunu.height + 2 * (24 + Tema.kalin)

        Column {
            id: paylasimSutunu
            x: 24 + Tema.kalin
            y: 24 + Tema.kalin
            width: paylasimPaneli.width - 2 * x
            spacing: 14

            Column {
                width: parent.width
                spacing: 4
                Yazi {
                    objectName: "paylasimBasligi"
                    leftPadding: 2
                    text: bolum.metinler.paylasimBaslik
                    punto: 14
                    agirlik: 700
                    Accessible.role: Accessible.Heading
                }
                Yazi {
                    objectName: "paylasimAciklamasi"
                    width: parent.width
                    text: bolum.metinler.paylasimAciklama
                    punto: 13
                    satirAraligi: 1.45
                    color: Tema.soluk
                    wrapMode: Text.Wrap
                }
            }

            PaylasimSatiri {
                ad: "notPaylasimi"
                baslik: bolum.metinler.notAnahtari
                aciklama: Ayarlar.notPaylasimi ? bolum.metinler.notAcik : bolum.metinler.notKapali
                acik: Ayarlar.notPaylasimi
                onIstendi: (ac) => Ayarlar.notPaylasimi = ac
            }

            Rectangle {
                width: parent.width
                height: Tema.kalin
                color: Tema.cizgi
            }

            PaylasimSatiri {
                ad: "canliPaylasim"
                baslik: bolum.metinler.canliAnahtari
                aciklama: bolum.metinler.canliMetni
                acik: Ayarlar.canliPaylasim
                onIstendi: (ac) => Ayarlar.canliPaylasim = ac
            }

            Rectangle {
                visible: KayitPaylasimi.sureGorunur
                width: parent.width
                height: Tema.kalin
                color: Tema.cizgi
            }

            PaylasimSatiri {
                ad: "surePaylasimi"
                visible: KayitPaylasimi.sureGorunur
                baslik: KayitPaylasimi.metinler.sure
                aciklama: KayitPaylasimi.metinler.sureMetni + (acik ? " " + KayitPaylasimi.metinler.kapatinca : "")
                acik: KayitPaylasimi.sureAcik
                onIstendi: (ac) => KayitPaylasimi.surePaylas(ac)
                silinebilir: !acik
                onSilIstendi: kayitSilPenceresi.sor(true)
                kaydedilemedi: KayitPaylasimi.sureKaydedilemedi
            }

            Rectangle {
                visible: KayitPaylasimi.hataGorunur
                width: parent.width
                height: Tema.kalin
                color: Tema.cizgi
            }

            PaylasimSatiri {
                ad: "hataPaylasimi"
                visible: KayitPaylasimi.hataGorunur
                baslik: KayitPaylasimi.metinler.hata
                aciklama: KayitPaylasimi.metinler.hataMetni + (acik ? " " + KayitPaylasimi.metinler.kapatinca : "")
                acik: KayitPaylasimi.hataAcik
                onIstendi: (ac) => KayitPaylasimi.hataPaylas(ac)
                silinebilir: !acik
                onSilIstendi: kayitSilPenceresi.sor(false)
                kaydedilemedi: KayitPaylasimi.hataKaydedilemedi
            }
        }
    }

    // ---- Kitaplarım ----
    CamPanel {
        id: kitaplarimPaneli
        objectName: "kitaplarimPaneli"
        readonly property var metinler: KitapVekili.metinler
        readonly property var onay: KitapVekili.onay
        readonly property var geriCekPenceresi: geriCekPenceresiOgesi
        property bool geriCekiliyor: false

        visible: onay.kabul === true
        x: bolum.yanYana ? paylasimPaneli.width + bolum.aralik : 0
        y: paylasimPaneli.y + (bolum.yanYana ? 0 : paylasimPaneli.height + bolum.aralik)
        width: Math.min(bolum.formGenisligi, bolum.width)
        height: kitaplarimSutunu.height + 2 * (24 + Tema.kalin)   // komşusu çok uzun: esnetilse yarısı boş kalırdı

        Connections {
            target: KitapVekili
            function onOnayDegisti() { kitaplarimPaneli.geriCekiliyor = false }
            function onBildirim() { kitaplarimPaneli.geriCekiliyor = false }
            function onEklenebilirDegisti() {   // eşitleme açıldı ya da hesap değişti
                if (bolum.visible)
                    KitapVekili.onayiYenile()
            }
        }

        Column {
            id: kitaplarimSutunu
            x: 24 + Tema.kalin
            y: 24 + Tema.kalin
            width: kitaplarimPaneli.width - 2 * x
            spacing: 14

            Yazi {
                leftPadding: 2
                text: kitaplarimPaneli.metinler.RAF_BASLIGI
                punto: 14
                agirlik: 700
                Accessible.role: Accessible.Heading
            }
            Column {
                width: parent.width
                spacing: 10
                Yazi {
                    objectName: "kitapAlaniSatiri"
                    width: parent.width
                    text: kitaplarimPaneli.metinler.KITAP_ALANI
                          .replace("%1", Number(Math.ceil((kitaplarimPaneli.onay.kullanim || 0) / 1048576)).toLocaleString(Qt.locale("tr_TR"), "f", 0))
                          .replace("%2", String(Math.round((kitaplarimPaneli.onay.kota || 0) / 1073741824)))
                    punto: 15
                    agirlik: 600
                    font.features: { "tnum": 1 }
                    wrapMode: Text.Wrap
                }
                IlerlemeCubugu {
                    width: parent.width
                    kalinlik: 6
                    deger: kitaplarimPaneli.onay.kota > 0 ? kitaplarimPaneli.onay.kullanim / kitaplarimPaneli.onay.kota : 0
                    ad: kitaplarimPaneli.metinler.RAF_BASLIGI
                }
            }
            IkinciDugme {
                objectName: "onayGeriCekDugmesi"
                text: kitaplarimPaneli.metinler.ONAY_GERI_CEK
                punto: 14
                kapali: kitaplarimPaneli.geriCekiliyor
                onClicked: geriCekPenceresiOgesi.open()
            }
        }
    }

    // ---- Sunum ----
    CamPanel {
        id: sunumPaneli
        objectName: "sunumPaneli"
        readonly property var metinler: bolum.metinler.sunum
        readonly property bool izinAcik: bolum.sunum.acik === true
        readonly property bool kapaniyor: bolum.sunum.kapaniyor === true
        readonly property bool belirsiz: bolum.sunum.belirsiz === true
        readonly property bool acilabilir: bolum.acik && bolum.baglantiVar
        property string hata: ""

        visible: bolum.sunum.gorunur === true
        x: kitaplarimPaneli.x
        y: kitaplarimPaneli.y + (kitaplarimPaneli.visible ? kitaplarimPaneli.height + bolum.aralik : 0)
        width: Math.min(bolum.formGenisligi, bolum.width)
        height: sunumSutunu.height + 2 * (24 + Tema.kalin)

        Connections {
            target: bolum.eylemler
            ignoreUnknownSignals: true
            function onSunumSonucu(basarili, ileti) {
                if (!basarili && !sunumPenceresiOgesi.visible)
                    sunumPaneli.hata = ileti
            }
        }

        Column {
            id: sunumSutunu
            x: 24 + Tema.kalin
            y: 24 + Tema.kalin
            width: sunumPaneli.width - 2 * x
            spacing: 14

            Yazi {
                objectName: "sunumBasligi"
                leftPadding: 2
                text: sunumPaneli.metinler.baslik
                punto: 14
                agirlik: 700
                Accessible.role: Accessible.Heading
            }
            PaylasimSatiri {
                ad: "sunum"
                baslik: sunumPaneli.metinler.anahtar
                aciklama: sunumPaneli.kapaniyor ? sunumPaneli.metinler.bekliyor
                          : sunumPaneli.izinAcik ? sunumPaneli.metinler.acik
                          : sunumPaneli.belirsiz ? sunumPaneli.metinler.yanitYok   // açılmış olabilir: "Kapalı" denmez
                          : !bolum.baglantiVar ? sunumPaneli.metinler.baglantiGerekli
                          : !bolum.acik ? sunumPaneli.metinler.esitlemeGerekli
                                        : sunumPaneli.metinler.kapali
                acik: sunumPaneli.izinAcik
                etkin: sunumPaneli.izinAcik || (sunumPaneli.acilabilir && !sunumPaneli.kapaniyor)
                onIstendi: (ac) => {
                    sunumPaneli.hata = ""
                    if (ac)
                        sunumPenceresiOgesi.ac(false, KitapVekili.sonPaylasimAdi)
                    else
                        bolum.eylemler.sunumKapat()
                }
            }
            Yazi {
                objectName: "sunumAdSatiri"
                width: parent.width
                visible: sunumPaneli.izinAcik && (bolum.sunum.ad || "").length > 0
                text: sunumPaneli.metinler.adSatiri.replace("%1", () => bolum.sunum.ad || "")
                textFormat: Text.PlainText
                punto: 13
                satirAraligi: 1.45
                wrapMode: Text.Wrap
            }
            IkinciDugme {
                objectName: "sunumAdDugmesi"
                visible: sunumPaneli.izinAcik && sunumPaneli.acilabilir
                text: sunumPaneli.metinler.adDegistir
                punto: 14
                onClicked: {
                    sunumPaneli.hata = ""
                    sunumPenceresiOgesi.ac(true, bolum.sunum.ad || KitapVekili.sonPaylasimAdi)
                }
            }
            Yazi {
                objectName: "sunumHatasi"
                width: parent.width
                visible: sunumPaneli.hata.length > 0
                text: sunumPaneli.hata
                punto: 13
                satirAraligi: 1.45
                color: Tema.hata
                wrapMode: Text.Wrap
                Accessible.role: Accessible.AlertMessage
            }
        }
    }

    // ---- Pencereler ----

    SunumPenceresi {
        id: sunumPenceresiOgesi
        eylemler: bolum.eylemler
        izin: bolum.sunum
    }

    IletiPenceresi {
        id: geriCekPenceresiOgesi
        objectName: "geriCekPenceresi"
        baslik: kitaplarimPaneli.metinler.ONAY_GERI_CEK

        Yazi {
            objectName: "geriCekMetni"
            width: parent.width
            text: kitaplarimPaneli.metinler.ONAY_GERI_CEK_METNI
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "geriCekVazgecDugmesi"
                text: kitaplarimPaneli.metinler.VAZGEC
                punto: 14
                onClicked: geriCekPenceresiOgesi.close()
            },
            Dugme {
                objectName: "geriCekOnayDugmesi"
                text: kitaplarimPaneli.metinler.GERI_CEK
                renk: Tema.hata
                punto: 14
                onClicked: {
                    kitaplarimPaneli.geriCekiliyor = true
                    KitapVekili.onayiGeriCek()
                    geriCekPenceresiOgesi.close()
                }
            }
        ]
    }

    BaglantiDosyasiPenceresi {
        id: baglantiPenceresiOgesi
        eylemler: bolum.eylemler
    }

    IletiPenceresi {
        id: onayPenceresi
        objectName: "onayPenceresi"
        baslik: bolum.metinler.onayBaslik

        Yazi {
            objectName: "onayMetni"
            width: parent.width
            text: bolum.metinler.onayMetni
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "onayRedDugmesi"
                text: bolum.metinler.onayRed
                punto: 14
                onClicked: onayPenceresi.close()
            },
            Dugme {
                objectName: "onayKabulDugmesi"
                text: bolum.metinler.onayKabul
                punto: 14
                onClicked: {
                    bolum.eylemler.esitlemeyiAc()
                    onayPenceresi.close()
                }
            }
        ]
    }

    IletiPenceresi {
        id: kapatPenceresi
        objectName: "kapatPenceresi"
        baslik: bolum.metinler.kapatBaslik
        kapatilabilir: !mesgul

        property string secim: "yalnizBurada"   // "yalnizBurada" (varsayılan) | "herCihazda"
        property bool mesgul: false
        property string hata
        readonly property bool herCihazda: secim === "herCihazda"
        readonly property int bekleyen: bolum.durum.bekleyen || 0

        function ac() {
            secim = "yalnizBurada"
            mesgul = false
            hata = ""
            open()
        }
        // Ok tuşları: seçim ve odak öbür seçeneğe geçer.
        function sec(yeni) {
            secim = yeni
            ;(yeni === "herCihazda" ? herSecenek : yalnizSecenek).forceActiveFocus()
        }
        function kapat() {
            hata = ""
            if (!herCihazda) {
                bolum.eylemler.onayiReddet()
                close()
                return
            }
            mesgul = true
            bolum.eylemler.onayiGeriAl()   // sonuç: onayGeriAlindi
        }

        Connections {
            target: bolum.eylemler
            ignoreUnknownSignals: true
            function onOnayGeriAlindi(basarili) {
                if (!kapatPenceresi.mesgul)
                    return
                kapatPenceresi.mesgul = false
                if (basarili)
                    kapatPenceresi.close()
                else
                    kapatPenceresi.hata = bolum.metinler.kapatilamadi
            }
        }

        Secenek {
            id: yalnizSecenek
            objectName: "secenek_yalnizBurada"
            ad: bolum.metinler.yalnizBurada
            aciklama: bolum.eylemler.yalnizBuradaMetni(kapatPenceresi.bekleyen)
            secili: !kapatPenceresi.herCihazda
            onSecildi: kapatPenceresi.secim = "yalnizBurada"
            onOnceki: kapatPenceresi.sec("yalnizBurada")
            onSonraki: kapatPenceresi.sec("herCihazda")
        }
        Secenek {
            id: herSecenek
            objectName: "secenek_herCihazda"
            ad: bolum.metinler.herCihazda
            aciklama: bolum.metinler.herCihazdaMetni
            secili: kapatPenceresi.herCihazda
            onSecildi: kapatPenceresi.secim = "herCihazda"
            onOnceki: kapatPenceresi.sec("yalnizBurada")
            onSonraki: kapatPenceresi.sec("herCihazda")
        }
        // Yerel kapatmada gönderilmemiş değişiklikler burada bekler: önce bir döngü istenebilir (pencere açık kalır;
        // döngü bitince sayı güncellenir, sıfırsa düğme kalkar).
        IkinciDugme {
            objectName: "onceEsitleDugmesi"
            visible: !kapatPenceresi.herCihazda && kapatPenceresi.bekleyen > 0
            simge: "esitle"
            simgeBoyu: 16
            text: bolum.calisiyor ? bolum.metinler.esitleniyor : bolum.metinler.onceEsitle
            punto: 14
            kapali: bolum.calisiyor || kapatPenceresi.mesgul
            onClicked: bolum.simdiEsitle()
        }
        Yazi {
            objectName: "kapatHatasi"
            width: parent.width
            visible: text.length > 0
            text: kapatPenceresi.hata
            punto: 13
            satirAraligi: 1.45
            color: Tema.hata
            wrapMode: Text.Wrap
            Accessible.role: Accessible.AlertMessage
        }

        dugmeler: [
            IkinciDugme {
                objectName: "kapatVazgecDugmesi"
                text: bolum.metinler.vazgec
                punto: 14
                kapali: kapatPenceresi.mesgul
                onClicked: kapatPenceresi.close()
            },
            Dugme {
                objectName: "kapatDugmesi"
                text: kapatPenceresi.herCihazda ? bolum.metinler.herCihazdaDugme : bolum.metinler.yalnizBuradaDugme
                renk: kapatPenceresi.herCihazda ? Tema.hata : Tema.vurgu
                punto: 14
                kapali: kapatPenceresi.mesgul
                onClicked: kapatPenceresi.kapat()
            }
        ]
    }

    // Soru açıkken hesap, sunucu ya da anahtar değişirse kapanır: yanıt başka hesabı silmesin.
    IletiPenceresi {
        id: kayitSilPenceresi
        objectName: "kayitSilPenceresi"
        baslik: KayitPaylasimi.metinler.sil

        property bool sure: true
        property string hesap
        readonly property bool gecerli: hesap === KayitPaylasimi.hesap
            && (sure ? KayitPaylasimi.sureGorunur && !KayitPaylasimi.sureAcik : KayitPaylasimi.hataGorunur && !KayitPaylasimi.hataAcik)
        onGecerliChanged: if (!gecerli) close()

        function sor(sureler) {
            sure = sureler
            hesap = KayitPaylasimi.hesap
            open()
        }

        Yazi {
            objectName: "kayitSilMetni"
            width: parent.width
            text: kayitSilPenceresi.sure ? KayitPaylasimi.metinler.sureSilSorusu : KayitPaylasimi.metinler.hataSilSorusu
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "kayitSilVazgecDugmesi"
                text: KayitPaylasimi.metinler.vazgec
                punto: 14
                onClicked: kayitSilPenceresi.close()
            },
            Dugme {
                objectName: "kayitSilOnayDugmesi"
                text: KayitPaylasimi.metinler.silOnayi
                renk: Tema.hata
                punto: 14
                onClicked: {
                    if (!kayitSilPenceresi.gecerli)
                        return
                    kayitSilPenceresi.sure ? KayitPaylasimi.sureleriSil() : KayitPaylasimi.hatalariSil()
                    kayitSilPenceresi.close()
                    Bildirim.goster(KayitPaylasimi.metinler.silinecek, 4000)
                }
            }
        ]
    }

    IletiPenceresi {
        id: cikisPenceresi
        objectName: "cikisPenceresi"
        baslik: bolum.metinler.cikisBaslik

        Yazi {
            objectName: "cikisMetni"
            width: parent.width
            text: bolum.eylemler.cikisMetni(bolum.durum.bekleyen || 0)
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
        Yazi {
            objectName: "cikisSunumUyarisi"
            width: parent.width
            visible: sunumPaneli.kapaniyor || sunumPaneli.izinAcik || sunumPaneli.belirsiz
            text: sunumPaneli.kapaniyor ? bolum.metinler.sunum.cikisUyarisi : bolum.metinler.sunum.cikisAcik
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "cikisVazgecDugmesi"
                text: bolum.metinler.vazgec
                punto: 14
                onClicked: cikisPenceresi.close()
            },
            Dugme {
                objectName: "cikisOnayDugmesi"
                text: bolum.metinler.cikisYap
                punto: 14
                onClicked: {
                    cikisPenceresi.close()
                    bolum.eylemler.cikisYap()
                }
            }
        ]
    }

    // Paylaşım anahtarı satırı (Eşitleme anahtarının satırı gibi): ad 15 px 600, açıklama 13 px soluk; anahtar sağda,
    // ilk satır hizasında. objectName'ler `ad`dan: <ad>Adi, <ad>Aciklamasi, <ad>Anahtari.
    component PaylasimSatiri: Item {
        id: satir
        property string ad
        property string baslik
        property string aciklama
        property bool acik: false
        property bool etkin: true
        property bool silinebilir: false   // açıklamanın altında "Sunucudaki kayıtlarımı sil"
        property bool kaydedilemedi: false
        signal istendi(bool ac)
        signal silIstendi()

        width: parent.width
        height: Math.max(satirAnahtari.height, satirSutunu.height)
        Column {
            id: satirSutunu
            width: parent.width - satirAnahtari.width - 16
            spacing: 4
            Yazi {
                objectName: satir.ad + "Adi"
                width: parent.width
                text: satir.baslik
                punto: 15
                agirlik: 600
                wrapMode: Text.Wrap
            }
            Yazi {
                objectName: satir.ad + "Aciklamasi"
                width: parent.width
                text: satir.aciklama
                punto: 13
                satirAraligi: 1.45
                color: Tema.soluk
                wrapMode: Text.Wrap
            }
            Yazi {
                objectName: satir.ad + "Uyarisi"
                visible: satir.kaydedilemedi
                width: parent.width
                text: KayitPaylasimi.metinler.kaydedilemedi
                punto: 13
                satirAraligi: 1.45
                wrapMode: Text.Wrap
                Accessible.role: Accessible.AlertMessage
            }
            Item {
                visible: satir.silinebilir
                width: parent.width
                height: satirSilDugmesi.height + 6
                IkinciDugme {
                    id: satirSilDugmesi
                    objectName: satir.ad + "Sil"
                    y: 6
                    text: KayitPaylasimi.metinler.sil
                    punto: 13
                    Accessible.description: satir.baslik
                    onClicked: satir.silIstendi()
                }
            }
        }
        Anahtar {
            id: satirAnahtari
            objectName: satir.ad + "Anahtari"
            anchors.right: parent.right
            y: 0
            acik: satir.acik
            enabled: satir.etkin
            opacity: enabled ? 1 : 0.5
            Accessible.name: satir.baslik
            onIstendi: (ac) => satir.istendi(ac)
        }
    }

    // Kapatma seçeneği: yuvarlak seçim düğmesi + ad (14 px 600) + açıklama (13 px soluk); seçili kart boya dolgulu,
    // vurgu kenarlı. Kartın tamamına basılır.
    component Secenek: Item {
        id: secenek
        property string ad
        property string aciklama
        property bool secili: false
        signal secildi()
        signal onceki()    // ↑ / ←: seçim ve odak öncekine
        signal sonraki()   // ↓ / →: sonrakine

        width: parent.width
        height: secenekSutunu.height + 24
        activeFocusOnTab: true
        Accessible.role: Accessible.RadioButton
        Accessible.name: ad
        Accessible.description: aciklama
        Accessible.checked: secili
        Accessible.onPressAction: secildi()
        Keys.onSpacePressed: secildi()
        Keys.onUpPressed: onceki()
        Keys.onLeftPressed: onceki()
        Keys.onDownPressed: sonraki()
        Keys.onRightPressed: sonraki()

        Rectangle {
            anchors.fill: parent
            radius: Math.min(Tema.yaricap, 12)
            color: secenek.secili ? Tema.boya : "transparent"
            border.width: secenek.secili ? Tema.kalin + 1 : Tema.kalin
            border.color: secenek.secili ? Tema.vurgu : (Tema.koyu ? Tema.cizgi : Qt.rgba(20 / 255, 32 / 255, 43 / 255, 0.18))
            antialiasing: true
        }
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -3
            radius: Math.min(Tema.yaricap, 12) + 3
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: secenek.activeFocus
            antialiasing: true
        }
        Rectangle {   // seçim düğmesi
            x: 14
            y: 14
            width: 18
            height: 18
            radius: 9
            color: "transparent"
            border.width: 2
            border.color: secenek.secili ? Tema.vurgu : Tema.soluk
            antialiasing: true
            Rectangle {
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 4
                color: Tema.vurgu
                visible: secenek.secili
                antialiasing: true
            }
        }
        Column {
            id: secenekSutunu
            x: 44
            y: 12
            width: parent.width - x - 14
            spacing: 4
            Yazi { width: parent.width; text: secenek.ad; punto: 14; agirlik: 600; wrapMode: Text.Wrap }
            Yazi {
                width: parent.width
                text: secenek.aciklama
                punto: 13
                satirAraligi: 1.45
                color: Tema.soluk
                wrapMode: Text.Wrap
            }
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: secenek.secildi()
        }
    }
}
