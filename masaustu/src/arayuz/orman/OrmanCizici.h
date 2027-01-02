#pragma once

// Ormanın QRhi çizicisi. Kotlin: forest3d/ForestRenderer (geçişler :221-270, örnekler :437-465, gölgelendiriciler
// :550-728). KayKit modelleri kendi dokularıyla, yumuşak gölgeli bir güneş (gölge haritası) ve gök ışığıyla; ağaçlar
// ve bitkiler köşe gölgelendiricisinde sallanır. Her model bütün yerleri için karede bir kez çizilir (örnekleme).
//
// Geçişler (her karede):
//   1. Güneşin görüşü: 2048² derinlik dokusu (D24; yoksa D32F, D16), yalnız derinlik, yüz ayıklama yok, derinlik
//      sapması (eğim 2, birim 4). Sallanan Grass_* öbekleri gölge atmaz (sahnenin üçgenlerinin yarısı).
//   2. Renk: öğenin hedefi (4× MSAA), saydam temizlenir, geri yüzler ayıklanır; örnekler, en sonda zemin kapakları
//      (kapaklar güneşin görüşünde yok: zaten oradaki üst yüzlerin kılı kadar üstünde).
// Doku doğrusal süzülür, mipmap yok; gölge dokusu karşılaştırmalı (LessOrEqual) doğrusal örnekleyiciyle okunur; çöl
// maskesi en yakın süzmeyle, gölgelendirici kendisi karıştırır. Kırpma uzayı: matrisler OpenGL'inkidir,
// QRhi::clipSpaceCorrMatrix() çarpılır; gölge dokusunun v'si arka uca göre (isYUpInFramebuffer) çevrilir.
//
// Köşeler: OrmanModelleri'nin 20 baytlık köşeleri (f32 konum, i8 normal, u16 uv) yüklenirken 32 bayta açılır (f32
// konum, normal, uv): QRhi'nin köşe biçimlerinde işaretli normalleştirilmiş bayt yok. Dönüşüm GL'inkidir: normal
// max(c / 127, -1), uv c / 65535.

#include "arayuz/orman/OrmanKamerasi.h"
#include "cekirdek/orman/OrmanModelleri.h"
#include "cekirdek/orman/SahneTurleri.h"

#include <QByteArray>
#include <QList>
#include <QQuickRhiItemRenderer>
#include <QSize>
#include <QVector4D>

#include <atomic>
#include <memory>
#include <optional>

class QRhi;
class QRhiBuffer;
class QRhiGraphicsPipeline;
class QRhiRenderPassDescriptor;
class QRhiResourceUpdateBatch;
class QRhiSampler;
class QRhiShaderResourceBindings;
class QRhiTexture;
class QRhiTextureRenderTarget;

