#include "sunum/KisiPaleti.h"

#include "arayuz/Tema.h"

#include <algorithm>

namespace kelam::sunum::kisi_paleti {
namespace {
// Sıra: ilk kişiler en kolay ayrılan tonları alır.
constexpr const char* RENKLER[YUVA_SAYISI][3] = {
    {"#2772AC", "#01477C", "#74CDFE"},   // gök mavisi
    {"#D13537", "#B03A35", "#C96A5A"},   // kırmızı
    {"#237B14", "#224B30", "#7ABB74"},   // yeşil
    {"#591E87", "#75369A", "#B78FE2"},   // mor
    {"#562502", "#633203", "#FC9127"},   // turuncu, kâğıtta koyu kahve
    {"#035E64", "#127076", "#489097"},   // turkuaz
    {"#6F0248", "#7C3458", "#FE3CA9"},   // pembe, kâğıtta vişne
    {"#4A4E03", "#595F04", "#CED70E"},   // zeytin
    {"#3547C0", "#1F45CF", "#567FF9"},   // lacivert
    {"#816B60", "#795E54", "#D8BBB1"},   // toprak
};
}

QColor cizgi(int yuva, int okumaTemasi)
{
    const int y = ((yuva % YUVA_SAYISI) + YUVA_SAYISI) % YUVA_SAYISI;
    return QColor(QLatin1StringView(RENKLER[y][std::clamp(okumaTemasi, 0, 2)]));
}

QColor dolgu(int yuva, int okumaTemasi)
{
    QColor r = cizgi(yuva, okumaTemasi);
    r.setAlphaF(okumaTemasi == OkuyucuPaleti::KARANLIK ? .26f : .18f);
    return r;
}

} // namespace kelam::sunum::kisi_paleti
