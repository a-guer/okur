#include "cekirdek/depo/Depo.h"

#include <QAtomicInteger>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QLoggingCategory>
#include <QMutex>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <QVariant>

#include <utility>

Q_LOGGING_CATEGORY(lcDepo, "kelam.depo")

namespace kelam {

namespace {

constexpr int SEMA_SURUMU = 1;

QAtomicInteger<quint64> sonBaglanti;

// Şema (brief): WITHOUT ROWID tablolar; giden(ns, key) birincil anahtarı satırı (ns, key) başına teke indirir.
const char* const SEMA[] = {
    "CREATE TABLE IF NOT EXISTS kayit(ns TEXT, key TEXT, doc TEXT, hlc TEXT NOT NULL, "
    "deleted INTEGER NOT NULL DEFAULT 0, seq INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(ns, key)) WITHOUT ROWID",
    "CREATE TABLE IF NOT EXISTS giden(ns TEXT, key TEXT, hlc TEXT NOT NULL, PRIMARY KEY(ns, key)) WITHOUT ROWID",
    "CREATE TABLE IF NOT EXISTS durum(anahtar TEXT PRIMARY KEY, deger TEXT NOT NULL) WITHOUT ROWID",
    // Başka hesaba geçilirken saklanan kayıtlar (A2-48, A2-49); giden: gönderilmeyi bekleyen yazımın HLC'si, yoksa NULL. seq > 0 ve
    // giden NULL: sunucuda olduğu biliniyordu. Eski sürüm tabloyu tanımaz ve dokunmaz: şema sürümü artmaz.
    "CREATE TABLE IF NOT EXISTS saklanan(sahip TEXT, ns TEXT, key TEXT, doc TEXT, hlc TEXT NOT NULL, "
    "deleted INTEGER NOT NULL, seq INTEGER NOT NULL, giden TEXT, PRIMARY KEY(sahip, ns, key)) WITHOUT ROWID",
};

QString kompakt(const QJsonObject& doc)
{
    return QString::fromUtf8(QJsonDocument(doc).toJson(QJsonDocument::Compact));
}

} // namespace

// kayitOku'nun beklediği sütun sırası.
#define KAYIT_SEC "SELECT ns, key, doc, hlc, deleted, seq FROM kayit "

// Hazırlanmış sorgu: hata → DepoHatasi (ileti sorgunun adı + SQLite metni; bağlı değerler yazılmaz).
class Depo::Sorgu {
public:
    Sorgu(const Depo& depo, const char* ad, const QString& sql) : ad_(ad), q_(QSqlDatabase::database(depo.baglantiAdi_, false))
    {
        Q_ASSERT_X(depo.acan_ == QThread::currentThread(), "Depo", "Depo yalnız açıldığı iş parçacığında kullanılır");
        if (depo.bozuk_)   // işlem kendiliğinden geri alındı: autocommit'te kalıcı yazım yapılmasın
            throw DepoHatasi(std::string("Depo/") + ad + ": işlem kendiliğinden geri alındı");
        q_.setForwardOnly(true);
        if (!q_.prepare(sql))
            hata();
    }
    template <typename... T>
    Sorgu& bagla(const T&... degerler)
    {
        (q_.addBindValue(QVariant(degerler)), ...);
        return *this;
    }
    Sorgu& calistir()
    {
        if (!q_.exec())
            hata();
        return *this;
    }
    QSqlQuery& q() { return q_; }

private:
    [[noreturn]] void hata()
    {
        throw DepoHatasi(std::string("Depo/") + ad_ + ": " + q_.lastError().text().toStdString());
    }
    const char* ad_;
    QSqlQuery q_;
};

namespace {

Kayit kayitOku(const QSqlQuery& q)
{
    Kayit k;
    k.ns = q.value(0).toString();
    k.key = q.value(1).toString();
    if (!q.value(2).isNull()) {
        // Yalnız Depo yazar (kompakt nesne); nesne olmayan içerik (elle bozulmuş) belgesiz okunur.
        const QJsonDocument d = QJsonDocument::fromJson(q.value(2).toString().toUtf8());
        if (d.isObject())
            k.doc = d.object();
    }
    k.hlc = q.value(3).toString();
    k.silindi = q.value(4).toInt() != 0;
    k.seq = q.value(5).toLongLong();
    return k;
}

} // namespace

Depo::Depo(QString dosya, JsonDestegi json)
    : baglantiAdi_(QStringLiteral("kelam-depo-%1").arg(sonBaglanti.fetchAndAddRelaxed(1) + 1)), dosya_(std::move(dosya)),
      jsonIste_(json == JsonDestegi::Algila)
{
}

Depo::~Depo()
{
    if (!QSqlDatabase::contains(baglantiAdi_))
        return;
    {
        QSqlDatabase db = QSqlDatabase::database(baglantiAdi_, false);
        db.close();
    }
    QSqlDatabase::removeDatabase(baglantiAdi_);
}

bool Depo::ac()
{
    // Süreçte bir anda tek açılış: yeni dosyada WAL'e geçiş dosyanın tek kullanıcısı olmayı ister ve busy_timeout'u
    // beklemez; ilk açılışta veri ve Anytype iş parçacıkları çakışınca biri "database is locked" alırdı.
    static QMutex* const acilis = new QMutex;   // yıkılmaz: kapanışta bırakılan iş parçacığı kullanabilir
    const QMutexLocker kilit(acilis);
    QSqlDatabase db = QSqlDatabase::contains(baglantiAdi_) ? QSqlDatabase::database(baglantiAdi_, false)
                                                         : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), baglantiAdi_);
    db.setDatabaseName(dosya_);
    acan_ = QThread::currentThread();
    if (!db.isOpen() && !db.open()) {
        qCWarning(lcDepo) << "Depo açılamadı:" << db.lastError().text();
        return false;
    }
    try {
        Sorgu(*this, "busy_timeout", QStringLiteral("PRAGMA busy_timeout = 5000")).calistir();
        // Sözlük sorguları (alanDegeriyleAnahtarlar) SQLite JSON1'i kullanır; yoksa (JSON1'siz derlenmiş sistem
        // SQLite'ı) depo yine açılır, o sorgular C++ taramasına düşer.
        json_ = false;
        if (jsonIste_) {
            QSqlQuery json(db);
            json_ = json.exec(QStringLiteral("SELECT json_valid('{}')")) && json.next() && json.value(0).toInt() == 1;
            json.finish();
            if (!json_)
                qCInfo(lcDepo) << "SQLite JSON desteği yok; sözlük sorguları taramayla yapılır.";
        }
        const int surum = [&] {
            Sorgu s(*this, "user_version", QStringLiteral("PRAGMA user_version"));
            s.calistir();
            return s.q().next() ? s.q().value(0).toInt() : 0;
        }();
        if (surum > SEMA_SURUMU) {
            qCWarning(lcDepo).noquote() << QStringLiteral("Depo daha yeni bir sürümün (şema %1); açılmadı.").arg(surum);
            db.close();
            return false;
        }
        if (dosya_ == BELLEKTE) {
            // WAL dosya ister; geçici tablo ve sıralamalar da diske taşmasın.
            Sorgu(*this, "temp_store", QStringLiteral("PRAGMA temp_store = MEMORY")).calistir();
        } else {
            Sorgu wal(*this, "journal_mode", QStringLiteral("PRAGMA journal_mode = WAL"));
            wal.calistir();
            if (!wal.q().next() || wal.q().value(0).toString().compare(u"wal", Qt::CaseInsensitive) != 0)
                qCWarning(lcDepo) << "WAL kipine geçilemedi.";
        }
        const bool tamam = islem([&] {
            for (const char* sql : SEMA)
                Sorgu(*this, "sema", QString::fromLatin1(sql)).calistir();
            if (surum < SEMA_SURUMU)
                Sorgu(*this, "user_version", QStringLiteral("PRAGMA user_version = %1").arg(SEMA_SURUMU)).calistir();
        });
        if (!tamam) {
            db.close();
            return false;
        }
    } catch (const DepoHatasi& h) {
        qCWarning(lcDepo) << h.what();
        db.close();
        return false;
    }
    return true;
}

