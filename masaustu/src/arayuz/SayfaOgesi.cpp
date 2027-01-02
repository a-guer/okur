#include "arayuz/SayfaOgesi.h"

#include "arayuz/CizimDugumleri.h"
#include "arayuz/ResimOnbellegi.h"
#include "arayuz/Tema.h"
#include "cekirdek/kitaplarim/CizimKurallari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/dizgi/NotMetni.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/Dokunus.h"
#include "cekirdek/sozluk/KelimeSolmasi.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QHash>
#include <QSet>
#include <QQuickWindow>
#include <QSGClipNode>
#include <QSGGeometryNode>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <QSGTextNode>
#include <QTextLayout>

#include <algorithm>
#include <cmath>

namespace kelam {

using namespace cizim;

namespace {

constexpr qreal DOYGUN_CIZGI = 1.5;        // karanlık temada vurgunun alt çizgisi (px)
constexpr qreal DOYGUN_CIZGI_ACIK = 1.0;   // açık temalarda (Aydınlık, Sepya)

// Vurguların çizilen dolguları: her satır dolgu kenarlarından parçalara bölünür, parçanın rengi üstündeki dolguların
// birleşimidir (vurguDolgusu: Defter'in metniyle aynı kural). Üst üste binen dolgular böylece tek başına çizilenler kadar
// okunur kalır. Vurgular yeniden eskiye sıralıdır (IsaretOzeti); dolgular eskiden yeniye birleşir, en yeni en üstte.
QList<VurguCizimi> dolguParcalari(const QList<VurguCizimi>& vurgular, const QColor& zemin, const QList<QColor>& yazilar,
                                  bool koyu)
{
    QList<VurguCizimi> dolgular;
    for (auto z = vurgular.crbegin(); z != vurgular.crend(); ++z)
        if (!z->altCizgi)
            dolgular << *z;
    const auto ayniSatir = [](const VurguCizimi& a, const VurguCizimi& b) {
        return a.kutu.top() == b.kutu.top() && a.kutu.bottom() == b.kutu.bottom();
    };
    QHash<QList<QRgb>, QColor> okunurlar;   // aynı renkler bir kez ölçülür (seçim sürüklenirken süsler sık kurulur)
    QList<VurguCizimi> sonuc;
    for (qsizetype i = 0; i < dolgular.size(); ++i) {
        const VurguCizimi& ilk = dolgular[i];
        if (std::any_of(dolgular.cbegin(), dolgular.cbegin() + i, [&](const VurguCizimi& z) { return ayniSatir(z, ilk); }))
            continue;   // satırı bitti
        QList<qreal> kenarlar;
        for (const VurguCizimi& z : std::as_const(dolgular))
            if (ayniSatir(z, ilk))
                kenarlar << z.kutu.left() << z.kutu.right();
        std::sort(kenarlar.begin(), kenarlar.end());
        kenarlar.erase(std::unique(kenarlar.begin(), kenarlar.end()), kenarlar.end());
        for (qsizetype k = 0; k + 1 < kenarlar.size(); ++k) {
            VurguCizimi parca;
            parca.kutu = QRectF(QPointF(kenarlar[k], ilk.kutu.top()), QPointF(kenarlar[k + 1], ilk.kutu.bottom()));
            QList<QColor> ustundekiler;   // eskiden yeniye
            QList<QRgb> anahtar;
            for (const VurguCizimi& z : std::as_const(dolgular)) {
                if (!ayniSatir(z, ilk) || z.kutu.left() > parca.kutu.left() || z.kutu.right() < parca.kutu.right())
                    continue;
                ustundekiler << z.renk;
                anahtar << z.renk.rgba();
            }
            if (ustundekiler.isEmpty())
                continue;
            QColor& okunur = okunurlar[anahtar];
            if (!okunur.isValid())
                okunur = vurguDolgusu(ustundekiler, zemin, yazilar, koyu);
            parca.renk = okunur;
            sonuc << parca;
        }
    }
    return sonuc;
}

// Renge göre gruplanmış dikdörtgenler (her renk tek düğüm), ilk görülen renk sırasıyla.
template <typename F>
void renkRenk(const QList<VurguCizimi>& l, bool altCizgi, F&& ekle)
{
    QList<QColor> renkler;
    QList<QList<QRectF>> gruplar;
    for (const VurguCizimi& z : l) {
        if (z.altCizgi != altCizgi)
            continue;
        qsizetype i = renkler.indexOf(z.renk);
        if (i < 0) {
            renkler << z.renk;
            gruplar << QList<QRectF>();
            i = renkler.size() - 1;
        }
        gruplar[i] << z.kutu;
    }
    for (qsizetype i = 0; i < renkler.size(); ++i)
        ekle(gruplar[i], renkler[i]);
}

} // namespace

QRectF seciliHalkaTabani(const QRectF& kelime, const QRectF& kutu)
{
    const qreal p = SECILI_HALKA_DISI;
    QRectF r = kelime;
    r.setTop(std::max(r.top(), kutu.top() + p));
    r.setBottom(std::min(r.bottom(), kutu.bottom() - p));
    return r.isValid() ? r : kelime;   // kutudan kısa: olduğu gibi (kırpılır)
}

SayfaOgesi::SayfaOgesi(QQuickItem* ebeveyn) : QQuickItem(ebeveyn)
{
    setFlag(ItemHasContents);
    // Kırpma kök düğümdedir (updatePaintNode): yeniden dizgi sürerken eski sayfa daha uzunsa kutunun dışına taşmaz,
    // yanlarda ise seçili çerçevesi kadar pay vardır (satır ucundaki kelimenin çerçevesi kâğıdın iç boşluğuna taşar).
    const auto renkDegisti = [this] {
        kirli_ = true;
        update();
    };
    connect(Tema::ornek(), &Tema::degisti, this, renkDegisti);
    connect(Tema::ornek(), &Tema::okumaTemasiDegisti, this, renkDegisti);
    // Bu sayfanın bir resmi çözüldü ya da çözülemedi: yalnız resim düğümleri yenilenir.
    const auto resimGeldi = [this](const QString& yol) {
        if (!veri_)
            return;
        for (const ResimYeri& r : veri_.sayfa().resimler)
            if (r.yol == yol) {
                resimleriAl();
                return;
            }
    };
    connect(ResimOnbellegi::ornek(), &ResimOnbellegi::hazir, this, [resimGeldi](const QString& yol, QSize) { resimGeldi(yol); });
    connect(ResimOnbellegi::ornek(), &ResimOnbellegi::basarisiz, this, resimGeldi);
}

SayfaOgesi::~SayfaOgesi() = default;

void SayfaOgesi::setDenetleyici(OkuyucuDenetleyici* d)
{
    if (d == denetleyici_)
        return;
    if (denetleyici_)
        disconnect(denetleyici_, nullptr, this, nullptr);
    denetleyici_ = d;
    if (d) {
        connect(d, &OkuyucuDenetleyici::sayfaDegisti, this, &SayfaOgesi::yenile);
        connect(d, &OkuyucuDenetleyici::seciliDegisti, this, &SayfaOgesi::yenile);
        connect(d, &OkuyucuDenetleyici::secimDegisti, this, &SayfaOgesi::yenile);
        connect(d, &OkuyucuDenetleyici::isaretlerDegisti, this, &SayfaOgesi::yenile);
        connect(d, &OkuyucuDenetleyici::solmaDegisti, this, &SayfaOgesi::yenile);
    }
    emit denetleyiciDegisti();
    yenile();
}

void SayfaOgesi::setSira(int sira)
{
    if (sira == sira_)
        return;
    sira_ = sira;
    emit siraDegisti();
    yenile();
}

void SayfaOgesi::setVurguluHap(int bas)
{
    if (bas == vurguluHap_)
        return;
    vurguluHap_ = bas;
    hapKirli_ = true;
    emit vurguluHapDegisti();
    update();
}

void SayfaOgesi::yenile()
{
    OkuyucuDenetleyici::SayfaVerisi v;
    if (denetleyici_)
        v = denetleyici_->sayfaVerisi(sira_);
    if (v.bolum == veri_.bolum && v.alt == veri_.alt) {
        // Aynı sayfa: başlıklar ve metin aynı, yalnız süsler (vurgu, solan renk, seçim, işaret, seçili kelime) yeniden kurulur.
        const bool notlarDegisti = v.notlar != veri_.notlar;
        if (v.isaret != veri_.isaret || v.secili != veri_.secili || v.secim != veri_.secim
            || v.vurgular != veri_.vurgular || v.solmali != veri_.solmali || v.solma != veri_.solma) {
            veri_ = v;
            susKirli_ = true;
            update();
        } else if (notlarDegisti) {
            veri_.notlar = v.notlar;
        }
        if (notlarDegisti)
            emit notIsaretleriDegisti();
        return;
    }
    const bool notlarDegisti = v.notlar != veri_.notlar;
    veri_ = v;
    risale_ = denetleyici_ && denetleyici_->risale();
    const auto [bolum, kisim] = denetleyici_ && v ? denetleyici_->basliklar(v) : std::pair<QString, QString>{};
    bolumBasligi_ = bolum;
    kisimBasligi_ = kisim;
    ilkBlok_.clear();
    if (v && !v.sayfa().parcalar.isEmpty()) {
        // Düzenin yalnız metni okunur (satır kurulumu ve şekillendirme yok).
        const SatirParcasi& p = v.sayfa().parcalar.first();
        const QString t = p.duzen->text();
        if (p.ilkSatir == 0 && t.size() <= 80)
            ilkBlok_ = dizgiIsaretleriSil(t).trimmed();
    }
    kirli_ = true;
    resimleriAl();
    emit icerikDegisti();
    if (notlarDegisti)
        emit notIsaretleriDegisti();
    update();
}

QVariantList SayfaOgesi::notIsaretleri() const
{
    QVariantList l;
    for (const NotIsaretiCizimi& n : veri_.notlar)
        l << QVariantMap{{QStringLiteral("anahtar"), n.anahtar}, {QStringLiteral("kutu"), n.kutu},
                         {QStringLiteral("satirUst"), n.satir.top()}, {QStringLiteral("satirAlt"), n.satir.bottom()},
                         {QStringLiteral("metin"), n.metin}, {QStringLiteral("sagdanSola"), n.sagdanSola},
                         {QStringLiteral("yuva"), n.yuva}};
    return l;
}

bool SayfaOgesi::resimPenceresinde(const QRectF& kutu, qreal ust, qreal alt)
{
    if (alt < 0)
        return true;
    const qreal h = std::max<qreal>(0, alt - ust);
    return kutu.bottom() >= ust - h && kutu.top() <= alt + h;
}

void SayfaOgesi::setGorunurAralik(QPointF aralik)
{
    if (aralik == gorunurAralik_)
        return;
    gorunurAralik_ = aralik;
    emit gorunurAralikDegisti();
    resimleriAl();
}

void SayfaOgesi::resimleriAl()
{
    QList<CizilenResim> yeni;
    int cozulmus = 0, yerTutucu = 0;
    if (veri_) {
        const qreal oran = window() ? window()->effectiveDevicePixelRatio() : qApp->devicePixelRatio();
        ResimOnbellegi* onbellek = ResimOnbellegi::ornek();
        const QList<ResimYeri>& resimler = veri_.sayfa().resimler;
        for (qsizetype i = 0; i < resimler.size(); ++i) {
            const ResimYeri& r = resimler[i];
            CizilenResim c;
            if (r.yol.isEmpty()) {
                c.basarisiz = true;
            } else if (isVisible() && resimPenceresinde(r.kutu, gorunurAralik_.x(), gorunurAralik_.y())) {   // gizli sayfa istemez
                // Kutu aygıt pikselinde (resmin kendi boyunu aşmaz: coz büyütmez).
                const QSize boyut(int(std::ceil(r.kutu.width() * oran)), int(std::ceil(r.kutu.height() * oran)));
                c.anahtar = r.yol + u'|' + QString::number(boyut.width()) + u'x' + QString::number(boyut.height());
                if (i < resimler_.size() && resimler_[i].anahtar == c.anahtar
                    && (!resimler_[i].resim.isNull() || resimler_[i].basarisiz)) {
                    c = resimler_[i];   // elde: önbellekten düşmüş olsa da yeniden çözülmez
                } else {
                    c.resim = onbellek->al(r.yol, boyut);
                    c.basarisiz = c.resim.isNull() && onbellek->basarisizMi(r.yol, boyut);
                }
            }   // pencerenin dışı: bırakılır (bellek), yer tutucu zemini çizilir
            (c.resim.isNull() ? yerTutucu : cozulmus) += 1;
            yeni << c;
        }
    }
    const bool ayni = yeni.size() == resimler_.size()
                      && std::equal(yeni.cbegin(), yeni.cend(), resimler_.cbegin(), [](const CizilenResim& a, const CizilenResim& b) {
                             return a.basarisiz == b.basarisiz && a.resim.cacheKey() == b.resim.cacheKey();
                         });
    if (ayni)
        return;
    resimler_ = std::move(yeni);
    resimKirli_ = true;
    if (cozulmus != resimSayisi_ || yerTutucu != yerTutucuSayisi_) {
        resimSayisi_ = cozulmus;
        yerTutucuSayisi_ = yerTutucu;
        emit resimDegisti();
    }
    update();
}

void SayfaOgesi::itemChange(ItemChange degisim, const ItemChangeData& veri)
{
    QQuickItem::itemChange(degisim, veri);
    // Aygıt pikseli değişti: resimler o boyda yeniden istenir. Görünürlük değişti (tek ↔ çift sayfa): gizli sayfa resim
    // istemez ve tutmaz.
    if (degisim == ItemDevicePixelRatioHasChanged || degisim == ItemSceneChange || degisim == ItemVisibleHasChanged)
        resimleriAl();
}

bool SayfaOgesi::uyumlu() const
{
    return veri_ && std::abs(veri_.bolum->kutu.width() - width()) <= 0.5;
}

void SayfaOgesi::geometryChange(const QRectF& yeni, const QRectF& eski)
{
    QQuickItem::geometryChange(yeni, eski);
    if (yeni.width() != eski.width()) {
        kirli_ = true;
        emit icerikDegisti();
        update();
    } else if (yeni.height() != eski.height()) {
        susKirli_ = susKirli_ || !veri_.secili.isEmpty();   // seçili çerçevesi alt kenara göre içeri kayabilir
        update();   // kırpma dikdörtgeni
    }
}

QString SayfaOgesi::basiliNo() const
{
    return veri_ && veri_.sayfa().basiliNo ? QString::number(*veri_.sayfa().basiliNo) : QString();
}

QVariantList SayfaOgesi::asilIsaretleri() const
{
    QVariantList l;
    if (!veri_)
        return l;
    for (const AsilIsareti& a : veri_.sayfa().asilIsaretleri)
        l << QVariantMap{{QStringLiteral("x"), a.kutu.x()},
                         {QStringLiteral("y"), a.kutu.y()},
                         {QStringLiteral("width"), a.kutu.width()},
                         {QStringLiteral("height"), a.kutu.height()},
                         {QStringLiteral("sayfa"), a.sayfa},
                         {QStringLiteral("denetim"), a.denetim == SayfaDenetimi::Kontrol ? QStringLiteral("kontrol")
                                                                                       : QStringLiteral("denetlenemedi")}};
    return l;
}

QVariantList SayfaOgesi::erisilebilirOgeler() const
{
    QVariantList l;
    if (!veri_ || !veri_.bolum || !veri_.bolum->bolum)
        return l;
    const EkranSayfasi& s = veri_.sayfa();
    const Bolum& bolum = *veri_.bolum->bolum;
    const auto ekle = [&l](QVariantMap m, const QRectF& kutu) {
        if (kutu.isEmpty())
            return;
        m.insert(QStringLiteral("x"), kutu.x());
        m.insert(QStringLiteral("y"), kutu.y());
        m.insert(QStringLiteral("width"), kutu.width());
        m.insert(QStringLiteral("height"), kutu.height());
        l << m;
    };
    const auto aralik = [&s](int bas, int son) {
        QRectF kutu;
        for (const QRectF& r : s.araliginDikdortgenleri(bas, son))
            kutu = kutu.united(r);
        return kutu;
    };
    const auto metni = [&bolum](int bas, int son) {
        return bolum.metin.mid(bas, son - bas).remove(QChar(0x00AD)).simplified();
    };
    for (const ResimYeri& r : s.resimler)
        ekle({{QStringLiteral("tur"), QStringLiteral("resim")},
              {QStringLiteral("ad"), r.alt.isEmpty() ? KitapMetinleri::RESIM : r.alt},
              {QStringLiteral("alt"), r.alt},
              {QStringLiteral("yol"), r.yol}},
             r.kutu);
    for (const EtkinAralik& e : s.etkinler)   // dizgi yalnız güvenli bağlantıyı etkin yapar; noktadaki ile aynı kapı
        if (e.tur == EtkinAralik::Baglanti && (cizim::icBaglanti(e.deger) || cizim::baglantiGuvenli(e.deger)))
            ekle({{QStringLiteral("tur"), QStringLiteral("baglanti")},
                  {QStringLiteral("ad"), metni(e.bas, e.son)},
                  {QStringLiteral("hedef"), e.deger}},
                 aralik(e.bas, e.son));
    for (const Sayfa& sayfa : bolum.sayfalar)
        for (const Blok& b : sayfa.bloklar) {
            if (!b.tablo || b.son() <= s.hamBas || b.bas() >= s.hamSon)
                continue;
            // İlk satırın hücrelerinin hepsi başlıksa sütun adları gövde hücresinin açıklaması (Dizgici kart düzenindeki
            // sütun etiketi gibi): ekran okuyucu "12"nin hangi sütunda olduğunu hücreye gelince duyar.
            const QList<TabloSatiri>& satirlar = b.tablo->satirlar;
            QHash<int, QString> sutunAdlari;
            if (!satirlar.isEmpty() && !satirlar.first().hucreler.isEmpty()
                && std::all_of(satirlar.first().hucreler.cbegin(), satirlar.first().hucreler.cend(),
                               [](const TabloHucresi& h) { return h.baslik; }))
                for (const TabloHucresi& h : satirlar.first().hucreler)
                    if (!h.parcalar.isEmpty())
                        for (int c = h.sutun; c < h.sutun + h.sutunAyir; ++c)
                            sutunAdlari.insert(c, metni(h.parcalar.first().bas, h.parcalar.last().son()));
            for (const TabloSatiri& satir : satirlar)
                for (const TabloHucresi& h : satir.hucreler)
                    if (!h.parcalar.isEmpty()) {
                        const int bas = h.parcalar.first().bas, son = h.parcalar.last().son();
                        ekle({{QStringLiteral("tur"), QStringLiteral("hucre")},
                              {QStringLiteral("ad"), metni(bas, son)},
                              {QStringLiteral("aciklama"), h.baslik ? QString() : sutunAdlari.value(h.sutun)}},
                             aralik(bas, son));
                    }
        }
    return l;
}

QVariantMap SayfaOgesi::noktadaki(QPointF nokta) const
{
    QVariantMap sonuc{{QStringLiteral("tur"), QString()}, {QStringLiteral("metin"), QString()},
                      {QStringLiteral("anlam"), QString()}, {QStringLiteral("kelime"), false},
                      {QStringLiteral("hap"), -1}, {QStringLiteral("anlamBas"), -1}};
    if (!veri_)
        return sonuc;
    const EkranSayfasi& s = veri_.sayfa();
    // Resim (yer tutucu ya da çözülemeyen değil): tam ekran açılır.
    for (qsizetype i = 0; i < s.resimler.size(); ++i)
        if (const ResimYeri& r = s.resimler[i];
            r.kutu.contains(nokta) && !r.yol.isEmpty() && !(i < resimler_.size() && resimler_[i].basarisiz)) {
            sonuc[QStringLiteral("tur")] = QStringLiteral("resim");
            sonuc[QStringLiteral("yol")] = r.yol;
            sonuc[QStringLiteral("alt")] = r.alt;
            return sonuc;
        }
    // PDF sayfa denetim işareti (Görev 14): basınca o sayfanın aslı açılır (Lügat değil).
    for (const AsilIsareti& a : s.asilIsaretleri)
        if (a.kutu.contains(nokta)) {
            sonuc[QStringLiteral("tur")] = QStringLiteral("asil");
            sonuc[QStringLiteral("sayfa")] = a.sayfa;
            sonuc[QStringLiteral("yer")] = a.kutu;
            return sonuc;
        }
    const std::optional<int> ham = s.hamKonum(nokta);
    if (!ham)
        return sonuc;
    // Harf (ya da hareke) üstündeyse basınca Lügat açılır: el imleci. kelimeAt'ın (bağlam, konum) işi her fare
    // hareketinde yapılmaz.
    const QString& metin = veri_.bolum->bolum->metin;
    if (*ham >= 0 && *ham < metin.size()) {
        const QChar c = metin.at(*ham);
        sonuc[QStringLiteral("kelime")] = c.isLetterOrNumber() || c.isMark();
    }
    QString anlam, baglanti;
    for (const EtkinAralik& e : s.etkinler) {
        if (*ham < e.bas || *ham >= e.son)
            continue;
        if (e.tur == EtkinAralik::Dipnot) {
            // Notu kaynakta bulunmayan işaret ("?") basılmaz: hapı düz yazı gibi davranır.
            if (sonNot_.bolum.lock() != veri_.bolum || sonNot_.basiliSira != s.basiliSira || sonNot_.bas != e.bas)
                sonNot_ = {veri_.bolum, s.basiliSira, e.bas,
                           notMetni(*veri_.bolum->bolum, s.basiliSira, e.deger, metin.mid(e.bas, e.son - e.bas))};
            const std::optional<NotMetni>& n = sonNot_.metin;
            if (!n) {
                sonuc[QStringLiteral("kelime")] = false;
                return sonuc;
            }
            sonuc[QStringLiteral("tur")] = QStringLiteral("dipnot");
            sonuc[QStringLiteral("hap")] = e.bas;
            QRectF yer(nokta, QSizeF(0, 0));
            for (const Hap& h : s.haplar)
                if (h.bas == e.bas)
                    yer = h.kutu;
            for (const SatirYeri& satir : s.satirYerleri)
                if (yer.center().y() >= satir.ust && yer.center().y() < satir.alt) {
                    yer.setTop(satir.ust);
                    yer.setBottom(satir.alt);
                    break;
                }
            sonuc[QStringLiteral("hapYeri")] = yer;
            sonuc[QStringLiteral("numara")] = n->numara;
            sonuc[QStringLiteral("metin")] = n->duz;
            sonuc[QStringLiteral("html")] = n->html;
            return sonuc;
        }
        if (e.tur == EtkinAralik::Baglanti) {
            // İkinci kapı (dizgi de yalnız bunları bağlantı yapar): güvensiz adres düz metindir.
            if (cizim::icBaglanti(e.deger) || cizim::baglantiGuvenli(e.deger))
                baglanti = e.deger;
            continue;
        }
        if (e.tur != EtkinAralik::Anlam)
            continue;
        anlam = e.deger;
        sonuc[QStringLiteral("anlamBas")] = e.bas;
    }
    sonuc[QStringLiteral("anlam")] = anlam;
    if (!baglanti.isEmpty()) {
        sonuc[QStringLiteral("tur")] = QStringLiteral("baglanti");
        sonuc[QStringLiteral("hedef")] = baglanti;
        return sonuc;
    }
    for (const auto& [bas, son] : veri_.bolum->boyaAraliklari.value(veri_.alt)) {
        if (*ham >= bas && *ham < son) {
            sonuc[QStringLiteral("tur")] = QStringLiteral("boya");
            sonuc[QStringLiteral("metin")] = veri_.bolum->bolum->metin.mid(bas, son - bas);
            return sonuc;
        }
    }
    if (!anlam.isEmpty()) {
        sonuc[QStringLiteral("tur")] = QStringLiteral("anlam");
        sonuc[QStringLiteral("metin")] = anlam;
    }
    return sonuc;
}

QVariantMap SayfaOgesi::kelimeAt(QPointF nokta) const
{
    if (!veri_ || !denetleyici_)
        return {};
    const EkranSayfasi& s = veri_.sayfa();
    const std::optional<int> ham = s.hamKonum(nokta);
    if (!ham)
        return {};
    for (const EtkinAralik& e : s.etkinler)
        if (e.tur == EtkinAralik::Dipnot && *ham >= e.bas && *ham < e.son)
            return {};   // dipnot işareti önce gelir (noktadaki)
    const Bolum& bolum = *veri_.bolum->bolum;
    const int b = veri_.bolum->sira;
    const std::optional<KelimeDokunusu> d = kelimeDokunusu(bolum, s.etkinler, *ham);
    if (!d)
        return {};
    QRectF sinir;
    for (const QRectF& r : s.araliginDikdortgenleri(d->bas, d->son))
        sinir = sinir.isNull() ? r : sinir.united(r);
    return denetleyici_->dokunusHaritasi(*d, b, sinir);
}

int SayfaOgesi::hamAt(QPointF nokta) const
{
    if (!veri_)
        return -1;
    const EkranSayfasi& s = veri_.sayfa();
    if (const std::optional<int> ham = s.hamKonum(nokta))
        return *ham;
    // Satırın yazısının dışındaysa (girinti, satır sonu boşluğu, kenar): satırdaki en yakın karakter. Izgara tablonun
    // satırında aynı y'de birden çok parça (hücre) var: yatayda en yakın olanınki.
    std::optional<QRectF> enYakin;
    qreal enAzUzaklik = 0;
    for (const SatirParcasi& p : s.parcalar) {
        for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k) {
            const QRectF kutu = p.bilgi->satirlar[k].translated(p.konum);
            if (nokta.y() < kutu.top() || nokta.y() >= kutu.bottom())
                continue;
            const QRectF yazi = p.duzen->lineAt(k).naturalTextRect().translated(p.konum);
            const qreal uzaklik = nokta.x() < yazi.left() ? yazi.left() - nokta.x() : std::max(0.0, nokta.x() - yazi.right());
            if (yazi.width() > 0 && (!enYakin || uzaklik < enAzUzaklik)) {
                enYakin = yazi;
                enAzUzaklik = uzaklik;
            }
            break;
        }
    }
    if (!enYakin)
        return -1;
    const qreal x = std::clamp(nokta.x(), enYakin->left(), std::nextafter(enYakin->right(), enYakin->left()));
    const std::optional<int> ham = s.hamKonum(QPointF(x, nokta.y()));
    return ham ? *ham : -1;
}

