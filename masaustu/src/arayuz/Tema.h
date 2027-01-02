#pragma once

// Buzlu Cam teması: palet herkul.org'un değişkenleri (docs/superpowers/specs/2026-12-16-okuma-duzeni-design.md);
// CSS → Qt eşlemesi aynı (tuval artık paletin kaynağı değil; `t04` açık, `t11` koyu adları kaldı):
//   - renkler rgba(r,g,b,a) → QColor (alfa a);
//   - desen `radial-gradient(circle at x% y%, renk 0, transparent d%)` → RadyalLeke{merkez (x,y)/100, renk, d/100};
//   - bulanik `blur(22px) saturate(150%)` → bulaniklik 22 (CSS blur değeri Gauss σ'dır), doygunluk 1.5;
//   - golge `0 12px 32px renk` → golgeY 12, golgeBulanik 32 (CSS gölge bulanıklığı = 2σ), golgeRenk.
// Tema QML tekilidir (ornek() ile C++ ile paylaşılır); Ayarlar::temaKipi'ni ve sistemin koyu/açık kipini
// (sistemKoyuAyarla, Main.qml Qt.styleHints.colorScheme'den verir) izler. Renk değişikliği `degisti`, kitap
// yazısı değişikliği `kitapYazisiDegisti` yayar (arka plan yalnız ilkinde yeniden çizilir).
// Okuma ekranı (ve oradan açılan İçindekiler, Notlar) üstteyken (okumaCercevesi; Gezgin verir) çerçeve uygulamanın değil
// etkin okuma temasınındır: Aydınlık ve Sepya → açık, Karanlık → koyu palet; öteki beşi kendi paletinden (TemaDegerleri::okuma).

#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/YaziTipleri.h"

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <array>

class QJSEngine;
class QQmlEngine;

namespace kelam {

class Ayarlar;

// CSS: `radial-gradient(circle at <merkez.x*100>% <merkez.y*100>%, <renk> 0, transparent <durak*100>%)`;
// yarıçap farthest-corner (başvuru kutusunun en uzak köşesi), renk alfası 0'dan durağa doğrusal düşer.
struct RadyalLeke {
    QPointF merkez;   // başvuru kutusuna göre oran (0..1)
    QColor renk;
    qreal durak = 0;  // yarıçapa oran
};

// CSS `box-shadow: 0 <y>px <bulanik>px <renk>` katmanı.
struct GolgeKatmani {
    qreal y = 0;
    qreal bulanik = 0;
    QColor renk;
};

// Okuyucu paleti (herkul.org `.reader-scope`; araştırma raporu §1.3): okuma alanının (kâğıt, zemin, metin) renkleri.
// Sekiz okuma teması: sitenin üçü ve bizim beşimiz (tasarım 2027-01-01 §3). `risale` Risale'nin sıcak tonu (yalnız vurgu, güçlü vurgu,
// yumuşak vurgu, vurgu çizgisi değişir).
struct OkuyucuPaleti {
    // Okuma temaları (Ayarlar.okumaTemasi; kayıtlı değerdir, değişmez).
    static constexpr int AYDINLIK = 0, SEPYA = 1, KARANLIK = 2, PARSOMEN = 3, ADACAYI = 4, KUL = 5, KESTANE = 6, GECE = 7;
    static constexpr int SAYI = 8;
    static constexpr std::array<int, SAYI> SIRA{AYDINLIK, SEPYA, ADACAYI, KUL, PARSOMEN, KARANLIK, KESTANE, GECE};   // gösterim: açıktan koyuya
    QColor sayfa, yuzey, ic, cizgi, yumusakCizgi, murekkep, govde, soluk, cokSoluk, silik;
    QColor vurgu, gucluVurgu, yumusakVurgu, vurguCizgisi, vurgulu, anlamCizgisi;
    QColor solma;   // okudukça solan kelimenin tam rengi (vurgu, yarı saydam); adımları bunun ¾, ½, ¼'ü
    QColor vurguYazi;    // vurgu dolgulu (birincil) düğmenin yazısı; sitede yok, uygulama eki (Bağlantı taslağı)
    bool koyu = false;   // Karanlık, Kestane, Gece

