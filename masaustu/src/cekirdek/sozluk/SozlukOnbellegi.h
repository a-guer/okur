#pragma once

// Sözlük yanıtlarının önbelleği (Android SozlukDao'nun sozluk_onbellek tablosu): ayrı bir SQLite dosyası
// (<veriDizini>/sozluk-onbellek.sqlite), yalnız onu açan iş parçacığında ("kelam-sozluk") kullanılır. Anahtarlar:
// bak2|<güçlü(sol)>|<güçlü(kelime)>|<güçlü(sag)>|<geniş çevresi> (Baglam.h bakAnahtari), ifade2|<öbek>|<çevresi> (Ifade.h), önceki sürümünkiler
// (bak|, ifade|; Baglam.h BAKIS_SURUMU), tdv|<slug>, kub|<id>, kok1|<id>. Değer sunucunun ham JSON'udur. Sabit olmayan satırlar erişime göre en çok SINIR tanedir (LRU; her yazımdan sonra en eskiler budanır);
// sabitler (büyük pencerede açılmış, gizli olmayan TDV maddeleri) budanmaz.
//
// Hata fırlatmaz: açılamazsa ya da bir sorgu başarısız olursa günlüğe yazar ve ıska / hiçbir şey yapmamış gibi
// davranır (önbellek yalnız hızlandırır; sözlük ağla çalışmayı sürdürür).

#include <QByteArray>
#include <QList>
#include <QString>

#include <optional>

namespace kelam {

struct BakisCevabi {
    QString anahtar;
    QByteArray json;
};

class SozlukOnbellegi {
public:
    static constexpr int SINIR = 2000;   // Android ONBELLEK_SINIRI

    explicit SozlukOnbellegi(QString dosya);
    ~SozlukOnbellegi();
    SozlukOnbellegi(const SozlukOnbellegi&) = delete;
    SozlukOnbellegi& operator=(const SozlukOnbellegi&) = delete;

    // Dosyayı açar (dizini yoksa kurar) ve tabloyu hazırlar. Başarısızsa false; öteki işlemler etkisiz kalır.
    bool ac();
    bool acik() const { return acik_; }

    // Değeri döndürür ve erişim zamanını simdi yapar (LRU).
    std::optional<QByteArray> oku(const QString& anahtar, qint64 simdi);
    // "<onek>|" ile başlayan anahtarların değerleri, son erişilen önce (erişim zamanı değişmez).
    QList<QByteArray> onekliler(const QString& onek) const;
    // İçinde metin geçen bakış ve öbek cevapları, son erişilen önce (erişim zamanı değişmez); hangi maddenin olduğu ayrıştırılınca
    // anlaşılır. Anahtarın önekine sürüm eklenebildiğinden ("bak2|", "ifade2|") yalnız başına bakılır.
    QList<BakisCevabi> bakisCevaplari(const QString& metin) const;
    // Yazar (varsa değiştirir), sonra sabit olmayanları erişim azalan sırada SINIR'a budar.
    void yaz(const QString& anahtar, const QByteArray& json, qint64 simdi, bool sabit);
    // Satır yoksa etkisiz.
    void sabitle(const QString& anahtar, bool sabit);
    void sil(const QString& anahtar);

    bool var(const QString& anahtar) const;
    bool sabitMi(const QString& anahtar) const;
    int sayi(bool sabit) const;

private:
    void buda();

    QString dosya_;
    QString baglanti_;   // QSqlDatabase bağlantı adı (her örneğe özgü)
    bool acik_ = false;
};

} // namespace kelam
