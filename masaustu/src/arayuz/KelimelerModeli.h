#pragma once

// Kelimeler ekranının listesi (QML KelimelerModeli; Android KelimelerViewModel + KelimelerEkrani'nın liste yanı).
//
// İki bölüm: 0 "TDV Listesi" (SozlukOzeti::tdvListesi, madde başına bir satır) ve 1 "Kelimelerim" (bütün sözcükler).
// Satırlar görünen özetten (SozlukVekili::ozet) tdvSuz / kelimeSuz ile süzülüp sıralanır; her ozetDegisti'de yeniden
// kurulur. Yeniden kurulum artımlıdır (kaybolan satır çıkar, yeni satır girer, yer değiştiren taşınır, değişen satır
// dataChanged): liste kayması ve seçim uzaktan gelen eşitlemede yerinde kalır.
//
// Arama: `ara` kutudaki metindir; süzgece 300 ms yazma durunca girer, kutu boşaltılınca hemen (Android
// ARAMA_GECIKMESI_MS). Sekme sayıları (tdvSayisi, kelimeSayisi) süzülmemiş listelerin uzunluğudur.
//
// Seçim: `secili` satır (yoksa -1). Seçili kayıt (TDV'de madde, Kelimelerim'de sözcük) liste yeniden kurulunca aynı
// kayıtta kalır; kaybolursa (listeden çıkarıldı, süzgeç dışı) aynı sıradaki satır seçilir; liste boşsa -1. Liste
// dolunca ilk satır seçilir. Bölüm başına ayrı tutulur.
//
// Seçili kaydın tekrar kartı (seciliKart): {baslik (sözcüğün görüneni), tanim (TDV kısa tanımı), alinti (ilk bakışın
// çevresi), kaynak ("Sözler · s. 312")}. Kaynak külliyattan QtConcurrent havuzunda hazırlanır (GUI iş parçacığı
// külliyata dokunmaz); gelene dek boştur. Notlar (seciliNotlar): TDV'de maddenin bütün sözcüklerinin, Kelimelerim'de
// sözcüğün notları, guncelleme azalan.
//
// Satıra basmak büyük pencereyi açar (maddeAcIstendi): sayılmaz (Kelimeler'den açılış saymaz — Sözlük II).

#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/SureSayaci.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

namespace kelam {

class SozlukVekili;
class SureIzleyici;

// "1 Aralık 2026" (QLocale Turkish/Türkiye, yerel saat).
QString kelimeTarihi(qint64 ms);
// TDV satırının üçüncü satırı: "<tarih> · TDV n kez · m not" (0'lar yazılmaz).
QString tdvUcuncuSatir(qint64 eklenme, int acilis, int notSayisi);
// Liste boşken: arama doluysa "Eşleşen kayıt yok"; değilse bölüme göre "Henüz TDV maddesine bakılmadı" /
// "Henüz bakılan kelime yok".
QString bosDurumMetni(int bolum, const QString& ara);

class KelimelerModeli : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int bolum READ bolum WRITE bolumAyarla NOTIFY degisti)            // 0 TDV Listesi, 1 Kelimelerim
    Q_PROPERTY(QString ara READ ara WRITE araAyarla NOTIFY degisti)
    Q_PROPERTY(int siralama READ siralama WRITE siralamaAyarla NOTIFY degisti)   // Siralama (0 Eklenme/Son bakış)
    Q_PROPERTY(int tdvSayisi READ tdvSayisi NOTIFY degisti)
    Q_PROPERTY(int kelimeSayisi READ kelimeSayisi NOTIFY degisti)
    Q_PROPERTY(int sayi READ sayi NOTIFY degisti)                                // gösterilen satır sayısı
    Q_PROPERTY(QString bosMetin READ bosMetin NOTIFY degisti)                    // liste doluyken boş
    Q_PROPERTY(int secili READ secili WRITE seciliAyarla NOTIFY seciliDegisti)
    Q_PROPERTY(QVariantMap seciliKart READ seciliKart NOTIFY seciliDegisti)
    Q_PROPERTY(QVariantList seciliNotlar READ seciliNotlar NOTIFY seciliDegisti)
    // Seçili satırın sözcük anahtarı (TDV'de temsilci sözcük); yeni not taslağı açılırken hedef olarak alınır.
    Q_PROPERTY(QString seciliSozcuk READ seciliSozcuk NOTIFY seciliDegisti)

