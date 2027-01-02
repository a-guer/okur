#pragma once

// Kitabın işaretlerinin düz metin dışa aktarımı: Android ui/bookshelf/BookNotesExportFormatter.kt'nin birebir aktarımı
// (yapı `【…：】`, etiketler Türkçe) ve BookNotesExportBuilder.printedPageText. Hiçbir işlev fırlatmaz; sayfaMetni
// dışındakiler külliyata dokunmaz.
//
// Biçim: `【Vurgular：】` + notsuz işaretler (vurgu ve alt çizgi; bölüm notu hariç), `【Notlar：】` + notlu işaretler
// (bölüm notu dahil), `【Yer imleri：】` + yer imleri; her girdi önünde boş satır, bölümler arasında boş satır; sonuç
// sondaki boşluklar kırpılıp tek "\n" ile biter. Girdilerin sırası verilen sıradır.

#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QHash>
#include <QList>
#include <QString>

#include <optional>

namespace kelam {

// BookNotesExportLabels (Android export_* metinlerinin Türkçesi; plan metni).
struct DisaAktarimEtiketleri {
    QString vurgular = QStringLiteral("Vurgular");
    QString vurgulananMetin = QStringLiteral("Vurgulanan metin");
    QString bolum = QStringLiteral("Bölüm");
    QString kitap = QStringLiteral("Kitap");
    QString notlar = QStringLiteral("Notlar");
    QString kaynakMetin = QStringLiteral("Kaynak metin");
    QString not_ = QStringLiteral("Not");
    QString yerImleri = QStringLiteral("Yer imleri");
    QString yerImiMetni = QStringLiteral("Yer imi metni");
    QString sayfaYok = QStringLiteral("(Sayfa metni yok)");
    QString dosyaEki = QStringLiteral("yer-imleri-ve-notlar");
    QString bolumNumarasi = QStringLiteral("Bölüm %1");   // chapter_number; %1 = bölüm sırası + 1

    QString bolumNo(int no) const { return bolumNumarasi.arg(no); }
};

// BookmarkExportItem: yer imi, işaret ettiği basılı sayfanın metni (yoksa boş) ve bölüm başlığı (boşsa
// bolumNumarasi yedeği).
struct DisaAktarimYerImi {
    YerImi yerImi;
    std::optional<QString> sayfaMetni;
    QString bolumBasligi;
};

// BookNotesExportFormatter.format. bolumBasliklari: bölüm sırası → başlık (yoksa ya da boşsa "Bölüm <sıra+1>").
QString disaAktarimMetni(const QString& kitapBasligi, const QList<Isaret>& isaretler,
                         const QList<DisaAktarimYerImi>& yerImleri, const QHash<int, QString>& bolumBasliklari,
                         const DisaAktarimEtiketleri& e = {});
// pageExcerpt: sayfa metni (satır sonları "\n"e, kırpılmış) boşsa yedek (kırpılmış; o da boşsa sayfaYok). Boşlukları
// birleşmiş metin ≤ 10 kod noktasıysa kendisi; değilse ilk boş olmayan satırın ilk 5 kod noktası + "…" + birleşmiş
// metnin son 5 kod noktası.
QString sayfaOzeti(const std::optional<QString>& sayfaMetni, const QString& yedek, const QString& sayfaYok);
// suggestedFileName: [\\/:*?"<>|] → "_", kırpılır, boşsa "Okur"; "<ad>-<ek>.txt".
QString onerilenDosyaAdi(const QString& kitapBasligi, const QString& ek);
// printedPageText: yer iminin basılı sayfası (karakter ofseti varsa bloklarının en küçük başı ≤ ofset olan son sayfa,
// yoksa ilk sayfa; ofset yoksa konum sıralı sayfa, yoksa son sayfa) ve o sayfanın bloklarının kapsadığı metin. Bloksuz
// sayfa ya da sayfasız bölüm → boş.
std::optional<QString> yerImiSayfaMetni(const Bolum& bolum, const YerImi& yerImi);

} // namespace kelam
