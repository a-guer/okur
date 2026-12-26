#pragma once

// Kelime kartları (Kelimeler ekranının Tekrar sekmesi ve sağdaki kartın iki düğmesi). Kural: KelimeTekrar.h; tasarım
// docs/superpowers/specs/2026-12-26-kelime-kartlari-design.md.
//
// Kartlar görünen özetten (SozlukVekili::ozet) kurulur, her ozetDegisti'de ve gün dönünce yenilenir. Gösterilen kart sırada
// kaldıkça yerinde durur (eşitleme okurun önündeki kartı değiştirmez). Gün: SozlukVekili::simdi ve sistemin saat dilimi; ekran açıkken gece
// yarısı geçilince (bilgisayar uykudan dönse de en geç GUN_YOKLAMASI_MS içinde) sıra yeni günün olur.
//
// Mana sözlükteki metindir, aynen: Kubbealtı'nın bütün anlamları, sonra TDV'nin tanımı (yalnız doğrudan ve listeden çıkarılmamış
// madde). Kartın cümlesindeki söz Kubbealtı maddesinin içindeki bir deyimse yalnız deyimin manası; o bu cihazda saklı değilse hangi
// maddenin içinde geçtiği yazılır (satırda site ve maddeId: madde büyük pencerede açılır). Kart gelince yalnız önbelleğe bakılır; ağa ancak "Manayı göster"de çıkılır. Kart açmak bakış ve açılış saymaz.
//
// Yazım: bas / sozcugeBas → SozlukVekili::tekrarBas. Kaydetmeyen kipte yazılmaz (false). Son basış geriAl ile bir kez geri
// alınır; kayıt arada başka cihazdan değiştiyse geri alınmaz.

#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/KelimeTekrar.h"
#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class SozlukVekili;
struct Bakis;
struct TdvGorunumu;

class TekrarDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int durum READ durum NOTIFY degisti)
    Q_PROPERTY(int bugun READ bugun NOTIFY degisti)   // bugün sorulacak kart (gösterilen dahil)
    Q_PROPERTY(int yarin READ yarin NOTIFY degisti)   // bugün başka kart sorulmazsa yarın sorulacaklar
    // {sozcuk, baslik, once, kelime, sonra, kaynak, yeni}; kart yoksa boş. Cümle: once + kelime (vurgulu) + sonra.
    Q_PROPERTY(QVariantMap kart READ kart NOTIFY degisti)
    Q_PROPERTY(int kartNo READ kartNo NOTIFY degisti)   // her gelen kartta artar (aynı kelime yeniden gelse de); geçiş için
    Q_PROPERTY(int manaDurumu READ manaDurumu NOTIFY degisti)
    Q_PROPERTY(QVariantList mana READ mana NOTIFY degisti)   // satirHaritalari (SozlukSatiri.qml)
    Q_PROPERTY(bool geriAlinabilir READ geriAlinabilir NOTIFY degisti)
    Q_PROPERTY(int surum READ surum NOTIFY degisti)   // sozcukBilgisi'ni yeniden sordurur

