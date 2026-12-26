#include "cekirdek/HataGunlugu.h"

#include "cekirdek/CokmeYakalayici.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QtEndian>

#include <algorithm>
#include <cstdlib>
#include <cxxabi.h>
#include <typeinfo>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

constexpr int IZ_BIT = 6;
constexpr quint64 IZ_MASKESI = (1ULL << IZ_BIT) - 1;
constexpr quint64 IZLER_MASKESI = (1ULL << (10 * IZ_BIT)) - 1;   // son 10 iz
constexpr int PENCERE_AZAMI = 64;
constexpr int ALAN_AZAMI = 120;
constexpr int YER_UZUNLUGU = 480;   // çağrı yerlerinin toplamı: satır 1 KB'yi aşmasın
const QString BILINMEZ = u"-"_s;
constexpr quint64 OTURUMSUZ = ~0ULL;

// Yazıcı iş parçacığının kendi dosya işinden çıkan Qt uyarısı yeniden sıraya girmesin (yazılamayan dizinde sonsuz döngü olurdu).
thread_local bool yazicida = false;

QString kodAdi(HataKodu k)
{
    switch (k) {
    case HataKodu::Cokme: return u"COKME"_s;
    case HataKodu::Uyari: return u"UYARI"_s;
    case HataKodu::Kritik: return u"KRITIK"_s;
    case HataKodu::Acilis: return u"ACILIS"_s;
    case HataKodu::Esitleme: return u"ESITLEME"_s;
    case HataKodu::Kutuphane: return u"KUTUPHANE"_s;
    case HataKodu::Hesap: return u"HESAP"_s;
    case HataKodu::Ayar: return u"AYAR"_s;
    case HataKodu::Okuyucu: return u"OKUYUCU"_s;
    case HataKodu::Sozluk: return u"SOZLUK"_s;
    case HataKodu::Bildirim: return u"BILDIRIM"_s;
    }
    return BILINMEZ;
}

QString izAdi(quint64 iz)
{
    switch (Iz(iz)) {
    case Iz::OneGeldi: return u"ONE_GELDI"_s;
    case Iz::ArkayaGecti: return u"ARKAYA_GECTI"_s;
    case Iz::OkuyucuAcildi: return u"OKUYUCU_ACILDI"_s;
    case Iz::TdvAcildi: return u"TDV_ACILDI"_s;
    case Iz::EsitlemeBitti: return u"ESITLEME_BITTI"_s;
    case Iz::BildirimBitti: return u"BILDIRIM_BITTI"_s;
    }
    return BILINMEZ;
}

quint64 hesapIziHesapla(const QString& hesap)
{
    if (hesap.isEmpty())
        return OTURUMSUZ;
    const QByteArray ozet = QCryptographicHash::hash("hesap " + hesap.toUtf8(), QCryptographicHash::Sha256);
    return std::clamp<quint64>(qFromBigEndian<quint64>(ozet.constData()), 1, OTURUMSUZ - 1);
}
QString hesapMetni(quint64 h) { return QString::number(h, 16).rightJustified(16, u'0'); }

QString temiz(const QString& ad, qsizetype azami)
{
    static const QRegularExpression yasak(u"[^A-Za-z0-9_.$:<>+-]"_s);
    const QString s = QString(ad).replace(yasak, u"_"_s).left(azami);
    return s.isEmpty() ? BILINMEZ : s;
}

// azami karaktere sığan ilk parçalar; parça ortasından kesilmez.
QString sigdir(const QStringList& parcalar, QChar ayrac, qsizetype azami)
{
    QString s;
    for (const QString& p : parcalar) {
        if (!s.isEmpty() && s.size() + 1 + p.size() > azami)
            break;
        s += s.isEmpty() ? p : ayrac + p;
    }
    return s.isEmpty() ? BILINMEZ : s;
}

// Sığmayan izlerin en eskileri düşer.
QString izMetni(quint64 izler)
{
    QStringList yenidenEskiye;
    for (; izler; izler >>= IZ_BIT)
        yenidenEskiye << izAdi(izler & IZ_MASKESI);
    QStringList s = sigdir(yenidenEskiye, u'>', ALAN_AZAMI).split(u'>');
    std::reverse(s.begin(), s.end());
    return s.join(u'>');
}

