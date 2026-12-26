#include "cekirdek/okuma/OkumaOturumu.h"

#include <algorithm>

namespace kelam {

OkumaOturumu::OkumaOturumu(std::function<qint64()> saat, std::function<int()> bolum)
    : saat_(std::move(saat)), bolum_(std::move(bolum))
{
}

void OkumaOturumu::basla(qint64 t)
{
    durum_ = Durum::Okuyor;
    bas_ = t;
    sonEtkinlik_ = t;
    etkinBas_ = t;
    basBolum_ = sonEtkinlikBolumu_ = bolum();
}

void OkumaOturumu::etkinBiriktir(qint64 bitis)
{
    etkinToplam_ += std::max<qint64>(0, bitis - etkinBas_);
}

qint64 OkumaOturumu::etkinSure() const
{
    if (durum_ == Durum::Kapali)
        return 0;
    if (durum_ != Durum::Okuyor)
        return etkinToplam_;
    return etkinToplam_ + std::max<qint64>(0, bitis(saat_()) - etkinBas_);
}

bool OkumaOturumu::okuyor() const
{
    return durum_ == Durum::Okuyor && saat_() - sonEtkinlik_ <= BOSTA_MS;
}

qint64 OkumaOturumu::bitis(qint64 t) const
{
    return t - sonEtkinlik_ > BOSTA_MS ? sonEtkinlik_ : t;
}

std::optional<Oturum> OkumaOturumu::oturumBitti(qint64 t) const
{
    return t - sonEtkinlik_ > BOSTA_MS ? oturum(sonEtkinlik_, sonEtkinlikBolumu_) : oturum(t, bolum());
}

std::optional<Oturum> OkumaOturumu::oturum(qint64 son, int sonBolum) const
{
    if (son - bas_ < EN_AZ_MS)
        return std::nullopt;
    // Başlangıç bölümü hâlâ bilinmiyorsa (bolumBilindi gelmedi) dönüş anındaki bölüm.
    return Oturum{kitap_, bas_, son, basBolum_ >= 0 ? basBolum_ : bolum(), sonBolum};
}

std::optional<Oturum> OkumaOturumu::ac(const QString& kitap)
{
    const auto onceki = kapat();
    kitap_ = kitap;
    const qint64 t = saat_();
    acilis_ = t;
    etkinToplam_ = 0;
    basla(t);
    return onceki;
}

std::optional<Oturum> OkumaOturumu::kapat()
{
    std::optional<Oturum> sonuc;
    if (durum_ == Durum::Okuyor)
        sonuc = oturumBitti(saat_());
    durum_ = Durum::Kapali;
    kitap_.clear();
    acilis_ = 0;
    etkinToplam_ = 0;
    return sonuc;
}

std::optional<Oturum> OkumaOturumu::duraklat()
{
    if (durum_ != Durum::Okuyor)
        return std::nullopt;
    const qint64 t = saat_();
    const auto sonuc = oturumBitti(t);
    etkinBiriktir(bitis(t));
    durum_ = Durum::Duraklatildi;
    return sonuc;
}

void OkumaOturumu::devam()
{
    if (durum_ == Durum::Duraklatildi || durum_ == Durum::Bosta)
        basla(saat_());
}

std::optional<Oturum> OkumaOturumu::etkinlik()
{
    const qint64 t = saat_();
    switch (durum_) {
    case Durum::Bosta:
        basla(t);
        return std::nullopt;
    case Durum::Okuyor:
        if (t - sonEtkinlik_ > BOSTA_MS) {
            // Biten oturum son etkinliğin bölümünde biter (okuyucu yeni bölümü bu çağrıdan önce yazdı); yeni
            // aralık yeni bölümde başlar.
            const auto biten = oturum(sonEtkinlik_, sonEtkinlikBolumu_);
            etkinBiriktir(sonEtkinlik_);
            basla(t);
            return biten;
        }
        sonEtkinlik_ = t;
        sonEtkinlikBolumu_ = bolum();
        return std::nullopt;
    case Durum::Kapali:
    case Durum::Duraklatildi:
        return std::nullopt;
    }
    return std::nullopt;
}

std::optional<Oturum> OkumaOturumu::bosalt()
{
    if (durum_ != Durum::Okuyor)
        return std::nullopt;
    const qint64 t = saat_();
    if (t - sonEtkinlik_ > BOSTA_MS) {
        etkinBiriktir(sonEtkinlik_);
        durum_ = Durum::Bosta;
        return oturum(sonEtkinlik_, sonEtkinlikBolumu_);
    }
    // duraklat + devam; ancak son etkinlik korunur (boşta kalma ölçümü boşaltmayla sıfırlanmaz) ve kısa süre
    // yazılmadan birikmeye devam eder.
    const auto sonuc = oturum(t, bolum());
    if (sonuc) {
        bas_ = t;
        basBolum_ = bolum();
    }
    return sonuc;
}

void OkumaOturumu::atla()
{
    if (durum_ == Durum::Okuyor) {
        bas_ = saat_();
        basBolum_ = bolum();
    }
}

void OkumaOturumu::bolumBilindi()
{
    if (!acik())
        return;
    if (basBolum_ < 0)
        basBolum_ = bolum();
    if (sonEtkinlikBolumu_ < 0)
        sonEtkinlikBolumu_ = bolum();
}

} // namespace kelam
