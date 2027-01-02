#pragma once

// Kütüphane ekranının modeli: raflardaki kitaplar (Kulliyat::raflar sırası), kitap durumları (VeriVekili önbelleği),
// süzgeç ve "Okumaya devam et".
//
// Kurallar: görünen = rafta && !silindi (eklenen kitap: `kitaplarim` kaydı varken hep); okunuyor = sonOkuma > 0 &&
// ilerleme < 0.99; bitenler = ilerleme ≥ 0.99.
// Devam = görünenlerden sonOkuma'sı en büyük (> 0) kitap; kaldığı bölüm/sayfa iş parçacığında bulunur (kaldigiYer
// bölüm metnini okur), o gelene dek satir1 yalnız kitap adı, satir2 yalnız göreli zamandır.
//
// Külliyat (raflar + kapak yolları, soğukta ~80 ms) iş parçacığında okunur; bitince `yuklendi`. GUI iş
// parçacığında dosya okunmaz.
//
// `satirlar`: ekrandaki ızgaranın satırları — her raf için bir başlık satırı (tur "raf", etiket Türkçe büyük
// harf) ve `sutun`'luk kitap satırları (tur "kitaplar", kitaplar = rol adlarıyla haritalar). ListView bununla
// sanallaştırılır (yalnız görünen satırlar kurulur). Bir kitabın durumu değişince yalnız o satır dataChanged alır.
//
// Kitaplarım (kullanıcının eklediği kitaplar): kitaplarimAyarla ile gelir (uygulamada KitapVekili), külliyat raflarından
// sonra tek raf, yalnız kitap varken; en son eklenen başta. Kitap durumu (ilerleme, son okuma) öbürleri gibidir. Bu
// cihazda açılamayan kitap (dönüştürülüyor, iniyor...) rafta görünür ama acilabilir değildir ve "devam"a aday olmaz.
//
// Gruptan (Aşama 4, G18): başkalarının paylaştığı, henüz bende olmayan kitaplar; grupAyarla ile gelir (uygulamada
// KitapVekili::grupOgeleri, süzgeç orada). Yalnız "Tümü"de, Kitaplarım'dan sonra (Kitaplarım boşsa külliyattan sonra) tek
// raf, gelen sırayla. Grup kitabı yalnız satırlar'dadır: düz modele (sayılar), süzgeçlere, "devam"a ve aramaya girmez;
// okuma durumu gösterilmez. "Ekleniyor" (istek sürüyor ya da kaydı bekleniyor) ayrı bir kimlik kümesidir.

#include "cekirdek/kitaplarim/GrupKitaplari.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/KitapDurumu.h"

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class VeriVekili;

// "az önce" (< 1 dk; saat kaymasıyla ileride de) | "N dk önce" (< 60 dk) | "bugün|dün <dilim>" | "d MMM" (tr;
// başka yılsa "d MMM yyyy"). Dilimler: 05–12 sabah, 12–17 öğleden sonra, 17–21 akşam, 21–05 gece. Yerel saat.
QString goreceZaman(qint64 ms, qint64 simdi);
// "%41 okundu" (aşağı yuvarlanır, başlanmışsa en az %1) | "Bitti" (ilerleme ≥ 0.99) | "Başlanmadı".
QString durumMetni(const KitapDurumu& durum);

struct KaldigiYer {
    int bolum = 0, bolumSayisi = 0;
    QString bolumBasligi;
    std::optional<int> basiliNo, sonBasiliNo;   // basılı sayfası olmayan kitapta ikisi de yok
};
// Kayıtlı konumun bölümü ve basılı sayfası (konum::geriYukle → coz → sayfaSirasi); sonBasiliNo kitabın en büyük
// basılı sayfa numarası. Bölüm metnini okur: iş parçacığında çağrılır. Fırlatır: KulliyatHatasi.
KaldigiYer kaldigiYer(const Kulliyat& kulliyat, const KitapBilgisi& kitap, const KitapDurumu& durum);

// Uygulamanın tek külliyatı (Kaynaklar::herkulKoku()); ilk çağrıda kurulur, dosya okumaz.
std::shared_ptr<const Kulliyat> ortakKulliyat();

// Eklenen kitabın Kulliyat'a verilecek bilgisi (bolum, bolumler, kapak...); dosya okumaz.
KitapBilgisi kitaplarimBilgisi(const KitaplarimKaydi& kayit);

class KutuphaneSatirlari;

