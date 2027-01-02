#include "sunum/KisiKatmani.h"

#include "arayuz/CizimDugumleri.h"
#include "arayuz/Tema.h"
#include "arayuz/Yardimci.h"
#include "sunum/IzHaritasi.h"
#include "sunum/KisiPaleti.h"
#include "sunum/SunumVerisi.h"

#include <QSGNode>

#include <algorithm>
#include <cmath>
#include <utility>

namespace kelam {

using namespace sunum;
using Tur = KisiIsareti::Tur;

namespace {
constexpr int BELIRME_MS = 220;
constexpr float ODAK_KATI = 2.1f;    // öne çıkan izin dolgusu
constexpr float KELIME_KATI = .8f;   // bakılan kelime vurgudan hafif

bool ayni(const QList<KisiYerleri>& a, const QList<KisiYerleri>& b)
{
    return std::equal(a.cbegin(), a.cend(), b.cbegin(), b.cend(), [](const KisiYerleri& x, const KisiYerleri& y) {
        return x.id == y.id && x.yerler == y.yerler && x.etiket == y.etiket && x.yuva == y.yuva;
    });
}
} // namespace

KisiKatmani::KisiKatmani(QQuickItem* ebeveyn) : QQuickItem(ebeveyn)
{
    setFlag(ItemHasContents);
    belirme_.setStartValue(0.0);
    belirme_.setEndValue(1.0);
    belirme_.setDuration(BELIRME_MS);
    belirme_.setEasingCurve(QEasingCurve::OutCubic);
    const auto boya = [this] {
        kirli_ = true;
        update();
    };
    connect(&belirme_, &QVariantAnimation::valueChanged, this, boya);
    connect(&belirme_, &QVariantAnimation::finished, this, [this, boya] {
        belirenler_.clear();
        boya();
    });
    connect(Tema::ornek(), &Tema::okumaTemasiDegisti, this, boya);
    SunumVerisi* v = SunumVerisi::ornek();
    connect(v, &SunumVerisi::gorunenlerDegisti, this, &KisiKatmani::yenile);
    connect(v, &SunumVerisi::isaretlerDegisti, this, [this](const QString& kitap, int bolum) {
        if (denetleyici_ && denetleyici_->kitap() == kitap && bolum_ && bolum_->sira == bolum)
            yenile();
    });
}

void KisiKatmani::denetleyiciAyarla(OkuyucuDenetleyici* d)
{
    if (d == denetleyici_)
        return;
    if (denetleyici_)
        disconnect(denetleyici_, nullptr, this, nullptr);
    denetleyici_ = d;
    if (d) {
        connect(d, &OkuyucuDenetleyici::sayfaDegisti, this, &KisiKatmani::yenile);
        connect(d, &OkuyucuDenetleyici::kitapDegisti, this, &KisiKatmani::yenile);
    }
    emit denetleyiciDegisti();
    yenile();
}

void KisiKatmani::siraAyarla(int sira)
{
    if (std::exchange(sira_, sira) == sira)
        return;
    emit siraDegisti();
    yenile();
}

void KisiKatmani::odakAyarla(const QStringList& odak)
{
    if (odak == odak_)
        return;
    odak_ = odak;
    kirli_ = true;
    update();
    emit odakDegisti();
}

void KisiKatmani::geometryChange(const QRectF& yeni, const QRectF& eski)
{
    QQuickItem::geometryChange(yeni, eski);
    if (yeni.width() != eski.width())
        yenile();
}

void KisiKatmani::yenile()
{
    OkuyucuDenetleyici::SayfaVerisi v;
    if (denetleyici_)
        v = denetleyici_->sayfaVerisi(sira_);
    // Yeniden dizgi sürerken eski dizgi kutuya uymaz (SayfaOgesi::uyumlu): metin de çizilmez.
    if (v && std::abs(v.bolum->kutu.width() - width()) > 0.5)
        v = {};
    SunumVerisi* veri = SunumVerisi::ornek();
    QList<KisiYerleri> kisiler;
    if (v) {
        const int b = v.bolum->sira;
        veri->bolumleriIste(denetleyici_->kitap(), {b, b + 1, std::max(0, b - 1)});
        for (const SunumVerisi::Gorunen& g : veri->gorunenler())
            if (KisiBolumuP y = veri->bolumIsaretleri(g.id, denetleyici_->kitap(), b))
                kisiler << KisiYerleri{g.id, g.etiket, g.yuva, std::move(y)};
    }
    const bool ayniSayfa = v.bolum == bolum_ && v.alt == alt_;
    if (ayniSayfa && ayni(kisiler, kisiler_))
        return;
    QSet<QString> yeniler;
    if (ayniSayfa && !Yardimci().hareketAzalt()) {   // sayfa çevrilince izler sayfayla birlikte gelir
        for (const KisiYerleri& k : std::as_const(kisiler))
            yeniler.insert(k.id);
        for (const KisiYerleri& k : std::as_const(kisiler_))
            yeniler.remove(k.id);
    }
    bolum_ = v.bolum;
    alt_ = v.alt;
    kisiler_ = std::move(kisiler);
    izler_ = v ? sayfaIzleri(v.sayfa(), kisiler_) : SayfaIzleri{};
    if (!yeniler.isEmpty()) {
        belirenler_ = belirme_.state() == QAbstractAnimation::Running ? belirenler_ + yeniler : yeniler;
        belirme_.stop();
        belirme_.start();
    }

    QVariantList l;
    for (const SatirEtiketi& e : std::as_const(izler_.etiketler)) {
        QVariantList izler;
        for (const int n : e.izler)
            izler << harita(izler_.izler[n]);
        const SayfaIzi& ilk = izler_.izler[e.izler.first()];
        l << QVariantMap{{QStringLiteral("ust"), e.ust}, {QStringLiteral("alt"), e.alt},
                         {QStringLiteral("kimlik"), ilk.kimlik}, {QStringLiteral("etiket"), ilk.etiket},
                         {QStringLiteral("yuva"), ilk.yuva}, {QStringLiteral("digerleri"), e.kisiSayisi - 1},
                         {QStringLiteral("notlu"), e.notlu}, {QStringLiteral("izler"), izler}};
    }
    kirli_ = true;
    update();
    if (l != etiketler_) {
        etiketler_ = std::move(l);
        emit etiketlerDegisti();
    }
}

bool KisiKatmani::odakta(const SayfaIzi& i) const
{
    return odak_.contains(i.kimlik + u'/' + i.isaret.anahtar);
}

QVariantMap KisiKatmani::harita(const SayfaIzi& i) const
{
    QRectF kutu;
    for (const QRectF& r : i.kutular)
        kutu = kutu.isNull() ? r : kutu.united(r);
    return {{QStringLiteral("kimlik"), i.kimlik}, {QStringLiteral("etiket"), i.etiket}, {QStringLiteral("yuva"), i.yuva},
            {QStringLiteral("tur"), turAdi(i.isaret.tur)}, {QStringLiteral("anahtar"), i.isaret.anahtar},
            {QStringLiteral("alinti"), i.isaret.alinti.simplified()}, {QStringLiteral("metin"), i.isaret.notMetni},
            {QStringLiteral("sozcuk"), i.isaret.sozcuk}, {QStringLiteral("gun"), gunMetni(i.isaret.gun)},
            {QStringLiteral("bolum"), bolum_ ? bolum_->sira : -1}, {QStringLiteral("bas"), i.isaret.bas},
            {QStringLiteral("son"), i.isaret.son}, {QStringLiteral("kutu"), kutu}};
}

QVariantList KisiKatmani::izlerAt(QPointF nokta) const
{
    QList<std::pair<qreal, const SayfaIzi*>> l;
    for (const SayfaIzi& i : izler_.izler) {
        const qreal pay = i.isaret.tur == Tur::Not ? 5 : 0;
        qreal en = 0;
        bool icinde = false;
        for (const QRectF& r : i.kutular) {
            en += r.width();
            icinde = icinde || r.adjusted(-pay, 0, pay, 0).contains(nokta);
        }
        for (const QLineF& c : i.cizgiler)
            icinde = icinde || QRectF(c.x1(), c.y1() - 2, c.length(), CIZGI_KALINLIGI + 4).contains(nokta);
        if (icinde)
            l << std::pair{en, &i};
    }
    std::stable_sort(l.begin(), l.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    QVariantList sonuc;
    for (const auto& i : std::as_const(l))
        sonuc << harita(*i.second);
    return sonuc;
}

QVariantList KisiKatmani::aralikIzleri(int bas, int son) const
{
    QVariantList l;
    for (const bool kelime : {true, false})
        for (const SayfaIzi& i : izler_.izler)
            if ((i.isaret.tur == Tur::Kelime) == kelime && i.isaret.bas < son && i.isaret.son > bas)
                l << harita(i);
    return l;
}

QVariantMap KisiKatmani::iz(const QString& kimlik, const QString& anahtar) const
{
    for (const SayfaIzi& i : izler_.izler)
        if (i.kimlik == kimlik && i.isaret.anahtar == anahtar)
            return harita(i);
    return {};
}

QSGNode* KisiKatmani::updatePaintNode(QSGNode* kok, UpdatePaintNodeData*)
{
    if (!kok)
        kok = new QSGNode;
    if (!std::exchange(kirli_, false) && kok->firstChild())
        return kok;
    while (QSGNode* c = kok->firstChild()) {
        kok->removeChildNode(c);
        delete c;
    }
    const Tema* t = Tema::ornek();
    const int tema = t->okumaTemasi();
    const bool risale = denetleyici_ && denetleyici_->risale();
    const SayfaRenkleri renkler = t->sayfaRenkleri(risale);
    const auto solma = [&](const SayfaIzi& i) {
        return belirenler_.contains(i.kimlik) ? float(belirme_.currentValue().toReal()) : 1.f;
    };

    QList<std::pair<QColor, QList<QRectF>>> duz, yuvarlak;
    const auto ekle = [](auto& l, const QColor& renk, const QList<QRectF>& kutular) {
        const auto i = std::ranges::find(l, renk, [](const auto& r) { return r.first; });
        if (i == l.end())
            l.append({renk, kutular});
        else
            i->second << kutular;
    };
    for (const DolguParcasi& d : dolgular(izler_, [&](const SayfaIzi& i) {
             QColor r = kisi_paleti::dolgu(i.yuva, tema);
             const float kat = (i.isaret.tur == Tur::Kelime ? KELIME_KATI : 1.f) * (odakta(i) ? ODAK_KATI : 1.f) * solma(i);
             r.setAlphaF(std::min(1.f, r.alphaF() * kat));
             return r;
         }, t->okuyucuPaleti(risale).yuzey, {renkler.yazi, renkler.vurgulu}))
        ekle(d.yuvarlak ? yuvarlak : duz, d.renk, {d.kutu});
    // Öne çıkan izin çizgisi baştan sona ve en üstte; öbürleri kendi parçalarıyla.
    QList<std::pair<QColor, QList<QRectF>>> one;
    for (const SayfaIzi& i : std::as_const(izler_.izler)) {
        QColor r = kisi_paleti::cizgi(i.yuva, tema);
        r.setAlphaF(solma(i));
        const qreal ek = odakta(i) ? 1 : 0;
        if (ek > 0)
            for (const QLineF& c : i.cizgiler)
                ekle(one, r, {QRectF(c.x1(), c.y1(), c.length(), CIZGI_KALINLIGI + (i.notlu() ? ek : 0))});
        else if (!i.parcalar.isEmpty())
            ekle(duz, r, i.parcalar);
        if (i.isaret.tur == Tur::Not && !i.kutular.isEmpty()) {
            const QRectF k = i.kutular.first();
            ekle(duz, r, {k.adjusted(0, 0, ek, 0)});
            ekle(yuvarlak, r, {QRectF(k.center().x() - IMLEC_BASI / 2, std::round(k.top()) - IMLEC_BASI / 2, IMLEC_BASI, IMLEC_BASI)});
        }
    }
    for (const auto& [renk, l] : std::as_const(yuvarlak))
        kok->appendChildNode(cizim::yuvarlakDikdortgenler(l, renk, 3));
    for (const auto& [renk, l] : std::as_const(duz))
        kok->appendChildNode(cizim::dikdortgenler(l, renk));
    for (const auto& [renk, l] : std::as_const(one))
        kok->appendChildNode(cizim::dikdortgenler(l, renk));
    return kok;
}

} // namespace kelam
