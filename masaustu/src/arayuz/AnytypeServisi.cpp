#include "arayuz/AnytypeServisi.h"

#include "arayuz/AnytypeEsitleyici.h"
#include "arayuz/HerkulAnlamDeposu.h"
#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnytypeGostergesi.h"
#include "cekirdek/anytype/AnytypeUygulamasi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/MotorBulucu.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/HesapBagi.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"

#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSet>
#include <QSysInfo>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <iterator>

using namespace Qt::StringLiterals;

static_assert(kelam::SAYFA_BLOK_BUTCESI == kelam::anytype::SayfaYazici::VARSAYILAN_BLOK_BUTCESI,
    "AnytypeServisi::Ayar::sayfaBlokButcesi varsayılanı SayfaYazici ile aynı olmalı");

namespace kelam {

namespace {
Q_LOGGING_CATEGORY(lcAnytypeServisi, "kelam.anytype.servis")

const QString SIR_IFADE = u"anytype-ifadesi"_s;
const QString SIR_ANAHTAR = u"anytype-api-anahtari"_s;
// Eksiz (damgadan önceki) sırların sahibinin etiketi (sır değil): yerel depo silinse de o ifade başka bir hesaba bağlanmaz.
const QString SIR_SAHIP = u"anytype-sahibi"_s;
const QString ANAHTAR_HESAP = u"anytype.hesap"_s;
const QString ANAHTAR_ALAN = u"anytype.alan"_s;
const QString ANAHTAR_TUR = u"anytype.tur.kitap"_s;
const QString ANAHTAR_TUR_KELIME = u"anytype.tur.kelime"_s;
// Bu alanda tam görülen şema: 1 kitap, 2 kitap + kelime (C3). Kelime şeması eksikken 2 ise beklemeden yeniden açılır.
const QString ANAHTAR_SEMA_SURUM = u"anytype.sema.surum"_s;
// I5: kelime şeması beklemesinin başı (epoch ms; alana bağlı "anytype.sema" öneki altında, yeniden açılışta korunur).
const QString ANAHTAR_SEMA_BEKLEME = u"anytype.sema.bekleme"_s;
// K4: Durum bu alanda Kitap türüne eklendi ("1"; alana bağlı "anytype.sema" öneki altında).
const QString ANAHTAR_DURUM_TURDE = u"anytype.sema.durum-turde"_s;
// m2: kelime şeması açılamadığında yeniden deneme: 30 sn'den başlayıp ikiye katlanır, en çok 30 dk.
constexpr qint64 SEMA_HATA_TABANI_MS = 30'000;
constexpr qint64 SEMA_HATA_TAVANI_MS = 30LL * 60 * 1000;
// Okuma şeması hazır değilken yazılmaya başlanmış (Durum'suz) kitap sayfaları: + bookId. Şema hazır olunca kuyruğa girip silinir;
// `anytype.sema.` önekiyle alana bağlıdır.
const QString ONEK_DURUMSUZ = u"anytype.sema.durumsuz."_s;
const QString ONEK_OZELLIK = u"anytype.ozellik."_s;
const QString& ONEK_KUYRUK = anytype::kelime_durum::KUYRUK_ONEKI;   // R1-m5: tek sabit (kelimeVerisiniDoldur okur)
const QString ANAHTAR_OTURUM_NESNE = u"anytype.oturum.nesne"_s;
const QString ANAHTAR_CIHAZ_YEDEK = u"anytype.cihaz"_s;
const QString ANAHTAR_CIHAZ = u"cihaz.kurulum"_s;   // VeriServisi'nin kurulum kimliği (Hlc cihazı)
// Alanın ilk eşitlemesi bitti ya da alan/hesap bu cihazda açıldı (ilk aktarım beklemez).
const QString ANAHTAR_ALAN_ESITLENDI = u"anytype.alan.esitlendi"_s;
// Gönderilen, sonucu daha bilinmeyen alan açma isteği: {hesap, an (epoch ms)}.
const QString ANAHTAR_ALAN_ACMA = u"anytype.alan.acma"_s;
// Saklanan alanın Anytype hesabı; yalnız araya başka hesap girince yazılır, yoksa alan açık hesabındır.
const QString ANAHTAR_ALAN_HESABI = u"anytype.alan.hesap"_s;
// Arapça yazı tipi seçeneği ("1" ya da yok). Bilgisayara aittir, hesaba değil: bilerek `anytype.` önekinin dışında (Okur hesabı
// değişince o önek önceki sahibin kasasına kalkar). Yalnız kapatınca ve hesaptan çıkınca silinir.
const QString ANAHTAR_ARAPCA_YAZI_TIPI = u"cihaz.anytype_arapca_yazi_tipi"_s;
// "Kitaplar" alanı beklemesinin başı (epoch ms): Okur kısa kısa açılsa da süre dolar (P30). Alan hazır olunca silinir.
const QString ANAHTAR_ALAN_BEKLEME = u"anytype.alan.bekleme"_s;
// Alan değişince silinen, alana bağlı durum anahtarları (önek). Defter kaydı, önceki sürümler, kuyruk ve Kubbealtı önbelleği
// kalır. Kelime kayıtları da alana bağlıdır (C2, A2-3): eski alanın kelime sayfa kimlikleri, Lügat'ı, türü ve şema sürümü.
const QStringList ALANA_BAGLI_ONEKLER{u"anytype.esitlenen."_s, u"anytype.aktarim."_s, u"anytype.sayfa."_s, u"anytype.cift."_s,
    u"anytype.sayfadakiler."_s, u"anytype.kelime."_s, anytype::LugatKoleksiyonu::DURUM, ANAHTAR_TUR_KELIME,
    u"anytype.esitlenen-kelime."_s, u"anytype.sema."_s};
// Hesaptan çıkışta kalan yerel kayıtlar: nota bağlı olanlar (I1: Defter'in biçimli notları, "Önceki sürüm"ler, iş kuyruğu) ve
// sözlüğe bağlı Kubbealtı önbelleği (K13; anahtar adı Android ile aynı).
const QStringList CIKISTA_KALAN{anytype::defter_kaydi::NOT_ONEKI, anytype::defter_kaydi::ONCEKI_ONEKI, ONEK_KUYRUK,
    u"anytype.kubbealti."_s, anytype::hesap_bagi::DONUS /* dönüş koruması çıkışla kalkmaz */};
const QStringList ALANA_BAGLI_ANAHTARLAR{u"anytype.oturum.nesne"_s, u"anytype.alan.esitlendi"_s};
constexpr int ALAN_TAMAM_SAYISI = 3;   // ardışık yoklama: geçici "synced" yanıltmasın (Aşama 0)
constexpr int ALAN_HAZIRLIK_DENEMESI = 3;   // beklenen alanın hazırlığı bu kadar kez düşerse Hata
constexpr int ALAN_GECICI_DENEMESI = 5;     // art arda geçici hata sınırı: 5, 10, 20, 40 sn arayla

// Alan hazırlığında düşen JSON API isteğinin HTTP kodu; yanıt yoksa 0.
int httpKodu(const QString& hata)
{
    static const QRegularExpression re(uR"(^JSON API [A-Z]+ \S+: HTTP (\d{3})\b)"_s);
    return re.match(hata).captured(1).toInt();
}
bool kimliksizYanit(const QString& hata) { return hata.endsWith(u"yanıtta id yok"_s); }
// Yeniden denemek düzeltebilir: 5xx, sınır aşımı (429), belirsiz sonuç (yanıt yok, bozuk yanıt) ya da az önce çöken motor.
bool geciciHata(const QString& hata)
{
    const int kod = httpKodu(hata);
    return kimliksizYanit(hata) || hata.startsWith(u"JSON API: açık hesap yok"_s) || (hata.startsWith(u"JSON API "_s) && (kod == 0 || kod == 429 || kod >= 500));
}

// Kullanıcının değişikliği olmayan işler: çekmeler ve kapıyı bekleyen kayıt yazımları (gösterge sayısı ve çıkış beklemesi saymaz).
bool arkaPlanIsi(const QString& tur)
{
    return tur == KITAP_CEK_ISI || tur == KELIME_CEK_ISI || tur == KITAP_KAYDI_ISI || tur == KELIME_KAYDI_ISI;
}

// Sayfa açabilen işler: alanın ilk eşitlemesi beklenirken çalışmaz.
bool sayfaAcabilir(const QString& tur)
{
    return tur == KITAP_SAYFASI_ISI || tur == NOT_YAZ_ISI || tur == CIFT_BIRLESTIR_ISI || tur == KELIME_SAYFASI_ISI;
}
const QString ALAN_ADI = u"Kitaplar"_s;
const QString TUR_ANAHTARI = u"okur_kitap"_s;
// Okuma şeması (C8): KITAP_OZELLIKLERI'ne girmez (kitap şemasının sayısı ve Android'in okuduğu tablo değişmez).
const QString DURUM_OZELLIGI = u"okur_durum"_s;
const QStringList DURUM_SECENEKLERI{u"Okunuyor"_s, u"Bitti"_s};
const QString KELIME_TURU_ANAHTARI = u"okur_kelime"_s;

constexpr qint64 BEKLEME_MS[] = {1000, 5000, 30000, 120000};
// İşleyici "bu iş şimdilik yapılamaz" dediğinde (sayfa daha yeni bir Okur'un): yeni veri gelene, uygulama yeniden
// açılana ya da bu süre dolana dek beklenir (her 120 sn'de bütün sayfa okunmasın).
constexpr qint64 PARK_MS = 6LL * 3600 * 1000;
constexpr int YENIDEN_BASLATMA_SINIRI = 3;
constexpr qint64 YENIDEN_BASLATMA_PENCERESI_MS = 10 * 60 * 1000;

// Kitap türünün özellikleri (tasarım §6.1). bolum: "hidden" | "featured" | "".
struct OzellikTanimi {
    const char* anahtar;
    const char* ad;
    const char* bicim;
    const char* bolum;
};
const OzellikTanimi KITAP_OZELLIKLERI[] = {
    {"okur_kitap_kimligi", "Okur kitap kimliği", "text", "hidden"},
    {"okur_yazar", "Yazar", "text", "featured"},
    {"okur_ilerleme", "İlerleme (%)", "number", "featured"},
    {"okur_baslama", "Başlama tarihi", "date", ""},
    {"okur_son_okuma", "Son okuma", "date", "featured"},
    {"okur_bitirme", "Bitirme tarihi", "date", ""},
    {"okur_okuma_sayisi", "Okuma sayısı", "number", ""},
    {"okur_favori", "Favori", "checkbox", ""},
    {"okur_not_sayisi", "Not sayısı", "number", ""},
    {"okur_vurgu_sayisi", "Vurgu sayısı", "number", ""},
    {"okur_yer_imi_sayisi", "Yer imi sayısı", "number", ""},
    {"okur_kelime_sayisi", "Bakılan kelime sayısı", "number", ""},
    {"okur_esleme", "Okur eşleme kaydı", "text", "hidden"},
    // Kaydın parçaları (EslemeKaydi::PARCA_SAYISI - 1): yalnız değişen parça yazılır (nesne geçmişi büyümesin).
    {"okur_esleme_1", "Okur eşleme kaydı 1", "text", "hidden"},
    {"okur_esleme_2", "Okur eşleme kaydı 2", "text", "hidden"},
    {"okur_esleme_3", "Okur eşleme kaydı 3", "text", "hidden"},
    {"okur_esleme_4", "Okur eşleme kaydı 4", "text", "hidden"},
    {"okur_esleme_5", "Okur eşleme kaydı 5", "text", "hidden"},
    {"okur_esleme_6", "Okur eşleme kaydı 6", "text", "hidden"},
    {"okur_esleme_7", "Okur eşleme kaydı 7", "text", "hidden"},
    {"okur_esleme_8", "Okur eşleme kaydı 8", "text", "hidden"},
    {"okur_esleme_9", "Okur eşleme kaydı 9", "text", "hidden"},
    {"okur_esleme_10", "Okur eşleme kaydı 10", "text", "hidden"},
    {"okur_esleme_11", "Okur eşleme kaydı 11", "text", "hidden"},
    {"okur_esleme_12", "Okur eşleme kaydı 12", "text", "hidden"},
    {"okur_esleme_13", "Okur eşleme kaydı 13", "text", "hidden"},
    {"okur_esleme_14", "Okur eşleme kaydı 14", "text", "hidden"},
    {"okur_esleme_15", "Okur eşleme kaydı 15", "text", "hidden"},
};
static_assert(std::size(KITAP_OZELLIKLERI) == 12 + anytype::EslemeKaydi::PARCA_SAYISI,
    "eşleme kaydının bütün parçaları kitap türünde tanımlı olmalı");
// Kelime türünün özellikleri (plan Global; tasarım §6.3). okur_esleme ve okur_favori kitapla ortaktır (alanda bir kez).
const OzellikTanimi KELIME_OZELLIKLERI[] = {
    {"okur_kelime_anahtari", "Okur kelime anahtarı", "text", "hidden"},
    {"okur_esleme", "Okur eşleme kaydı", "text", "hidden"},
    {"okur_tdv_listesi", "TDV Listesinde", "checkbox", "featured"},
    {"okur_favori", "Favori", "checkbox", ""},
    {"okur_ilk_bakis", "İlk bakış", "date", ""},
    {"okur_son_bakis", "Son bakış", "date", "featured"},
    {"okur_bakis_sayisi", "Bakış sayısı", "number", ""},
};
// Lügat koleksiyonunun gizli özellikleri: türde değil, yalnız koleksiyon nesnesinde (LugatKoleksiyonu).
const OzellikTanimi LUGAT_OZELLIKLERI[] = {
    {"okur_lugat", "Okur Lügat koleksiyonu", "checkbox", "hidden"},
    {"okur_lugat_kurulum", "Okur Lügat kurulumu", "number", "hidden"},
};
// Kelime şemasının bütün özellikleri (C3): önce Kelime türününkiler, sonra Lügat'ınkiler.
QList<const OzellikTanimi*> kelimeSemasi()
{
    QList<const OzellikTanimi*> l;
    for (const OzellikTanimi& o : KELIME_OZELLIKLERI)
        l << &o;
    for (const OzellikTanimi& o : LUGAT_OZELLIKLERI)
        l << &o;
    return l;
}

QString kodla(const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }

void bekleMs(int ms)
{
    QEventLoop d;
    QTimer::singleShot(ms, &d, &QEventLoop::quit);
    d.exec();
}
}  // namespace

// Bir iş ya da kurulum sürerken yeniden girişi engeller; bitince ertelenmiş istekler için bakım planlar.
class AnytypeServisi::Mesgul {
public:
    explicit Mesgul(AnytypeServisi* s) : s_(s) { s_->mesgul_ = true; }
    ~Mesgul()
    {
        s_->mesgul_ = false;
        // Her işten sonra bakım: ertelenen istekler, kalıcı kuyruk ve zamanlayıcı (Hata/Kurulmamis → Hazir
        // geçişlerinde de) yeniden değerlendirilir. Bakım yeni iş bulamazsa yeniden planlamaz (döngü yok).
        s_->planla();
    }
    Mesgul(const Mesgul&) = delete;
    Mesgul& operator=(const Mesgul&) = delete;

private:
    AnytypeServisi* s_;
};

bool AnytypeServisi::oturumOrtamdan()
{
    return qEnvironmentVariable("KELAM_OTURUM_KAPI") != QLatin1String("0");
}

anytype::AgKipi AnytypeServisi::agKipiOrtamdan()
{
    return qEnvironmentVariable("KELAM_ANYTYPE_AG") == QLatin1String("yerel") ? anytype::AgKipi::YalnizYerel
                                                                              : anytype::AgKipi::Varsayilan;
}

QString AnytypeServisi::motorDizini(const QString& veriDizini, const QString& ek)
{
    return QDir(veriDizini).filePath(u"anytype"_s + ek);
}

AnytypeServisi::AnytypeServisi(Ayar ayar, QObject* ebeveyn) : QObject(ebeveyn), ayar_(std::move(ayar))
{
    saat_.start();
    zaman_ = new QTimer(this);
    zaman_->setSingleShot(true);
    connect(zaman_, &QTimer::timeout, this, &AnytypeServisi::bakim);
    kapanisSaati_ = new QTimer(this);
    kapanisSaati_->setSingleShot(true);
    connect(kapanisSaati_, &QTimer::timeout, this, &AnytypeServisi::kapanisUyarisiBitti);
    denemeSaati_ = new QTimer(this);
    denemeSaati_->setSingleShot(true);
    connect(denemeSaati_, &QTimer::timeout, this, [this] {
        if (kapaniyor_)
            return;
        if (mesgul_)
            return denemeSaati_->start(1000);
        if (!acildi_)
            baslat();
        else if (ifadeBekleniyor_)
            denemeyiSurdur();
    });
    ifadeSaati_ = new QTimer(this);
    ifadeSaati_->setSingleShot(true);
    connect(ifadeSaati_, &QTimer::timeout, this, [this] {
        if (!sir_->bekleyeniYaz())
            ifadeYazilamadi(sir_->sonHata());
    });
    acilisMs_ = ayar_.acilis > 0 ? ayar_.acilis : QDateTime::currentMSecsSinceEpoch();
    anytypeEsitlendi_ = ayar_.ag != anytype::AgKipi::Varsayilan;   // ağsız kip: beklenecek eşitleme yok
    okurCekmesi_ = ayar_.okurCekmesiBekle ? OkurCekmesiBekleniyor : OkurCekmesiBitti;
    // Kendi Kulliyat örneği: kurma okuyucunun külliyat önbelleği ve kilidiyle çekişmez, bitince belleği bırakılır.
    herkul_ = std::make_unique<HerkulAnlamDeposu>(
        [] { return std::make_shared<const Kulliyat>(ortakKulliyat()->kok()); },
        ayar_.herkulOnbellegi.isEmpty() ? QDir(Kaynaklar::onbellekDizini()).filePath(HERKUL_ANLAM_DOSYASI)
                                        : ayar_.herkulOnbellegi);
    // Kitap sayfası yazımı (tasarım §6.1, §7.4) ve not eşitlemesi (§7.9); işleri Task 7 ve 8 kuyruğa koyar.
    isleyiciler_.insert(KITAP_SAYFASI_ISI, [this](anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata) {
        return kitapSayfasiYaz(istemci, is.anahtar, is, hata);
    });
    for (const QString& tur : {KITAP_CEK_ISI, NOT_YAZ_ISI, KITAP_KAYDI_ISI})
        isleyiciler_.insert(tur, [this](anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata) {
            return notlariEsitle(istemci, is, hata);
        });
    isleyiciler_.insert(CIFT_BIRLESTIR_ISI, [this](anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata) {
        return ciftBirlestir(istemci, is, hata);
    });
    // Kelime sayfası (Görev 5; AnytypeKelimeIsleri.cpp).
    isleyiciler_.insert(KELIME_SAYFASI_ISI, [this](anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata) {
        return kelimeSayfasiYaz(istemci, is, hata);
    });
    // Kelime notlarının Anytype'tan çekilmesi (Görev 7; AnytypeKelimeIsleri.cpp).
    for (const QString& tur : {KELIME_CEK_ISI, KELIME_KAYDI_ISI})
        isleyiciler_.insert(tur, [this](anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata) {
            return kelimeNotlariniCek(istemci, is, hata);
        });
    if (ayar_.kendiliginden)
        esitleyiciKur();
}

void AnytypeServisi::esitleyiciKur()
{
    AnytypeEsitleyici::Baglam b;
    b.depo = [this] { return depo_.get(); };
    b.acik = [this] {
        return depo_ && onayli_ && oturumVar_ && !kapaniyor_ && !bekleyenVar()
            && (durum_ == AnytypeDurumu::Hazir || durum_ == AnytypeDurumu::Esitleniyor) && oturumYazabilir();
    };
    b.isEkle = [this](const AnytypeIsi& is) { isEkle(is); };
    b.devamEkle = [this](const AnytypeIsi& is) { devamEkle(is); };
    b.isVar = [this](const QString& tur, const QString& anahtar) {
        return std::any_of(kuyruk_.begin(), kuyruk_.end(),
            [&](const Is& j) { return j.is.tur == tur && j.is.anahtar == anahtar; });
    };
    b.kitapVar = [](const QString& kitap) {
        try {
            return ortakKulliyat()->kitap(kitap).has_value();
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeServisi) << "Külliyat okunamadı:" << e.what();
            return false;
        }
    };
    b.sayfalar = [this](QString* hata) -> std::optional<QList<AnytypeEsitleyici::SayfaBilgisi>> {
        QList<AnytypeEsitleyici::SayfaBilgisi> l;
        if (sinamaSayfalar_)
            return sinamaSayfalar_();
        if (!istemci_ || alan_.isEmpty())
            return l;
        QString h;
        const QString kimlik = anytype::SayfaYazici::OZELLIK_KITAP;
        const QJsonArray satirlar = istemci_->ara(alan_, kitapTuru_, {}, &h, {kimlik, u"last_modified_date"_s});
        if (!h.isEmpty()) {
            *hata = h;
            return std::nullopt;
        }
        for (const QJsonValue& v : satirlar) {
            const QJsonObject o = v.toObject();
            l << AnytypeEsitleyici::SayfaBilgisi{o.value(u"id"_s).toString(),
                o.value(u"properties"_s).toObject().value(kimlik).toString(),
                anytype::tarihOzelligi(o, u"last_modified_date"_s).value_or(0)};
        }
        return l;
    };
    // Görev 7, K37: Kelime sayfalarının tek hafif sorgusu (kelime şeması bu alanda yokken boş).
    b.kelimeSayfalari = [this](QString* hata) -> std::optional<QList<AnytypeEsitleyici::SayfaBilgisi>> {
        QList<AnytypeEsitleyici::SayfaBilgisi> l;
        if (sinamaKelimeSayfalari_)
            return sinamaKelimeSayfalari_();
        if (!istemci_ || alan_.isEmpty() || !kelimeSemasiHazir_)
            return l;
        QString h;
        const QJsonArray satirlar = istemci_->ara(alan_, u"okur_kelime"_s, {}, &h, {u"last_modified_date"_s});
        if (!h.isEmpty()) {
            *hata = h;
            return std::nullopt;
        }
        for (const QJsonValue& v : satirlar)
            l << AnytypeEsitleyici::SayfaBilgisi{v.toObject().value(u"id"_s).toString(), {},
                anytype::tarihOzelligi(v.toObject(), u"last_modified_date"_s).value_or(0)};
        return l;
    };
    b.saat = [this] { return simdi(); };
    b.simdi = [] { return QDateTime::currentMSecsSinceEpoch(); };
    b.aktarim = [this](int biten, int toplam) { emit aktarimDegisti(biten, toplam); };
    b.kelimeAktarim = [this](int biten, int toplam) { emit kelimeAktarimDegisti(biten, toplam); };
    b.herkulParmakIzi = [this]() -> std::optional<QByteArray> {
        if (sinamaIzVar_) return sinamaIz_;
        if (sinamaHerkul_) return sinamaHerkul_() ? std::optional<QByteArray>("sinama") : std::nullopt;
        if (!herkul_ || !herkul_->al()) return std::nullopt;   // al(): kurulmuyorsa kurmayı başlatır
        return herkul_->parmakIzi();
    };
    b.alanHazir = [this] { return alanEsitlendi(); };
    b.okurCekti = [this] { return okurCekmesi_ == OkurCekmesiBitti; };   // M-1
    b.bekleme = [this](int durum) { emit aktarimBeklemesi(durum); };
    b.ertelemeMs = ayar_.esitlemeErtelemeMs;
    b.cekmeAraligiMs = ayar_.cekmeAraligiMs;
    b.okumaKismaMs = ayar_.okumaKismaMs;
    b.alanYoklamaMs = ayar_.alanYoklamaMs;
    b.alanTavanMs = ayar_.alanTavanMs;
    esitleyici_ = std::make_unique<AnytypeEsitleyici>(std::move(b));
}

