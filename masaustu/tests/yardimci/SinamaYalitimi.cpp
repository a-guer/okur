// Sınamalar kullanıcının dosyalarına dokunmaz: ayar dosyası, veri ve önbellek dizini, Anytype uygulamasının kökü (custom.css:
// AnytypeUygulamasi::varsayilanKokler; öntanımda orada Anytype yoktur) ortamdan verilmemişse (ikili ctest
// dışında, doğrudan koşulduğunda) main'den önce sürece özgü geçici bir dizine çevrilir; dizin süreç bitince silinir.
// Ortamdan verilen değer (ctest'teki) aynen kalır. Bütün sınama ikililerine bağlanır (tests/CMakeLists.txt:
// kelam_test, kelam_qml_test); uygulama ikilisinde yoktur.

#include <QTemporaryDir>

#include <memory>

namespace {

class SinamaYalitimi {
public:
    SinamaYalitimi()
    {
        yonlendir("KELAM_AYAR_DOSYASI", "ayarlar.ini");
        yonlendir("KELAM_VERI_DIZINI", "veri");
        yonlendir("KELAM_ONBELLEK_DIZINI", "onbellek");
        yonlendir("KELAM_ANYTYPE_UYGULAMA_KOKU", "anytype-uygulamasi");
    }

private:
    void yonlendir(const char* degisken, const char* ad)
    {
        if (!qEnvironmentVariableIsEmpty(degisken))
            return;
        if (!dizin_) {
            dizin_ = std::make_unique<QTemporaryDir>();
            if (!dizin_->isValid())
                qFatal("Sınama dizini kurulamadı: %s", qPrintable(dizin_->errorString()));
        }
        qputenv(degisken, dizin_->filePath(QLatin1StringView(ad)).toLocal8Bit());
    }

    std::unique_ptr<QTemporaryDir> dizin_;
};

const SinamaYalitimi yalitim;

} // namespace