std::optional<Kayit> Depo::kayit(const QString& ns, const QString& key) const
{
    Sorgu s(*this, "kayit", QStringLiteral(KAYIT_SEC "WHERE ns = ? AND key = ?"));
    s.bagla(ns, key).calistir();
    if (!s.q().next())
        return std::nullopt;
    return kayitOku(s.q());
}

QList<Kayit> Depo::kayitlar(const QString& ns) const
{
    Sorgu s(*this, "kayitlar", QStringLiteral(KAYIT_SEC "WHERE ns = ? ORDER BY key"));
    s.bagla(ns).calistir();
    QList<Kayit> sonuc;
    while (s.q().next())
        sonuc.append(kayitOku(s.q()));
    return sonuc;
}

QStringList Depo::alanDegeriyleAnahtarlar(const QString& ns, const QString& alan, const QString& deger) const
{
    // Yol tırnaklı etiketle kurulur ($."alan"); json_valid koruması bozuk belgede sorgunun hata vermesini önler.
    // Alan adı çağıranın sabitidir (sözlük belge alanı); yalnız [A-Za-z0-9_] (tırnak/nokta yolu bozmasın).
    Q_ASSERT_X(QRegularExpression(QStringLiteral("^[A-Za-z0-9_]+\\z")).match(alan).hasMatch(),
               "Depo::alanDegeriyleAnahtarlar", "alan adı yalnız [A-Za-z0-9_]");
    QStringList sonuc;
    if (!json_) {
        // JSON1 yok: aynı süzgeç (canlı, belgeli, ns) SQL'de; alan karşılaştırması ayrıştırılmış belgede.
        Sorgu s(*this, "alanDegeriyleAnahtarlar/tarama",
                QStringLiteral("SELECT key, doc FROM kayit WHERE ns = ? AND deleted = 0 AND doc IS NOT NULL ORDER BY key"));
        s.bagla(ns).calistir();
        while (s.q().next()) {
            const QJsonDocument d = QJsonDocument::fromJson(s.q().value(1).toString().toUtf8());
            const QJsonValue v = d.isObject() ? d.object().value(alan) : QJsonValue();
            if (v.isString() && v.toString() == deger)
                sonuc.append(s.q().value(0).toString());
        }
        return sonuc;
    }
    Sorgu s(*this, "alanDegeriyleAnahtarlar",
            QStringLiteral("SELECT key FROM kayit WHERE ns = ? AND deleted = 0 AND doc IS NOT NULL "
                           "AND CASE WHEN json_valid(doc) THEN json_extract(doc, ?) END = ? ORDER BY key"));
    s.bagla(ns, QStringLiteral("$.\"%1\"").arg(alan), deger).calistir();
    while (s.q().next())
        sonuc.append(s.q().value(0).toString());
    return sonuc;
}

