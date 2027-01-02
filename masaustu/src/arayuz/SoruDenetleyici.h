#pragma once

// TDV maddesinin kutusu (QML SoruDenetleyici; tasarım 2027-01-01 §3.1–3.2): yazdıkça maddede bulma ve "Sor"a (ya da soruda Enter'a)
// basılınca sunucuya soru. Yalnız MaddeDenetleyici'nin tam metni açıkken çalışır. Katlanmış metin ilk harfte bir kez kurulur. Madde
// değişince, kapanınca ya da kutuya yazılınca soru ve cevabı bırakılır; geç gelen cevap atılır. Soru saklanmaz.
//
// Yapay zekânın yazdığı hiçbir şey gösterilmez: ileti programın sabit metnidir, cevap maddenin kendi metnindeki vurgudur.
//
// genel (tasarım 2027-01-02; SozlukAramaKutusu): açık madde yoktur, soru bütün ansiklopediye sorulur. Maddede bulma ve vurgu çalışmaz;
// yer her gösterilişinde baskaMaddeAc yayılır. Cevap "baska"dır. Sözlük kapalıyken ya da bildirimi beklerken sorVar false'tur.
//
// vurgu: ekranda vurgulanacak tek yer ({oge, bas, son}; ogeler[oge].duz konumu, boşsa yok). Yer her seçilişinde (aynı yer yeniden
// seçilse de) yereGidilecek yayılır; pencere oraya kayar.

#include "cekirdek/sozluk/SozlukModelleri.h"
#include "cekirdek/sozluk/TdvBul.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

#include "arayuz/MaddeDenetleyici.h"

namespace kelam {

class SoruDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(kelam::MaddeDenetleyici* madde READ madde WRITE setMadde NOTIFY maddeDegisti)
    Q_PROPERTY(bool genel READ genel WRITE setGenel NOTIFY degisti)
    Q_PROPERTY(bool oneriYok READ oneriYok WRITE setOneriYok NOTIFY degisti)   // genel: bu harflerle başlayan madde bulunamadı
    Q_PROPERTY(QString metin READ metin WRITE setMetin NOTIFY degisti)
    Q_PROPERTY(int eslesmeSayisi READ eslesmeSayisi NOTIFY degisti)
    Q_PROPERTY(int eslesmeSirasi READ eslesmeSirasi NOTIFY degisti)   // 1'den; eşleşme yoksa 0
    Q_PROPERTY(bool araniyor READ araniyor NOTIFY degisti)            // aranacak kadar harf yazıldı
    Q_PROPERTY(bool soruGibi READ soruGibi NOTIFY degisti)            // yazılan soruya benziyor (soruMu)
    Q_PROPERTY(bool soruSozlu READ soruSozlu NOTIFY degisti)          // yalnız sözünden (eşleşme ya da öneri olmaması sayılmaz)
    Q_PROPERTY(QVariantMap vurgu READ vurgu NOTIFY degisti)

    Q_PROPERTY(bool sorVar READ sorVar NOTIFY degisti)           // sunucu soru cevaplıyor
    Q_PROPERTY(bool enterSorar READ enterSorar NOTIFY degisti)   // Enter sorar ("Sor" dolgulu); değilse sonraki yer
    // "bos" | "soruluyor" | "madde" (gösterilen yer açık maddede) | "baska" (başka maddede) | "yok" | "kelime" (yapay zekâsız, sözcük
    // aramasının yerleri; kendiliğinden gidilmez) | "hata" (cevap alınamadı; "bulunamadı" demek değildir)
    Q_PROPERTY(QString soruDurumu READ soruDurumu NOTIFY degisti)
    Q_PROPERTY(QString ileti READ ileti NOTIFY degisti)
    // Cevabın yerleri: [{slug, baslik, sira, paragraf, yazi: "MADDE · ara başlık", alinti}] (gösterim sırasıyla); yerSirasi: gösterilen (0'dan; yoksa -1).
    Q_PROPERTY(QVariantList yerler READ yerler NOTIFY degisti)
    Q_PROPERTY(int yerSirasi READ yerSirasi NOTIFY degisti)
    Q_PROPERTY(QString yerSayaci READ yerSayaci NOTIFY degisti)  // açık maddedeki yerler birden çoksa "1 / 3"; değilse boş
    Q_PROPERTY(QVariantList ayrica READ ayrica NOTIFY degisti)   // gösterilenden başka maddeler: [{yer, baslik}]

public:
    static constexpr int EN_UZUN = 300;   // sunucunun soru sınırı; kutuya da bu kadar yazılır
    static constexpr int EN_UZUN_BASLIK = 64;   // genel: daha uzunu aranacak başlık değil sorudur

