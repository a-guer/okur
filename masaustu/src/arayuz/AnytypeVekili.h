#pragma once

// Anytype hizmetinin GUI yüzü (QML tekili AnytypeVekili; C++ ile ornek() paylaşılır). Motorla konuşan her şey
// "kelam-anytype" iş parçacığındaki AnytypeServisi'ndedir; burada yalnız durum aynası ve kuyruklu çağrılar vardır.
// Hiçbir çağrı GUI iş parçacığını motorda bekletmez; kapanışta (durdur) en çok KAPANIS_MS beklenir.

#include "arayuz/AnytypeServisi.h"
#include "cekirdek/anytype/AnytypeGostergesi.h"
#include "cekirdek/anytype/OturumKilidi.h"

#include <QElapsedTimer>
#include <QHash>

#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>

class QJSEngine;
class QQmlEngine;
class QThread;
class QTimer;

namespace kelam {

class VeriVekili;

class AnytypeVekili : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(Durum durum READ durum NOTIFY durumDegisti)
    // Sırda ifade var mı (kurulum yapılmış mı). kuruluBelli false iken değer henüz okunmadı (kurulum ekranını
    // göstermeden önce beklenir).
    Q_PROPERTY(bool kurulu READ kurulu NOTIFY kuruluDegisti)
    Q_PROPERTY(bool kuruluBelli READ kuruluBelli NOTIFY kuruluDegisti)
    // Kurulum o an açılamadı (AnytypeServisi::acilamadi; neden sonHata'da): kurulu olup olmadığı bilinmez, yeniden denenir.
    // Uygulama beklemez, kurulum ekranı da açılmaz.
    Q_PROPERTY(bool acilamiyor READ acilamiyor NOTIFY kuruluDegisti)
    Q_PROPERTY(QString motorSurumu READ motorSurumu NOTIFY motorSurumuDegisti)
    // Kurulum kapısı açık mı: KELAM_ANYTYPE_KAPI=0 kapatır (yalnız sınamalar ve ekran görüntüsü kipi kullanır).
    Q_PROPERTY(bool kapiAcik READ kapiAcik CONSTANT)
    // Yeni hesabın 12 kelimesi kullanıcıca "yazdım" diye onaylandı mı (QSettings anytype/ifadeOnaylandi; bu
    // bilgisayarda kalıcı). Hesap kurulunca false, onaylanınca ya da kullanıcı ifadeyi kendisi girince true; false iken
    // (ör. kelimeler gösterilip uygulama kapandı) kapı kurulum ekranını yeniden açar ve kelimeleri yeniden gösterir.
    Q_PROPERTY(bool ifadeOnaylandi READ ifadeOnaylandi NOTIFY ifadeOnayiDegisti)
    // İfade bu bilgisayarda kalıcı mı (P46): false ise anahtar zinciri yok, ifade yalnız bu oturumda bellekte (Ayarlar
    // "Anahtar zinciri yok; ifade kaydedilmiyor", kurulumda uyarı). ifadeYenidenGirilmeli: hesap kuruluydu, ifade
    // kaydedilmediği için bu açılışta yok; kurulum ekranı "12 kelimeni yeniden gir" der.
    Q_PROPERTY(bool ifadeKaydediliyor READ ifadeKaydediliyor NOTIFY ifadeSaklamasiDegisti)
    Q_PROPERTY(bool ifadeYenidenGirilmeli READ ifadeYenidenGirilmeli NOTIFY ifadeSaklamasiDegisti)

