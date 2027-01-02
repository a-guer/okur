#include "sunum/KisiListeModeli.h"

#include "sunum/IzHaritasi.h"
#include "sunum/SunumVerisi.h"

#include <QSet>

#include <algorithm>
#include <utility>

namespace kelam {

using namespace sunum;
using Durum = KisiListeModeli::YerDurumu;

namespace {

// Satırın bir yeri. tekKitap: liste tek kitabın; kitabın adı yinelenmez.
QVariantMap yerHaritasi(const KitapYerleriP& y, const QString& anahtar, const QString& kitap, const QString& kitapBasligi, int bolum,
                        bool bolumNotu, bool tekKitap)
{
    Durum d = Durum::Araniyor;
    KitapYerleri::Yer yer{bolum, 0, 0, 0};
    QStringList metin;
    if (y) {
        const auto b = y->yerler.constFind(anahtar);
        d = !y->kitapVar ? Durum::KitapYok : b != y->yerler.cend() ? Durum::Bulundu : Durum::Bulunamadi;
        if (d == Durum::Bulundu)
            yer = *b;
    }
    if (!tekKitap)
        metin << (y && y->kitapVar ? y->baslik : kitapBasligi);
    if (d == Durum::Bulundu) {
        const QString baslik = y->bolumBasliklari.value(yer.bolum).simplified();
        if (bolumNotu)
            metin << (baslik.isEmpty() ? QStringLiteral("Bölüm notu") : baslik + QStringLiteral(" (bölüm notu)"));
        else if (yer.sayfa > 0)
            metin << QStringLiteral("Sayfa %1").arg(yer.sayfa);
        else
            metin << (baslik.isEmpty() ? QStringLiteral("Bölüm %1").arg(yer.bolum + 1) : baslik);
    } else if (d == Durum::Bulunamadi) {
        metin << QStringLiteral("Yeri bu kitapta bulunamadı");
    } else if (d == Durum::KitapYok) {
        metin << QStringLiteral("Bu kitap burada açılamıyor");
    }
    metin.removeAll(QString());
    return {{QStringLiteral("anahtar"), anahtar}, {QStringLiteral("kitap"), kitap}, {QStringLiteral("durum"), int(d)},
            {QStringLiteral("bolum"), yer.bolum}, {QStringLiteral("bas"), yer.bas}, {QStringLiteral("son"), yer.son},
            {QStringLiteral("metin"), metin.join(QStringLiteral(" · "))}};
}

} // namespace

KisiListeModeli::KisiListeModeli(QObject* ebeveyn) : QAbstractListModel(ebeveyn)
{
    SunumVerisi* v = SunumVerisi::ornek();
    connect(v, &SunumVerisi::gorunenlerDegisti, this, &KisiListeModeli::yenile);
    const auto benimse = [this](const QString& kimlik, const QString& kitap) {
        if (kimlik == kimlik_ && (kitap_.isEmpty() || kitap == kitap_))
            yenile();
    };
    connect(v, &SunumVerisi::listeHazir, this, benimse);
    connect(v, &SunumVerisi::yerlerHazir, this, benimse);
}

void KisiListeModeli::kimlikAyarla(const QString& kimlik)
{
    if (std::exchange(kimlik_, kimlik) == kimlik)
        return;
    emit kapsamDegisti();
    yenile();
}

void KisiListeModeli::kitapAyarla(const QString& kitap)
{
    if (std::exchange(kitap_, kitap) == kitap)
        return;
    emit kapsamDegisti();
    yenile();
}

void KisiListeModeli::kelimelerAyarla(bool kelimeler)
{
    if (std::exchange(kelimeler_, kelimeler) == kelimeler)
        return;
    emit kapsamDegisti();
    yenile();
}

void KisiListeModeli::yenile()
{
    const bool hazir = !kimlik_.isEmpty() && SunumVerisi::ornek()->liste(kimlik_, kitap_) != nullptr;
    const qsizetype eskiSayi = satirlar_.size();
    uygula(hazir ? satirlar() : QList<Satir>{});
    if (std::exchange(hazir_, hazir) != hazir || eskiSayi != satirlar_.size())
        emit hazirDegisti();
}

QList<KisiListeModeli::Satir> KisiListeModeli::satirlar() const
{
    SunumVerisi* v = SunumVerisi::ornek();
    const KisiListesiP liste = v->liste(kimlik_, kitap_);
    QHash<QString, KitapYerleriP> kitaplar;
    const auto yerleri = [&](const QString& kitap) {
        auto i = kitaplar.find(kitap);
        if (i == kitaplar.end())
            i = kitaplar.insert(kitap, v->yerler(kimlik_, kitap));
        return *i;
    };
    const bool tekKitap = !kitap_.isEmpty();
    QList<Satir> l;
    if (!kelimeler_) {
        for (const NotSatiri& n : liste->notlar) {
            Satir s;
            s.anahtar = n.kitap + u'/' + n.anahtar;
            s.tur = turAdi(n.tur);
            s.alinti = n.alinti.simplified();
            s.metin = n.metin;
            s.gun = gunMetni(n.gun);
            s.yer = yerHaritasi(yerleri(n.kitap), n.anahtar, n.kitap, n.kitapBasligi, n.bolum, n.tur == NotSatiri::Tur::BolumNotu, tekKitap);
            l << std::move(s);
        }
        return l;
    }
    for (const KelimeListeSatiri& k : liste->kelimeler) {
        Satir s;
        s.anahtar = k.sozcuk;
        s.tur = turAdi(KisiIsareti::Tur::Kelime);
        s.gorunen = k.gorunen;
        s.metin = k.tdvTanim.simplified();
        s.notlar = k.notlar;
        s.gun = gunMetni(k.gun);
        for (const KelimeYeriSatiri& y : k.yerler) {
            const KitapYerleriP yer = yerleri(y.kitap);
            // Aynı yere yeniden bakış: yeri, yenisinin satırındadır.
            if (yer && yer->kitapVar && !yer->yerler.contains(y.anahtar) && !yer->yersizler.contains(y.anahtar))
                continue;
            QVariantMap m = yerHaritasi(yer, y.anahtar, y.kitap, y.kitapBasligi, y.bolum, false, tekKitap);
            m.insert(QStringLiteral("alinti"), y.alinti.simplified());
            s.yerler << m;
        }
        const auto bulunan = std::ranges::find_if(std::as_const(s.yerler), [](const QVariant& y) {
            return y.toMap().value(QStringLiteral("durum")).toInt() == int(Durum::Bulundu);
        });
        if (!s.yerler.isEmpty())
            s.yer = (bulunan == s.yerler.cend() ? s.yerler.constFirst() : *bulunan).toMap();
        s.alinti = s.yer.value(QStringLiteral("alinti")).toString();
        l << std::move(s);
    }
    return l;
}

void KisiListeModeli::uygula(const QList<Satir>& yeni)
{
    const auto sifirla = [&] {
        beginResetModel();
        satirlar_ = yeni;
        endResetModel();
    };
    if (satirlar_.isEmpty() || yeni.isEmpty()) {
        if (satirlar_.size() != yeni.size())
            sifirla();
        return;
    }
    QSet<QString> kalan, eski;
    for (const Satir& s : yeni)
        kalan.insert(s.anahtar);
    for (qsizetype i = satirlar_.size() - 1; i >= 0; --i) {
        if (kalan.contains(satirlar_.at(i).anahtar)) {
            eski.insert(satirlar_.at(i).anahtar);
            continue;
        }
        beginRemoveRows({}, int(i), int(i));
        satirlar_.removeAt(i);
        endRemoveRows();
    }
    for (qsizetype i = 0; i < yeni.size(); ++i) {
        if (i < satirlar_.size() && satirlar_.at(i).anahtar == yeni.at(i).anahtar) {
            if (satirlar_.at(i) != yeni.at(i)) {
                satirlar_[i] = yeni.at(i);
                emit dataChanged(index(int(i)), index(int(i)));
            }
        } else if (eski.contains(yeni.at(i).anahtar)) {   // sırası değişti
            return sifirla();
        } else {
            beginInsertRows({}, int(i), int(i));
            satirlar_.insert(i, yeni.at(i));
            endInsertRows();
        }
    }
}

QVariant KisiListeModeli::data(const QModelIndex& indis, int rol) const
{
    if (!indis.isValid() || indis.row() >= satirlar_.size())
        return {};
    const Satir& s = satirlar_.at(indis.row());
    switch (rol) {
    case AnahtarRol:
        return s.anahtar;
    case TurRol:
        return s.tur;
    case AlintiRol:
        return s.alinti;
    case MetinRol:
        return s.metin;
    case GorunenRol:
        return s.gorunen;
    case NotlarRol:
        return s.notlar;
    case GunRol:
        return s.gun;
    case YerRol:
        return s.yer;
    case YerlerRol:
        return s.yerler;
    default:
        return {};
    }
}

QHash<int, QByteArray> KisiListeModeli::roleNames() const
{
    return {{AnahtarRol, "anahtar"}, {TurRol, "tur"}, {AlintiRol, "alinti"}, {MetinRol, "metin"}, {GorunenRol, "gorunen"},
            {NotlarRol, "notlar"}, {GunRol, "gun"}, {YerRol, "yer"}, {YerlerRol, "yerler"}};
}

QVariantMap KisiListeModeli::yer(int satir) const
{
    return satir < 0 || satir >= satirlar_.size() ? QVariantMap{} : satirlar_.at(satir).yer;
}

} // namespace kelam
