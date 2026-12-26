#include "cekirdek/baglanti/ZipYazici.h"

#include <QtEndian>

#include <array>

namespace kelam::baglanti {

namespace {

constexpr std::array<quint32, 256> crcTablosu()
{
    std::array<quint32, 256> t{};
    for (quint32 i = 0; i < 256; ++i) {
        quint32 c = i;
        for (int k = 0; k < 8; ++k)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        t[i] = c;
    }
    return t;
}

constexpr auto CRC_TABLOSU = crcTablosu();

constexpr quint16 SURUM = 10;              // STORED: "çıkarmak için gereken" ve "yapan" sürüm (Java gibi)
constexpr quint16 UTF8_BAYRAGI = 0x0800;   // ad UTF-8
constexpr quint16 DOS_SAATI = 0;           // 00:00:00
constexpr quint16 DOS_TARIHI = (0 << 9) | (1 << 5) | 1;   // 1980-01-01

void yaz16(QByteArray& b, quint16 d)
{
    char c[2];
    qToLittleEndian(d, c);
    b.append(c, 2);
}

void yaz32(QByteArray& b, quint32 d)
{
    char c[4];
    qToLittleEndian(d, c);
    b.append(c, 4);
}

void jsonDize(QByteArray& b, const QString& s)
{
    b.append('"');
    QString duz;
    for (const QChar c : s) {
        const char16_t u = c.unicode();
        const char* kacis = nullptr;
        switch (u) {
        case u'"': kacis = "\\\""; break;
        case u'\\': kacis = "\\\\"; break;
        case u'\n': kacis = "\\n"; break;
        case u'\r': kacis = "\\r"; break;
        case u'\t': kacis = "\\t"; break;
        case u'\b': kacis = "\\b"; break;
        case u'\f': kacis = "\\f"; break;
        default: break;
        }
        if (!kacis && u >= 0x20) {
            duz.append(c);
            continue;
        }
        b.append(duz.toUtf8());
        duz.clear();
        if (kacis)
            b.append(kacis);
        else
            b.append(QByteArrayLiteral("\\u00")).append(QByteArray::number(u, 16).rightJustified(2, '0'));
    }
    b.append(duz.toUtf8());
    b.append('"');
}

} // namespace

quint32 crc32(const QByteArray& veri)
{
    quint32 c = 0xFFFFFFFFu;
    for (const char k : veri)
        c = CRC_TABLOSU[(c ^ quint8(k)) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

QByteArray zipYaz(const QList<ZipGirdisi>& girdiler)
{
    QByteArray cikti, dizin;
    for (const ZipGirdisi& g : girdiler) {
        const QByteArray ad = g.ad.toUtf8();
        const quint32 crc = crc32(g.veri);
        const quint32 boy = quint32(g.veri.size());
        const quint32 konum = quint32(cikti.size());

        yaz32(cikti, 0x04034b50);
        yaz16(cikti, SURUM);
        yaz16(cikti, UTF8_BAYRAGI);
        yaz16(cikti, 0);   // yöntem: STORED
        yaz16(cikti, DOS_SAATI);
        yaz16(cikti, DOS_TARIHI);
        yaz32(cikti, crc);
        yaz32(cikti, boy);
        yaz32(cikti, boy);
        yaz16(cikti, quint16(ad.size()));
        yaz16(cikti, 0);   // ek alan yok
        cikti.append(ad);
        cikti.append(g.veri);

        yaz32(dizin, 0x02014b50);
        yaz16(dizin, SURUM);   // yapan sürüm (ana sistem 0)
        yaz16(dizin, SURUM);
        yaz16(dizin, UTF8_BAYRAGI);
        yaz16(dizin, 0);
        yaz16(dizin, DOS_SAATI);
        yaz16(dizin, DOS_TARIHI);
        yaz32(dizin, crc);
        yaz32(dizin, boy);
        yaz32(dizin, boy);
        yaz16(dizin, quint16(ad.size()));
        yaz16(dizin, 0);   // ek alan
        yaz16(dizin, 0);   // açıklama
        yaz16(dizin, 0);   // disk
        yaz16(dizin, 0);   // iç öznitelik
        yaz32(dizin, 0);   // dış öznitelik
        yaz32(dizin, konum);
        dizin.append(ad);
    }
    const quint32 dizinKonumu = quint32(cikti.size());
    cikti.append(dizin);
    yaz32(cikti, 0x06054b50);
    yaz16(cikti, 0);
    yaz16(cikti, 0);
    yaz16(cikti, quint16(girdiler.size()));
    yaz16(cikti, quint16(girdiler.size()));
    yaz32(cikti, quint32(dizin.size()));
    yaz32(cikti, dizinKonumu);
    yaz16(cikti, 0);   // açıklama yok
    return cikti;
}

QByteArray bilgiJson(const QString& baslik, const QString& yazar)
{
    QByteArray b = QByteArrayLiteral(
        R"({"version":2,"type":"net.daringfireball.markdown","transient":false,"okur":{"baslik":)");
    jsonDize(b, baslik);
    b.append(QByteArrayLiteral(R"(,"yazar":)"));
    jsonDize(b, yazar);
    b.append(QByteArrayLiteral("}}"));
    return b;
}

QByteArray textpackYaz(const QString& md, const QList<QPair<QString, QByteArray>>& resimler, const QString& baslik,
                       const QString& yazar)
{
    QList<ZipGirdisi> girdiler;
    girdiler.reserve(resimler.size() + 2);
    girdiler.append({QStringLiteral("text.md"), md.toUtf8()});
    girdiler.append({QStringLiteral("info.json"), bilgiJson(baslik, yazar)});
    for (const auto& [kimlik, bayt] : resimler)
        girdiler.append({QStringLiteral("assets/") + kimlik, bayt});
    return zipYaz(girdiler);
}

} // namespace kelam::baglanti
