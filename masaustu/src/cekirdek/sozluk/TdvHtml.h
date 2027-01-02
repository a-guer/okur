#pragma once

// TDV madde gövdesi (Android sozluk/ui/TdvHtml.kt) ve büyük penceredeki öğe listesi (KelimeViewModel.tdvGorunumu).
// Ağır iş (bölme, HTML → düz metin) sözlük iş parçacığında bir kez yapılır; QTextDocumentFragment GUI iş
// parçacığı istemez.

#include "cekirdek/sozluk/SozlukModelleri.h"

namespace kelam {

// TDV gövde HTML'ini paragraflara böler: p, h1-6, li, blockquote, div, ul, ol, table, tr, td, th, section, article
// etiketlerinin (açılış ya da kapanış) sınırlarından. Satır içi etiketler (<b>, <i>, <sup>, <span>…) kalır; parçalar
// kırpılır, etiketleri ve &nbsp; dışında boş olanlar atılır. Doğrusal.
QStringList tdvParagraflari(const QString& html);

// Sunucudan gelen TDV HTML'ini zengin metinde uzak içerik yüklenemeyecek hâle indirir (onay metni: yalnız sözlük
// sunucusuna gidilir). Yorumlar ve script/style/iframe/object/svg… içerikleriyle atılır; kalan etiketlerden yalnız
// b i em strong sup sub a br p ile paragraf bölme etiketleri (h1-6, li, div, table, tr, td…) özniteliksiz kalır,
// a'da yalnız href (javascript:/data:/vbscript: değilse). Öteki etiketler (img, link, span, font…) atılır, içerikleri
// kalır; kapanmamış '<' metin olarak kaçırılır. Doğrusal; sözlük iş parçacığında çağrılır.
QString tdvGuvenliHtml(const QString& html);

struct TdvOgesi {
    enum class Tur { Tanim, BolumBasligi, Muellif, Paragraf, BibliyografyaBasligi, Bibliyografya, Kunye };
    Tur tur = Tur::Tanim;
    QString metin;   // Paragraf/Bibliyografya: satır içi HTML; ötekiler düz metin
    QString duz;     // görünen düz metin (HTML'den QTextDocumentFragment ile); kelime dokunuşu bunda aranır
    // Yalnız Paragraf: bölümün sunucudaki `sira`sı ve gövdesinin kaçıncı paragrafı (0'dan); TDV'de sorunun yerleri bunlarla gelir.
    int bolumSira = -1, paragraf = -1;
};

struct TdvGorunumu {
    QString baslik;
    std::optional<QString> arapca;   // boşsa yok
    QString url;
    // Kısa mana, sunucunun Lügat penceresine verdiği `ozet` gibi (tdv_aday.py): tanım; tanımı olmayan maddede metni olan ilk
    // bölümün düz metni, 240 harfi aşarsa sözcük sınırından kesilip "…". Metin değiştirilmez.
    QString kisa;
    QList<TdvOgesi> ogeler;
    bool tam = true;   // false: madde indirilemedi, yalnız saklı kısa tanım (büyük pencere, Task 8)
};

// Sıra: tanım; her bölüm için bölüm başlığı, müellifler (", " ile), gövde paragrafları, "Bibliyografya" başlığı +
// bibliyografya paragrafları, künye. Boş alanlar atlanır. Gövde ve bibliyografya HTML'i tdvGuvenliHtml'den geçer.
TdvGorunumu tdvGorunumu(const TdvMadde& m);

} // namespace kelam

Q_DECLARE_METATYPE(kelam::TdvGorunumu)