QList<Kayit> Depo::butunKayitlar() const
{
    Sorgu s(*this, "butunKayitlar", QStringLiteral(KAYIT_SEC "ORDER BY ns, key"));
    s.calistir();
    QList<Kayit> sonuc;
    while (s.q().next())
        sonuc.append(kayitOku(s.q()));
    return sonuc;
}

void Depo::yerelYaz(const QString& ns, const QString& key, const QJsonObject& doc, const QString& hlc)
{
    const QString metin = kompakt(doc);
    islemCalistir([&] {
        Sorgu(*this, "yerelYaz/kayit",
              QStringLiteral("INSERT INTO kayit(ns, key, doc, hlc, deleted) VALUES(?, ?, ?, ?, 0) "
                             "ON CONFLICT(ns, key) DO UPDATE SET doc = excluded.doc, hlc = excluded.hlc, deleted = 0"))
            .bagla(ns, key, metin, hlc)
            .calistir();
        Sorgu(*this, "yerelYaz/giden",
              QStringLiteral("INSERT INTO giden(ns, key, hlc) VALUES(?, ?, ?) "
                             "ON CONFLICT(ns, key) DO UPDATE SET hlc = excluded.hlc"))
            .bagla(ns, key, hlc)
            .calistir();
    }, true);
}