// Alanın eşitleme durumu ağın olmadığını mı söylüyor: göstergenin "çevrimdışı"sı ve "Yeni alan aç"ın "bağlanılamıyor"u aynı
// tanımı kullanır (düzeltme turu 1, minor 5).
static bool agYok(const QString& durum) { return durum == u"offline"_s || durum == u"connecting"_s; }

// `GET /v2/spaces/{id}/sync` yanıtı: eşitlenmiş ve bekleyen nesne yok; ağsız alanın bekleyecek bir şeyi yoktur.
enum class AlanOkumasi { Hayir, Esitlendi, Agsiz };
static AlanOkumasi alanOkumasi(const QJsonObject& y);
// Ardışık "eşitlendi" sayacı (Aşama 0: üç ardışık synced okuması; ağsız alan hemen): ilk eşitleme kapısı ve çıkış beklemesi.
static int tamamSayaci(int onceki, AlanOkumasi okuma)
{
    return okuma == AlanOkumasi::Agsiz ? ALAN_TAMAM_SAYISI : okuma == AlanOkumasi::Esitlendi ? onceki + 1 : 0;
}

static AlanOkumasi alanOkumasi(const QJsonObject& y)
{
    const QString durum = y.value(u"status"_s).toString();
    if (durum == u"local_only"_s)
        return AlanOkumasi::Agsiz;
    return durum == u"synced"_s && y.value(u"pending_object_count"_s).toInt(-1) == 0 ? AlanOkumasi::Esitlendi : AlanOkumasi::Hayir;
}

QJsonObject AnytypeServisi::alanEsitlemesi(const QString& alan)
{
    QString h;
    QJsonObject y = istemci_->istek("GET", u"/v2/spaces/"_s + kodla(alan) + u"/sync"_s, std::nullopt, &h).value_or(QJsonObject());
    const QString durum = y.value(u"status"_s).toString();
    if ((durum == u"synced"_s || durum == u"local_only"_s) && anytype::AnytypeIstemcisi::alanYukleniyor(y))
        y.insert(u"status"_s, u"syncing"_s);
    return y;
}

bool AnytypeServisi::ilkEsitlemeBekleniyor() const
{
    if (!esitleyici_ || !depo_ || ayar_.ag != anytype::AgKipi::Varsayilan)
        return false;
    try {
        return !depo_->durum(AnytypeEsitleyici::AKTARIM_DURUM) && !depo_->durum(ANAHTAR_ALAN_ESITLENDI);
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
        return false;
    }
}

AnytypeEsitleyici::Baglam::Alan AnytypeServisi::alanEsitlendi()
{
    using Alan = AnytypeEsitleyici::Baglam::Alan;
    if (!ilkEsitlemeBekleniyor())
        return Alan::Hazir;
    QJsonObject y;
    if (sinamaAlanEsitlemesi_)
        y = sinamaAlanEsitlemesi_();
    else if (istemci_ && !alan_.isEmpty())
        y = alanEsitlemesi(alan_);
    const AlanOkumasi okuma = alanOkumasi(y);
    alanTamam_ = okuma == AlanOkumasi::Agsiz ? ALAN_TAMAM_SAYISI : okuma == AlanOkumasi::Esitlendi ? alanTamam_ + 1 : 0;
    if (alanTamam_ < ALAN_TAMAM_SAYISI)
        return alanTamam_ > 0 ? Alan::Dogrulaniyor : Alan::Bekliyor;
    durumKaydet(ANAHTAR_ALAN_ESITLENDI, u"1"_s);
    planla();   // bekleyen sayfa işleri artık çalışabilir
    return Alan::Hazir;
}

void AnytypeServisi::sinamaVazgec()
{
    oturumVar_ = false;
    durumAyarla(AnytypeDurumu::Hata);
}

void AnytypeServisi::onayAyarla(bool onaylandi)
{
    if (onayli_.exchange(onaylandi) != onaylandi)
        QMetaObject::invokeMethod(this, &AnytypeServisi::planla, Qt::QueuedConnection);
}

void AnytypeServisi::kayitlarDegisti()
{
    if (!esitleyici_)
        return;
    esitleyici_->kayitlarDegisti();
    planla();
}

void AnytypeServisi::okumaDegisti()
{
    if (!esitleyici_)
        return;
    esitleyici_->okumaDegisti();
    planla();
}

void AnytypeServisi::kitapKapandi(const QString& kitap)
{
    if (!esitleyici_)
        return;
    esitleyici_->kitapKapandi(kitap);
    planla();
}

void AnytypeServisi::kitapCek(const QString& kitap)
{
    if (esitleyici_)
        esitleyici_->kitapCek(kitap);
}

void AnytypeServisi::kelimeCek(const QString& katliAnahtar)
{
    if (esitleyici_)
        esitleyici_->kelimeCek(katliAnahtar);
    else if (!katliAnahtar.isEmpty())
        devamEkle({KELIME_CEK_ISI, katliAnahtar, {}});
}

// Defter'de yazılmış, Anytype'a henüz gitmemiş biçimli metin; yalnız notun bugünkü hâliyse (metinsiz `not_yaz` işi:
// uygulama, kayıt yazılıp iş eklenmeden kapanmış).
static std::optional<QString> bekleyenDefterMetni(const Depo& depo, const QString& not_)
{
    const auto d = anytype::defter_kaydi::notOku(depo, not_);
    const auto k = depo.kayit(isaret_ns::NOT, not_);
    if (!d || !d->bekliyor || d->saltOkunur || !k || k->silindi || !k->doc)
        return {};
    return anytype::NotEsitleyici::guncel({Isaret::belgeden(not_, *k->doc, 0), k->hlc, false}, d->metin) ? std::optional(d->metin)
                                                                                                          : std::nullopt;
}

class AnytypeServisi::Sayfalar {
public:
    static anytype::SayfaYazici::Baglam baglam(AnytypeServisi* s)
    {
        anytype::SayfaYazici::Baglam b;
        b.durumOku = [s](const QString& a) { return s->depo_->durum(a); };
        b.durumYaz = [s](const QString& a, const QString& d) { s->durumKaydet(a, d); };
        // Yazım kapısı (§5.5): kaydetmeyen kipte ya da oturum belirsizken Anytype'a yazılmaz; her PATCH'ten önce sorulur.
        b.yazimIzni = [s] { return s->yazabilir(); };
        b.kitapTuru = s->kitapTuru_.isEmpty() ? TUR_ANAHTARI : s->kitapTuru_;
        b.blokButcesi = s->ayar_.sayfaBlokButcesi;
        // A2-31 R2 (Görev 8): eksik kayıtlı sayfa kelime dizini tamlanınca (aktarım bitince) ya da parçalar gelince yazılır.
        b.eksikKayitta = [s] { s->eksikKayitErtele(); };
        return b;
    }
};

void AnytypeServisi::guncelleBildir(const QString& anahtar, const QString& metin)
{
    isiBeklet_ = true;
    if (guncelleBildirildi_.contains(anahtar))
        return;
    guncelleBildirildi_.insert(anahtar);
    hataBildir(metin);
}

bool AnytypeServisi::kitapSayfasiYaz(anytype::AnytypeIstemcisi& istemci, const QString& kitap, const AnytypeIsi& devam,
    QString* hata, const std::optional<std::pair<QString, QString>>& not_)
{
    if (!depo_ || alan_.isEmpty()) {
        if (hata) *hata = u"kitap sayfası: depo ya da alan hazır değil"_s;
        return false;
    }
    anytype::SayfaYazici::Baglam b = Sayfalar::baglam(this);
    const std::shared_ptr<const Kulliyat> kulliyat = ortakKulliyat();
    const bool ilk = devam.tur == KITAP_SAYFASI_ISI && devam.veri.value(AnytypeEsitleyici::ILK).toBool();
    b.veri = [this, kulliyat, not_, ilk](const QString& k, QString* h) {
        auto v = anytype::SayfaYazici::kitapVerisi(*depo_, *kulliyat, k, h);
        if (v) {   // Görev 6 (K5, A2-25): kelime bağlantıları ve 🔤 listesi
            QString kh;
            anytype::SayfaYazici::kelimeVerisiniDoldur(*depo_, k, &*v, &kh);
            if (v->kelimeVerisiYok)
                qCWarning(lcAnytypeServisi) << "kitap sayfası: sözlük okunamadı, kelime listesine bu yazımda dokunulmuyor:" << kh;
            v->durumYazilir = okumaSemasiHazir_;   // C8: okuma şeması hazır değilken Durum yazılmaz
        }
        // İlk yazımın ek bölümleri `okunan_bolum`'a girmez: sayfaya yazılınca eşleme kaydı onları okunmuş sayar.
        if (v && ilk)
            v->okunan |= AnytypeEsitleyici::ekBolumler(*depo_, k, int(v->bolumler.size()));
        // Biçimli metin yalnız kaydın bugünkü metniyse; bayatsa kaydınki düz eklenir.
        if (v && not_)
            for (const Isaret& i : v->isaretler)
                if (i.anahtar == not_->first && anytype::NotEsitleyici::guncel({i, {}, false}, not_->second))
                    v->notBloklari.insert(i.anahtar, anytype::NotBloklari::bloklar(not_->second));
        return v;
    };
    if (!okumaSemasiHazir_)
        durumKaydet(ONEK_DURUMSUZ + kitap, u"1"_s);   // yazımdan önce: arada kesilirse de unutulmaz
    ++sayfaIsiSayisi_;
    anytype::SayfaYazici yazici(std::move(b));
    if (!yazici.yaz(istemci, alan_, kitap, hata)) {
        // Sayfa daha yeni bir Okur'un kaydını taşıyor: yazılmaz, iş kuyrukta bekler; kullanıcıya bir kez söylenir.
        if (yazici.guncellemeGerekli())
            guncelleBildir(kitap);
        return false;
    }
    // Parçalı yazım: bütçe doldu → aynı iş yeniden (kalıcı kuyrukta; kesilirse sonraki açılışta sürer).
    // Çalışan işe birleşilmez; bu iş başarıyla silinince yenisi (daha büyük sıra) kalır.
    if (yazici.devamVar())
        devamEkle(devam);
    return true;
}

bool AnytypeServisi::ciftBirlestir(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata)
{
    if (!depo_ || alan_.isEmpty()) {
        if (hata) *hata = u"çift birleştirme: depo ya da alan hazır değil"_s;
        return false;
    }
    const bool lugat = is.anahtar == u"lugat"_s;
    const bool kelime = is.anahtar.startsWith(u"kelime:"_s);
    if (!is.anahtar.startsWith(u"kitap:"_s) && !lugat && !kelime) {
        // Bilinmeyen sayfa türü (daha yeni bir Okur'un işi): iş kaybolmaz, uzun bekler.
        isiBeklet_ = true;
        if (hata) *hata = u"çift birleştirme bu sayfa türü için yok: "_s + is.anahtar;
        return false;
    }
    // A2-7 (I5): algılamadan ve yazımın kesintisiz açılmasından 2 dk sonra, alan eşitli ve yüklenmemiş nesne yokken.
    ciftBekcisi_.yazabilir(yazabilir(), simdi());
    const qint64 bekle = ciftBekcisiAtla_ ? 0
                                          : ciftBekcisi_.bekleme(is.anahtar, simdi(),
                                              sinamaAlanEsitlemesi_ ? sinamaAlanEsitlemesi_() : alanEsitlemesi(alan_));
    if (bekle > 0) {
        isiErtele(bekle);
        if (hata) *hata = u"çift birleştirme bekliyor (öbür cihazlar eşitlensin)"_s;
        return false;
    }
    if (kelime)
        return kelimeCiftiBirlestir(istemci, is, hata);
    if (lugat) {
        // K33: en eski Lügat kalır; fazlaların üyeleri ona geçer, fazla arşivlenir (kullanıcı görünümlüyse engel). A2-16: her
        // Lügat yazımından önce yazım izni; kapanırsa iş ertelenir (deneme sayılmaz).
        using LK = anytype::LugatKoleksiyonu;
        const LK::YazimIzni izin = [this] { return yazabilir(); };
        QStringList fazlalar;
        LK::Hazirlik hz = LK::Hazirlik::Hata;
        const QString kalan = LK::hazirla(istemci, alan_, *depo_, &fazlalar, hata, izin, &hz);
        if (hz == LK::Hazirlik::Izinsiz) {
            isiErtele(anytype::CiftBirlestirici::ERTELEME_MS);
            return false;
        }
        if (hz == LK::Hazirlik::Arsivde) {   // A2-15: birleştirilecek Lügat yok (kullanıcı arşivledi)
            ciftBekcisi_.bitti(is.anahtar);
            if (hata) hata->clear();
            return true;
        }
        if (kalan.isEmpty())
            return false;
        if (fazlalar.isEmpty()) {
            alanSil(LK::ENGEL);
            ciftBekcisi_.bitti(is.anahtar);
            return true;
        }
        LK::Sonuc ls;
        const bool tamam = LK::birlestir(istemci, alan_, kalan, fazlalar, *depo_, &ls, hata, izin);
        if (ls.ertele || (!tamam && hata && *hata == LK::IZINSIZ)) {
            isiErtele(anytype::CiftBirlestirici::ERTELEME_MS);
            return false;
        }
        if (tamam)
            ciftBekcisi_.bitti(is.anahtar);
        return tamam;
    }
    const QString kitap = is.anahtar.mid(6);
    anytype::CiftBirlestirici::Sonuc sonuc;
    const bool tamam = anytype::CiftBirlestirici::kitapBirlestir(istemci, alan_, kitap, Sayfalar::baglam(this), &sonuc, hata);
    if (sonuc.guncelle) {
        guncelleBildir(kitap);
        return false;
    }
    // Kalanın eksik kaydını onaracak kitap işi kelime dizini tamlanana dek ertelenmiş (A2-31 R2): birleştirme de bekler, onarım
    // denemesi sayılmaz (8a düzeltme 1, m2).
    if (sonuc.kalanOnarilmali && sonuc.arsivlenen.isEmpty() && kitapEksikErtelendi(kitap)) {
        isiErtele(EKSIK_KAYIT_ERTELEME_MS);
        if (hata) *hata = u"çift birleştirme: kalanın kaydı eksik, onarımı kelime dizinini bekliyor"_s;
        return false;
    }
    // Taşınan notlar bölümlerine (kayıt kalan sayfada); kalanın bozuk kaydını da kitap sayfası yazımı onarır.
    if (!sonuc.arsivlenen.isEmpty() || sonuc.kalanOnarilmali)
        isEkle({KITAP_SAYFASI_ISI, kitap, {}});
    // Onarılamayan kalan kaydı her dakika kitap_sayfasi + cift_birlestir döngüsü kurmasın (m7): birkaç denemeden sonra uzun bekler.
    if (sonuc.kalanOnarilmali && ++ciftOnarim_[kitap] > CIFT_ONARIM_SINIRI) {
        isiBeklet_ = true;
        return false;
    }
    if (!sonuc.kalanOnarilmali)
        ciftOnarim_.remove(kitap);
    if (sonuc.ertele) {
        isiErtele(anytype::CiftBirlestirici::ERTELEME_MS);
        return false;
    }
    if (tamam)
        ciftBekcisi_.bitti(is.anahtar);   // m-a: sonradan beliren yeni çift yeniden algılanıp beklesin
    return tamam;
}

QString AnytypeServisi::lugatHazirla(anytype::AnytypeIstemcisi& istemci, QString* hata, anytype::LugatKoleksiyonu::Hazirlik* sonuc)
{
    using LK = anytype::LugatKoleksiyonu;
    LK::Hazirlik yerel = LK::Hazirlik::Hata;
    if (!sonuc)
        sonuc = &yerel;
    *sonuc = LK::Hazirlik::Hata;
    if (!depo_ || alan_.isEmpty()) {
        if (hata) *hata = u"Lügat: depo ya da alan hazır değil"_s;
        return {};
    }
    // m-d: Depo hatası işten dışarı kaçmasın.
    const auto durumOku = [this](const QString& a) -> std::optional<QString> {
        try {
            return depo_->durum(a);
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << a << e.what();
            return std::nullopt;
        }
    };
    const bool arsivdeydi = durumOku(LK::DURUM_ARSIVDE).has_value();
    QStringList fazlalar;
    const QString lugat = LK::hazirla(istemci, alan_, *depo_, &fazlalar, hata, [this] { return yazabilir(); }, sonuc);
    if (durumOku(LK::DURUM_ARSIVDE).has_value() != arsivdeydi)
        ciftleriTara();   // A2-15: "Lügat Anytype'ta arşivde" uyarısı açılır/kapanır
    if (*sonuc == LK::Hazirlik::Izinsiz)
        isiErtele(anytype::CiftBirlestirici::ERTELEME_MS);
    if (lugat.isEmpty())
        return {};
    const QString engel = durumOku(LK::ENGEL).value_or(QString());
    if (fazlalar.isEmpty()) {
        if (!engel.isEmpty())
            alanSil(anytype::LugatKoleksiyonu::ENGEL);   // fazla gitti: uyarı kalkar
    } else if (anytype::LugatKoleksiyonu::birlesimGerekli(engel, fazlalar, QDateTime::currentMSecsSinceEpoch())
        && std::none_of(kuyruk_.begin(), kuyruk_.end(),
            [](const Is& j) { return j.is.tur == CIFT_BIRLESTIR_ISI && j.is.anahtar == u"lugat"_s; })) {
        isEkle({CIFT_BIRLESTIR_ISI, u"lugat"_s, {}});
    }
    return lugat;
}

void AnytypeServisi::ciftleriTara()
{
    if (!depo_)
        return;
    QList<std::pair<QString, QString>> durumlar;
    try {
        durumlar = depo_->durumlar(anytype::CiftBirlestirici::CIFT_ONEKI);
        if (const auto l = depo_->durum(anytype::CiftBirlestirici::LUGAT_ENGELI))
            durumlar << std::pair{anytype::CiftBirlestirici::LUGAT_ENGELI, *l};
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Çift durumları okunamadı:" << e.what();
        return;
    }
    const anytype::CiftTaramasi t = anytype::CiftBirlestirici::tara(durumlar, QDateTime::currentMSecsSinceEpoch());
    for (const QString& a : t.silinecek) {
        try {
            depo_->durumSil(a);
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeServisi) << "Durum silinemedi:" << a << e.what();
        }
    }
    for (const QString& a : t.isler)
        if (std::none_of(kuyruk_.begin(), kuyruk_.end(), [&](const Is& j) { return j.is.tur == CIFT_BIRLESTIR_ISI && j.is.anahtar == a; }))
            isEkle({CIFT_BIRLESTIR_ISI, a, {}});
    QStringList uyarilar;
    for (const anytype::CiftTaramasi::Uyari& u : t.uyarilar) {
        QString baslik = u.ad;
        if (u.tur == u"lugat"_s) {
            baslik = u"Lügat"_s;
        } else if (u.tur == u"kitap"_s) {
            try {
                if (const auto k = ortakKulliyat()->kitap(u.ad); k && !k->baslik.isEmpty())
                    baslik = k->baslik;
            } catch (const std::exception&) {
            }
        }
        const QString neden = u.neden.isEmpty() ? u"bilinmeyen neden"_s : u.neden;
        uyarilar << u"“%1” için ikinci bir sayfa birleştirilemedi (%2); Anytype'ta elle birleştir."_s.arg(baslik, neden);
    }
    try {   // A2-15: kullanıcı Lügat'ı arşivledi (yenisi açılmaz)
        if (depo_->durum(anytype::LugatKoleksiyonu::DURUM_ARSIVDE))
            uyarilar << anytype::LugatKoleksiyonu::ARSIVDE_UYARISI;
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Lügat durumu okunamadı:" << e.what();
    }
    if (uyarilar != ciftUyarilari_) {
        ciftUyarilari_ = uyarilar;
        emit ciftUyarilariDegisti(uyarilar);
    }
}

bool AnytypeServisi::notlariEsitle(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata)
{
    const QString cihaz = depo_ ? depo_->durum(ANAHTAR_CIHAZ).value_or(QString()) : QString();
    if (!depo_ || alan_.isEmpty() || cihaz.isEmpty()) {
        if (hata) *hata = u"not eşitlemesi: depo, alan ya da cihaz kimliği hazır değil"_s;
        return false;
    }
    QString kitap = is.anahtar;
    std::optional<anytype::NotEsitleyici::Duzenleme> duzenleme;
    if (is.tur == NOT_YAZ_ISI) {
        duzenleme = anytype::NotEsitleyici::Duzenleme{is.anahtar, std::nullopt};
        if (is.veri.contains(u"metin"_s))
            duzenleme->metin = is.veri.value(u"metin"_s).toString();
        else
            duzenleme->metin = bekleyenDefterMetni(*depo_, is.anahtar);
        for (const anytype::OncekiNot& o : anytype::defter_kaydi::oncekiler(*depo_, is.anahtar))
            duzenleme->oncekiler << anytype::NotEsitleyici::OncekiSurum{o.ad, o.zaman, anytype::NotBloklari::bloklar(o.metin)};
        QString neden;
        if (!notIsiGecerli(*depo_, is, &kitap, &neden)) {
            qCWarning(lcAnytypeServisi).noquote() << "Not işi düşürüldü:" << neden << is.anahtar;
            return true;
        }
    }
    anytype::SayfaYazici yazici(Sayfalar::baglam(this));
    QString h;
    const QString sayfa = yazici.sayfaBul(istemci, alan_, kitap, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return false;
    }
    anytype::NotEsitleyici::Sonuc sonuc;
    if (sayfa.isEmpty()) {
        sonuc.sayfadaYok = duzenleme.has_value();
    } else {
        Hlc hlc(cihaz, [] { return QDateTime::currentMSecsSinceEpoch(); }, depo_->durum(u"hlc.son"_s).value_or(QString()));
        anytype::NotEsitleyici::Baglam b = anytype::NotEsitleyici::depoBaglami(*depo_, hlc);
        b.yazimIzni = [this] { return yazabilir(); };
        // A2-37: kapı kapalıyken (Anytype eşitli, çevrimiçi) tarama Okur'a inenleri uygular; Anytype'a yazılacaklar kitap_kaydi'ye.
        b.yerelSurebilir = [this] { return cekebilir(); };
        // Çakışmada Okur'un sürümü: notun işi (kapıyı bekler) altına "Önceki sürüm" olarak ekler (Defter'in saklanan hâliyle aynı
        // yol; P25).
        b.oncekiSakla = [this, kitap](const QString& n, const QString& ad, qint64 zaman, const QJsonArray& bloklar) {
            using anytype::NotBloklari;
            anytype::defter_kaydi::oncekiYaz(*depo_, n,
                anytype::OncekiNot{QString(), ad, zaman,
                    NotBloklari::metin(bloklar).value_or(NotBloklari::duzdenMetin(NotBloklari::duzMetin(bloklar)))});
            devamEkle({NOT_YAZ_ISI, n, QJsonObject{{u"kitap"_s, kitap}}});
        };
        b.cihazAdi = ayar_.cihazAdi.isEmpty() ? anytype::defter_kaydi::cihazAdi(*depo_) : ayar_.cihazAdi;
        b.defter = yazici.yerelDefter(kitap);
        b.yaz = [this, &hlc, kitap, yaz = std::move(b.yaz)](const QString& n, const QString& beklenen, const QString& metin) {
            const auto damga = yaz(n, beklenen, metin);
            if (damga) hlcSakla(hlc);   // A2-30
            if (damga && esitleyici_)
                esitleyici_->okuraYazildi(kitap, n, beklenen, *damga, !metin.trimmed().isEmpty());
            return damga;
        };
        b.sil = [this, &hlc, sil = std::move(b.sil)](const QString& n, const QString& beklenen) {
            const bool silindi = sil(n, beklenen);
            if (silindi) hlcSakla(hlc);   // A2-30
            return silindi;
        };
        const bool tamam
            = anytype::NotEsitleyici(std::move(b)).esitle(*anytype::SayfaYazici::hedefYap(istemci, alan_, sayfa), duzenleme, &sonuc, hata);
        if (!sonuc.degisen.isEmpty())
            emit notlarDegisti(kitap, sonuc.degisen);
        if (!tamam) {
            if (sonuc.yeniSurum)
                guncelleBildir(kitap);
            return false;
        }
        defteriYenile(kitap, sonuc, duzenleme);
        if (sonuc.kayitBekliyor)
            devamEkle({KITAP_KAYDI_ISI, kitap, {}});   // A2-37: kayıt yazımı kapıyı bekler (sayfayı yeniden okuyup en yeni hâli)
        // Okur'da silinmiş notların blokları kendi işlerinde silinir (eşitleme görüntüsü olmayan cihaz da; P24).
        for (const QString& n : std::as_const(sonuc.silinenler))
            isEkle({NOT_YAZ_ISI, n, QJsonObject{{u"metin"_s, QString()}, {u"kitap"_s, kitap}}});
    }
    if (sonuc.sayfadaYok && duzenleme && duzenleme->metin && !duzenleme->metin->trimmed().isEmpty()) {
        if (!kitapSayfasiYaz(istemci, kitap, is, hata, std::pair{duzenleme->anahtar, *duzenleme->metin}))
            return false;
        // Not şimdi sayfada: eski hâlleri bir sonraki işte altına eklenir (bir kez denenir; kalırsa sonraki yazımda).
        if (!duzenleme->oncekiler.isEmpty() && !is.veri.value(u"oncekiler"_s).toBool()) {
            AnytypeIsi devam = is;
            devam.veri.insert(u"oncekiler"_s, true);
            devamEkle(devam);
        }
        return true;
    }
    if (sonuc.sayfaYaz || (sonuc.sayfadaYok && duzenleme && !duzenleme->metin))
        isEkle({KITAP_SAYFASI_ISI, kitap, {}});
    // Sayfası henüz olmayan kitapta (yeni alan) not, kitap sayfası işiyle gider; saklanan eski hâlleri ondan sonraki ikinci
    // denemede altına eklenir (metinli yoldaki gibi bir kez; kalırsa sonraki yazımda).
    if (sonuc.sayfadaYok && duzenleme && !duzenleme->metin && !duzenleme->oncekiler.isEmpty()
        && !is.veri.value(u"oncekiler"_s).toBool()) {
        AnytypeIsi devam = is;
        devam.veri.insert(u"oncekiler"_s, true);
        devamEkle(devam);
    }
    if (sonuc.devamVar)
        devamEkle(is);
    return true;
}