    // Tek cihazda açık (tasarım §5.5): "serbest" (kaydeden) | "kaydetmiyor" (başka cihazda canlı oturum) | "bekleniyor"
    // (o cihazdan kapanmasını istedik) | "yanitYok" (istek 60 sn yanıtsız) | "kapatiliyor" (bu cihazdan kapanması
    // istendi; uyarı süresi). kaydediyor false iken VeriServisi kullanıcı verisi yazmaz (VeriVekili::kaydetmeAyarla).
    Q_PROPERTY(QString oturumDurumu READ oturumDurumu NOTIFY oturumDegisti)
    Q_PROPERTY(bool kaydediyor READ kaydediyor NOTIFY kaydediyorDegisti)
    // Soğuk açılışta oturum kararı verildi mi (oturumKarari()); yerel depodan gelen kelime notu taslakları da bunu bekler.
    Q_PROPERTY(bool oturumKarari READ oturumKarari NOTIFY oturumKarariDegisti)
    // Kaydetmeyen kipte oturumu tutan cihazın adı; "kapatiliyor"da kapanmayı isteyen cihazın adı.
    Q_PROPERTY(QString baskaCihazAdi READ baskaCihazAdi NOTIFY oturumDegisti)
    // Kaydetmeyen kipte Okur'un açık olduğu cihaz ("Okur … cihazında açık"): adı bilinmiyorsa "başka bir"; bu cihaz kaydediyorsa boş.
    Q_PROPERTY(QString acikCihazAdi READ acikCihazAdi NOTIFY oturumDegisti)
    // Var olan kayıtların ilk aktarımı (tasarım §7.7): 0–1; sürmüyorken 0 ve metin boş.
    Q_PROPERTY(double aktarimIlerlemesi READ aktarimIlerlemesi NOTIFY aktarimDegisti)
    Q_PROPERTY(QString aktarimMetni READ aktarimMetni NOTIFY aktarimDegisti)
    // Aktarım alanın ilk eşitlemesini bekliyor (P24): 0 yok, 1 bekliyor, 2 beş dakikada eşitlenmedi, 3 "Kitaplar" bulundu ama
    // verisi bu cihaza inmiyor. Metin aktarimMetni'nde.
    Q_PROPERTY(int aktarimBeklemesi READ aktarimBeklemesi NOTIFY aktarimDegisti)
    // "Kitaplar" alanı (P30, AnytypeServisi::alanDurumu): 0 sorun yok; 1 beş dakikada bulunamadı ("Yeniden bak", "Yeni alan
    // aç"); 2 bulunamadı ve Anytype'a bağlanılamıyor (yalnız "Yeniden bak"). ikiAlan: hesapta iki "Kitaplar" var.
    Q_PROPERTY(int alanSorunu READ alanSorunu NOTIFY alanDegisti)
    Q_PROPERTY(bool ikiAlan READ ikiAlan NOTIFY alanDegisti)
    // Anytype göstergesi (tasarım §7.11, P32): okuma ekranının üst çubuğu, Defter ve Ayarlar aynı durumu gösterir. Tek yerde
    // hesaplanır (anytype::gostergeHesapla); eşitleme yalnız 1,5 sn'den uzun sürerse "esitleniyor" olur, sonra en az 0,8 sn
    // kalır (anytype::GostergeSuzgeci). gosterge: "esitli" | "esitleniyor" | "cevrimdisi" | "bagliDegil" | "kurulmadi";
    // gostergeBasligi erişilebilir ad ve ipucu başlığı, gostergeAciklamasi ipucunun tek cümlesi.
    Q_PROPERTY(QString gosterge READ gosterge NOTIFY gostergeDegisti)
    Q_PROPERTY(QString gostergeBasligi READ gostergeBasligi NOTIFY gostergeDegisti)
    Q_PROPERTY(QString gostergeAciklamasi READ gostergeAciklamasi NOTIFY gostergeDegisti)
    // Simgenin üstündeki sayı (anytype::gostergeSayisi): gösterilen durumda gönderilmeyi bekleyen değişiklik; 0 ise sayı yok.
    Q_PROPERTY(int gostergeSayisi READ gostergeSayisi NOTIFY gostergeDegisti)
    // Yazma kapısı (AnytypeServisi::yazmaKapisiDegisti): 0 açık, 1 çevrimdışı, 2 Anytype eşitleniyor, 3 Okur eşitleniyor,
    // 4 Okur sunucusuna ulaşılamıyor, 5 Anytype eşitleme hatası, 6 dönen hesabın Okur eşitlemesi kapalı.
    Q_PROPERTY(int yazmaKapisi READ yazmaKapisi NOTIFY gostergeDegisti)
    Q_PROPERTY(bool cikisBekleniyor READ cikisBekleniyor NOTIFY cikisBeklemesiDegisti)
    Q_PROPERTY(int cikisKalan READ cikisKalan NOTIFY cikisBeklemesiDegisti)
    // Anytype'a henüz gitmemiş değişiklik sayısı ve ağ durumu (çıkış penceresi söyler, I1).
    Q_PROPERTY(int bekleyenDegisiklik READ bekleyenDegisiklik NOTIFY esitlemeBilgisiDegisti)
    // Kelime şemasını bekleyen kelime işleri (AnytypeServisi::bekleyenKelimeDegisti; bekleyenDegisiklik'te sayılmaz).
    Q_PROPERTY(int bekleyenKelime READ bekleyenKelime NOTIFY esitlemeBilgisiDegisti)
    Q_PROPERTY(bool cevrimdisi READ cevrimdisi NOTIFY esitlemeBilgisiDegisti)
    // Motorun ağa henüz yüklemediği nesne sayısı (K41): yuklenmemisiYokla() ile tazelenir ("Hesaptan çık" penceresi açılırken).
    // -1: eşitleme durumu okunamadı (I4: "yok" sayılmaz); -2: yanıt bekleniyor (en çok YOKLAMA_MS, sonra -1).
    Q_PROPERTY(int yuklenmemisNesne READ yuklenmemisNesne NOTIFY yuklenmemisDegisti)
    // Birleştirilemeyen çift sayfalar (R15): satır başına bir uyarı, Ayarlar › Anytype'ta gösterilir.
    Q_PROPERTY(QStringList ciftUyarilari READ ciftUyarilari NOTIFY ciftUyarilariDegisti)
    // Kullanıcı Lügat'ı Anytype'ta arşivledi (A2-15; servis bunu çift uyarılarına koyar): Lügat paneli söyler.
    Q_PROPERTY(bool lugatArsivde READ lugatArsivde NOTIFY ciftUyarilariDegisti)
    // Kelime şeması alanın eşitlenmesini uzun bekliyor (AnytypeServisi::kelimeBeklemesiDegisti; Görev 4 I5/I-1): hata değil,
    // bilgi satırı (Ayarlar › Anytype); şema açılınca kalkar. Metin kelimeBeklemesiMetni.
    Q_PROPERTY(bool kelimeBeklemesi READ kelimeBeklemesi NOTIFY kelimeBeklemesiDegisti)
    Q_PROPERTY(QString kelimeBeklemesiMetni READ kelimeBeklemesiMetni CONSTANT)
    // Kurulum ekranında giriş sürerken (hesap ağdan iner, AnytypeServisi::Ayar::ilkGirisMs).
    Q_PROPERTY(QString ilkGirisMetni READ ilkGirisMetni CONSTANT)
    // Son çalışma hatası (I3): servisin hata metni (motor art arda çöktü, "Okur'u güncelle", alan açılamadı…); Ayarlar ›
    // Anytype durum satırının altında gösterir. Yeniden dene, giriş, hesap oluşturma, çıkış ve hazırlanıp Hazır olma temizler.
    Q_PROPERTY(QString sonHata READ sonHata NOTIFY sonHataDegisti)
    // Sayfası daha yeni bir Okur'la yazılmış kitap var (I3): Ayarlar "Okur'u güncelle" der.
    Q_PROPERTY(bool guncellemeGerekli READ guncellemeGerekli NOTIFY esitlemeBilgisiDegisti)
    // Servisin bu durumdaki ret iletisi (SayfaYazici::GUNCELLE_HATASI): Ayarlar durum satırı zaten "Okur'u güncelle" derken
    // son hata satırında ikinci kez gösterilmez (dal düzeltmesi m1). Güncelleme gereği kalkınca son hata bu iletiyse silinir.
    Q_PROPERTY(QString guncelleHatasi READ guncelleHatasi CONSTANT)
    // Ayarlar › Anytype "Arapçayı Anytype'ta da Herkul hattıyla göster" (AnytypeServisi::arapcaYaziTipiAyarla): seçenek servis
    // uygulayınca değişir. anytypeUygulamasi: "yok" (bu bilgisayarda bulunamadı) | "hazir" | "cssKapali" (Anytype'ta "Apply
    // custom CSS" kapalı). arapcaYaziTipiHatasi: son denemenin hatası (boş: yok); yalnız seçeneğin satırında gösterilir,
    // sonHata'ya karışmaz.
    Q_PROPERTY(bool arapcaYaziTipi READ arapcaYaziTipi NOTIFY arapcaYaziTipiDegisti)
    Q_PROPERTY(QString anytypeUygulamasi READ anytypeUygulamasi NOTIFY arapcaYaziTipiDegisti)
    Q_PROPERTY(QString arapcaYaziTipiHatasi READ arapcaYaziTipiHatasi NOTIFY arapcaYaziTipiDegisti)
    // Kapanış uyarısının süresi (ms): uyarı bu kadar gösterilir, uygulama sonra kapanır.
    Q_PROPERTY(int kapanisUyariMs READ kapanisUyariMs CONSTANT)

public:
    enum Durum { Kurulmamis, Baslatiliyor, Hazir, Esitleniyor, Hata };
    Q_ENUM(Durum)
    static_assert(int(Kurulmamis) == int(AnytypeDurumu::Kurulmamis) && int(Hata) == int(AnytypeDurumu::Hata));