class KutuphaneModeli : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString suzgec READ suzgec WRITE suzgecAyarla NOTIFY degisti)   // "tumu" | "okunuyor" | "bitenler"
    // {kimlik, baslik, yazar, kapak, sira, satir1 "Sözler · <bölüm>", satir2 "Sayfa 312 / 760 · dün akşam",
    //  ilerleme} ya da boş
    Q_PROPERTY(QVariantMap devam READ devam NOTIFY devamDegisti)
    Q_PROPERTY(bool yuklendi READ yuklendi NOTIFY yuklendiDegisti)
    Q_PROPERTY(QString hata READ hata NOTIFY yuklendiDegisti)              // külliyat okunamadıysa
    Q_PROPERTY(int sutun READ sutun WRITE sutunAyarla NOTIFY sutunDegisti)  // ızgaranın sütun sayısı (≥ 1)
    Q_PROPERTY(QAbstractItemModel* satirlar READ satirlar CONSTANT)

public:
    enum Rol {
        KimlikRol = Qt::UserRole + 1,
        BaslikRol,
        YazarRol,
        KapakRol,       // file URL ya da boş
        RafRol,
        DurumMetniRol,
        IlerlemeRol,
        SiraRol,        // bütün kitaplardaki sıra (süzgeçten bağımsız), eklenen kitapta kimlikten: kapak rengi kapaklar[sira % 7]
        BicimRol,       // eklenen kitapta "EPUB" | "TXT" | "MD" | "PDF"; külliyatta boş
        HazirlikRol,    // "Dönüştürülüyor…", "İndiriliyor · %42"...; kitap açılabiliyorsa (ya da açılış denetimindeyse) boş
        AcilabilirRol,
        EklenenRol,     // kullanıcının eklediği kitap
        HataRol,        // açılamayan kitabın bilinen nedeni (sunucunun hatası, "Okur'u güncelle"); yoksa boş
        GruptanRol,     // Gruptan rafının kartı (yalnız satirlar'da)
        PaylasanRol,    // Gruptan kartında "Ahmet paylaştı" / PAYLASAN_ADSIZ (düz metin); öbürlerinde boş
        EkleniyorRol,   // Gruptan kartı: "Kitaplığıma ekle" sürüyor ya da kaydı bekleniyor
        PaylasildiRol,  // Kitaplarım kartı: kullanıcı bu kitabı grupla paylaşıyor
        HazirlikHatasiRol,
        HazirlikAciklamasiRol,  // kartın ipucu/erişilebilir açıklaması: durum satırının tam hâli (A3-45)
    };
    Q_ENUM(Rol)

    explicit KutuphaneModeli(QObject* ebeveyn = nullptr);   // ortakKulliyat() + VeriVekili::ornek()
    // vekil boşsa durumlar yalnız durumlariAyarla/durumGuncelle ile gelir.
    KutuphaneModeli(std::shared_ptr<const Kulliyat> kulliyat, VeriVekili* vekil, QObject* ebeveyn = nullptr);
    ~KutuphaneModeli() override;

    int rowCount(const QModelIndex& ust = {}) const override;
    QVariant data(const QModelIndex& indis, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString suzgec() const { return suzgec_; }
    void suzgecAyarla(const QString& suzgec);
    QVariantMap devam() const { return devam_; }
    bool yuklendi() const { return yuklendi_; }
    QString hata() const { return hata_; }
    int sutun() const { return sutun_; }
    void sutunAyarla(int sutun);
    QAbstractItemModel* satirlar() const;

    // Bütün durumlar (VeriVekili::kitapDurumlari gibi) / tek durum (kitapDurumuDegisti gibi).
    void durumlariAyarla(const QHash<QString, KitapDurumu>& durumlar);
    void durumGuncelle(const KitapDurumu& durum);
    // Eklenen kitapların tamamı (KitapVekili::ogeler gibi; sıra önemsiz). Satırlar artımlı değişir.
    void kitaplarimAyarla(const QList<KitaplarimOgesi>& ogeler);
    // Gruptan rafının kitapları (süzülmüş, gösterilecek sırayla; kapakYolu varsa kapak) ve "ekleniyor" kimlikleri.
    // Satırlar artımlı değişir; rafın gelmesi/gitmesi çapa sinyalleriyle (kaydırma konumu korunur).
    void grupAyarla(const QList<GrupKitabi>& kitaplar);
    void ekleniyorAyarla(const QSet<QString>& kimlikler);
    // Sınamalar için saat (ms).
    void simdiAyarla(std::function<qint64()> saat);
    // Tek kitabın durumu (QML sınamaları ve araçlar için; uygulamada durumlar VeriVekili'den gelir).
    Q_INVOKABLE void durumAyarla(const QString& kimlik, double ilerleme, qint64 sonOkuma, bool rafta);

    // Kaydırma çapası (satirlar'a göre): satırın ilk kitabı (raf başlığıysa sonraki satırınki; yoksa boş) ve
    // kitabın satırı (yoksa −1).
    Q_INVOKABLE QString satirKitabi(int satir) const;
    Q_INVOKABLE int kitapSatiri(const QString& kimlik) const;
    // [satir, satir + sayi) satırlarındaki kitaplar sırayla (çapa kitabı kaybolursa yerine geçecek adaylar).
    Q_INVOKABLE QStringList satirKitaplari(int satir, int sayi) const;

signals:
    // Süzgeç dışındaki her satır değişikliğinin (sütun, durum, üyelik) öncesi ve sonrası; ekran bunlarla en üstteki
    // kitabı yerinde tutar. Kullanıcının süzgeç değişikliği sıfırlar (başa döner), bunları yaymaz.
    void satirlarDegisecek();
    void satirlarDegisti();
    void degisti();
    void devamDegisti();
    void yuklendiDegisti();
    void sutunDegisti();

private:
    struct Oge {
        KitapBilgisi kitap;
        QString raf;
        QUrl kapak;
        int sira = 0;
        int rafSirasi = 0;
        // Eklenen kitap
        QString bicim, hazirlik, hata;
        QString hazirlikAciklamasi;    // KartMetni kartAciklamasi
        bool acilabilir = true;
        bool denetleniyor = false;
        bool hazirlikHatasi = false;   // durum satırı hata renginde (KartMetni kartHatali)
        bool eklenen = false;
        bool paylasildi = false;
        bool gruptan = false;    // Gruptan rafı kartı
        QString paylasan;        // Gruptan: paylaşan metni
        qint64 eklenme = 0;
        bool canli = true;   // silinen eklenen kitabın yeri boş kalır (ogeler_ indisleri kimliktir, kaymaz)
    };
    struct Yuklenen {
        QList<Oge> ogeler;
        QString hata;
    };

    friend class KutuphaneSatirlari;

    void yuklemeBitti(const Yuklenen& y);
    KitapDurumu durumu(const QString& kimlik) const;
    bool gorunur(const KitapDurumu& d) const;
    bool suzgectenGecer(const KitapDurumu& d) const;
    QList<int> suzulmus() const;                     // ogeler_ indisleri, ekrandaki sırayla
    bool once(int a, int b) const;                   // ogeler_ indislerinin ekrandaki sırası
    Oge eklenenOge(const KitaplarimOgesi& o) const;
    QSet<int> eklenenleriYerlestir();                // kitaplarim_ → ogeler_; içeriği değişen indisler
    Oge grupOgesi(const GrupKitabi& k) const;
    QSet<int> gruplariYerlestir();                   // grup_ → ogeler_ ve grupSira_; içeriği değişen indisler
    bool grupGorunur() const { return suzgec_ == u"tumu"; }
    void yenidenKur();                               // görüneni baştan kurar (modelReset; süzgeç, yükleme)
    void gorunenleriGuncelle(const QSet<int>& degisen);   // artımlı: ekle/çıkar/dataChanged
    // Durumlar değişti (önceki hâlleri): görünen satırlar tek tek eklenir/çıkarılır/değiştirilir, sıfırlama yok.
    void durumlarDegisti(const QHash<QString, KitapDurumu>& onceki, bool tamTablo);
    void devamiGuncelle(bool yerZorla = false);
    void devamMetniniYaz();
    QVariantMap ogeHaritasi(int ogeIndisi) const;
    QVariant ogeVerisi(int ogeIndisi, int rol) const;

    std::shared_ptr<const Kulliyat> kulliyat_;
    QPointer<VeriVekili> vekil_;
    std::function<qint64()> saat_;
    QList<Oge> ogeler_;
    QHash<QString, int> ogeSirasi_;                  // kimlik → ogeler_ indisi (silinenler yok)
    int kulliyatSayisi_ = 0;                         // ogeler_'in başındaki külliyat kitapları; sonrası eklenenler
    QList<KitaplarimOgesi> kitaplarim_;              // son liste (külliyat yüklenmeden de gelebilir)
    QList<GrupKitabi> grup_;                         // son Gruptan listesi (külliyat yüklenmeden de gelebilir)
    QList<int> grupSira_;                            // Gruptan rafı: ogeler_ indisleri, gösterilecek sırayla
    QHash<QString, int> grupOgesi_;                  // kimlik → ogeler_ indisi (grup kitapları; düşenler canli=false)
    QSet<QString> ekleniyor_;
    QHash<QString, KitapDurumu> durumlar_;
    QList<int> gorunen_;                             // satır → ogeler_ indisi
    QString suzgec_ = QStringLiteral("tumu");
    bool yuklendi_ = false;
    QString hata_;
    int sutun_ = 1;
    KutuphaneSatirlari* satirlar_ = nullptr;

    // Devam
    QVariantMap devam_;
    int devamOge_ = -1;
    KitapDurumu devamDurumu_;
    std::optional<KaldigiYer> devamYeri_;
    quint64 devamNesli_ = 0;
    QTimer zamanSaati_;                              // göreli zaman metnini dakikada bir tazeler
};

} // namespace kelam