void AnytypeServisi::defteriYenile(const QString& kitap, const anytype::NotEsitleyici::Sonuc& sonuc,
    const std::optional<anytype::NotEsitleyici::Duzenleme>& yazilan)
{
    using namespace anytype;
    bool degisti = false;
    // Tek işlem: veri iş parçacığı arada daha yeni bir metin yazarsa onun üstüne yazılmaz.
    const bool tamam = depo_->islem([&] {
        for (auto it = sonuc.metinler.cbegin(); it != sonuc.metinler.cend(); ++it) {
            const auto eski = defter_kaydi::notOku(*depo_, it.key());
            const bool bizim = yazilan && yazilan->anahtar == it.key() && yazilan->metin && eski && eski->metin == *yazilan->metin;
            if (eski && eski->bekliyor && !bizim)
                continue;
            const DefterNotu yeni{it->value_or(QString()), !it->has_value(), false};
            if (eski == yeni)
                continue;
            defter_kaydi::notYaz(*depo_, it.key(), yeni);
            degisti = true;
        }
        for (auto it = sonuc.surumler.cbegin(); it != sonuc.surumler.cend(); ++it) {
            QList<SurumNotu> l;
            for (const NotEsitleyici::SurumBlogu& s : *it)
                l << SurumNotu{s.baslik, s.metin};
            degisti = defter_kaydi::surumlerYaz(*depo_, it.key(), l) || degisti;
        }
        if (sonuc.oncekilerEklendi && yazilan)
            for (const OncekiNot& o : defter_kaydi::oncekiler(*depo_, yazilan->anahtar))
                if (std::any_of(yazilan->oncekiler.cbegin(), yazilan->oncekiler.cend(),
                        [&](const NotEsitleyici::OncekiSurum& s) { return s.zaman == o.zaman && s.ad == o.ad; })) {
                    depo_->durumSil(o.kayit);
                    degisti = true;
                }
        degisti = defter_kaydi::sayfadakileriYaz(*depo_, kitap, sonuc.sayfadakiler) || degisti;
    });
    if (!tamam)
        qCWarning(lcAnytypeServisi) << "Defter kaydı yenilenemedi (sonraki çekmede yeniden):" << kitap;
    else if (degisti)
        emit defterDegisti(kitap);
}

AnytypeServisi::~AnytypeServisi()
{
    // Depo ve istemci kendi iş parçacıklarında yok edilir (servis o iş parçacığında silinir).
    herkul_->durdur();
    istemci_.reset();
}

void AnytypeServisi::isleyiciEkle(const QString& tur, Isleyici isleyici)
{
    {
        QMutexLocker l(&isleyiciKilidi_);
        isleyiciler_.insert(tur, std::move(isleyici));
    }
    // Bekleyen işler hemen yeniden denenir.
    QMetaObject::invokeMethod(this, [this, tur] {
        for (Is& j : kuyruk_)
            if (j.is.tur == tur)
                j.sonrakiMs = 0;
        planla();
    }, Qt::QueuedConnection);
}

void AnytypeServisi::durumAyarla(AnytypeDurumu d)
{
    if (durum_ == d)
        return;
    durum_ = d;
    emit durumDegisti(d);
    engelliyseBeklemeyiBirak();
    if (esitleyici_)
        esitleyici_->sonraki();   // kapı yeniden değerlendirilir: kapanınca aktarım göstergesi kalkar
}

void AnytypeServisi::hataBildir(const QString& metin)
{
    qCWarning(lcAnytypeServisi) << metin;
    emit hata(metin);
}

void AnytypeServisi::kuruluAyarla(bool k)
{
    if (kurulu_ == k)
        return;
    kurulu_ = k;
    emit kuruluDegisti(k);
    ifadeSaklamasiYay();
}

void AnytypeServisi::ifadeSaklamasiYay()
{
    const bool kalici = !sir_ || sir_->kalici(SIR_IFADE + sahipEki_);
    bool yenidenGir = false;
    if (!kalici && !kurulu_ && depo_) {
        try {
            yenidenGir = depo_->durum(ANAHTAR_HESAP).has_value();
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
        }
    }
    emit ifadeSaklamasi(kalici, yenidenGir);
}

void AnytypeServisi::ifadeYazilamadi(SirHatasi neden)
{
    if (neden == SirHatasi::ZamanAsimi)
        ifadeSaati_->start(ayar_.ifadeYoklamaMs);
    else
        hataBildir(u"12 kelimen anahtar zincirine kaydedilemedi. Anytype şimdi çalışır, ama Okur'u yeniden açınca kelimeleri yeniden girmen gerekebilir."_s);
}

QString AnytypeServisi::sirOku(const QString& ad)
{
    if (!sir_)
        return {};
    const auto v = sir_->oku(ad + sahipEki_);
    return v ? QString::fromUtf8(*v) : QString();
}

