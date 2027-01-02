#pragma once

// TDV maddesinin içinde bulma ve alıntının yerini hesaplama (tasarım 2027-01-01 §3.1, §3.3; Android sozluk/ui/TdvBul.kt ile
// aynı örnekler: app/src/test/resources/sozluk/tdv-bul.json, soru-mu.json, tdv-soru-maddesi.json). Yer hesabı öğenin düz metninde
// (TdvOgesi::duz) UTF-16 konumuyladır; metin değiştirilmez.

#include "cekirdek/sozluk/TdvHtml.h"

#include <QList>
#include <QString>

#include <optional>

namespace kelam {

struct MetinYeri {
    int oge = -1, bas = 0, son = 0;   // ogeler[oge].duz içinde [bas, son)
    bool operator==(const MetinYeri&) const = default;
};

// Aramaya katlanmış metin ve her katlı harfin özgün metindeki yeri. Büyük/küçük harf, ı/i, şapka ve çevriyazı işaretleri önemsizdir;
// ç ğ ö ş ü ayrı harftir. Kesme, ayn, hemze ve görünmeyen karakterler atlanır, boşluklar teke iner.
struct KatliMetin {
    QString metin;
    QList<int> bas, son;
};
KatliMetin aramayaKatla(const QString& metin);

// Maddenin aranan öğeleri (tanım, bölüm başlığı, paragraf, bibliyografya) katlanmış olarak; ötekilerin yeri boştur.
QList<KatliMetin> aramayaKatla(const QList<TdvOgesi>& ogeler);
// Üst üste binmeyen eşleşmeler, okuma sırasıyla; en az 2 harf.
QList<MetinYeri> katlidaBul(const QList<KatliMetin>& katli, const QString& aranan);
QList<MetinYeri> tdvdeBul(const QList<TdvOgesi>& ogeler, const QString& aranan);

// Sunucunun gösterdiği alıntı: `sira`lı bölümün `paragraf`ıncı paragrafında; orada yoksa (cihazdaki madde eski) aynı bölümde, sonra
// bütün maddede. Hiç yoksa bas == son == 0: yalnız paragrafa gidilir, vurgulanmaz; paragraf da yoksa nullopt.
std::optional<MetinYeri> alintiYeri(const QList<TdvOgesi>& ogeler, int sira, int paragraf, const QString& alinti);

// Yazılan, maddede aranacak sözden çok soru mu (Enter sorar): sonunda "?", içinde soru sözü ya da hiç eşleşmeyen en az 2 harf.
bool soruMu(const QString& metin, int eslesme);

} // namespace kelam