    // Uygulama çıkışında GUI'nin servisi en çok bu kadar bekler: motor açıksa AccountStop (≤5 sn) + süreç durdurma
    // (≤5 sn) sığsın diye. Süre dolarsa iş parçacığı bırakılır; motor yaşam hattı (stdin) kapanınca kendi çıkar.
    // Bilinçli kabul (dal denetimi m5): o an süren tek iş 30 sn'ye (P13: 47 sn'ye) uzayabilir; bekleme ona göre uzatılmaz,
    // kullanıcı kapanışta beklemesin. Süreç bir yazımın (PATCH) ortasında ölebilir: veri kaybı yoktur, çünkü Depo WAL'dır,
    // iş kuyruğu ve sayfa yazım niyeti diskte durur; iş sonraki açılışta baştan yürür (sayfa yazımı niyet kaydından
    // sürer).
    static constexpr int KAPANIS_MS = 12000;

    static AnytypeVekili* ornek();
    static AnytypeVekili* create(QQmlEngine*, QJSEngine*);   // QML tekil fabrikası → ornek()
    // Varsayılan kurucu yok (bilerek): olsaydı QML tekili create() yerine kendi örneğini kurardı (qqmlprivate.h
    // singletonConstructionMode; bkz. Ayarlar.h) ve QML'in gördüğü durum C++'taki ornek()'e (kapı, servis) ulaşmazdı.
    explicit AnytypeVekili(QObject* ebeveyn);
    ~AnytypeVekili() override;

    // Sırların deposu (servis iş parçacığında çağrılır); baslat'tan önce verilir. Verilmezse sır yoktur.
    void sirDeposuFabrikasiAyarla(AnytypeServisi::SirFabrikasi f) { sirFabrikasi_ = std::move(f); }
    // Sınamalar: servis ayarlarını (motor yolu, ağ kipi, otomatik başlatma) baslat'tan önce değiştirir.
    void ayarlariDegistir(std::function<void(AnytypeServisi::Ayar&)> f) { ayarDegistirici_ = std::move(f); }

