# Orman altın fikstürleri

Android orman üreticisinin (`forest-art/.../forest3d/nature`) döktüğü altın sahneler. Masaüstünün C++
çevirisi (`masaustu/src/cekirdek/orman/`) bunlarla bayt bayt karşılaştırılır.

## Yeniden üretme

```sh
masaustu/araclar/orman-altin-uret.sh
```

Betik eski `*.json.qz` dosyalarını siler, `MASAUSTU_ALTIN=<bu klasör>` ile
`:forest-art:testDebugUnitTest --rerun --tests '*MasaustuAltinDokumTest*'` koşar (test:
`forest-art/src/test/java/com/huangder/lumibooks/forest3d/nature/MasaustuAltinDokumTest.kt`), sonra dosya
listesini ve toplam boyutu basar. Qt derlemesiyle aynı anda koşturma (8 GB RAM). Çıktı belirlenimcidir: iki
koşu aynı `sha256sum` verir.

**Android orman kodu değişirse fikstürleri yeniden üret ve kaydet. Masaüstü testleri kırılırsa C++'ı
Kotlin'e uydur; fikstürü elle düzeltme.** `sahne-*.json.qz` içindeki `generation`
(`NatureForest.GENERATION`) Kotlin'in kural sürümüdür.

## Dosya biçimi

Her dosya Qt `qUncompress` biçimidir: 4 bayt büyük-sonlu açık uzunluk + zlib akışı (Java `Deflater`,
en iyi sıkıştırma). İçi UTF-8 JSON; nesnelerin anahtar sırası aşağıdaki gibidir (anlamı sıraya bağlı değil).

Değer kodlaması:

| JSON'da | Anlamı |
|---|---|
| `"f:3f800000"` | Kotlin `Float`: `Float.floatToRawIntBits`, 8 küçük harf onaltılık |
| `"d:3ff0000000000000"` | Kotlin `Double`: `Double.doubleToRawLongBits`, 16 onaltılık |
| `"20458"` (metin) | Kotlin `Long` (tohumlar), ondalık |
| düz sayı | `Int` |
| `true`/`false` | `Boolean` |
| `"2026-01-05"` | `LocalDate`, ISO |
| `null` | yok (`null`) |

Aşağıda `F` bir `"f:…"` dizgesi, `I` tamsayı, `S` dizge, `B` mantıksal değer demektir. Dizilerin hepsi
Kotlin'deki sırayla yazılır (sıra da karşılaştırılır).

Ortak parçalar:

- **Levha** (`Slab`): `[model S, width I, depth I, height I, centerX F, centerZ F, baseY F, yaw F, top F]`.
  `width`/`depth`/`height` birim cinsinden (levhanın dudağı hariç); `model` = `Hill_<uzun>x<kısa>x<yükseklik>`.
- **Örnek** (`ModelInstance`): `[model S, colour I, x F, y F, z F, yaw F, scale F, sway I, phase F, ground B]`;
  `sway`: 0 `NONE`, 1 `TREE`, 2 `PLANT`.
- **Biyom** adları: `GREEN`, `TEAL`, `AUTUMN`, `BLOSSOM`. **Aile** (`TreeFamily`): `PINE`, `ROUND`, `BLOCKY`,
  `UMBRELLA`. **Yön** (`Side`): `NORTH`, `EAST`, `SOUTH`, `WEST`.
- **Geçmiş** (`history`): `{"trees": [[tarih S, completed B], …], "firstDay": S|null, "today": S, "growth": F|null}`.
  `trees` `NatureForest.grow`'a verilen sırada (sıralı olmayabilir; `grow` kendisi `(tarih, !completed)`
  ile kararlı sıralar). `firstDay` `grow`'un ikinci bağımsız değişkeni. `today` `todayLook`'a verilen gün.
  `growth` null değilse bugünün ağacı `TodayTree(forest.todayLook(today), growth)`'tür, null ise sahneler
  `today = null` ile kurulur.