// `Dosya.cpp:satır`: yolun yalnız son parçası ve yalnız kaynak dosyası adıysa (adres ya da kullanıcı dosyası olamaz).
QString kaynakYeri(const char* dosya, int satir)
{
    static const QRegularExpression ad(u"(?:^|[/\\\\])([A-Za-z0-9_+-]+\\.(?:cpp|cc|cxx|h|hpp|mm|qml|js|mjs))$"_s);
    const QRegularExpressionMatch m = ad.match(QString::fromUtf8(dosya));
    return m.hasMatch() ? m.captured(1).right(ALAN_AZAMI - 12) + u':' + QString::number(std::max(satir, 0)) : BILINMEZ;
}

QString sinifAdi(const std::type_info& t)
{
    int durum = 0;
    const std::unique_ptr<char, void (*)(void*)> ad(abi::__cxa_demangle(t.name(), nullptr, nullptr, &durum), std::free);
    return QString::fromLatin1(durum == 0 && ad ? ad.get() : t.name());
}

// Bizim yazmadığımız ya da yarım kalmış satır boş döner.
std::optional<QJsonObject> coz(const QByteArray& satir)
{
    static const QRegularExpression izinli(u"^[A-Za-z0-9_.$:<>|+-]+\\z"_s);
    const QJsonObject j = QJsonDocument::fromJson(satir).object();
    const auto sayi = [&](QLatin1StringView a) { return j.value(a).isDouble(); };
    const auto metin = [&](QLatin1StringView a) { return izinli.match(j.value(a).toString()).hasMatch(); };
    if (!sayi("z"_L1) || !sayi("n"_L1) || !metin("h"_L1))
        return std::nullopt;
    if (j.contains("g"_L1) ? metin("g"_L1)
                           : sayi("c"_L1) && metin("s"_L1) && metin("k"_L1) && metin("t"_L1) && metin("y"_L1) && metin("i"_L1))
        return j;
    return std::nullopt;
}

QList<QByteArray> satirlar(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QList<QByteArray> s = f.readAll().split('\n');
    if (s.last().isEmpty())
        s.removeLast();
    return s;
}

} // namespace

struct HataGunlugu::Toplam {
    HataOzeti ozet;
    qint64 yeni = 0;
};

HataGunlugu::HataGunlugu(QString dizin, const QString& surum, std::function<qint64()> saat, std::shared_ptr<ArkaYazici> yazici)
    : dizin_(std::move(dizin))
    , dosya_(dizin_ + u"/hata.jsonl"_s)
    , eskiDosya_(dizin_ + u"/hata.1.jsonl"_s)
    , surum_(temiz(surum, 40))
    , saat_(saat ? std::move(saat) : QDateTime::currentMSecsSinceEpoch)
    , yazici_(yazici ? std::move(yazici) : std::make_shared<ArkaYazici>())
{
}

HataGunlugu::~HataGunlugu()
{
    yazici_->bekle([] {});   // sıradaki işler bu nesneyi kullanır
}

void HataGunlugu::arkada(std::function<void()> is)
{
    yazici_->gonder([is = std::move(is)] {
        yazicida = true;
        is();
        yazicida = false;
    });
}

void HataGunlugu::arkadaBekle(const std::function<void()>& is)
{
    yazici_->bekle([&] {
        yazicida = true;
        is();
        yazicida = false;
    });
}

void HataGunlugu::yaz(HataKodu kod, const std::exception& hata, const std::source_location& yer)
{
    sirala(kod, sinifAdi(typeid(hata)), kaynakYeri(yer.file_name(), int(yer.line())));
}

void HataGunlugu::ileti(QtMsgType tur, const QMessageLogContext& baglam)
{
    // qFatal'ın kaydı çökmedir: program hemen ardından abort eder.
    if (yazicida || (tur != QtWarningMsg && tur != QtCriticalMsg))
        return;
    sirala(tur == QtWarningMsg ? HataKodu::Uyari : HataKodu::Kritik, QString::fromLatin1(baglam.category),
           kaynakYeri(baglam.file, baglam.line));
}

void HataGunlugu::sirala(HataKodu kod, const QString& tur, const QString& yer)
{
    if (sirada_.fetch_add(1) >= SIRA_AZAMI) {
        --sirada_;
        return;
    }
    const Olay o{saat_(), hesap_, surum_, kodAdi(kod), temiz(tur, ALAN_AZAMI), yer, izMetni(izler_), false, 1};
    arkada([this, o] {
        --sirada_;
        isle(o);
    });
}

