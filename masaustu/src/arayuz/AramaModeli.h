#pragma once

// Arama ekranının modeli (QML AramaModeli; ekran Arama.qml). Sonuç satırları ve süzgeç durumu.
//
// İş parçacıkları: AramaDizini::ara kendi tek iş parçacıklı havuzunda koşar, GUI iş parçacığı diske ve dizine dokunmaz.
// En yeni istek kazanır: her istek bir nesil alır; yenisi gelince eskisinin iptal bayrağı kalkar (ara bölüm aralarında
// bırakır) ve geç gelen sonucu atılır. Sorgu yazılırken 200 ms beklenir (yaz-bekle); kapsam ve şapkasız hemen arar.
// Dizin hazır değilken Tumu/Risale isteği bekletilir (özet "Dizin hazırlanıyor… %N"); hazirlandi gelince koşar.
//
// Kapsam: "tumu" | "risale" | "kitap" (kitap özelliğindeki kimlik). Sol panel (`kitaplar`) taban kapsamın (son seçilen
// tumu/risale) kitap başına sayılarıdır: bir kitaba basınca kapsam "kitap" olur ama panel aynı kalır (başka kitaba
// geçilebilir). Panel ve sonuçlar arama sırasında (Karar 9a: Risale — Sözler, Mektubat, Lem'alar, Şuâlar, … —,
// Pırlanta, Dua/Tesbihat/Arapça).

#include "cekirdek/arama/AramaDizini.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"

#include <QAbstractListModel>
#include <QQmlParserStatus>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>

class QThreadPool;

namespace kelam {

// Uygulamanın paylaşılan arama dizini (ortakKulliyat + Kaynaklar::onbellekDizini). İlk çağrıda kurulur (hazırlanmaz).
std::shared_ptr<AramaDizini> ortakAramaDizini();

// "Tümü"nün taradığı eklenen kitaplar: rafta açılanlar (KartMetni kitapAcilir; A3 genel denetim M2). Sıra korunur
// (eklenme azalan).
QList<KitapBilgisi> aranacakEkKitaplar(const QList<KitaplarimOgesi>& ogeler);

class AramaModeli : public QAbstractListModel, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QString sorgu READ sorgu WRITE sorguAyarla NOTIFY sorguDegisti)
    Q_PROPERTY(QString kapsam READ kapsam WRITE kapsamAyarla NOTIFY kapsamDegisti)
    Q_PROPERTY(QString kitap READ kitap WRITE kitapAyarla NOTIFY kapsamDegisti)
    Q_PROPERTY(bool sapkasiz READ sapkasiz WRITE sapkasizAyarla NOTIFY sapkasizDegisti)
    Q_PROPERTY(QString ozet READ ozet NOTIFY sonuclarDegisti)            // "6 kitapta 87 sonuç"
    Q_PROPERTY(QVariantList kitaplar READ kitaplar NOTIFY sonuclarDegisti)   // [{ad, sayi, kimlik}], arama sırası
    Q_PROPERTY(bool mesgul READ mesgul NOTIFY mesgulDegisti)
    Q_PROPERTY(bool hazir READ hazir NOTIFY hazirDegisti)                // dizin hazır
    Q_PROPERTY(int toplam READ toplam NOTIFY sonuclarDegisti)            // kapsamdaki bütün eşleşmeler

public:
    enum Rol {
        KitapBasligiRol = Qt::UserRole + 1,
        YerRol,
        OnceRol,
        EslesmeRol,
        SonraRol,
        KimlikRol,
        BolumRol,
        HamRol,
        UzunlukRol,
    };

    explicit AramaModeli(QObject* ebeveyn = nullptr);   // ortakAramaDizini(); hazırlığı başlatır
    AramaModeli(std::shared_ptr<AramaDizini> dizin, QObject* ebeveyn = nullptr);
    ~AramaModeli() override;

    // QML'de özellikler kurulurken arama yapılmaz; kurulum bitince bir kez aranır.
    void classBegin() override;
    void componentComplete() override;

    int rowCount(const QModelIndex& ust = {}) const override;
    QVariant data(const QModelIndex& indis, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Sonuca git: konumaGit(kitap, bolum, ham, uzunluk) yayar.
    Q_INVOKABLE void ac(int satir);
    // Bekleyen yazma gecikmesini atlayıp hemen arar (Enter).
    Q_INVOKABLE void simdiAra();
    // Sınamalar: bekleyen ya da süren arama yok.
    Q_INVOKABLE bool bosta() const;

    QString sorgu() const { return sorgu_; }
    void sorguAyarla(const QString& s);
    QString kapsam() const;
    void kapsamAyarla(const QString& k);
    QString kitap() const { return kitap_; }
    void kitapAyarla(const QString& k);
    bool sapkasiz() const { return sapkasiz_; }
    void sapkasizAyarla(bool s);
    QString ozet() const;
    QVariantList kitaplar() const { return kitaplar_; }
    bool mesgul() const { return mesgul_; }
    bool hazir() const;
    int toplam() const { return toplam_; }

    static constexpr int SINIR = 500;

signals:
    void sorguDegisti();
    void kapsamDegisti();
    void sapkasizDegisti();
    void sonuclarDegisti();
    void mesgulDegisti();
    void hazirDegisti();
    void konumaGit(const QString& kitap, int bolum, int ham, int uzunluk);

private:
    struct Istek {
        QString sorgu;
        AramaKapsami kapsam;
        AramaKapsami panelKapsami;
        bool sapkasiz = false;

        bool operator==(const Istek&) const = default;
    };
    struct Yanit {
        QList<AramaSonucu> sonuclar;
        int toplam = 0;
        int kitapSayisi = 0;
        QVariantList panel;                 // [{ad, sayi, kimlik}], sayıya göre azalan
        QHash<QString, QString> basliklar;  // sonuçlardaki kitapların başlıkları
    };
    static Yanit hesapla(const AramaDizini& dizin, const Istek& istek, const std::function<bool()>& iptal);

    void istekle(bool hemen);
    void baslat();
    void yanitiUygula(Yanit yanit, const Istek& istek);
    void sonuclariYerlestir(QList<AramaSonucu> yeni, QHash<QString, QString> basliklar);   // artımlı (sıfırlama yok)
    void mesgulAyarla(bool m);
    AramaKapsami etkinKapsam() const;
    AramaKapsami tabanKapsam() const;

    std::shared_ptr<AramaDizini> dizin_;
    QThreadPool* havuz_;
    QString sorgu_;
    AramaKapsami::Tur tur_ = AramaKapsami::Tumu;
    AramaKapsami::Tur taban_ = AramaKapsami::Tumu;   // son seçilen tumu/risale
    QString kitap_;
    bool sapkasiz_ = false;

    QList<AramaSonucu> sonuclar_;
    Istek gosterilen_;          // sonuclar_'ın isteği: aynı istek yinelenince liste başa dönmez
    QHash<QString, QString> basliklar_;
    QVariantList kitaplar_;
    int toplam_ = 0;
    int kitapSayisi_ = 0;
    bool aranmis_ = false;      // gösterilen sonuçlar bir sorgunun (boş sorgu değil)
    bool mesgul_ = false;
    bool kuruluyor_ = false;    // QML kurulumu sürüyor (classBegin … componentComplete)
    bool hazirBekleniyor_ = false;
    QTimer yazmaSaati_;
    quint64 nesil_ = 0;
    std::shared_ptr<std::atomic<quint64>> sonNesil_;
    int suren_ = 0;             // süren iş sayısı
    int dizinIlerlemesi_ = -1;  // hazırlanırken yüzde; −1 bilinmiyor
};

} // namespace kelam