QVariantMap SayfaOgesi::isaretAt(QPointF nokta) const
{
    if (!veri_ || !denetleyici_)
        return {};
    const EkranSayfasi& s = veri_.sayfa();
    const std::optional<int> ham = s.hamKonum(nokta);
    if (!ham)
        return {};
    for (const EtkinAralik& e : s.etkinler)
        if (e.tur == EtkinAralik::Dipnot && *ham >= e.bas && *ham < e.son)
            return {};   // dipnot işareti önce gelir (noktadaki)
    const QList<CozulmusIsaret> l = denetleyici_->cozulmusIsaretler(veri_.bolum->sira);
    const CozulmusIsaret* enDar = nullptr;
    for (const CozulmusIsaret& c : l)
        // Metni boyamayan işaret ("Not al") çizilmez, basılmaz: ona 📓'ten gidilir.
        if (!metinBoyanmaz(c.tur, c.renk) && c.bas <= *ham && *ham < c.son
            && (!enDar || c.son - c.bas < enDar->son - enDar->bas))
            enDar = &c;
    if (!enDar)
        return {};
    QRectF sinir;
    for (const QRectF& r : s.araliginDikdortgenleri(enDar->bas, enDar->son))
        sinir = sinir.isNull() ? r : sinir.united(r);
    return QVariantMap{{QStringLiteral("anahtar"), enDar->anahtar}, {QStringLiteral("sinir"), sinir}};
}