    // "kelam-anytype" iş parçacığını kurar; kayıtlı ifade varsa servis motoru açıp girer. aboutToQuit → durdur.
    void baslat(const QString& veriDizini);
    // Servisi durdurur (motor kapanır), iş parçacığını bitirir; en çok KAPANIS_MS bekler. Kuyruk kalıcıdır.
    void durdur();
    bool calisiyor() const { return is_ != nullptr; }
    // Her Okur hesabının Anytype kurulumu kendisinindir (anytype::hesap_bagi): `veri`nin hesabı değişince servis yeni hesabın
    // kurulumuyla yeniden kurulur, önceki hesabınki (kurulu, durum, hata…) hemen gösterilmez olur. GUI beklemez.
    void okurHesabiniIzle(VeriVekili* veri);
    AnytypeServisi* servis() const { return servis_; }

    Durum durum() const { return durum_; }
    bool kurulu() const { return kurulu_; }
    bool kuruluBelli() const { return kuruluBelli_; }
    bool acilamiyor() const { return acilamiyor_; }
    void sinamaAcilamiyor(const QString& neden);
    QString motorSurumu() const { return motorSurumu_; }
    static bool kapiAcik();
    bool ifadeOnaylandi() const { return ifadeOnaylandi_; }
    bool ifadeKaydediliyor() const { return ifadeKalici_; }
    bool ifadeYenidenGirilmeli() const { return yenidenGir_ && !kurulu_; }
    // Yalnız QML sınamaları ve --ekran-al: ifadenin saklanışı (servis yokken).
    void sinamaIfadeSaklamasi(bool kalici, bool yenidenGirilmeli) { ifadeSaklamasiAyarla(kalici, yenidenGirilmeli); }
    QString oturumDurumu() const { return oturumDurumu_; }
    // Kapatılıyor'da yalnız oturum başka cihaza geçmediyse (devralındıysa yerel kapı da kapalı).
    bool kaydediyor() const { return kaydeden(oturumDurumu_, devralindi_); }
    static bool kaydeden(const QString& durum, bool devralindi)
    {
        return durum == QLatin1String("serbest") || (durum == QLatin1String("kapatiliyor") && !devralindi);
    }
    QString baskaCihazAdi() const { return baskaCihazAdi_; }
    QString acikCihazAdi() const;
    // Gösterilen aktarım: kitaplarınki sürüyorsa o, değilse kelimelerinki (Görev 8; kitaplarınkinden sonra başlar).
    double aktarimIlerlemesi() const
    {
        const auto [biten, toplam] = gorunenAktarim();
        return toplam > 0 ? double(biten) / toplam : 0.0;
    }
    QString aktarimMetni() const;
    int aktarimBeklemesi() const { return gorunenAktarim().second > 0 ? 0 : bekleme_; }
    void sinamaAktarim(int biten, int toplam) { aktarimAyarla(biten, toplam); }
    void sinamaKelimeAktarim(int biten, int toplam) { kelimeAktarimAyarla(biten, toplam); }
    void sinamaAktarimBeklemesi(int durum) { beklemeAyarla(durum); }
    int alanSorunu() const { return alanSorunu_; }
    bool ikiAlan() const { return ikiAlan_; }
    void sinamaAlan(int sorun, bool ikiAlan) { alanAyarla(sorun, ikiAlan); }
    void sinamaKelimeBeklemesi(bool b) { kelimeBeklemesiAyarla(b); }
    QString gosterge() const { return ad_; }
    QString gostergeBasligi() const { return baslik_; }
    QString gostergeAciklamasi() const { return aciklama_; }
    int gostergeSayisi() const { return gostergeSayisi_; }
    int yazmaKapisi() const { return yazmaKapisi_; }
    // Yalnız QML sınamaları ve --ekran-al: kapı nedeni (servis yokken).
    void sinamaYazmaKapisi(int neden) { yazmaKapisiAyarla(neden); }
    // Okur sunucusunun bu açılıştaki ilk çekmesi (AnytypeServisi::OkurCekmesi; VeriVekili::sunucuCekmesiDegisti, main.cpp
    // bağlar): servise geçer, servis yeniden kurulunca da verilir.
    void okurCekmesiAyarla(int durum);
    // "Hesaptan çık" beklemesi (P48; AnytypeServisi::cikisIcinBekle): bekleniyor ve kalan (gönderilmemiş değişiklik + motorun
    // yüklenmemiş nesnesi; -1 bilinmiyor). Bekleme gönderip çıkınca biter (kurulu false olur) ya da bırakılınca.
    bool cikisBekleniyor() const { return cikisBekleniyor_; }
    int cikisKalan() const { return cikisKalan_; }
    // Yalnız QML sınamaları ve --ekran-al: servisten gelmiş gibi.
    void sinamaCikisBeklemesi(bool bekliyor, int kalan) { cikisBeklemesiAyarla(bekliyor, kalan); }
    int bekleyenDegisiklik() const { return bekleyen_; }
    int bekleyenKelime() const { return bekleyenKelime_; }
    void sinamaBekleyenKelime(int n) { bekleyenKelimeAyarla(n); }
    bool cevrimdisi() const { return cevrimdisi_; }
    int yuklenmemisNesne() const { return yuklenmemis_; }
    void sinamaYuklenmemis(int n) { yuklenmemisAyarla(n); }
    QStringList ciftUyarilari() const { return ciftUyarilari_; }
    bool lugatArsivde() const;
    bool kelimeBeklemesi() const { return kelimeBeklemesi_; }
    static QString kelimeBeklemesiMetni()
    {
        return QStringLiteral("Kelime sayfaları Anytype alanının eşitlenmesini bekliyor; alan eşitlenince kendiliğinden başlar.");
    }
    void sinamaCiftUyarilari(const QStringList& l) { ciftUyarilariAyarla(l); }
    // Yalnız QML sınamaları ve --ekran-al: ağ durumu, bekleyen değişiklik ve son eşitleme (servis yokken); süzgeç kapatılınca
    // durum hemen gösterilir.
    void sinamaAg(bool cevrimdisi) { cevrimdisiAyarla(cevrimdisi); }
    void sinamaBekleyen(int bekleyen, qint64 sonEsitleme, int guncellemeBekleyen = 0)
    {
        bekleyenAyarla(bekleyen, sonEsitleme, guncellemeBekleyen);
    }
    QString sonHata() const { return sonHata_; }
    bool guncellemeGerekli() const { return guncellemeBekleyen_ > 0; }
    static QString guncelleHatasi();
    // Yalnız QML sınamaları: servisten hata gelmiş gibi (son hata da olur; boş metin temizler).
    void sinamaHata(const QString& metin);
    void sinamaGostergeHemen(bool hemen);
    bool arapcaYaziTipi() const { return arapcaYaziTipi_; }
    QString anytypeUygulamasi() const { return anytypeUygulamasi_; }
    QString arapcaYaziTipiHatasi() const { return arapcaYaziTipiHatasi_; }
    // Yalnız QML sınamaları ve --ekran-al: servisten gelmiş gibi.
    void sinamaArapcaYaziTipi(bool acik, const QString& uygulama, const QString& hata)
    {
        arapcaYaziTipiDurumuAyarla(acik, uygulama, hata);
    }
    static int kapanisUyariMs() { return int(anytype::OturumKilidi::KAPANIS_UYARI_MS); }
    void ifadeOnayiAyarla(bool onaylandi);   // kalıcı yazar
    // Servisten gelen yeni ifade (hesapOlustur ya da yeniden gösterim): onay bayrağını düşürür, ifadeHazir yayar.
    void ifadeGeldi(const QString& ifade);