void Depo::yerelSil(const QString& ns, const QString& key, const QString& hlc)
{
    islemCalistir([&] {
        Sorgu sil(*this, "yerelSil/kayit",
                  QStringLiteral("UPDATE kayit SET deleted = 1, doc = NULL, hlc = ? WHERE ns = ? AND key = ? AND deleted = 0"));
        sil.bagla(hlc, ns, key).calistir();
        if (sil.q().numRowsAffected() <= 0)
            return;   // kayıt yok ya da zaten mezar taşı
        Sorgu(*this, "yerelSil/giden",
              QStringLiteral("INSERT INTO giden(ns, key, hlc) VALUES(?, ?, ?) "
                             "ON CONFLICT(ns, key) DO UPDATE SET hlc = excluded.hlc"))
            .bagla(ns, key, hlc)
            .calistir();
    }, true);
}

void Depo::birlesikYaz(const QString& ns, const QString& key, const QJsonObject& doc, const QString& hlc, qint64 seq)
{
    // SQLite max() TEXT'i BINARY harmanlamayla (bayt sırası) karşılaştırır; HLC ASCII'dir, QString sırasıyla aynı.
    tekYazim([&] {
        Sorgu(*this, "birlesikYaz",
              QStringLiteral("INSERT INTO kayit(ns, key, doc, hlc, deleted, seq) VALUES(?, ?, ?, ?, 0, ?) "
                             "ON CONFLICT(ns, key) DO UPDATE SET doc = excluded.doc, hlc = max(hlc, excluded.hlc), "
                             "deleted = 0, seq = excluded.seq"))
            .bagla(ns, key, kompakt(doc), hlc, seq)
            .calistir();
    });
}

void Depo::kademeliSil(const QString& ns, const QString& key)
{
    tekYazim([&] {
        Sorgu(*this, "kademeliSil", QStringLiteral("UPDATE kayit SET deleted = 1, doc = NULL WHERE ns = ? AND key = ?"))
            .bagla(ns, key)
            .calistir();
    });
}

Depo::Uygulama Depo::uzaktanUygula(const Kayit& uzak)
{
    Uygulama sonuc = Uygulama::Uygulandi;
    islemCalistir([&] {
        // Bekleyen yazım var mı, varsa yerel kaydın HLC'si (kayit satırı yoksa NULL: sahipsiz giden).
        Sorgu bekleyen(*this, "uzaktanUygula/bekleyen",
                       QStringLiteral("SELECT k.hlc FROM giden g LEFT JOIN kayit k ON k.ns = g.ns AND k.key = g.key "
                                      "WHERE g.ns = ? AND g.key = ?"));
        bekleyen.bagla(uzak.ns, uzak.key).calistir();
        bool sahipsiz = false;
        if (bekleyen.q().next()) {
            sahipsiz = bekleyen.q().value(0).isNull();
            if (!sahipsiz && bekleyen.q().value(0).toString() > uzak.hlc) {
                sonuc = Uygulama::Yoksayildi;
                return;
            }
        }
        const QVariant doc = uzak.doc ? QVariant(kompakt(*uzak.doc)) : QVariant(QMetaType::fromType<QString>());
        Sorgu(*this, "uzaktanUygula/kayit",
              QStringLiteral("INSERT OR REPLACE INTO kayit(ns, key, doc, hlc, deleted, seq) VALUES(?, ?, ?, ?, ?, ?)"))
            .bagla(uzak.ns, uzak.key, doc, uzak.hlc, int(uzak.silindi), uzak.seq)
            .calistir();
        // Sahipsiz giden satırı HLC'sinden bağımsız silinir: gönderilecek yerel belge yok.
        Sorgu(*this, "uzaktanUygula/giden", QStringLiteral("DELETE FROM giden WHERE ns = ? AND key = ? AND (hlc <= ? OR ?)"))
            .bagla(uzak.ns, uzak.key, uzak.hlc, int(sahipsiz))
            .calistir();
    }, true);
    return sonuc;
}

