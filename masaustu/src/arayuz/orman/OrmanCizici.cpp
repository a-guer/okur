#include "arayuz/orman/OrmanCizici.h"

#include "arayuz/orman/OrmanOgesi.h"
#include "cekirdek/orman/Fdlibm.h"

#include <QFile>
#include <QHash>
#include <QLoggingCategory>
#include <QPair>
#include <rhi/qrhi.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>

namespace kelam::orman {

namespace {

Q_LOGGING_CATEGORY(lcOrmanCizici, "kelam.orman.cizici")

// Kotlin ForestRenderer sabitleri (kapaklar ve çöl).
constexpr auto KAPAK_MODELI = "Hill_4x4x2";      // CAP_MODEL
constexpr float KAPAK_U = 0.0355f;               // CAP_U
constexpr float KAPAK_KENAR_V = 0.0582f;         // CAP_RIM_V
constexpr float KAPAK_ICI_V = 0.0894f;           // CAP_INSIDE_V
constexpr float KAPAK_DERINLIGI = 2.0f;          // CAP_DEPTH
constexpr int COL_RENGI = 5;                     // nature/Biome.kt DESERT_COLOUR
constexpr int ORNEK_FLOAT = ORNEK_BAYTI / 4;

// Birim blokları (std140; golgelendiriciler/orman.vert ve golge.vert ile aynı düzen).
constexpr quint32 ANA_BIRIM_BAYTI = 256;
constexpr quint32 GOLGE_BIRIM_BAYTI = 80;

// Kotlin KayKitModels.Model.shiftU/shiftV ([renk] 1..8; dışındaysa en yakın renk: Kotlin'de dizi dışı okumadır).
QVector2D kaydirma(const OrmanModeli& m, int renk)
{
    return m.renkKaydirma[size_t(std::clamp(renk, 1, 8) - 1)];
}

void floatlariYaz(char* hedef, qsizetype bayt, std::initializer_list<float> degerler)
{
    std::memcpy(hedef + bayt, std::data(degerler), degerler.size() * sizeof(float));
}

void floatlariYaz(QByteArray& hedef, qsizetype bayt, std::initializer_list<float> degerler)
{
    floatlariYaz(hedef.data(), bayt, degerler);
}

QShader golgelendirici(const QString& ad)
{
    QFile f(QStringLiteral(":/orman/") + ad + QStringLiteral(".qsb"));
    if (!f.open(QIODevice::ReadOnly)) {
        qCWarning(lcOrmanCizici) << "Gölgelendirici okunamadı:" << f.fileName();
        return {};
    }
    return QShader::fromSerialized(f.readAll());
}

QRhiVertexInputLayout koseDuzeni()
{
    QRhiVertexInputLayout d;
    d.setBindings({{CIZIM_KOSE_BAYTI}, {ORNEK_BAYTI, QRhiVertexInputBinding::PerInstance}});
    d.setAttributes({
        {0, 0, QRhiVertexInputAttribute::Float3, 0},    // aPosition
        {0, 1, QRhiVertexInputAttribute::Float3, 12},   // aNormal
        {0, 2, QRhiVertexInputAttribute::Float2, 24},   // aUv
        {1, 3, QRhiVertexInputAttribute::Float4, 0},    // iPlace
        {1, 4, QRhiVertexInputAttribute::Float4, 16},   // iTurn
        {1, 5, QRhiVertexInputAttribute::Float4, 32},   // iSway
        {1, 6, QRhiVertexInputAttribute::Float3, 48},   // iDry
    });
    return d;
}

} // namespace

bool golgeAtar(const ModelOrnegi& m)
{
    return !(m.salinim == Salinim::Bitki && m.model.startsWith(QLatin1String("Grass_")));
}

OrnekVerisi ornekleriPaketle(const OrmanSahnesi& sahne, const OrmanModelleri& modeller)
{
    // Kotlin: filter { it.model in models }.groupBy { it.model to castsShadow(it) } (ilk görünüş sırası).
    struct Grup {
        const OrmanModeli* model;
        bool golge;
        QList<const ModelOrnegi*> yerler;
    };
    QList<Grup> gruplar;
    QHash<QPair<QString, bool>, qsizetype> sira;
    qsizetype toplam = 0;
    for (const ModelOrnegi& m : sahne.ornekler) {
        const OrmanModeli* model = modeller.bul(m.model);
        if (!model)
            continue;
        const QPair<QString, bool> anahtar(m.model, golgeAtar(m));
        auto it = sira.constFind(anahtar);
        if (it == sira.cend()) {
            it = sira.insert(anahtar, gruplar.size());
            gruplar.append({model, anahtar.second, {}});
        }
        gruplar[*it].yerler.append(&m);
        ++toplam;
    }
    OrnekVerisi v;
    v.veri = QByteArray(toplam * ORNEK_BAYTI, Qt::Uninitialized);
    quint32 ilk = 0;
    for (const Grup& g : gruplar) {
        const OrmanModeli& model = *g.model;
        const QVector2D renkYok(0.0f, 0.0f);
        for (qsizetype i = 0; i < g.yerler.size(); ++i) {
            const ModelOrnegi& m = *g.yerler[i];
            // Kotlin putInstance: cos/sin(Float) = Math.cos/sin(double) → float.
            const float guc = m.salinim == Salinim::Yok ? 0.0f : m.salinim == Salinim::Agac ? 1.0f : 0.35f;
            const QVector2D renk = kaydirma(model, m.renk);
            const QVector2D col = m.zemin ? kaydirma(model, COL_RENGI) : renkYok;
            floatlariYaz(v.veri, (qsizetype(ilk) + i) * ORNEK_BAYTI,
                         {m.x, m.y, m.z, m.olcek,
                          float(fdlibm::cos(double(m.yaw))), float(fdlibm::sin(double(m.yaw))), renk.x(), renk.y(),
                          guc, m.faz, model.maxY, model.minY,
                          col.x(), col.y(), m.zemin ? 1.0f : 0.0f});
        }
        v.toplular.append({g.model, ilk, quint32(g.yerler.size()), g.golge});
        ilk += quint32(g.yerler.size());
    }
    return v;
}

KapakVerisi kapaklariPaketle(const OrmanSahnesi& sahne, const OrmanModelleri& modeller)
{
    KapakVerisi v;
    const OrmanModeli* model = modeller.bul(QLatin1String(KAPAK_MODELI));
    if (!model || sahne.kapaklar.isEmpty())
        return v;
    qsizetype koseSayisi = 0;
    qsizetype indeksSayisi = 0;
    for (const ZeminKapagi& k : sahne.kapaklar) {
        koseSayisi += k.iceride.size();
        indeksSayisi += k.indeksler.size();
    }
    v.koseler = QByteArray(koseSayisi * CIZIM_KOSE_BAYTI, Qt::Uninitialized);
    v.indeksler.reserve(indeksSayisi);
    v.ornekler = QByteArray(sahne.kapaklar.size() * ORNEK_BAYTI, Qt::Uninitialized);
    // Kotlin'in u16 kodlaması ve GL'in normalleştirmesi: (x · 65535 + 0,5) tamsayıya, sonra / 65535.
    const auto normal16 = [](float x) { return float(quint16(int(x * 65535.0f + 0.5f))) / 65535.0f; };
    const QVector2D col = kaydirma(*model, COL_RENGI);
    quint32 ilk = 0;
    for (qsizetype n = 0; n < sahne.kapaklar.size(); ++n) {
        const ZeminKapagi& kapak = sahne.kapaklar[n];
        for (qsizetype i = 0; i < kapak.iceride.size(); ++i) {
            const float vy = KAPAK_KENAR_V + (KAPAK_ICI_V - KAPAK_KENAR_V) * kapak.iceride[i];
            floatlariYaz(v.koseler, (qsizetype(ilk) + i) * CIZIM_KOSE_BAYTI,
                         {kapak.konumlar[i * 3], kapak.konumlar[i * 3 + 1], kapak.konumlar[i * 3 + 2],
                          0.0f, 1.0f, 0.0f,   // Kotlin: bayt (0, 127, 0) → 127 / 127
                          normal16(KAPAK_U), normal16(vy)});
        }
        const quint32 ilkIndeks = quint32(v.indeksler.size());
        for (const quint32 i : kapak.indeksler)
            v.indeksler.append(i + ilk);
        v.cizimler.append({ilkIndeks, quint32(kapak.indeksler.size())});
        // Yerinde: kaydırma, dönüş, salınım yok; tepesi seviyesinin tepesinde.
        const float y = kapak.konumlar[1];
        const QVector2D renk = kaydirma(*model, kapak.renk);
        floatlariYaz(v.ornekler, n * ORNEK_BAYTI,
                     {0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, renk.x(), renk.y(), 0.0f, 0.0f, y, y - KAPAK_DERINLIGI,
                      col.x(), col.y(), 1.0f});
        ilk += quint32(kapak.iceride.size());
    }
    return v;
}

QByteArray cizimKoseleri(const QByteArray& koseler)
{
    const qsizetype sayi = koseler.size() / OrmanModelleri::KOSE_BAYTI;
    QByteArray cikti(sayi * CIZIM_KOSE_BAYTI, Qt::Uninitialized);
    for (qsizetype i = 0; i < sayi; ++i) {
        const char* k = koseler.constData() + i * OrmanModelleri::KOSE_BAYTI;
        float konum[3];
        std::memcpy(konum, k, sizeof konum);
        quint16 uv[2];
        std::memcpy(uv, k + 16, sizeof uv);
        // GL_BYTE normalleştirilmiş (ES 3.0): max(c / 127, -1); GL_UNSIGNED_SHORT: c / 65535.
        const auto normal = [&](int j) { return std::max(float(static_cast<qint8>(k[12 + j])) / 127.0f, -1.0f); };
        floatlariYaz(cikti, i * CIZIM_KOSE_BAYTI,
                     {konum[0], konum[1], konum[2], normal(0), normal(1), normal(2), float(uv[0]) / 65535.0f,
                      float(uv[1]) / 65535.0f});
    }
    return cikti;
}

float golgeYayilimi(float yaricap)
{
    return GOLGE_YUMUSAKLIGI / (2.0f * yaricap);
}

float golgeKaldirmasi(float yaricap)
{
    return GOLGE_KALDIRMA_TEKSEL * 2.0f * yaricap / float(GOLGE_BOYU) + GOLGE_YUMUSAKLIGI * 0.5f;
}

// --- Çizici --------------------------------------------------------------------------------------------------------

struct OrmanCizici::Kaynaklar {
    // QRhi kaldıkça (modeller, doku, gölge haritası, hatlar).
    std::unique_ptr<QRhiBuffer> koseler, indeksler;
    std::unique_ptr<QRhiTexture> doku, golgeDokusu, maske;
    std::unique_ptr<QRhiSampler> dokuOrnekleyici, golgeOrnekleyici, maskeOrnekleyici;
    std::unique_ptr<QRhiTextureRenderTarget> golgeHedefi;
    std::unique_ptr<QRhiRenderPassDescriptor> golgeGecisi;
    std::unique_ptr<QRhiBuffer> anaBirim, golgeBirim;
    std::unique_ptr<QRhiShaderResourceBindings> anaBag, golgeBag;
    std::unique_ptr<QRhiGraphicsPipeline> golgeHatti, anaHat;
    QRhiRenderPassDescriptor* anaHatGecisi = nullptr;
    int anaHatOrnekSayisi = 0;
    QShader anaKose, anaParca, golgeKose, golgeParca;
    // Sahne kaldıkça.
    std::unique_ptr<QRhiBuffer> ornekler, kapakKoseleri, kapakIndeksleri, kapakOrnekleri;
    // Maske dokusundaki maske (maskesiz sahnede boş teksel: nullopt); baytları sahneyle paylaşılır (QByteArray).
    bool maskeYuklu = false;
    std::optional<KurulukMaskesiVerisi> yukluMaske;
};

OrmanCizici::OrmanCizici() = default;

OrmanCizici::~OrmanCizici() = default;

void OrmanCizici::birak()
{
    k_.reset();
    yukluSahne_.reset();
    toplular_.clear();
    golgeToplulari_.clear();
    kapakCizimleri_.clear();
}

void OrmanCizici::synchronize(QQuickRhiItem* oge)
{
    auto* o = static_cast<OrmanOgesi*>(oge);
    sahne_ = o->paylasilanSahne();
    gorus_ = o->gorus();
    gece_ = o->gece();
    zaman_ = o->zaman();
    if (bildirilenHata_ != hata_) {
        bildirilenHata_ = hata_;
        o->ciziciDurumu(!hata_);
    }
    sabitYuz_ = o->sabitYuz();
    yerlesim_ = o->yerlesim();
    // 4× MSAA desteklenmiyorsa 1 (yeni örnek sayısıyla initialize yeniden çağrılır).
    if (msaaYok_ && o->sampleCount() > 1)
        o->setSampleCount(1);
}

bool OrmanCizici::kalicilariKur(QRhiResourceUpdateBatch* guncelleme)
{
    QRhi* r = rhi();
    k_ = std::make_unique<Kaynaklar>();
    if (kaynakHatasiDenemesi.load())
        return false;
    modeller_ = OrmanModelleri::yukle();
    const QImage dokuGoruntusu = ormanDokusu();
    if (!modeller_ || dokuGoruntusu.isNull()) {
        qCWarning(lcOrmanCizici) << "Orman modelleri ya da dokusu yüklenemedi";
        return false;
    }
    k_->anaKose = golgelendirici(QStringLiteral("orman.vert"));
    k_->anaParca = golgelendirici(QStringLiteral("orman.frag"));
    k_->golgeKose = golgelendirici(QStringLiteral("golge.vert"));
    k_->golgeParca = golgelendirici(QStringLiteral("golge.frag"));
    if (!k_->anaKose.isValid() || !k_->anaParca.isValid() || !k_->golgeKose.isValid() || !k_->golgeParca.isValid())
        return false;

    const QByteArray koseler = cizimKoseleri(modeller_->koseler());
    const QList<quint32>& indeksler = modeller_->indeksler();
    k_->koseler.reset(r->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, quint32(koseler.size())));
    k_->indeksler.reset(r->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::IndexBuffer,
                                     quint32(indeksler.size() * sizeof(quint32))));
    if (!k_->koseler->create() || !k_->indeksler->create())
        return false;
    guncelleme->uploadStaticBuffer(k_->koseler.get(), koseler.constData());
    guncelleme->uploadStaticBuffer(k_->indeksler.get(), indeksler.constData());

    // Geçişlerin paleti: düz doğrusal süzme, bir rengi ötekine karıştıracak mipmap yok.
    k_->doku.reset(r->newTexture(QRhiTexture::RGBA8, dokuGoruntusu.size()));
    k_->dokuOrnekleyici.reset(r->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
                                            QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    if (!k_->doku->create() || !k_->dokuOrnekleyici->create())
        return false;
    guncelleme->uploadTexture(k_->doku.get(), dokuGoruntusu.convertToFormat(QImage::Format_RGBA8888));

    // Güneşin derinlik haritası: 24 bit (Kotlin GL_DEPTH_COMPONENT24); yoksa 32 bit kayan, en son 16 bit.
    // macOS'ta önce 32 bit: Qt'nin Metal'i D24'ü bazı Intel Mac'lerde stencil'li biçime çevirir, çizim hattıyla geçiş uyuşmaz
    // (qrhimetal.mm). Apple Silicon'da D24 zaten 32 bite düşer.
#ifdef Q_OS_MACOS
    const QRhiTexture::Format adaylar[] = {QRhiTexture::D32F, QRhiTexture::D16};
#else
    const QRhiTexture::Format adaylar[] = {QRhiTexture::D24, QRhiTexture::D32F, QRhiTexture::D16};
#endif
    QRhiTexture::Format derinlik = adaylar[0];
    for (const QRhiTexture::Format f : adaylar)
        if (r->isTextureFormatSupported(f, QRhiTexture::RenderTarget)) {
            derinlik = f;
            break;
        }
    k_->golgeDokusu.reset(r->newTexture(derinlik, QSize(GOLGE_BOYU, GOLGE_BOYU), 1, QRhiTexture::RenderTarget));
    if (!k_->golgeDokusu->create())
        return false;
    k_->golgeOrnekleyici.reset(r->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
                                             QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    k_->golgeOrnekleyici->setTextureCompareOp(QRhiSampler::LessOrEqual);
    if (!k_->golgeOrnekleyici->create())
        return false;
    QRhiTextureRenderTargetDescription hedef;
    hedef.setDepthTexture(k_->golgeDokusu.get());
    k_->golgeHedefi.reset(r->newTextureRenderTarget(hedef));
    k_->golgeGecisi.reset(k_->golgeHedefi->newCompatibleRenderPassDescriptor());
    k_->golgeHedefi->setRenderPassDescriptor(k_->golgeGecisi.get());
    if (!k_->golgeHedefi->create())
        return false;

    // Çöl maskesi doku doku okunur (texelFetch), karıştırma gölgelendiricide: en yakın süzme hiçbir seviyenin
    // ortalanmadığını söyler. Doku sahneyle yüklenir.
    k_->maskeOrnekleyici.reset(r->newSampler(QRhiSampler::Nearest, QRhiSampler::Nearest, QRhiSampler::None,
                                             QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    if (!k_->maskeOrnekleyici->create())
        return false;

    k_->anaBirim.reset(r->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, ANA_BIRIM_BAYTI));
    k_->golgeBirim.reset(r->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, GOLGE_BIRIM_BAYTI));
    if (!k_->anaBirim->create() || !k_->golgeBirim->create())
        return false;
    k_->golgeBag.reset(r->newShaderResourceBindings());
    k_->golgeBag->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage,
                                                                        k_->golgeBirim.get())});
    if (!k_->golgeBag->create())
        return false;
    return golgeHattiKur();
}

