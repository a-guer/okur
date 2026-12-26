#pragma once

// Aynı bilgisayarda tek Okur (tasarım §5.5): <veriDizini>/okur.kilit (QLockFile) kilidi alan süreç ilktir ve yerel bir
// sokette (QLocalServer) dinler. İkinci süreç kilidi alamaz; ilk sürecin soketine "öne gel" iletip false döner (main
// çıkar). Kilit sahibi çökerse (süreç ölüdür) QLockFile kilidi bayat sayar ve yeni süreç devralır; artakalan soket
// dosyası listen'den önce silinir.

#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>

#include <memory>

namespace kelam {

class TekSurec : public QObject {
    Q_OBJECT
public:
    explicit TekSurec(QObject* ebeveyn = nullptr);
    ~TekSurec() override;

    // Kilit <Kaynaklar::veriDizini()>/okur.kilit. anahtar soket adının öneki (ör. "kelam-okur").
    bool ilkMi(const QString& anahtar);
    // Kilit ve soket dizin altında/dizine özgü (yalnız sınamalar ve KELAM_VERI_DIZINI için).
    bool ilkMi(const QString& anahtar, const QString& dizin);

signals:
    // İkinci bir süreç başlatılmak istendi: ana pencere öne getirilmeli. etkinlestirmeBelirteci: ikinci sürecin
    // XDG_ACTIVATION_TOKEN değeri (Wayland: odak çalmayı bununla izin verilir; yoksa boş).
    void oneGelIstendi(const QString& etkinlestirmeBelirteci);

private:
    void baglantiGeldi();

    std::unique_ptr<QLockFile> kilit_;
    std::unique_ptr<QLocalServer> sunucu_;
};

}  // namespace kelam