void HataGunlugu::iz(Iz iz)
{
    quint64 eski = izler_.load();
    do {
        if ((eski & IZ_MASKESI) == quint64(iz))
            return;
    } while (!izler_.compare_exchange_weak(eski, ((eski << IZ_BIT) | quint64(iz)) & IZLER_MASKESI));
}

void HataGunlugu::hesapAyarla(const QString& hesap)
{
    const quint64 h = hesapIziHesapla(hesap);
    const quint64 onceki = hesap_.exchange(h);
    if (onceki == 0)
        arkada([this, h] { sahipsizleriVer(h); });
    else if (onceki != h)
        izler_ = 0;   // önceki hesapta yapılanlar sonrakinin hatasında görünmesin
}

void HataGunlugu::cokmeleriAl(const QString& dosya)
{
    arkada([this, dosya] {
        QFile f(dosya);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const QList<cokme::Kayit> kayitlar = cokme::oku(f.readAll());
        f.close();
        temizle();
        for (const cokme::Kayit& k : kayitlar) {
            QStringList yerler;
            for (const QString& y : k.yer.split(u'|'))
                yerler << temiz(y, ALAN_AZAMI);
            isle({k.an, k.hesap, temiz(k.surum, 40), kodAdi(HataKodu::Cokme), temiz(k.tur, ALAN_AZAMI), sigdir(yerler, u'|', YER_UZUNLUGU),
                  izMetni(k.izler), true, 1});
        }
        f.remove();
    });
}

QList<HataOzeti> HataGunlugu::ozetler(const QString& hesap, int enCok)
{
    const quint64 h = hesapIziHesapla(hesap);
    if (h == OTURUMSUZ)
        return {};
    QList<HataOzeti> sonuc;
    arkadaBekle([&] {
        temizle();
        bekleyenleriYaz();
        QList<Toplam> t = oku(h);
        sonOzetler_.clear();
        for (const Toplam& x : std::as_const(t))
            sonOzetler_.insert({h, x.ozet.imza}, x.ozet.sayi);
        std::stable_sort(t.begin(), t.end(), [](const Toplam& a, const Toplam& b) { return a.ozet.son > b.ozet.son; });
        for (const Toplam& x : std::as_const(t)) {
            if (x.yeni > 0 && sonuc.size() < enCok)
                sonuc << x.ozet;
        }
    });
    return sonuc;
}

void HataGunlugu::gonderildi(const QString& hesap, const QStringList& imzalar)
{
    const quint64 h = hesapIziHesapla(hesap);
    arkadaBekle([&] {
        for (const QString& imza : imzalar) {
            if (const auto it = sonOzetler_.constFind({h, imza}); it != sonOzetler_.cend())
                ekle({{"z"_L1, saat_()}, {"h"_L1, hesapMetni(h)}, {"g"_L1, imza}, {"n"_L1, *it}});
        }
    });
}

void HataGunlugu::bosalt()
{
    arkadaBekle([this] { bekleyenleriYaz(); });
}

// --- Yazıcı iş parçacığı ---

QString HataGunlugu::Olay::imza() const
{
    return QString::fromLatin1(
        QCryptographicHash::hash(QStringList{surum, kod, tur, yer}.join(u' ').toUtf8(), QCryptographicHash::Sha256).first(8).toHex());
}

void HataGunlugu::isle(Olay o)
{
    if (o.hesap == 0)
        o.hesap = ilkHesap_;
    if (o.cokme)
        return olayEkle(o);
    const auto anahtar = o.anahtar();
    const auto it = pencereler_.find(anahtar);
    if (it != pencereler_.end()) {
        if (const qint64 gecen = o.an - it->olay.an; gecen >= 0 && gecen < SIKLIK_MS) {
            ++it->bekleyen;
            it->son = o.an;
            return;
        }
    }
    temizle();
    Olay satir = o;
    if (it != pencereler_.end())
        satir.sayi += it->bekleyen;
    pencereler_.insert(anahtar, {o, 0, 0});
    if (pencereler_.size() > PENCERE_AZAMI) {
        const auto enEski = std::min_element(pencereler_.begin(), pencereler_.end(),
                                             [](const Pencere& a, const Pencere& b) { return a.olay.an < b.olay.an; });
        yazBekleyen(*enEski);
        pencereler_.erase(enEski);
    }
    olayEkle(satir);
}

void HataGunlugu::bekleyenleriYaz()
{
    for (Pencere& p : pencereler_)
        yazBekleyen(p);
}

