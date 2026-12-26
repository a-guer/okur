// Gerçek külliyata muhtaç QML sınamaları (yardimci/Varlik.h'nin eşi): külliyat yoksa çağıran sınama nedeniyle atlanır,
// kabul koşusunda (KELAM_KABUL_ZORUNLU=1) düşer. Kullanım: Varlik.kulliyatGerek(testCase) — init()'te ya da işlevin başında.
.import KelamVarlik 1.0 as V

function kulliyatGerek(sinama) {
    if (V.Varlik.kulliyat)
        return
    if (V.Varlik.zorunlu)
        sinama.fail(V.Varlik.neden)
    sinama.skip(V.Varlik.neden)
}
