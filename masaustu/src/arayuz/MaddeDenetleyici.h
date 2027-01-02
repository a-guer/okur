#pragma once

// Büyük pencerenin denetleyicisi (QML MaddeDenetleyici; Android BuyukPencereTutucu + maddeIcerigiYukle) ve TDV
// metnindeki kelimenin küçük penceresi.
//
// ac(site, maddeId, say): pencere hemen "yukleniyor" ile açılır; içerik SozlukVekili::maddeYukle ile istenir (say ise
// ÖNCE sayılır, SONRA yüklenir: TDV tam metni böylece sabit yazılır). Lügat paneli say = true, Kelimeler ekranı false
// ile açar. yenidenDene saymadan yeniden yükler. Her yükleme yeni istek kimliği alır: eski isteğin geç cevabı yeni
// pencereyi ezmez, kapatılmış pencereyi açmaz.
//
// Sonuç (Android maddeIcerigiYukle): TDV Tamam → "hazir", tam = true; Yok → "yok"; Ulaşılamadı → görünen özette o
// maddenin sözcüğü (tdvSozcugu) varsa ve tdvBaslik'i doluysa "hazir", tam = false, öğeler yalnız kısa tanım (boşsa
// hiç); değilse "hata". Kubbealtı Tamam → "hazir"; Yok → "yok"; Ulaşılamadı → "hata". TDV ayrıştırması ve paragraf
// bölme sözlük iş parçacığında yapılmış gelir (SozlukServisi → TdvGorunumu); burada yalnız QVariant'a çevrilir.
//
// kelimeBak(oge, konum): TDV öğesinin düz metninde (ogeler[oge].duz) konumdaki kelimeye kayıtsız bakar (iz bırakmaz:
// bakış, sözcük, sayı yazılmaz; Sözlük II kuralı); sonuç küçük pencerede yalnız Kubbealtı satırlarıyla
// (pencereSatirlari(yalnizKubbealti = true)) gösterilir.

#include "cekirdek/sozluk/SozlukModelleri.h"
#include "cekirdek/sozluk/TdvHtml.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class SozlukVekili;
class SureIzleyici;

class MaddeDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool acik READ acik NOTIFY degisti)
    Q_PROPERTY(QString site READ site NOTIFY degisti)          // "tdv" | "kubbealti"
    Q_PROPERTY(QString maddeId READ maddeId NOTIFY degisti)
    // "yukleniyor" | "hazir" | "yok" | "hata"; kapalıyken boş
    Q_PROPERTY(QString durum READ durum NOTIFY degisti)
    Q_PROPERTY(QString baslik READ baslik NOTIFY degisti)
    Q_PROPERTY(QString arapca READ arapca NOTIFY degisti)      // yoksa boş
    Q_PROPERTY(QString url READ url NOTIFY degisti)            // TDV sayfası; Kubbealtı ve kısa tanımda boş
    Q_PROPERTY(bool tam READ tam NOTIFY degisti)               // false: TDV tam metni yok, yalnız saklı kısa tanım
    // TDV: [{tur: "tanim"|"bolumBasligi"|"muellif"|"paragraf"|"bibliyografyaBasligi"|"bibliyografya"|"kunye", metin, duz}]
    // (paragraf/bibliyografya metni satır içi HTML; ötekiler düz metin); paragrafta ayrıca {bolumSira, paragraf}
    Q_PROPERTY(QVariantList ogeler READ ogeler NOTIFY degisti)
    // Kubbealtı: [{etiket: "Telaffuz"|"Köken"|"Gramer", deger}] (boşlar atlanır), giriş ve anlamlar [{no: "1.", metin}]
    Q_PROPERTY(QVariantList etiketler READ etiketler NOTIFY degisti)
    Q_PROPERTY(QString giris READ giris NOTIFY degisti)
    Q_PROPERTY(QVariantList anlamlar READ anlamlar NOTIFY degisti)
    // Kubbealtı maddesinin kökleri (kokSatirlari gibi, bütün anlamlarıyla): [{maddeId, etiket: "Kökü: …"|"Onun kökü: …", giris,
    // anlamlar [{no, metin}]}]; kapalı bağda giris ve anlamlar boş. Madde gösterildikten sonra gelir.
    Q_PROPERTY(QVariantList kokler READ kokler NOTIFY koklerDegisti)
    // Maddenin açılış sayısı (bütün cihazlar; görünen özetten, değişince yenilenir).
    Q_PROPERTY(int sayi READ sayi NOTIFY sayiDegisti)
    // TDV metnindeki kelimenin küçük penceresi: {acik, durum ("araniyor"|"sonuc"|"bulunamadi"|"ulasilamadi"), kelime,
    // satirlar: [{tur, baslik, etiket, metin, anlamlar, sayi}] (LugatDenetleyici.satirlar biçimi)}
    Q_PROPERTY(QVariantMap kucukPencere READ kucukPencere NOTIFY kucukPencereDegisti)

