#include "cekirdek/dizgi/Heceleme.h"

namespace kelam {

namespace {

constexpr int enKisaSozcuk = 6;
constexpr int enAzKenar = 2;   // tirenin iki yanında kalan en az harf

bool unlu(QChar c)
{
    static const QString unluler = QStringLiteral("aeıioöuüâîûAEIİOÖUÜÂÎÛ");
    return unluler.contains(c);
}

bool sozcukKarakteri(QChar c)
{
    return c.isLetterOrNumber() || c.isMark();
}

} // namespace

QList<int> heceSinirlari(QStringView kelime)
{
    QList<int> sinirlar;
    const int n = int(kelime.size());
    if (n < enKisaSozcuk)
        return sinirlar;
    for (QChar c : kelime)
        if (!c.isLetter() || c.script() != QChar::Script_Latin)
            return sinirlar;   // rakam, hareke ya da Latin dışı harf
    int oncekiUnlu = -1;
    for (int i = 0; i < n; ++i) {
        if (!unlu(kelime[i]))
            continue;
        if (oncekiUnlu >= 0) {
            const int unsuz = i - oncekiUnlu - 1;
            // 0 ünsüz: ünlüler arası; ≥1: yalnız son ünsüz sonraki heceye geçer.
            const int sinir = unsuz == 0 ? i : i - 1;
            if (sinir >= enAzKenar && n - sinir >= enAzKenar)
                sinirlar << sinir;
        }
        oncekiUnlu = i;
    }
    return sinirlar;
}

QList<int> tireKonumlari(QStringView metin)
{
    QList<int> konumlar;
    const int n = int(metin.size());
    for (int i = 0; i < n;) {
        if (!sozcukKarakteri(metin[i])) {
            ++i;
            continue;
        }
        int j = i;
        while (j < n && sozcukKarakteri(metin[j]))
            ++j;
        for (int s : heceSinirlari(metin.sliced(i, j - i)))
            konumlar << i + s;
        i = j;
    }
    return konumlar;
}

} // namespace kelam
