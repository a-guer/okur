#pragma once

// Sözlük sunucusuna bağlantı nabzı (Android sozluk/ui/BaglantiNabzi.kt): okuma ekranı açıkken aralikMs'de bir yokla
// (GET /v1/saglik; boşta 120 sn'de kapanan tailnet NAT deliğini de açık tutar). Tek başarı → Var; KIRMIZI_ESIGI ardışık
// başarısızlık → Yok; ilk cevaptan önce Bilinmiyor (nokta çizilmez). Bir sonraki yoklama, öncekinin cevabından
// aralikMs sonra yapılır (üst üste binmez). GUI iş parçacığında yaşar; yokla eşzamansızdır (geri çağrı sonra gelir).

#include <QObject>
#include <QTimer>

#include <functional>

namespace kelam {

class SozlukNabzi : public QObject {
    Q_OBJECT

public:
    enum Baglanti { Bilinmiyor = 0, Var = 1, Yok = 2 };
    static constexpr int KIRMIZI_ESIGI = 2;

    SozlukNabzi(std::function<void(std::function<void(bool)>)> yokla, int aralikMs = 20000, QObject* ebeveyn = nullptr);

    // Durumu Bilinmiyor'a alır (Android'de her okuma ekranı yeni nabızla başlar) ve hemen yoklar. Çalışıyorsa etkisiz.
    void baslat();
    // Durur; süren yoklamanın cevabı yok sayılır. Durum korunur.
    void durdur();
    int durum() const { return durum_; }
    bool calisiyor() const { return calisiyor_; }
    int aralikMs() const { return aralikMs_; }
    // Sonraki yoklamaya kalan süre (ms); bekleyen yoklama yoksa -1 (sınamalar).
    int kalanMs() const;

signals:
    void durumDegisti();

private:
    void yokla();
    void durumYap(int d);

    std::function<void(std::function<void(bool)>)> yokla_;
    int aralikMs_;
    QTimer zamanlayici_;
    int durum_ = Bilinmiyor;
    int hata_ = 0;
    bool calisiyor_ = false;
    quint64 nesil_ = 0;   // her baslat/durdur artırır: eski yoklamanın geç cevabı yok sayılır
};

} // namespace kelam
