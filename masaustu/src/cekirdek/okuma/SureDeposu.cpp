#include "cekirdek/okuma/SureDeposu.h"

#include "cekirdek/plan/PlanHesabi.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

constexpr QLatin1StringView ON_EK("sure-");

const QRegularExpression& adKalibi()
{
    static const QRegularExpression k(u"^sure-([0-9]{4}-[0-9]{2}-[0-9]{2})-[A-Za-z0-9]{6}\\.json$"_s);
    return k;
}

QString dosyaAdi(const QString& gun, const QString& parca) { return ON_EK + gun + u'-' + parca + u".json"_s; }

QString yeniParca()
{
    static constexpr QLatin1StringView HARFLER("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");
    QString s;
    for (int i = 0; i < 6; ++i)
        s += HARFLER.at(QRandomGenerator::system()->bounded(int(HARFLER.size())));
    return s;
}

qint64 tekduzeMs()
{
    static const QElapsedTimer t = [] {
        QElapsedTimer b;
        b.start();
        return b;
    }();
    return t.elapsed();
}

// Eksik ya da başka türde alan: dosya bozuktur.
struct Bozuk {};
qint64 sayi(const QJsonValue& v)
{
    if (!v.isDouble())
        throw Bozuk{};
    return v.toInteger();
}
QString metin(const QJsonValue& v)
{
    if (!v.isString())
        throw Bozuk{};
    return v.toString();
}
QJsonArray dizi(const QJsonValue& v)
{
    if (!v.isArray())
        throw Bozuk{};
    return v.toArray();
}

// İlk eklenme sırasını koruyan küçük tablo.
template<typename K, typename Satir>
struct SiraliTablo {
    QList<std::pair<K, Satir>> satirlar;
    QHash<K, qsizetype> yerler;

    Satir* bul(const K& k)
    {
        const auto it = yerler.constFind(k);
        return it == yerler.cend() ? nullptr : &satirlar[*it].second;
    }
    Satir* ekle(const K& k, Satir s)
    {
        yerler.insert(k, satirlar.size());
        satirlar.append({k, std::move(s)});
        return &satirlar.last().second;
    }
};

} // namespace

// Bir günün satırları, ilk yazılma sırasıyla. Sınırı aşan yeni satırın süresi diger'e eklenir.
struct SureDeposu::GunTablosu {
    struct Satir {
        QString baslik;
        qint64 ms = 0;
        qint64 sayi = 0;
    };
    SiraliTablo<SayfaYeri, Satir> sayfalar;
    SiraliTablo<QString, Satir> maddeler;
    qint64 diger = 0;

    void ekle(const SureParcasi& p)
    {
        if (const auto* s = std::get_if<SayfaSuresi>(&p))
            sayfaEkle(s->yer, s->ms, 1);
        else if (const auto* m = std::get_if<MaddeSuresi>(&p))
            maddeEkle(m->kimlik, m->baslik, m->ms, m->yeniBakis ? 1 : 0);
    }
    void ekle(const GunTablosu& t)
    {
        for (const auto& [yer, s] : t.sayfalar.satirlar)
            sayfaEkle(yer, s.ms, s.sayi);
        for (const auto& [kimlik, s] : t.maddeler.satirlar)
            maddeEkle(kimlik, s.baslik, s.ms, s.sayi);
        diger += t.diger;
    }
    void sayfaEkle(const SayfaYeri& yer, qint64 ms, qint64 kez) { topla(sayfalar, yer, {}, SAYFA_AZAMI, ms, kez); }
    void maddeEkle(const QString& kimlik, const QString& baslik, qint64 ms, qint64 kez)
    {
        topla(maddeler, kimlik, baslik, MADDE_AZAMI, ms, kez);
    }