    static OkuyucuPaleti al(int okumaTemasi, bool risale = false);
    static QString ad(int tema);
    static constexpr bool koyuMu(int tema) { return tema == KARANLIK || tema == KESTANE || tema == GECE; }
    QVariantMap sozluk() const;   // QML için; anahtarlar alan adları
};

struct TemaDegerleri {
    QColor zemin;
    QList<RadyalLeke> desen;   // CSS sırası: ilk leke en üstte
    QColor yuzey, yuzey2, murekkep, soluk, vurgu, vurguYazi, cizgi;
    QColor icYuzey, yumusakCizgi, dahaSoluk, enSoluk, gucluVurgu, yumusakVurgu, vurguCizgisi;
    QList<GolgeKatmani> kartGolgesi;   // herkul.org: iki katmanlı kart gölgesi
    qreal kalin = 1, yaricap = 18, bulaniklik = 22, doygunluk = 1.5;
    QColor golgeRenk;   // tek katmanlı eski gölge (KutuGolgesi, Goruntuler): kart gölgesinin ikinci katmanı
    qreal golgeY = 6, golgeBulanik = 16;
    qreal metin = 20, satir = 1.8;
    QColor boya, isaret, ust, ustYazi, kagit, kagitYazi, kagitSoluk;
    QList<QColor> kapaklar;
    QColor kapakYazi;
    // Tuvalde olmayan, masaüstünün eklediği belirteçler: hata metni/kenarı (Bağlan; iki temada ≥ 4.5 kontrast) ve
    // alan yer tutucusu (tarayıcının varsayılanı #757575; tuvaldeki arama alanından ölçüldü). bagli: sözlük bağlantı
    // noktası (EkranLugat'taki #2E9E5B, iki temada aynı).
    QColor hata, yerTutucu, bagli;
    int baslikAgirlik = 700;   // baslikFont ağırlığı; başlık harf aralığı -0.01em

    static TemaDegerleri t04();
    static TemaDegerleri t11();
    // Okuma ekranının çerçevesi: Aydınlık ve Sepya t04, Karanlık t11, öteki beş tema kendi okuyucu paletinden.
    static TemaDegerleri okuma(int tema);
    void lekeleriBoya(const OkuyucuPaleti& p);   // desenin renkleri okuyucu paletinden (yer ve durak aynı)
};

class Tema : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool koyu READ koyu NOTIFY degisti)   // çerçevenin kipi (okumaCercevesi iken okuma temasınınki)
    Q_PROPERTY(bool okumaCercevesi READ okumaCercevesi WRITE okumaCercevesiAyarla NOTIFY okumaCercevesiDegisti)
    Q_PROPERTY(QColor zemin READ zemin NOTIFY degisti)
    Q_PROPERTY(QColor yuzey READ yuzey NOTIFY degisti)
    Q_PROPERTY(QColor yuzey2 READ yuzey2 NOTIFY degisti)
    Q_PROPERTY(QColor murekkep READ murekkep NOTIFY degisti)
    Q_PROPERTY(QColor soluk READ soluk NOTIFY degisti)
    Q_PROPERTY(QColor vurgu READ vurgu NOTIFY degisti)
    Q_PROPERTY(QColor vurguYazi READ vurguYazi NOTIFY degisti)
    Q_PROPERTY(QColor cizgi READ cizgi NOTIFY degisti)
    Q_PROPERTY(QColor icYuzey READ icYuzey NOTIFY degisti)
    Q_PROPERTY(QColor yumusakCizgi READ yumusakCizgi NOTIFY degisti)
    Q_PROPERTY(QColor dahaSoluk READ dahaSoluk NOTIFY degisti)
    Q_PROPERTY(QColor enSoluk READ enSoluk NOTIFY degisti)
    Q_PROPERTY(QColor gucluVurgu READ gucluVurgu NOTIFY degisti)
    Q_PROPERTY(QColor yumusakVurgu READ yumusakVurgu NOTIFY degisti)
    Q_PROPERTY(QColor vurguCizgisi READ vurguCizgisi NOTIFY degisti)
    // Gölge katmanları: öğeler {y, bulanik, renk}.
    // Okuma alanı: etkin okuma teması (OkuyucuPaleti) ve okuyucu paleti (OkuyucuPaleti::sozluk).
    Q_PROPERTY(int okumaTemasi READ okumaTemasi NOTIFY okumaTemasiDegisti)
    Q_PROPERTY(QVariantMap okuyucu READ okuyucu NOTIFY okumaTemasiDegisti)
    Q_PROPERTY(QVariantMap okuyucuRisale READ okuyucuRisale NOTIFY okumaTemasiDegisti)
    Q_PROPERTY(QVariantList kartGolgesi READ kartGolgesi NOTIFY degisti)
    Q_PROPERTY(qreal kalin READ kalin NOTIFY degisti)
    Q_PROPERTY(qreal yaricap READ yaricap NOTIFY degisti)
    Q_PROPERTY(qreal bulaniklik READ bulaniklik NOTIFY degisti)
    Q_PROPERTY(qreal doygunluk READ doygunluk NOTIFY degisti)
    Q_PROPERTY(QColor golgeRenk READ golgeRenk NOTIFY degisti)
    Q_PROPERTY(qreal golgeY READ golgeY NOTIFY degisti)
    Q_PROPERTY(qreal golgeBulanik READ golgeBulanik NOTIFY degisti)
    Q_PROPERTY(qreal metin READ metin NOTIFY degisti)
    Q_PROPERTY(qreal satir READ satir NOTIFY degisti)
    Q_PROPERTY(QColor boya READ boya NOTIFY degisti)
    Q_PROPERTY(QColor isaret READ isaret NOTIFY degisti)
    Q_PROPERTY(QColor ust READ ust NOTIFY degisti)
    Q_PROPERTY(QColor ustYazi READ ustYazi NOTIFY degisti)
    Q_PROPERTY(QColor kagit READ kagit NOTIFY degisti)
    Q_PROPERTY(QColor kagitYazi READ kagitYazi NOTIFY degisti)
    Q_PROPERTY(QColor kagitSoluk READ kagitSoluk NOTIFY degisti)
    Q_PROPERTY(QVariantList kapaklar READ kapaklar NOTIFY degisti)
    Q_PROPERTY(QColor kapakYazi READ kapakYazi NOTIFY degisti)
    Q_PROPERTY(QColor hata READ hata NOTIFY degisti)
    Q_PROPERTY(QColor yerTutucu READ yerTutucu NOTIFY degisti)
    Q_PROPERTY(QColor bagli READ bagli NOTIFY degisti)
    Q_PROPERTY(int baslikAgirlik READ baslikAgirlik NOTIFY degisti)
    Q_PROPERTY(QString arayuzAilesi READ arayuzAilesi CONSTANT)
    Q_PROPERTY(QString govdeAilesi READ govdeAilesi NOTIFY kitapYazisiDegisti)
    // Gövde yazısı değişken eksenleri: wght (Literata, Lora) ve opsz (yalnız Literata); Herkul Souven'de ikisi de yok.
    Q_PROPERTY(bool govdeEksenli READ govdeEksenli NOTIFY kitapYazisiDegisti)
    Q_PROPERTY(bool govdeOptikBoy READ govdeOptikBoy NOTIFY kitapYazisiDegisti)
    Q_PROPERTY(QString arapcaAilesi READ arapcaAilesi CONSTANT)   // Herkul (Shaikh Hamdullah) Mushaf
    // Ayarlar › Tema örnekleri (seçili temadan bağımsız): {acik, koyu} = t04 / t11 `kagit` kendi `zemin`i üstünde
    // (opak; yarı saydam kâğıt öbür temanın camı üstünde yanlış görünürdü).
    Q_PROPERTY(QVariantMap ornekler READ ornekler CONSTANT)
    // Okuma temaları açıktan koyuya: [{tema, ad, koyu, zemin (kâğıt), yazi, cerceve (örneğin kenarı)}].
    Q_PROPERTY(QVariantList okumaTemalari READ okumaTemalari CONSTANT)