public:
    enum Durum { Yukleniyor, Bos, Soru, Cevap, Bitti };   // Bos: kart olabilecek hiç kelime yok
    Q_ENUM(Durum)
    // ManaYok: metne ulaşılamadı (bağlantı); ManaEksik: yalnız bir sözlüğünkine ulaşıldı; ManaBulunamadi: madde sunucuda yok.
    enum ManaDurumu { ManaYukleniyor, ManaHazir, ManaEksik, ManaYok, ManaBulunamadi };
    Q_ENUM(ManaDurumu)
    enum Dugme { TekrarSor, Biliyorum, Sorma, YenidenSor };   // YenidenSor: yalnız kapatılmış sözcüğe (sağdaki kart)
    Q_ENUM(Dugme)
    static constexpr int GUN_YOKLAMASI_MS = 60'000;
    // Kart geldikten, mana açıldıktan ya da sağdaki karta basıldıktan sonra bu süre içindeki basış yok sayılır: çift tıklamanın
    // ikincisi yerine gelen karta ya da düğmeye değmesin (telefonda TekrarViewModel.CIFT_BASIS_MS).
    static constexpr int CIFT_BASIS_MS = 300;

    explicit TekrarDenetleyici(QObject* ebeveyn = nullptr);   // SozlukVekili::ornek(), ortakKulliyat()
    TekrarDenetleyici(SozlukVekili* vekil, std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn = nullptr);

    int durum() const { return durum_; }
    int bugun() const { return bugun_; }
    int yarin() const { return yarin_; }
    QVariantMap kart() const { return kart_; }
    int kartNo() const { return kartNo_; }
    int manaDurumu() const { return manaDurumu_; }
    QVariantList mana() const { return mana_; }
    bool geriAlinabilir() const { return geri_.has_value(); }
    int surum() const { return surum_; }

    Q_INVOKABLE void goster();         // Soru → Cevap; eksik mana sunucudan istenir
    Q_INVOKABLE void yenidenDene();    // ulaşılamayan mana yeniden istenir
    // Gösterilen karta basar; sonraki kart gelir. TekrarSor ve Biliyorum yalnız cevap açıkken. Yapılamadıysa (çift basış da) false.
    Q_INVOKABLE bool bas(kelam::TekrarDenetleyici::Dugme dugme);
    // Listede seçili sözcüğe aynı kural (sağdaki kart). Kart olmayan sözcüğe, kapatılmışa (YenidenSor
    // dışında) ve kapatılmamışa YenidenSor yazılmaz: false.
    Q_INVOKABLE bool sozcugeBas(const QString& sozcuk, kelam::TekrarDenetleyici::Dugme dugme);
    // Son basışı geri alır; kart sekmesindeki basışsa o kart cevabı açık olarak geri gelir.
    Q_INVOKABLE bool geriAl();
    // Son basışın sonucu, bildirim için: "3 gün sonra yeniden sorulacak".
    Q_INVOKABLE QString basisMetni() const { return basisMetni_; }
    // {kartVar: düğmeler çalışır, kapali: YenidenSor çalışır, metin: "Yeni kelime" | "Bugün sorulacak" | "Yarın sorulacak" | "n gün sonra sorulacak" | neden kart yok}
    Q_INVOKABLE QVariantMap sozcukBilgisi(const QString& sozcuk) const;

    // Sınamalar: çift basış korumasının saati (ms, geri gitmez); boşsa gerçek saat.
    static void sinamaGecen(std::function<qint64()> saat);

signals:
    void degisti();

private:
    struct Basis {
        QString sozcuk;
        TekrarKaydi once, sonra;
        bool karttan = false, acikti = false;   // acikti: basıldığında mana görünüyordu
    };

    void yenile();
    void kartaGec(const QString& sozcuk);        // boş: kart yok
    void cumleyiKur();
    bool yaz(const QString& sozcuk, Dugme dugme, bool karttan);
    void manayiSifirla();
    void manayiIste(bool ag);
    void manayiKur();
    void kubbealtiGeldi(quint64 istek, CevapTuru tur, const KubbealtiMadde& m);
    void tdvGeldi(quint64 istek, CevapTuru tur, const TdvGorunumu& g);
    void gunuKur();
    void bildir();

    QPointer<SozlukVekili> vekil_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    QTimer gunZamanlayici_;
    bool yaziliyor_ = false;   // kendi yazımının ozetDegisti'si: yenile basış bitince
    Durum durum_ = Yukleniyor;
    int bugun_ = 0, yarin_ = 0, surum_ = 0, kartNo_ = 0;
    QString sozcuk_;           // gösterilen kart
    qint64 kartGeldi_ = -CIFT_BASIS_MS, sagaBasildi_ = -CIFT_BASIS_MS;   // çift basış koruması
    bool acik_ = false;        // manası gösterildi
    QVariantMap kart_;
    QString bakis_, kaynak_;   // cümlesi gösterilen bakış ve hazırlanan kaynağı
    quint64 kaynakNesli_ = 0;
    // Mana: istek kimliği 0 değilse yanıt bekleniyor.
    quint64 kubIstegi_ = 0, tdvIstegi_ = 0;
    bool kubAg_ = false, tdvAg_ = false;       // süren istek ağa da çıkıyor
    std::optional<KubbealtiMadde> kub_;
    bool kubYok_ = false, tdvYok_ = false;   // sunucu maddeyi tanımıyor ya da tanımı yok
    QString tdvTanim_;
    QString maddeleri_;        // mananın kurulduğu maddeler (Kubbealtı ve kartın bakışı + TDV ve tanımı); değişince yeniden kurulur
    ManaDurumu manaDurumu_ = ManaYukleniyor;
    QVariantList mana_;
    std::optional<Basis> geri_;
    QString basisMetni_;
};

} // namespace kelam