bool OrmanCizici::golgeHattiKur()
{
    // Güneşin görüşü: yalnız derinlik, her yüzün iki yanı, gölge lekesine karşı geriye itilmiş.
    k_->golgeHatti.reset(rhi()->newGraphicsPipeline());
    QRhiGraphicsPipeline* h = k_->golgeHatti.get();
    h->setShaderStages({{QRhiShaderStage::Vertex, k_->golgeKose}, {QRhiShaderStage::Fragment, k_->golgeParca}});
    h->setVertexInputLayout(koseDuzeni());
    h->setShaderResourceBindings(k_->golgeBag.get());
    h->setRenderPassDescriptor(k_->golgeGecisi.get());
    h->setCullMode(QRhiGraphicsPipeline::None);
    h->setDepthTest(true);
    h->setDepthWrite(true);
    h->setDepthOp(QRhiGraphicsPipeline::LessOrEqual);
    h->setSlopeScaledDepthBias(GOLGE_EGIM_SAPMASI);
    h->setDepthBias(GOLGE_BIRIM_SAPMASI);
    return h->create();
}

bool OrmanCizici::anaHatKur()
{
    QRhiRenderTarget* rt = renderTarget();
    k_->anaHat.reset(rhi()->newGraphicsPipeline());
    QRhiGraphicsPipeline* h = k_->anaHat.get();
    h->setShaderStages({{QRhiShaderStage::Vertex, k_->anaKose}, {QRhiShaderStage::Fragment, k_->anaParca}});
    h->setVertexInputLayout(koseDuzeni());
    h->setShaderResourceBindings(k_->anaBag.get());
    h->setRenderPassDescriptor(rt->renderPassDescriptor());
    h->setSampleCount(rt->sampleCount());
    h->setCullMode(QRhiGraphicsPipeline::Back);
    h->setDepthTest(true);
    h->setDepthWrite(true);
    h->setDepthOp(QRhiGraphicsPipeline::LessOrEqual);
    k_->anaHatGecisi = rt->renderPassDescriptor();
    k_->anaHatOrnekSayisi = rt->sampleCount();
    return h->create();
}

