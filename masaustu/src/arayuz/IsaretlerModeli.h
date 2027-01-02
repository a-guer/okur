#pragma once

// Notlar ekranının listesi (QML IsaretlerModeli; Android ui/bookshelf/BookNotesViewModel + BookNotesScreen'in liste
// yanı). Bir kitabın işaretleri (IsaretVekili'nin görünen özeti: vurgu, alt çizgi, not, bölüm notu) ve yer imleri.
//
// Sekmeler: 0 Tümü (vurgular + notlar), 1 Vurgular (notsuz vurgu ve alt çizgi; bölüm notu hariç: BookNotesUiState
// highlights + underlines), 2 Notlar (notlu her işaret, bölüm notu dahil), 3 Yer imleri. Notsuz bölüm notu hiçbir
// sekmede yoktur. Satırlar `olusturma` azalan (özetin sırası). Sayılar süzülmemiş listelerin uzunluğudur.
//
// Kitap: `kitap` boş verilirse varsayilanKitap() (işaretli kitaplardan son okunan; yoksa son okunan; yoksa ilk işaretli);
// boş olmayan bir kitaba çözülünce o kitapta kalır (eşitleme okuru başka kitaba atmaz).
//
// Külliyat GUI iş parçacığında okunmaz: satırların `yer` etiketleri (basılı sayfa no; çözülmüş aralık) ve seçili satırın
// bağlamı (işaretin bloğu ± bir blok, en çok 1 200 karakter) QtConcurrent havuzunda hazırlanır; sonuç yalnız hâlâ aynı
// kitap/aynı kayıt için yazılır. Etiket gelene dek `yer` yalnız tarihtir, `git` kayıtlı ofsetleri verir.
//
// Yazımlar IsaretVekili'ne (iyimser): notYaz (yalnız note; boş → düz vurgu, bölüm notunda ve "Not al" kaydında silme), sil (yalnız o kayıt;
// Android BookNotesViewModel.deleteNote/deleteBookmark), yeniNot (yeniBolumNotu, kitabın kayıtlı konumunda; yoksa
// bölüm 0 ofset 0; konum havuzda çözülür; metin Defter'in düzenleme metnidir, Defter'in yazım yoluyla kaydolur: düz metni
// kayda, biçimli hâli Anytype'a). Yeni not gelince seçilir (görünmüyorsa Tümü'ye geçilir).
//
// Dışa aktarma (disaAktar): metin havuzda (DisaAktarim), dosya QSaveFile ile UTF-8 yazılır → disaAktarildi(bool).

#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QAbstractListModel>
#include <QColor>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class IsaretVekili;
class VeriVekili;

// Satırın yer etiketi: "s. 312 · bugün" (basılı sayfasız bölümde "Bölüm 4 · …"); tarih yerel saatle bugün / dün /
// "28 Kasım" (başka yılda "28 Kasım 2025"; QLocale Turkish/Türkiye).
QString yerEtiketi(std::optional<int> sayfaNo, int bolum, qint64 olusturma, qint64 simdi);
// Kart alıntısı: “…” çift yönlü metinde soldan sağa satır (LRM) ve yalıtılmış içerik (FSI … PDI); Arapça ya da karışık
// alıntıda tırnaklar doğru uçlarda kalır, satır sağa yaslanmaz. Dışa aktarma bunu kullanmaz (telefon biçimi).
QString alintiGosterimi(const QString& alinti);