void HataGunlugu::yazBekleyen(Pencere& p)
{
    if (p.bekleyen == 0)
        return;
    Olay o = p.olay;
    o.an = p.son;
    o.sayi = std::exchange(p.bekleyen, 0);
    olayEkle(o);
}

void HataGunlugu::olayEkle(const Olay& o)
{
    ekle({{"z"_L1, o.an}, {"h"_L1, hesapMetni(o.hesap)}, {"s"_L1, o.surum}, {"k"_L1, o.kod}, {"t"_L1, o.tur}, {"y"_L1, o.yer}, {"i"_L1, o.iz},
          {"c"_L1, o.cokme ? 1 : 0}, {"n"_L1, o.sayi}});
}

void HataGunlugu::ekle(const QJsonObject& satir)
{
    QByteArray baytlar = QJsonDocument(satir).toJson(QJsonDocument::Compact) + '\n';
    if (baytlar.size() > SATIR_AZAMI || !QDir().mkpath(dizin_))
        return;
    // Önceki süreç satırın ortasında ölmüş olabilir: yeni satır yarım satıra yapışmasın.
    if (!std::exchange(sonuDenetlendi_, true)) {
        QFile f(dosya_);
        char son = '\n';
        if (f.open(QIODevice::ReadOnly) && f.size() > 0 && f.seek(f.size() - 1) && f.getChar(&son) && son != '\n')
            baytlar.prepend('\n');
    }
    if (QFileInfo(dosya_).size() + baytlar.size() > DOSYA_AZAMI) {
        QFile::remove(eskiDosya_);
        QFile::rename(dosya_, eskiDosya_);
    }
    QFile f(dosya_);
    if (f.open(QIODevice::WriteOnly | QIODevice::Append, QFile::ReadOwner | QFile::WriteOwner))
        f.write(baytlar);
}

// Eski ve bozuk satırları siler: süreçte ilk yazımda, süreç uzun yaşarsa günde bir.
void HataGunlugu::temizle()
{
    const qint64 simdi = saat_();
    if (temizlendi_ && simdi >= *temizlendi_ && simdi - *temizlendi_ < GUN_MS)
        return;
    temizlendi_ = simdi;
    for (const QString& ad : QDir(dizin_).entryList({u"hata*.jsonl.*"_s}, QDir::Files))
        QFile::remove(dizin_ + u'/' + ad);   // yarım kalmış geçici dosya
    satirlariSuz([simdi](const QByteArray& s) {
        const auto j = coz(s);
        return j && simdi - j->value("z"_L1).toInteger() <= OMUR_MS ? s : QByteArray();
    });
}

// Hesap belirlenmeden yazılanlar onundur. İz sabit boydadır: dosya büyümez.
void HataGunlugu::sahipsizleriVer(quint64 hesap)
{
    ilkHesap_ = hesap;
    bekleyenleriYaz();
    pencereler_.removeIf([](auto it) { return it.key().first == 0; });
    const QByteArray sahipsiz = "\"h\":\"" + hesapMetni(0).toLatin1() + '"', sahibi = "\"h\":\"" + hesapMetni(hesap).toLatin1() + '"';
    satirlariSuz([&](const QByteArray& s) { return QByteArray(s).replace(sahipsiz, sahibi); });
}

void HataGunlugu::satirlariSuz(const std::function<QByteArray(const QByteArray&)>& suzgec)
{
    for (const QString& yol : {eskiDosya_, dosya_}) {
        bool degisti = false;
        QByteArray kalan;
        for (const QByteArray& s : satirlar(yol)) {
            const QByteArray yeni = suzgec(s);
            degisti = degisti || yeni != s;
            if (!yeni.isEmpty())
                kalan += yeni + '\n';
        }
        if (!degisti)
            continue;
        if (kalan.isEmpty()) {
            QFile::remove(yol);
            continue;
        }
        QSaveFile f(yol);
        if (f.open(QIODevice::WriteOnly) && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) {
            f.write(kalan);
            f.commit();
        }
    }
}

