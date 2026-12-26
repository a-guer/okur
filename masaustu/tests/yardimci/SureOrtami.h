#pragma once

// Okuma süreleri sınamaları için: saatini sınamanın sürdüğü SureIzleyici, geçici dizinde gerçek SureDeposu.

#include "arayuz/SureIzleyici.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QTemporaryDir>
#include <QTimeZone>

#include <memory>
#include <utility>

namespace kelam::sinama {

struct SureOrtami {
    QTemporaryDir gecici;
    const QString dizin = gecici.path() + QStringLiteral("/kayit");
    qint64 tekduze = 1'000'000;
    qint64 duvar = QDateTime(QDate(2026, 12, 24), QTime(10, 0), QTimeZone(QTimeZone::UTC)).toMSecsSinceEpoch();
    std::shared_ptr<ArkaYazici> yazici = std::make_shared<ArkaYazici>();
    SureIzleyici izleyici{baglantilar()};

    // İki saat birlikte ilerler.
    void gec(qint64 ms)
    {
        tekduze += ms;
        duvar += ms;
    }
    void saniye(int s) { gec(s * 1000); }

    using Sayac = std::pair<qint64, int>;   // ms, kez
    struct Kayit {
        QMap<QString, Sayac> sayfalar;   // "<kitap>/<bölüm>/<sayfa>"
        QMap<QString, Sayac> maddeler;   // kimlik
        QMap<QString, QString> basliklar;
        qint64 toplam() const
        {
            qint64 t = 0;
            for (const Sayac& s : sayfalar)
                t += s.first;
            for (const Sayac& s : maddeler)
                t += s.first;
            return t;
        }
    };
    // Hesabın gün dosyaları (gun boşsa hepsinin toplamı). İşleyen görünüm girmez.
    Kayit kayit(const QString& hesap = QStringLiteral("KK-0001"), const QString& gun = {})
    {
        Kayit k;
        if (!izleyici.depoKuruldu())
            return k;
        izleyici.depo()->kaydet(true);
        for (const BekleyenGun& b : izleyici.depo()->bekleyenler(hesap)) {
            if (!gun.isEmpty() && b.gun != gun)
                continue;
            const QJsonObject o = QJsonDocument::fromJson(b.metin).object();
            const auto ekle = [](Sayac& s, const QJsonValue& ms, const QJsonValue& kez) {
                s.first += ms.toInteger();
                s.second += kez.toInt();
            };
            for (const QJsonValue& kitap : o.value(QLatin1String("sayfalar")).toArray())
                for (const QJsonValue& p : kitap[QLatin1String("p")].toArray())
                    ekle(k.sayfalar[QStringLiteral("%1/%2/%3").arg(kitap[QLatin1String("k")].toString())
                                        .arg(p.toArray().at(0).toInt()).arg(p.toArray().at(1).toInt())],
                         p.toArray().at(2), p.toArray().at(3));
            for (const QJsonValue& m : o.value(QLatin1String("tdv")).toArray()) {
                ekle(k.maddeler[m[QLatin1String("m")].toString()], m[QLatin1String("ms")], m[QLatin1String("n")]);
                k.basliklar.insert(m[QLatin1String("m")].toString(), m[QLatin1String("b")].toString());
            }
        }
        return k;
    }

    SureIzleyici::Baglantilar baglantilar()
    {
        SureIzleyici::Baglantilar b;
        b.tekduze = [this] { return tekduze; };
        b.duvar = [this] { return duvar; };
        b.bolge = [] { return QTimeZone(QTimeZone::UTC); };
        b.depoKur = [this] {
            return std::make_shared<SureDeposu>(
                dizin, [this] { return duvar; }, [] { return QTimeZone(QTimeZone::UTC); }, [this] { return tekduze; }, yazici);
        };
        b.dosyaVar = [this] { return SureDeposu::dosyaVar(dizin); };
        return b;
    }
};

} // namespace kelam::sinama