public:
    enum Rol {
        SozcukRol = Qt::UserRole + 1,
        TdvIdRol,
        KubbealtiIdRol,
        BaslikRol,
        TanimRol,
        AltRol,
        AcilisRol,
        NotSayisiRol,
        TdvVarRol,
        BakisSayisiRol,
    };
    static constexpr int ARAMA_GECIKMESI_MS = 300;

    explicit KelimelerModeli(QObject* ebeveyn = nullptr);   // SozlukVekili::ornek(), ortakKulliyat()
    KelimelerModeli(SozlukVekili* vekil, std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn = nullptr);
    ~KelimelerModeli() override;

    int rowCount(const QModelIndex& ebeveyn = {}) const override;
    QVariant data(const QModelIndex& i, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    int bolum() const { return bolum_; }
    void bolumAyarla(int b);
    QString ara() const { return ara_; }
    void araAyarla(const QString& a);
    int siralama() const { return int(siralama_); }
    void siralamaAyarla(int s);
    int sayi() const { return int(satirlar_.size()); }
    int tdvSayisi() const { return tdvSayisi_; }
    int kelimeSayisi() const { return kelimeSayisi_; }
    QString bosMetin() const;
    int secili() const { return secili_; }
    void seciliAyarla(int satir);   // okur satırı seçti: kartına bakıyor (okuma süreleri)
    Q_INVOKABLE void ustteAyarla(bool ustte);   // ekran yığının üstünde mi (okuma süreleri)
    void sureAyarla(SureIzleyici* sure) { sure_ = sure; }   // varsayılan kurucuda ornek()
    QVariantMap seciliKart() const { return kart_; }
    QVariantList seciliNotlar() const { return notlar_; }
    QString seciliSozcuk() const { return secili_ >= 0 ? satirlar_.at(secili_).sozcuk : QString(); }

    Q_INVOKABLE void listedenCikar(int satir);   // yalnız TDV Listesi
    Q_INVOKABLE void satirAc(int satir);         // → maddeAcIstendi(tdvVar ? "tdv" : "kubbealti", id)
    // Var olan not kendi sözcüğünde güncellenir; boş metin notu siler (Lügat panelindeki not alanıyla aynı). Boş
    // anahtar yok sayılır: yeni not notEkle'dir. kayit: alanın odak alındığındaki kayıtlı metni; not o zamandan beri
    // değiştiyse metin yeni not olur, boş metin silmez (genel denetim I-3).
    // Var olan notu yazar (boş metin siler). kayit: alan odak aldığında notun kayıtlı metni (I-3: arada değiştiyse yeni not).
    // sozcuk: notun kendi sözcüğü; not arada silindiyse metin ona yeni not olur (I-a). false: metin hiçbir yere yazılamadı
    // (not da sözcüğün kaydı da yok); çağıran yerel depoya koyar.
    Q_INVOKABLE bool notKaydet(const QString& anahtar, const QString& metin, const QVariant& kayit = QVariant(),
                               const QString& sozcuk = QString());
    // Yeni not, taslak açılırken alınan sözcüğe (seçim o arada değişmiş olsa da); boş metin yazılmaz.
    Q_INVOKABLE void notEkle(const QString& sozcuk, const QString& metin);
    Q_INVOKABLE void notSil(const QString& anahtar);
    // Satırın sözcük anahtarı / madde kimliği (QML sınamaları ve sağ tık menüsü).
    Q_INVOKABLE QVariantMap satir(int satir) const;

signals:
    void degisti();
    void seciliDegisti();
    void maddeAcIstendi(const QString& site, const QString& maddeId);

private:
    struct Satir {
        QString anahtar;   // kimlik: TDV'de tdvId, Kelimelerim'de sözcük
        QString sozcuk, tdvId, kubbealtiId, baslik, tanim, alt;
        int acilis = 0, notSayisi = 0, bakisSayisi = 0;
        bool tdvVar = false;
        bool operator==(const Satir&) const = default;
    };

    QList<Satir> satirlariKur() const;
    // Satırları yeniden kurar (sifirla: model sıfırlanır; değilse artımlı), sayıları ve seçimi yeniler.
    void yenile(bool sifirla);
    void sureyiBildir();           // kartta TDV metni görünen madde → SureIzleyici
    void seciliYenile();           // kartı ve notları kurar; değiştiyse seciliDegisti
    QStringList maddeSozcukleri(const Satir& s) const;   // kartın ve notların sözcükleri

    QPointer<SozlukVekili> vekil_;
    QPointer<SureIzleyici> sure_;
    QList<TdvMaddesi> kartMaddesi_;
    bool ustte_ = true;
    std::shared_ptr<const Kulliyat> kulliyat_;
    QList<Satir> satirlar_;
    int bolum_ = 0;
    QString ara_, uygulanan_;
    QTimer araZamanlayici_;
    Siralama siralama_ = Siralama::Eklenme;
    int tdvSayisi_ = 0, kelimeSayisi_ = 0;
    int secili_ = -1;
    int bildirilenSecili_ = -2;   // son seciliDegisti'deki seçim
    QString seciliAnahtar_[2];    // bölümün hatırlanan seçimi (aramanın gizlediği kayıt da)
    QString bildirilenSozcuk_;
    QString bildirilenBos_;       // son degisti'de geçerli boş metin
    QVariantMap kart_;
    QVariantList notlar_;
    // Kartın kaynağı: hangi bakış için hazırlandı / hazırlanıyor.
    QString kaynakBakisi_, kaynak_;
    quint64 kaynakNesli_ = 0;
};

} // namespace kelam
