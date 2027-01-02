#include "sunum/KisilerModeli.h"

#include "cekirdek/arama/Katlama.h"
#include "sunum/KisiPaleti.h"

#include <algorithm>
#include <array>

namespace kelam {
namespace {
QString adAnahtari(const QString& ad)
{
    const QString k = katliAnahtar(ad);
    return k.isEmpty() ? ad : k;
}
} // namespace

QVariant KisilerModeli::data(const QModelIndex& indis, int rol) const
{
    if (!indis.isValid() || indis.row() >= satirlar_.size())
        return {};
    const sunum::Okur& o = satirlar_.at(indis.row());
    switch (rol) {
    case KimlikRol:
        return o.id;
    case Qt::DisplayRole:
    case AdRol:
        return o.ad;
    case EtiketRol:
        return etiket(o.id);
    case YuvaRol:
        return yuva(o.id);
    case SeciliRol:
        return secili_.contains(o.id);
    case HazirRol:
        return hazir_.contains(o.id);
    default:
        return {};
    }
}

QHash<int, QByteArray> KisilerModeli::roleNames() const
{
    return {{KimlikRol, "kimlik"}, {AdRol, "ad"}, {EtiketRol, "etiket"},
            {YuvaRol, "yuva"}, {SeciliRol, "secili"}, {HazirRol, "hazir"}};
}

qsizetype KisilerModeli::yer(const QString& id) const
{
    for (qsizetype i = 0; i < satirlar_.size(); ++i)
        if (satirlar_.at(i).id == id)
            return i;
    return -1;
}

std::optional<sunum::Okur> KisilerModeli::okur(const QString& id) const
{
    const qsizetype i = yer(id);
    return i < 0 ? std::nullopt : std::optional(satirlar_.at(i));
}

// Listedekiler arasında en az kullanılan, eşitse oturumda en az verilmiş, eşitse ilk yuva.
void KisilerModeli::yuvaVer(const QString& id)
{
    if (yuvalar_.contains(id))
        return;
    std::array<std::pair<int, int>, sunum::kisi_paleti::YUVA_SAYISI> kullanim{};
    for (const sunum::Okur& o : std::as_const(satirlar_))
        if (const auto i = yuvalar_.constFind(o.id); i != yuvalar_.cend())
            ++kullanim[size_t(*i)].first;
    for (int y : std::as_const(yuvalar_))
        ++kullanim[size_t(y)].second;
    yuvalar_.insert(id, int(std::min_element(kullanim.cbegin(), kullanim.cend()) - kullanim.cbegin()));
}

// Listede duranın numarası değişmez; adı değişenin eskisi atılır. Gelen, eski numarasını alır; onu aynı adlı biri tutuyorsa
// ya da kişi yeniyse listedeki aynı adlıların en büyüğünden sonrakini (aynı adlı yoksa 1).
void KisilerModeli::ekleriVer(const QList<sunum::Okur>& okurlar)
{
    QHash<QString, QList<int>> verilen;   // katlı ad → listedekilerin numaraları; yalnız bu işlev boyunca
    QList<const sunum::Okur*> gelenler;
    for (const sunum::Okur& o : okurlar) {
        const auto eski = okur(o.id);
        const QString ad = adAnahtari(o.ad);
        if (eski && adAnahtari(eski->ad) == ad) {
            verilen[ad] << ekler_.value(o.id);
        } else {
            if (eski)
                ekler_.remove(o.id);
            gelenler << &o;
        }
    }
    for (const sunum::Okur* o : std::as_const(gelenler)) {
        QList<int>& l = verilen[adAnahtari(o->ad)];
        int& ek = ekler_[o->id];
        if (ek == 0 || l.contains(ek))
            ek = l.isEmpty() ? 1 : *std::max_element(l.cbegin(), l.cend()) + 1;
        l << ek;
    }
}

QString KisilerModeli::etiket(const QString& id) const
{
    const auto o = okur(id);
    if (!o)
        return {};
    const int ek = ekler_.value(id);
    return ek > 1 ? QStringLiteral("@%1 (%2)").arg(o->ad).arg(ek) : u'@' + o->ad;
}

QStringList KisilerModeli::secililer() const
{
    QStringList l;
    for (const sunum::Okur& o : satirlar_)
        if (secili_.contains(o.id))
            l << o.id;
    return l;
}

void KisilerModeli::ayarla(const QList<sunum::Okur>& okurlar)
{
    const qsizetype eskiSayi = satirlar_.size();
    bool secimDustu = false;
    ekleriVer(okurlar);
    QSet<QString> yeniler;
    for (const sunum::Okur& o : okurlar)
        yeniler.insert(o.id);
    for (qsizetype i = satirlar_.size() - 1; i >= 0; --i) {
        const QString id = satirlar_.at(i).id;
        if (yeniler.contains(id))
            continue;
        beginRemoveRows({}, int(i), int(i));
        satirlar_.removeAt(i);
        secimDustu = secili_.remove(id) || secimDustu;
        hazir_.remove(id);
        endRemoveRows();
    }
    for (qsizetype i = 0; i < okurlar.size(); ++i) {
        const sunum::Okur& o = okurlar.at(i);
        const qsizetype eski = yer(o.id);
        if (eski < 0) {
            yuvaVer(o.id);
            beginInsertRows({}, int(i), int(i));
            satirlar_.insert(i, o);
            endInsertRows();
            continue;
        }
        if (eski != i) {   // eski > i: önceki satırlar yerine oturdu
            beginMoveRows({}, int(eski), int(eski), {}, int(i));
            satirlar_.move(eski, i);
            endMoveRows();
        }
        const bool adDegisti = satirlar_.at(i).ad != o.ad;
        satirlar_[i] = o;
        if (adDegisti)
            emit dataChanged(index(int(i)), index(int(i)));
    }
    if (eskiSayi != satirlar_.size())
        emit sayiDegisti();
    if (secimDustu)
        emit secimDegisti();
}

void KisilerModeli::bosalt()
{
    ayarla({});
    yuvalar_.clear();
    ekler_.clear();
}

bool KisilerModeli::sec(const QString& id, bool secili)
{
    const qsizetype i = yer(id);
    if (i < 0 || secili_.contains(id) == secili)
        return false;
    if (secili)
        secili_.insert(id);
    else
        secili_.remove(id);
    emit dataChanged(index(int(i)), index(int(i)), {SeciliRol});
    emit secimDegisti();
    return true;
}

void KisilerModeli::hazirAyarla(const QString& id, bool hazir)
{
    const qsizetype i = yer(id);
    if (i < 0 || hazir_.contains(id) == hazir)
        return;
    if (hazir)
        hazir_.insert(id);
    else
        hazir_.remove(id);
    emit dataChanged(index(int(i)), index(int(i)), {HazirRol});
}

} // namespace kelam