void OrmanCizici::initialize(QRhiCommandBuffer* cb)
{
    if (rhi() != rhi_) {
        birak();
        rhi_ = rhi();
        hata_ = false;
        msaaYok_ = !rhi_->supportedSampleCounts().contains(4);
    }
    if (hata_)
        return;
    if (!k_) {
        QRhiResourceUpdateBatch* guncelleme = rhi_->nextResourceUpdateBatch();
        if (!kalicilariKur(guncelleme)) {
            qCWarning(lcOrmanCizici) << "Orman çizicisinin kaynakları kurulamadı";
            guncelleme->release();
            birak();
            hata_ = true;
            update();   // bir kare daha: synchronize hatayı öğeye bildirsin
            return;
        }
        cb->resourceUpdate(guncelleme);
    }
    QRhiRenderTarget* rt = renderTarget();
    if (k_->anaBag && (k_->anaHatGecisi != rt->renderPassDescriptor() || k_->anaHatOrnekSayisi != rt->sampleCount())) {
        if (!anaHatKur()) {
            qCWarning(lcOrmanCizici) << "Orman çizicisinin hattı kurulamadı";
            birak();
            hata_ = true;
            update();
        }
    }
}

bool OrmanCizici::sahneyiYukle(QRhiResourceUpdateBatch* guncelleme)
{
    QRhi* r = rhi();
    yukluSahne_ = sahne_;
    const OrmanSahnesi& sahne = *sahne_;
    const OrnekVerisi ornek = ornekleriPaketle(sahne, *modeller_);
    toplular_ = ornek.toplular;
    golgeToplulari_.clear();
    for (const TopluCizim& t : toplular_)
        if (t.golgeAtar)
            golgeToplulari_.append(t);
    const auto tampon = [&](std::unique_ptr<QRhiBuffer>& b, QRhiBuffer::UsageFlags kullanim, const QByteArray& veri) {
        // Boş sahnede de geçerli bir tampon (sıfır boyutlu tampon kurulamaz).
        b.reset(r->newBuffer(QRhiBuffer::Immutable, kullanim, quint32(std::max<qsizetype>(veri.size(), 4))));
        if (!b->create())
            return false;
        if (!veri.isEmpty())
            guncelleme->uploadStaticBuffer(b.get(), 0, quint32(veri.size()), veri.constData());
        return true;
    };
    if (!tampon(k_->ornekler, QRhiBuffer::VertexBuffer, ornek.veri))
        return false;
    const KapakVerisi kapak = kapaklariPaketle(sahne, *modeller_);
    kapakCizimleri_ = kapak.cizimler;
    const QByteArray kapakIndeksleri(reinterpret_cast<const char*>(kapak.indeksler.constData()),
                                     kapak.indeksler.size() * qsizetype(sizeof(quint32)));
    if (!tampon(k_->kapakKoseleri, QRhiBuffer::VertexBuffer, kapak.koseler) ||
        !tampon(k_->kapakIndeksleri, QRhiBuffer::IndexBuffer, kapakIndeksleri) ||
        !tampon(k_->kapakOrnekleri, QRhiBuffer::VertexBuffer, kapak.ornekler))
        return false;

    // Aynı ormanın sahneleri aynı maskeyi taşır; yalnız başka bir maske gelince yeniden yüklenir.
    const KurulukMaskesiVerisi* maske = sahne.maske ? &*sahne.maske : nullptr;
    const auto ayniMaske = [&](const std::optional<KurulukMaskesiVerisi>& onceki) {
        if (!onceki || !maske)
            return !onceki && !maske;
        return onceki->en == maske->en && onceki->boy == maske->boy && onceki->minX == maske->minX &&
               onceki->minZ == maske->minZ && onceki->maxX == maske->maxX && onceki->maxZ == maske->maxZ &&
               onceki->kum == maske->kum && onceki->seviyeler == maske->seviyeler;
    };
    if (!k_->maskeYuklu || !ayniMaske(k_->yukluMaske)) {
        // Maskesiz sahne: her seviyeden sıfır kumlu tek teksel (Kotlin DryMask.NONE).
        const int en = maske ? maske->en : 1;
        const int boy = maske ? maske->boy : 1;
        QByteArray teksel(qsizetype(en) * boy * 4, '\0');
        for (qsizetype t = 0; t < qsizetype(en) * boy; ++t) {
            teksel[t * 4] = maske ? maske->kum[t] : '\0';
            teksel[t * 4 + 1] = maske ? maske->seviyeler[t] : '\0';
            teksel[t * 4 + 3] = char(0xFF);
        }
        // RG8 yerine RGBA8: satırları her zaman 4 bayt hizalı (tek genişlikli maskede bile), gölgelendirici .rg okur.
        k_->maske.reset(r->newTexture(QRhiTexture::RGBA8, QSize(en, boy)));
        if (!k_->maske->create())
            return false;
        const QRhiTextureUploadEntry yukleme(0, 0, QRhiTextureSubresourceUploadDescription(teksel));
        guncelleme->uploadTexture(k_->maske.get(), QRhiTextureUploadDescription(yukleme));
        k_->maskeYuklu = true;
        k_->yukluMaske = sahne.maske;
        kuruSinirlari_ = maske ? QVector4D(maske->minX, maske->minZ, 1.0f / (maske->maxX - maske->minX),
                                           1.0f / (maske->maxZ - maske->minZ))
                               : QVector4D(0.0f, 0.0f, 1.0f, 1.0f);
        k_->anaBag.reset();   // doku değişti: bağlar ve hat yeniden
    }
    if (!k_->anaBag) {
        k_->anaBag.reset(r->newShaderResourceBindings());
        const auto tumu = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
        k_->anaBag->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(0, tumu, k_->anaBirim.get()),
            QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, k_->doku.get(),
                                                      k_->dokuOrnekleyici.get()),
            QRhiShaderResourceBinding::sampledTexture(2, QRhiShaderResourceBinding::FragmentStage,
                                                      k_->golgeDokusu.get(), k_->golgeOrnekleyici.get()),
            QRhiShaderResourceBinding::sampledTexture(3, QRhiShaderResourceBinding::FragmentStage, k_->maske.get(),
                                                      k_->maskeOrnekleyici.get()),
        });
        if (!k_->anaBag->create() || !anaHatKur())
            return false;
    }
    kamera_.reset();
    return true;
}