### `temel.json.qz`

```
{
  "splitmix": [ {                      // 6 tohum: 0, 1, -1, 7, 20555, Long.MIN_VALUE
    "seed": "0",
    "nextLong": ["…"×20],              // Long'lar metin
    "nextInt": [{"n": 1, "values": [I×20]}, {"n": 7, …}, {"n": 100, …}, {"n": 2147483647, …}],
    "nextIntRange": {"from": -1, "until": 2, "values": [I×20]},   // nextInt(-1, 2)
    "nextFloat": [F×20]
  } ],
  "fdlibm": [[x D, StrictMath.sin(x) D, StrictMath.cos(x) D] ×4000]
}
```

Her dizi (`nextLong`, her `nextInt` n'si, `nextIntRange`, `nextFloat`) **yeni** bir `SplitMix(seed)`'den
çekilir. `fdlibm` girdileri: ±0, ±`Double.MIN_VALUE`, ±1e-300, ±1e-8, ±1e9, 1e22, 1e300, `Double.MAX_VALUE`;
k·π (k = −50..50) ve her birinin ±1 ulp'si; tek k ile k·π/2 (−49..49) ±1 ulp; tek k ile k·π/4 (−7..7);
2^19·π/2, 2^20·π/2, 2^28, 2^52, 2^60 (±, +1 ulp, −1 ulp); kalanı −1000..1000 düzgün (SplitMix(12345)).
NaN ve sonsuz yoktur.

### `plan-<n>.json.qz` (n = 0..3; tohumlar 19800, 19837, 20555, 31337)

```
{
  "seed": "19800",
  "window": {"x0": -40, "z0": -40, "width": 81, "height": 81},
  "levels": [I × 81·81],     // WorldPlan.levels(-40, -40, 81, 81): satır satır (z dış, x iç)
  "pieceOf": [I × 81·81],    // WorldPlan.pieceOf(x, z), aynı sırayla
  "pieces": [ {              // WorldPlan.piece(0..11)
    "index": I,
    "node": [i I, j I],      // WorldPlan.node(index): kafes karesi
    "centre": [centreX F, centreZ F],
    "offset": [offsetX F, offsetZ F],
    "cells": [[x I, z I], …],          // WorldPlan.cells(index): z dış, x iç
    "bounds": [minX F, maxX F, minZ F, maxZ F],   // NatureTerrain sınırları (dudak dahil), yerel
    "slabs": [Levha, …],               // terrain.slabs, yerel koordinat, sırasıyla
    "colours": [I, …],                 // NatureForest.colours(plan, piece): her levhanın rengi
    "biome": S                         // Biomes.ofPiece(seed, index, centreX, centreZ)
  } ×12 ],
  "underside": [Levha, …],   // PieceTerrain.underside(12 parçanın taban levhaları, dünya koordinatında)
  "undersides": [[Levha, …] ×11],   // k = 1..11: ilk k parçanın taban levhalarından underside
  "biomes": {"x0": F, "z0": F, "step": F, "width": 25, "height": 25, "values": [S × 625]}
}
```

`underside` girdisi: her parçanın `baseY == -4` levhaları, `centerX + offsetX`, `centerZ + offsetZ` ile
(sıra: parça 0'ın levhaları, sonra parça 1'in …). `undersides[k - 1]` aynı girdinin yalnız ilk k parçası;
bazılarında `PieceTerrain.search` 20 000 adım bütçesinde kesilir ve daha çok adımla başka sonuç verirdi (bütçeyi
masaüstünde sabitler). `biomes`: `Biomes.at(seed, x, z)`; x = x0 + step·i,
z = z0 + step·j (−96..96, adım 8), satır satır (j dış, i iç).

### `ada-<vaka>.json.qz`

```
{
  "case": S,
  "history": Geçmiş,
  "seed": "…",                // forest.seed
  "islands": [ {              // forest.islands, sırasıyla
    "index": I,
    "offset": [offsetX F, offsetY F, offsetZ F],
    "biome": S,
    "isFull": B,
    "bounds": [minX F, maxX F, minZ F, maxZ F],      // terrain, yerel, dudak dahil
    "slabs": [Levha, …],                            // terrain.slabs (yerel)
    "slabColours": [I, …],
    "spots": {
      "desertSide": S,
      "list": [[id I, x F, y F, z F, grove I, family S], …],   // IslandSpots.spots (yerel)
      "greenOrder": [I, …],
      "dryOrder": [I, …]
    },
    "plantings": [[spotId I, tarih S, completed B], …],      // dikim sırasıyla
    // --- uzun-1800'de aşağıdakiler yoktur (boyut için) ---
    "plates": [I, …],              // SpotPlanner.plates(terrain): her levhanın plakası
    "surface": {
      "x0": F, "z0": F, "step": F, "width": I, "height": I,
      "heights": [F|null, …],      // IslandSurface.heightAt(x, z) (null: ada dışı)
      "plantable": "0123…"         // her nokta bir karakter: '0' + (isPlantable(x,z,0) ? 1 : 0) + (isPlantable(x,z,0.6) ? 2 : 0)
    },
    "ledges": [[x F, z F, y F, outX F, outZ F, kind S], …],   // IslandSurface.ledges; kind WALL_FOOT | DROP_EDGE
    "desertEmpty": B,              // island.desert.isEmpty
    "props": [[kind S, model S, colour I, x F, y F, z F, yaw F, scale F, radius F, phase F, clump I], …],
                                   // IslandDressing.layout(island) (yerel); kind GRASS|BUSH|BOULDER|SPIRE
    "dressed": [Örnek, …],         // forest.dressingOf(island, false) = island.dressed (dünya koordinatı)
    "dressedToday": [Örnek, …] | null   // son ada için forest.dressingOf(island, true); diğerlerinde null
  } ]
}
```

`surface` ızgarası: `width = ((maxX - minX) / 0.25f).toInt() + 1`, `height` z için aynı; nokta (i, j):
`x = minX + i * 0.25f`, `z = minZ + j * 0.25f` (Float aritmetiği; değerler tam). Satır satır (j dış, i iç).

### `sahne-<vaka>.json.qz`

```
{
  "case": S,
  "generation": I,            // NatureForest.GENERATION
  "history": Geçmiş,
  "seed": "…",
  "islandCount": I,
  "todaySpot": {"island": I, "spot": I},          // forest.todaySpot(): ada index'i ve yer id'si
  "todayLook": {"model": S, "colour": I, "scale": F, "yaw": F},   // forest.todayLook(history.today)
  "island": Sahne,            // NatureScene.island(forest, today)
  "world": Sahne,             // NatureScene.world(forest, today)
  "sapling": Sahne,           // NatureScene.sapling(today?.look, today?.growth ?: 0f)
  "saplingLook": Sahne        // NatureScene.sapling(todayLook, 1f)
}
```

**Sahne** (`ForestScene3D`):

```
{
  "bounds": [minX F, maxX F, minZ F, maxZ F, maxY F],
  "instances": [Örnek, …],
  "framed": [[index I, Örnek], …],    // yalnız framed[index] != instances[index] olanlar; uzunluk aynı
  "drySpots": [[x F, z F, radius F, y F], …],
  "mask": null | {"minX": F, "minZ": F, "maxX": F, "maxZ": F, "width": I, "height": I,
                  "sand": base64(pixels), "levels": base64(levels)},     // DryMask; satır satır
  "caps": [{"colour": I, "top": F, "positions": [F…], "inside": [F…], "indices": [I…]}, …],
  "sha256": S                 // Sahne özeti (aşağıda)
}
```

`framed` tam listesi: `instances`'ın kopyası, sonra her `[index, Örnek]` çifti o sırayı değiştirir.

`sahne-uzun-1800.json.qz` yalnız boyut içindir: `island`, `sapling`, `saplingLook`, `todaySpot` yoktur;
`world` şu nesnedir:

```
{"bounds": [F×5], "instanceCount": I, "capCount": I, "drySpotCount": I, "maskSize": [width I, height I] | null,
 "sha256": S, "parts": {"instances": S, "framed": S, "drySpots": S, "mask": S, "caps": S}}
```

### Sahne özeti (SHA-256)

`sha256` küçük harf onaltılık SHA-256'dır; girdisi şu bayt dizisidir (bütün tamsayılar 4 bayt büyük-sonlu,
her float `floatToRawIntBits` ile 4 bayt büyük-sonlu):

