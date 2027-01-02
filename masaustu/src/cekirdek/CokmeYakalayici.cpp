#include "cekirdek/CokmeYakalayici.h"

#include <QFile>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cxxabi.h>
#include <exception>
#include <execinfo.h>
#include <fcntl.h>
#include <iterator>
#include <memory>
#include <pthread.h>
#include <time.h>
#include <typeinfo>
#include <unistd.h>
#include <utility>

#ifdef Q_OS_MACOS
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <sys/ucontext.h>
#else
#include <link.h>
#include <ucontext.h>
#endif

namespace kelam::cokme {

namespace {

struct Sinyal {
    int no;
    const char* ad;
};
constexpr Sinyal SINYALLER[] = {
    {SIGSEGV, "SIGSEGV"}, {SIGABRT, "SIGABRT"}, {SIGBUS, "SIGBUS"}, {SIGFPE, "SIGFPE"}, {SIGILL, "SIGILL"}};
constexpr int SINYAL_SAYISI = int(std::size(SINYALLER));
constexpr int CAGRI_AZAMI = 48;
constexpr unsigned BEKLEME_SN = 1;

// Yüklü modüller kurulurken bir kez okunur: dladdr ve dl_iterate_phdr işleyicide güvenli değildir. Sonradan yüklenen
// eklentinin adresi adsız kalır.
struct Modul {
    std::uintptr_t bas = 0;
    std::uintptr_t son = 0;
    std::uintptr_t kayma = 0;   // çalışırkenki adres - bağlama adresi
    char ad[40] = {};
    bool kendi = false;
};
Modul moduller[256];
int modulSayisi = 0;

int dosya = -1;
char surumMetni[40] = "-";
char istisnaTuru[128] = {};
std::atomic_flag turYazildi = ATOMIC_FLAG_INIT;
const std::atomic<quint64>* izKaynagi = nullptr;
const std::atomic<quint64>* hesapKaynagi = nullptr;
YiginIslevi yiginIslevi = ::backtrace;
struct sigaction oncekiler[SINYAL_SAYISI];
std::terminate_handler oncekiSonlandirici = nullptr;
void* sonlandiran = nullptr;   // sonlandir()'ı çağıran adres

std::atomic<bool> cokuyor = false;
pthread_t cokenParcacik;
volatile std::sig_atomic_t cokenSinyal = 0;
alignas(16) char ayriYigin[64 * 1024];   // yığın taşmasında işleyicinin yeri (yalnız kuran iş parçacığı)

// ---- İşleyicide çalışan bölüm: yalnız sinyalde güvenli işler ----

const Modul* modulu(std::uintptr_t a)
{
    for (int i = 0; i < modulSayisi; ++i) {
        if (a >= moduller[i].bas && a < moduller[i].son)
            return &moduller[i];
    }
    return nullptr;
}

class Satir {
public:
    void yaz(const char* s)
    {
        while (*s && boy_ < int(sizeof(metin_)) - 1)
            metin_[boy_++] = *s++;
    }
    void sayi(quint64 n, unsigned taban)
    {
        char ters[24];
        int k = 0;
        do {
            ters[k++] = "0123456789abcdef"[n % taban];
            n /= taban;
        } while (n);
        while (k > 0 && boy_ < int(sizeof(metin_)) - 1)
            metin_[boy_++] = ters[--k];
    }
    void adres(std::uintptr_t a)
    {
        const Modul* m = modulu(a);
        if (!m)
            return yaz(" -");
        yaz(m->kendi ? " *" : " ");
        yaz(m->ad);
        yaz("+0x");
        sayi(a - m->kayma, 16);
    }
    void gonder()
    {
        metin_[boy_++] = '\n';
        // Tek write: O_APPEND'li dosyada satır bölünmez.
        [[maybe_unused]] const ssize_t n = ::write(dosya, metin_, size_t(boy_));
        boy_ = 0;
    }

private:
    char metin_[4096] = {};
    int boy_ = 0;
};
// Statik: ayrı yığın küçüktür. kaydet()'e yalnız bir iş parçacığı bir kez girer.
constinit Satir satir;
void* cagrilar[CAGRI_AZAMI];

std::uintptr_t cokenAdres(const void* baglam)
{
    const auto* u = static_cast<const ucontext_t*>(baglam);
#if defined(Q_OS_MACOS) && defined(__aarch64__)
    return std::uintptr_t(__darwin_arm_thread_state64_get_pc(u->uc_mcontext->__ss));
#elif defined(Q_OS_MACOS)
    return std::uintptr_t(u->uc_mcontext->__ss.__rip);
#elif defined(__aarch64__)
    return std::uintptr_t(u->uc_mcontext.pc);
#elif defined(__x86_64__)
    return std::uintptr_t(u->uc_mcontext.gregs[REG_RIP]);
#else
    Q_UNUSED(u);
    return 0;
#endif
}

void oncekileriGeriKoy()
{
    for (int i = 0; i < SINYAL_SAYISI; ++i)
        ::sigaction(SINYALLER[i].no, &oncekiler[i], nullptr);
}

// Sinyali hemen, bu iş parçacığında, geri konmuş işleyiciye verir.
void hemenBirak(int sinyal)
{
    sigset_t s;
    sigemptyset(&s);
    sigaddset(&s, sinyal);
    ::pthread_sigmask(SIG_UNBLOCK, &s, nullptr);
    ::raise(sinyal);
}

// Kayıt BEKLEME_SN'de bitmedi (backtrace takıldı): kayıtsız sürülür.
void sureDoldu(int)
{
    oncekileriGeriKoy();
    hemenBirak(cokenSinyal);
}

void kaydet(int no, const char* sinyalAdi, const void* baglam)
{
    timespec an{};
    ::clock_gettime(CLOCK_REALTIME, &an);
    const std::uintptr_t pc = cokenAdres(baglam);

    // C <sürüm> <ms> <sinyal> <istisna türü> <izler> <hesap izi> <çöken adres>
    satir.yaz("C ");
    satir.yaz(surumMetni);
    satir.yaz(" ");
    satir.sayi(quint64(an.tv_sec) * 1000 + quint64(an.tv_nsec) / 1'000'000, 10);
    satir.yaz(" ");
    satir.yaz(sinyalAdi);
    satir.yaz(" ");
    satir.yaz(no == SIGABRT && istisnaTuru[0] ? istisnaTuru : "-");
    satir.yaz(" ");
    satir.sayi(izKaynagi ? izKaynagi->load(std::memory_order_relaxed) : 0, 16);
    satir.yaz(" ");
    satir.sayi(hesapKaynagi ? hesapKaynagi->load(std::memory_order_relaxed) : 0, 16);
    satir.adres(pc);
    satir.gonder();

    // Y <çöken adresten dışa doğru çağrılar>. Dönüş adresi çağrının ardını gösterir: bir eksiği çağrının kendi satırıdır.
    const int n = yiginIslevi(cagrilar, CAGRI_AZAMI);
    // Yakalanmamış istisnada abort'a kadarki yol değil, terminate'i çağıran yer önemlidir.
    const std::uintptr_t aranan = no == SIGABRT && sonlandiran ? std::uintptr_t(sonlandiran) : pc;
    int bas = 0;
    while (bas < n && std::uintptr_t(cagrilar[bas]) != aranan)
        ++bas;
    if (bas == n) {
        // Çöken adres yığında yok (boş işleve atlama, macOS): işleyicinin kendi çağrıları ve sinyal dönüşü atlanır.
        const Modul* m = nullptr;
        for (bas = 0; bas < n - 1 && (m = modulu(std::uintptr_t(cagrilar[bas]))) && m->kendi; ++bas) { }
    }
    satir.yaz("Y");
    if (aranan == pc)
        satir.adres(pc);
    for (int i = bas + 1; i < n; ++i)
        satir.adres(std::uintptr_t(cagrilar[i]) - 1);
    satir.gonder();
}

void isleyici(int no, siginfo_t* bilgi, void* baglam)
{
    const int eskiHata = errno;
    int i = 0;
    while (i < SINYAL_SAYISI - 1 && SINYALLER[i].no != no)
        ++i;

    if (cokuyor.exchange(true)) {
        // Başka bir iş parçacığı kaydederken bu da çöktü: süreci o bitirir. İşleyicinin kendisi çöktüyse beklenmez.
        if (!::pthread_equal(cokenParcacik, ::pthread_self()))
            ::sleep(BEKLEME_SN + 1);
        oncekileriGeriKoy();
        hemenBirak(cokenSinyal);
        return;
    }
    cokenSinyal = no;
    cokenParcacik = ::pthread_self();

    struct sigaction alarmda {};
    alarmda.sa_handler = sureDoldu;
    sigemptyset(&alarmda.sa_mask);
    ::sigaction(SIGALRM, &alarmda, nullptr);
    sigset_t s;
    sigemptyset(&s);
    sigaddset(&s, SIGALRM);
    ::pthread_sigmask(SIG_UNBLOCK, &s, nullptr);
    ::alarm(BEKLEME_SN);

    kaydet(no, SINYALLER[i].ad, baglam);

    ::alarm(0);
    oncekileriGeriKoy();
    // İşlemcinin verdiği sinyalde dönmek yeter: aynı komut yeniden çalışır, sinyal bu kez sisteme gider ve raporda gerçek adres
    // ve neden kalır. abort() ya da kill ile gelen kendiliğinden yinelenmez: yeniden yollanır, dönünce teslim edilir.
    const int neden = bilgi ? bilgi->si_code : 0;
    if (no == SIGABRT || neden <= 0 || neden == SI_USER || neden == SI_QUEUE)
        ::raise(no);
    errno = eskiHata;
}

// ---- Kurulum ve okuma ----

[[noreturn]] void sonlandir()
{
    sonlandiran = __builtin_extract_return_addr(__builtin_return_address(0));
    if (const std::type_info* t = abi::__cxa_current_exception_type())
        turAyarla(t->name());
    if (oncekiSonlandirici)
        oncekiSonlandirici();
    std::abort();
}

bool izinli(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c && std::strchr("_.:<>+-", c));
}

// Boşluk ve ayraçlar `_` olur; dosya yolunun yalnız son parçası kalır.
template<size_t N>
void adKopyala(char (&hedef)[N], const char* kaynak)
{
    size_t n = 0;
    for (; *kaynak && n + 1 < N; ++kaynak)
        hedef[n++] = izinli(*kaynak) ? *kaynak : '_';
    if (n == 0)
        hedef[n++] = '-';
    hedef[n] = 0;
}

void modulEkle(const char* yol, bool kendi, const unsigned char* kimlik, std::uintptr_t bas, std::uintptr_t son,
               std::uintptr_t kayma)
{
    if (modulSayisi >= int(std::size(moduller)) || bas >= son)
        return;
    Modul& m = moduller[modulSayisi++];
    m = {bas, son, kayma, {}, kendi};
    if (!kendi) {
        const char* ayrac = std::strrchr(yol, '/');
        adKopyala(m.ad, ayrac ? ayrac + 1 : yol);
        return;
    }
    // Programın adı sabittir: dosyayı kullanıcı yeniden adlandırmış olabilir.
    const QByteArray ad = "okur." + (kimlik ? QByteArray(reinterpret_cast<const char*>(kimlik), 4).toHex() : QByteArray("0"));
    adKopyala(m.ad, ad.constData());
}

#ifdef Q_OS_MACOS
void modulleriOku()
{
    for (std::uint32_t i = 0; i < _dyld_image_count(); ++i) {
        const auto* baslik = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(i));
        if (!baslik || baslik->magic != MH_MAGIC_64)
            continue;
        const auto kayma = std::uintptr_t(_dyld_get_image_vmaddr_slide(i));
        std::uintptr_t bas = 0, son = 0;
        const unsigned char* kimlik = nullptr;
        const auto* komut = reinterpret_cast<const load_command*>(baslik + 1);
        for (std::uint32_t k = 0; k < baslik->ncmds; ++k) {
            if (komut->cmd == LC_SEGMENT_64) {
                const auto* bolut = reinterpret_cast<const segment_command_64*>(komut);
                if (std::strcmp(bolut->segname, SEG_TEXT) == 0) {
                    bas = std::uintptr_t(bolut->vmaddr) + kayma;
                    son = bas + std::uintptr_t(bolut->vmsize);
                }
            } else if (komut->cmd == LC_UUID) {
                kimlik = reinterpret_cast<const uuid_command*>(komut)->uuid;
            }
            komut = reinterpret_cast<const load_command*>(reinterpret_cast<const char*>(komut) + komut->cmdsize);
        }
        modulEkle(_dyld_get_image_name(i), baslik->filetype == MH_EXECUTE, kimlik, bas, son, kayma);
    }
}
#else
int modulOku(dl_phdr_info* b, size_t, void* veri)
{
    bool& ilk = *static_cast<bool*>(veri);   // ilk girdi programın kendisidir
    std::uintptr_t bas = UINTPTR_MAX, son = 0;
    const unsigned char* kimlik = nullptr;
    for (int i = 0; i < b->dlpi_phnum; ++i) {
        const auto& p = b->dlpi_phdr[i];
        const std::uintptr_t adres = b->dlpi_addr + p.p_vaddr;
        if (p.p_type == PT_LOAD) {
            bas = std::min(bas, adres);
            son = std::max(son, adres + std::uintptr_t(p.p_memsz));
        } else if (p.p_type == PT_NOTE && ilk) {
            // Not: ad boyu, içerik boyu, tür; ad ve içerik bölütün hizasına (4 ya da 8) yuvarlanır.
            const size_t hiza = p.p_align == 8 ? 8 : 4;
            const auto yuvarla = [hiza](size_t n) { return (n + hiza - 1) & ~(hiza - 1); };
            for (size_t y = 0; y + sizeof(ElfW(Nhdr)) <= p.p_memsz;) {
                const auto* n = reinterpret_cast<const ElfW(Nhdr)*>(adres + y);
                const size_t icerik = yuvarla(sizeof(*n) + n->n_namesz);
                if (n->n_type == NT_GNU_BUILD_ID && n->n_namesz == 4 && n->n_descsz >= 4)
                    kimlik = reinterpret_cast<const unsigned char*>(n) + icerik;
                y += yuvarla(icerik + n->n_descsz);
            }
        }
    }
    modulEkle(b->dlpi_name ? b->dlpi_name : "", std::exchange(ilk, false), kimlik, bas, son, b->dlpi_addr);
    return 0;
}
void modulleriOku()
{
    bool ilk = true;
    ::dl_iterate_phdr(modulOku, &ilk);
}
#endif

} // namespace