void OrmanCizici::birimleriYaz(QRhiResourceUpdateBatch* guncelleme, QSize boyut)
{
    const OrmanSahnesi* sahne = yukluSahne_.get();
    if (!kamera_ || kameraSahnesi_ != sahne || kameraBoyutu_ != boyut || kameraGorusu_.tur != gorus_.tur ||
        kameraGorusu_.yaw != gorus_.yaw || kameraGorusu_.egim != gorus_.egim ||
        kameraGorusu_.yakinlik != gorus_.yakinlik || kameraGorusu_.kaydirma != gorus_.kaydirma ||
        kameraYuzu_ != sabitYuz_) {
        // Çerçeveleme bütün modellere bakar: yalnız sahne, boyut ya da görüş değişince (Kotlin framedFor).
        kamera_ = kameraKur(*sahne, gorus_, float(boyut.width()) / float(std::max(boyut.height(), 1)), sabitYuz_);
        kameraSahnesi_ = sahne;
        kameraBoyutu_ = boyut;
        kameraGorusu_ = gorus_;
        kameraYuzu_ = sabitYuz_;
    }
    const KameraSonucu& k = *kamera_;
    const OrmanIsigi& isik = gece_ ? GECE_ISIGI : GUNDUZ_ISIGI;
    const QMatrix4x4 duzeltme = rhi()->clipSpaceCorrMatrix();
    // Gölge dokusunun v'si: OpenGL'de çerçeve tamponu yukarı doğru (v = y·0,5 + 0,5); öbür arka uçlarda ilk satır
    // üstte (v = 0,5 − y·0,5). Gölgelendiricinin hesabı (xyz / w · 0,5 + 0,5) aynı kalsın diye y burada çevrilir.
    QMatrix4x4 golgeOkuma = k.gunes;
    if (!rhi()->isYUpInFramebuffer()) {
        QMatrix4x4 cevir;
        cevir.scale(1.0f, -1.0f, 1.0f);
        golgeOkuma = cevir * k.gunes;
    }

    std::array<char, ANA_BIRIM_BAYTI> ana{};   // her kare: yığın, öbek ayırması yok
    const QMatrix4x4 gorunumIzdusum = duzeltme * yerlesim_ * k.gorunumIzdusum;
    std::memcpy(ana.data(), gorunumIzdusum.constData(), 64);
    std::memcpy(ana.data() + 64, golgeOkuma.constData(), 64);
    const auto vek = [](const QVector3D& v, float k) { return QVector3D(v.x() * k, v.y() * k, v.z() * k); };
    const QVector3D gunes = vek(isik.gunes, isik.gunesGucu);
    const QVector3D gok = vek(isik.gok, isik.ortamGucu);
    const QVector3D yer = vek(isik.yer, isik.ortamGucu);
    floatlariYaz(ana.data(), 128,
                 {kuruSinirlari_.x(), kuruSinirlari_.y(), kuruSinirlari_.z(), kuruSinirlari_.w(),
                  k.gunesYonu.x(), k.gunesYonu.y(), k.gunesYonu.z(), zaman_,
                  gunes.x(), gunes.y(), gunes.z(), isik.ruzgar,
                  gok.x(), gok.y(), gok.z(), golgeKaldirmasi(k.gunesYaricapi),
                  yer.x(), yer.y(), yer.z(), golgeYayilimi(k.gunesYaricapi),
                  isik.golge.x(), isik.golge.y(), isik.golge.z(), 0.0f,
                  isik.ton.x(), isik.ton.y(), isik.ton.z(), 0.0f,
                  k.goz.x(), k.goz.y(), k.goz.z()});
    guncelleme->updateDynamicBuffer(k_->anaBirim.get(), 0, ANA_BIRIM_BAYTI, ana.data());

    std::array<char, GOLGE_BIRIM_BAYTI> golge{};
    const QMatrix4x4 gunesCizimi = duzeltme * k.gunes;
    std::memcpy(golge.data(), gunesCizimi.constData(), 64);
    floatlariYaz(golge.data(), 64, {zaman_, isik.ruzgar});
    guncelleme->updateDynamicBuffer(k_->golgeBirim.get(), 0, GOLGE_BIRIM_BAYTI, golge.data());
}

