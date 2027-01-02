#include "yardimci/OrmanFiksturu.h"

#include "cekirdek/orman/DogaSahnesi.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

#include <bit>

namespace kelam::orman {

namespace {

const QString FIKSTUR_KOKU = QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/orman/");

quint64 onaltilikOku(const QJsonValue& deger, QLatin1StringView onek, int hane)
{
    const QString metin = deger.toString();
    bool tamam = false;
    const quint64 bitler = metin.mid(2).toULongLong(&tamam, 16);
    if (!metin.startsWith(onek) || metin.size() != 2 + hane || !tamam)
        qFatal("Orman fikstürü: %s bekleniyordu, bulunan \"%s\"", onek.data(), qPrintable(metin));
    return bitler;
}

QString onaltilik(quint64 bitler, int hane)
{
    return QStringLiteral("%1").arg(bitler, hane, 16, QLatin1Char('0'));
}

ModelOrnegi ornekOku(const QJsonArray& a)
{
    return ModelOrnegi{a[0].toString(), a[1].toInt(),   fF(a[2]), fF(a[3]),
                       fF(a[4]),        fF(a[5]),       fF(a[6]), static_cast<Salinim>(a[7].toInt()),
                       fF(a[8]),        a[9].toBool()};
}

QList<float> floatlarOku(const QJsonArray& a)
{
    QList<float> sonuc;
    sonuc.reserve(a.size());
    for (const QJsonValue& d : a)
        sonuc.append(fF(d));
    return sonuc;
}

// --- Fark ---

QString bitFarki(const QString& yer, const QString& alan, float beklenen, float bulunan)
{
    const quint32 b = std::bit_cast<quint32>(beklenen);
    const quint32 u = std::bit_cast<quint32>(bulunan);
    if (b == u)
        return {};
    return QStringLiteral("%1 alan %2: beklenen %3, bulunan %4").arg(yer, alan, onaltilik(b, 8), onaltilik(u, 8));
}

template <class D>
QString degerFarki(const QString& yer, const QString& alan, const D& beklenen, const D& bulunan)
{
    if (beklenen == bulunan)
        return {};
    return QStringLiteral("%1 alan %2: beklenen %3, bulunan %4").arg(yer, alan).arg(beklenen).arg(bulunan);
}

QString floatlarFarki(const QString& yer, const QString& alan, const QList<float>& beklenen,
                      const QList<float>& bulunan)
{
    if (const QString f = degerFarki(yer, alan + QStringLiteral(" sayısı"), beklenen.size(), bulunan.size());
        !f.isEmpty())
        return f;
    for (qsizetype i = 0; i < beklenen.size(); ++i) {
        if (const QString f = bitFarki(yer, QStringLiteral("%1[%2]").arg(alan).arg(i), beklenen[i], bulunan[i]);
            !f.isEmpty())
            return f;
    }
    return {};
}

QString ornekFarki(const QString& yer, const ModelOrnegi& b, const ModelOrnegi& u)
{
    const QString farklar[] = {
        b.model == u.model ? QString()
                           : QStringLiteral("%1 alan model: beklenen %2, bulunan %3").arg(yer, b.model, u.model),
        degerFarki(yer, QStringLiteral("renk"), b.renk, u.renk),
        bitFarki(yer, QStringLiteral("x"), b.x, u.x),
        bitFarki(yer, QStringLiteral("y"), b.y, u.y),
        bitFarki(yer, QStringLiteral("z"), b.z, u.z),
        bitFarki(yer, QStringLiteral("yaw"), b.yaw, u.yaw),
        bitFarki(yer, QStringLiteral("olcek"), b.olcek, u.olcek),
        degerFarki(yer, QStringLiteral("salinim"), static_cast<int>(b.salinim), static_cast<int>(u.salinim)),
        bitFarki(yer, QStringLiteral("faz"), b.faz, u.faz),
        degerFarki(yer, QStringLiteral("zemin"), int(b.zemin), int(u.zemin)),
    };
    for (const QString& f : farklar) {
        if (!f.isEmpty())
            return f;
    }
    return {};
}

QString orneklerFarki(const QString& ad, const QList<ModelOrnegi>& beklenen, const QList<ModelOrnegi>& bulunan)
{
    if (beklenen.size() != bulunan.size())
        return QStringLiteral("%1 sayısı: beklenen %2, bulunan %3").arg(ad).arg(beklenen.size()).arg(bulunan.size());
    for (qsizetype i = 0; i < beklenen.size(); ++i) {
        if (const QString f = ornekFarki(QStringLiteral("%1 %2").arg(ad).arg(i), beklenen[i], bulunan[i]);
            !f.isEmpty())
            return f;
    }
    return {};
}

} // namespace

QJsonDocument fiksturOku(const QString& ad)
{
    QFile dosya(FIKSTUR_KOKU + ad);
    if (!dosya.open(QIODevice::ReadOnly))
        qFatal("Orman fikstürü açılamadı: %s", qPrintable(dosya.fileName()));
    const QByteArray json = qUncompress(dosya.readAll());
    QJsonParseError hata;
    const QJsonDocument belge = QJsonDocument::fromJson(json, &hata);
    if (json.isEmpty() || belge.isNull())
        qFatal("Orman fikstürü okunamadı: %s (%s)", qPrintable(ad), qPrintable(hata.errorString()));
    return belge;
}

float fF(const QJsonValue& deger)
{
    return std::bit_cast<float>(static_cast<quint32>(onaltilikOku(deger, QLatin1StringView("f:"), 8)));
}

double fD(const QJsonValue& deger)
{
    return std::bit_cast<double>(onaltilikOku(deger, QLatin1StringView("d:"), 16));
}

QString fMetin(float deger)
{
    return QStringLiteral("f:") + onaltilik(std::bit_cast<quint32>(deger), 8);
}

QString dMetin(double deger)
{
    return QStringLiteral("d:") + onaltilik(std::bit_cast<quint64>(deger), 16);
}

OrmanSahnesi sahneOku(const QJsonObject& j)
{
    OrmanSahnesi s;
    for (const QJsonValue& o : j[QLatin1String("instances")].toArray())
        s.ornekler.append(ornekOku(o.toArray()));
    const QJsonArray sinir = j[QLatin1String("bounds")].toArray();
    s.minX = fF(sinir[0]);
    s.maxX = fF(sinir[1]);
    s.minZ = fF(sinir[2]);
    s.maxZ = fF(sinir[3]);
    s.maxY = fF(sinir[4]);
    s.cerceve = s.ornekler;
    for (const QJsonValue& fark : j[QLatin1String("framed")].toArray()) {
        const QJsonArray a = fark.toArray();
        s.cerceve[a[0].toInt()] = ornekOku(a[1].toArray());
    }
    for (const QJsonValue& k : j[QLatin1String("drySpots")].toArray()) {
        const QJsonArray a = k.toArray();
        s.kuruYerler.append(KuruYer{fF(a[0]), fF(a[1]), fF(a[2]), fF(a[3])});
    }
    if (const QJsonValue m = j[QLatin1String("mask")]; m.isObject()) {
        const QJsonObject mo = m.toObject();
        s.maske = KurulukMaskesiVerisi{fF(mo[QLatin1String("minX")]),
                                       fF(mo[QLatin1String("minZ")]),
                                       fF(mo[QLatin1String("maxX")]),
                                       fF(mo[QLatin1String("maxZ")]),
                                       mo[QLatin1String("width")].toInt(),
                                       mo[QLatin1String("height")].toInt(),
                                       QByteArray::fromBase64(mo[QLatin1String("sand")].toString().toLatin1()),
                                       QByteArray::fromBase64(mo[QLatin1String("levels")].toString().toLatin1())};
    }
    for (const QJsonValue& k : j[QLatin1String("caps")].toArray()) {
        const QJsonObject ko = k.toObject();
        ZeminKapagi kapak{ko[QLatin1String("colour")].toInt(), fF(ko[QLatin1String("top")]),
                          floatlarOku(ko[QLatin1String("positions")].toArray()),
                          floatlarOku(ko[QLatin1String("inside")].toArray()), {}};
        for (const QJsonValue& i : ko[QLatin1String("indices")].toArray())
            kapak.indeksler.append(static_cast<quint32>(i.toInteger()));
        s.kapaklar.append(std::move(kapak));
    }
    return s;
}

QString sahneOzetiMetni(const OrmanSahnesi& s)
{
    return QString::fromLatin1(sahneOzeti(s).toHex());
}

QString sahneFarki(const OrmanSahnesi& u, const QJsonObject& beklenen)
{
    const OrmanSahnesi b = sahneOku(beklenen);
    const QString sinir = QStringLiteral("sınırlar");
    const QString farklar[] = {
        bitFarki(sinir, QStringLiteral("minX"), b.minX, u.minX),
        bitFarki(sinir, QStringLiteral("maxX"), b.maxX, u.maxX),
        bitFarki(sinir, QStringLiteral("minZ"), b.minZ, u.minZ),
        bitFarki(sinir, QStringLiteral("maxZ"), b.maxZ, u.maxZ),
        bitFarki(sinir, QStringLiteral("maxY"), b.maxY, u.maxY),
    };
    for (const QString& f : farklar) {
        if (!f.isEmpty())
            return f;
    }
    if (QString f = orneklerFarki(QStringLiteral("örnek"), b.ornekler, u.ornekler); !f.isEmpty())
        return f;
    if (QString f = orneklerFarki(QStringLiteral("çerçeve"), b.cerceve, u.cerceve); !f.isEmpty())
        return f;

    if (b.kuruYerler.size() != u.kuruYerler.size())
        return QStringLiteral("kuru yer sayısı: beklenen %1, bulunan %2").arg(b.kuruYerler.size()).arg(u.kuruYerler.size());
    for (qsizetype i = 0; i < b.kuruYerler.size(); ++i) {
        const QString yer = QStringLiteral("kuru yer %1").arg(i);
        const KuruYer& kb = b.kuruYerler[i];
        const KuruYer& ku = u.kuruYerler[i];
        for (const QString& f : {bitFarki(yer, QStringLiteral("x"), kb.x, ku.x),
                                 bitFarki(yer, QStringLiteral("z"), kb.z, ku.z),
                                 bitFarki(yer, QStringLiteral("yaricap"), kb.yaricap, ku.yaricap),
                                 bitFarki(yer, QStringLiteral("y"), kb.y, ku.y)}) {
            if (!f.isEmpty())
                return f;
        }
    }

    const QString maske = QStringLiteral("maske");
    if (b.maske.has_value() != u.maske.has_value())
        return QStringLiteral("maske: beklenen %1, bulunan %2")
            .arg(b.maske ? QStringLiteral("var") : QStringLiteral("yok"), u.maske ? QStringLiteral("var") : QStringLiteral("yok"));
    if (b.maske) {
        const KurulukMaskesiVerisi& mb = *b.maske;
        const KurulukMaskesiVerisi& mu = *u.maske;
        for (const QString& f : {bitFarki(maske, QStringLiteral("minX"), mb.minX, mu.minX),
                                 bitFarki(maske, QStringLiteral("minZ"), mb.minZ, mu.minZ),
                                 bitFarki(maske, QStringLiteral("maxX"), mb.maxX, mu.maxX),
                                 bitFarki(maske, QStringLiteral("maxZ"), mb.maxZ, mu.maxZ),
                                 degerFarki(maske, QStringLiteral("en"), mb.en, mu.en),
                                 degerFarki(maske, QStringLiteral("boy"), mb.boy, mu.boy)}) {
            if (!f.isEmpty())
                return f;
        }
        for (const auto& [ad, kb, ku] : {std::tuple{QStringLiteral("kum"), &mb.kum, &mu.kum},
                                         std::tuple{QStringLiteral("seviyeler"), &mb.seviyeler, &mu.seviyeler}}) {
            if (kb->size() != ku->size())
                return QStringLiteral("maske alan %1 boyu: beklenen %2, bulunan %3").arg(ad).arg(kb->size()).arg(ku->size());
            for (qsizetype i = 0; i < kb->size(); ++i) {
                if (kb->at(i) != ku->at(i))
                    return QStringLiteral("maske alan %1[%2]: beklenen %3, bulunan %4")
                        .arg(ad)
                        .arg(i)
                        .arg(static_cast<quint8>(kb->at(i)))
                        .arg(static_cast<quint8>(ku->at(i)));
            }
        }
    }

    if (b.kapaklar.size() != u.kapaklar.size())
        return QStringLiteral("kapak sayısı: beklenen %1, bulunan %2").arg(b.kapaklar.size()).arg(u.kapaklar.size());
    for (qsizetype i = 0; i < b.kapaklar.size(); ++i) {
        const QString yer = QStringLiteral("kapak %1").arg(i);
        const ZeminKapagi& kb = b.kapaklar[i];
        const ZeminKapagi& ku = u.kapaklar[i];
        for (const QString& f : {degerFarki(yer, QStringLiteral("renk"), kb.renk, ku.renk),
                                 bitFarki(yer, QStringLiteral("tepe"), kb.tepe, ku.tepe),
                                 floatlarFarki(yer, QStringLiteral("konumlar"), kb.konumlar, ku.konumlar),
                                 floatlarFarki(yer, QStringLiteral("iceride"), kb.iceride, ku.iceride),
                                 degerFarki(yer, QStringLiteral("indeksler sayısı"), kb.indeksler.size(),
                                            ku.indeksler.size())}) {
            if (!f.isEmpty())
                return f;
        }
        for (qsizetype n = 0; n < kb.indeksler.size(); ++n) {
            if (const QString f = degerFarki(yer, QStringLiteral("indeksler[%1]").arg(n), kb.indeksler[n], ku.indeksler[n]);
                !f.isEmpty())
                return f;
        }
    }

    const QString ozet = sahneOzetiMetni(u);
    if (const QString b256 = beklenen[QLatin1String("sha256")].toString(); ozet != b256)
        return QStringLiteral("özet: beklenen %1, bulunan %2").arg(b256, ozet);
    return {};
}

void ayniSahne(const OrmanSahnesi& bulunan, const QJsonObject& beklenen)
{
    const QString fark = sahneFarki(bulunan, beklenen);
    if (!fark.isEmpty())
        QFAIL(qPrintable(fark));
}

} // namespace kelam::orman