    // Yalnız QML sınamaları ve --ekran-al: motor olmadan durumu sürer ve QML'in çağrılarını (girisYap, hesapOlustur,
    // yenidenDene, cikis) kancaya yönlendirir (kanca varken servise hiçbir şey gitmez).
    void sinamaDurumu(Durum durum, bool kurulu, bool kuruluBelli, const QString& motorSurumu);
    void sinamaKancasi(std::function<void(const QString& ad, const QString& arguman)> kanca)
    {
        sinamaKancasi_ = std::move(kanca);
    }

    // Yalnız QML sınamaları ve --ekran-al: oturum durumunu motorsuz sürer (kapatmaIste/yineDeKaydet çağrıları kancaya
    // gider). durum: oturumDurumu dizeleri.
    void sinamaOturum(const QString& durum, const QString& baskaCihazAdi, bool devralindi = false);
    // Soğuk açılışta oturum kararı (ileri birleşme; Android KayitKapisi.kararVerildi, 8712867): oturumun varsayılanı
    // ("serbest") bir karar değildir. baslat kararı bekler; servisin ilk oturum denetimi (varsayılanla aynı olsa da), Anytype
    // kurulu değilse ya da oturum denetimi yoksa hemen, hiçbiri sinirMs'de gelmezse verilmiş sayılır (P10: yerel kapı açık).
    // Servis yokken (sınamalar, --ekran-al) karar verilmiştir. Bir kez verilince servis yeniden başlayana dek kalır. Defter
    // ve kelime notu taslakları (süreç ölmeden yazılamamış metin) ancak karardan sonra yazılır; öteki yazımlar (konum,
    // kullanıcı eylemleri) buna bakmaz. kararBekle: baslat ve sınamalar; verilmiş kararı geri alınca da bildirir.
    bool oturumKarari() const { return oturumKarari_; }
    void kararBekle(int sinirMs);
    static constexpr int ILK_DENETIM_SINIRI_MS = 10000;
    // Yalnız sınamalar: motorsuz bir servisin (sinamaOturumKur) oturum sinyallerini baslat'taki gibi bu vekile bağlar;
    // gerçek servisin sinyal sırası sürülür.
    void sinamaServisBagla(AnytypeServisi* s) { servisOturumunuBagla(s); }

