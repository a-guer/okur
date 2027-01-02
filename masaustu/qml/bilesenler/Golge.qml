import QtQuick
import QtQuick.Effects

// CSS `box-shadow: 0 <oteleme>px <bulanik>px <yayilma>px <renk>`: hedefin boyutunda, yuvarlatılmış kutunun gölgesi.
// CSS'teki gibi yalnız kutunun dışında çizilir (ters maske içini siler); saydam cam dolgusunun altını karartmaz.
// Bulanıklık eşlemesi ölçümle (keskin kenarın profili, Mesa llvmpipe, Qt 6.10): blurMax 64 × shadowBlur 0.85
// ≈ Gauss σ 16 = CSS 32 px (gölge bulanıklığı 2σ'dır); profilin en büyük sapması gölge yoğunluğunun %3'ü.
// 32 px'in üstünde (okuma kâğıdının gölgesi 54 px) shadowBlur 1'de kalır, blurMax orantılı büyür
// (CamPanel'deki 64 üstü blurMax ölçümüyle tutarlı); 32 px'e kadar blurMax 64'te kalır.
// `yayilma` (CSS spread) yalnız eksi ya da 0: gölgenin kaynağı kutudan her yanda o kadar küçüktür, köşesi de o kadar
// azalır. Kaynak, kutu boyundaki saydam bir kabın içindedir (MultiEffect kaynağı kendi kutusuna gerer). MultiEffect kendi
// iç payını (bulanıklığın taştığı alan) yalnız kaynağın katmanına verir; maske ayrı öğeyken aynı alanı (itemRect) maskeye
// biz veririz, yoksa maske paya gerilir ve gölgenin tamamını siler (ölçüldü, Qt 6.10).
MultiEffect {
    id: golge
    objectName: "golgeEtkisi"
    property real yaricap: Tema.yaricap
    // Varsayılan tema gölgesi; başka gölge isteyen yer verir (ör. seçim çubuğu: 0 10 24 rgba(0,0,0,.25)).
    property color renk: Tema.golgeRenk
    property real oteleme: Tema.golgeY
    property real bulanik: Tema.golgeBulanik
    property real yayilma: 0

    source: yayilma < 0 ? kaynakKabi : sekil
    autoPaddingEnabled: true
    shadowEnabled: true
    // Renk opak verilir, alfası shadowOpacity'ye: MultiEffect shadowColor'ı öncül çarpımlı sayar; yarı saydam
    // renk (t04: rgba(20,32,43,.12)) gölgeyi koyulaştırmak yerine arka planı açıyordu (ölçüldü, +10 düzey).
    shadowColor: Qt.rgba(golge.renk.r, golge.renk.g, golge.renk.b, 1)
    shadowOpacity: golge.renk.a
    shadowHorizontalOffset: 0
    shadowVerticalOffset: golge.oteleme
    blurMax: Math.max(64, Math.ceil(64 * 0.85 * golge.bulanik / 32))
    shadowBlur: Math.min(1, 0.85 * golge.bulanik / 32)
    maskEnabled: true
    maskInverted: true
    maskSource: sekil

    Binding {
        target: sekil.layer
        property: "sourceRect"
        when: golge.yayilma < 0
        value: golge.itemRect
    }

    Rectangle {
        id: sekil
        objectName: "golgeMaskesi"
        width: golge.width
        height: golge.height
        radius: golge.yaricap
        color: "black"
        antialiasing: true
        visible: false
        layer.enabled: true
    }

    Item {
        id: kaynakKabi
        width: golge.width
        height: golge.height
        visible: false
        layer.enabled: golge.yayilma < 0
        Rectangle {
            objectName: "golgeKaynagi"
            x: -golge.yayilma
            y: -golge.yayilma
            width: Math.max(0, golge.width + 2 * golge.yayilma)
            height: Math.max(0, golge.height + 2 * golge.yayilma)
            radius: Math.max(0, golge.yaricap + golge.yayilma)
            color: "black"
            antialiasing: true
        }
    }
}