1. `instances`: sayı; her örnek için model adının UTF-8 bayt sayısı, baytları, `colour`, `x`, `y`, `z`,
   `yaw`, `scale`, `sway` (0/1/2), `phase`, `ground` (1 bayt: 0/1).
2. `bounds`: `minX`, `maxX`, `minZ`, `maxZ`, `maxY`.
3. `framed`: 1. maddedeki gibi (tam liste).
4. `drySpots`: sayı; her biri `x`, `z`, `radius`, `y`.
5. `mask`: yoksa tek bayt 0; varsa 1 bayt 1, `minX`, `minZ`, `maxX`, `maxZ`, `width`, `height`, sonra
   `pixels` baytları (`width·height`), sonra `levels` baytları.
6. `caps`: sayı; her kapak için `colour`, `top`, `positions` sayısı + değerleri, `inside` sayısı + değerleri,
   `indices` sayısı + değerleri (Int).

`parts` her maddeyi tek başına özetler (1 → `instances`, 3 → `framed`, 4 → `drySpots`, 5 → `mask`,
6 → `caps`).

### `tarama.json.qz`

Eşitlik kırıcı taraması: sabit vakalarda eşit sıralama anahtarı yoktur; bu dosya birçok rastgele geçmişin
sahnelerini yalnız örnek sayısı ve özetiyle tutar.