QList<Depo::Giden> Depo::giden(int sinir) const
{
    Sorgu s(*this, "giden", QStringLiteral("SELECT ns, key, hlc FROM giden ORDER BY hlc, ns, key LIMIT ?"));
    s.bagla(sinir).calistir();
    QList<Giden> sonuc;
    while (s.q().next())
        sonuc.append({s.q().value(0).toString(), s.q().value(1).toString(), s.q().value(2).toString()});
    return sonuc;
}

void Depo::gonderildi(const QString& ns, const QString& key, const QString& hlc, qint64 seq)
{
    islemCalistir([&] {
        Sorgu sil(*this, "gonderildi", QStringLiteral("DELETE FROM giden WHERE ns = ? AND key = ? AND hlc = ?"));
        sil.bagla(ns, key, hlc).calistir();
        if (seq > 0 && sil.q().numRowsAffected() > 0)
            Sorgu(*this, "gonderildi/sira", QStringLiteral("UPDATE kayit SET seq = ? WHERE ns = ? AND key = ?"))
                .bagla(seq, ns, key)
                .calistir();
    }, true);
}

void Depo::sirayiSifirla(const QString& ns, const QString& key)
{
    tekYazim([&] {
        Sorgu(*this, "sirayiSifirla", QStringLiteral("UPDATE kayit SET seq = 0 WHERE ns = ? AND key = ?")).bagla(ns, key).calistir();
    });
}

void Depo::siralariSifirla()
{
    tekYazim([&] { Sorgu(*this, "siralariSifirla", QStringLiteral("UPDATE kayit SET seq = 0 WHERE seq <> 0")).calistir(); });
}

void Depo::gidenDusur(const QString& ns, const QString& key)
{
    tekYazim([&] {
        Sorgu(*this, "gidenDusur", QStringLiteral("DELETE FROM giden WHERE ns = ? AND key = ?")).bagla(ns, key).calistir();
    });
}

std::optional<QString> Depo::gidenHlc(const QString& ns, const QString& key) const
{
    Sorgu s(*this, "gidenHlc", QStringLiteral("SELECT hlc FROM giden WHERE ns = ? AND key = ?"));
    s.bagla(ns, key).calistir();
    if (!s.q().next())
        return std::nullopt;
    return s.q().value(0).toString();
}

void Depo::gideneEkleYoksa(const QString& ns, const QString& key, const QString& hlc)
{
    tekYazim([&] {
        Sorgu(*this, "gideneEkleYoksa", QStringLiteral("INSERT OR IGNORE INTO giden(ns, key, hlc) VALUES(?, ?, ?)"))
            .bagla(ns, key, hlc)
            .calistir();
    });
}

void Depo::gidenTemizle()
{
    tekYazim([&] {
        Sorgu(*this, "gidenTemizle", QStringLiteral("DELETE FROM giden")).calistir();
    });
}

int Depo::gidenSayisi() const
{
    Sorgu s(*this, "gidenSayisi", QStringLiteral("SELECT count(*) FROM giden"));
    s.calistir();
    return s.q().next() ? s.q().value(0).toInt() : 0;
}