    // Kaydetmeyen kipin şerit metni (şerit, soluk düğmelerin açıklaması ve Notlar aynı metni gösterir): durum
    // "kaydetmiyor" | "bekleniyor" | "yanitYok"; ad: o cihazın adı. Geçerli durum için argümansız çağrı.
    Q_INVOKABLE static QString kaydetmiyorMetni(const QString& durum, const QString& cihazAdi);
    Q_INVOKABLE QString kaydetmiyorMetni() const { return kaydetmiyorMetni(oturumDurumu_, baskaCihazAdi_); }
    // "O cihazı kapat" (kaydetmeyen kipten): o cihazdan uygulamayı kapatmasını ister.
    Q_INVOKABLE void kapatmaIste();
    // "Yine de burada kaydet" (istek yanıtsız kalınca): oturumu alır.
    Q_INVOKABLE void yineDeKaydet();

    Q_INVOKABLE void girisYap(const QString& ifade);
    Q_INVOKABLE void hesapOlustur();
    static QString ilkGirisMetni() { return QStringLiteral("İlk giriş, internetine göre birkaç dakika sürebilir."); }
    Q_INVOKABLE void yenidenDene();
    // Bekleme ekranının "Geri"si: süren giriş ya da hesap oluşturma kesilir (AnytypeServisi::kurulumuBirak).
    Q_INVOKABLE void kurulumuBirak();
    // Anytype hesabını bu cihazdan çıkarır (Okur hesabına dokunmaz).
    Q_INVOKABLE void cikis();
    // "Gönderilene dek bekle" / beklemeyi bırak (P48).
    Q_INVOKABLE void cikisIcinBekle();
    Q_INVOKABLE void cikisBeklemesiniBirak();
    // Ayarlar › Anytype, "Kitaplar" alanı bulunamadı (P30): hemen yeniden bak (süre sıfırlanmaz) / kullanıcı onayladı, yeni alan
    // açılsın (liste yeniden okunur; "Kitaplar" inmişse o kullanılır).
    Q_INVOKABLE void alaniYenidenAra();
    Q_INVOKABLE void yeniAlanAc();
    // Arapça yazı tipi seçeneğini açar/kapatır; anytypeUygulamasiniYokla: Anytype uygulaması yeniden aranır (Ayarlar › Anytype
    // gösterilince ve pencere öne gelince: Anytype'ta menü değişmiş olabilir). Servis yokken yoklama sessizce geçilir.
    Q_INVOKABLE void arapcaYaziTipiAyarla(bool acik);
    Q_INVOKABLE void anytypeUygulamasiniYokla();
    // Servise yüklenmemiş nesne sayısını sorar; yanıt yuklenmemisNesne'ye gelir. Yanıt gelene dek -2 (denetleniyor),
    // YOKLAMA_MS içinde gelmezse -1 (denetlenemedi).
    Q_INVOKABLE void yuklenmemisiYokla();
    static constexpr int YUKLENMEMIS_BILINMIYOR = -1;
    static constexpr int YUKLENMEMIS_DENETLENIYOR = -2;
    static constexpr int YOKLAMA_MS = 3000;
    // Kullanıcı kelimeleri yazdığını onayladı (kalıcı).
    Q_INVOKABLE void ifadeOnayla() { ifadeOnayiAyarla(true); }
    // Onaylanmamış ifadeyi sırdan okutup ifadeHazir ile yeniden yayar (servis iş parçacığında; günlüğe yazılmaz).
    Q_INVOKABLE void ifadeyiYenidenGoster();

    // Defter açıldı: kitabın Anytype sayfasındaki notlar hemen çekilir (kaydetmeyen kipte ya da Anytype kapalıyken hiçbir
    // şey olmaz; açılınca bütün kitaplar çekilir).
    Q_INVOKABLE void defterAcildi(const QString& kitap);
    // Lügat paneli bir kelimeyle açıldı (Görev 7, K12): kelimenin Anytype sayfasındaki notlar hemen çekilir (`kelime_cek`).
    Q_INVOKABLE void kelimeCek(const QString& katliAnahtar);
    // Kelime notu Anytype'ta düz metinle gösterilemiyor (K30): Okur'da salt okunur. Açılışta servisin durumundan yüklenir.
    Q_INVOKABLE bool kelimeNotuSaltOkunur(const QString& notAnahtari) const { return kelimeSaltOkunur_.contains(notAnahtari); }
    // Kelime sayfasının durumu (Görev 9, K11; AnytypeServisi::isDurumu, açılışta kelimeDurumlari): katlı anahtar →
    // "esitleniyor" | "esitli" | "bagliDegil" | "bekliyor" (EsitlemeNoktasi adları; "bekliyor": Anytype'a yazılamıyorken kuyrukta,
    // A2-36). Bilinmiyorsa (iş görülmedi, sayfa yok) ya da
    // Anytype kurulmamışsa boş: Lügat paneli nokta göstermez. Değişince kelimeDurumlariDegisti.
    Q_INVOKABLE QString kelimeDurumu(const QString& anahtar) const;
    // Yalnız QML sınamaları: servisten gelmiş gibi (boş durum siler).
    void sinamaKelimeDurumu(const QString& anahtar, const QString& durum);
    void sinamaKelimeDurumlariniSil();
    void sinamaKelimeSaltOkunur(const QStringList& notlar);
    // Okur kayıtları değişti (VeriVekili::anytypeKayitlariDegisti). Anytype iş parçacığı yoksa sessizce geçilir.
    void kayitlarDegisti();
    // Yalnız okuma değişti (VeriVekili::okumaKayitlariDegisti; VeriVekili::okumaDegisti başka şeydir: canlı okuma durumu).
    // Anytype iş parçacığı yoksa sessizce geçilir.
    void okumaDegisti();
    // Okuyucu kitabı kapattı ya da penceresi pasifleşti (OkuyucuDenetleyici::kitapKapandi, okumaPasiflesti): kitabın son
    // okuması kısmayı beklemeden Anytype'a gider. Anytype iş parçacığı yoksa sessizce geçilir.
    Q_INVOKABLE void kitapKapandi(const QString& kitap);

