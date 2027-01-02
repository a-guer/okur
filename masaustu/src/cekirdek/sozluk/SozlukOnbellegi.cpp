#include "cekirdek/sozluk/SozlukOnbellegi.h"

#include <QAtomicInteger>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

Q_LOGGING_CATEGORY(lcSozlukOnbellegi, "kelam.sozluk.onbellek")

namespace kelam {
namespace {

QAtomicInteger<quint64> sonBaglanti;

const char* const SEMA[] = {
    "CREATE TABLE IF NOT EXISTS onbellek ("
    " anahtar TEXT PRIMARY KEY NOT NULL,"
    " json BLOB NOT NULL,"
    " erisim INTEGER NOT NULL,"
    " sabit INTEGER NOT NULL DEFAULT 0)",
    "CREATE INDEX IF NOT EXISTS onbellek_lru ON onbellek (sabit, erisim, anahtar)",
};

} // namespace

SozlukOnbellegi::SozlukOnbellegi(QString dosya)
    : dosya_(std::move(dosya)),
      baglanti_(QStringLiteral("kelam-sozluk-onbellek-%1").arg(sonBaglanti.fetchAndAddRelaxed(1) + 1))
{
}

SozlukOnbellegi::~SozlukOnbellegi()
{
    if (!QSqlDatabase::contains(baglanti_))
        return;
    {
        QSqlDatabase db = QSqlDatabase::database(baglanti_, false);
        db.close();
    }
    QSqlDatabase::removeDatabase(baglanti_);
}

bool SozlukOnbellegi::ac()
{
    if (acik_)
        return true;
    QSqlDatabase db = QSqlDatabase::contains(baglanti_) ? QSqlDatabase::database(baglanti_, false)
                                                       : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), baglanti_);
    // ":memory:" yalnız bellektedir (Okur Sunum): dizini yok, mkpath çalışma dizininde ":" adlı bir klasör açardı.
    if (dosya_ != QLatin1String(":memory:") && !QDir().mkpath(QFileInfo(dosya_).absolutePath())) {
        qCWarning(lcSozlukOnbellegi) << "Sözlük önbelleğinin dizini kurulamadı; önbelleksiz sürülüyor.";
        return false;
    }
    db.setDatabaseName(dosya_);
    if (!db.open()) {
        qCWarning(lcSozlukOnbellegi) << "Sözlük önbelleği açılamadı; önbelleksiz sürülüyor:" << db.lastError().text();
        return false;
    }
    QSqlQuery q(db);
    // Önbellek kaybı zararsızdır: her yazımda diske eşitleme beklenmez (WAL + NORMAL).
    for (const char* pragma : {"PRAGMA busy_timeout = 5000", "PRAGMA journal_mode = WAL", "PRAGMA synchronous = NORMAL"})
        q.exec(QString::fromLatin1(pragma));
    for (const char* sql : SEMA) {
        if (!q.exec(QString::fromLatin1(sql))) {
            qCWarning(lcSozlukOnbellegi) << "Sözlük önbelleği kurulamadı; önbelleksiz sürülüyor:"
                                         << q.lastError().text();
            q.finish();
            db.close();
            return false;
        }
    }
    acik_ = true;
    return true;
}

namespace {

// Hazırlanmış sorgu; başarısızsa günlüğe yazar (bağlı değerler yazılmaz) ve false.
bool calistir(QSqlQuery& q, const char* ad)
{
    if (q.exec())
        return true;
    qCWarning(lcSozlukOnbellegi) << "Sözlük önbelleği sorgusu başarısız:" << ad << q.lastError().text();
    return false;
}

} // namespace

std::optional<QByteArray> SozlukOnbellegi::oku(const QString& anahtar, qint64 simdi)
{
    if (!acik_)
        return std::nullopt;
    QSqlDatabase db = QSqlDatabase::database(baglanti_, false);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT json FROM onbellek WHERE anahtar = ?"));
    q.addBindValue(anahtar);
    if (!calistir(q, "oku") || !q.next())
        return std::nullopt;
    QByteArray json = q.value(0).toByteArray();
    q.finish();
    QSqlQuery g(db);
    g.prepare(QStringLiteral("UPDATE onbellek SET erisim = ? WHERE anahtar = ?"));
    g.addBindValue(simdi);
    g.addBindValue(anahtar);
    calistir(g, "erisim");
    return json;
}