int Depo::canliSayisi(const QStringList& adAlanlari, bool yalnizGiden) const
{
    int sayi = 0;
    for (const QString& ns : adAlanlari) {
        Sorgu s(*this, "canliSayisi",
                QStringLiteral("SELECT count(*) FROM kayit k WHERE k.ns = ? AND k.deleted = 0")
                    + (yalnizGiden ? QStringLiteral(" AND EXISTS (SELECT 1 FROM giden g WHERE g.ns = k.ns AND g.key = k.key)")
                                   : QString()));
        s.bagla(ns).calistir();
        if (s.q().next())
            sayi += s.q().value(0).toInt();
    }
    return sayi;
}

bool Depo::hicGonderilmemisVar(const QStringList& adAlanlari) const
{
    for (const QString& ns : adAlanlari) {
        Sorgu s(*this, "hicGonderilmemisVar",
                QStringLiteral("SELECT 1 FROM kayit k WHERE k.ns = ? AND k.deleted = 0 AND k.seq = 0 AND NOT EXISTS "
                               "(SELECT 1 FROM giden g WHERE g.ns = k.ns AND g.key = k.key) LIMIT 1"));
        s.bagla(ns).calistir();
        if (s.q().next())
            return true;
    }
    return false;
}

std::optional<QString> Depo::durum(const QString& anahtar) const
{
    Sorgu s(*this, "durum", QStringLiteral("SELECT deger FROM durum WHERE anahtar = ?"));
    s.bagla(anahtar).calistir();
    if (!s.q().next())
        return std::nullopt;
    return s.q().value(0).toString();
}

void Depo::durumYaz(const QString& anahtar, const QString& deger)
{
    tekYazim([&] {
        Sorgu(*this, "durumYaz", QStringLiteral("INSERT OR REPLACE INTO durum(anahtar, deger) VALUES(?, ?)")).bagla(anahtar, deger).calistir();
    });
}

void Depo::durumBuyut(const QString& anahtar, const QString& deger)
{
    tekYazim([&] {
        Sorgu(*this, "durumBuyut",
            QStringLiteral("INSERT INTO durum(anahtar, deger) VALUES(?, ?) ON CONFLICT(anahtar) DO UPDATE SET deger = excluded.deger "
                           "WHERE excluded.deger > durum.deger"))
            .bagla(anahtar, deger)
            .calistir();
    });
}

void Depo::durumSil(const QString& anahtar)
{
    tekYazim([&] {
        Sorgu(*this, "durumSil", QStringLiteral("DELETE FROM durum WHERE anahtar = ?")).bagla(anahtar).calistir();
    });
}

void Depo::durumOnekiSil(const QString& onek)
{
    // substr/length karakter sayar (UTF-8 metinde de); LIKE'ın '_'/'%' jokerleri ve büyük/küçük harf
    // duyarsızlığı burada istenmez.
    tekYazim([&] {
        Sorgu(*this, "durumOnekiSil", QStringLiteral("DELETE FROM durum WHERE substr(anahtar, 1, length(?)) = ?"))
            .bagla(onek, onek)
            .calistir();
    });
}

int Depo::durumOnekiTasi(const QString& eski, const QString& yeni)
{
    int sayi = 0;
    islemCalistir([&] {
        for (const auto& [anahtar, deger] : durumlar(eski)) {
            durumSil(anahtar);
            durumYaz(yeni + anahtar.mid(eski.size()), deger);
            ++sayi;
        }
    }, true);
    return sayi;
}

QList<std::pair<QString, QString>> Depo::durumlar(const QString& onek) const
{
    // durumOnekiSil gibi birebir önek (substr/length; LIKE jokerleri yok).
    Sorgu s(*this, "durumlar",
            QStringLiteral("SELECT anahtar, deger FROM durum WHERE substr(anahtar, 1, length(?)) = ? ORDER BY anahtar"));
    s.bagla(onek, onek).calistir();
    QList<std::pair<QString, QString>> sonuc;
    while (s.q().next())
        sonuc.append({s.q().value(0).toString(), s.q().value(1).toString()});
    return sonuc;
}