    // C++ (sonraki görevler): iş ekler; işleyici kaydı baslat'tan önce de yapılabilir.
    void isEkle(const AnytypeIsi& is);
    // Defter'in notu Okur kaydına yazıldı (VeriVekili::defterNotuYazildi): biçimli metin Anytype'a gönderilir.
    void defterNotuYazildi(const QString& kitap, const QString& anahtar, const QString& metin);
    // Kelime notu yazıldı ya da silindi (VeriVekili::kelimeNotuDegisti). Anytype iş parçacığı yoksa sessizce geçilir.
    void kelimeNotuDegisti(const QString& katliAnahtar);
    void isleyiciEkle(const QString& tur, AnytypeServisi::Isleyici isleyici);

signals:
    void oturumDegisti();
    // kaydediyor değişti; true'ya dönüşte (kaydetme başladı) okuyucu o andaki konumu hemen yazar.
    void kaydediyorDegisti();
    void oturumKarariDegisti();   // oturumKarari değişti (dinleyenler değeri okur)
    // Kaydetmeyen kipe geçilmek üzere (kaydediyor hâlâ true): bekleyen metinler şimdi yazılsın (Defter, P25). Veri
    // servisinin kapısı bundan sonra kuyruğa konan yazımlardan sonra kapanır.
    void kaydetmeBitiyor();
    // Bu cihazdan kapanması istendi (isteyen cihazın adı); uyarı süresi sonunda kapanisHazir gelir.
    void kapanmaIstendi(const QString& cihazAdi);
    // Uyarı süresi doldu, bekleyen yazımlar bitti, oturum bırakıldı: pencere kapanabilir (Main.qml kapatır).
    void kapanisHazir();
    void durumDegisti();
    void aktarimDegisti();
    void alanDegisti();
    void gostergeDegisti();
    void esitlemeBilgisiDegisti();
    void kuruluDegisti();
    void motorSurumuDegisti();
    void ifadeOnayiDegisti();
    void ifadeSaklamasiDegisti();
    // Yeni hesabın 12 kelimelik ifadesi: yalnız kurulum ekranı gösterir; ekranda saklanmaz (özellik, ayar, günlük yok).
    void ifadeHazir(const QString& ifade);
    void hataOlustu(const QString& metin);
    void sonHataDegisti();
    void yuklenmemisDegisti();
    void ciftUyarilariDegisti();
    void kelimeBeklemesiDegisti();
    void cikisBeklemesiDegisti();
    void arapcaYaziTipiDegisti();
    // Anytype'taki değişiklik `not` kayıtlarına yazıldı (AnytypeServisi::notlarDegisti).
    void notlarDegisti(const QString& kitap, const QStringList& anahtarlar);
    // Anytype'taki kelime notu düzenlemesi `sozcuk_notu` kayıtlarına yazıldı (AnytypeServisi::sozlukDisaridanYazildi).
    void sozlukDisaridanYazildi(const QStringList& notlar);
    // Salt okunur kelime notlarının kümesi değişti (kelimeNotuSaltOkunur).
    void kelimeNotlariDegisti();
    // Defter'in yerel kaydı (biçimli notlar, sayfadaki bölümler) Anytype'tan yenilendi: panel yeniden okur.
    void defterDegisti(const QString& kitap);
    // Kelime sayfalarının durumu değişti (kelimeDurumu).
    void kelimeDurumlariDegisti();

private:
    void servisiKur();
    // Çalışan servisi bırakır (süren iş bitince kapanır); iş parçacığı bitince aynı veri diziniyle yenisi kurulur.
    void servisiYenile();
    QThread* servisiBirak();   // servis_ ve is_ boşalır; dönen iş parçacığı kapanıyor
    void aynayiSifirla();
    void acilamadiAyarla(const QString& neden);
    void sirasiyla(std::function<void(AnytypeServisi*)> f);
    void oturumAyarla(const QString& durum, const QString& ad, bool devralindi = false);
    void aktarimAyarla(int biten, int toplam);
    void kelimeAktarimAyarla(int biten, int toplam);
    bool kelimeAktariliyor() const { return aktarimToplam_ <= 0 && kelimeToplam_ > 0; }
    std::pair<int, int> gorunenAktarim() const
    {
        return kelimeAktariliyor() ? std::pair{kelimeBiten_, kelimeToplam_} : std::pair{aktarimBiten_, aktarimToplam_};
    }
    void beklemeAyarla(int durum);
    void alanAyarla(int sorun, bool ikiAlan);
    void cevrimdisiAyarla(bool cevrimdisi);
    void yuklenmemisAyarla(int n);
    void ciftUyarilariAyarla(const QStringList& l);
    void kelimeBeklemesiAyarla(bool b);
    void bekleyenAyarla(int bekleyen, qint64 sonEsitleme, int guncellemeBekleyen = 0);
    void bekleyenKelimeAyarla(int n);
    void sonHataAyarla(const QString& metin);
    void kelimeDurumuAyarla(const QString& anahtar, const QString& durum);
    void kelimeDurumlariniAyarla(const QHash<QString, QString>& durumlar);
    void kelimeSaltOkunurAyarla(const QStringList& notlar);
    void gostergeyiGuncelle();
    void ifadeSaklamasiAyarla(bool kalici, bool yenidenGir);
    void yazmaKapisiAyarla(int neden);
    void cikisBeklemesiAyarla(bool bekliyor, int kalan);
    void arapcaYaziTipiDurumuAyarla(bool acik, const QString& uygulama, const QString& hata);