public:
    static Tema* ornek();                                  // Ayarlar::ornek()'i izler
    static Tema* create(QQmlEngine*, QJSEngine*);          // QML tekil fabrikası → ornek()
    explicit Tema(Ayarlar* ayarlar, QObject* ebeveyn = nullptr);   // sınamalar için

    // Sistem koyu kipte mi (temaKipi 2 iken uygulanır).
    Q_INVOKABLE void sistemKoyuAyarla(bool koyu);

    const TemaDegerleri& degerler() const { return d_; }
    bool koyu() const { return koyu_; }
    bool okumaCercevesi() const { return okumaCercevesi_; }
    void okumaCercevesiAyarla(bool izle);
    // Dizgiciye giden kâğıt renkleri, okuyucu paletinin aynı adlı rolleri (yazi = govde, soluk = cokSoluk; ikincil ve
    // altyazi = soluk, altyazı bağlantı panelinin önizlemesiyle aynı, Ruling B34).
    // risale: Risale'nin sıcak vurgusu.
    SayfaRenkleri sayfaRenkleri(bool risale = false) const;
    GovdeYazisi govdeYazisi() const;

#define KELAM_TEMA_ALANI(tur, ad) \
    tur ad() const { return d_.ad; }
    KELAM_TEMA_ALANI(QColor, zemin)
    KELAM_TEMA_ALANI(QColor, yuzey)
    KELAM_TEMA_ALANI(QColor, yuzey2)
    KELAM_TEMA_ALANI(QColor, murekkep)
    KELAM_TEMA_ALANI(QColor, soluk)
    KELAM_TEMA_ALANI(QColor, vurgu)
    KELAM_TEMA_ALANI(QColor, vurguYazi)
    KELAM_TEMA_ALANI(QColor, cizgi)
    KELAM_TEMA_ALANI(QColor, icYuzey)
    KELAM_TEMA_ALANI(QColor, yumusakCizgi)
    KELAM_TEMA_ALANI(QColor, dahaSoluk)
    KELAM_TEMA_ALANI(QColor, enSoluk)
    KELAM_TEMA_ALANI(QColor, gucluVurgu)
    KELAM_TEMA_ALANI(QColor, yumusakVurgu)
    KELAM_TEMA_ALANI(QColor, vurguCizgisi)
    KELAM_TEMA_ALANI(qreal, kalin)
    KELAM_TEMA_ALANI(qreal, yaricap)
    KELAM_TEMA_ALANI(qreal, bulaniklik)
    KELAM_TEMA_ALANI(qreal, doygunluk)
    KELAM_TEMA_ALANI(QColor, golgeRenk)
    KELAM_TEMA_ALANI(qreal, golgeY)
    KELAM_TEMA_ALANI(qreal, golgeBulanik)
    KELAM_TEMA_ALANI(qreal, metin)
    KELAM_TEMA_ALANI(qreal, satir)
    KELAM_TEMA_ALANI(QColor, boya)
    KELAM_TEMA_ALANI(QColor, isaret)
    KELAM_TEMA_ALANI(QColor, ust)
    KELAM_TEMA_ALANI(QColor, ustYazi)
    KELAM_TEMA_ALANI(QColor, kagit)
    KELAM_TEMA_ALANI(QColor, kagitYazi)
    KELAM_TEMA_ALANI(QColor, kagitSoluk)
    KELAM_TEMA_ALANI(QColor, kapakYazi)
    KELAM_TEMA_ALANI(QColor, hata)
    KELAM_TEMA_ALANI(QColor, yerTutucu)
    KELAM_TEMA_ALANI(QColor, bagli)
    KELAM_TEMA_ALANI(int, baslikAgirlik)