```
{
  "generation": I,            // NatureForest.GENERATION
  "seed": "1952543341",       // SWEEP_SEED (0x7461726D)
  "histories": [ {            // SWEEP_COUNT (320) geçmiş
    "history": Geçmiş,
    "islandCount": I,
    "island": {"count": I, "sha256": S},    // NatureScene.island(forest, today): örnek sayısı, Sahne özeti
    "world": {"count": I, "sha256": S},     // NatureScene.world(forest, today)
    "sapling": {"count": I, "sha256": S}    // NatureScene.sapling(today?.look, today?.growth ?: 0f)
  } ]
}
```

Geçmişler tek bir `SplitMix(SWEEP_SEED)`'den sırayla çekilir (`MasaustuAltinDokumTest.sweepCase`): 1/16'sı boş
(`firstDay` = başlangıç), öbürleri 1..400 gün; başlangıç 2000-01-01 + 0..30·365 gün; her geçmişin kurumuş payı
0..1; dörtte birinde günlerin %0..30'u aynı tarihte ikinci bir kayıt alır; günler arada 1..4 gün atlar; üçte biri
karışık sırada; dörtte birinde `firstDay` (yok sayılır), dörtte birinde bugünün ağacı (büyüme 0..1).

### `modeller.json.qz`

```
{
  "packs": ["kaykit/models.bin", "kaykit/hills.bin"],
  "vertexBytes": 20,
  "vertexCount": I, "indexCount": I,      // birleşik tamponlar
  "models": [ {                           // KayKitModels.read birleşik tablosu, paket ve dosya sırasıyla
    "name": S, "firstVertex": I, "vertexCount": I,
    "firstIndex": I,                      // indexOffset / 4
    "indexCount": I,
    "bounds": [minX F, minY F, minZ F, maxX F, maxY F, maxZ F],   // paket başlığındaki değerler
    "minY": F, "maxY": F,
    "radius": F,                          // max(-minX, maxX, -minZ, maxZ)
    "colourShifts": [F×16]                // renk 1..8 için (du, dv)
  } ],
  "firstVertices": [Köşe ×50], "lastVertices": [Köşe ×50],
  "firstIndices": [I ×50], "lastIndices": [I ×50]       // 32 bit, birleşik tampona göre (firstVertex eklenmiş)
}
```

