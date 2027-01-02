#include "arayuz/Yardimci.h"

#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/NotMetni.h"

#include <QClipboard>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QQmlFile>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextOption>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX   // std::min/std::max makrolara dönmesin
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace kelam {

#if defined(Q_OS_MACOS)
bool macHareketAzalt();   // HareketAzaltMac.mm: NSWorkspace accessibilityDisplayShouldReduceMotion
#endif

bool Yardimci::hareketAzalt() const
{
    static const bool deger = [] {
        const QByteArray ortam = qgetenv("KELAM_HAREKET_AZALT");
        if (!ortam.isEmpty())
            return ortam != "0";
#if defined(Q_OS_MACOS)
        return macHareketAzalt();
#elif defined(Q_OS_WIN)
        BOOL animasyon = TRUE;
        return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animasyon, 0) && !animasyon;
#elif defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
        const QSettings kde(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals"),
            QSettings::IniFormat);
        if (kde.value(QStringLiteral("KDE/AnimationDurationFactor"), 1.0).toDouble() == 0.0)
            return true;
        const QString gsettings = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
        if (gsettings.isEmpty())
            return false;
        QProcess p;
        p.start(gsettings, {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("enable-animations")});
        return p.waitForFinished(500) && p.exitCode() == 0 && p.readAllStandardOutput().trimmed() == "false";
#else
        return false;
#endif
    }();
    return deger;
}

bool Yardimci::dosyaVar(const QUrl& adres) const
{
    const QString yol = QQmlFile::urlToLocalFileOrQrc(adres);
    return !yol.isEmpty() && QFileInfo(yol).isFile();
}

QString Yardimci::yerelYol(const QUrl& adres) const
{
    return adres.isLocalFile() ? adres.toLocalFile() : QString();
}

QString Yardimci::buyukHarf(const QString& metin) const
{
    static const QLocale turkce(QLocale::Turkish, QLocale::Turkey);
    return turkce.toUpper(metin);
}

QString Yardimci::mushafliHtml(const QString& metin, qreal punto) const
{
    return kelam::mushafliHtml(metin, punto);
}

QString Yardimci::notStili(const QString& govdeAilesi, int punto, const QColor& kirmizi) const
{
    GovdeYazisi yazi = GovdeYazisi::Lora;
    for (const GovdeYazisi y : {GovdeYazisi::Literata, GovdeYazisi::HerkulSouven})
        if (YaziTipleri::govdeAilesi(y) == govdeAilesi)
            yazi = y;
    return kelam::notStili(yazi, punto, kirmizi);
}

QString Yardimci::notHtml(const QString& duzenlemeMetni, const QColor& soluk) const
{
    return anytype::NotBloklari::ekranHtml(anytype::NotBloklari::bloklar(duzenlemeMetni), soluk.name());
}

QString Yardimci::notMetni(const QString& duzenlemeMetni) const
{
    return anytype::NotBloklari::gorunenMetin(anytype::NotBloklari::bloklar(duzenlemeMetni));
}

void Yardimci::notuKopyala(const QString& duzenlemeMetni) const
{
    const QJsonArray b = anytype::NotBloklari::bloklar(duzenlemeMetni);
    auto* veri = new QMimeData;   // panonun olur
    veri->setText(notMetni(duzenlemeMetni));   // birincil seçimle aynı dönüştürücü (8c düzeltme turu 4, Mi-1)
    veri->setHtml(anytype::NotBloklari::html(b));
    QGuiApplication::clipboard()->setMimeData(veri);
}

void Yardimci::birincilSecimeKoy(const QString& metin) const
{
    QClipboard* pano = QGuiApplication::clipboard();
    if (pano->supportsSelection() && pano->text(QClipboard::Selection) != metin)
        pano->setText(metin, QClipboard::Selection);
}

QVariantList Yardimci::metinAraliklari(const QString& metin, const QFont& yazi, qreal genislik, bool ikiYana,
                                       qreal satirYuksekligi, int bas, int uzunluk) const
{
    QVariantList sonuc;
    const int son = bas + uzunluk;
    if (genislik <= 0 || bas < 0 || uzunluk <= 0 || son > metin.size())
        return sonuc;
    QTextDocument belge;
    belge.setDocumentMargin(0);
    belge.setDefaultFont(yazi);
    QTextOption secenek(ikiYana ? Qt::AlignJustify : Qt::AlignLeft);
    secenek.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    belge.setDefaultTextOption(secenek);
    belge.setPlainText(metin);
    if (satirYuksekligi > 0) {
        QTextCursor imlec(&belge);
        imlec.select(QTextCursor::Document);
        QTextBlockFormat bicim;
        bicim.setLineHeight(satirYuksekligi, QTextBlockFormat::FixedHeight);
        imlec.mergeBlockFormat(bicim);
    }
    belge.setTextWidth(genislik);
    belge.documentLayout();   // düzeni kur
    const QTextBlock blok = belge.firstBlock();
    const QTextLayout* duzen = blok.layout();
    const QPointF blokYeri = belge.documentLayout()->blockBoundingRect(blok).topLeft();
    for (int i = 0; duzen && i < duzen->lineCount(); ++i) {
        const QTextLine satir = duzen->lineAt(i);
        const int s0 = std::max(bas, satir.textStart());
        // Satır sonundaki boşluk parçaya girmez (sözcük satır sonunda bitiyorsa da).
        int s1 = std::min(son, satir.textStart() + satir.textLength());
        while (s1 > s0 && metin.at(s1 - 1).isSpace())
            --s1;
        if (s1 <= s0)
            continue;
        const qreal x0 = satir.cursorToX(s0), x1 = satir.cursorToX(s1);
        sonuc.append(QVariantMap{{QStringLiteral("satir"), i},
                                 {QStringLiteral("x"), blokYeri.x() + std::min(x0, x1)},
                                 {QStringLiteral("genislik"), std::abs(x1 - x0)},
                                 {QStringLiteral("taban"), blokYeri.y() + satir.y() + satir.ascent()}});
    }
    return sonuc;
}

void Yardimci::satirYuksekligiVer(QQuickTextDocument* belge, qreal satirYuksekligi) const
{
    QTextDocument* d = belge ? belge->textDocument() : nullptr;
    if (!d || satirYuksekligi <= 0)
        return;
    QTextCursor imlec(d);
    imlec.select(QTextCursor::Document);
    QTextBlockFormat bicim;
    bicim.setLineHeight(satirYuksekligi, QTextBlockFormat::FixedHeight);
    imlec.mergeBlockFormat(bicim);
}

} // namespace kelam