#undef KELAM_TEMA_ALANI
    QVariantList kapaklar() const;
    int okumaTemasi() const { return okuma_; }
    bool okumaKoyu() const { return OkuyucuPaleti::koyuMu(okuma_); }   // vurgular kâğıdın üstünde: okuma temasını izler
    OkuyucuPaleti okuyucuPaleti(bool risale = false) const { return OkuyucuPaleti::al(okuma_, risale); }
    QVariantMap okuyucu() const { return okuyucuPaleti(false).sozluk(); }
    QVariantMap okuyucuRisale() const { return okuyucuPaleti(true).sozluk(); }
    QVariantList kartGolgesi() const;
    QVariantMap ornekler() const;
    QVariantList okumaTemalari() const;
    Q_INVOKABLE static int komsuOkumaTemasi(int tema, int yon);   // okumaTemalari sırasında komşu (yon ±1); uçta kendisi
    QString arayuzAilesi() const;
    QString govdeAilesi() const;
    // Ayarlar.kitapYazisi değerinin (0..2) ailesi: Aa panelinde her yazı kendi örneğiyle.
    Q_INVOKABLE static QString yaziAilesi(int kitapYazisi);
    bool govdeEksenli() const;
    bool govdeOptikBoy() const;
    QString arapcaAilesi() const;

signals:
    // Renkler/ölçüler (açık ↔ koyu). ArkaPlan yeniden çizilir, cam kopyaları yeniden alınır.
    void degisti();
    // Yalnız kitap yazısı (govdeAilesi, govdeYazisi); arka plan ve cam etkilenmez.
    void kitapYazisiDegisti();
    // Okuma teması (Ayarlar.okumaTemasi ya da izlenen açık/koyu kip) değişti. Çerçeve de değiştiyse (`degisti`) ikisi
    // aynı anda yayılır; değerlerin hepsi yayından önce yenidir.
    void okumaTemasiDegisti();
    void okumaCercevesiDegisti();

private:
    void guncelle();
    bool uygulamaKoyu() const;
    int etkinOkumaTemasi() const;

    Ayarlar* ayarlar_;
    bool sistemKoyu_ = false;
    bool okumaCercevesi_ = false;
    bool koyu_ = false;
    int cerceve_ = 0;   // çerçevenin paleti: OkuyucuPaleti teması (uygulama çerçevesi açık 0, koyu 2)
    int kitapYazisi_ = 2;
    int okuma_ = 0;
    TemaDegerleri d_;
};

} // namespace kelam
