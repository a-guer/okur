#pragma once

// Herkul anlam dizini (Okur × Anytype Aşama 2, Görev 2; tasarım §6.3): külliyattaki anlamlı sözcüklerin katlanmış
// anahtarı → Herkul anlamları (yazılış başına kez) ve geçtiği bölümler. Kelime sayfasının "Herkul anlamları" bölümü
// ve kitap sayfalarındaki kelime bağlantıları buradan okur. Android eşi (anytype/cekirdek/HerkulAnlamlari.kt) aynı
// külliyattan aynı sonucu verir (ortak fikstür: anahtar sırasıyla `anahtar\tanlam\tsayi`, sonra `anahtar\tkitap:bolum`
// satırlarının SHA-256'sı).
//
// Tarama (Aşama 0 aracının tara() kuralı, Android M2-T2 ile aynı): her bölümün sayfalarındaki bloklar ve dipnotlar;
// parçanın `anlam`'ı boş değil ve `metin.trimmed()` boş değilse anahtar `katliAnahtar(metin)` (boşsa atlanır), anlam
// `anlam.trimmed()`. Tablo hücreleri taranmaz (parcalar'da değil). Okunamayan bölüm/kitap günlüğe yazılıp atlanır ve
// atlananBolum()'e sayılır.
//
// Sıralar: anlamlar sayı azalan, eşitlikte UTF-16 birim sırası (QString::operator<, Collator'sız); geçtiği bölümler
// kitap kimliği (UTF-16 birim sırası) sonra bölüm, tekil; anahtarlar UTF-16 birim sırası.
//
// Dosya (herkul-anlamlari-v1.bin, QSaveFile ile): "OKHA", biçim, parmak izi, gövde (QDataStream; kitap tablosu
// sıralı, kelime başına anlamlar ve kitap/bölüm sıraları), gövdenin SHA-1'i. Bozuk, kesik, eski biçimli ya da parmak
// izi tutmayan dosya yok sayılır (nullopt); sayılar sınırlıdır, okuma hatası ve bad_alloc dışarı sızmaz. Okumada kurmanın
// değişmezleri de denetlenir (kitap tablosu, anlamlar ve yerler katı sıralı, sayı > 0). Tarama kuralı ya da sıra değişirse
// BICIM_SURUMU artırılmalıdır (eski dosyalar böylece yok sayılır).
//
// Okunamayan bölüm atlanır ama dizin eksik sayılır (eksik()): kaydedilmez, depo hazır saymaz.
//
// Değişmez değerdir: kurulduktan sonra const yöntemleri her iş parçacığından çağrılabilir.

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>
#include <optional>

namespace kelam {

class Kulliyat;

struct AnlamSayisi {
    QString anlam;
    int sayi = 0;
    bool operator==(const AnlamSayisi&) const = default;
};

// kitap: Okur kitap kimliği (KitapBilgisi::kimlik, `okunan_bolum.bookId` ile aynı); bolum: bölüm sırası.
struct KitapBolumu {
    QString kitap;
    int bolum = 0;
    bool operator==(const KitapBolumu&) const = default;
};

class HerkulAnlamlari {
public:
    static constexpr quint32 BICIM_SURUMU = 1;

    // Külliyatın bütün kitaplarını (Kulliyat::kitaplar()) ya da yalnız verilen bölümleri tarar (çift ve bilinmeyen
    // kitap/bölüm yok sayılır). dur kurulursa bölüm arasında bırakılır → nullopt. Fırlatır: Kulliyat::kitaplar() gibi
    // (yalnız verilmemişse).
    static std::optional<HerkulAnlamlari> kur(const Kulliyat& kulliyat, const QList<KitapBolumu>* yalniz = nullptr,
                                              const std::atomic_bool* dur = nullptr);
    // Dosya yok, bozuk, eski biçimli ya da parmakIzi tutmuyorsa nullopt. Fırlatmaz.
    static std::optional<HerkulAnlamlari> yukle(const QString& dosya, const QByteArray& parmakIzi);
    // Üst dizini gerekirse açar; yazım atomiktir (QSaveFile). Fırlatmaz.
    bool kaydet(const QString& dosya, const QByteArray& parmakIzi) const;

    // katli: katliAnahtar ile katlanmış anahtar. Bilinmeyen anahtarda boş.
    QList<AnlamSayisi> anlamlar(const QString& katli) const;
    QList<KitapBolumu> gectigiBolumler(const QString& katli) const;
    QStringList anahtarlar() const;   // sıralı
    int kelimeSayisi() const { return int(kelimeler_.size()); }
    int parcaSayisi() const { return parca_; }
    // Okunamayan (atlanan) bölüm sayısı; kitabın bölüm listesi okunamadıysa kitap bir sayılır. Eksik dizin kaydedilmez
    // (kaydet false) ve depo onu hazır saymaz: yanlış/eksik anlam Anytype'a yazılmasın (Görev 2 denetimi I1).
    int atlananBolum() const { return atlanan_; }
    bool eksik() const { return atlanan_ > 0; }

private:
    struct Kelime {
        QList<AnlamSayisi> anlamlar;   // sıralı
        QList<quint32> yerler;         // (kitap sırası << BOLUM_BITI) | bölüm; sıralı, tekil
    };
    static constexpr int BOLUM_BITI = 20;
    static constexpr quint32 BOLUM_MASKESI = (1u << BOLUM_BITI) - 1;

    QStringList kitaplar_;   // sıralı kitap kimlikleri (yerler'in kitap sırası buna göre)
    QHash<QString, Kelime> kelimeler_;
    int parca_ = 0;
    int atlanan_ = 0;
};

} // namespace kelam