void turAyarla(const char* tur)
{
    if (tur && !turYazildi.test_and_set())
        adKopyala(istisnaTuru, tur);
}

bool kur(const QString& yol, const QByteArray& surum, const std::atomic<quint64>* izler, const std::atomic<quint64>* hesap,
         YiginIslevi yigin)
{
    if (dosya >= 0)
        return false;
    dosya = ::open(QFile::encodeName(yol).constData(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (dosya < 0)
        return false;
    adKopyala(surumMetni, surum.constData());
    izKaynagi = izler;
    hesapKaynagi = hesap;
    if (yigin)
        yiginIslevi = yigin;
    modulleriOku();
    void* isit[4];
    ::backtrace(isit, 4);   // ilk çağrı libgcc_s'i yükler ve bellek ayırır: çökerken olmasın

    stack_t yiginYeri{};
    yiginYeri.ss_sp = ayriYigin;
    yiginYeri.ss_size = sizeof(ayriYigin);
    ::sigaltstack(&yiginYeri, nullptr);

    oncekiSonlandirici = std::set_terminate(sonlandir);
    struct sigaction yeni {};
    yeni.sa_sigaction = isleyici;
    yeni.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&yeni.sa_mask);
    for (int i = 0; i < SINYAL_SAYISI; ++i)
        ::sigaction(SINYALLER[i].no, &yeni, &oncekiler[i]);
    return true;
}

QList<Kayit> oku(const QByteArray& icerik)
{
    constexpr int YER_AZAMI = 5;
    const auto yerler = [](const QList<QByteArray>& alanlar, qsizetype bas) {
        QStringList kendi, hepsi;
        for (qsizetype i = bas; i < alanlar.size(); ++i) {
            const bool bizim = alanlar.at(i).startsWith('*');
            const QString y = QString::fromLatin1(bizim ? alanlar.at(i).mid(1) : alanlar.at(i));
            if (y == QLatin1String("-"))
                continue;
            hepsi << y;
            if (bizim)
                kendi << y;
        }
        // Tek kendi çağrımız (main) hiçbir şey söylemez: o zaman Qt'nin çağrıları da yazılır.
        const QStringList secilen = (kendi.size() >= 2 ? kendi : hepsi).mid(0, YER_AZAMI);
        return secilen.isEmpty() ? QStringLiteral("-") : secilen.join(u'|');
    };
    QList<Kayit> kayitlar;
    bool acik = false;   // son C satırının Y'si bekleniyor
    const QList<QByteArray> satirlar = icerik.split('\n');
    for (qsizetype i = 0; i + 1 < satirlar.size(); ++i) {   // sonuncusu satır sonundan sonrasıdır: yarım
        const QList<QByteArray> a = satirlar.at(i).split(' ');
        if (a.first() == "Y" && acik) {
            acik = false;
            if (const QString y = yerler(a, 1); y != QLatin1String("-"))
                kayitlar.last().yer = y;
        } else if (a.first() == "C" && a.size() == 8) {
            bool anTamam = false, izTamam = false, hesapTamam = false;
            Kayit k{QString::fromLatin1(a.at(1)), a.at(2).toLongLong(&anTamam), QString::fromLatin1(a.at(3)), yerler(a, 7),
                    a.at(5).toULongLong(&izTamam, 16), a.at(6).toULongLong(&hesapTamam, 16)};
            acik = anTamam && izTamam && hesapTamam;
            if (!acik)
                continue;
            if (a.at(4) != "-") {
                int durum = 0;
                const std::unique_ptr<char, void (*)(void*)> ad(
                    abi::__cxa_demangle(a.at(4).constData(), nullptr, nullptr, &durum), std::free);
                k.tur = durum == 0 && ad ? QString::fromLatin1(ad.get()) : QString::fromLatin1(a.at(4));
            }
            kayitlar << k;
        }
    }
    return kayitlar;
}

} // namespace kelam::cokme
