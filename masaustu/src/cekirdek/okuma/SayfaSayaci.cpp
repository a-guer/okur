#include "cekirdek/okuma/SayfaSayaci.h"

#include <algorithm>

namespace kelam {

qint64 gerekenSureMs(int harf)
{
    const qint64 taban = std::clamp<qint64>(qint64(harf) * 40, 1'000, 5'000);
    return std::clamp<qint64>(qint64(harf) * 12, taban, 60'000);
}

int harfSayisi(QStringView metin)
{
    const QList<uint> noktalar = metin.toUcs4();
    return int(std::ranges::count_if(noktalar, [](uint c) { return QChar::isLetter(char32_t(c)); }));
}

QList<SayfaSayaci::Okunan> SayfaSayaci::gorundu(const Sayfa& s, const std::function<int()>& harf, qint64 simdi, qint64 gun)
{
    QList<Okunan> okunan;
    if (acik_ && !(*acik_ == s))
        okunan = birak(simdi);
    if (gun != gun_) {
        // Gün değişti: dünkü süreler bugünü doldurmaz.
        Durum kalan;
        if (acik_) {
            dur(simdi);
            dolduysaEkle();
            kalan.gereken = durumlar_.value(*acik_).gereken;
        }
        durumlar_.clear();
        if (acik_)
            durumlar_.insert(*acik_, kalan);
        gun_ = gun;
    }
    if (!acik_) {
        if (!durumlar_.contains(s)) {
            const int h = harf();
            durumlar_.insert(s, Durum{0, h > 0 ? gerekenSureMs(h) : 0, {}});
        }
        acik_ = s;
    }
    if (!isliyor_) {
        isliyor_ = true;
        baslangic_ = simdi;
    }
    return okunan;
}

void SayfaSayaci::goruldu(int bas, int son)
{
    if (!isliyor_ || son <= bas)
        return;
    // Değen aralıklarla birleşir; liste artan ve ayrık kalır.
    QList<Aralik>& l = durumlar_[*acik_].gorulen;
    const auto ilk = std::ranges::lower_bound(l, bas, {}, &Aralik::second);
    auto sonraki = ilk;
    for (; sonraki != l.end() && sonraki->first <= son; ++sonraki) {
        bas = std::min(bas, sonraki->first);
        son = std::max(son, sonraki->second);
    }
    const qsizetype yer = ilk - l.begin();
    l.remove(yer, sonraki - ilk);
    l.insert(yer, {bas, son});
}

void SayfaSayaci::dur(qint64 simdi)
{
    if (!isliyor_)
        return;
    durumlar_[*acik_].biriken += simdi - baslangic_;
    isliyor_ = false;
}

QList<SayfaSayaci::Okunan> SayfaSayaci::birak(qint64 simdi)
{
    if (!acik_)
        return {};
    dur(simdi);
    dolduysaEkle();
    acik_.reset();
    return std::exchange(dolanlar_, {});
}

void SayfaSayaci::unut()
{
    *this = SayfaSayaci();
}

void SayfaSayaci::dolduysaEkle()
{
    const Durum d = durumlar_.value(*acik_);
    if (d.gereken > 0 && d.biriken >= d.gereken)
        dolanlar_.append(Okunan{*acik_, gun_, d.gorulen});
}

} // namespace kelam
