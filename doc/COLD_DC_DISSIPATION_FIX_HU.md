# Elektrotermikus munkapont indítása megoldott feszültségeloszlás nélkül

Kézi javítás a **HexMG-Core 8fbb0559** alapváltozatához. A sorszámok
a változatlan forrásra vonatkoznak. Ha a korábbi javításokat már
beépítetted, az osztály és a függvény neve alapján keresd meg a helyet.
A két fájl a jelenlegi kódolásában maradhat. Az alábbi módosításokat
az eredeti forrás külön másolatában fordítottam és futtattam.

## Miért hibás az első hőforrás?

Kapcsoljunk 3 V-ot két azonos, soros cellára. A négy egyforma villamos
félcellán 0,75 V-nak kell esnie. Induláskor azonban a három belső
csomópont mind 0 V-on áll. A teljes 3 V a jobb szélső félcellára jut.
Ha a kezdeti vezetés 4 mS, a program ott 36 mW-ot számol. Ugyanazon
a hőmérsékleten a megoldott villamos eloszlásból csak 2,25 mW jutna
erre a félcellára, és a másik három is ugyanennyit termelne.

Az induló hőteljesítmény tehát a jobb szélen tizenhatszoros, az egész
mintán négyszeres. Hőmérsékletfüggő ellenállásnál és sugárzásnál ez
elég ahhoz, hogy az iteráció fizikailag érvénytelen megoldásra fusson.
A kétcellás példában a régi alapváltozat **−1049,51 °C-ot** adott.
Az ellenőrzésekkel futtatott optimalizált változat a második lépésben
megállt a sugárzás érvényességi határán. A lépés egyszerű felezésével
az iteráció a fajlagos ellenállás zérushelyéhez közelített.

Az első, még megoldott munkapont nélküli DC-közelítésből kihagyjuk
az ellenállásokban termelt hőt és ennek deriváltjait. Ekkor a villamos
egyenletek, az önálló hőforrások és a hőelvezetés már működnek. Amint
megvan az első feszültségeloszlás, a hőteljesítményt ismét kiszámítjuk.
**Már az első eredmény elfogadhatóságát is a teljes hőmérleggel
vizsgáljuk.** A rögzített iterációszámú futás és a meglevő munkapont
folytatása az eredeti eljárást használja.

## 1. Közös segédfüggvény

A `src/hmgComponent.h` fájlban a 15. sorban álló `#include <thread>`
elé vedd fel a `#include <cmath>` sort. A `SimControl` osztály
`public:` sora után, az eredeti 52. sor alá írd be az alábbiakat.

```cpp
    inline static bool coldDCPredictor = false;
    static rvt dissipationDC(rvt power) noexcept {
        return coldDCPredictor && std::isfinite(power) ? rvt0 : power;
    }
```

A feltétel azért ellenőrzi a végességet, hogy a hibás számértéket a
kezdeti lépés se változtassa észrevétlenül nullává.

## 2. A négy hőtermelő elemosztály

Ugyanebben a fájlban osztályonként két helyen kell módosítani.
A `calculateCurrent` DC-ágában a teljesítmény értékadását cseréld a
táblázat szerinti sorra. A `getYDC` függvényben az első végrehajtható
utasítás elé szúrd be a megadott feltételt. A két utolsó sor a két
hőportot képviseli. A mérőkimenetes elemekben a 2. sor az árammérésé,
ezért ott csak a 3. sortól kapcsoljuk ki a hőteljesítmény deriváltját.

| Osztály | Értékadás helye | Az új sor | A getYDC eleje | Beszúrandó sor |
|---|---:|---|---:|---|
| `ComponentConstRDiss` | 661 | `PDC = SimControl::dissipationDC(I * V);` | 690 | `if (SimControl::coldDCPredictor && y >= 2) return rvt0;` |
| `ComponentConstGMD` | 945 | `PDC = SimControl::dissipationDC(I * V);` | 980 | `if (SimControl::coldDCPredictor && y >= 3) return rvt0;` |
| `Component_Function_Controlled_I_with_const_GD` | 2874 | `PDC = SimControl::dissipationDC(-Ifull * V);` | 2942 | `if (SimControl::coldDCPredictor && y >= 2) return rvt0;` |
| `Component_Function_Controlled_I_with_const_GMD` | 3381 | `PDC = SimControl::dissipationDC(-Ifull * V);` | 3451 | `if (SimControl::coldDCPredictor && y >= 3) return rvt0;` |

