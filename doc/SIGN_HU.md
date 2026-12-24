# A _SIGN értéke nulla bemenetre

A függvény negatív számra −1, nullára 0, pozitív számra +1 értéket ad.
A +0 és a −0 azonos, a döntésben nincs tűrés. A korábbi változat
nullára +1-et adott.

Az LTspice 26.2.1 Windows-verziójával végzett DC-próbában az
`sgn(V(input))` eredménye −1, 0, +1 volt. A közvetlen `sgn(0)`
és a paraméterként kiértékelt `sgn(0)` is nulla volt.

```text
* LTspice sign at zero
.param s0=sgn(0)
Vdrive input 0 0
Bsgn value 0 V=sgn(V(input))
Bconst literal 0 V=sgn(0)
Vparam param0 0 {s0}
.dc Vdrive -1 1 1
.meas DC at_zero FIND V(value) AT=0
.meas DC literal_zero FIND V(literal) AT=0
.meas DC param_zero FIND V(param0) AT=0
.end
```

## Kézi javítás az alap solverben

A `main` ág `6c9faba18e` változatában a `src/hmgFunction.hpp`
fájlban keresd a `HmgBuiltInFunction_SIGN::evaluate` törzsét.
A 655. sorban csak az eredményadást cseréld ki.

Régi sor

```cpp
workField[index[0]] = x < 0.0 ? -1.0 : 1.0;
```

Új sor

```cpp
workField[index[0]] = x == rvt0 ? rvt0 : (x < rvt0 ? -rvt1 : rvt1);
```

A függvény neve és szintaxisa változatlan. Újrafordítás után
ellenőrizd a −1, −1e−25, −0, +0, 1e−25, 1 bemenetsort.
A várt kimenet −1, −1, 0, 0, 1, 1. Az optimalizált ág
`tests/function_sign_runtime.py` próbája a három pontossági módban
külön és azonos forrás- és célváltozóval is ellenőrzi a műveletet.

## Meglévő modellek

A kétértékű kapcsolóként használt régi `_SIGN RET P0` viselkedését
véges számokra a következő sorok őrzik meg. A V0 helyére szabad
munkaváltozót kell választani, és szükség esetén növelni kell a V értékét.

```text
_ST0 V0 P0
_MULC V0 V0 -2
_ADDC RET V0 1
```

A `vsun2hmg/apa.h` 760. és 776. sorában a jelzőt egy hatvány
szorozza. Pozitív kitevő, véges nem nulla skála és nulla bemenet
esetén a szorzat nulla marad. A két képletrészlet külön próbája
b = 2, m = 2 mellett negatív, nulla és pozitív bemenetre azonos
értékeket adott a változtatás előtt és után.