class IsaretlerModeli : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString kitap READ kitap WRITE kitapAyarla NOTIFY degisti)        // boş → varsayilanKitap()
    Q_PROPERTY(QString kitapBasligi READ kitapBasligi NOTIFY degisti)
    Q_PROPERTY(QVariantList kitaplar READ kitaplar NOTIFY degisti)               // [{kimlik, baslik, sayi}]
    Q_PROPERTY(int sekme READ sekme WRITE sekmeAyarla NOTIFY degisti)           // 0 Tümü, 1 Vurgular, 2 Notlar, 3 Yer imleri
    Q_PROPERTY(int tumu READ tumu NOTIFY degisti)
    Q_PROPERTY(int vurgular READ vurgular NOTIFY degisti)
    Q_PROPERTY(int notlar READ notlar NOTIFY degisti)
    Q_PROPERTY(int yerImleri READ yerImleri NOTIFY degisti)
    Q_PROPERTY(int sayi READ sayi NOTIFY degisti)                               // gösterilen satır sayısı
    Q_PROPERTY(QString bosMetin READ bosMetin NOTIFY degisti)                   // liste doluyken boş
    Q_PROPERTY(int secili READ secili WRITE seciliAyarla NOTIFY seciliDegisti)
    // Seçili satır: {anahtar, tur, yerImi, secili (alıntının ham metni), not, notlu}; seçim yoksa boş.
    Q_PROPERTY(QVariantMap seciliSatir READ seciliSatir NOTIFY seciliDegisti)
    // Seçili satırın bağlamı: {hazir, metin (RichText; işaret <span> isaretRengi dolgulu), paragraflar: [{metin, hiza
    // (0 iki yana, 1 sol, 2 orta, 3 sağ), arapca, baslik}]}. Metin külliyattandır, HTML kaçışlıdır.
    Q_PROPERTY(QVariantMap baglam READ baglam NOTIFY seciliDegisti)
    // Bağlamın işaret dolgusu (QML: Tema.isaret) ve gövde puntosu (Arapça 1,45 katı; QML: Ayarlar.punto).
    Q_PROPERTY(QColor isaretRengi READ isaretRengi WRITE isaretRengiAyarla NOTIFY seciliDegisti)
    Q_PROPERTY(int punto READ punto WRITE puntoAyarla NOTIFY seciliDegisti)
    Q_PROPERTY(bool disaAktariliyor READ disaAktariliyor NOTIFY disaAktarimDegisti)