QList<HataGunlugu::Toplam> HataGunlugu::oku(quint64 hesap) const
{
    QList<Toplam> toplamlar;
    QMap<QString, qsizetype> yerler;
    const qint64 simdi = saat_();
    const QString h = hesapMetni(hesap);
    for (const QString& yol : {eskiDosya_, dosya_}) {
        for (const QByteArray& s : satirlar(yol)) {
            const auto j = coz(s);
            if (!j || j->value("h"_L1) != h)
                continue;
            const qint64 an = j->value("z"_L1).toInteger(), n = j->value("n"_L1).toInteger();
            if (simdi - an > OMUR_MS)
                continue;
            if (j->contains("g"_L1)) {   // gönderildi işareti
                if (const auto it = yerler.constFind(j->value("g"_L1).toString()); it != yerler.cend())
                    toplamlar[*it].yeni = std::max<qint64>(toplamlar.at(*it).ozet.sayi - n, 0);
                continue;
            }
            const Olay o{an, hesap, j->value("s"_L1).toString(), j->value("k"_L1).toString(), j->value("t"_L1).toString(),
                         j->value("y"_L1).toString(), j->value("i"_L1).toString(), j->value("c"_L1).toInt() == 1, n};
            const QString imza = o.imza();
            if (!yerler.contains(imza)) {
                yerler.insert(imza, toplamlar.size());
                toplamlar.append({{imza, o.surum, o.kod, o.tur, o.yer, o.iz, false, an, an, 0}, 0});
            }
            Toplam& t = toplamlar[yerler.value(imza)];
            t.ozet.sayi += n;
            t.yeni += n;
            t.ozet.ilk = std::min(t.ozet.ilk, an);
            t.ozet.son = std::max(t.ozet.son, an);
            t.ozet.cokme = t.ozet.cokme || o.cokme;
            t.ozet.iz = o.iz;
        }
    }
    return toplamlar;
}

// --- Sürecin günlüğü ---

namespace HataKaydi {

namespace {

// Kapanışta nesne silinmez: çökme işleyicisi izlerini ve hesabını sürecin sonuna dek okur.
std::atomic<HataGunlugu*> surecin = nullptr;
QtMessageHandler oncekiIsleyici = nullptr;

void iletiGeldi(QtMsgType tur, const QMessageLogContext& baglam, const QString& metin)
{
    if (HataGunlugu* g = surecin)
        g->ileti(tur, baglam);
    if (tur == QtFatalMsg)
        cokme::turAyarla("qFatal");
    if (oncekiIsleyici)
        oncekiIsleyici(tur, baglam, metin);
}

} // namespace

void ac(const QString& dizin, const QString& surum)
{
    if (surecin)
        return;
    auto* g = new HataGunlugu(dizin, surum);
    // Önceki açılışın çökmesi okunmak üzere kenara alınır, bu açılışınki boş dosyaya yazılır. Geçen seferki de okunamadan
    // çöküldüyse yenisi ona eklenir: hepsi hesap belirlenmeden okunur (hesabı bilinmeyen kayıt başka hesaba geçmesin).
    const QString cokme = dizin + u"/cokme.txt"_s, okunacak = dizin + u"/cokme.1.txt"_s;
    QDir().mkpath(dizin);
    if (QFile yeni(cokme); yeni.size() > 0 && !yeni.rename(okunacak)) {
        QFile eski(okunacak);   // hiç açılamadan çöken program dosyayı büyütmesin
        if (eski.size() < HataGunlugu::DOSYA_AZAMI && yeni.open(QIODevice::ReadOnly)
            && eski.open(QIODevice::WriteOnly | QIODevice::Append))
            eski.write(yeni.readAll());
        yeni.remove();
    }
    cokme::kur(cokme, surum.toUtf8(), g->izler(), g->hesapIzi());
    if (QFileInfo::exists(okunacak))
        g->cokmeleriAl(okunacak);
    surecin = g;
    oncekiIsleyici = qInstallMessageHandler(iletiGeldi);
}

void kapat()
{
    // Önce kapı kapanır: statik nesneler yok edilirken gelen uyarı yazıcıyı uyandırmasın.
    if (HataGunlugu* g = surecin.exchange(nullptr))
        g->bosalt();
}

HataGunlugu* gunluk() { return surecin; }

void yaz(HataKodu kod, const std::exception& hata, const std::source_location& yer)
{
    if (HataGunlugu* g = surecin)
        g->yaz(kod, hata, yer);
}

void iz(Iz iz)
{
    if (HataGunlugu* g = surecin)
        g->iz(iz);
}

void hesapAyarla(const QString& hesap)
{
    if (HataGunlugu* g = surecin)
        g->hesapAyarla(hesap);
}

} // namespace HataKaydi

} // namespace kelam