    static QJsonObject maddeJson(const QString& kimlik, const Satir& s)
    {
        return {{"m"_L1, kimlik}, {"b"_L1, s.baslik}, {"ms"_L1, s.ms}, {"n"_L1, s.sayi}};
    }
    // En kısa süreli maddeler, satırlarının toplamı bayt'ı bulana dek diger'e katılır.
    void maddelerdenAt(qsizetype bayt)
    {
        auto sirali = maddeler.satirlar;
        std::stable_sort(sirali.begin(), sirali.end(), [](const auto& a, const auto& b) { return a.second.ms < b.second.ms; });
        QSet<QString> gidenler;
        for (const auto& [kimlik, s] : std::as_const(sirali)) {
            if (bayt <= 0)
                break;
            bayt -= QJsonDocument(maddeJson(kimlik, s)).toJson(QJsonDocument::Compact).size() + 1;
            gidenler << kimlik;
            diger += s.ms;
        }
        const auto eski = std::exchange(maddeler, {}).satirlar;
        for (const auto& [kimlik, s] : eski) {
            if (!gidenler.contains(kimlik))
                maddeler.ekle(kimlik, s);
        }
    }

private:
    template<typename K>
    void topla(SiraliTablo<K, Satir>& t, const K& k, const QString& baslik, int azami, qint64 ms, qint64 kez)
    {
        Satir* s = t.bul(k);
        if (!s) {
            if (t.satirlar.size() >= azami) {
                diger += ms;
                return;
            }
            s = t.ekle(k, {baslik});
        }
        s->ms += ms;
        s->sayi += kez;
    }
};

struct SureDeposu::GunDosyasi {
    QString hesap, gun, parca;
    int sira = 0;
    int gonderilen = 0;
    GunTablosu tablo;

    // Dosyanın metni, en çok METIN_AZAMI bayt: mühürlü kutu sunucunun 64 KB sınırını aşarsa o gün hiç gitmezdi.
    QByteArray metin()
    {
        QByteArray m = json();
        if (const qsizetype fazla = m.size() - METIN_AZAMI; fazla > 0) {
            tablo.maddelerdenAt(fazla + 20);   // 20: "diger" sayısının uzaması
            m = json();
        }
        return m;
    }

    QByteArray json() const
    {
        SiraliTablo<QString, QJsonArray> kitaplar;
        for (const auto& [yer, s] : tablo.sayfalar.satirlar) {
            QJsonArray* satirlar = kitaplar.bul(yer.kitap);
            if (!satirlar)
                satirlar = kitaplar.ekle(yer.kitap, {});
            satirlar->append(QJsonArray{yer.bolum, yer.sayfa, s.ms, s.sayi});
        }
        QJsonArray sayfalar, tdv;
        for (const auto& [kitap, satirlar] : std::as_const(kitaplar.satirlar))
            sayfalar.append(QJsonObject{{"k"_L1, kitap}, {"p"_L1, satirlar}});
        for (const auto& [kimlik, s] : tablo.maddeler.satirlar)
            tdv.append(GunTablosu::maddeJson(kimlik, s));
        return QJsonDocument(QJsonObject{{"surum"_L1, 1}, {"hesap"_L1, hesap}, {"gun"_L1, gun}, {"parca"_L1, parca},
                                         {"sira"_L1, sira}, {"gonderilen"_L1, gonderilen}, {"sayfalar"_L1, sayfalar},
                                         {"tdv"_L1, tdv}, {"diger"_L1, tablo.diger}})
            .toJson(QJsonDocument::Compact);
    }