public:
    explicit MaddeDenetleyici(QObject* ebeveyn = nullptr);   // SozlukVekili::ornek()
    explicit MaddeDenetleyici(SozlukVekili* vekil, QObject* ebeveyn = nullptr);
    ~MaddeDenetleyici() override;
    void sureAyarla(SureIzleyici* sure);   // okuma süreleri; varsayılan kurucuda ornek()

    // site "tdv" | "kubbealti"; başka site ya da boş kimlik → hiçbir şey yapmaz.
    Q_INVOKABLE void ac(const QString& site, const QString& maddeId, bool say);
    Q_INVOKABLE void yenidenDene();   // açık maddeyi saymadan yeniden yükler
    Q_INVOKABLE void kapat();
    Q_INVOKABLE void kelimeBak(int oge, int konum);
    Q_INVOKABLE void kucukPencereyiKapat();

    bool acik() const { return acik_; }
    QString site() const { return site_; }
    QString maddeId() const { return maddeId_; }
    QString durum() const { return acik_ ? durum_ : QString(); }
    QString baslik() const { return baslik_; }
    QString arapca() const { return arapca_; }
    QString url() const { return url_; }
    bool tam() const { return tam_; }
    QVariantList ogeler() const { return ogeler_; }
    const QList<TdvOgesi>& tdvOgeleri() const { return tdvOgeleri_; }   // tam TDV metni (ogeler ile aynı sıra); yoksa boş
    QVariantList etiketler() const { return etiketler_; }
    QString giris() const { return giris_; }
    QVariantList anlamlar() const { return anlamlar_; }
    QVariantList kokler() const { return kokler_; }
    int sayi() const { return sayi_; }
    QVariantMap kucukPencere() const { return kucukPencere_; }

signals:
    void degisti();
    void koklerDegisti();
    void sayiDegisti();
    void kucukPencereDegisti();

private:
    void yukle(bool say);
    void icerigiBosalt();
    void bildir();   // degisti ve okuma süreleri: pencere açık mı, TDV metni görünüyor mu
    void tdvGeldi(quint64 istek, CevapTuru tur, const TdvGorunumu& g);
    void kubbealtiGeldi(quint64 istek, CevapTuru tur, const KubbealtiMadde& m);
    void bakildi(quint64 istek, const PencereDurumu& d);
    void koklerGeldi(quint64 istek, const QList<KokMaddesi>& kokler);
    void kokleriBirak();
    void sayiyiYenile();
    void kucukPencereKur(const QString& kelime, const PencereDurumu& d, const QList<KokMaddesi>& kokler = {});

    QPointer<SozlukVekili> vekil_;
    QPointer<SureIzleyici> sure_;
    bool ayniBakis_ = false;   // madde açılırken metni zaten görünüyordu (panelde, Kelimeler kartında)
    bool acik_ = false;
    QString site_, maddeId_, durum_;
    quint64 istek_ = 0;
    QString baslik_, arapca_, url_, giris_;
    bool tam_ = true;
    QVariantList ogeler_, etiketler_, anlamlar_;
    QList<TdvOgesi> tdvOgeleri_;
    int sayi_ = 0;

    QVariantList kokler_;
    quint64 kokIstegi_ = 0;

    quint64 kucukIstek_ = 0, kucukKokIstegi_ = 0;
    PencereDurumu kucukDurum_;   // kökü beklenen kelimenin sonucu
    QString kucukKelime_;
    QVariantMap kucukPencere_;
};

} // namespace kelam
