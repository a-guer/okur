#include "cekirdek/baglanti/ParcaBirlestirici.h"

namespace kelam::baglanti {

QString parcalariBirlestir(const QList<BirlesimParcasi>& parcalar)
{
    QString cikti;
    bool oncekiListe = false;
    for (const BirlesimParcasi& p : parcalar) {
        if (p.md.isEmpty())
            continue;
        if (!cikti.isEmpty())
            cikti += (oncekiListe && p.listeBas) ? QStringLiteral("\n\n<!-- -->\n\n") : QStringLiteral("\n\n");
        cikti += p.md;
        oncekiListe = p.listeSon;
    }
    return cikti;
}

bool MdSinirlari::asar(const QString& md)
{
    qint64 bayt = 0;
    int satir = 0, boru = 0, dipnot = 0;
    char16_t onceki = 0;
    for (const QChar c : md) {
        const char16_t u = c.unicode();
        if (u < 0x80)
            bayt += 1;
        else if (u < 0x800)
            bayt += 2;
        else if (c.isSurrogate())
            bayt += 2;   // vekil çifti toplam 4 bayt
        else
            bayt += 3;
        switch (u) {
        case u'\n': ++satir; break;
        case u'|': ++boru; break;
        case u'^':
            if (onceki == u'[')
                ++dipnot;
            break;
        case u'[':
            if (onceki == u'^')
                ++dipnot;
            break;
        default: break;
        }
        onceki = u;
    }
    return bayt > MD_KAYNAK_MAX || satir > MD_SATIR_MAX || boru > MD_BORU_MAX || dipnot > MD_DIPNOT_MAX;
}

} // namespace kelam::baglanti
