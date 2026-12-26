#pragma once

#include "cekirdek/anytype/OzelCss.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QString>
#include <QtTest>

namespace kelam::sinama {

// Kurulu görünen sahte Anytype masaüstü uygulaması: <dizin>/uygulama/anytype/devconfig.json. Ömrü boyunca servis yalnız onu
// görür; gerçek Anytype klasörüne hiçbir sınama dokunmaz (SinamaYalitimi ayrıca öntanımlı kökü geçici dizine çevirir).
class SahteAnytype {
public:
    explicit SahteAnytype(const QString& dizin, const QByteArray& devconfig = "{}")
        : klasor(dizin + QStringLiteral("/uygulama/anytype")), eski_(qgetenv(KOK))
    {
        QDir().mkpath(klasor);
        yaz(QStringLiteral("devconfig.json"), devconfig);
        qputenv(KOK, (dizin + QStringLiteral("/uygulama")).toLocal8Bit());
    }
    ~SahteAnytype() { qputenv(KOK, eski_); }
    Q_DISABLE_COPY_MOVE(SahteAnytype)

    void yaz(const QString& ad, const QByteArray& icerik) const
    {
        QFile f(klasor + QLatin1Char('/') + ad);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(f.write(icerik), icerik.size());
    }
    QByteArray css() const
    {
        QFile f(klasor + QStringLiteral("/custom.css"));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    // custom.css yerine klasör: ne okunur ne yazılır (root'ta da).
    void cssBoz() const
    {
        QFile::remove(klasor + QStringLiteral("/custom.css"));
        QVERIFY(QDir().mkpath(klasor + QStringLiteral("/custom.css")));
    }

    const QString klasor;

private:
    static constexpr const char* KOK = "KELAM_ANYTYPE_UYGULAMA_KOKU";
    QByteArray eski_;
};

inline const QByteArray KULLANICI_CSS = "/* benim kural\xc4\xb1m */\n.block { color: red; }\n";
inline const QString YAZI_TIPI_ANAHTARI = QStringLiteral("cihaz.anytype_arapca_yazi_tipi");

// Uygulamaya gömülü Herkul yazı tipiyle kurulan Okur bölümü.
inline QByteArray okurCss()
{
    QFile f(QStringLiteral(":/yazitipleri/herkul_shaikh_hamdullah_mushaf.ttf"));
    return f.open(QIODevice::ReadOnly) ? anytype::okurBolumu(f.readAll()).toLatin1() : QByteArray();
}

}  // namespace kelam::sinama
