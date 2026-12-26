#pragma once

// `kitaplarim` ad alanındaki eşitleme kaydının (K9) türlenmiş görünümü. Sunucu yazar; istemci okur.

#include <QJsonObject>
#include <QString>

#include <optional>

namespace kelam {

// PDF'in çeviri ilerlemesi (kayıttaki `pdf`, Aşama 3); Android `PdfDurumu`'nun eşi. neden: duraklamanın nedeni (`kota`,
// `gunluk`, `gecici`, `tavan`, `ayar`, `disk`; süren çeviride boş), devamZamani: kendiliğinden süreceği an (ms, yoksa 0),
// tahminiSn: kalan süre tahmini.
struct PdfDurumu {
    int sayfa = 0, biten = 0, tahminiSn = 0;
    QString neden;
    qint64 devamZamani = 0;
    bool operator==(const PdfDurumu&) const = default;
};

// Kitabın denetim sayıları (kayıttaki `denetimOzeti`, S12); PDF değilse hepsi sıfır.
struct DenetimOzeti {
    int kontrol = 0, denetlenemedi = 0;
    bool taranmis = false;
    bool operator==(const DenetimOzeti&) const = default;
};

struct KitaplarimKaydi {
    QString kimlik;          // anahtar: "u-" + 32 onaltılık hane
    QString baslik, yazar, kaynakBicimi;
    QString durum;           // donusturuluyor | hazir | hata (PDF'te ayrıca duraklatildi, onay_bekliyor)
    QString hata, paketOzeti, asilAdi;
    qint64 boyut = 0, eklenme = 0;
    bool paylasildi = false;   // bu kullanıcı kitabı şu an grupla paylaşıyor
    bool gruptan = false;      // gruptan eklendi (`ekleyen` "grup"); yeniden paylaşılamaz
    std::optional<PdfDurumu> pdf;   // PDF'in çeviri ilerlemesi; PDF değilse ya da incelenmediyse yok
    DenetimOzeti denetim;           // `denetimOzeti`; yoksa sıfır
    bool duzenlendi = false;        // bu kullanıcı başlığı/yazarı kendisi düzenledi (S20)
    // Kaydın alanı değil: sunucu son baştan çekmede bu kitabı vermedi (esitleme_durum::YALNIZ_BURADA_ONEKI). Sunucuya bu
    // kitap için hiçbir şey sorulmaz; cihazdaki paketi okunur kalır, yalnız kullanıcı kaldırır.
    bool yalnizBurada = false;

    // Geçersiz anahtar ya da eksik/dize olmayan `durum` → nullopt. Öbür alanlar eksikse ya da türü yanlışsa boş/0/false
    // (PDF olmayan kayıtta `pdf` yok).
    static std::optional<KitaplarimKaydi> coz(const QString& key, const QJsonObject& doc);
};

// Kartta görünen biçim: "TXT" | "MD" | "PDF" | "EPUB" (bilinmeyen; büyük/küçük harf fark etmez). Küçük harfi "Aslını
// indir…"in uzantısıdır.
QString bicimRozeti(const QString& kaynakBicimi);

// Kaydın paketi indirilebilir mi (Android `indirilebilir`): özeti dolu ve kitap `hazir`; PDF'te çeviri sürerken ya da
// duraklamışken de (`donusturuluyor`, `duraklatildi`: en az bir bölümü yayımlanmış büyüyen paket). EPUB/TXT'nin
// `donusturuluyor`'u yeniden dönüştürmedir (paket ucu 409 verir): beklenir. Bilinmeyen durum indirilmez.
bool indirilebilir(const KitaplarimKaydi& k);

// Kitaplarım rafı satırı (Task 7/8): eşitleme kaydı + bu cihazdaki durum.
struct KitaplarimOgesi {
    KitaplarimKaydi kayit;
    QString yerelDurum = QStringLiteral("yok");   // yok | denetleniyor | indiriliyor | hazir | guncelle | hata
    double oran = 0;
    QString kapakYolu;                            // yerel dosya yolu (paket inmediyse boş)
    QString yerelHata;                            // kalıcı indirme hatasının kodu (A3-38); yoksa boş
    bool kopyaVar = false;                        // yerel "hata"/"guncelle"de diskte denetlenmiş kopya var
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::KitaplarimKaydi)