bool Depo::komut(const QString& sql, QString* hata)
{
    QSqlQuery q(QSqlDatabase::database(baglantiAdi_, false));
    if (q.exec(sql))
        return true;
    if (hata)
        *hata = q.lastError().text();
    return false;
}

void Depo::tekYazim(const std::function<void()>& yazim)
{
    if (yazimKosulu_ && islemDerinligi_ == 0)
        islemCalistir(yazim, true);
    else
        yazim();
}

// SQLite FULL/IOERR/NOMEM/BUSY'de bütün işlemi kendiliğinden geri alabilir (bağlantı autocommit'e döner).
// Bunu iç düzeyde "ROLLBACK TO" başarısızlığından anlarız (Qt sürücüsü sqlite3_get_autocommit'i
// açmıyor; sistem libsqlite3'ü Qt'nin gömülü SQLite'ından farklı olabilir). O andan dış işlem bitene
// dek bozuk_: yeni SAVEPOINT ve sorgu açılmaz (autocommit'te kendi işlemlerini başlatıp kalıcılaşırlardı),
// dış işlem COMMIT etmez ve false döner.
bool Depo::islemCalistir(const std::function<void()>& is, bool firlat)
{
    const bool dis = islemDerinligi_ == 0;
    const QString nokta = QStringLiteral("kelam_%1").arg(islemDerinligi_);
    QString neden;
    // baslamadi: BEGIN/SAVEPOINT açılamadı (ya da dış işlem zaten gitti); geri alınacak bir şey yok.
    auto basarisiz = [&](std::exception_ptr istisna, bool baslamadi = false) {
        if (firlat)
            std::rethrow_exception(istisna);
        qCWarning(lcDepo).noquote() << (baslamadi ? "İşlem başlatılamadı:" : "İşlem geri alındı:") << neden;
        return false;
    };
    if (bozuk_) {
        neden = QStringLiteral("dış işlem kendiliğinden geri alındı");
        return basarisiz(std::make_exception_ptr(DepoHatasi("Depo/islem: " + neden.toStdString())), true);
    }
    if (!komut(dis ? QStringLiteral("BEGIN IMMEDIATE") : QStringLiteral("SAVEPOINT ") + nokta, &neden))
        return basarisiz(std::make_exception_ptr(DepoHatasi("Depo/islem: " + neden.toStdString())), true);
    ++islemDerinligi_;
    std::exception_ptr istisna;
    try {
        if (dis && yazimKosulu_ && !yazimKosulu_())
            throw DepoHatasi("Depo/islem: yazım koşulu sağlanmıyor");
        is();
    } catch (const std::exception& h) {
        istisna = std::current_exception();
        neden = QString::fromUtf8(h.what());
    } catch (...) {
        istisna = std::current_exception();
        neden = QStringLiteral("bilinmeyen istisna");
    }
    --islemDerinligi_;
    if (!istisna && bozuk_) {
        // İş, iç hatayı yakalayıp olağan bitti; ama işlem artık yok.
        neden = QStringLiteral("işlem kendiliğinden geri alındı");
        istisna = std::make_exception_ptr(DepoHatasi("Depo/islem: " + neden.toStdString()));
    }
    if (!istisna) {
        if (komut(dis ? QStringLiteral("COMMIT") : QStringLiteral("RELEASE ") + nokta, &neden))
            return true;
        istisna = std::make_exception_ptr(DepoHatasi("Depo/islem: " + neden.toStdString()));
    }
    if (dis) {
        // COMMIT başarısızsa (ör. SQLITE_BUSY) işlem açık kalır; ROLLBACK onu da kapatır. İşlem zaten
        // kendiliğinden geri alındıysa ROLLBACK'in hatası önemsizdir.
        komut(QStringLiteral("ROLLBACK"));
        bozuk_ = false;
    } else if (!bozuk_) {
        if (komut(QStringLiteral("ROLLBACK TO ") + nokta))
            komut(QStringLiteral("RELEASE ") + nokta);
        else
            bozuk_ = true;   // savepoint yok: bütün işlem gitmiş; autocommit'te RELEASE çalıştırılmaz
    }
    return basarisiz(istisna);
}