QList<QByteArray> SozlukOnbellegi::onekliler(const QString& onek) const
{
    if (!acik_)
        return {};
    QSqlQuery q(QSqlDatabase::database(baglanti_, false));
    // '}' '|'nin hemen ardıdır: aralık birincil anahtarın dizininden taranır.
    q.prepare(QStringLiteral("SELECT json FROM onbellek WHERE anahtar >= ? AND anahtar < ? ORDER BY erisim DESC, anahtar DESC"));
    q.addBindValue(QString(onek + u'|'));
    q.addBindValue(QString(onek + u'}'));
    QList<QByteArray> l;
    if (calistir(q, "onekliler"))
        while (q.next())
            l << q.value(0).toByteArray();
    return l;
}

QList<BakisCevabi> SozlukOnbellegi::bakisCevaplari(const QString& metin) const
{
    if (!acik_)
        return {};
    QSqlQuery q(QSqlDatabase::database(baglanti_, false));
    q.prepare(QStringLiteral("SELECT anahtar, json FROM onbellek WHERE (substr(anahtar, 1, 3) = 'bak' OR substr(anahtar, 1, 5) = 'ifade') "
                             "AND instr(CAST(json AS BLOB), ?) > 0 ORDER BY erisim DESC, anahtar DESC"));
    q.addBindValue(metin.toUtf8());
    QList<BakisCevabi> l;
    if (calistir(q, "bakisCevaplari"))
        while (q.next())
            l << BakisCevabi{q.value(0).toString(), q.value(1).toByteArray()};
    return l;
}

void SozlukOnbellegi::yaz(const QString& anahtar, const QByteArray& json, qint64 simdi, bool sabit)
{
    if (!acik_)
        return;
    QSqlDatabase db = QSqlDatabase::database(baglanti_, false);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO onbellek (anahtar, json, erisim, sabit) VALUES (?, ?, ?, ?)"));
    q.addBindValue(anahtar);
    q.addBindValue(json);
    q.addBindValue(simdi);
    q.addBindValue(sabit ? 1 : 0);
    if (calistir(q, "yaz") && !sabit)
        buda();
}

void SozlukOnbellegi::buda()
{
    // Android onbellekBudaYap: sabit olmayanlardan erişim (eşitte anahtar) azalan sırada ilk SINIR kalır.
    QSqlDatabase db = QSqlDatabase::database(baglanti_, false);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("DELETE FROM onbellek WHERE sabit = 0 AND anahtar IN ("
                             "SELECT anahtar FROM onbellek WHERE sabit = 0 "
                             "ORDER BY erisim DESC, anahtar DESC LIMIT -1 OFFSET ?)"));
    q.addBindValue(SINIR);
    calistir(q, "buda");
}

void SozlukOnbellegi::sabitle(const QString& anahtar, bool sabit)
{
    if (!acik_)
        return;
    QSqlQuery q(QSqlDatabase::database(baglanti_, false));
    q.prepare(QStringLiteral("UPDATE onbellek SET sabit = ? WHERE anahtar = ?"));
    q.addBindValue(sabit ? 1 : 0);
    q.addBindValue(anahtar);
    calistir(q, "sabitle");   // sabitliği kalkan satır sonraki yazımda budanabilir (Android'deki gibi)
}

void SozlukOnbellegi::sil(const QString& anahtar)
{
    if (!acik_)
        return;
    QSqlQuery q(QSqlDatabase::database(baglanti_, false));
    q.prepare(QStringLiteral("DELETE FROM onbellek WHERE anahtar = ?"));
    q.addBindValue(anahtar);
    calistir(q, "sil");
}

bool SozlukOnbellegi::var(const QString& anahtar) const
{
    if (!acik_)
        return false;
    QSqlQuery q(QSqlDatabase::database(baglanti_, false));
    q.prepare(QStringLiteral("SELECT 1 FROM onbellek WHERE anahtar = ?"));
    q.addBindValue(anahtar);
    return calistir(q, "var") && q.next();
}

bool SozlukOnbellegi::sabitMi(const QString& anahtar) const
{
    if (!acik_)
        return false;
    QSqlQuery q(QSqlDatabase::database(baglanti_, false));
    q.prepare(QStringLiteral("SELECT 1 FROM onbellek WHERE anahtar = ? AND sabit = 1"));
    q.addBindValue(anahtar);
    return calistir(q, "sabitMi") && q.next();
}

int SozlukOnbellegi::sayi(bool sabit) const
{
    if (!acik_)
        return 0;
    QSqlQuery q(QSqlDatabase::database(baglanti_, false));
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM onbellek WHERE sabit = ?"));
    q.addBindValue(sabit ? 1 : 0);
    return calistir(q, "sayi") && q.next() ? q.value(0).toInt() : 0;
}

} // namespace kelam