Köşe: `[x F, y F, z F, nx I, ny I, nz I, pad I, u I, v I]`: normal işaretli 8 bit, `pad` 0, u/v işaretsiz
16 bit (normalleştirilmiş).

### `kamera.json.qz`

```
{
  "sunDirection": [F×3],                  // ForestLighting.Day.sunDirection
  "views": [ {                            // 12 görüş
    "scene": {"file": "sahne-bugunlu.json.qz", "key": "island"},   // hangi sahne
    "aspect": F,                          // en / boy: 1.6, 1, 0.5625
    "viewpoint": {"yaw": F, "pitch": F, "zoom": F, "panX": F, "panZ": F},   // ForestViewpoint
    "camera": {"target": [F×3], "distance": F, "yaw": F, "pitch": F, "fieldOfView": F,
               "lightTurn": F, "near": F, "far": F},            // viewpoint.camera(scene, aspect, models)
    "eye": [F×3],
    "view": [F×16], "projection": [F×16], "viewProjection": [F×16],  // sütun öncelikli (OpenGL)
    "sun": [F×3],                         // sunDirection, lightTurn derece y çevresinde döndürülmüş
    "sunRadius": F,
    "sunMatrix": [F×16]                   // ForestRenderer.lightMatrices: ortho × lookAt
  } ]
}
```

`viewpoint.pitch` 35°'ye eklenen farktır (sonuç 15..70'e kırpılır); `yaw` en iyi yüzün (20, 110, 200, 290)
üstüne eklenir. Görüşler: `bugunlu` ada (4), `uzun-260` dünya (4), `bugunlu` fidan (3) ve `saplingLook` (1).
`near = max(0.5, distance·0.05)`, `far = distance·4`. Kamera ekran içindir: karşılaştırma toleranslıdır
(bit eşitliği beklenmez). JVM'de `android.opengl.Matrix` yalnız taslaktır; test
`forest-art/src/test/java/android/opengl/Matrix.java` ile AOSP'nin aynı float hesabını kullanır.

## Vakalar

| Vaka | Geçmiş |
|---|---|
| `bos` | boş; `firstDay` = bugün = 2026-01-05 |
| `tek-gun` | 2026-01-05 sağlıklı; bugün 2026-01-06 |
| `ada-doluyor` | 2026-01-06'dan 14 gün (ilk adası 16 yerli tohum: ada dolmadan), 3., 7. ve 11. günler kuru (0'dan sayılır); bugün 2026-01-20 |
| `cok-kuru` | 2025-03-01'den 40 gün, i. gün (0'dan) `i % 5 ∈ {0, 2, 4}` ise kuru (%60); bugün 2025-04-10 |
| `ayni-tarih` | 2024-09-17'den 10 tarih; 3. gün önce true sonra false, 8. gün önce false sonra true; liste karışık sırada |
| `uzun-260` | 2023-06-30'dan 260 gün; `SplitMix(7).nextInt(4) != 0` sağlıklı |
| `bugunlu` | `ada-doluyor` + bugünün ağacı, büyüme 0.37 |
| `uzun-1800` | 2021-01-04'ten 1800 gün; `SplitMix(1800).nextInt(4) != 0` sağlıklı; yalnız dünya özeti |
| `tarama` | 320 rastgele geçmiş (`tarama.json.qz`); yalnız örnek sayıları ve özetler |

Geçmişlerin kendisi her dosyanın `history` alanındadır; C++ testleri onu okur, yeniden üretmez.
