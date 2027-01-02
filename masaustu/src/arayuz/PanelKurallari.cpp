#include "arayuz/PanelKurallari.h"

#include "arayuz/OnizlemeModeli.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace kelam {

QString PanelKurallari::kapatmaKarari(const QString& neden, const QString& durum, bool degisti, bool taslakVar,
                                      bool taslakDegisti)
{
    if (durum == u"ekleniyor")   // pencere kapanırsa süren ekleme yiter: sorulur; öbür yollar beklemez
        return neden == u"pencere" ? u"sorPanel"_s : u"yoksay"_s;
    if (durum != u"hazir")
        return u"kapat"_s;
    if (neden == u"esc" && taslakVar)
        return taslakDegisti ? u"sorTaslak"_s : u"taslagiKapat"_s;
    return degisti || taslakVar ? u"sorPanel"_s : u"kapat"_s;
}

bool PanelKurallari::taslakDegisti(const QVariantMap& taslaklar, const QVariantMap& ilkler)
{
    for (auto it = taslaklar.cbegin(); it != taslaklar.cend(); ++it)
        if (ilkler.contains(it.key()) && ilkler.value(it.key()).toString() != it.value().toString())
            return true;
    return false;
}

bool PanelKurallari::ekleEtkin(const QString& durum, bool eklenebilir, bool taslakVar)
{
    return durum == u"hazir" && eklenebilir && !taslakVar;
}

QString PanelKurallari::tamamKarari(const QString& taslak, const QString& md)
{
    if (taslak.trimmed().isEmpty())
        return u"cikar"_s;
    return taslak == md ? u"kapat"_s : u"uygula"_s;
}

QString PanelKurallari::birakilanAdres(const QString& metin)
{
    // text/uri-list: '#' ile başlayan satırlar yorum; ilk adres alınır. Düz metin: tek sözcük olmalı.
    static const QRegularExpression satirAyirici(u"[\r\n]+"_s);
    static const QRegularExpression adresKalibi(u"^https?://\\S+$"_s, QRegularExpression::CaseInsensitiveOption);
    for (const QString& satir : metin.split(satirAyirici, Qt::SkipEmptyParts)) {
        const QString s = satir.trimmed();
        if (s.isEmpty() || s.startsWith(u'#'))
            continue;
        return adresKalibi.match(s).hasMatch() ? s : QString();
    }
    return {};
}

QString PanelKurallari::duzenlemeEtiketi(const QVariantList& satirlar, const QString& tur)
{
    return KitapMetinleri::PARCAYI_DUZENLE + u": "_s + OnizlemeModeli::turAdi(satirlar, tur);
}

} // namespace kelam