    explicit SoruDenetleyici(QObject* ebeveyn = nullptr);   // SozlukVekili::ornek()
    explicit SoruDenetleyici(SozlukVekili* vekil, QObject* ebeveyn = nullptr);

    MaddeDenetleyici* madde() const { return madde_; }
    void setMadde(MaddeDenetleyici* madde);
    bool genel() const { return genel_; }
    void setGenel(bool genel);
    bool oneriYok() const { return oneriYok_; }
    void setOneriYok(bool yok);
    QString metin() const { return metin_; }
    void setMetin(const QString& metin);
    int eslesmeSayisi() const { return int(yerler_.size()); }
    int eslesmeSirasi() const { return yerler_.isEmpty() ? 0 : sira_ + 1; }
    bool araniyor() const;
    bool soruGibi() const;
    bool soruSozlu() const;
    QVariantMap vurgu() const;

    bool sorVar() const;
    bool enterSorar() const;
    QString soruDurumu() const;
    QString ileti() const;
    QVariantList yerler() const;
    int yerSirasi() const { return cevap_ ? cevapSirasi_ : -1; }
    QString yerSayaci() const;
    QVariantList ayrica() const;

    Q_INVOKABLE void sonraki() { ilerle(1); }   // cevap gösteriliyorsa onun yerlerinde, değilse eşleşmelerde; sondan başa döner
    Q_INVOKABLE void onceki() { ilerle(-1); }
    Q_INVOKABLE void temizle();
    Q_INVOKABLE void gir();      // Enter: enterSorar ise sor(), değilse sonraki()
    Q_INVOKABLE void sor();      // sürerken başka soru öncekini bırakır
    Q_INVOKABLE void vazgec();
    Q_INVOKABLE void yerSec(int i);
    // Başka pencerenin cevabı (baskaMaddeAc'ın verdiği yer): madde yüklenince o yer gösterilir. Boş harita bekleyeni bırakır.
    Q_INVOKABLE void hedefAyarla(const QVariantMap& yer);
    // Gösterilen yer, aynı maddeye dönülünce hedefAyarla'ya verilmek üzere (yoksa boş).
    Q_INVOKABLE QVariantMap gosterilen() const;

signals:
    void maddeDegisti();
    void degisti();
    void yereGidilecek(int oge, int bas, int son);
    // Gösterilecek yer açık maddede değil: {slug, baslik, cevap (opak), sira}. Pencere onu ikinci pencerede açar.
    void baskaMaddeAc(const QVariantMap& yer);

private:
    struct Hedef {
        SoruCevabi cevap;
        int sira = 0;
    };
    void maddeyeBak();
    void hedefiGoster(const Hedef& h);
    void ilerle(int adim);
    void yerYap(const std::optional<MetinYeri>& yer);
    void soruyuBirak();
    void soruGeldi(quint64 istek, CevapTuru tur, const SoruCevabi& cevap);
    void cevabiGoster(int i);
    bool burada(int i) const;
    QList<int> buradakiler() const;
    static QVariantMap yerHaritasi(const SoruCevabi& cevap, int i);

    QPointer<SozlukVekili> vekil_;
    QPointer<MaddeDenetleyici> madde_;
    bool genel_ = false, oneriYok_ = false;
    QString acikMadde_;   // kutunun ait olduğu TDV maddesi; tam metni yoksa boş
    QString metin_;
    std::optional<QList<KatliMetin>> katli_;
    QList<MetinYeri> yerler_;
    int sira_ = 0;
    std::optional<MetinYeri> vurgu_;

    quint64 soruIstegi_ = 0;
    QString sorulan_;
    bool soruHatasi_ = false;
    std::optional<SoruCevabi> cevap_;
    int cevapSirasi_ = -1;
    std::optional<Hedef> gosterilen_;   // açık maddede gösterilen yer
    std::optional<Hedef> hedef_;   // yüklenmesi beklenen maddede gösterilecek
};

} // namespace kelam