    QString veriDizini_;
    QThread* kapanan_ = nullptr;   // servisiYenile'nin bıraktığı, henüz bitmemiş iş parçacığı
    std::shared_ptr<AnytypeServisi::SirYuvasi> sirYuvasi_;
    QString onayAnahtari_;         // ifade onayının ayar adı: kurulumun sahibine göre (sahipBelli)
    QThread* is_ = nullptr;
    AnytypeServisi* servis_ = nullptr;
    quint64 nesil_ = 0;
    Durum durum_ = Kurulmamis;
    bool kurulu_ = false;
    bool kuruluBelli_ = false;
    bool acilamiyor_ = false;
    bool ifadeOnaylandi_ = true;
    bool ifadeKalici_ = true;
    bool yenidenGir_ = false;
    QString motorSurumu_;
    QString sonHata_;
    int aktarimBiten_ = 0, aktarimToplam_ = 0, bekleme_ = 0;
    int kelimeBiten_ = 0, kelimeToplam_ = 0;   // kelime ilk aktarımı (Görev 8)
    int alanSorunu_ = 0;
    bool ikiAlan_ = false;
    bool cevrimdisi_ = false;
    int yuklenmemis_ = 0;
    int yoklamaNesli_ = 0;
    QStringList ciftUyarilari_;
    QHash<QString, QString> kelimeDurumlari_;   // Görev 9: katlı anahtar → EsitlemeNoktasi durumu
    QSet<QString> kelimeSaltOkunur_;
    bool kelimeBeklemesi_ = false;
    int bekleyen_ = 0;
    int bekleyenKelime_ = 0;
    int guncellemeBekleyen_ = 0;
    int yazmaKapisi_ = 0;
    int gostergeSayisi_ = 0;
    int okurCekmesi_ = 0;              // VeriVekili'den; servis kurulunca verilir
    bool cikisBekleniyor_ = false;
    int cikisKalan_ = -1;
    bool cikisBirakildi_ = false;      // kullanıcı "Vazgeç" dedi (bekleme bitişi çıkış sayılmaz)
    bool arapcaYaziTipi_ = false;
    QString anytypeUygulamasi_ = QStringLiteral("yok");
    QString arapcaYaziTipiHatasi_;
    qint64 sonEsitleme_ = 0;
    anytype::GostergeSuzgeci suzgec_;
    QElapsedTimer gostergeSaati_;
    QTimer* gostergeZamani_ = nullptr;
    anytype::Gosterge gosterge_ = anytype::Gosterge::Kurulmadi;
    QString aciklama_ = anytype::gostergeAciklamasi(anytype::Gosterge::Kurulmadi, {}, {});
    QString baslik_ = anytype::gostergeBasligi(anytype::Gosterge::Kurulmadi);
    QString ad_ = anytype::gostergeAdi(anytype::Gosterge::Kurulmadi);   // gosterge(): M-2 kaydetmeyen kipte "bekliyor"
    QString oturumDurumu_ = QStringLiteral("serbest");
    QString baskaCihazAdi_;
    bool devralindi_ = false;   // "kapatiliyor"da oturum başka cihaza geçti
    bool oturumKarari_ = true;  // oturumKarari()
    QTimer* kararSaati_ = nullptr;
    void kararVer();
    void servisOturumunuBagla(AnytypeServisi* s);
    void servisOturumu(int durum, const QString& ad, bool devralindi);
    AnytypeServisi::SirFabrikasi sirFabrikasi_;
    std::function<void(AnytypeServisi::Ayar&)> ayarDegistirici_;
    QList<QPair<QString, AnytypeServisi::Isleyici>> bekleyenIsleyiciler_;
    std::function<void(const QString&, const QString&)> sinamaKancasi_;
};

}  // namespace kelam