    // Eksik ya da başka biçimdeki dosyada Bozuk.
    static GunDosyasi coz(const QJsonObject& j)
    {
        if (sayi(j.value("surum"_L1)) != 1)
            throw Bozuk{};
        GunDosyasi g{kelam::metin(j.value("hesap"_L1)), kelam::metin(j.value("gun"_L1)), kelam::metin(j.value("parca"_L1)),
                     int(sayi(j.value("sira"_L1))), int(sayi(j.value("gonderilen"_L1))), {}};
        for (const QJsonValue& k : dizi(j.value("sayfalar"_L1))) {
            const QString kitap = kelam::metin(k["k"_L1]);
            for (const QJsonValue& p : dizi(k["p"_L1]))
                g.tablo.sayfaEkle({kitap, int(sayi(p[0])), int(sayi(p[1]))}, sayi(p[2]), sayi(p[3]));
        }
        for (const QJsonValue& m : dizi(j.value("tdv"_L1)))
            g.tablo.maddeEkle(kelam::metin(m["m"_L1]), kelam::metin(m["b"_L1]), sayi(m["ms"_L1]), sayi(m["n"_L1]));
        g.tablo.diger += sayi(j.value("diger"_L1));
        return g;
    }
};

SureDeposu::SureDeposu(QString dizin, std::function<qint64()> saat, std::function<QTimeZone()> bolge,
                       std::function<qint64()> tekduze, std::shared_ptr<ArkaYazici> yazici)
    : dizin_(std::move(dizin))
    , saat_(saat ? std::move(saat) : QDateTime::currentMSecsSinceEpoch)
    , bolge_(bolge ? std::move(bolge) : [] { return QTimeZone(QTimeZone::LocalTime); })
    , tekduze_(tekduze ? std::move(tekduze) : tekduzeMs)
    , yazici_(yazici ? std::move(yazici) : std::make_shared<ArkaYazici>())
{
}

SureDeposu::~SureDeposu()
{
    yazici_->bekle([] {});   // sıradaki işler bu nesneyi kullanır
}

void SureDeposu::ekle(const QString& hesap, const SureParcasi& parca)
{
    const QMutexLocker k(&kilit_);
    auto& tablo = bekleyen_[{hesap, std::visit([](const auto& p) { return p.gun; }, parca)}];
    if (!tablo)
        tablo = std::make_shared<GunTablosu>();
    tablo->ekle(parca);
}

void SureDeposu::kaydet(bool zorla)
{
    {
        const QMutexLocker k(&kilit_);
        const qint64 simdi = tekduze_();
        if (bekleyen_.isEmpty() || (!zorla && sonYazim_ && simdi - *sonYazim_ < YAZIM_ARALIGI_MS))
            return;
        sonYazim_ = simdi;
    }
    yazici_->gonder([this] { bekleyeniYaz(); });
}

QList<BekleyenGun> SureDeposu::bekleyenler(const QString& hesap)
{
    QList<BekleyenGun> sonuc;
    yazici_->bekle([&] {
        temizle();
        for (const QString& ad : dosyalar(u"sure-*"_s)) {   // ada, yani güne göre sıralı
            if (auto g = oku(ad); g && g->hesap == hesap && g->sira > g->gonderilen)
                sonuc.append({g->gun, g->parca, g->sira, g->metin()});
        }
    });
    return sonuc;
}

void SureDeposu::gonderildi(const QString& gun, const QString& parca, int sira)
{
    yazici_->bekle([&] {
        const QString ad = dosyaAdi(gun, parca);
        if (!dosyalar(u"sure-*"_s).contains(ad))
            return;
        auto g = oku(ad);
        if (!g || sira <= g->gonderilen)
            return;
        g->gonderilen = sira;
        if (bittiMi(*g))
            QFile::remove(QDir(dizin_).filePath(ad));
        else
            yaz(*g);
    });
}

void SureDeposu::sil(const QString& hesap)
{
    {
        const QMutexLocker k(&kilit_);
        bekleyen_.removeIf([&](auto it) { return it.key().first == hesap; });
        ++nesil_[hesap];
    }
    yazici_->bekle([&] {
        temizle();   // yarım kalmış geçici dosya da kalmasın
        for (const QString& ad : dosyalar(u"sure-*"_s)) {
            if (const auto g = oku(ad); g && g->hesap == hesap)
                QFile::remove(QDir(dizin_).filePath(ad));
        }
    });
}