public:
    enum Rol {
        AnahtarRol = Qt::UserRole + 1,
        TurRol,
        YerRol,
        AlintiRol,
        NotRol,
        NotluRol,
        RenkRol,
        YerImiRol,
        AlintiErisimRol,   // AlintiRol'ün ekran okuyucu biçimi (erisimMetni: hücreler ", "; k5 dalga Minor 4)
    };
    static constexpr int BAGLAM_EN_COK = 1200;

    explicit IsaretlerModeli(QObject* ebeveyn = nullptr);   // ornek()'ler, ortakKulliyat(), varsayilanSimdi
    IsaretlerModeli(IsaretVekili* vekil, VeriVekili* veri, std::shared_ptr<const Kulliyat> kulliyat,
                    std::function<qint64()> saat, QObject* ebeveyn = nullptr);
    ~IsaretlerModeli() override;

    // Varsayılan kurucunun saati: duvar saati; ekran alma kipi (EkranAl) sabit bir saat koyar, boş işlev geri alır.
    // GUI iş parçacığında, model kurulmadan önce ayarlanır.
    static void varsayilanSaatAyarla(std::function<qint64()> saat);
    static qint64 varsayilanSimdi();

    int rowCount(const QModelIndex& ebeveyn = {}) const override;
    QVariant data(const QModelIndex& i, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString kitap() const { return kitap_; }
    void kitapAyarla(const QString& kitap);
    QString kitapBasligi() const;
    QVariantList kitaplar() const { return kitaplar_; }
    int sekme() const { return sekme_; }
    void sekmeAyarla(int s);
    int tumu() const { return vurgu_ + not_; }
    int vurgular() const { return vurgu_; }
    int notlar() const { return not_; }
    int yerImleri() const { return yerImi_; }
    int sayi() const { return int(satirlar_.size()); }
    QString bosMetin() const;
    int secili() const { return secili_; }
    void seciliAyarla(int satir);
    QVariantMap seciliSatir() const;
    QVariantMap baglam() const { return baglam_; }
    QColor isaretRengi() const { return isaretRengi_; }
    void isaretRengiAyarla(const QColor& r);
    int punto() const { return punto_; }
    void puntoAyarla(int p);
    bool disaAktariliyor() const { return disaAktariliyor_; }

    Q_INVOKABLE QString varsayilanKitap() const;
    // {kitap, bolum, ham, uzunluk}: çözülmüş aralık (etiket henüz yoksa kayıtlı); yer iminde ve bölüm notunda uzunluk 0.
    Q_INVOKABLE QVariantMap git(int satir) const;
    Q_INVOKABLE void yeniNot(const QString& metin);
    Q_INVOKABLE void notYaz(const QString& anahtar, const QString& metin);
    Q_INVOKABLE void sil(const QString& anahtar);
    Q_INVOKABLE void disaAktar(const QUrl& dosya);
    Q_INVOKABLE QString dosyaAdi() const;
    // Dışa aktarma penceresinin açıldığı klasör (Belgeler; yoksa ev dizini) ve önerilen dosya (klasör + dosyaAdi).
    Q_INVOKABLE QUrl klasor() const;
    Q_INVOKABLE QUrl dosyaAdresi() const;
    // Satırın rolleri harita olarak (QML sınamaları).
    Q_INVOKABLE QVariantMap satir(int satir) const;

signals:
    void degisti();
    void seciliDegisti();
    void disaAktarimDegisti();
    void disaAktarildi(bool basarili);
    void bildirim(const QString& metin);

public:
    // Havuzda hazırlanan satır etiketi (anahtar başına; iz kaydın konum alanlarıdır, değişince yeniden hazırlanır).
    struct Etiket {
        QString iz;
        std::optional<int> sayfaNo;
        QString bolumBasligi;
        int bas = 0, son = 0;   // çözülmüş aralık (yer iminde bas = son = ofset)
        QString alinti;         // kart alıntısı: blok sınırı ve satır sonunda boşluklu (boşsa kayıtlı seçili metin)
    };
    struct BaglamParcasi {
        QString metin;
        int bas = 0;   // bölüm ofseti
        bool arapca = false, satirSonu = false;
    };
    struct BaglamParagrafi {
        QList<BaglamParcasi> parcalar;
        int hiza = 0;
        bool arapca = false, baslik = false, kesikBas = false, kesikSon = false;
    };

private:
    struct Satir {
        QString anahtar, tur, secili, notMetni, renk;
        bool yerImi = false, notlu = false;
        int bolum = 0, bas = 0, son = 0;
        qint64 olusturma = 0;
        QString yer, alinti, iz;
        bool operator==(const Satir&) const = default;
    };

    QList<Satir> satirlariKur() const;
    void yenile(bool sifirla);
    void kitaplariKur();
    void etiketleriIste();
    void seciliYenile();
    void baglamiKur();   // baglamParagraflari_'ndan HTML (isaretRengi_, punto_)
    void basliklariIste();

    QPointer<IsaretVekili> vekil_;
    QPointer<VeriVekili> veri_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    std::function<qint64()> saat_;

    QString istenen_;    // kitapAyarla'nın değeri (boş: otomatik)
    QString kitap_;      // çözülmüş kitap
    int sekme_ = 0;
    QList<Satir> satirlar_;
    int vurgu_ = 0, not_ = 0, yerImi_ = 0;
    QVariantList kitaplar_;
    QString bildirilen_;   // son degisti'deki durumun izi
    int secili_ = -1;
    QString seciliAnahtar_;
    QString bekleyenSecim_;   // yeni notun anahtarı: gelince seçilir

    // Eklenen kitapta kaydından (kaydı yoksa SILINMIS_KITAP); külliyatta bilinmiyorsa boş.
    QString kitapAdi(const QString& kimlik) const;
    QHash<QString, QString> basliklar_;   // kitap kimliği → başlık (havuzdan bir kez)
    bool basliklarIstendi_ = false;
    bool basliklarGeldi_ = false;   // gelmeden kitap listesi boş (ham kimlik gösterilmez)
    QHash<QString, Etiket> etiketler_;    // anahtar → etiket (kitap_'ın)
    QSet<QString> istenenEtiketler_;      // anahtar + iz (havuzda)
    quint64 kitapNesli_ = 0;              // kitap değişince artar: eski kitabın etiketi yazılmaz

    QVariantMap baglam_;
    QString baglamIzi_;   // hazırlanan/hazırlanmakta olan bağlamın kaydı
    quint64 baglamNesli_ = 0;
    QList<BaglamParagrafi> baglamParagraflari_;
    int baglamBas_ = 0, baglamSon_ = 0;
    bool baglamHazir_ = false;
    QColor isaretRengi_ = QColor(255, 214, 102, 166);
    int punto_ = 20;
    int bildirilenSecili_ = -2;
    QVariantMap bildirilenSatir_;

    bool disaAktariliyor_ = false;
};

} // namespace kelam