QSGNode* SayfaOgesi::updatePaintNode(QSGNode* eski, UpdatePaintNodeData*)
{
    QElapsedTimer sure;
    sure.start();
    if (!uyumlu() || !window()) {
        delete eski;
        resimKabi_ = nullptr;
        resimDugumleri_.clear();
        return nullptr;
    }
    auto* kok = static_cast<QSGClipNode*>(eski);
    if (!kok) {
        kok = new QSGClipNode;
        kok->setIsRectangular(true);
        // Dönüşüm eksene hizalı değilse çizici makas yerine şablonla kırpar: geometri de dikdörtgendir.
        auto* g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 4);
        g->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        kok->setGeometry(g);
        kok->setFlag(QSGNode::OwnsGeometry);
    }
    if (const QRectF kirpma = boundingRect().adjusted(-SECILI_HALKA_DISI, 0, SECILI_HALKA_DISI, 0); kok->clipRect() != kirpma) {
        kok->setClipRect(kirpma);
        QSGGeometry::updateRectGeometry(kok->geometry(), kirpma);
        kok->markDirty(QSGNode::DirtyGeometry);
    }
    if (!eski) {
        resimKabi_ = nullptr;
        resimDugumleri_.clear();
    }
    if (eski && !kirli_ && !susKirli_ && !hapKirli_ && !resimKirli_)
        return kok;
    const Tema* tema = Tema::ornek();
    const EkranSayfasi& s = veri_.sayfa();
    const SayfaRenkleri renkler = tema->sayfaRenkleri(risale_);
    const auto vurgu = [&](qreal alfa) {
        QColor r = renkler.vurgu;
        r.setAlphaF(float(alfa));
        return r;
    };
    const auto yaziDugumu = [this](const QColor& renk) {
        QSGTextNode* d = window()->createTextNode();
        d->setColor(renk);
        d->setRenderType(QQuickWindow::textRenderType() == QQuickWindow::NativeTextRendering ? QSGTextNode::NativeRendering
                                                                                             : QSGTextNode::QtRendering);
        return d;
    };
    const qreal boyaAlfasi = tema->okumaKoyu() ? 0.20 : 0.10;   // Tema.boya'nın alfaları

    if (kirli_ || !kok->firstChild()) {
        while (QSGNode* c = kok->firstChild()) {
            kok->removeChildNode(c);
            delete c;
        }
        kok->appendChildNode(new QSGNode);   // değişen süsler (ilk çocuk: metnin altında)
        QList<QRectF> siir, baslik, dipnot, haplar;
        for (const SusKutusu& c : s.susler) {
            if (c.tur == SusKutusu::SiirCizgisi)
                siir << c.kutu;
            else if (c.tur == SusKutusu::BaslikCizgisi)
                baslik << c.kutu;
            else if (c.tur == SusKutusu::DipnotCizgisi)
                dipnot << c.kutu;
        }
        for (const Hap& h : s.haplar)
            haplar << h.kutu;
        // Eklenen kitap (Görev 8; resmin kendisini Görev 9 çizer): başlık hücresi dolguları, resim kutuları (soluk
        // çerçeve), tablo ve alıntı çizgileri. Çizgi orta hattından kalınlığı kadar dikdörtgen.
        if (!s.dolgular.isEmpty())
            kok->appendChildNode(dikdortgenler(s.dolgular, vurgu(boyaAlfasi)));
        resimDugumleri_.clear();    // eski kökle silindi
        resimKabi_ = new QSGNode;   // resimler ve yer tutucuları (aşağıda, resimKirli_)
        kok->appendChildNode(resimKabi_);
        if (!s.cizgiler.isEmpty()) {
            // 1 px tablo ve kart çizgileri `cizgi`; 2 px alıntı çubuğu şiirin çizgisi gibi vurguCizgisi (cizgi kâğıtta
            // seçilmiyordu).
            QList<QRectF> ince, kalin;
            for (const SusCizgisi& c : s.cizgiler) {
                const QLineF& d = c.cizgi;
                const qreal y = c.kalinlik / 2;
                (c.kalinlik > 1 ? kalin : ince)
                    << (d.x1() == d.x2() ? QRectF(d.x1() - y, std::min(d.y1(), d.y2()), c.kalinlik, std::abs(d.dy()))
                                         : QRectF(std::min(d.x1(), d.x2()), d.y1() - y, std::abs(d.dx()), c.kalinlik));
            }
            if (!ince.isEmpty())
                kok->appendChildNode(dikdortgenler(ince, renkler.cizgi));
            if (!kalin.isEmpty())
                kok->appendChildNode(dikdortgenler(kalin, renkler.vurguCizgisi));
        }
        if (!siir.isEmpty())
            kok->appendChildNode(dikdortgenler(siir, renkler.vurguCizgisi));
        if (!baslik.isEmpty())
            kok->appendChildNode(dikdortgenler(baslik, renkler.vurgu));
        if (!dipnot.isEmpty())
            kok->appendChildNode(dikdortgenler(dipnot, renkler.cizgi));
        if (!haplar.isEmpty())
            kok->appendChildNode(hapKutulari(haplar, renkler.yumusakVurgu, HAP_KOSESI, window()->effectiveDevicePixelRatio()));
        QSGTextNode* yazi = yaziDugumu(renkler.yazi);
        for (const SatirParcasi& p : s.parcalar) {
            // QSGTextNode::addTextLayout const olmayan düzen ister; düzen burada değiştirilmez (yalnız glif okunur).
            // Düzene aynı anda erişilmez: çizim iş parçacığı GUI beklerken (sahne eşitlemesi) çalışır, iş parçacıkları
            // düzeni GUI'ye verdikten sonra bir daha dokunmaz.
            yazi->addTextLayout(p.konum, const_cast<QTextLayout*>(p.duzen.get()), -1, -1, p.ilkSatir, p.satirSayisi);
        }
        for (const EkMetin& m : s.ekMetinler)
            yazi->addTextLayout(m.konum, const_cast<QTextLayout*>(m.duzen.get()), -1, -1, m.ilkSatir, m.satirSayisi);
        for (const Hap& h : s.haplar)
            yazi->addTextLayout(h.konum, const_cast<QTextLayout*>(h.yazi.get()));
        for (const SusYazisi& y : s.susYazilari)   // rengi düzenin biçiminde (liste işareti gövde, sayfa işareti soluk)
            yazi->addTextLayout(y.konum, const_cast<QTextLayout*>(y.duzen.get()));
        kok->appendChildNode(yazi);
        kok->appendChildNode(new QSGNode);   // üstüne gelinen hap (son çocuk)
        kirli_ = false;
        susKirli_ = hapKirli_ = resimKirli_ = true;
        dugumKurulumu_.fetch_add(1, std::memory_order_relaxed);
    }

    if (susKirli_) {
        QSGNode* sus = kok->firstChild();
        while (QSGNode* c = sus->firstChild()) {
            sus->removeChildNode(c);
            delete c;
        }
        // Vurgular (yazı okunur kalır), üstlerinde arama, seçim ve seçili sözün dolgusu; sonra kullanıcının alt çizgileri.
        const auto ekle = [sus](const QList<QRectF>& l, const QColor& renk) {
            sus->appendChildNode(dikdortgenler(l, renk));
        };
        const OkuyucuPaleti palet = OkuyucuPaleti::al(tema->okumaTemasi(), risale_);
        const QColor zemin = palet.yuzey;
        QList<VurguCizimi> dolgular = dolguParcalari(veri_.vurgular, zemin, {renkler.yazi, renkler.vurgulu},
                                                     tema->okumaKoyu());
        renkRenk(dolgular, false, ekle);
        // Soluk dolgunun rengi belli olsun (Görev 9b; m8: açık temalarda da, 1 px): vurgunun altında ince, doygun çizgi
        // (vurgu notunun kartıyla aynı renk). Yazının karşıtlığına dokunmaz; eskiden yeniye, en yeni üstte.
        for (const auto& [kutu, renk] : doygunCizgiler(veri_.vurgular, tema->okumaKoyu()))
            ekle({kutu}, renk);
        const auto dolgu = [&](const QList<QRectF>& l, const QColor& renk, qreal yaricap) {
            if (l.isEmpty())
                return;
            sus->appendChildNode(yaricap > 0 ? yuvarlakDikdortgenler(l, renk, yaricap) : dikdortgenler(l, renk));
            for (const QRectF& r : l) {
                VurguCizimi z;
                z.kutu = r;
                z.renk = renk;
                dolgular << z;   // üstündeki lügat kesiğinin zemini
            }
        };
        // Okudukça solan kelimeler: adımı eşit olanlar tek düğüm. Yazısı ya da altındaki vurgu yüzünden başlangıcı düşen
        // kelimenin bütün adımları birlikte düşer: aralarındaki oran kalır.
        // Kullanıcının vurgusu karşıtlık sınırını tek başına doldurabilir; üstündeki kelimenin izi yazıyı bir parça daha soldurur.
        // İlk üç temada iz %5 (görüntüleri değişmez), yenilerde %2: kırmızı yazı 4,25'in altına inmez.
        const float enAzIz = tema->okumaTemasi() > OkuyucuPaleti::KARANLIK ? 0.02f : 0.05f;
        QList<std::pair<QColor, QList<QRectF>>> solanlar;
        for (const SolmaCizimi& k : std::as_const(veri_.solma)) {
            if (k.adim >= kelime_solma::YALNIZ_ISARET)
                continue;
            const QColor yazi = k.yazi.isValid() ? k.yazi : renkler.yazi;
            QColor renk = okunurDolgu(palet.solma, zemin, {yazi});
            for (const VurguCizimi& z : std::as_const(dolgular))
                if (z.kutu.intersects(k.kutu))
                    renk = okunurDolgu(renk, ustune(z.renk, zemin), {yazi}, enAzIz);
            renk.setAlphaF(renk.alphaF() * float(kelime_solma::YALNIZ_ISARET - k.adim) / kelime_solma::YALNIZ_ISARET);
            const auto ayni = std::ranges::find(solanlar, renk, &std::pair<QColor, QList<QRectF>>::first);
            if (ayni == solanlar.end())
                solanlar.append({renk, {k.kutu}});
            else
                ayni->second << k.kutu;
        }
        for (const auto& [renk, kutular] : std::as_const(solanlar))
            dolgu(kutular, renk, 3);
        dolgu(veri_.isaret, tema->isaret(), 3);
        dolgu(veri_.secim, vurgu(0.28), 0);
        dolgu(veri_.secili, vurgu(boyaAlfasi), 3);
        renkRenk(veri_.vurgular, true, ekle);
        // Lügat çizgileri dolguların üstünde; dolguda seçilmeyen kesik yazı renginde.
        QList<QRectF> lugat, lugatYazi;
        const double kagitta = karsitlik(renkler.anlamCizgisi, zemin);
        // Kullanıcının alt çizgisine değen sözün kesiği onun en az 2 px altına iner; ötekiler yerinde (sitedeki gibi).
        const auto altCizgininAltina = [this](qreal y, qreal x1, qreal x2) {
            for (const VurguCizimi& z : veri_.vurgular)
                if (z.altCizgi && z.satir.top() <= y && y <= z.satir.bottom() && z.kutu.left() < x2 && z.kutu.right() > x1)
                    y = std::max(y, std::ceil(z.kutu.bottom() + 2));
            return y;
        };
        // Renk soluyorsa bakılmış kelimelerin kesiği yoktur (yerine dolgu); anlamı olan sözün çizgisi solmaz.
        QList<QLineF> cizgiler = (veri_.solmali ? veri_.bolum->anlamCizgileri : veri_.bolum->lugatCizgileri).value(veri_.alt);
        for (QLineF& c : cizgiler)
            c.translate(0, altCizgininAltina(c.y1(), c.x1(), c.x2()) - c.y1());
        // Rengi biten kelimenin kırmızı işareti: aynı sözün kesiğinin de altında.
        QList<QRectF> bitenler;
        for (const SolmaCizimi& k : std::as_const(veri_.solma)) {
            if (k.adim < kelime_solma::YALNIZ_ISARET)
                continue;
            QRectF r = k.kutu;
            r.moveTop(altCizgininAltina(r.top(), r.left(), r.right()));
            for (const QLineF& c : std::as_const(cizgiler))
                if (c.x1() < r.right() && c.x2() > r.left() && std::abs(c.y1() - r.top()) < r.height() + 1)
                    r.moveTop(c.y1() + 3);
            bitenler << r;
        }
        if (!bitenler.isEmpty())
            sus->appendChildNode(yuvarlakDikdortgenler(bitenler, renkler.vurgulu, 1));
        for (const QRectF& k : kesikler(cizgiler)) {
            QColor alti = zemin;
            for (const VurguCizimi& z : dolgular)
                if (z.kutu.intersects(k))
                    alti = ustune(z.renk, alti);
            (karsitlik(renkler.anlamCizgisi, alti) >= std::min(3.0, 0.8 * kagitta) ? lugat : lugatYazi) << k;
        }
        if (!lugat.isEmpty())
            ekle(lugat, renkler.anlamCizgisi);
        if (!lugatYazi.isEmpty())
            ekle(lugatYazi, renkler.yazi);
        if (!veri_.secili.isEmpty()) {
            QList<QRectF> tabanlar;
            for (const QRectF& r : veri_.secili)
                tabanlar << seciliHalkaTabani(r, boundingRect());
            sus->appendChildNode(halkalar(tabanlar, renkler.vurgu, 3, 1, SECILI_HALKA_DISI));
        }
        susKirli_ = false;
        susKurulumu_.fetch_add(1, std::memory_order_relaxed);
    }
    if (resimKirli_ && resimKabi_) {
        // Değişmeyen resmin düğümü (ve dokusu) korunur: yalnız gelen ya da giden resim yüklenir.
        QHash<qint64, QSGNode*> eskiler = std::move(resimDugumleri_);
        resimDugumleri_.clear();
        QSet<QSGNode*> korunan;
        for (QSGNode* d : std::as_const(eskiler))
            korunan.insert(d);
        while (QSGNode* c = resimKabi_->firstChild()) {
            resimKabi_->removeChildNode(c);
            if (!korunan.contains(c))
                delete c;
        }
        // Çözülmüş resim kendi kutusunda; bekleyen ve çözülemeyen resim yer tutucusu (yumuşak zemin, soluk çerçeve),
        // çözülemeyende ortasında "Resim gösterilemiyor" + alt.
        QList<QRectF> zemin, cerceve;
        QSGTextNode* yerTutucuYazisi = nullptr;
        for (qsizetype i = 0; i < s.resimler.size(); ++i) {
            const ResimYeri& r = s.resimler[i];
            const CizilenResim c = i < resimler_.size() ? resimler_[i] : CizilenResim{QImage(), r.yol.isEmpty(), QString()};
            if (!c.resim.isNull()) {
                const qint64 anahtar = c.resim.cacheKey();
                auto* d = static_cast<QSGImageNode*>(eskiler.take(anahtar));
                if (!d || resimDugumleri_.contains(anahtar)) {
                    if (d)
                        eskiler.insert(anahtar, d);   // aynı resim sayfada iki kez: ikincisine yeni düğüm
                    d = window()->createImageNode();
                    d->setTexture(window()->createTextureFromImage(c.resim));
                    d->setOwnsTexture(true);
                    d->setFiltering(QSGTexture::Linear);
                }
                d->setRect(r.kutu);
                resimKabi_->appendChildNode(d);
                if (!resimDugumleri_.contains(anahtar))
                    resimDugumleri_.insert(anahtar, d);
                continue;
            }
            const QRectF k = r.kutu;
            zemin << k;
            cerceve << QRectF(k.left(), k.top(), k.width(), 1) << QRectF(k.left(), k.bottom() - 1, k.width(), 1)
                    << QRectF(k.left(), k.top() + 1, 1, k.height() - 2) << QRectF(k.right() - 1, k.top() + 1, 1, k.height() - 2);
            if (c.basarisiz && r.yerTutucuYazisi) {
                if (!yerTutucuYazisi)
                    yerTutucuYazisi = yaziDugumu(renkler.yazi);   // renk düzenin biçiminde (soluk)
                yerTutucuYazisi->addTextLayout(k.topLeft() + r.yerTutucuKonumu, const_cast<QTextLayout*>(r.yerTutucuYazisi.get()));
            }
        }
        if (!zemin.isEmpty()) {
            QColor yumusak = renkler.yumusakVurgu;
            yumusak.setAlphaF(0.6f);
            resimKabi_->prependChildNode(dikdortgenler(zemin, yumusak));
            QColor soluk = renkler.soluk;
            soluk.setAlphaF(tema->okumaKoyu() ? 0.3f : 0.45f);   // koyu kâğıtta soluk çerçeve daha çok seçiliyor
            resimKabi_->appendChildNode(dikdortgenler(cerceve, soluk));
        }
        if (yerTutucuYazisi)
            resimKabi_->appendChildNode(yerTutucuYazisi);
        qDeleteAll(eskiler);   // sayfadan çıkan resimlerin düğümleri (ayrılmışlardı)
        resimKirli_ = false;
    }
    if (hapKirli_) {
        QSGNode* ust = kok->lastChild();
        while (QSGNode* c = ust->firstChild()) {
            ust->removeChildNode(c);
            delete c;
        }
        for (const Hap& h : s.haplar) {
            if (h.bas != vurguluHap_)
                continue;
            ust->appendChildNode(hapKutulari({h.kutu}, renkler.vurgu, HAP_KOSESI, window()->effectiveDevicePixelRatio()));
            // Aynı yazı kâğıt renginde: düzenin biçimi (vurgu) çıkarılır, rengi düğüm verir.
            QTextLayout rakam(h.yazi->text(), h.yazi->font());
            rakam.setTextOption(h.yazi->textOption());
            rakam.beginLayout();
            rakam.createLine();
            rakam.endLayout();
            QSGTextNode* yazi = yaziDugumu(OkuyucuPaleti::al(tema->okumaTemasi(), risale_).yuzey);
            yazi->addTextLayout(h.konum, &rakam);
            ust->appendChildNode(yazi);
        }
        hapKirli_ = false;
    }
    sonCizimSuresi_.store(sure.nsecsElapsed(), std::memory_order_relaxed);
    return kok;
}

QList<std::pair<QRectF, QColor>> SayfaOgesi::doygunCizgiler(const QList<VurguCizimi>& vurgular, bool koyu)
{
    const qreal kalin = koyu ? DOYGUN_CIZGI : DOYGUN_CIZGI_ACIK;
    QList<std::pair<QRectF, QColor>> l;
    for (auto z = vurgular.crbegin(); z != vurgular.crend(); ++z)
        if (!z->altCizgi)
            if (const std::optional<int> yuva = renkYuvasi(z->renk.name(QColor::HexRgb)))
                l.append({QRectF(z->kutu.left(), z->kutu.bottom() - kalin, z->kutu.width(), kalin), vurguKenarRengi(*yuva, koyu)});
    return l;
}

} // namespace kelam