bool SureDeposu::dosyaVar(const QString& dizin)
{
    return !QDir(dizin).entryList({u"sure-*"_s}, QDir::Files).isEmpty();
}

// --- Yazıcı iş parçacığı ---

void SureDeposu::bekleyeniYaz()
{
    decltype(bekleyen_) alinan;
    QMap<QString, int> alinanNesil;
    {
        const QMutexLocker k(&kilit_);
        alinan.swap(bekleyen_);
        alinanNesil = nesil_;
    }
    if (temizlenenGun_ != bugun())
        temizle();
    for (auto it = alinan.cbegin(); it != alinan.cend(); ++it) {
        const auto& [hesap, gun] = it.key();
        GunDosyasi g{hesap, gun, yeniParca(), 0, 0, {}};
        for (const QString& ad : dosyalar(ON_EK + gun + u"-*"_s)) {
            if (auto var = oku(ad); var && var->hesap == hesap) {
                g = std::move(*var);
                break;
            }
        }
        g.tablo.ekle(**it);
        ++g.sira;
        if (yaz(g))
            continue;
        // Yazılamadı (yer yok): süre bellekte sürer, sonraki kayıtta yeniden denenir.
        const QMutexLocker k(&kilit_);
        if (nesil_.value(hesap) != alinanNesil.value(hesap))
            continue;
        if (auto& tablo = bekleyen_[it.key()])
            tablo->ekle(**it);
        else
            tablo = *it;
    }
}

void SureDeposu::temizle()
{
    const QDate gunu = bugun();
    temizlenenGun_ = gunu;
    const QDir d(dizin_);
    for (const QString& ad : d.entryList({u"sure-*"_s}, QDir::Files)) {
        const QDate gun = QDate::fromString(adKalibi().match(ad).captured(1), Qt::ISODate);
        if (!gun.isValid() || gun < gunu.addDays(-OMUR_GUN)) {   // yarım kalmış geçici dosya da
            QFile::remove(d.filePath(ad));
        } else if (gun < gunu) {
            if (const auto g = oku(ad); g && bittiMi(*g))
                QFile::remove(d.filePath(ad));
        }
    }
}

bool SureDeposu::bittiMi(const GunDosyasi& g) const
{
    return g.sira <= g.gonderilen && QDate::fromString(g.gun, Qt::ISODate) < bugun();
}

QDate SureDeposu::bugun() const
{
    return okumaGunu(QDateTime::fromMSecsSinceEpoch(saat_(), bolge_()));
}

QStringList SureDeposu::dosyalar(const QString& kalip) const
{
    return QDir(dizin_).entryList({kalip}, QDir::Files, QDir::Name).filter(adKalibi());
}

// Bozuk dosya silinir (boş döner): sonraki süre yeni parçaya yazılır. Okunamayan dosyaya dokunulmaz.
std::optional<SureDeposu::GunDosyasi> SureDeposu::oku(const QString& ad) const
{
    QFile f(QDir(dizin_).filePath(ad));
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QByteArray icerik = f.readAll();
    f.close();
    try {
        GunDosyasi g = GunDosyasi::coz(QJsonDocument::fromJson(icerik).object());
        if (dosyaAdi(g.gun, g.parca) != ad)
            throw Bozuk{};
        return g;
    } catch (const Bozuk&) {
        f.remove();
        return std::nullopt;
    }
}

// Geçici dosyaya yazıp ad değiştirir: yarıda kesilen yazım eskisini bozmaz. Yalnız sahibi okur: içinde bakılan kelimeler var.
bool SureDeposu::yaz(GunDosyasi& g) const
{
    if (!QDir().mkpath(dizin_))
        return false;
    QSaveFile f(QDir(dizin_).filePath(dosyaAdi(g.gun, g.parca)));
    if (!f.open(QIODevice::WriteOnly) || !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
        return false;
    f.write(g.metin());
    return f.commit();
}

} // namespace kelam
