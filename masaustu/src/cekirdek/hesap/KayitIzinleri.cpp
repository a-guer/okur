#include "cekirdek/hesap/KayitIzinleri.h"

#include "cekirdek/hesap/OnayMetinleri.h"

#include <QStringList>

#include <utility>

namespace kelam {

KayitIzinleri::KayitIzinleri(QHash<QString, KayitIzni> saklananlar, Yazici yazici)
    : izinler_(std::move(saklananlar)), yazici_(std::move(yazici))
{
}

KayitIzni KayitIzinleri::izin(const QString& hesap) const
{
    const QMutexLocker k(&kilit_);
    return izinler_.value(hesap);
}

bool KayitIzinleri::sorulmali(const QString& hesap) const
{
    const QMutexLocker k(&kilit_);
    const KayitIzni i = izinler_.value(hesap);
    return !hesap.isEmpty() && i.sorulan < KayitOnayiMetinleri::SURUM && i.kapatilan < KAPATMA_AZAMI && hesap != buAcilistaKapatan_;
}

void KayitIzinleri::yanitla(const QString& hesap, bool sure, bool hata)
{
    QList<KayitTuru> acilan;
    if (sure)
        acilan << KayitTuru::Sure;
    if (hata)
        acilan << KayitTuru::Hata;
    degistir(hesap, acilan, [&](KayitIzni& i) {
        i.sorulan = KayitOnayiMetinleri::SURUM;
        i.sure.acik = i.sure.acik || sure;
        i.hata.acik = i.hata.acik || hata;
    });
}

void KayitIzinleri::kapatildi(const QString& hesap)
{
    degistir(hesap, {}, [&](KayitIzni& i) {
        ++i.kapatilan;
        buAcilistaKapatan_ = hesap;
    });
}

void KayitIzinleri::paylas(const QString& hesap, KayitTuru tur, bool acik)
{
    degistir(hesap, {tur}, [&](KayitIzni& i) {
        i.sorulan = KayitOnayiMetinleri::SURUM;
        KayitAnahtari& a = i.anahtar(tur);
        a.kapatma += a.acik && !acik;
        a.acik = acik;
    });
}

void KayitIzinleri::silmeIste(const QString& hesap, KayitTuru tur)
{
    degistir(hesap, {tur}, [&](KayitIzni& i) { ++i.anahtar(tur).kapatma; });
}

bool KayitIzinleri::silinecek(const QString& hesap, KayitTuru tur) const
{
    const KayitAnahtari a = izin(hesap).anahtar(tur);
    return a.kapatma != a.silinen;
}

void KayitIzinleri::silindi(const QString& hesap, KayitTuru tur, int kapatma)
{
    degistir(hesap, {}, [&](KayitIzni& i) { i.anahtar(tur).silinen = kapatma; });
}

bool KayitIzinleri::kaydedilemedi(const QString& hesap, KayitTuru tur) const
{
    const QMutexLocker k(&kilit_);
    return kaydedilemeyen_.value(hesap).contains(tur);
}

void KayitIzinleri::kaydetmeyiDene()
{
    const QMutexLocker y(&yazim_);
    QStringList hesaplar;
    {
        const QMutexLocker k(&kilit_);
        hesaplar = kaydedilemeyen_.keys();
    }
    for (const QString& hesap : std::as_const(hesaplar))
        sonucuIsle(hesap, {}, yazici_(hesap, izin(hesap)));
}

void KayitIzinleri::dinle(std::function<void()> dinleyici)
{
    const QMutexLocker y(&yazim_);
    dinleyici_ = std::move(dinleyici);
}

void KayitIzinleri::sonucuIsle(const QString& hesap, const QList<KayitTuru>& secilen, bool yazildi)
{
    {
        const QMutexLocker k(&kilit_);
        const auto onceki = kaydedilemeyen_;
        if (yazildi) {
            kaydedilemeyen_.remove(hesap);
        } else {
            QList<KayitTuru>& l = kaydedilemeyen_[hesap];
            for (const KayitTuru tur : secilen)
                if (!l.contains(tur))
                    l << tur;
        }
        if (kaydedilemeyen_ == onceki)
            return;
    }
    if (dinleyici_)
        dinleyici_();
}

void KayitIzinleri::degistir(const QString& hesap, const QList<KayitTuru>& secilen, const std::function<void(KayitIzni&)>& is)
{
    if (hesap.isEmpty())
        return;
    const QMutexLocker y(&yazim_);
    KayitIzni istenen, acilmadan;   // acilmadan: açılan anahtarlar diske yazılana dek kapalı
    {
        const QMutexLocker k(&kilit_);
        const KayitIzni onceki = izinler_.value(hesap);
        istenen = onceki;
        is(istenen);
        if (istenen == onceki)
            return;
        acilmadan = istenen;
        for (const KayitTuru tur : KAYIT_TURLERI)
            acilmadan.anahtar(tur).acik = istenen.anahtar(tur).acik && onceki.anahtar(tur).acik;
        izinler_.insert(hesap, acilmadan);
    }
    const bool yazildi = !yazici_ || yazici_(hesap, istenen);
    if (yazildi) {
        const QMutexLocker k(&kilit_);
        izinler_.insert(hesap, istenen);
    } else if (acilmadan != istenen) {
        yazici_(hesap, acilmadan);   // ayar belleğinde kalan "açık", başka bir ayarın yazımıyla sonradan diske gitmesin
    }
    sonucuIsle(hesap, secilen, yazildi);
}

} // namespace kelam