bool AnytypeServisi::sirYaz(const QString& ad, const QString& deger)
{
    if (!sir_ || !sir_->yaz(ad + sahipEki_, deger.toUtf8())) {
        qCWarning(lcAnytypeServisi) << "Sır yazılamadı:" << ad;   // yalnız ad
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------- kuyruk

QString AnytypeServisi::kuyrukAnahtari(qint64 sira) const
{
    return ONEK_KUYRUK + QStringLiteral("%1").arg(sira, 12, 10, QLatin1Char('0'));
}

void AnytypeServisi::isiYaz(const Is& is)
{
    if (!depo_)
        return;
    QJsonObject o{{u"tur"_s, is.is.tur}, {u"anahtar"_s, is.is.anahtar}, {u"veri"_s, is.is.veri}};
    if (is.tukendi)
        o.insert(u"tukendi"_s, true);   // R1-m1 (SayfaYazici::kelimeVerisiniDoldur)
    try {
        if (kuyrukYazimiBozuk_)
            throw DepoHatasi("sınama: kuyruk kaydı yazılamadı");
        depo_->durumYaz(kuyrukAnahtari(is.sira), QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Kuyruk kaydı yazılamadı:" << e.what();
        // İşlem içindeyse (iş ve eşitleme görüntüsü birlikte) hata işlemi geri aldırır: görüntü yalnız bellekteki işle ilerlemez.
        if (depo_->islemde())
            throw;
    }
}

void AnytypeServisi::durumKaydet(const QString& anahtar, const QString& deger)
{
    if (!depo_)
        return;
    try {
        depo_->durumYaz(anahtar, deger);
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum yazılamadı:" << anahtar << e.what();
    }
}

void AnytypeServisi::hlcSakla(const Hlc& hlc)
{
    if (!depo_)
        return;
    try {
        depo_->durumBuyut(u"hlc.son"_s, hlc.son());   // m3: koşullu tek ifade (iş parçacıkları arası yarışta küçülmez)
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "HLC (hlc.son) saklanamadı:" << e.what();
    }
}

// ------------------------------------------------------------------------------ kelime iş durumu (Görev 9, K11)
// Lügat panelinin noktası: kelime_sayfasi işi kuyruğa girdiği andan GECIKME_MS sonra hâlâ bitmediyse "esitleniyor"
// duyurulur (kısa yazım hiç duyurulmaz); bitince "esitli" (sayfa yoksa ""), başarısızsa "bagliDegil". Başarısız iş
// kuyrukta kalır; yeniden denemesi sessizdir, başarınca "esitli" gelir. Yeni veri gelirse (isEkle) yeniden izlenir.
// Ruling A2-36 (düzeltme 2): Anytype'a yazılamıyorken bekleyen iş "bekliyor"dur (değişikliği Anytype'a gitmedi; yeşil
// "esitli" gösterilmez); yazılamazken giren iş hemen "bekliyor" olur. Yazılabilir olunca "bekliyor" iş bitene ya da
// GECIKME_MS dolup "esitleniyor" olana dek kalır.

void AnytypeServisi::kelimeIsiBasladi(const QString& anahtar)
{
    if (anahtar.isEmpty() || kelimeIsBasi_.contains(anahtar))
        return;
    kelimeIsBasi_.insert(anahtar, simdi());
    if (!kelimeYazilabilir() && !kelimeIsBekliyor_.contains(anahtar)) {
        kelimeIsBekliyor_.insert(anahtar);
        emit isDurumu(KELIME_SAYFASI_ISI, anahtar, u"bekliyor"_s);
    }
    kelimeIsSaatiniKur();
}

void AnytypeServisi::kelimeIsiBitti(const QString& anahtar, bool tamam, bool devam)
{
    const bool kuyrukta = std::any_of(kuyruk_.cbegin(), kuyruk_.cend(),
        [&](const Is& j) { return j.is.tur == KELIME_SAYFASI_ISI && j.is.anahtar == anahtar; });
    // Çalışırken gelen daha yeni veri (ya da ertelenen iş) hâlâ bekliyor: iş sürüyor.
    if (kuyrukta && (tamam || devam))
        return;
    kelimeIsBasi_.remove(anahtar);
    kelimeIsDuyuruldu_.remove(anahtar);
    kelimeIsBekliyor_.remove(anahtar);
    kelimeIsSaatiniKur();
    emit isDurumu(KELIME_SAYFASI_ISI, anahtar, !tamam ? u"bagliDegil"_s : kelimeSayfasiVar(anahtar) ? u"esitli"_s : QString());
}

void AnytypeServisi::kelimeIsDurumlariniDuyur()
{
    const qint64 t = simdi();
    // Düzeltme 1 (m2) + düzeltme 2 (A2-36): Anytype'a yazılamıyorken (çevrimdışı, başka cihaz kaydediyor, alanın ilk
    // eşitlemesi) "yazılıyor" denmez, "esitli" de denmez: iş "bekliyor"dur, bekleme 1,5 sn'ye sayılmaz; yazılabilir olunca
    // sayım baştan başlar ("bekliyor" o arada kalır).
    const bool yazilabilir = kelimeYazilabilir();
    const bool oncedenYazilabilir = std::exchange(kelimeYazilabilirdi_, yazilabilir);
    const bool yeniAcildi = yazilabilir && !oncedenYazilabilir;
    QSet<QString> kuyruktakiler;
    for (const Is& j : kuyruk_)
        if (j.is.tur == KELIME_SAYFASI_ISI)
            kuyruktakiler.insert(j.is.anahtar);
    for (auto it = kelimeIsBasi_.begin(); it != kelimeIsBasi_.end();) {
        const QString& k = it.key();
        if (!kuyruktakiler.contains(k)) {   // iş başka yoldan düştü (alan değişimi, çıkış)
            kelimeIsDuyuruldu_.remove(k);
            kelimeIsBekliyor_.remove(k);
            it = kelimeIsBasi_.erase(it);
            continue;
        }
        if (!yazilabilir || yeniAcildi) {
            it.value() = t;
            if (!yazilabilir && !kelimeIsBekliyor_.contains(k)) {
                kelimeIsDuyuruldu_.remove(k);
                kelimeIsBekliyor_.insert(k);
                emit isDurumu(KELIME_SAYFASI_ISI, k, u"bekliyor"_s);
            }
            ++it;
            continue;
        }
        if (!kelimeIsDuyuruldu_.contains(k) && t - it.value() >= anytype::GostergeSuzgeci::GECIKME_MS) {
            kelimeIsDuyuruldu_.insert(k);
            kelimeIsBekliyor_.remove(k);
            emit isDurumu(KELIME_SAYFASI_ISI, k, u"esitleniyor"_s);
        }
        ++it;
    }
    kelimeIsSaatiniKur();
}

void AnytypeServisi::kelimeIsSaatiniKur()
{
    qint64 en = -1;
    for (auto it = kelimeIsBasi_.cbegin(); it != kelimeIsBasi_.cend(); ++it)
        if (!kelimeIsDuyuruldu_.contains(it.key()))
            en = en < 0 ? it.value() : std::min(en, it.value());
    // Duyurulmuş ya da yazılamadığı için bekleyen iş varken yazılabilirlik izlenir (m2: geri alma, yeniden sayım).
    const bool izle = !kelimeIsBasi_.isEmpty() && (!kelimeIsDuyuruldu_.isEmpty() || !kelimeYazilabilir());
    if (en < 0 && !izle) {
        if (kelimeIsSaati_)
            kelimeIsSaati_->stop();
        return;
    }
    if (!kelimeIsSaati_) {   // servisin iş parçacığında kurulur
        kelimeIsSaati_ = new QTimer(this);
        kelimeIsSaati_->setSingleShot(true);
        connect(kelimeIsSaati_, &QTimer::timeout, this, &AnytypeServisi::kelimeIsDurumlariniDuyur);
    }
    qint64 bekle = en < 0 ? KELIME_IZLEME_MS : std::max<qint64>(en + anytype::GostergeSuzgeci::GECIKME_MS - simdi(), 0);
    if (izle)
        bekle = std::min(bekle, KELIME_IZLEME_MS);
    kelimeIsSaati_->start(int(bekle));
}

bool AnytypeServisi::kelimeSayfasiVar(const QString& anahtar) const
{
    if (!depo_)
        return false;
    try {
        const QString d = anytype::KelimeYazici::durumAnahtari(anahtar);
        return !depo_->durum(d).value_or(QString()).isEmpty() && depo_->durum(d + u".arsiv"_s).value_or(QString()).isEmpty();
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Kelime sayfası durumu okunamadı:" << e.what();
        return false;
    }
}

void AnytypeServisi::kelimeDurumlariniYay()
{
    QVariantMap m;
    if (depo_) {
        try {
            const QString onek = anytype::KelimeYazici::durumAnahtari(QString());
            QSet<QString> arsivde;
            QStringList sayfali;
            for (const auto& [a, d] : depo_->durumlar(onek)) {
                const QString k = a.mid(onek.size());
                if (d.isEmpty() || k.isEmpty() || k.startsWith(u'~'))
                    continue;
                if (k.endsWith(u".arsiv"_s))
                    arsivde.insert(k.chopped(6));
                else if (!k.contains(u'.'))
                    sayfali << k;
            }
            for (const QString& k : std::as_const(sayfali))
                if (!arsivde.contains(k))
                    m.insert(k, u"esitli"_s);
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeServisi) << "Kelime sayfaları okunamadı:" << e.what();
        }
    }
    for (const QString& k : std::as_const(kelimeIsDuyuruldu_))
        m.insert(k, u"esitleniyor"_s);
    for (const QString& k : std::as_const(kelimeIsBekliyor_))
        m.insert(k, u"bekliyor"_s);
    emit kelimeDurumlari(m);
}

void AnytypeServisi::isiSil(qint64 sira)
{
    if (!depo_)
        return;
    try {
        depo_->durumSil(kuyrukAnahtari(sira));
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Kuyruk kaydı silinemedi:" << e.what();
    }
}

void AnytypeServisi::kuyruguYukle()
{
    kuyruk_.clear();
    sonSira_ = 0;
    kelimeIsBasi_.clear();
    kelimeIsDuyuruldu_.clear();
    kelimeIsBekliyor_.clear();
    if (!depo_)
        return;
    try {
        for (const auto& [anahtar, deger] : depo_->durumlar(ONEK_KUYRUK)) {
            bool tamam = false;
            const qint64 sira = anahtar.mid(ONEK_KUYRUK.size()).toLongLong(&tamam);
            const QJsonObject o = QJsonDocument::fromJson(deger.toUtf8()).object();
            if (!tamam || o.value(u"tur"_s).toString().isEmpty()) {
                depo_->durumSil(anahtar);   // bozuk kayıt
                continue;
            }
            Is j;
            j.sira = sira;
            j.is = AnytypeIsi{o.value(u"tur"_s).toString(), o.value(u"anahtar"_s).toString(),
                o.value(u"veri"_s).toObject()};
            j.tukendi = o.value(u"tukendi"_s).toBool();
            kuyruk_.push_back(j);
            sonSira_ = std::max(sonSira_, sira);
            if (j.is.tur == KELIME_SAYFASI_ISI)
                kelimeIsiBasladi(j.is.anahtar);
        }
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Kuyruk yüklenemedi:" << e.what();
    }
}

void AnytypeServisi::isEkle(AnytypeIsi is)
{
    if (is.tur.isEmpty())
        return;
    if (uyusmadi_ || hesapBagi() == HesapBagi::Uyusmuyor) {
        hesapUygun();
        return;   // başka hesabın işi: bu kurulumun kuyruğuna girmez (kendi servisi kayıtları baştan karşılaştırır)
    }
    if (is.tur == KELIME_SAYFASI_ISI)
        kelimeIsiBasladi(is.anahtar);
    for (Is& j : kuyruk_) {
        if (j.sira != calisanSira_ && j.is.tur == is.tur && j.is.anahtar == is.anahtar) {
            // Son veri geçer; kitabın ilk yazımı (ek bölümler) sonradan gelen olağan işle unutulmaz.
            if (is.tur == KITAP_SAYFASI_ISI && j.is.veri.value(AnytypeEsitleyici::ILK).toBool())
                is.veri.insert(AnytypeEsitleyici::ILK, true);
            // Kelime işinin işaretleri de (Görev 8): birleştirmeden gelen yayılım ("baglanti") ve aktarım işi ("aktarim")
            // görüntü uzlaştırmasının olağan işiyle kaybolmaz.
            if (is.tur == KELIME_SAYFASI_ISI)
                for (const QString& k : {u"baglanti"_s, anytype::kelime_durum::AKTARIM_ISARETI})
                    if (j.is.veri.value(k).toBool()) is.veri.insert(k, true);
            // Eksik kayıt yüzünden ertelenen kitap işi (A2-31 R2): ertelemenin nedeni (kelime dizini tam değil, bilinmeyen kelime)
            // sürüyorsa yeniden yazım yine ertelenirdi; bekleme sıfırlanmaz (çift birleştirmenin "kalan onarılmalı"sı her turda sayfayı
            // baştan okumasın; 8a düzeltme 1). R1-m2: neden aktarım bittikten sonra da sürebilir; ertelemeden beri kelime aktarımı
            // bitmediyse ve hiçbir kelime işi bitmediyse (kelimeNesli_) beklenir.
            if (j.eksikErtelendi && j.eksikNesli == kelimeNesli_ && j.eksikAktarimBitti == kelimeAktarimiBitti()) {
                j.is.veri = std::move(is.veri);
                j.birlesmeBekliyor = true;   // m7: çalışan kelime işinin yayılımıysa nesil iş bitince artar
                isiYaz(j);
                return;
            }
            j.eksikErtelendi = false;
            j.birlesmeBekliyor = false;
            j.is.veri = std::move(is.veri);
            j.deneme = 0;
            j.ilkHataMs = -1;
            j.sonrakiMs = 0;
            j.tukendi = false;
            isiYaz(j);
            planla();
            return;
        }
    }
    Is j;
    j.sira = ++sonSira_;
    j.is = std::move(is);
    kuyruk_.push_back(j);
    isiYaz(j);
    planla();
}

void AnytypeServisi::kelimeNotuDegisti(const QString& katliAnahtar)
{
    if (!katliAnahtar.isEmpty() && kelimeSayfasiVar(katliAnahtar))
        isEkle({KELIME_SAYFASI_ISI, katliAnahtar, {}});
}

bool AnytypeServisi::notIsiGecerli(const Depo& depo, const AnytypeIsi& is, QString* kitap, QString* neden)
{
    const auto k = depo.kayit(isaret_ns::NOT, is.anahtar);
    if (!k) {
        *neden = u"`not` kaydı yok (iş kayıttan önce eklenmiş)"_s;
        return false;
    }
    *kitap = !k->silindi && k->doc ? k->doc->value(u"bookId"_s).toString() : is.veri.value(u"kitap"_s).toString();
    if (kitap->isEmpty()) {
        *neden = u"kayıt silinmiş, işte kitap yok"_s;
        return false;
    }
    return true;
}

int AnytypeServisi::sinamaKelimeDizinKurmaSayisi() const
{
    return esitleyici_ ? esitleyici_->dizinKurmaSayisi() : 0;
}

bool AnytypeServisi::kelimeAktarimiBitti() const
{
    try {
        return depo_ && depo_->durum(anytype::kelime_durum::AKTARIM_DURUM) == anytype::kelime_durum::BITTI;
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Kelime aktarımı durumu okunamadı:" << e.what();
        return false;
    }
}

void AnytypeServisi::kelimeIsiTukendi(Is& j)
{
    if (j.is.tur != KELIME_SAYFASI_ISI || j.tukendi)
        return;
    j.tukendi = true;
    ++kelimeNesli_;
    isiYaz(j);
    qCInfo(lcAnytypeServisi) << "Kelime işi art arda yazılamadı; kitap sayfaları onu beklemeyecek (yeniden denenmeyi sürdürür).";
    eksikBeklemeleriniYokla();
}

// m7 (Android Görev 8 denetimi, dal sonu): eksik kayıt yüzünden bekleyen kitap işine bekleme sürerken yeni veri birleştiyse ve
// ertelemenin nedeni o arada değiştiyse (kelime işi bitti, aktarım bitti) bekleme şimdi sıfırlanır. Kelime işinin kendi yayılımı
// işleyici sürerken birleşir, nesil ise iş bitince artar: isEkle'deki karşılaştırma bunu göremez (Android bunu bakımda yapar).
void AnytypeServisi::eksikBeklemeleriniYokla()
{
    bool degisti = false;
    for (Is& j : kuyruk_) {
        if (!j.eksikErtelendi || !j.birlesmeBekliyor || j.sira == calisanSira_
            || (j.eksikNesli == kelimeNesli_ && j.eksikAktarimBitti == kelimeAktarimiBitti()))
            continue;
        j.eksikErtelendi = false;
        j.birlesmeBekliyor = false;
        j.deneme = 0;
        j.ilkHataMs = -1;
        j.sonrakiMs = 0;
        j.tukendi = false;
        isiYaz(j);
        degisti = true;
    }
    if (degisti)
        planla();
}

bool AnytypeServisi::kitapEksikErtelendi(const QString& kitap) const
{
    return std::any_of(kuyruk_.cbegin(), kuyruk_.cend(),
        [&](const Is& j) { return j.is.tur == KITAP_SAYFASI_ISI && j.is.anahtar == kitap && j.eksikErtelendi; });
}

void AnytypeServisi::kitapYayilimi(const QStringList& kitaplar, bool aktarim)
{
    if (kitaplar.isEmpty() || !depo_)
        return;
    namespace kd = anytype::kelime_durum;
    if (aktarim && depo_->durum(kd::AKTARIM_DURUM) != kd::BITTI) {
        // A2-24: kelime aktarımı sürerken kitap sayfaları eksik dizinle yazılmaz; aktarım sonunda her birine bir iş.
        QStringList birikmis = kd::kitaplariOku(depo_->durum(kd::AKTARIM_KITAPLAR).value_or(QString()));
        birikmis += kitaplar;
        durumKaydet(kd::AKTARIM_KITAPLAR, kd::kitaplariYaz(birikmis));
        return;
    }
    for (const QString& k : kitaplar)
        isEkle({KITAP_SAYFASI_ISI, k, {}});
}

void AnytypeServisi::devamEkle(AnytypeIsi is)
{
    for (Is& j : kuyruk_)
        if (j.sira != calisanSira_ && j.is.tur == is.tur && j.is.anahtar == is.anahtar) {
            // Bekleyen silme (boş metin) yeni yazımla bayatladı: notun bugünkü hâli beklemeden gitsin.
            if (is.tur == NOT_YAZ_ISI && j.is.veri.value(u"metin"_s).toString(u"x"_s).isEmpty() && !is.veri.contains(u"metin"_s)) {
                j.is.veri = std::move(is.veri);
                j.deneme = 0;
                j.ilkHataMs = -1;
                j.sonrakiMs = 0;
                j.tukendi = false;
                isiYaz(j);
                planla();
                return;
            }
            // Bekleyen iş daha yeni; yalnız yarım kalan ilk yazımın ek bölümleri ona geçer.
            const bool ilkGecer = is.tur == KITAP_SAYFASI_ISI && is.veri.value(AnytypeEsitleyici::ILK).toBool()
                && !j.is.veri.value(AnytypeEsitleyici::ILK).toBool();
            if (ilkGecer)
                j.is.veri.insert(AnytypeEsitleyici::ILK, true);
            // İşlemde görüntü (ya da işaret) bu işe dayanarak ilerler: daha önce diske yazılamamış iş yalnız bellekte olabilir.
            if (ilkGecer || (depo_ && depo_->islemde()))
                isiYaz(j);
            return;
        }
    isEkle(std::move(is));
}

void AnytypeServisi::bekleyenYay()
{
    // Dakikalık çekme kullanıcının değişikliği değildir; uzun bekletilen iş (sayfa daha yeni bir Okur'un, PARK_MS) şimdi
    // gönderilmiyordur: gösterge saatlerce "eşitleniyor" demesin.
    const qint64 t = simdi();
    const auto uzun = [t](const Is& j) { return j.sonrakiMs - t > BEKLEME_MS[std::size(BEKLEME_MS) - 1]; };
    const int n = gonderilecekSayisi();
    // Uzun bekletilen yalnız "sayfa daha yeni bir Okur'un" işidir (PARK_MS): gösterge bunu ayrıca söyler (I3).
    const int bekletilen = int(std::count_if(kuyruk_.cbegin(), kuyruk_.cend(), uzun));
    const int kelime = kelimeSemaBekliyor_ ? int(std::count_if(kuyruk_.cbegin(), kuyruk_.cend(), [&](const Is& j) {
        return kelimeIsi(j.is) && !arkaPlanIsi(j.is.tur) && !uzun(j);
    })) : 0;
    if (std::exchange(yayinlananKelime_, kelime) != kelime)
        emit bekleyenKelimeDegisti(kelime);
    if (n == yayinlananBekleyen_ && bekletilen == yayinlananBekletilen_ && sonEsitleme_ == yayinlananSonEsitleme_)
        return;
    yayinlananBekleyen_ = n;
    yayinlananBekletilen_ = bekletilen;
    yayinlananSonEsitleme_ = sonEsitleme_;
    emit bekleyenDegisti(n, sonEsitleme_, bekletilen);
}

void AnytypeServisi::cevrimdisiYay(bool cevrimdisi)
{
    if (cevrimdisi == cevrimdisi_)
        return;
    cevrimdisi_ = cevrimdisi;
    emit cevrimdisiDegisti(cevrimdisi);
    if (!cevrimdisi)
        anytypeKosulunuYenidenKur("çevrimdışından dönüldü");   // A2-42: ağ yokken öbür cihazların yazdıkları inmedi
    if (!kelimeIsBasi_.isEmpty())
        kelimeIsDurumlariniDuyur();   // m2: kelime noktası bağlantı değişimini hemen görsün
    kapiYay();
}

void AnytypeServisi::kapiYay()
{
    const int neden = kapiNedeni();
    if (neden == yayinlananKapi_)
        return;
    const bool acildi = neden == 0 && yayinlananKapi_ > 0;
    yayinlananKapi_ = neden;
    emit yazmaKapisiDegisti(neden);
    if (!kelimeIsBasi_.isEmpty())
        kelimeIsDurumlariniDuyur();   // A2-36: "bekliyor" kapı kapanınca/açılınca hemen
    engelliyseBeklemeyiBirak();
    if (acildi) {
        ciftBekcisi_.yazabilir(yazabilir(), simdi());
        planla();   // bekleyen işler şimdi gidebilir
    }
}

void AnytypeServisi::anytypeKosulunuYenidenKur(const char* neden)
{
    // Ağsız kipte beklenecek eşitleme yok; motorsuz sınama (alan da yoklama da yok) hiç açılamazdı.
    if (ayar_.ag != anytype::AgKipi::Varsayilan || (!sinamaAlanEsitlemesi_ && alan_.isEmpty()))
        return;
    kapiTamam_ = 0;
    kapiSonrakiMs_ = 0;
    if (!std::exchange(anytypeEsitlendi_, false))
        return;
    qCInfo(lcAnytypeServisi) << "Yazma kapısı Anytype'ın eşitlemesini yeniden bekliyor:" << neden;
    kapiYay();
    planla();   // yoklama hemen
}

void AnytypeServisi::anytypeHatasiGozle(bool hata)
{
    // Kapı kapalıyken yoklama (anytypeEsitlemesiniYokla) hatayı zaten izler; kapı açıkken hatayı yalnız oturum tik'i görür.
    // Hata başlayınca koşul yeniden kurulur: yazımlar eşitlenmeyen motora gitmez, gösterge "Anytype eşitlenemiyor" der (neden 5);
    // hata geçince kapı yine art arda ALAN_TAMAM_SAYISI "synced + bekleyen 0" okumasıyla açılır.
    if (hata == anytypeHatasi_)
        return;
    anytypeHatasi_ = hata;
    if (hata)
        anytypeKosulunuYenidenKur("Anytype eşitleme hatası");
    kapiYay();
}

void AnytypeServisi::duvarSaatiniDenetle()
{
    // A2-42: tekdüze saat (saat_) uykuda ilerlemez, duvar saati ilerler. İkisinin farkı UYKU_ESIGI_MS'den çok değiştiyse makine
    // uyudu (ya da saat elle/NTP ile çok kaydı): o arada öbür cihazların yazdıkları bu motora inmemiş olabilir.
    const qint64 duvar = duvarSaati_ ? duvarSaati_() : QDateTime::currentMSecsSinceEpoch();
    const qint64 fark = duvar - simdi();
    const bool sicradi = duvarFarki_.has_value() && std::abs(fark - *duvarFarki_) > UYKU_ESIGI_MS;
    duvarFarki_ = fark;
    if (sicradi)
        anytypeKosulunuYenidenKur("duvar saati sıçradı (uyku)");
}

void AnytypeServisi::anytypeEsitlemesiniYokla()
{
    const QJsonObject y = sinamaAlanEsitlemesi_ ? sinamaAlanEsitlemesi_() : alanEsitlemesi(alan_);
    const QString durum = y.value(u"status"_s).toString();
    // Önce ağ durumu: çevrimdışından dönüş koşulu yeniden kurar, bu okuma da yeni dizinin ilki sayılır.
    if (!durum.isEmpty()) {
        anytypeHatasi_ = durum == u"error"_s;   // m2: kapı nedeni 5 (kapiYay aşağıda)
        cevrimdisiYay(agYok(durum));
    }
    const AlanOkumasi okuma = alanOkumasi(y);
    kapiTamam_ = tamamSayaci(kapiTamam_, okuma);
    if (kapiTamam_ >= ALAN_TAMAM_SAYISI) {
        anytypeEsitlendi_ = true;
        qCInfo(lcAnytypeServisi) << "Anytype eşitlendi (art arda" << ALAN_TAMAM_SAYISI
                                 << "okuma); yazma kapısının bu koşulu sağlandı.";
    } else {
        kapiSonrakiMs_ = simdi() + ayar_.kapiYoklamaMs;
    }
    kapiYay();
}

void AnytypeServisi::okurCekmesiAyarla(int durum)
{
    okurCekmesi_ = ayar_.okurCekmesiBekle ? durum : OkurCekmesiBitti;
    kapiYay();
}

bool AnytypeServisi::cekmeIsi(const QString& tur)
{
    return tur == KITAP_CEK_ISI || tur == KELIME_CEK_ISI;
}

void AnytypeServisi::sinamaOkurCekmesi(int durum)
{
    okurCekmesi_ = durum;
    kapiYay();
    planla();
}

QStringList AnytypeServisi::sinamaKuyruk() const
{
    QStringList l;
    for (const Is& j : kuyruk_)
        l << j.is.tur + u':' + j.is.anahtar;
    return l;
}

void AnytypeServisi::sinamaYazmaKapisi(bool anytypeEsitlendi, bool okurCekti)
{
    anytypeEsitlendi_ = anytypeEsitlendi;
    okurCekmesi_ = okurCekti ? OkurCekmesiBitti : OkurCekmesiBekleniyor;
    kapiTamam_ = 0;
    kapiSonrakiMs_ = 0;
    kapiYay();
    planla();
}

int AnytypeServisi::gonderilecekSayisi() const
{
    // I5: kelime şeması alanın eşitlenmesini beklerken kelime işleri gönderilmiyordur: "bekleyen" sayılmaz, çıkış onları beklemez
    // (gösterge onları bekleyenKelimeDegisti'den bilir; tavandan sonra ayrıca söylenir).
    const qint64 t = simdi();
    return int(std::count_if(kuyruk_.cbegin(), kuyruk_.cend(), [&](const Is& j) {
        return !arkaPlanIsi(j.is.tur) && !(j.sonrakiMs - t > BEKLEME_MS[std::size(BEKLEME_MS) - 1])
            && !(kelimeSemaBekliyor_ && kelimeIsi(j.is));
    }));
}

void AnytypeServisi::cikisIcinBekle()
{
    if (cikisBekleniyor_)
        return;
    cikisBekleniyor_ = true;
    cikisKalan_ = -2;
    cikisSonrakiMs_ = 0;
    cikisTamam_ = 0;
    okumadanSonraIsBitti_ = false;
    qCInfo(lcAnytypeServisi) << "Hesaptan çıkış: bekleyen değişiklikler gönderilene dek bekleniyor.";
    engelliyseBeklemeyiBirak();
    planla();
}

// Durum, alan sorunu ya da kapı yayıldıktan sonra çağrılır: pencere beklemenin bittiğini duyunca nedeni bilir.
void AnytypeServisi::engelliyseBeklemeyiBirak()
{
    if (!cikisBekleniyor_ || !cikisEngelli())
        return;
    qCInfo(lcAnytypeServisi) << "Hesaptan çıkış: Anytype açılamıyor ya da Okur eşitlemesi kapalı, bekleme bırakıldı.";
    cikisKalan_ = -1;   // 0 "gönderildi ve çıkıldı" demek
    cikisBeklemesiniBirak();
}

void AnytypeServisi::cikisBeklemesiniBirak()
{
    if (!cikisBekleniyor_)
        return;
    cikisBekleniyor_ = false;
    emit cikisBeklemesiDegisti(false, cikisKalan_);
    zamanlayiciKur();
}

void AnytypeServisi::cikisBeklemesiniIsle()
{
    // Kapı kapalıyken çıkılmaz (çevrimdışı, eşitleniyor, başka cihaz kaydediyor): yalnız kalan yayılır, bekleme sürer.
    const int gonderilecek = gonderilecekSayisi();
    int kalan = gonderilecek;
    bool cik = false;
    if (gonderilecek > 0 || !yazabilir())
        cikisTamam_ = 0;
    // I2: ilk okuma son işin bitişinden en az bir yoklama aralığı sonra; çıkış için ilk eşitleme kapısındaki gibi art arda
    // ALAN_TAMAM_SAYISI "eşitlendi + bekleyen 0" okuması (motorun sayacı son yazımı gecikmeli sayabilir).
    const qint64 ilkOkuma = sonIsBitisMs_ >= 0 ? sonIsBitisMs_ + CIKIS_YOKLAMA_MS : 0;
    if (gonderilecek == 0 && yazabilir() && simdi() >= std::max(cikisSonrakiMs_, ilkOkuma)) {
        // Kuyruk boş: motorun ağa yüklemediği nesneler (P48; motor dizini çıkışta silinir). Okunamazsa beklenir.
        QJsonObject y;
        if (sinamaAlanEsitlemesi_) {
            y = sinamaAlanEsitlemesi_();
        } else if (istemci_ && !alan_.isEmpty()) {
            Mesgul m(this);
            y = alanEsitlemesi(alan_);
        }
        const QJsonValue sayi = y.value(u"pending_object_count"_s);
        AlanOkumasi okuma = alanOkumasi(y);
        // Y-m3: ağsız alan yalnız bekleyen 0 iken hemen geçer (motor dizini çıkışta silinir; yüklenmemiş nesne kaybolmasın).
        if (okuma == AlanOkumasi::Agsiz && !(sayi.isDouble() && sayi.toInt() == 0))
            okuma = AlanOkumasi::Hayir;
        // Y-m2: son okumadan sonra biten iş (yeni yazım) sayacı sıfırlar: ondan sonra yine art arda üç okuma.
        if (std::exchange(okumadanSonraIsBitti_, false))
            cikisTamam_ = 0;
        cikisTamam_ = tamamSayaci(cikisTamam_, okuma);
        if (sayi.isDouble() && sayi.toInt() > 0)
            kalan = sayi.toInt();
        else if (okuma != AlanOkumasi::Hayir)
            kalan = 0;
        else
            kalan = -1;   // bilinmiyor
        cik = cikisTamam_ >= ALAN_TAMAM_SAYISI;
        cikisSonrakiMs_ = simdi() + CIKIS_YOKLAMA_MS;
    } else if (gonderilecek == 0) {
        kalan = cikisKalan_ >= 0 ? cikisKalan_ : -1;
    }
    if (cik) {
        cikisBekleniyor_ = false;
        cikisKalan_ = 0;
        emit cikisBeklemesiDegisti(false, 0);
        qCInfo(lcAnytypeServisi) << "Hesaptan çıkış: bekleyen değişiklikler gönderildi; çıkılıyor.";
        Mesgul m(this);
        cikisIc();
        return;
    }
    if (kalan != cikisKalan_) {
        cikisKalan_ = kalan;
        emit cikisBeklemesiDegisti(true, kalan);
    }
}

void AnytypeServisi::planla()
{
    bekleyenYay();
    if (planlandi_)
        return;
    planlandi_ = true;
    QMetaObject::invokeMethod(this, [this] {
        planlandi_ = false;
        bakim();
    }, Qt::QueuedConnection);
}

void AnytypeServisi::bakim()
{
    ++bakimSayisi_;
    if (mesgul_)
        return;   // iş bitince planla() yeniden çağırır
    if (cikisBekliyor_) {
        Mesgul m(this);
        cikisIc();
        return;
    }
    if (kapatBekliyor_) {
        Mesgul m(this);
        kapatIc();
        return;
    }
    if (kapaniyor_)
        return;
    if (!hesapUygun()) {
        if (!uyusmadi_)
            zaman_->start(int(DONUS_YOKLAMA_MS));   // yalnız okunamadı: bakım (nabız, çekme) durup kalmasın
        return;
    }
    donusuDenetle();
    duvarSaatiniDenetle();   // A2-42: işler yürümeden önce
    if (dustu_) {
        Mesgul m(this);
        yenidenBaslat();
    }
    if (oturumVar_ && (durum_ == AnytypeDurumu::Hazir || durum_ == AnytypeDurumu::Esitleniyor)) {
        if (oturumAcik() && (cihazKapatBekliyor_ || yineDeKaydetBekliyor_ || oturumVadesiGeldi())) {
            Mesgul m(this);
            oturumTikIc();
        }
        if (alanBekleniyor_ && simdi() >= alanSonrakiMs_) {
            Mesgul m(this);
            alaniBekle();
            ciftBekcisi_.yazabilir(yazabilir(), simdi());   // A2-7 (m-b): alan beklemesi de yazımı kapatır
        }
        // Yazma kapısı (b): bu açılışta Anytype'ın ilk tam eşitlemesi (alan beklenirken değil; kapı zaten kapalı).
        if (anytypeYoklanabilir() && simdi() >= kapiSonrakiMs_) {
            Mesgul m(this);
            anytypeEsitlemesiniYokla();
        }
        if (esitleyici_ && esitleyici_->vadesiGeldi()) {
            Mesgul m(this);
            esitleyici_->calis();
        }
        // C3: bekleyen kelime işi varken eksik kelime şeması yoklanır (alanYoklamaMs; açılamadıysa daha seyrek).
        if (!kelimeSemasiHazir_ && !alanBekleniyor_ && istemci_ && !alan_.isEmpty() && simdi() >= kelimeSemaSonrakiMs_
            && yazabilir() && kelimeSemasiBekleniyor()) {
            Mesgul m(this);
            QString h;
            if (!kelimeSemasiniHazirla(alan_, &h))
                kelimeSemaSonrakiMs_ = simdi() + kelimeSemaBeklemesi(h);
        }
        // C8/K3: okuma şeması yalnız yazma kapısı açıkken yoklanır ve açılır.
        if (okumaSemaYoklanir_ && !okumaSemasiHazir_ && !alanBekleniyor_ && istemci_ && !alan_.isEmpty()
            && simdi() >= okumaSemaSonrakiMs_ && yazabilir()) {
            Mesgul m(this);
            QString h;
            if (!okumaSemasiniHazirla(alan_, &h))
                okumaSemaSonrakiMs_ = simdi() + okumaSemaBeklemesi(h);
        }
        isleriSurdur();
        // Mesgul yalnız yoklama ve çıkış sırasında (her bakımda alınsaydı bakım kendini yeniden planlardı).
        if (cikisBekleniyor_ && !mesgul_) {
            cikisBeklemesiniIsle();
            if (durum_ == AnytypeDurumu::Kurulmamis)
                return;   // çıkıldı (cikisIc)
        }
    }
    if (yuklenmemisYoklanacak_)
        yuklenmemisiYokla();
    zamanlayiciKur();
}

void AnytypeServisi::yuklenmemisiYokla()
{
    if (mesgul_) {
        yuklenmemisYoklanacak_ = true;   // istemci bir işte: iş bitince (bakim)
        return;
    }
    yuklenmemisYoklanacak_ = false;
    QJsonObject y;
    if (sinamaAlanEsitlemesi_) {
        y = sinamaAlanEsitlemesi_();
    } else if (istemci_ && oturumVar_ && !alan_.isEmpty()) {
        Mesgul m(this);
        y = alanEsitlemesi(alan_);
    }
    // I4: okunamayan ya da eşitlenmemiş durum "yok" sayılmaz: -1 (bilinmiyor; çıkış penceresi "denetlenemedi" der).
    const QString durum = y.value(u"status"_s).toString();
    const QJsonValue sayi = y.value(u"pending_object_count"_s);
    int yuklenmemis = -1;
    if (sayi.isDouble() && sayi.toInt() > 0)
        yuklenmemis = sayi.toInt();
    else if (sayi.isDouble() && (durum == u"synced"_s || durum == u"local_only"_s))
        yuklenmemis = 0;
    emit yuklenmemisDegisti(yuklenmemis);
}

bool AnytypeServisi::yenisiVar(const Is& is) const
{
    for (const Is& j : kuyruk_)
        if (j.sira > is.sira && j.is.tur == is.is.tur && j.is.anahtar == is.is.anahtar)
            return true;
    return false;
}

void AnytypeServisi::isleriSurdur()
{
    ciftBekcisi_.yazabilir(yazabilir(), simdi());   // A2-7: yazımın kesintisiz açık kaldığı süre (oturum tik'inden sonra da)
    const auto uygun = [this]() -> const Is* {
        if (!cekebilir())
            return nullptr;   // başka cihazda canlı oturum var: Anytype'a hiçbir şey yazılmaz (§5.5)
        const bool alanBekleniyor = ilkEsitlemeBekleniyor();
        QMutexLocker l(&isleyiciKilidi_);
        for (const Is& j : kuyruk_)
            if (j.sira != calisanSira_ && j.sonrakiMs <= simdi() && isleyiciler_.contains(j.is.tur) && isAcik(j.is.tur)
                && !(alanBekleniyor && sayfaAcabilir(j.is.tur)) && kelimeAcabilir(j.is))
                return &j;
        return nullptr;
    };
    if (!uygun())
        return;
    Mesgul m(this);
    while (oturumVar_ && !kapaniyor_ && !bekleyenVar() && hesapUygun()) {
        // Uzun iş dizisinde nabız susmasın: işler arasında (motor çağrısı sürmüyorken) oturum denetlenir.
        if (oturumVadesiGeldi())
            oturumTikIc();
        if (esitleyici_ && esitleyici_->vadesiGeldi())
            esitleyici_->calis();
        const Is* bulunan = uygun();
        if (!bulunan)
            break;
        const Is kopya = *bulunan;   // işleyici çalışırken kuyruk değişebilir
        Isleyici isleyici;
        {
            QMutexLocker l(&isleyiciKilidi_);
            isleyici = isleyiciler_.value(kopya.is.tur);
        }
        calisanSira_ = kopya.sira;
        // Dakikalık çekme çoğunlukla yalnız okur: durum göstergesi her dakika yanıp sönmesin.
        if (kopya.is.tur != KITAP_CEK_ISI)
            durumAyarla(AnytypeDurumu::Esitleniyor);
        QString hata;
        bool tamam = false;
        isiBeklet_ = false;
        isiErteleMs_ = 0;
        eksikKayitErtelendi_ = false;
        try {
            tamam = isleyici(*istemci_, kopya.is, &hata);
        } catch (const std::exception& e) {
            HataKaydi::yaz(HataKodu::Esitleme, e);
            hata = QString::fromUtf8(e.what());
        }
        calisanSira_ = 0;
        sonIsBitisMs_ = simdi();
        okumadanSonraIsBitti_ = true;
        int deneme = 0;
        bool dusuruldu = false;
        for (auto it = kuyruk_.begin(); it != kuyruk_.end(); ++it) {
            if (it->sira != kopya.sira)
                continue;
            if (tamam) {
                sonEsitleme_ = QDateTime::currentMSecsSinceEpoch();
                isiSil(it->sira);
                kuyruk_.erase(it);
                // Aynı tür+anahtarlı eski kayıtlar (varsa) yenisi tarafından aşılmıştır.
                for (auto d = kuyruk_.begin(); d != kuyruk_.end();) {
                    if (d->sira < kopya.sira && d->is.tur == kopya.is.tur && d->is.anahtar == kopya.is.anahtar) {
                        isiSil(d->sira);
                        d = kuyruk_.erase(d);
                    } else {
                        ++d;
                    }
                }
            } else if (yenisiVar(kopya)) {
                // Çalışırken aynı tür+anahtarla daha yeni veri geldi: bu (bayat) kayıt yeniden denenmez.
                isiSil(it->sira);
                kuyruk_.erase(it);
                dusuruldu = true;
            } else if (isiErteleMs_ > 0) {
                it->sonrakiMs = simdi() + isiErteleMs_;   // ertelenen iş (çift birleştirme): deneme sayılmaz
                if (eksikKayitErtelendi_ && !it->eksikErtelendi)   // R1-m1: bekleme nedeni günlükte
                    qCInfo(lcAnytypeServisi) << "Kitap sayfasının kaydı eksik; Anytype'a henüz yazılmamış kelimeler bilinince "
                                                "yazılacak (yazılamayan kelime en çok"
                                             << KELIME_TUKENME_DENEMESI << "denemeden sonra beklenmez).";
                it->eksikErtelendi = eksikKayitErtelendi_;
                it->birlesmeBekliyor = false;
                it->eksikNesli = kelimeNesli_;
                it->eksikAktarimBitti = kelimeAktarimiBitti();
            } else if (isiBeklet_) {
                it->sonrakiMs = simdi() + PARK_MS;
                kelimeIsiTukendi(*it);
            } else {
                const int n = std::min(it->deneme, int(std::size(BEKLEME_MS)) - 1);
                it->sonrakiMs = simdi() + BEKLEME_MS[n];
                deneme = ++it->deneme;
                if (it->ilkHataMs < 0)
                    it->ilkHataMs = simdi();
                // m-c: deneme sayısı ve ilk başarısızlıktan bu yana süre birlikte (birkaç saniyelik geçici hata tüketmez).
                if (it->deneme >= KELIME_TUKENME_DENEMESI && simdi() - it->ilkHataMs >= kelimeTukenmeMs_)
                    kelimeIsiTukendi(*it);
            }
            break;
        }
        if (esitleyici_)
            esitleyici_->isBitti(kopya.is, tamam, !tamam && (isiBeklet_ || (!dusuruldu && isiErteleMs_ > 0)), deneme);
        if (kopya.is.tur == KELIME_SAYFASI_ISI) {
            if (tamam || dusuruldu) {
                ++kelimeNesli_;   // R1-m2: kelime dizininin bilinen kümesi değişti
                eksikBeklemeleriniYokla();   // m7
            }
            kelimeIsiBitti(kopya.is.anahtar, tamam, !tamam && (dusuruldu || isiErteleMs_ > 0));
        }
        if (kopya.is.tur == KITAP_SAYFASI_ISI || kopya.is.tur == KELIME_SAYFASI_ISI || kopya.is.tur == CIFT_BIRLESTIR_ISI)
            ciftleriTara();
        bekleyenYay();
        if (!tamam)
            qCWarning(lcAnytypeServisi) << (dusuruldu ? "İş başarısız (daha yenisi var, düşürüldü):" : "İş başarısız (kuyrukta kaldı):")
                                        << kopya.is.tur << anytype::AnytypeIstemcisi::gunlukHatasi(hata);
    }
    if (oturumVar_ && durum_ == AnytypeDurumu::Esitleniyor)
        durumAyarla(AnytypeDurumu::Hazir);
}

void AnytypeServisi::zamanlayiciKur()
{
    zaman_->stop();
    if (!oturumVar_ || kapaniyor_ || uyusmadi_)
        return;
    qint64 en = donusBekliyor_ ? simdi() + DONUS_YOKLAMA_MS : -1;
    if (oturumAcik() && (denetci_ || oturumYeniden_) && (en < 0 || sonrakiOturumMs_ < en))
        en = sonrakiOturumMs_;
    if (alanBekleniyor_ && (en < 0 || alanSonrakiMs_ < en))
        en = alanSonrakiMs_;
    if (anytypeYoklanabilir() && (durum_ == AnytypeDurumu::Hazir || durum_ == AnytypeDurumu::Esitleniyor)
        && (en < 0 || kapiSonrakiMs_ < en))
        en = kapiSonrakiMs_;
    // 8b m10 (dal sonu): kapı kapalıyken çıkış beklemesi zamanlayıcı kurmaz (çevrimdışı saatlerce 200 ms'de bir boşuna
    // uyanılmasın); kapı açılınca (kapiYay → planla), oturum tik'i ve kuyruk değişince bakım zaten çalışır.
    if (cikisBekleniyor_ && yazabilir()) {
        const qint64 c = std::max(cikisSonrakiMs_, simdi() + 200);
        if (en < 0 || c < en)
            en = c;
    }
    if (cekebilir()) {
        const bool alanBekleniyor = ilkEsitlemeBekleniyor();
        QMutexLocker l(&isleyiciKilidi_);
        for (const Is& j : kuyruk_)
            if (j.sira != calisanSira_ && isleyiciler_.contains(j.is.tur) && isAcik(j.is.tur)
                && !(alanBekleniyor && sayfaAcabilir(j.is.tur))
                && kelimeAcabilir(j.is) && (en < 0 || j.sonrakiMs < en))
                en = j.sonrakiMs;
    }
    if (!kelimeSemasiHazir_ && !alanBekleniyor_ && yazabilir() && kelimeSemasiBekleniyor()
        && (en < 0 || kelimeSemaSonrakiMs_ < en))
        en = kelimeSemaSonrakiMs_;
    if (okumaSemaYoklanir_ && !okumaSemasiHazir_ && !alanBekleniyor_ && !alan_.isEmpty() && yazabilir()
        && (en < 0 || okumaSemaSonrakiMs_ < en))
        en = okumaSemaSonrakiMs_;
    if (esitleyici_)
        if (const auto vade = esitleyici_->sonraki(); vade && (en < 0 || *vade < en))
            en = *vade;
    if (en < 0)
        return;
    zaman_->start(int(std::max<qint64>(en - simdi(), 0) + 20));
}

// ---------------------------------------------------------------------------------------------------- yaşam döngüsü

void AnytypeServisi::baslat()
{
    if (acildi_)
        return;
    QDir().mkpath(ayar_.veriDizini);
    if (!depo_) {
        auto d = std::make_unique<Depo>(QDir(ayar_.veriDizini).filePath(u"kelam.sqlite"_s));
        if (d->ac())
            depo_ = std::move(d);
        else
            return acilisiErtele(u"Okur'un veri dosyası şu an açılamıyor, Anytype bekliyor. Kendiliğinden yeniden denenecek."_s);
    }
    if (!sir_ && ayar_.sirYuvasi)
        sir_ = *ayar_.sirYuvasi;
    if (!sir_ && ayar_.sirFabrikasi)
        if (auto ic = ayar_.sirFabrikasi(ayar_.veriDizini))
            sir_ = std::make_shared<BellekteTutanSirDeposu>(std::move(ic), QSet<QString>{SIR_IFADE});
    if (ayar_.sirYuvasi)
        *ayar_.sirYuvasi = sir_;
    // Seçenek bilgisayarındır, hesabın değil: hesap belirsizken ya da sırlar okunamazken de (aşağıdaki erken dönüşler) tazelenir.
    arapcaYaziTipiniTazele();
    QString neden;
    switch (sahibiBelirle(&neden)) {
    case Acilis::Tamam: break;
    case Acilis::Bekle: return;
    case Acilis::DepoOkunamadi:
        return acilisiErtele(u"Okur'un veri dosyası şu an okunamıyor, Anytype bekliyor. Kendiliğinden yeniden denenecek."_s);
    case Acilis::SirOkunamadi: return acilisiErtele(zincirNedeni(), !zincirReddedildi());
    }
    const QString ifade = sirOku(SIR_IFADE);
    const bool okunamadi = ifade.isEmpty() && sirOkunamadi();
    if (okunamadi && !anytype::hesap_bagi::kurulumVar(*depo_)) {
        uyusmadi_ = true;
        return acilisiErtele(zincirNedeni(), !zincirReddedildi());
    }
    acildi_ = true;
    deneme_ = 0;
    emit sahipBelli(sahipEki_);
    if (depo_) {
        alan_ = depo_->durum(ANAHTAR_ALAN).value_or(QString());
        kitapTuru_ = depo_->durum(ANAHTAR_TUR).value_or(QString());
    }
    kuyruguYukle();
    kelimeDurumlariniYay();   // Görev 9: sayfası olan kelimeler
    ciftleriTara();
    kelimeSaltOkunurlariYay();
    kurulu_ = !ifade.isEmpty() || okunamadi;
    kapiYay();   // ilk yayın (kurulu bilgisinden önce: vekil kapıyı kurulu belli olunca bilsin)
    emit kuruluDegisti(kurulu_);
    if (!oturumAcik())
        emit oturumKarariVerildi();   // oturum denetimi yok (yalnız sınamalar): karar beklenmez
    ifadeSaklamasiYay();
    if (!neden.isEmpty())
        hataBildir(neden);
    if (okunamadi) {
        ifadeOkunamadi();
    } else if (kurulu_ && ayar_.otomatikBaslat) {
        Mesgul m(this);
        oturumKur(ifade, false);
    }
    planla();
}

QString AnytypeServisi::zincirNedeni() const
{
    return zincirReddedildi()
        ? u"Anahtar zincirine izin verilmedi; Anytype kelimelerin okunamadı. Yeniden girmen gerekmiyor: izin verip Yeniden dene'ye bas."_s
        : u"Anahtar zinciri yanıt vermedi; Anytype kelimelerin okunamadı. Yeniden girmen gerekmiyor, kendiliğinden yeniden denenecek."_s;
}

void AnytypeServisi::yenidenDenemeyiKur()
{
    denemeSaati_->start(int(DONUS_YOKLAMA_MS << std::min(deneme_++, DENEME_USTU)));
}

void AnytypeServisi::acilisiErtele(const QString& neden, bool yenidenDene)
{
    qCWarning(lcAnytypeServisi) << neden;
    emit acilamadi(neden);
    if (yenidenDene)
        yenidenDenemeyiKur();
}

void AnytypeServisi::ifadeOkunamadi()
{
    const bool ilk = !std::exchange(ifadeBekleniyor_, true);
    motoruDurdur();
    durumAyarla(AnytypeDurumu::Hata);
    if (ilk || deneme_ == 0)
        hataBildir(zincirNedeni());
    if (!zincirReddedildi())
        yenidenDenemeyiKur();
}

AnytypeServisi::Acilis AnytypeServisi::sahibiBelirle(QString* neden)
{
    namespace hb = anytype::hesap_bagi;
    uyusmadi_ = true;   // belirlenene dek hiçbir şey yazılmaz
    sahip_.reset();
    try {
        // Eksiz sırların kimin olduğu: sahip işareti, yoksa yerel kanıt (kurulumun kaydı, motor dizini).
        const auto isaret = sir_ ? sir_->oku(SIR_SAHIP) : std::nullopt;
        const bool isaretOkunamadi = !isaret && sirOkunamadi();
        const bool dizinVar = QFileInfo::exists(motorDizini(ayar_.veriDizini));
        // Dizin kimin olduğunu söylemez; işaret bilinmeden kanıt sayılıp damga yazılmaz.
        if (dizinVar && isaretOkunamadi && !hb::kurulumVar(*depo_) && !depo_->durum(hb::ESKI))
            return Acilis::SirOkunamadi;
        const bool eskiDizin = dizinVar && !isaret;
        const std::optional<QString> sahip = hb::uzlastir(*depo_, eskiDizin);
        if (!sahip) {
            qCWarning(lcAnytypeServisi) << "Bilgisayardaki Okur hesabı belirsiz; Anytype açılmıyor.";
            return Acilis::Bekle;
        }
        nesil_ = hb::nesil(*depo_);
        const auto eski = depo_->durum(hb::ESKI);
        const auto hesapsizBekle = [] {
            qCWarning(lcAnytypeServisi) << "Bilgisayarda bir Okur hesabına ait Anytype kurulumu var, bağlı hesap yok; açılmıyor.";
            return Acilis::Bekle;
        };
        if (sahip->isEmpty()) {
            if (isaret)
                return hesapsizBekle();
            if (isaretOkunamadi)
                return Acilis::SirOkunamadi;
        } else if (depo_->donmemisSaklananVar(*sahip)) {
            // Hesabın saklanan kayıtları depoya dönmeden sayfaları yazılmaz (A2-48); veri servisi açılışta geri koyar. Yalnız ilk
            // çekmenin kararını bekleyenler depodadır (A2-49): onlar için DONUS kapısı yeter.
            return Acilis::DepoOkunamadi;
        }
        // Eksiz sırların bu deponun olduğu yerelden belli mi: belliyse işaret onu değiştirmez.
        const bool belli = sahip->isEmpty() ? eskiDizin || hb::kurulumVar(*depo_) : eski.has_value();
        if (belli) {
            if (sir_ && eski && !isaret && !isaretOkunamadi && sir_->oku(SIR_IFADE) && !sir_->yaz(SIR_SAHIP, eski->toLatin1()))
                qCWarning(lcAnytypeServisi) << "Anytype sırlarının sahibi güvenli depoya yazılamadı.";
        } else if (sir_) {
            if (isaretOkunamadi)
                return Acilis::SirOkunamadi;
            const bool kalmis = !isaret && sir_->oku(SIR_IFADE);
            if (!isaret && !kalmis && sirOkunamadi())
                return Acilis::SirOkunamadi;
            if (sahip->isEmpty() && kalmis)
                return hesapsizBekle();
            if (isaret && QString::fromLatin1(*isaret) == *sahip)
                depo_->durumYaz(hb::ESKI, *sahip);
            else if (kalmis)
                *neden = u"Bu bilgisayarda hangi Okur hesabının olduğu bilinmeyen bir Anytype kurulumu kalmış; kullanılmadı ve "
                         "silinmedi. Kendi hesabının 12 kelimesini gir."_s;
        }
        sahip_ = sahip;
        sahipEki_ = hb::ek(*depo_, *sahip);
        donusBekliyor_ = depo_->durum(hb::DONUS).has_value();
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Anytype kurulumunun sahibi okunamadı:" << e.what();
        sahip_.reset();
        return Acilis::DepoOkunamadi;
    }
    uyusmadi_ = false;
    depo_->yazimKosuluAyarla([this] { return anytype::hesap_bagi::uygun(*depo_, *sahip_, nesil_); });
    donusuDenetle();
    return Acilis::Tamam;
}

AnytypeServisi::HesapBagi AnytypeServisi::hesapBagi() const
{
    if (!sahip_)
        return HesapBagi::Uyusmuyor;
    try {
        return anytype::hesap_bagi::uygun(*depo_, *sahip_, nesil_) ? HesapBagi::Uygun : HesapBagi::Uyusmuyor;
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Okur hesabı okunamadı; Anytype'a yazılmıyor:" << e.what();
        return HesapBagi::Okunamadi;
    }
}

bool AnytypeServisi::hesapUygun()
{
    if (uyusmadi_)
        return false;
    const HesapBagi b = hesapBagi();
    if (b == HesapBagi::Uyusmuyor) {
        uyusmadi_ = true;
        qCInfo(lcAnytypeServisi) << "Okur hesabı değişti; önceki hesabın Anytype kurulumu bırakılıyor.";
        emit hesapUyusmadi();
    }
    return b == HesapBagi::Uygun;
}

void AnytypeServisi::hesabiDenetle()
{
    if (kapaniyor_)
        return;
    if (acildi_)
        hesapUygun();
    else
        baslat();   // açılışta belirsizdi: hesap belli olmuş olabilir
}

void AnytypeServisi::donusuDenetle()
{
    if (!donusBekliyor_)
        return;
    try {
        okurEsitlemesiKapali_ = depo_->durum(esitleme_durum::ONAY) != u"1"_s;
        if (depo_->durum(esitleme_durum::ILK_CEKME) != u"1"_s)
            return kapiYay();
        depo_->durumSil(anytype::hesap_bagi::DONUS);
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Dönen kurulumun durumu okunamadı:" << e.what();
        return;
    }
    donusBekliyor_ = false;
    qCInfo(lcAnytypeServisi) << "Hesabın kayıtları Okur sunucusundan indi; Anytype kaldığı yerden sürüyor.";
    kapiYay();
    kayitlarDegisti();
}

void AnytypeServisi::girisYap(QString ifade)
{
    if (kapaniyor_)
        return;
    if (mesgul_) {
        hataBildir(u"Anytype şu an başka bir işle meşgul; biraz sonra yeniden dene."_s);
        return;
    }
    ifade = ifade.simplified();
    if (ifade.isEmpty()) {
        hataBildir(u"Kurtarma ifadesi boş."_s);
        return;
    }
    Mesgul m(this);
    oturumKur(ifade, false, true);
}

void AnytypeServisi::hesapOlustur()
{
    if (kapaniyor_)
        return;
    if (mesgul_) {
        hataBildir(u"Anytype şu an başka bir işle meşgul; biraz sonra yeniden dene."_s);
        return;
    }
    if (kurulu_) {
        hataBildir(u"Bu cihazda zaten bir Anytype hesabı var."_s);
        return;
    }
    Mesgul m(this);
    oturumKur(QString(), true);
}

void AnytypeServisi::ifadeyiYenidenYayinla()
{
    if (!hesapUygun())
        return;
    const QString ifade = sirOku(SIR_IFADE);
    if (!ifade.isEmpty())
        emit yeniIfade(ifade);
}

void AnytypeServisi::kurulumuBirak()
{
    if (!mesgul_ || durum_ != AnytypeDurumu::Baslatiliyor)
        return;
    kurulumBirakildi_ = true;
    if (istemci_)
        istemci_->acilisiKes();
}

void AnytypeServisi::yenidenDene()
{
    if (sir_) {
        sir_->reddiUnut();
        if (sir_->bekleyenVar() && !sir_->bekleyeniYaz())
            ifadeYazilamadi(sir_->sonHata());
    }
    denemeyiSurdur();
}

void AnytypeServisi::denemeyiSurdur()
{
    if (kapaniyor_)
        return;
    if (mesgul_)
        return;
    denemeSaati_->stop();
    if (!acildi_)
        return baslat();
    const QString ifade = sirOku(SIR_IFADE);
    if (ifade.isEmpty() && sirOkunamadi())
        return ifadeOkunamadi();
    const bool bekleniyordu = std::exchange(ifadeBekleniyor_, false);
    if (bekleniyordu)
        deneme_ = 0;
    if (ifade.isEmpty()) {
        if (bekleniyordu) {   // okunabildi, gerçekten yok
            durumAyarla(AnytypeDurumu::Kurulmamis);
            kuruluAyarla(false);
        }
        return;
    }
    if (bekleniyordu && !ayar_.otomatikBaslat)
        return durumAyarla(AnytypeDurumu::Kurulmamis);
    Mesgul m(this);
    oturumKur(ifade, false);
}

std::unique_ptr<anytype::AnytypeIstemcisi> AnytypeServisi::yeniIstemci()
{
    auto i = std::make_unique<anytype::AnytypeIstemcisi>();
    i->istekKapisiAyarla([this] { return hesapUygun(); });
    return i;
}

bool AnytypeServisi::motoruBaslat(QString* hata)
{
    const QString yol = ayar_.motorYolu.isEmpty() ? anytype::motorYolu() : ayar_.motorYolu;
    if (yol.isEmpty()) {
        *hata = u"Anytype motoru bulunamadı."_s;
        return false;
    }
    const QString dizin = motorDizini(ayar_.veriDizini, sahipEki_);
    QDir().mkpath(dizin);
    istemci_ = yeniIstemci();
    connect(istemci_.get(), &anytype::AnytypeIstemcisi::motorDustu, this, [this](int kod) { motorDustuIsle(kod); });
    return istemci_->baslat({yol, dizin, std::chrono::seconds(ayar_.motorHazirSn)}, hata);
}

void AnytypeServisi::motoruDurdur()
{
    // A2-42: yeni motor kendi eşitlemesini baştan yapar (çöküş sonrası yeniden başlatma, yeniden deneme, giriş).
    anytypeKosulunuYenidenKur("motor durdu");
    anytypeHatasi_ = false;   // m2: yeni motorun okuması söyler
    oturumVar_ = false;
    alanBekleniyor_ = false;
    yeniAlanIzni_ = false;
    yuklenenAlan_.clear();
    alanBeklemesiYay(0);
    alanDurumuYay(0, false);
    cevrimdisiYay(false);
    // Oturum nesnesi istemciye bağlıdır; denetçi (durumu) yeniden kurulur. Yayınlanan durum (şerit) ilk tik'e dek kalır.
    denetciyiKaldir();
    oturumNesnesi_.reset();
    if (!istemci_)
        return;
    istemci_->kapat();
    istemci_.reset();
}

void AnytypeServisi::motorDustuIsle(int kod)
{
    if (!oturumVar_ || kapaniyor_)
        return;   // bizim durdurduğumuz ya da kurulumda olan motor
    qCWarning(lcAnytypeServisi) << "Anytype motoru beklenmedik biçimde çıktı, kod" << kod;
    oturumVar_ = false;
    dustu_ = true;
    durumAyarla(AnytypeDurumu::Baslatiliyor);
    planla();   // yeniden başlatma, süren çağrı bitince (bakim)
}

void AnytypeServisi::yenidenBaslat()
{
    dustu_ = false;
    const qint64 simdiMs = simdi();
    while (!yenidenBaslatmalar_.empty() && simdiMs - yenidenBaslatmalar_.front() > YENIDEN_BASLATMA_PENCERESI_MS)
        yenidenBaslatmalar_.pop_front();
    if (int(yenidenBaslatmalar_.size()) >= YENIDEN_BASLATMA_SINIRI) {
        motoruDurdur();
        durumAyarla(AnytypeDurumu::Hata);
        hataBildir(u"Anytype motoru art arda çöktü; yeniden başlatılmıyor. Ayarlar'dan yeniden deneyebilirsin."_s);
        return;
    }
    yenidenBaslatmalar_.push_back(simdiMs);
    const QString ifade = sirOku(SIR_IFADE);
    if (ifade.isEmpty() && sirOkunamadi())
        return ifadeOkunamadi();
    if (ifade.isEmpty()) {
        motoruDurdur();
        durumAyarla(AnytypeDurumu::Kurulmamis);
        return;
    }
    oturumKur(ifade, false);
}

QString AnytypeServisi::kullaniciHatasi(Asama asama, const QString& ayrinti)
{
    // Ayrıntı (yöntem adı ve kod; motorun açıklaması ve alan kimliği değil, A3-23) yalnız günlüğe; kullanıcıya Türkçe cümle.
    if (!ayrinti.isEmpty())
        qCWarning(lcAnytypeServisi).noquote() << "Anytype kurulumu düştü:" << anytype::AnytypeIstemcisi::gunlukHatasi(ayrinti);
    switch (asama) {
    case Asama::Motor:
        return u"Anytype başlatılamadı. Okur'u kapatıp yeniden açmayı dene."_s;
    case Asama::Olusturma:
        return u"Anytype hesabı oluşturulamadı. Biraz sonra yeniden dene."_s;
    case Asama::Giris:
        // WalletRecover BAD_INPUT (2): ifade yanlış (en sık hata).
        if (ayrinti.startsWith(u"WalletRecover: motor hatası 2:"_s))
            return u"Bu 12 kelimeyle hesaba girilemedi. Kelimeleri denetleyip yeniden dene."_s;
        return u"Anytype hesabına girilemedi. Biraz sonra yeniden dene."_s;
    case Asama::Alan:
        break;
    }
    return u"Anytype'ta Kitaplar alanı hazırlanamadı. Yeniden dene."_s;
}

void AnytypeServisi::oturumuBasarisizBitir(const QString& metin)
{
    motoruDurdur();
    durumAyarla(kurulu_ ? AnytypeDurumu::Hata : AnytypeDurumu::Kurulmamis);
    if (!kurulumKesildi())
        hataBildir(metin);
}

bool AnytypeServisi::oturumKur(const QString& ifadeGirdi, bool yeniHesap, bool okurGirdi)
{
    if (!hesapUygun()) {   // motor başka hesabın kurulumuyla açılmaz
        if (!uyusmadi_)
            hataBildir(u"Okur'un veri dosyası şu an okunamıyor. Biraz sonra yeniden dene."_s);
        return false;
    }
    kurulumBirakildi_ = false;
    durumAyarla(AnytypeDurumu::Baslatiliyor);
    motoruDurdur();
    QString h;
    if (!motoruBaslat(&h) || kurulumKesildi()) {   // kesme isteği istemci açılışa başlamadan geldiyse
        oturumuBasarisizBitir(kullaniciHatasi(Asama::Motor, h));
        return false;
    }
    std::optional<anytype::Oturum> oturum;
    std::optional<SirHatasi> yazilamadi;
    QString ifade = ifadeGirdi;
    if (yeniHesap) {
        QString yeni;
        oturum = istemci_->hesapOlustur(u"Okur"_s, ayar_.ag, &yeni, &h, ayar_.hesapOlusturmaMs);
        // Okurun bıraktığı, kelimeleri hiç gösterilmemiş kurulum baştan başlar.
        if (!yeni.isEmpty() && !cikisBekliyor_ && !(kurulumBirakildi_ && !oturum)) {
            // Sonuç ne olursa olsun hemen sakla (hesap ağda oluşmuş olabilir).
            if (sirYaz(SIR_IFADE, yeni))
                kuruluAyarla(true);
            else if (sir_ && sir_->sonHata() == SirHatasi::ZamanAsimi) {
                ifadeYazilamadi(SirHatasi::ZamanAsimi);
                kuruluAyarla(true);   // kelimeler bellekte, yazım yeniden denenir; ikinci hesap açılmasın
            } else
                hataBildir(u"Kurtarma ifadesi güvenli depoya yazılamadı; ifadeyi kaydet."_s);
            ifade = yeni;
            // Sonraki adımlar (alan hazırlama...) düşse bile kullanıcı ifadeyi görmeli.
            if (hesapUygun())
                emit yeniIfade(yeni);
        }
        if (!oturum) {
            oturumuBasarisizBitir(kullaniciHatasi(Asama::Olusturma, h));
            return false;
        }
    } else {
        // Kayıtlı API anahtarı, onu üreten hesabın (`anytype.hesap`) kendisi açılırsa denenir; başka hesapta yenisi üretilir.
        // İfadeye bakılmaz: anahtar zinciri yoksa ifade saklanmaz (P46), her açılışta yeni anahtar birikirdi (dal düzeltmesi m2).
        const QString anahtarHesabi = depo_ ? depo_->durum(ANAHTAR_HESAP).value_or(QString()) : QString();
        oturum = istemci_->hesabaGir(ifade, ayar_.ag, &h, sirOku(SIR_ANAHTAR), anahtarHesabi,
            okurGirdi || anahtarHesabi.isEmpty() ? ayar_.ilkGirisMs : ayar_.hesapAcmaMs);
        if (!oturum) {
            oturumuBasarisizBitir(kullaniciHatasi(Asama::Giris, h));
            return false;
        }
        if (sirOku(SIR_IFADE) != ifade && !sirYaz(SIR_IFADE, ifade))
            yazilamadi = sir_ ? sir_->sonHata() : SirHatasi::Diger;
        kuruluAyarla(true);
    }
    const QByteArray anahtar = istemci_->apiAnahtari();
    if (!anahtar.isEmpty() && sirOku(SIR_ANAHTAR).toUtf8() != anahtar)
        sirYaz(SIR_ANAHTAR, QString::fromUtf8(anahtar));
    const bool hazir = hesapHazir(oturum->hesapId, yeniHesap);
    if (yazilamadi)   // Hazir eski hatayı siler: ondan sonra
        ifadeYazilamadi(*yazilamadi);
    return hazir;
}

bool AnytypeServisi::hesapHazir(const QString& hesapId, bool yeniHesap)
{
    if (depo_) {
        const QString onceki = depo_->durum(ANAHTAR_HESAP).value_or(hesapId);
        if (onceki != hesapId && depo_->durum(ANAHTAR_ALAN) && !depo_->durum(ANAHTAR_ALAN_HESABI))
            durumKaydet(ANAHTAR_ALAN_HESABI, onceki);
    }
    durumKaydet(ANAHTAR_HESAP, hesapId);
    alanHazirlikHatasi_ = 0;
    semaTamam_ = 0;
    kelimeAlani_.clear();   // motor yeniden açıldı: o alana bu arada başka cihaz da yazmış olabilir
    alanAcmaKaydiniOku(hesapId);
    QString h, alan;
    int kitaplar = 0;
    Hazirlik hz = Hazirlik::Hata;
    const bool liste = !alanBozuk_ && kitaplarAlani(&alan, nullptr, &h, &kitaplar);
    if (alanBozuk_)
        h = u"sınama: alan hazırlama düştü"_s;
    if (alan.isEmpty())
        alan_.clear();
    if (liste) {
        // Eşitlenme beklenmeden yalnız hesabın açıldığı anda (ya da ağsız) açılır: sonraki açılışta aynı kelimelerle başka
        // cihazda "Kitaplar" açılmış olabilir.
        const bool hemenAcilir = !alanAcmaKayitli_
            && (yeniHesap || (ayar_.ag != anytype::AgKipi::Varsayilan && !alanSaklaniyor()));
        // Bekle, Yukleniyor: öbür cihazın alanı ya da şeması iniyor, hazırlık yoklamada sürer.
        hz = alan.isEmpty() && !hemenAcilir ? Hazirlik::Bekle : alaniHazirla(alan, &h);
    }
    // Geçici hata açılmış hesabı yakmaz: hazırlık yoklamada sürer.
    if (alanDenemesiBitti(hz, h))
        return alanHatasiylaBitir(h);
    const bool bekle = hz != Hazirlik::Tamam;
    QString sh;
    const QString surum = istemci_->motorSurumu(&sh);
    if (!surum.isEmpty())
        emit motorSurumuBelli(surum);
    if (bekle) {
        dustu_ = istemci_->apiAnahtari().isEmpty();   // motor bu aşamada çöktü (oturum yokken motorDustuIsle saymaz)
        // Var olan hesabın alanı (ya da alanın şeması) henüz inmemiş olabilir. Oturum açıktır; alan hazır olana dek hiçbir iş
        // koşmaz. Beklemenin başı kalıcıdır (yeniden açılışta süre baştan başlamaz).
        alanBekleniyor_ = true;
        alanTamam_ = 0;
        alanKumesi_.clear();
        yeniAlanIzni_ = false;
        alanSonrakiMs_ = simdi() + (hz == Hazirlik::Bekle ? 0 : alanDenemeArasi());
        const qint64 simdiMs = QDateTime::currentMSecsSinceEpoch();
        alanBeklemeBasi_ = depo_ ? depo_->durum(ANAHTAR_ALAN_BEKLEME).value_or(QString()).toLongLong() : 0;
        if (alanBeklemeBasi_ <= 0 || alanBeklemeBasi_ > simdiMs) {
            alanBeklemeBasi_ = simdiMs;
            durumKaydet(ANAHTAR_ALAN_BEKLEME, QString::number(simdiMs));
        }
    } else {
        alanSil(ANAHTAR_ALAN_BEKLEME);
    }
    oturumVar_ = true;
    kurulumBirakildi_ = false;   // hesap açıldı: geç kalan "Geri" sonraki hataları susturmasın
    durumAyarla(AnytypeDurumu::Hazir);
    alanDurumuYay(0, kitaplar > 1);
    if (bekle)
        alanBeklemesiYay(beklemeDurumu(hz, false));
    else
        oturumuBaslat();
    return true;
}

bool AnytypeServisi::alanDenemesiBitti(Hazirlik hz, const QString& hata)
{
    if (hz != Hazirlik::Hata && hz != Hazirlik::AcmaDustu) {
        alanHazirlikHatasi_ = 0;
        return false;
    }
    const auto gunluk = [&] {
        qCWarning(lcAnytypeServisi).noquote() << "Anytype alanı hazırlanamadı (yeniden denenecek):"
                                              << anytype::AnytypeIstemcisi::gunlukHatasi(hata);
        return false;
    };
    const bool gecici = geciciHata(hata);
    if (hz == Hazirlik::AcmaDustu) {
        if (!anytype::AnytypeIstemcisi::uygulanmadigiKesin(hata)) {
            // Motor alanı isteğin son adımlarından önce açar, yanıtsız kalan isteği de sürdürür; yeniden açmak ikinci bir
            // "Kitaplar" doğururdu.
            alanAcmaHatasi_ = hata;
            alanAcmaBekleMs_ = simdi()
                + (httpKodu(hata) > 0 || kimliksizYanit(hata) ? ayar_.alanAcmaYanitliMs : ayar_.alanAcmaYanitsizMs);
            return gunluk();
        }
        alanAcmaKaydiniSil();
        if (!gecici)
            return true;
    }
    const int sinir = gecici ? ALAN_GECICI_DENEMESI : alanBekleniyor_ ? ALAN_HAZIRLIK_DENEMESI : 1;
    return ++alanHazirlikHatasi_ >= sinir || gunluk();
}

bool AnytypeServisi::alanHatasiylaBitir(const QString& hata)
{
    alanSil(ANAHTAR_ALAN_BEKLEME);   // elle yeniden denemenin süresi baştan
    oturumuBasarisizBitir(kullaniciHatasi(Asama::Alan, hata));
    return false;
}

qint64 AnytypeServisi::alanDenemeArasi() const
{
    return qint64(ayar_.alanYoklamaMs) << std::clamp(alanHazirlikHatasi_ - 1, 0, 3);
}

bool AnytypeServisi::alanAcmaKaydet()
{
    if (!depo_)
        return false;
    try {
        const QJsonObject kayit{{u"hesap"_s, depo_->durum(ANAHTAR_HESAP).value_or(QString())},
            {u"an"_s, QDateTime::currentMSecsSinceEpoch()}};
        depo_->durumYaz(ANAHTAR_ALAN_ACMA, QString::fromUtf8(QJsonDocument(kayit).toJson(QJsonDocument::Compact)));
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Alan açma kaydı yazılamadı:" << e.what();
        return false;
    }
    alanAcmaKayitli_ = true;
    alanAcmaHatasi_.clear();
    return true;
}

void AnytypeServisi::alanAcmaKaydiniSil()
{
    if (!alanAcmaKayitli_)
        return;
    alanSil(ANAHTAR_ALAN_ACMA);
    alanAcmaKayitli_ = false;
    alanAcmaHatasi_.clear();
}

void AnytypeServisi::alanAcmaKaydiniOku(const QString& hesapId)
{
    alanAcmaHatasi_.clear();
    alanAcmaKayitli_ = false;
    alanAcmaBekleMs_ = simdi() + ayar_.alanAcmaYanitsizMs;
    if (!depo_)
        return;
    try {
        const auto kayit = depo_->durum(ANAHTAR_ALAN_ACMA);
        if (!kayit)
            return;
        alanAcmaKayitli_ = true;
        const QJsonObject o = QJsonDocument::fromJson(kayit->toUtf8()).object();
        if (!o.isEmpty() && o.value(u"hesap"_s).toString() != hesapId)
            return alanAcmaKaydiniSil();
        // Kalan süre; saat geri alınmışsa bütünü, kayıt bozuksa hiç (kendiliğinden yine açılmaz).
        const qint64 gecen = QDateTime::currentMSecsSinceEpoch() - o.value(u"an"_s).toInteger();
        if (gecen >= 0)
            alanAcmaBekleMs_ -= std::min<qint64>(gecen, ayar_.alanAcmaYanitsizMs);
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Alan açma kaydı okunamadı:" << e.what();
        alanAcmaKayitli_ = true;   // bilinmiyor: kendiliğinden açılmasın
    }
}

void AnytypeServisi::alanSil(const QString& anahtar)
{
    if (!depo_)
        return;
    try {
        depo_->durumSil(anahtar);
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum silinemedi:" << anahtar << e.what();
    }
}

void AnytypeServisi::alanDurumuYay(int sorun, bool ikiAlan)
{
    if (sorun == alanSorunu_ && ikiAlan == ikiAlan_)
        return;
    alanSorunu_ = sorun;
    ikiAlan_ = ikiAlan;
    emit alanDurumu(sorun, ikiAlan);
    engelliyseBeklemeyiBirak();
}

void AnytypeServisi::alaniYenidenAra()
{
    if (!alanBekleniyor_)
        return;
    alanSonrakiMs_ = simdi();
    planla();
}

void AnytypeServisi::yeniAlanAc()
{
    if (!alanBekleniyor_ || !alanAcmaHatasi_.isEmpty())   // düşen isteğin alanı aranıyor: geç gelen basış
        return;
    yeniAlanIzni_ = true;
    alanSonrakiMs_ = simdi();
    planla();
}

void AnytypeServisi::alanBeklemesiYay(int durum)
{
    if (durum == alanBeklemesi_)
        return;
    alanBeklemesi_ = durum;
    emit aktarimBeklemesi(durum);
}

bool AnytypeServisi::alanSaklaniyor() const
{
    if (!depo_)
        return false;
    try {
        const QString hesap = depo_->durum(ANAHTAR_HESAP).value_or(QString());
        return !depo_->durum(ANAHTAR_ALAN).value_or(QString()).isEmpty()
            && depo_->durum(ANAHTAR_ALAN_HESABI).value_or(hesap) == hesap;
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Saklanan alan okunamadı:" << e.what();
        return true;   // bilinmiyor: kendiliğinden açılmasın
    }
}

int AnytypeServisi::beklemeDurumu(Hazirlik hz, bool uzun)
{
    if (hz != Hazirlik::Yukleniyor) {
        yuklenenAlan_.clear();
    } else if (yuklenenAlan_ != alan_) {
        yuklenenAlan_ = alan_;
        yuklemeBasiMs_ = simdi();
    }
    if (!yuklenenAlan_.isEmpty() && kelimeAlani_ != alan_ && simdi() - yuklemeBasiMs_ >= ayar_.alanInmediMs)
        return 3;
    return uzun ? 2 : 1;
}

// Var olan hesapta "Kitaplar" alanı yok (ya da var ama şeması inmedi): yeniden aranır; hesabın bilinen bütün alanları art
// arda ALAN_TAMAM_SAYISI kez eşitlenmiş okunmadan yenisi açılmaz. Alanların listesi hesabın kendi (teknik) alanından gelir, API
// anahtarı onun durumunu okuyamaz: bu yüzden hiç alan görünmüyorsa liste inmemiştir (her hesabın ilk alanı vardır), yeni alan
// görününce sayım baştan. Kullanıcı "Yeni alan aç"ı onayladıysa (yeniAlanIzni_) eşitleme beklenmez, ama liste okunamazsa ya
// da görünen bir alan bağlanamıyorsa yine açılmaz (çift alan riski en çok o zaman). Sonucu bilinmeyen bir açma isteği varken
// (alanAcmaKayitli_) yalnız o onayla ve isteğin süresi dolunca açılır; düğme eşitlenmiş okumalardan sonra hemen çıkar. Bu
// hesabın saklanan alanı listede yoksa da öyle: motor yükleyemediği alanı listeden düşürür, kendiliğinden açmak eldeki
// alanın kayıtlarını silip aktarımı baştan başlatırdı.
void AnytypeServisi::alaniBekle()
{
    QString h, alan;
    QStringList alanlar;
    int kitaplar = 0;
    const bool izin = std::exchange(yeniAlanIzni_, false);
    const bool agsiz = ayar_.ag != anytype::AgKipi::Varsayilan;
    const bool liste = kitaplarAlani(&alan, &alanlar, &h, &kitaplar);
    // Hiç alan görünmüyorsa liste inmemiştir (her hesabın ilk alanı vardır): bağlanılamıyor sayılır, "Yeni alan aç" çıkmaz.
    bool hazir = false, bulundu = false, onayGerek = false, baglanamiyor = !liste || alanlar.isEmpty();
    if (!liste) {
        alanTamam_ = 0;
    } else {
        if (alan.isEmpty())
            alan = alan_;   // bu beklemede açıldı, hazırlığı yarım kaldı
        hazir = bulundu = !alan.isEmpty();
    }
    if (!hazir && liste) {
        bool esit = agsiz || !alanlar.isEmpty();
        if (agsiz)
            baglanamiyor = false;   // eşitlenecek yer yok: alanların durumu sorulmaz
        for (const QString& id : agsiz ? QStringList() : alanlar) {
            const QJsonObject y = alanEsitlemesi(id);
            const QString d = y.value(u"status"_s).toString();
            esit = esit && alanOkumasi(y) != AlanOkumasi::Hayir;
            baglanamiyor = baglanamiyor || d.isEmpty() || agYok(d);
        }
        if (alanlar != alanKumesi_)
            alanTamam_ = 0;
        alanKumesi_ = alanlar;
        alanTamam_ = esit ? alanTamam_ + 1 : 0;
        onayGerek = alanAcmaKayitli_ || alanSaklaniyor();
        hazir = (izin && !baglanamiyor) || (!onayGerek && (agsiz || alanTamam_ >= ALAN_TAMAM_SAYISI));
    }
    // Motor çağrıları olay döngüsünde bekler: bu arada çıkış, kapanış ya da çökme gelmiş olabilir.
    if (!oturumVar_ || kapaniyor_ || bekleyenVar()) {
        yeniAlanIzni_ = yeniAlanIzni_ || izin;   // basış kaybolmasın: yeniden kurulumda sürer
        return;
    }
    if (!hesapUygun()) {   // Okur hesabı bu arada değişti (ya da okunamadı): düşen istekler sayılmaz
        yeniAlanIzni_ = izin;
        alanSonrakiMs_ = simdi() + ayar_.alanYoklamaMs;
        return;
    }
    const auto acmaSuruyor = [&] { return liste && !bulundu && alanAcmaKayitli_ && simdi() < alanAcmaBekleMs_; };
    bool acmaBekler = acmaSuruyor();
    if (acmaBekler)
        hazir = false;
    if (liste && !bulundu && !hazir && !acmaBekler && !alanAcmaHatasi_.isEmpty()) {
        alanHatasiylaBitir(QString(alanAcmaHatasi_));
        return;
    }
    if (!liste || acmaBekler)
        yeniAlanIzni_ = izin;   // onay, karar verilebilene dek geçerli
    else if (izin && !hazir)
        hataBildir(u"Anytype'a bağlanılamıyor; yeni alan açılmadı. Bağlanınca yeniden deneyebilirsin."_s);
    const Hazirlik hz = !liste ? Hazirlik::Hata : hazir ? alaniHazirla(alan, &h) : Hazirlik::Bekle;
    if (hz == Hazirlik::Tamam) {
        alanBekleniyor_ = false;
        alanTamam_ = 0;
        semaTamam_ = 0;
        alanSil(ANAHTAR_ALAN_BEKLEME);
        alanBeklemesiYay(0);
        alanDurumuYay(0, kitaplar > 1);
        oturumuBaslat();
        planla();
        return;
    }
    if (bekleyenVar())
        return;
    if (alanDenemesiBitti(hz, h)) {
        alanHatasiylaBitir(h);
        return;
    }
    if (hz == Hazirlik::AcmaDustu)   // istek işlenmediyse onay geçerli; belirsizse istek sürerken gelen basış da sayılmaz
        yeniAlanIzni_ = !alanAcmaKayitli_ && (izin || yeniAlanIzni_);
    acmaBekler = acmaSuruyor();   // açma şimdi düşmüş olabilir
    const bool uzun = QDateTime::currentMSecsSinceEpoch() - alanBeklemeBasi_ >= ayar_.alanTavanMs;
    // Kendiliğinden açılmayacaksa alanlar eşitlenmiş okununca sıra kullanıcıdadır: tavan beklenmez.
    const bool onayBekler = onayGerek && !acmaBekler && alanTamam_ >= ALAN_TAMAM_SAYISI;
    alanBeklemesiYay(beklemeDurumu(hz, uzun));
    alanDurumuYay(bulundu || acmaBekler || !(uzun || onayBekler) ? 0 : baglanamiyor ? 2 : 1, kitaplar > 1);
    const bool seyrek = onayBekler
        || (uzun && (hz == Hazirlik::Yukleniyor || (alanTamam_ == 0 && semaTamam_ == 0 && !hazir && !acmaBekler)));
    alanSonrakiMs_ = simdi()
        + (hz == Hazirlik::Hata || hz == Hazirlik::AcmaDustu ? alanDenemeArasi()
                                                             : seyrek ? ayar_.cekmeAraligiMs : ayar_.alanYoklamaMs);
}

QJsonArray AnytypeServisi::sayfalar(const QString& yol, QString* hata, bool tamKimlik)
{
    QJsonArray hepsi;
    constexpr int SAYFA = 100;
    for (int ofset = 0, tur = 0; tur < 200; ++tur) {
        QList<std::pair<QString, QString>> sorgu{{u"limit"_s, QString::number(SAYFA)}, {u"offset"_s, QString::number(ofset)}};
        if (tamKimlik)
            sorgu.append({u"ids"_s, u"full"_s});   // alanOlustur'un döndürdüğü "<cid>.<anahtar>" biçimi (saklanan)
        const auto y = istemci_->istek("GET", yol, std::nullopt, hata, sorgu);
        if (!y)
            return {};
        const QJsonArray veri = y->value(u"data"_s).toArray();
        for (const QJsonValue& v : veri)
            hepsi.append(v);
        if (!y->value(u"has_more"_s).toBool() || veri.isEmpty())
            break;
        ofset += int(veri.size());
    }
    return hepsi;
}

bool AnytypeServisi::kitaplarAlani(QString* alan, QStringList* hepsi, QString* hata, int* kitaplar)
{
    hata->clear();
    const QJsonArray alanlar = sayfalar(u"/v2/spaces"_s, hata, true);
    if (!hata->isEmpty() && alanlar.isEmpty())
        return false;
    hata->clear();
    alan->clear();
    const QString saklanan = depo_ ? depo_->durum(ANAHTAR_ALAN).value_or(QString()) : QString();
    bool saklananVar = false;
    int sayi = 0;
    for (const QJsonValue& v : alanlar) {
        const QString id = v.toObject().value(u"id"_s).toString();
        if (hepsi)
            hepsi->append(id);
        saklananVar = saklananVar || (!saklanan.isEmpty() && id == saklanan);
        // Bütün cihazlar aynı alanda buluşsun: kimliği küçük olan (saklananı öne almak cihazları kalıcı ayırırdı).
        if (v.toObject().value(u"name"_s).toString() == ALAN_ADI) {
            ++sayi;
            if (alan->isEmpty() || id < *alan)
                *alan = id;
        }
    }
    if (alan->isEmpty() && saklananVar)
        *alan = saklanan;   // adı değiştirilmiş
    // Listede duran saklanandan başkasına ancak verisi inince geçilir: geçiş eskisinin kayıtlarını siler, inmeyen alan ise
    // eşitlemeyi durdururdu.
    if (saklananVar && *alan != saklanan) {
        const QJsonObject y = alanEsitlemesi(*alan);
        if (y.isEmpty() || anytype::AnytypeIstemcisi::alanYukleniyor(y))
            *alan = saklanan;
    }
    if (kitaplar)
        *kitaplar = sayi;
    return true;
}

bool AnytypeServisi::alanDegisti(const QString& yeni)
{
    namespace dk = anytype::defter_kaydi;
    qCInfo(lcAnytypeServisi) << "Kullanılan Anytype alanı değişti; kitaplar yeni alana yeniden aktarılacak.";
    QStringList surumlu;   // sürümleri önceki hâllere çevrilen notlar
    if (depo_) {
        const bool tamam = depo_->islem([&] {
            // Sayfadan okunmuş sürümler yeni sayfada yoktur; ilk okumada silinirlerdi (I1). Defter'in saklanan önceki hâllerine
            // çevrilir: notun sıradaki `not_yaz` işi onları yeni sayfaya "Önceki sürüm" olarak yazar.
            const qint64 simdiMs = QDateTime::currentMSecsSinceEpoch();
            for (const auto& [anahtar, deger] : depo_->durumlar(dk::SURUM_ONEKI)) {
                const QString not_ = anahtar.mid(dk::SURUM_ONEKI.size());
                const QList<anytype::SurumNotu> l = dk::surumler(*depo_, not_);
                for (qsizetype i = 0; i < l.size(); ++i) {
                    const QStringList parca = l[i].baslik.split(u" · "_s);   // "Önceki sürüm · <ad> · <zaman>"
                    const QString ad = parca.size() >= 2 && !parca[1].trimmed().isEmpty() ? parca[1].trimmed() : u"başka cihaz"_s;
                    // Özgün zaman başlıkta (`NotEsitleyici::surumBloklari` biçimi); okunamazsa taşıma anı.
                    const QDateTime ozgun = parca.size() >= 3
                        ? QLocale(QLocale::Turkish, QLocale::Turkey).toDateTime(parca[2].trimmed(), u"dd MMM yyyy HH:mm"_s)
                        : QDateTime();
                    dk::oncekiYaz(*depo_, not_, {QString(), ad, ozgun.isValid() ? ozgun.toMSecsSinceEpoch() : simdiMs + i, l[i].metin});
                }
                depo_->durumSil(anahtar);
                if (!l.isEmpty())
                    surumlu << not_;
            }
            for (const QString& o : ALANA_BAGLI_ONEKLER)
                depo_->durumOnekiSil(o);
            for (const QString& a : ALANA_BAGLI_ANAHTARLAR)
                depo_->durumSil(a);
            depo_->durumYaz(ANAHTAR_ALAN, yeni);
        });
        if (!tamam) {
            qCWarning(lcAnytypeServisi) << "Alana bağlı durum anahtarları silinemedi; alan değiştirilmedi.";
            return false;
        }
        kelimeSaltOkunurlariYay();   // anytype.kelime.* alana bağlıdır
        kelimeDurumlariniYay();
        for (const QString& not_ : std::as_const(surumlu)) {
            const auto k = depo_->kayit(isaret_ns::NOT, not_);
            if (k && !k->silindi && k->doc)
                devamEkle({NOT_YAZ_ISI, not_, QJsonObject{{u"kitap"_s, k->doc->value(u"bookId"_s).toString()}}});
        }
    }
    alanTamam_ = 0;
    if (esitleyici_)
        esitleyici_->sifirla();
    return true;
}

bool AnytypeServisi::semaAcilabilir(const QString& alan)
{
    if (ayar_.ag != anytype::AgKipi::Varsayilan || kelimeAlani_ == alan)
        return true;
    try {
        if (depo_ && depo_->durum(ANAHTAR_ALAN) == alan && depo_->durum(ANAHTAR_ALAN_ESITLENDI))
            return true;
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
    }
    semaTamam_ = alanOkumasi(alanEsitlemesi(alan)) != AlanOkumasi::Hayir ? semaTamam_ + 1 : 0;
    return semaTamam_ >= ALAN_TAMAM_SAYISI;
}

// "Kitaplar" alanı (boşsa açılır), özellikler, Kitap türü: önce aranır, yoksa oluşturulur (ruling R5: önce özellik, sonra tür).
// Bu cihazın açmadığı alanda eksik varsa önce alanın eşitlenmesi beklenir (semaAcilabilir).
AnytypeServisi::Hazirlik AnytypeServisi::alaniHazirla(QString alan, QString* hata)
{
    const bool yeni = alan.isEmpty();
    kelimeSemasiHazir_ = false;
    okumaSemasiHazir_ = false;
    okumaSemaYoklanir_ = false;
    kelimeSemaUyarildi_ = false;   // m-e: alan değişince yeniden söylenebilsin (bekleme başı kalıcıdır)
    kelimeBeklemesiYay(false);
    if (yeni) {
        if (!alanAcmaKaydet()) {
            *hata = u"alan açma kaydı yazılamadı"_s;
            return Hazirlik::Hata;
        }
        alan = istemci_->alanOlustur(ALAN_ADI, hata);
        if (alan.isEmpty())
            return Hazirlik::AcmaDustu;
        alan_ = alan;          // sonraki adım düşerse liste onu daha göstermese de yeniden açılmaz
        kelimeAlani_ = alan;   // C3 (a): bu oturumda bu cihazda açıldı
    }
    const QString saklanan = depo_ ? depo_->durum(ANAHTAR_ALAN).value_or(QString()) : QString();
    if (!saklanan.isEmpty() && saklanan != alan && !alanDegisti(alan)) {
        *hata = u"alan değişikliği kaydedilemedi"_s;
        return Hazirlik::Hata;   // kimlik yazılmaz: sonraki denemede temizlik yeniden yapılır
    }
    // "Eşitlendi" izi yalnız bu alanın şeması bir kez tamamlandıysa geçerlidir (0.3.1'e dek hesap açılınca yazılıyordu).
    if (saklanan.isEmpty() || (depo_ && !depo_->durum(ANAHTAR_TUR)))
        alanSil(ANAHTAR_ALAN_ESITLENDI);
    alan_ = alan;
    durumKaydet(ANAHTAR_ALAN, alan);
    alanSil(ANAHTAR_ALAN_HESABI);
    alanAcmaKaydiniSil();
    const QString yol = u"/v2/spaces/"_s + kodla(alan);
    const auto dustu = [hata] {
        return anytype::AnytypeIstemcisi::yuklenmeHatasi(*hata) ? Hazirlik::Yukleniyor : Hazirlik::Hata;
    };

    QSet<QString> mevcut;   // var olan özellik anahtarları
    hata->clear();
    const QJsonArray ozellikler = sayfalar(yol + u"/properties"_s, hata);
    if (!hata->isEmpty() && ozellikler.isEmpty())
        return dustu();
    for (const QJsonValue& v : ozellikler)
        mevcut.insert(v.toObject().value(u"key"_s).toString());
    hata->clear();
    const QJsonArray turler = sayfalar(yol + u"/types"_s, hata);
    if (!hata->isEmpty() && turler.isEmpty())
        return dustu();
    hata->clear();
    bool turVar = false;
    for (const QJsonValue& v : turler)
        turVar = turVar || v.toObject().value(u"key"_s).toString() == TUR_ANAHTARI;
    bool eksik = !turVar;
    for (const OzellikTanimi& o : KITAP_OZELLIKLERI)
        eksik = eksik || !mevcut.contains(QString::fromLatin1(o.anahtar));
    if (eksik && !semaAcilabilir(alan))
        return Hazirlik::Bekle;
    QJsonArray tanimlar;
    for (const OzellikTanimi& o : KITAP_OZELLIKLERI) {
        const QString anahtar = QString::fromLatin1(o.anahtar);
        // Liste girdileri kimlik taşımaz; varlık API anahtarıyla belirlenir.
        if (!mevcut.contains(anahtar)) {
            const QString id = istemci_->ozellikOlustur(alan,
                QJsonObject{{u"key"_s, anahtar}, {u"name"_s, QString::fromUtf8(o.ad)},
                    {u"format"_s, QString::fromLatin1(o.bicim)}},
                hata);
            if (id.isEmpty())
                return dustu();
            mevcut.insert(anahtar);   // kelime şeması ortak özellikleri ikinci kez açmasın
        }
        durumKaydet(ONEK_OZELLIK + anahtar, anahtar);
        QJsonObject t{{u"property"_s, anahtar}};
        if (*o.bolum)
            t[u"section"_s] = QString::fromLatin1(o.bolum);
        tanimlar.append(t);
    }

    if (!turVar) {
        const QString tur = istemci_->turOlustur(alan,
            QJsonObject{{u"name"_s, u"Kitap"_s}, {u"plural_name"_s, u"Kitaplar"_s}, {u"api_key"_s, TUR_ANAHTARI},
                {u"layout"_s, u"basic"_s}, {u"property_definitions"_s, tanimlar}},
            hata);
        if (tur.isEmpty())
            return dustu();
    }
    // Liste girdileri yalnız {key, name} taşır (kimlik yok); JSON API türü/özelliği anahtarıyla da adresler.
    // Bu yüzden durum anahtarlarında kimlik değil API anahtarı saklanır (oturumlar arası tutarlı).
    kitapTuru_ = TUR_ANAHTARI;
    durumKaydet(ANAHTAR_TUR, TUR_ANAHTARI);
    if (kelimeAlani_ == alan)
        durumKaydet(ANAHTAR_ALAN_ESITLENDI, u"1"_s);   // şimdi burada açıldı: inecek sayfa yok
    hata->clear();
    semaTamam_ = 0;

    // Kelime şeması (C3) ayrı denetlenir: beklerken alan hazırdır (kitap işleri koşar), kelime işleri bekler; açılamazsa da
    // alan hazırlığı düşmez, yoklamada yeniden denenir.
    kelimeSemaTamam_ = 0;
    QSet<QString> turAnahtarlari;
    for (const QJsonValue& v : turler)
        turAnahtarlari.insert(v.toObject().value(u"key"_s).toString());
    // m3: bu giriş anı çağrısı yazabilir()'e bakmaz (oturum henüz kurulmadı). (a) bu cihazda açılan alan ve ağsız kip için sorun
    // değil; `sema.surum == 2` iken eksik şema (kullanıcı bir Okur özelliğini sildi) dalında iki cihaz aynı anda yeniden açabilir
    // (kitap şemasında da Aşama 1'den beri aynı desen). Eşitlenmemiş alanda (surum < 2) açılış ise yalnız yazabilir() ile kapılı
    // bakim yoklamasının üç ardışık okumasıyla olur: buradaki tek okuma sayacı en çok bire getirir.
    kelimeSemaHatasi_ = 0;
    kelimeSemaSonHata_.clear();
    QString kh;
    kelimeSemasiniHazirla(alan, &kh, &mevcut, &turAnahtarlari);
    if (!kelimeSemasiHazir_ && depo_ && depo_->durum(ANAHTAR_SEMA_SURUM).value_or(QString()).toInt() < 1)
        durumKaydet(ANAHTAR_SEMA_SURUM, u"1"_s);
    kelimeSemaSonrakiMs_ = simdi() + kelimeSemaBeklemesi(kh);
    // Okuma şeması (C8): özellik seçenekleriyle alandaysa şimdi hazırdır; açılış yalnız yazabilir() iken (K3; giriş anında oturum
    // kurulmadığı için çoğu zaman bakım yoklamasına kalır). Beklerken alan hazırdır: sayfalar Durum'suz yazılır.
    okumaSemaTamam_ = 0;
    okumaSemaHatasi_ = 0;
    okumaSemaSonHata_.clear();
    okumaSemaYoklanir_ = true;
    QString oh;
    okumaSemasiniHazirla(alan, &oh, &mevcut);
    okumaSemaSonrakiMs_ = simdi() + okumaSemaBeklemesi(oh);
    return Hazirlik::Tamam;
}

qint64 AnytypeServisi::okumaSemaBeklemesi(const QString& hata)
{
    if (hata.isEmpty()) {
        okumaSemaHatasi_ = 0;
        okumaSemaSonHata_.clear();
        return ayar_.alanYoklamaMs;
    }
    if (hata != okumaSemaSonHata_) {
        qCWarning(lcAnytypeServisi).noquote() << "Okuma şeması hazır değil (yeniden denenecek):" << anytype::AnytypeIstemcisi::gunlukHatasi(hata);
        okumaSemaSonHata_ = hata;
    }
    const int n = std::min(okumaSemaHatasi_++, 6);
    return std::min(SEMA_HATA_TABANI_MS << n, SEMA_HATA_TAVANI_MS);
}

// C8: `okur_durum` (select; Okunuyor, Bitti). K3: açılış yalnız yazabilir() iken — iki çağrı yolunda da (alan hazırlığı, bakım
// yoklaması) kural burada. K5: seçenekleri tam değilse hazır değildir, seçenek oluşturulmaz. K4: türe ekleme op kanalıyla.
bool AnytypeServisi::okumaSemasiniHazirla(const QString& alan, QString* hata, const QSet<QString>* ozellikler)
{
    hata->clear();
    okumaSemasiHazir_ = false;
    const QString yol = u"/v2/spaces/"_s + kodla(alan);
    QSet<QString> mevcut;
    if (ozellikler) {
        mevcut = *ozellikler;
    } else {
        const QJsonArray l = sayfalar(yol + u"/properties"_s, hata);
        if (!hata->isEmpty() && l.isEmpty())
            return false;
        hata->clear();
        for (const QJsonValue& v : l)
            mevcut.insert(v.toObject().value(u"key"_s).toString());
    }
    const auto surumOku = [this] {
        try {
            return depo_ ? depo_->durum(ANAHTAR_SEMA_SURUM).value_or(QString()).toInt() : 0;
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
            return 0;
        }
    };
    if (!mevcut.contains(DURUM_OZELLIGI)) {
        if (!yazabilir())   // K3
            return false;
        if (surumOku() < 3 && ayar_.ag == anytype::AgKipi::Varsayilan && kelimeAlani_ != alan) {
            okumaSemaTamam_ = alanOkumasi(alanEsitlemesi(alan)) != AlanOkumasi::Hayir ? okumaSemaTamam_ + 1 : 0;
            if (okumaSemaTamam_ < ALAN_TAMAM_SAYISI)
                return false;
        }
        QJsonArray secenekler;
        for (const QString& ad : DURUM_SECENEKLERI)
            secenekler << QJsonObject{{u"name"_s, ad}};
        if (istemci_->ozellikOlustur(alan,
                QJsonObject{{u"key"_s, DURUM_OZELLIGI}, {u"name"_s, u"Durum"_s}, {u"format"_s, u"select"_s},
                    {u"options"_s, secenekler}},
                hata).isEmpty())
            return false;
    }
    // K5: motor tutmadığı seçenek adını reddeder; iki seçenek de yoksa Durum yazılmaz (seçenek oluşturulmaz).
    const QJsonArray secenekler = sayfalar(yol + u"/properties/"_s + DURUM_OZELLIGI + u"/options"_s, hata);
    if (!hata->isEmpty() && secenekler.isEmpty())
        return false;
    hata->clear();
    QSet<QString> adlar;
    for (const QJsonValue& v : secenekler)
        adlar.insert(v.toObject().value(u"name"_s).toString());
    for (const QString& ad : DURUM_SECENEKLERI)
        if (!adlar.contains(ad)) {
            *hata = u"Durum özelliğinde \"%1\" seçeneği yok; Durum yazılmayacak"_s.arg(ad);
            return false;
        }
    const auto kaydet = [this](const QString& a, const QString& d) {
        try {
            if (depo_ && depo_->durum(a) == d)
                return;
        } catch (const std::exception&) {
        }
        durumKaydet(a, d);
    };
    // K4: Durum, Kitap türünde öne çıkan özellik olsun. Alan başına bir kez (kalıcı: kullanıcı sonradan kaldırırsa yeniden
    // eklenmez), yalnız yazabilir() iken; uç hata verirse sayfa yazımı sürer (değer nesnede durur, tür sütunlarında görünmez)
    // ve ekleme sonraki hazırlıkta yeniden denenir.
    bool turde = false;
    try {
        turde = depo_ && depo_->durum(ANAHTAR_DURUM_TURDE) == u"1"_s;
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
    }
    if (!turde && !kitapTuru_.isEmpty() && yazabilir()) {
        QString th;
        if (istemci_->tureOzellikEkle(alan, TUR_ANAHTARI, DURUM_OZELLIGI, u"featured"_s, &th))
            kaydet(ANAHTAR_DURUM_TURDE, u"1"_s);
        else
            qCWarning(lcAnytypeServisi).noquote() << "Durum, Kitap türüne eklenemedi (sayfalar yine yazılır):"
                                                  << anytype::AnytypeIstemcisi::gunlukHatasi(th);
    }
    kaydet(ONEK_OZELLIK + DURUM_OZELLIGI, DURUM_OZELLIGI);
    // Sürüm 3 kelime şeması da tamamken yazılır: 2'nin altındayken yazılsa kelime şemasının eşitlenme beklemesi (sürüm < 2, C3)
    // atlanır, öbür cihazın kelime şeması inerken ikinci kopyası açılırdı. Kelime şeması sonra hazır olunca 3'ü o yazar.
    if (kelimeSemasiHazir_ || surumOku() >= 2)
        kaydet(ANAHTAR_SEMA_SURUM, u"3"_s);
    okumaSemasiHazir_ = true;
    okumaSemaTamam_ = 0;
    okumaSemaHatasi_ = 0;
    okumaSemaSonHata_.clear();
    durumsuzlariKuyrugaAl();
    return true;
}

void AnytypeServisi::durumsuzlariKuyrugaAl()
{
    if (!depo_)
        return;
    try {
        const auto isaretler = depo_->durumlar(ONEK_DURUMSUZ);
        if (isaretler.isEmpty())
            return;
        const auto kulliyat = ortakKulliyat();
        // İş ve işaretin silinmesi aynı işlemde. Külliyatta (şu an) olmayan kitabın işareti kalır. Bekleyen iş Durum'u da yazar:
        // beklemesi sıfırlanmaz (devamEkle).
        const bool tamam = depo_->islem([&] {
            for (const auto& [anahtar, deger] : isaretler) {
                const QString kitap = anahtar.mid(ONEK_DURUMSUZ.size());
                if (!kulliyat->kitap(kitap))
                    continue;
                devamEkle({KITAP_SAYFASI_ISI, kitap, {}});
                depo_->durumSil(anahtar);
            }
        });
        if (!tamam)
            qCWarning(lcAnytypeServisi) << "Durum'suz yazılmış sayfalar kuyruğa alınamadı (sonraki girişte yeniden).";
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum'suz yazılmış sayfalar kuyruğa alınamadı (sonraki girişte yeniden):" << e.what();
    }
}

bool AnytypeServisi::kelimeIsi(const AnytypeIsi& is)
{
    return is.tur == KELIME_SAYFASI_ISI || is.tur == KELIME_CEK_ISI || is.tur == KELIME_KAYDI_ISI
        || (is.tur == CIFT_BIRLESTIR_ISI && (is.anahtar.startsWith(u"kelime:"_s) || is.anahtar == u"lugat"_s));
}

bool AnytypeServisi::kelimeSemasiBekleniyor()
{
    QMutexLocker l(&isleyiciKilidi_);
    return std::any_of(kuyruk_.cbegin(), kuyruk_.cend(),
        [this](const Is& j) { return kelimeIsi(j.is) && isleyiciler_.contains(j.is.tur); });
}

// I5: C3 beklemesinde. Bekleme başı kalıcıdır (ilk bekleyişte yazılır); alanTavanMs dolunca kullanıcıya bir kez söylenir. Tavandan
// sonra da açılmaz (kopya riski: öbür cihazın kelime şeması hâlâ inebilir); kullanıcı yalnız durumu görür.
void AnytypeServisi::kelimeSemaBeklemesiniIsle()
{
    if (!std::exchange(kelimeSemaBekliyor_, true))
        bekleyenYay();
    if (!depo_ || !kelimeSemasiBekleniyor())   // bekleyen kelime işi yoksa kullanıcıyı ilgilendirmez
        return;
    const qint64 simdiMs = QDateTime::currentMSecsSinceEpoch();
    qint64 bas = 0;
    try {
        bas = depo_->durum(ANAHTAR_SEMA_BEKLEME).value_or(QString()).toLongLong();
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
    }
    if (bas <= 0) {
        durumKaydet(ANAHTAR_SEMA_BEKLEME, QString::number(simdiMs));
        bas = simdiMs;
    }
    if (!kelimeSemaUyarildi_ && simdiMs - bas >= ayar_.alanTavanMs) {
        kelimeSemaUyarildi_ = true;
        kelimeBeklemesiYay(true);   // düzeltme 2 (I-1): hata değil, bilgi durumu; şema açılınca false
    }
}

void AnytypeServisi::kelimeBeklemesiYay(bool bekliyor)
{
    if (std::exchange(kelimeBeklemesiYayinlanan_, bekliyor) != bekliyor)
        emit kelimeBeklemesiDegisti(bekliyor);
}

qint64 AnytypeServisi::kelimeSemaBeklemesi(const QString& hata)
{
    if (hata.isEmpty()) {
        kelimeSemaHatasi_ = 0;
        kelimeSemaSonHata_.clear();
        return ayar_.alanYoklamaMs;
    }
    // m-e: beklemiyor, açılamıyor: kelime işleri yine "bekleyen" sayılır; bekleme durumu kalkar.
    if (std::exchange(kelimeSemaBekliyor_, false))
        bekleyenYay();
    kelimeSemaUyarildi_ = false;
    kelimeBeklemesiYay(false);
    // m2: üstel geri çekilme; günlük yalnız hata değişince.
    if (hata != kelimeSemaSonHata_) {
        qCWarning(lcAnytypeServisi).noquote() << "Kelime şeması açılamadı (yeniden denenecek):" << anytype::AnytypeIstemcisi::gunlukHatasi(hata);
        kelimeSemaSonHata_ = hata;
    }
    const int n = std::min(kelimeSemaHatasi_++, 6);
    return std::min(SEMA_HATA_TABANI_MS << n, SEMA_HATA_TAVANI_MS);
}

// C3: kitap şemasının "alan eşitlendi" kısayolu burada sayılmaz (öbür cihazın kelime şeması o işaretten sonra da inebilir).
bool AnytypeServisi::kelimeSemasiniHazirla(const QString& alan, QString* hata, const QSet<QString>* ozellikler,
    const QSet<QString>* turler)
{
    hata->clear();
    const QString yol = u"/v2/spaces/"_s + kodla(alan);
    const auto anahtarlar = [&](const QString& uc, QSet<QString>* hedef) {
        const QJsonArray l = sayfalar(yol + uc, hata);
        if (!hata->isEmpty() && l.isEmpty())
            return false;
        hata->clear();
        for (const QJsonValue& v : l)
            hedef->insert(v.toObject().value(u"key"_s).toString());
        return true;
    };
    QSet<QString> mevcut, turAnahtarlari;
    if (ozellikler)
        mevcut = *ozellikler;
    else if (!anahtarlar(u"/properties"_s, &mevcut))
        return false;
    if (turler)
        turAnahtarlari = *turler;
    else if (!anahtarlar(u"/types"_s, &turAnahtarlari))
        return false;
    const bool turVar = turAnahtarlari.contains(KELIME_TURU_ANAHTARI);
    bool eksik = !turVar;
    for (const OzellikTanimi* o : kelimeSemasi())
        eksik = eksik || !mevcut.contains(QString::fromLatin1(o->anahtar));
    if (eksik) {
        int surum = 0;
        try {
            surum = depo_ ? depo_->durum(ANAHTAR_SEMA_SURUM).value_or(QString()).toInt() : 0;
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
        }
        if (surum < 2 && ayar_.ag == anytype::AgKipi::Varsayilan && kelimeAlani_ != alan) {
            kelimeSemaTamam_ = alanOkumasi(alanEsitlemesi(alan)) != AlanOkumasi::Hayir ? kelimeSemaTamam_ + 1 : 0;
            if (kelimeSemaTamam_ < ALAN_TAMAM_SAYISI) {
                kelimeSemaBeklemesiniIsle();
                return false;
            }
        }
        // R5: önce özellikler, sonra tür.
        for (const OzellikTanimi* o : kelimeSemasi()) {
            const QString anahtar = QString::fromLatin1(o->anahtar);
            if (mevcut.contains(anahtar))
                continue;
            if (istemci_->ozellikOlustur(alan,
                    QJsonObject{{u"key"_s, anahtar}, {u"name"_s, QString::fromUtf8(o->ad)},
                        {u"format"_s, QString::fromLatin1(o->bicim)}},
                    hata).isEmpty())
                return false;
            mevcut.insert(anahtar);
        }
        if (!turVar) {
            QJsonArray tanimlar;
            for (const OzellikTanimi& o : KELIME_OZELLIKLERI) {
                QJsonObject t{{u"property"_s, QString::fromLatin1(o.anahtar)}};
                if (*o.bolum)
                    t[u"section"_s] = QString::fromLatin1(o.bolum);
                tanimlar.append(t);
            }
            if (istemci_->turOlustur(alan,
                    QJsonObject{{u"name"_s, u"Kelime"_s}, {u"plural_name"_s, u"Kelimeler"_s},
                        {u"api_key"_s, KELIME_TURU_ANAHTARI}, {u"layout"_s, u"basic"_s}, {u"property_definitions"_s, tanimlar}},
                    hata).isEmpty())
                return false;
        }
    }
    // m9: durumKaydet aynı değeri de yazar; her girişte on bir anahtar yeniden yazılmasın.
    const auto kaydet = [this](const QString& a, const QString& d) {
        try {
            if (depo_ && depo_->durum(a) == d)
                return;
        } catch (const std::exception&) {
        }
        durumKaydet(a, d);
    };
    for (const OzellikTanimi* o : kelimeSemasi())
        kaydet(ONEK_OZELLIK + QString::fromLatin1(o->anahtar), QString::fromLatin1(o->anahtar));
    kaydet(ANAHTAR_TUR_KELIME, KELIME_TURU_ANAHTARI);
    // Okuma şemasının 3'ünü 2'ye düşürmesin (C8); okuma şeması daha önce hazır olduysa 3'ü burası yazar.
    int semaSurumu = 0;
    try {
        semaSurumu = depo_ ? depo_->durum(ANAHTAR_SEMA_SURUM).value_or(QString()).toInt() : 0;
    } catch (const std::exception& e) {
        HataKaydi::yaz(HataKodu::Esitleme, e);
    }
    if (okumaSemasiHazir_)
        kaydet(ANAHTAR_SEMA_SURUM, u"3"_s);
    else if (semaSurumu < 2)
        kaydet(ANAHTAR_SEMA_SURUM, u"2"_s);
    try {   // m-d
        if (depo_ && depo_->durum(ANAHTAR_SEMA_BEKLEME))
            alanSil(ANAHTAR_SEMA_BEKLEME);
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Durum okunamadı:" << e.what();
    }
    kelimeSemaUyarildi_ = false;
    kelimeBeklemesiYay(false);
    kelimeSemasiHazir_ = true;
    kelimeSemaTamam_ = 0;
    kelimeSemaHatasi_ = 0;
    kelimeSemaSonHata_.clear();
    if (std::exchange(kelimeSemaBekliyor_, false))
        bekleyenYay();
    return true;
}

void AnytypeServisi::cikis()
{
    if (mesgul_) {
        cikisBekliyor_ = true;   // süren iş/kurulum bitince
        if (istemci_)
            istemci_->acilisiKes();
        return;
    }
    Mesgul m(this);
    cikisIc();
}

// Arapça yazı tipi (Aşama 3 Ek §5) yardımcıları
namespace {

QByteArray herkulYaziTipi()
{
    QFile f(u":/yazitipleri/herkul_shaikh_hamdullah_mushaf.ttf"_s);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString uygulamaDurumu(const std::optional<anytype::AnytypeUygulamaKlasoru>& u)
{
    return !u ? u"yok"_s : u->ozelCssKapali ? u"cssKapali"_s : u"hazir"_s;
}

// Okur bölümünü custom.css'ten çıkarır; Anytype kaldırılmışsa (A3-22) klasöründe kalan custom.css'ten. Dosya yoksa hiçbir şey
// oluşturmaz ve başarılıdır.
bool okurBolumunuCikar(const std::optional<anytype::AnytypeUygulamaKlasoru>& uygulama, QString* hata)
{
    const QStringList klasorler = uygulama ? QStringList{uygulama->klasor} : anytype::kalanOzelCssKlasorleri();
    return std::all_of(klasorler.cbegin(), klasorler.cend(),
        [&](const QString& k) { return anytype::ozelCssUygula(k, false, {}, hata); });
}

}  // namespace

void AnytypeServisi::cikisIc()
{
    cikisBekliyor_ = false;
    if (!hesapUygun()) {   // başka hesabın kurulumu silinmez
        if (!uyusmadi_)
            hataBildir(u"Hesaptan çıkılamadı: Okur'un veri dosyası şu an okunamıyor. Biraz sonra yeniden dene."_s);
        return;
    }
    if (cikisBekleniyor_) {   // "Yine de çık" beklerken
        cikisBekleniyor_ = false;
        emit cikisBeklemesiDegisti(false, cikisKalan_);
    }
    // Yeni girişte (aynı ya da başka hesap) Anytype'ın ilk eşitlemesi yeniden beklenir.
    anytypeEsitlendi_ = ayar_.ag != anytype::AgKipi::Varsayilan;
    kapiTamam_ = 0;
    kapiSonrakiMs_ = 0;
    dustu_ = false;
    zaman_->stop();
    ifadeSaati_->stop();
    kapanisSaati_->stop();
    oturumuBirak();   // başka cihaz oturumu hemen alabilsin
    // Hesaptan çıkış: kapanış durumu bu hesabın oturumuna aitti; yeni girişte sıfırdan başlanır.
    kapanisDoldu_ = false;
    kapanisBitisMs_ = 0;
    kapanisSahip_ = false;
    kapanisAd_.clear();
    motoruDurdur();   // dizin silinmeden önce motor durur
    if (!sir_) {
        hataBildir(u"Güvenli sır deposu yok; Anytype ifadesi bu cihazdan silinemedi."_s);
    } else {
        const bool ifadeSilindi = sir_->sil(SIR_IFADE + sahipEki_);
        const bool anahtarSilindi = sir_->sil(SIR_ANAHTAR + sahipEki_);   // ilki silinemese de denenir
        if (!ifadeSilindi || !anahtarSilindi)
            hataBildir(u"Anytype ifadesi güvenli depodan silinemedi."_s);
    }
    // Arapça yazı tipi: custom.css'teki Okur bölümü seçenekten bağımsız çıkarılır (iz kalmasın; bölüm yoksa dosyaya dokunulmaz).
    // Seçeneği hiç açmamış kullanıcıya dosyasının okunamadığı söylenmez.
    if (QString h; !okurBolumunuCikar(anytype::anytypeUygulamaKlasoru(), &h) && arapcaYaziTipiAcik())
        hataBildir(h);
    if (depo_) {
        // Yalnız anytype.* ve Arapça yazı tipi seçeneği (Okur hesabı ve öbür durum anahtarları kalır). Anytype'a henüz
        // gitmemiş olabilecek, hesaba değil nota bağlı yerel metinler kalır (I1): Defter'in biçimli notları (bekleyen dahil),
        // çakışmada kaybeden "Önceki sürüm"ler ve iş kuyruğu. Yeniden girişte (aynı ya da başka hesap) `not_yaz` onları yazar;
        // alanDegisti ile aynı kural.
        const bool tamam = depo_->islem([&] {
            for (const auto& [anahtar, deger] : depo_->durumlar(u"anytype."_s))
                if (std::none_of(CIKISTA_KALAN.cbegin(), CIKISTA_KALAN.cend(),
                        [&](const QString& o) { return anahtar.startsWith(o); }))
                    depo_->durumSil(anahtar);
            depo_->durumSil(ANAHTAR_ARAPCA_YAZI_TIPI);
        });
        if (!tamam)
            qCWarning(lcAnytypeServisi) << "Anytype durum anahtarları silinemedi.";
    }
    arapcaYaziTipiniTazele();
    const QString motorDizin = motorDizini(ayar_.veriDizini, sahipEki_);
    if (QFileInfo::exists(motorDizin) && !QDir(motorDizin).removeRecursively())
        hataBildir(u"Anytype yerel verisi tamamen silinemedi: "_s + motorDizin);
    // Kuyruk kalır (diskte de): hesaba yeniden girilince gönderilir.
    // Düzeltme 1 (I2): silinen anytype.kelime.* (sayfa eşlemeleri, salt okunur notlar) vekilde de kalkar: yeniden girişte (başka
    // hesapla bile) Lügat noktası eski hesabın "Anytype'ta"sını göstermez. Kuyrukta kalan kelime işleri bitince yine duyurulur.
    kelimeIsBasi_.clear();
    kelimeIsDuyuruldu_.clear();
    kelimeIsBekliyor_.clear();
    kelimeIsSaatiniKur();
    kelimeDurumlariniYay();
    kelimeSaltOkunurlariYay();
    sonEsitleme_ = 0;
    if (esitleyici_)
        esitleyici_->sifirla();
    alan_.clear();
    kitapTuru_.clear();
    kelimeSemasiHazir_ = false;
    okumaSemasiHazir_ = false;
    okumaSemaYoklanir_ = false;
    kelimeAlani_.clear();
    kelimeSemaBekliyor_ = false;
    kelimeSemaUyarildi_ = false;
    kelimeBeklemesiYay(false);
    yayinlananDurum_ = int(anytype::OturumDenetcisi::Durum::Serbest);
    yayinlananAd_.clear();
    yayinlananDevralindi_ = false;
    emit oturumDegisti(yayinlananDurum_, yayinlananAd_, false);
    yenidenBaslatmalar_.clear();
    durumAyarla(AnytypeDurumu::Kurulmamis);
    kuruluAyarla(false);
    ifadeSaklamasiYay();   // kurulu zaten false idiyse de: "yeniden gir" hesabı çıkışla kalkar
}

// ------------------------------------------------------------------------ Arapça yazı tipi (Aşama 3 Ek §5)

bool AnytypeServisi::arapcaYaziTipiAcik() const
{
    try {
        return depo_ && depo_->durum(ANAHTAR_ARAPCA_YAZI_TIPI) == u"1"_s;
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeServisi) << "Arapça yazı tipi seçeneği okunamadı:" << e.what();
        return false;
    }
}

void AnytypeServisi::arapcaYaziTipiniTazele()
{
    const auto uygulama = anytype::anytypeUygulamaKlasoru();
    const bool acik = arapcaYaziTipiAcik();
    QString h;
    if (acik && uygulama && !anytype::ozelCssUygula(uygulama->klasor, true, herkulYaziTipi(), &h))
        qCWarning(lcAnytypeServisi) << h;
    emit arapcaYaziTipiDurumu(acik, uygulamaDurumu(uygulama), h);
}

void AnytypeServisi::arapcaYaziTipiAyarla(bool acik)
{
    const auto uygulama = anytype::anytypeUygulamaKlasoru();
    QString h;
    if (acik && !uygulama) {
        h = u"Bu bilgisayarda Anytype uygulaması bulunamadı."_s;
    } else {
        // Seçenek ve dosya birlikte: dosya yazılamazsa seçenek geri alınır, seçenek yazılamazsa dosyaya hiç dokunulmaz.
        const bool tamam = depo_ && depo_->islem([&] {
            if (acik)
                depo_->durumYaz(ANAHTAR_ARAPCA_YAZI_TIPI, u"1"_s);
            else
                depo_->durumSil(ANAHTAR_ARAPCA_YAZI_TIPI);
            if (acik ? !anytype::ozelCssUygula(uygulama->klasor, true, herkulYaziTipi(), &h) : !okurBolumunuCikar(uygulama, &h))
                throw DepoHatasi("custom.css yazılamadı");
        });
        if (!tamam && h.isEmpty())
            h = u"Seçenek kaydedilemedi."_s;
    }
    emit arapcaYaziTipiDurumu(arapcaYaziTipiAcik(), uygulamaDurumu(uygulama), h);
    if (!h.isEmpty())
        hataBildir(h);
}

void AnytypeServisi::kapat()
{
    kapaniyor_ = true;
    if (mesgul_) {
        kapatBekliyor_ = true;   // süren iş/kurulum bitince; kapatildi() o zaman yayılır
        if (istemci_)
            istemci_->acilisiKes();
        return;
    }
    Mesgul m(this);
    kapatIc();
}

void AnytypeServisi::kapatIc()
{
    kapatBekliyor_ = false;
    zaman_->stop();
    if (ifadeSaati_->isActive()) {   // pencere arada kapanmış olabilir
        ifadeSaati_->stop();
        sir_->bekleyeniYaz();
    }
    kapanisSaati_->stop();
    herkul_->durdur();   // süren anlam dizini kurması bırakılır (en çok 1 sn)
    oturumuBirak();
    motoruDurdur();
    emit kapatildi();
}

// ---------------------------------------------------------------------------------------------------- oturum (§5.5)

void AnytypeServisi::sinamaOturumKur(anytype::OturumKaynagi& kaynak, const QString& cihaz, const QString& ad,
                                     qint64 acilis)
{
    esitlemeSinama_ = u"synced"_s;
    denetciyiKaldir();
    denetciKur(kaynak, cihaz, ad, acilis);
}

void AnytypeServisi::denetciyiKaldir()
{
    if (denetci_ && denetci_->durum() == anytype::OturumDenetcisi::Durum::Kapatiliyor) {
        kapanisSahip_ = denetci_->sahip();
        kapanisAd_ = denetci_->baskaCihazAdi();
    }
    denetci_.reset();
}

void AnytypeServisi::denetciKur(anytype::OturumKaynagi& kaynak, const QString& cihaz, const QString& ad, qint64 acilis)
{
    denetci_ = std::make_unique<anytype::OturumDenetcisi>(
        anytype::OturumDenetcisi::Ayar{cihaz, ad, acilis, [] { return QDateTime::currentMSecsSinceEpoch(); }, {}}, kaynak);
    // Kapanış uyarısı sürerken (motor yeniden kuruldu) yeni denetçi kapanışı sürdürür: karar yeniden verilmez, uyarının
    // bitiş anı ve "yeni iş yok" bayrağı korunur (10 sn sınırı).
    if (kapanista())
        denetci_->kapanistaSurdur(kapanisSahip_, kapanisAd_);
    oturumIlkTik_ = !kapanista();
    sonrakiOturumMs_ = 0;
    planla();
}

QString AnytypeServisi::esitlemeDurumu()
{
    if (!esitlemeSinama_.isEmpty())
        return esitlemeSinama_;
    if (!istemci_ || alan_.isEmpty())
        return {};
    return alanEsitlemesi(alan_).value(u"status"_s).toString();
}

void AnytypeServisi::oturumuBaslat()
{
    denetciyiKaldir();
    oturumNesnesi_.reset();
    oturumYeniden_ = false;
    if (!oturumAcik() || !istemci_ || alan_.isEmpty())
        return;
    QString cihaz = ayar_.cihaz;
    if (cihaz.isEmpty() && depo_)
        cihaz = depo_->durum(ANAHTAR_CIHAZ).value_or(QString());
    if (cihaz.isEmpty() && depo_) {
        // Veri servisi kurulum kimliğini henüz yazmadıysa (ilk açılış yarışı): bu servise özgü yedek kimlik.
        cihaz = depo_->durum(ANAHTAR_CIHAZ_YEDEK).value_or(QString());
        if (cihaz.isEmpty()) {
            cihaz = QUuid::createUuid().toString(QUuid::Id128);
            durumKaydet(ANAHTAR_CIHAZ_YEDEK, cihaz);
        }
    }
    if (cihaz.isEmpty())
        cihaz = QUuid::createUuid().toString(QUuid::Id128);
    const QString ad = !ayar_.cihazAdi.isEmpty() ? ayar_.cihazAdi
                     : depo_ ? anytype::defter_kaydi::cihazAdi(*depo_) : anytype::defter_kaydi::adiSadele(QSysInfo::machineHostName());
    auto nesne = std::make_unique<anytype::OturumNesnesi>(*istemci_, alan_,
        depo_ ? depo_->durum(ANAHTAR_OTURUM_NESNE).value_or(QString()) : QString());
    QString h;
    if (!nesne->hazirla(&h)) {
        qCWarning(lcAnytypeServisi) << "Oturum nesnesi hazırlanamadı (yeniden denenecek):" << anytype::AnytypeIstemcisi::gunlukHatasi(h);
        oturumYeniden_ = true;
        sonrakiOturumMs_ = simdi() + 5000;
        planla();
        return;
    }
    durumKaydet(ANAHTAR_OTURUM_NESNE, nesne->nesneKimligi());
    oturumNesnesi_ = std::move(nesne);
    denetciKur(*oturumNesnesi_, cihaz, ad, acilisMs_);
}

void AnytypeServisi::oturumTikIc()
{
    if (!oturumAcik() || !oturumVar_ || kapaniyor_)
        return;
    if (!denetci_) {
        // Nesne hazırlanamamıştı: yeniden dene.
        if (simdi() >= sonrakiOturumMs_ && istemci_)
            oturumuBaslat();
        return;
    }
    anytype::OturumDenetcisi::Sonuc s;
    if (cihazKapatBekliyor_) {
        cihazKapatBekliyor_ = false;
        s = denetci_->kapatmaIste();
        oturumYayinla(s);
    }
    if (yineDeKaydetBekliyor_) {
        yineDeKaydetBekliyor_ = false;
        s = denetci_->yineDeKaydet();
        oturumYayinla(s);
    }
    if (oturumIlkTik_) {
        // İlk karar eşitlenmiş kayda dayansın: başka cihazdan gelen kayıt henüz inmemişken oturum alınmasın.
        for (int i = 0; i < 10 && !kapaniyor_; ++i) {
            const QString durum = esitlemeDurumu();
            if (durum != u"syncing"_s)
                break;
            bekleMs(1000);
        }
    }
    const QString durum = esitlemeDurumu();
    const bool agVar = !durum.isEmpty() && durum != u"offline"_s;
    if (!durum.isEmpty())
        anytypeHatasiGozle(durum == u"error"_s);   // dal sonu m-b: kapı açıkken başlayan eşitleme hatası
    cevrimdisiYay(agYok(durum));
    s = denetci_->tik(agVar);
    oturumIlkTik_ = false;
    // Eşitlenmeden iki cihazın oluşturduğu yinelenen oturum nesneleri birkaç tikte bir birleştirilir (en küçük kimlik).
    if (oturumNesnesi_ && ++oturumTikSayisi_ % 6 == 0 && agVar) {
        QString th;
        if (oturumNesnesi_->yenidenTara(&th))
            durumKaydet(ANAHTAR_OTURUM_NESNE, oturumNesnesi_->nesneKimligi());
    }
    oturumYayinla(s);
    sonrakiOturumMs_ = simdi() + (ayar_.oturumAraligiMs > 0 ? ayar_.oturumAraligiMs : denetci_->aralik());
}

void AnytypeServisi::oturumYayinla(const anytype::OturumDenetcisi::Sonuc& s)
{
    if (!denetci_)
        return;
    // A2-7 (m-b): yazımı değiştiren her oturum kararında bekçi gözler; döngü içi tik'teki kısa kesinti de sayılır.
    struct BekciGozu {
        AnytypeServisi* s;
        ~BekciGozu() { s->ciftBekcisi_.yazabilir(s->yazabilir(), s->simdi()); }
    } gozle{this};
    // Öbür cihazların adları: Defter notu kimin yazdığını söyler.
    if (depo_)
        try {
            if (anytype::defter_kaydi::cihazlariYaz(*depo_, denetci_->adlar()))
                emit defterDegisti(QString());
        } catch (const DepoHatasi& h) {
            qCWarning(lcAnytypeServisi) << "Cihaz adları saklanamadı:" << h.what();
        }
    const int durum = int(denetci_->durum());
    const QString ad = denetci_->baskaCihazAdi();
    // Belirsiz (henüz başarılı tik yok) yayınlanmaz: şerit/kapı önceki duruma göre kalır.
    const bool devralindi = denetci_->devralindi();
    if (durum != int(anytype::OturumDenetcisi::Durum::Belirsiz)
        && (durum != yayinlananDurum_ || ad != yayinlananAd_ || devralindi != yayinlananDevralindi_)) {
        yayinlananDurum_ = durum;
        yayinlananAd_ = ad;
        yayinlananDevralindi_ = devralindi;
        emit oturumDegisti(durum, ad, devralindi);
    }
    // Karar durumdan SONRA: vekil kararı ancak bu durumu uyguladıktan sonra verir (aynı iş parçacığından sıralı iletim);
    // önce gelseydi varsayılan "serbest"le verilir, soğuk açılışın taslakları başka cihazdaki oturumun üstüne yazılırdı.
    // Varsayılanla (Serbest) aynı olsa da yayılır: vekil soğuk açılışta bunu bekler.
    if (durum != int(anytype::OturumDenetcisi::Durum::Belirsiz))
        emit oturumKarariVerildi();
    if (s.kapanmaBasladi) {
        emit kapanmaIstendi(ad);
        kapanisBitisMs_ = simdi() + ayar_.kapanisUyariMs;
        kapanisSaati_->start(ayar_.kapanisUyariMs);
    }
    if (s.kaydetmeBasladi)
        planla();   // kuyruk yeniden işlenebilir
}

// Uyarı süresi doldu (10 sn katıdır): bu andan sonra yeni iş alınmaz, süren iş biter; oturum bırakılır, uygulama
// kapanabilir. Kuyrukta kalan işler kalıcıdır, bir sonraki açılışta (kaydeden cihazda) sürer.
void AnytypeServisi::kapanisUyarisiBitti()
{
    kapanisDoldu_ = true;   // yeni iş alınmaz; yalnız süren iş (varsa) biter, sonra oturum bırakılır
    if (mesgul_) {
        kapanisSaati_->start(250);   // süren motor çağrısı bitsin
        return;
    }
    Mesgul m(this);
    oturumuBirak();
    emit kapanisHazir();
}

void AnytypeServisi::oturumuBirak()
{
    if (denetci_ && oturumVar_)
        denetci_->birak();
}

void AnytypeServisi::kapatmaIste()
{
    if (!denetci_)
        return;
    cihazKapatBekliyor_ = true;
    planla();
}

void AnytypeServisi::yineDeKaydet()
{
    if (!denetci_)
        return;
    yineDeKaydetBekliyor_ = true;
    planla();
}

void AnytypeServisi::sinamaHazirYap()
{
    istemci_ = yeniIstemci();
    oturumVar_ = true;
    kelimeSemasiHazir_ = true;   // motorsuz: alan hazırlığı yok, kelime işleri de koşar
    anytypeEsitlendi_ = true;    // motorsuz: eşitlenmiş sayılır (kapı sınamaları sinamaYazmaKapisi ile kapatır)
    kapiYay();
    durumAyarla(AnytypeDurumu::Hazir);
    planla();
}

void AnytypeServisi::sinamaMotorYenidenBasladi()
{
    motoruDurdur();
    istemci_ = yeniIstemci();
    oturumVar_ = true;
    durumAyarla(AnytypeDurumu::Hazir);
    planla();
}

void AnytypeServisi::sinamaHesapAc(const QUrl& api, const QString& hesapId, bool yeniHesap)
{
    Mesgul m(this);
    motoruDurdur();
    istemci_ = yeniIstemci();
    istemci_->jsonApiBagla(api, "sinama");
    anytypeEsitlendi_ = true;    // sahte JSON API eşitleme ucu sunmaz: eşitlenmiş sayılır
    kapiYay();
    hesapHazir(hesapId, yeniHesap);
}

qint64 AnytypeServisi::sinamaMotorPid() const
{
    return istemci_ ? istemci_->surec()->pid() : 0;
}

}  // namespace kelam