A kétféle előjel a meglévő áramirányokból következik. A `P1`, `P2`,
`share`, `pars`, az árammérés és az AC-függvények változatlanok.

## 3. Csak az első egyenletrendszer kapja ezt a beállítást

A `src/hmgSimulation.cpp` fájlban a `Simulation::runDC` első
`CircuitStorage::CalculateValuesAndCurrentsDC` hívásától az első
`CircuitStorage::ForwsubsBacksubsDC` hívás végéig cseréld az eredeti
70–74. sorokat az alábbi blokkra. Az előtte lévő
`CalculateControllersDC` és az utána lévő `firstVoltageDefect` marad.

```cpp
    {
        struct ColdDCPredictor {
            explicit ColdDCPredictor(bool use) { SimControl::coldDCPredictor = use; }
            ~ColdDCPredictor() { SimControl::coldDCPredictor = false; }
        } predictor(requestedIterations == 0 && !circuitsWithDCState.contains(fullCircuitID));
        CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
        bench_now("CalculateValuesAndCurrentsDC");
        CircuitStorage::ForwsubsBacksubsDC(fullCircuitID);
    }
```

A bezáró kapcsos zárójelnél a lokális objektum kikapcsolja az ideiglenes
beállítást. Ez kivételnél is megtörténik. A 89. sorban következő újabb
kiértékelés már a tényleges hőforrásokkal dolgozik. Az időlépés
belsejében és az AC-mátrix összeállításánál nincs ilyen kivétel. Ha
az analízis előbb DC-munkapontot keres, erre az indítás arra is érvényes.

## 4. Ellenőrzés kézi számítással és futtatással

A [kétcellás kapcsolás](../tests/fixtures/cold_electrothermal_pair.hmg)
önmagában is futtatható. A hőmérsékleti ismeretlenek itt a 25 °C-hoz
viszonyított emelkedések. Cellánként 1 mm² felület jut a felső és az
alsó oldalra. A két cella azonos, így közöttük nincs hőáram.
Jelölje θ a cellaközép és s a felület hőmérséklet-emelkedését, K-ben.
A P teljesítmény **egy teljes cellára** vonatkozik.

```text
P = 0,0045 / (1 + 0,01 θ)                                      [W]
s = θ − P / (0,004 · (2,5 + 0,02 θ))                          [K]
b = 5,670374419·10⁻⁸ / (1/0,8 + 1/0,6 − 1)                    [W/(m² K⁴)]
P = 2·10⁻⁶ · (10 s + b · ((298,15 + s)⁴ − 298,15⁴))           [W]
```

A pozitív gyököt felezéssel keressük. Ekkor θ = 83,487573008 K,
s = 83,34053294 K, és P = 2,452482163 mW. A középpont **108,487573 °C**,
a felület **108,340533 °C**. A két cellaközép potenciálja
0,75 és 2,25 V. A jobb oldali árammérés választott irányában
−1,634988 mA várható.

A [próba](../tests/cold_electrothermal_runtime.py) az alapváltozathoz is
használható. A javított exe elérési útját add meg, a kimeneti könyvtár
legyen új. A fájlokat az optimalizált ág megfelelő relatív helyén hagyva,
az ág gyökeréből a parancs a következő.

```powershell
python tests/cold_electrothermal_runtime.py --solver D:/proba/hexmg_core_baseline.exe --output D:/proba/cold_dc_1 --baseline
```

A vizsgált tartományban mindkét polaritás, 0 V, kis jel, tiszta
sugárzás, konvekcióval kombinált sugárzás, a teljes mátrix és a
SUNRED, valamint a folytatott DC-futás is szerepel. A kétcellás
ellenpéldát opcionális blokk nélküli fájllal is ellenőrizzük.

| Vizsgált változat | Előtte | Utána |
|---|---:|---:|
| Alap 8fbb0559, javítás külön forrásmásolatban | 64/68 | 68/68 |
| Optimalizált, két további érvényességi próbával | 58/70 | 70/70 |

A két többletpróbában a várt viselkedés a hibás kezdőállapot, illetve a
megengedett tartományon kívüli megoldás visszautasítása. A javítás nem
oldja meg minden nemlineáris hálózat gyökválasztását. Az alapváltozat
továbbra sem végez általános anyagfüggvény-tartományellenőrzést.
A hibás kezdeti villamos eloszlásból adódó félrevezető hőforrás szűnik meg.
