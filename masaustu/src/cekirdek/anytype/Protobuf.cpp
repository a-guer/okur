#include "cekirdek/anytype/Protobuf.h"

namespace kelam::anytype {

namespace {
constexpr int TEL_VARINT = 0, TEL_SABIT64 = 1, TEL_UZUNLUK = 2, TEL_SABIT32 = 5;
}

void ProtoYazici::ham(quint64 deger) {
    while (deger >= 0x80) {
        m_veri.append(static_cast<char>((deger & 0x7f) | 0x80));
        deger >>= 7;
    }
    m_veri.append(static_cast<char>(deger));
}

void ProtoYazici::anahtar(int alan, int tel) { ham((static_cast<quint64>(alan) << 3) | static_cast<quint64>(tel)); }

void ProtoYazici::varint(int alan, quint64 deger) {
    if (deger == 0) return;
    anahtar(alan, TEL_VARINT);
    ham(deger);
}

void ProtoYazici::bayt(int alan, const QByteArray& deger) {
    if (deger.isEmpty()) return;
    anahtar(alan, TEL_UZUNLUK);
    ham(static_cast<quint64>(deger.size()));
    m_veri.append(deger);
}

void ProtoYazici::metin(int alan, const QString& deger) { bayt(alan, deger.toUtf8()); }

void ProtoYazici::ic(int alan, const ProtoYazici& ic) { bayt(alan, ic.m_veri); }

void ProtoYazici::mantik(int alan, bool deger) { varint(alan, deger ? 1 : 0); }

ProtoOkuyucu::ProtoOkuyucu(QByteArray veri) {
    const auto* p = reinterpret_cast<const uchar*>(veri.constData());
    const qsizetype n = veri.size();
    qsizetype i = 0;
    // Varint: en çok 10 bayt; sonu gelmeyen ya da taşan girdi bozuktur.
    auto oku = [&](quint64& cikis) {
        cikis = 0;
        for (int kay = 0; kay < 70; kay += 7) {
            if (i >= n) return false;
            const uchar b = p[i++];
            if (kay == 63 && b > 1) return false;
            cikis |= static_cast<quint64>(b & 0x7f) << kay;
            if (!(b & 0x80)) return true;
        }
        return false;
    };
    while (i < n) {
        quint64 anahtar = 0;
        if (!oku(anahtar)) { m_gecerli = false; break; }
        Alan a;
        a.numara = static_cast<int>(anahtar >> 3);
        a.tel = static_cast<int>(anahtar & 7);
        if (a.numara <= 0 || anahtar >> 3 > 0x1fffffff) { m_gecerli = false; break; }
        if (a.tel == TEL_VARINT) {
            if (!oku(a.sayi)) { m_gecerli = false; break; }
        } else if (a.tel == TEL_SABIT64 || a.tel == TEL_SABIT32) {
            const qsizetype boy = a.tel == TEL_SABIT64 ? 8 : 4;
            if (n - i < boy) { m_gecerli = false; break; }
            i += boy;  // atlanır
            continue;
        } else if (a.tel == TEL_UZUNLUK) {
            quint64 boy = 0;
            if (!oku(boy) || boy > static_cast<quint64>(n - i)) { m_gecerli = false; break; }
            a.veri = QByteArray(reinterpret_cast<const char*>(p + i), static_cast<qsizetype>(boy));
            i += static_cast<qsizetype>(boy);
        } else {
            m_gecerli = false;  // grup telleri (3, 4) ve bilinmeyenler
            break;
        }
        m_alanlar.append(std::move(a));
    }
    if (!m_gecerli) m_alanlar.clear();
}

std::optional<quint64> ProtoOkuyucu::varint(int alan) const {
    for (qsizetype k = m_alanlar.size() - 1; k >= 0; --k)
        if (m_alanlar[k].numara == alan && m_alanlar[k].tel == TEL_VARINT) return m_alanlar[k].sayi;
    return std::nullopt;
}

QByteArray ProtoOkuyucu::bayt(int alan) const {
    for (qsizetype k = m_alanlar.size() - 1; k >= 0; --k)
        if (m_alanlar[k].numara == alan && m_alanlar[k].tel == TEL_UZUNLUK) return m_alanlar[k].veri;
    return {};
}

QString ProtoOkuyucu::metin(int alan) const { return QString::fromUtf8(bayt(alan)); }

QList<QByteArray> ProtoOkuyucu::tekrarli(int alan) const {
    QList<QByteArray> sonuc;
    for (const Alan& a : m_alanlar)
        if (a.numara == alan && a.tel == TEL_UZUNLUK) sonuc.append(a.veri);
    return sonuc;
}

ProtoOkuyucu ProtoOkuyucu::ic(int alan) const { return ProtoOkuyucu(bayt(alan)); }

}  // namespace kelam::anytype