void OrmanCizici::toplulariCiz(QRhiCommandBuffer* cb, const QList<TopluCizim>& toplular)
{
    for (const TopluCizim& t : toplular) {
        const QRhiCommandBuffer::VertexInput girdiler[] = {{k_->koseler.get(), 0},
                                                           {k_->ornekler.get(), t.ilk * quint32(ORNEK_BAYTI)}};
        cb->setVertexInput(0, 2, girdiler, k_->indeksler.get(), 0, QRhiCommandBuffer::IndexUInt32);
        cb->drawIndexed(t.model->indeksSayisi, t.sayi, t.model->ilkIndeks);
    }
}

void OrmanCizici::render(QRhiCommandBuffer* cb)
{
    QRhiRenderTarget* rt = renderTarget();
    const QColor saydam(0, 0, 0, 0);
    const QRhiDepthStencilClearValue temiz(1.0f, 0);
    if (hata_ || !k_ || !sahne_) {
        cb->beginPass(rt, saydam, temiz);
        cb->endPass();
        return;
    }
    QRhiResourceUpdateBatch* guncelleme = rhi()->nextResourceUpdateBatch();
    if (sahne_ != yukluSahne_ && !sahneyiYukle(guncelleme)) {
        qCWarning(lcOrmanCizici) << "Orman sahnesi yüklenemedi";
        guncelleme->release();
        birak();
        hata_ = true;
        cb->beginPass(rt, saydam, temiz);
        cb->endPass();
        update();   // synchronize öğeye bildirsin
        return;
    }
    const QSize boyut = rt->pixelSize();
    birimleriYaz(guncelleme, boyut);

    // 1. Güneşin görüşü.
    cb->beginPass(k_->golgeHedefi.get(), saydam, temiz, guncelleme);
    cb->setGraphicsPipeline(k_->golgeHatti.get());
    cb->setViewport(QRhiViewport(0, 0, float(GOLGE_BOYU), float(GOLGE_BOYU)));
    cb->setShaderResources();
    toplulariCiz(cb, golgeToplulari_);
    cb->endPass();

    // 2. Renk: örnekler, en sonda kapaklar.
    cb->beginPass(rt, saydam, temiz);
    cb->setGraphicsPipeline(k_->anaHat.get());
    cb->setViewport(QRhiViewport(0, 0, float(boyut.width()), float(boyut.height())));
    cb->setShaderResources();
    toplulariCiz(cb, toplular_);
    for (qsizetype n = 0; n < kapakCizimleri_.size(); ++n) {
        const QRhiCommandBuffer::VertexInput girdiler[] = {
            {k_->kapakKoseleri.get(), 0}, {k_->kapakOrnekleri.get(), quint32(n * ORNEK_BAYTI)}};
        cb->setVertexInput(0, 2, girdiler, k_->kapakIndeksleri.get(), 0, QRhiCommandBuffer::IndexUInt32);
        cb->drawIndexed(kapakCizimleri_[n].indeksSayisi, 1, kapakCizimleri_[n].ilkIndeks);
    }
    cb->endPass();
}

} // namespace kelam::orman
