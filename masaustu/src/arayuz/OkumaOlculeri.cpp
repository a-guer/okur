#include "arayuz/OkumaOlculeri.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kelam::okuma_olculeri {

namespace {

constexpr int YAKALAMA = 12;   // px: sürüklenen kenar bu kadar yaklaşınca basamağa oturur
constexpr int KLAVYE_ADIMI = 40;

int ona(int px) { return int(std::lround(px / 10.0)) * 10; }

} // namespace

bool gecerli(int g) { return g == OTOMATIK || g == TAM || (g >= EN_AZ && g <= EN_COK); }

int basamak(int g)
{
    if (g == OTOMATIK)
        return 1;
    if (g == TAM)
        return 2;
    return g < 610 ? 0 : g < 720 ? 1 : 2;
}

int basamakOlcusu(int basamak) { return basamak <= 0 ? DAR : basamak == 1 ? NORMAL : GENIS; }

int yanPanel(qreal w) { return int(std::clamp<long>(std::lround(w * 0.25), 360, 440)); }

int enCok(qreal w, bool cift)
{
    return cift ? int(std::clamp(std::floor((w - 58) / 2 - 105), 0.0, qreal(EN_COK)))
                : int(std::clamp(std::floor(w - 312), qreal(GENIS), qreal(EN_COK)));
}

int olcu(int g, qreal w, int punto, bool cift)
{
    if (g == OTOMATIK) {
        if (w < 1600)
            return NORMAL;
        const int istenen = int(std::lround((w < 2200 ? 800 : 900) * punto / 19.0));
        // Tek sayfada yan panelin yeri ayrılır: Lügat ya da Defter açılınca metin yeniden dizilmez.
        const int ust = cift ? EN_COK : int(std::floor(w)) - 184 - yanPanel(w);
        return std::clamp(istenen, NORMAL, std::max(NORMAL, ust));
    }
    if (g == TAM)
        return cift ? EN_COK : enCok(w, false);
    return cift || g <= GENIS ? g : std::min(g, enCok(w, false));
}

int gorunen(int g, qreal w, int punto, bool cift)
{
    const int istenen = olcu(g, w, punto, cift);
    return std::min(istenen, cift ? enCok(w, true) : std::max(0, int(std::floor(w - 112))));
}

int satirHarfi(int olcu, int punto, int yazi)
{
    // Ortalama harf eni / punto ve satır sonu payı: uygulamanın yazı dosyalarıyla ölçüldü (tasarım §1).
    const qreal oran = yazi == 0 ? 0.469 : yazi == 1 ? 0.4145 : 0.456;
    return std::max(0, int(std::lround(olcu / (oran * std::max(1, punto)) - 5)));
}

int yakala(int px, qreal w, int punto, bool cift)
{
    const int son = enCok(w, cift);
    if (cift)
        px = std::min(px, son);   // sona dayanmak Tam seçmez: tek sayfaya dönünce metin birden 1600 px olurdu
    else if (px >= son - YAKALAMA)
        return son > GENIS ? TAM : GENIS;
    for (const int b : {DAR, NORMAL, GENIS})
        if (std::abs(px - b) <= YAKALAMA)
            return b;
    if (std::abs(px - olcu(OTOMATIK, w, punto, cift)) <= YAKALAMA)
        return OTOMATIK;
    return std::clamp(ona(px), EN_AZ, EN_COK);
}

int adim(int g, int yon, qreal w, int punto, bool cift)
{
    const int son = enCok(w, cift);
    if (yon == 0 || (cift && son < 600))
        return g;
    const int b = gorunen(g, w, punto, cift);
    if (yon < 0)
        return b <= EN_AZ ? g : std::max(EN_AZ, ona(b - KLAVYE_ADIMI));
    const int enGenis = son > GENIS ? TAM : GENIS;
    if (b >= son)
        return cift || son <= GENIS ? g : TAM;
    if (!cift && b >= int(std::floor(w - 112)))
        return g;   // dar pencere: sütun zaten bütün yeri kaplıyor
    const int hedef = ona(b + KLAVYE_ADIMI);
    if (cift)
        return std::min(hedef, son);
    return hedef >= son ? enGenis : hedef;
}

} // namespace kelam::okuma_olculeri