namespace kelam::orman {

// Kotlin ForestRenderer sabitleri.
inline constexpr int GOLGE_BOYU = 2048;              // SHADOW_SIZE
inline constexpr float GOLGE_YUMUSAKLIGI = 0.16f;    // SHADOW_SOFTNESS
inline constexpr float GOLGE_EGIM_SAPMASI = 2.0f;    // SHADOW_OFFSET_FACTOR
inline constexpr int GOLGE_BIRIM_SAPMASI = 4;        // SHADOW_OFFSET_UNITS
inline constexpr float GOLGE_KALDIRMA_TEKSEL = 1.5f; // SHADOW_LIFT_TEXELS
inline constexpr int ORNEK_BAYTI = 60;               // INSTANCE_BYTES: iPlace, iTurn, iSway (4'er), iDry (3) float
inline constexpr int CIZIM_KOSE_BAYTI = 32;          // f32 konum 3, normal 3, uv 2

// Kotlin ForestRenderer.Batch: bir modelin [ilk]'ten [sayi] örneği, hepsi gölge atar ya da hiçbiri.
struct TopluCizim {
    const OrmanModeli* model = nullptr;
    quint32 ilk = 0;
    quint32 sayi = 0;
    bool golgeAtar = false;
};

// Kotlin ForestRenderer.Instances: sahnenin örnekleri ORNEK_BAYTI'şar (makinenin bayt sırası), model ve gölge atma
// başına bir toplu çizim, ilk göründükleri sırayla. Pakette olmayan modeller atlanır.
struct OrnekVerisi {
    QByteArray veri;
    QList<TopluCizim> toplular;
};
OrnekVerisi ornekleriPaketle(const OrmanSahnesi& sahne, const OrmanModelleri& modeller);

// Kotlin ForestRenderer.castsShadow: sallanan çimen öbekleri (Grass_*) gölge atmaz.
bool golgeAtar(const ModelOrnegi& m);

// Kotlin ForestRenderer.Caps: kapakların köşeleri (CIZIM_KOSE_BAYTI), indeksleri (kendi köşelerine), kapak başına bir
// örnek (ORNEK_BAYTI) ve çizim (ilk indeks, indeks sayısı). Pakette Hill_4x4x2 yoksa ya da kapak yoksa boş.
struct KapakCizimi {
    quint32 ilkIndeks = 0;
    quint32 indeksSayisi = 0;
};
struct KapakVerisi {
    QByteArray koseler;
    QList<quint32> indeksler;
    QByteArray ornekler;
    QList<KapakCizimi> cizimler;
};
KapakVerisi kapaklariPaketle(const OrmanSahnesi& sahne, const OrmanModelleri& modeller);

// OrmanModelleri köşeleri (KOSE_BAYTI) → çizimin köşeleri (CIZIM_KOSE_BAYTI).
QByteArray cizimKoseleri(const QByteArray& koseler);

// Kotlin ForestRenderer.shadowSpread / shadowLift: güneş görüşünün yarı kenarı [yaricap] için PCF diskinin gölge
// dokusundaki yarıçapı ve gölgenin yüzeyden ne kadar uzakta okunduğu (model birimi).
float golgeYayilimi(float yaricap);
float golgeKaldirmasi(float yaricap);

// Kotlin ForestRenderer: QQuickRhiItemRenderer olarak. Yalnız Qt Quick'in çizim iş parçacığında yaşar.
class OrmanCizici : public QQuickRhiItemRenderer {
public:
    OrmanCizici();
    ~OrmanCizici() override;

    // Yalnız sınamalar için: true iken kalıcı kaynakların kurulumu başarısız sayılır (QRhi varken kaynak hatası yolu).
    static inline std::atomic<bool> kaynakHatasiDenemesi{false};

protected:
    void initialize(QRhiCommandBuffer* cb) override;
    void synchronize(QQuickRhiItem* oge) override;
    void render(QRhiCommandBuffer* cb) override;

private:
    void birak();
    bool kalicilariKur(QRhiResourceUpdateBatch* guncelleme);
    bool golgeHattiKur();
    bool anaHatKur();
    bool sahneyiYukle(QRhiResourceUpdateBatch* guncelleme);
    void birimleriYaz(QRhiResourceUpdateBatch* guncelleme, QSize boyut);
    void toplulariCiz(QRhiCommandBuffer* cb, const QList<TopluCizim>& toplular);

    struct Kaynaklar;
    std::unique_ptr<Kaynaklar> k_;
    QRhi* rhi_ = nullptr;
    bool hata_ = false;
    bool msaaYok_ = false;
    // Öğeye en son bildirilen hata durumu (yalnız değişince bildirilir; yeni çizici ilk karede bildirir).
    std::optional<bool> bildirilenHata_;

    // Öğeden (synchronize).
    std::shared_ptr<const OrmanSahnesi> sahne_;
    OrmanGorusu gorus_;
    std::optional<float> sabitYuz_;   // öğenin seçtiği yüz (yoksa Kotlin seçimi)
    QMatrix4x4 yerlesim_;              // öğenin 2B yerleşimi (OrmanOgesi::yerlesim)
    bool gece_ = false;
    float zaman_ = 0;

    // Yüklü sahne ve kamerası.
    std::shared_ptr<const OrmanSahnesi> yukluSahne_;
    std::shared_ptr<const OrmanModelleri> modeller_;
    QList<TopluCizim> toplular_;
    QList<TopluCizim> golgeToplulari_;
    QList<KapakCizimi> kapakCizimleri_;
    QVector4D kuruSinirlari_;
    std::optional<KameraSonucu> kamera_;
    const OrmanSahnesi* kameraSahnesi_ = nullptr;
    QSize kameraBoyutu_;
    OrmanGorusu kameraGorusu_;
    std::optional<float> kameraYuzu_;
};

} // namespace kelam::orman
