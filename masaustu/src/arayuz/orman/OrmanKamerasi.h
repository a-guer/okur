#pragma once

// Ormanın kamerası ve ışığı. Kotlin: forest3d/ForestCamera (ForestRenderer.kt :742-850), ForestViewpoint.camera
// (ForestTextureView.kt :193-208), ForestRenderer.turned/lightMatrices ve ForestLighting. Kamera sahnenin bütün
// çerçeve modellerini (OrmanSahnesi::cerceve) görüşe sığdırır; ilk görünüşte görüşü en iyi dolduran yüzden
// (20°, 110°, 200°, 290°) bakar, güneş de o yüzle döner. Hesap Kotlin'in float sırasıyla (android.opengl.Matrix
// formülleri; trigonometri double) yapılır; kamera ekran içindir, altın fikstürle (kamera.json.qz) toleranslı
// karşılaştırılır.

#include "cekirdek/orman/SahneTurleri.h"

#include <QMatrix4x4>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QVector2D>
#include <QVector3D>

#include <optional>

namespace kelam::orman {

// Kotlin: ForestLighting. Renkler 0..1 doğrusal değil, ekran değeri (Compose Color.red …); güçler çarpılmamış.
struct OrmanIsigi {
    QVector3D gunesYonu;   // güneşe doğru, birim
    QVector3D gunes;       // #FFEAC7
    float gunesGucu;       // 0,95
    QVector3D gok;         // #D4E6FA
    QVector3D yer;         // #9CA676
    float ortamGucu;       // 0,8
    QVector3D golge;       // #9EA3E0: güneşin ulaşmadığı yerde gök ışığının çarpanı
    QVector3D ton;         // gündüz beyaz, gece #C9D2E8
    float ruzgar;          // 0,22: ağaç tepesinde model birimi salınım
};

// Kotlin: ForestLighting.normalised(-0.55f, 0.9f, 0.75f) (float).
QVector3D gunesYonuBirim();
// Kotlin: ForestLighting.Day ve Night (Night yalnız ton farklı).
extern const OrmanIsigi GUNDUZ_ISIGI;
extern const OrmanIsigi GECE_ISIGI;

// İzleyicinin sahnenin kendi çerçevesinden ne kadar oynattığı (Kotlin ForestViewpoint): [yaw] derece döndürme (en
// iyi yüzün üstüne), [egim] aşağı bakış derecesi (Kotlin 35 + pitch; 15..70'e kırpılır), [yakinlik] (2 = iki kat
// yakın; 0,8..6'ya kırpılır), [kaydirma] (x, z) model birimi. [tur] kamerayı değiştirmez (etkileşim içindir).
struct OrmanGorusu {
    enum Tur { Ada, Harita, Fidan };
    Tur tur = Ada;
    float yaw = 0;
    float egim = 35;
    float yakinlik = 1;
    QVector2D kaydirma;
};

struct KameraSonucu {
    QMatrix4x4 gorunumIzdusum;   // izdusum × gorunum (OpenGL kırpma uzayı; QRhi'de clipSpaceCorrMatrix ile çarpılır)
    QMatrix4x4 gunes;            // güneşin dik izdüşümü × bakışı (ForestRenderer.lightMatrices)
    QVector3D goz;
    float yakin = 0;
    float uzak = 0;
    QMatrix4x4 gorunum;
    QMatrix4x4 izdusum;
    QVector3D hedef;
    float uzaklik = 0;
    float yaw = 0;               // kameranın son yaw'ı (yüz + görüşün yaw'ı)
    float egim = 0;              // kırpılmış eğim
    float gorusAcisi = 28;       // dikey, derece
    float isikDonusu = 0;        // güneşin y çevresinde döndüğü derece (yüz − 45)
    float yuz = 45;              // görüşün yüzü (Kotlin ForestTextureView side = lightTurn + DESIGNED_YAW)
    QVector3D gunesYonu;         // isikDonusu kadar döndürülmüş güneş yönü
    float gunesYaricapi = 1;     // güneşin sahneyi tutan dik görüşünün yarı kenarı
};

// Sahnenin [enBoy] (en / boy) görüşteki kamerası ve güneşi. Modeller OrmanModelleri::yukle()'den (boyları ve
// erimleri); yüklenemezse modeller sıfır boyutlu sayılır.
// [sabitYuz] verilmezse yüz Kotlin'deki gibi görüşün eğimiyle seçilir (altın fikstür); verilirse o yüzden bakılır
// (masaüstü etkileşimi yüzü bir kez seçer: eğim ya da yaw sürüklenirken görüş ve güneş sıçramaz).
KameraSonucu kameraKur(const OrmanSahnesi& sahne, const OrmanGorusu& gorus, float enBoy,
                       std::optional<float> sabitYuz = std::nullopt);

// Ekran noktasının ([ndc]: OpenGL kırpma uzayı, x ve y −1..1, y yukarı) hedefin yüksekliğindeki yatay düzlemdeki
// karşılığı (gözden geçen ışının düzlemi kestiği yer); ışın düzleme inmiyorsa yok. Etkileşim içindir (float).
std::optional<QVector3D> zeminNoktasi(const KameraSonucu& kamera, QPointF ndc);
// Dünya noktasının ekrandaki yeri (OpenGL kırpma uzayı, x ve y −1..1, y yukarı).
QPointF ndcNoktasi(const KameraSonucu& kamera, const QVector3D& nokta);

// Ekrandaki yerleşim (masaüstü Orman Task 12; tuvalin çerçeve kuralı, task-10-report.md). Kamera değişmez; çizim
// izdüşümden sonra 2B bir ölçek + ötelemeyle (kırpma uzayında, derinlik aynı) yerleştirilir.
//
// modellerin [boyut] (G×Y piksel, y aşağı) görüntüdeki kutusu: her modelin 8 köşesi (x ± r, z ± r; y ∈ {y − 0,3,
// y + maxY·ölçek}; r = yarıçap·ölçek, kameraKur'un ölçüleri) kameranın görünüm×izdüşümüyle piksele. Model yoksa ya
// da köşe kameranın arkasındaysa yok.
std::optional<QRectF> konuKutusu(const KameraSonucu& kamera, const QList<ModelOrnegi>& modeller, QSizeF boyut);
// Kutuyu [hedef]e (piksel) tek ölçekle sığdırıp [carpan] kadar büyüten ve [merkez]i (piksel; çoğunlukla kutunun
// ortası) hedefin ortasına getiren kırpma uzayı dönüşümü: gorunumIzdusum' = yerlesim × gorunumIzdusum.
QMatrix4x4 yerlesimMatrisi(const QRectF& kutu, QPointF merkez, const QRectF& hedef, qreal carpan, QSizeF boyut);

} // namespace kelam::orman
