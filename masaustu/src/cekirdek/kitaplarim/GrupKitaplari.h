#pragma once

// Gruptan rafı (Aşama 4): sunucunun GET /v1/grup/kitaplar listesi ve bu cihazdaki önbelleği. Liste eşitleme kaydı
// değildir; çevrimdışıyken son hâli önbellekten gösterilir. Önbelleğe yalnız "kelam-kitap" iş parçacığı dokunur.

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace kelam {

// Grupta şu an paylaşılan bir kitap (G4).
struct GrupKitabi {
    QString kimlik;           // "u-" + 32 onaltılık hane
    QString baslik, yazar;
    QString bicim;            // epub | txt | pdf
    QString kapak;            // kapağın sha256'sı; kapaksızsa boş
    QString paylasan;         // paylaşanın yazdığı ad; yazmadıysa boş. Düz metindir.
    qint64 boyut = 0, paylasma = 0;
    bool bende = false;       // bu kullanıcı zaten sahibi
    bool benim = false;       // bu kullanıcı paylaşıyor
    QString kapakYolu;        // isteğe bağlı: inmiş kapağın yerel dosyası (yalnız ekran için; json'a girmez, sunucu vermez)
    QString paylasanMetni;    // isteğe bağlı: ekranda "X paylaştı" (KitapVekili doldurur; json'a girmez)

    // Geçersiz kimlik ya da başlıksız öğe → nullopt; öteki alanlar eksikse ya da geçersizse boş/0/false.
    static std::optional<GrupKitabi> coz(const QJsonObject& o);
    QJsonObject json() const;
    bool operator==(const GrupKitabi&) const = default;
};

struct GrupListesi {
    QString surum;            // sunucunun listeye verdiği damga (16 onaltılık hane); bilinmiyorsa boş
    QList<GrupKitabi> kitaplar;
    bool operator==(const GrupListesi&) const = default;
};

// Geçerli öğeler, sırasıyla; aynı kimlik yinelenirse ilki kalır (model kimlikle eşler).
QList<GrupKitabi> grupKitaplariCoz(const QJsonArray& dizi);

bool grupSurumuGecerli(const QString& surum);

// G5: paylaşanın grupta görünen adı, sunucunun yazacağı biçimde: NFC, denetim/biçim karaktersiz, tek boşluklu, en çok
// PAYLASIM_ADI_AZAMI karakter.
constexpr int PAYLASIM_ADI_AZAMI = 40;
QString paylasimAdi(const QString& ham);

// Ad alanı için: `yeni` (alanın düzenlenmiş metni, `onceki` bir önceki hâli) NFC'ye çevrilir; paylasimAdi'nin
// kesmeden önceki uzunluğu (sunucunun saydığı) sınırı aşıyorsa düzenlemenin yalnız sığan başı alınır, kesim karakter
// (grafem) sınırında olur, öncesi ve sonrası durur (sınırdayken yazılan reddedilir). imlec: girenin sonu (değişmediyse
// dokunulmaz, -1).
struct SigdirilmisAd {
    QString metin;
    int imlec = -1;
};
int paylasimAdiUzunlugu(const QString& ham);
SigdirilmisAd paylasimAdiSigdir(const QString& onceki, const QString& yeni);
// Aynı kural, sınırı ve uzunluk ölçüsü verilen bir alan için (başlık/yazar alanı da bunu kullanır).
SigdirilmisAd alanSigdir(const QString& onceki, const QString& yeni, int azami, int (*uzunluk)(const QString&));

// <veriKoku>/grup-kitaplari.json ve <veriKoku>/grup-kapaklari/<sha256>. Dosya yolu sunucudan gelen dizeyle kurulmaz:
// kimlik ve kapak adı önce desenle (tam eşleşme) doğrulanır. Hiçbiri fırlatmaz.
class GrupOnbellegi {
public:
    static constexpr qint64 LISTE_AZAMI = 4 * 1024 * 1024;
    static constexpr qint64 KAPAK_AZAMI = 16 * 1024 * 1024;

    explicit GrupOnbellegi(QString veriKoku);

    // hesap: listenin ait olduğu hesabın damgası (belirteç içermez). Dosya yoksa, bozuksa, LISTE_AZAMI'dan büyükse ya da
    // başka hesabınsa boş liste.
    GrupListesi oku(const QString& hesap = {}) const;
    bool yaz(const GrupListesi& liste, const QString& hesap = {}) const;
    // Kapağın yolu (dosya var olmayabilir); geçersiz özette boş.
    QString kapakYolu(const QString& sha) const;
    bool kapakVar(const QString& sha) const;
    // Baytlar özeti tutmuyorsa ya da KAPAK_AZAMI'dan büyükse yazılmaz.
    bool kapakYaz(const QString& sha, const QByteArray& bayt) const;
    // Listede kalmayan kapaklar silinir.
    void kapaklariBuda(const GrupListesi& liste) const;
    void sil() const;

private:
    QString dosya_, kapaklar_;
};

} // namespace kelam
