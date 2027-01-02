#pragma once

// Kotlin: forest3d/KayKitModels.kt. KayKit Forest Nature Pack modelleri (CC0, Kay Lousberg;
// tools/forest/pack_kaykit.py'nin KKF1 paketleri): models.bin ile hills.bin tek köşe ve tek 32 bit indeks tamponunda
// birleşir, her model ikisinin birer aralığıdır. Dosyalar Android'le ortak (forest-art/src/main/assets/kaykit, kopya
// yok) ve :/orman/ altına gömülür. Kayan nokta hesabı yok (yalnız okuma): kelamcekirdek'tedir (QImage için Qt Gui).

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QList>
#include <QString>
#include <QVector2D>

#include <array>
#include <memory>

namespace kelam::orman {

// Kotlin: KayKitModels.Model
struct OrmanModeli {
    QString ad;
    quint32 ilkKose;       // birleşik köşe tamponunda ilk köşesi
    quint32 koseSayisi;
    quint32 ilkIndeks;     // birleşik indeks tamponunda ilk indeksi (Kotlin indexOffset / 4)
    quint32 indeksSayisi;
    float minX, minY, minZ, maxX, maxY, maxZ;   // paket başlığındaki sınırlar
    float yaricap;         // dik eksenden en uzak erim: max(-minX, maxX, -minZ, maxZ)
    std::array<QVector2D, 8> renkKaydirma;      // renk 1..8 için dokuda (du, dv) kaydırması ([renk - 1])
};

class OrmanModelleri {
public:
    // Köşe: f32 x y z, i8 normal x y z + 0 dolgu, u16 normalleştirilmiş u v; makinenin bayt sırasında.
    static constexpr int KOSE_BAYTI = 20;

    // :/orman/models.bin ve :/orman/hills.bin, ilk çağrıda bir kez okunur; sonraki çağrılar aynı nesneyi verir.
    // Okunamazsa (gömülü kaynak bozuk) uyarı yazılır ve hep boş işaretçi döner.
    static std::shared_ptr<const OrmanModelleri> yukle();
    // Kotlin: read. KKF1 paketlerini sırayla birleştirir; bozuk paket ya da paketler arası yinelenen ad → boş işaretçi
    // ve *hata (verilmişse) Türkçe açıklama.
    static std::shared_ptr<const OrmanModelleri> oku(const QList<QByteArray>& paketler, QString* hata = nullptr);

    // Adıyla model; yoksa nullptr.
    const OrmanModeli* bul(const QString& ad) const;
    // Bütün modellerin köşeleri (KOSE_BAYTI bayt/köşe), paket ve dosya sırasıyla.
    const QByteArray& koseler() const { return koseler_; }
    // Bütün modellerin üçgen indeksleri; her biri birleşik köşe tamponunun başından sayar.
    const QList<quint32>& indeksler() const { return indeksler_; }
    int modelSayisi() const { return int(modeller_.size()); }

private:
    OrmanModelleri() = default;

    QList<OrmanModeli> modeller_;
    QHash<QString, qsizetype> adlar_;
    QByteArray koseler_;
    QList<quint32> indeksler_;
};

// Kotlin: KayKitModels.texture. Paketin tek dokusu (her modelin renklerini aldığı geçişler paleti), :/orman/
// forest_texture.png, RGBA8888; bir kez okunur. Okunamazsa boş görüntü.
QImage ormanDokusu();

} // namespace kelam::orman