bool Depo::islem(const std::function<void()>& is)
{
    return islemCalistir(is, false);
}

void Depo::kayitlariSakla(const QString& sahip, bool kanitsiz, bool kararBekler)
{
    tekYazim([&] {
        Sorgu(*this, "kayitlariSakla",
              QStringLiteral("INSERT INTO saklanan(sahip, ns, key, doc, hlc, deleted, seq, giden) "
                             "SELECT ?, k.ns, k.key, k.doc, k.hlc, k.deleted, CASE WHEN ? THEN 0 ELSE k.seq END, g.hlc FROM kayit k "
                             "LEFT JOIN giden g ON g.ns = k.ns AND g.key = k.key "
                             "WHERE k.ns <> 'kitaplarim' "
                             "ON CONFLICT(sahip, ns, key) DO UPDATE SET doc = excluded.doc, hlc = excluded.hlc, "
                             "deleted = excluded.deleted, giden = excluded.giden, "
                             "seq = CASE WHEN ? AND excluded.hlc = saklanan.hlc THEN max(saklanan.seq, excluded.seq) "
                             "ELSE excluded.seq END "
                             "WHERE excluded.hlc >= saklanan.hlc"))
            .bagla(sahip, int(kanitsiz), int(kararBekler))
            .calistir();
    });
}

QList<Depo::Saklanan> Depo::saklananlar(const QString& sahip) const
{
    Sorgu s(*this, "saklananlar",
            QStringLiteral("SELECT ns, key, doc, hlc, deleted, seq, giden FROM saklanan WHERE sahip = ? ORDER BY ns, key"));
    s.bagla(sahip).calistir();
    QList<Saklanan> l;
    while (s.q().next())
        l.append({kayitOku(s.q()), s.q().value(6).isNull() ? std::nullopt : std::optional(s.q().value(6).toString())});
    return l;
}

bool Depo::saklananVar(const QString& sahip) const
{
    Sorgu s(*this, "saklananVar", QStringLiteral("SELECT 1 FROM saklanan WHERE sahip = ? LIMIT 1"));
    s.bagla(sahip).calistir();
    return s.q().next();
}

bool Depo::donmemisSaklananVar(const QString& sahip) const
{
    Sorgu s(*this, "donmemisSaklananVar",
            QStringLiteral("SELECT 1 FROM saklanan s WHERE s.sahip = ? AND (s.seq = 0 OR s.giden IS NOT NULL OR NOT EXISTS "
                           "(SELECT 1 FROM kayit k WHERE k.ns = s.ns AND k.key = s.key AND k.hlc >= s.hlc)) LIMIT 1"));
    s.bagla(sahip).calistir();
    return s.q().next();
}

void Depo::saklananlariSil(const QString& sahip, bool yalnizBilinmeyen)
{
    tekYazim([&] {
        Sorgu(*this, "saklananlariSil",
              QStringLiteral("DELETE FROM saklanan WHERE sahip = ? AND (NOT ? OR seq = 0 OR giden IS NOT NULL)"))
            .bagla(sahip, int(yalnizBilinmeyen))
            .calistir();
    });
}

void Depo::hesapVerisiniSil()
{
    islemCalistir([&] {
        Sorgu(*this, "hesapVerisiniSil/kayit", QStringLiteral("DELETE FROM kayit")).calistir();
        gidenTemizle();
        durumOnekiSil(QStringLiteral("esitleme."));
        durumOnekiSil(QStringLiteral("blob."));
        durumOnekiSil(QStringLiteral("plan."));   // alınmış okuma planları önceki hesaba mühürlüydü
        durumOnekiSil(QStringLiteral("taslak."));   // kelime notu (Görev 9 d2) ve Defter (k5 Ö-1) taslakları
    }, true);
}

} // namespace kelam
