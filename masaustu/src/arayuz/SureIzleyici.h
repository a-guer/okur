#pragma once

// Ekrandakini SureSayaci'na bildirir (kayıt tasarımı B1–B10; telefonun SureOlcer.kt'si). Okuma ekranı, Lügat paneli, büyük
// pencere, Kelimeler ekranı ve etkinlik burada buluşur. İzin kapalıyken ne sayaç ne SureDeposu kurulur.
//
// Masaüstünde sayfa, sözlük ve not yan yana durur: süre, okurun en son dokunduğu yerindir (`Yer`):
//   Sayfa   sayfa işler. Lügat paneli açık kalsa da sayfaya dönünce (çevirme, kaydırma, basma, tuş) maddenin bakışı biter;
//   Sozluk  panelde (ya da Kelimeler kartında) TDV metni varsa madde işler, yoksa sayfa sürer. Panele dönmek aynı bakıştır;
//   Not     not yazmak okumak değildir: hiçbiri işlemez, sayfanın görünümü sürer (sayısı artmaz).
// Büyük pencere hepsini örter; açıkken yalnız ondaki TDV metni işler. Görünüm paneli (Aa) sayfayı örter, haşiye örtmez.
//
// depo() dışında yalnız GUI iş parçacığından çağrılır; orada dosyaya dokunulmaz.

#include "cekirdek/ArkaYazici.h"
#include "cekirdek/okuma/SureDeposu.h"
#include "cekirdek/okuma/SureSayaci.h"

#include <QList>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>
#include <utility>

class QJSEngine;
class QQmlEngine;

namespace kelam {

class SureIzleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum Yer { Sayfa, Sozluk, Not };
    Q_ENUM(Yer)

    struct Baglantilar {
        std::function<qint64()> tekduze;
        std::function<qint64()> duvar;
        std::function<QTimeZone()> bolge;
        std::function<std::shared_ptr<SureDeposu>()> depoKur;
        std::function<bool()> dosyaVar;   // bilgisayarda süre dosyası var mı; arka planda çağrılır
        static Baglantilar varsayilan(const QString& dizin);
    };

    explicit SureIzleyici(Baglantilar baglantilar, QObject* ebeveyn = nullptr);
    ~SureIzleyici() override;

    // Sürecin izleyicisi (<veriDizini>/kayit). ornekAyarla: sınamalar, motor kurulmadan önce.
    static SureIzleyici* ornek();
    static void ornekAyarla(SureIzleyici* izleyici);
    static SureIzleyici* create(QQmlEngine*, QJSEngine*);

    // Sürecin tek deposu (gönderim de bunu kullanır); ilk istenince kurulur. Her iş parçacığından.
    std::shared_ptr<SureDeposu> depo();
    bool depoKuruldu() const;
    bool olcuyor() const { return sayac_ != nullptr; }

    // Bağlı hesap ve onun "Okuma sürelerimi paylaş" anahtarı. Hesap boşsa ölçülmez, dosyalara dokunulmaz. Hesap değişirken
    // biten süre çıkan hesabındır; kapatan hesabın bilgisayardaki süreleri arka planda silinir.
    void izinDegisti(const QString& hesap, bool acik);
    // Tek cihazda açık (§5.5): kaydetmeyen kipte ölçülmez.
    void kaydetmeDegisti(bool kaydediyor);
    // Program önde mi (odaktaki, küçültülmemiş pencere). Arkaya geçince süre durur ve yazılır.
    void ondeAyarla(bool onde);
    // Kapanış: işleyen süre biter ve yazılır.
    void bitir();

    // Örtülmemiş ekran: basılı sayfası (iki sayfada ikisi, soldaki önce; numarasız ve eklenen kitapta yok) ve yanında TDV metni
    // görünen maddeler. Aynı değerle yeniden çağrılabilir. Yenisi açılan ekranınki eskisinin yerine geçer.
    struct Yuzey {
        QList<SayfaYeri> sayfalar;
        QList<TdvMaddesi> maddeler;
        bool operator==(const Yuzey&) const = default;
    };
    void yuzey(const QObject* sahip, const Yuzey& y);
    void yuzeyKalkti(const QObject* sahip);
    void kitapKapandi(const QObject* sahip);   // yuzeyKalkti; süre hemen yazılır

    // Büyük pencere açık; maddeler: görünen TDV metni (yüklenirken, hatada ve Kubbealtı'nda boş). ayniBakis: az önce görünen
    // aynı maddenin bakışı sürer (tdvGorunuyor).
    void pencere(const QObject* sahip, const QList<TdvMaddesi>& maddeler, bool ayniBakis);
    void pencereKalkti(const QObject* sahip);
    bool tdvGorunuyor(const QString& kimlik) const;

    void sozlugeBakildi() { yerAyarla(Sozluk); }   // okur bir kelimeye baktı
    Q_INVOKABLE void sayfayaDonuldu() { yerAyarla(Sayfa); }
    Q_INVOKABLE void ortu(QObject* pencere, bool acik);   // sayfayı örten açılır pencere
    // `oge`ye basmak, onda kaydırmak ve odak ondayken tuşlar o yerindir (iç içeyse en içtekinin); geri kalan her yer sayfa.
    Q_INVOKABLE void bolgeAyarla(QQuickItem* oge, kelam::SureIzleyici::Yer yer);
    // Pencerenin etkinliği (basma, kaydırma, tuş, fare) ve önde olması buradan izlenir.
    Q_INVOKABLE void pencereyiIzle(QWindow* pencere);

    bool eventFilter(QObject* nesne, QEvent* olay) override;

private:
    struct Pencere {
        const QObject* sahip = nullptr;
        QList<TdvMaddesi> maddeler;
        bool ayniBakis = false;
    };

    QString olculenHesap() const;   // her iş parçacığından
    void yerAyarla(Yer yer);
    void uygula();
    void ondeHesapla();
    void odagiIzle(QObject* nesne);
    Yer ogeninYeri(const QQuickItem* oge) const;
    Yer noktaninYeri(const QPointF& nokta) const;

    const Baglantilar b_;
    mutable QMutex depoKilidi_;
    std::shared_ptr<SureDeposu> depo_;

    QString hesap_;   // GUI'de yazılır, depoKilidi_ altında
    std::unique_ptr<SureSayaci> sayac_;
    bool yazildi_ = false;

    bool onde_ = false;
    bool kaydediyor_ = true;
    Yer yer_ = Sayfa;
    const QObject* yuzeySahibi_ = nullptr;   // görünen; yuzey_ ise kalkınca da durur (aynı ekrana dönüş aynı bakıştır)
    const QObject* sonYuzeySahibi_ = nullptr;
    Yuzey yuzey_;
    bool yuzeyAyniBakis_ = false;
    QList<Pencere> pencereler_;   // açılış sırasıyla
    QList<const QObject*> ortuler_;

    QPointer<QWindow> pencere_;
    QPointer<QObject> odak_;   // giriş yönteminin yazdığı öğe; pencerenin kendisi de olabilir
    QList<std::pair<QPointer<QQuickItem>, Yer>> bolgeler_;

    ArkaYazici arka_;   // dosya silen iş; yıkıcıda ilk o biter
};

} // namespace kelam
