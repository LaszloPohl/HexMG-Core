# A küszöb első elérése két kép között

Az optimalizált solver az adaptív időlépés végén a már elfogadott és konvergens csomóponti értéket vizsgálhatja. Ezzel úgy lehet hőmérsékleti küszöböt figyelni, hogy a közbenső állapotokról nem kell térképet írni. Az időpont az első küszöböt elérő **lépés vége**. A két időpont közötti folytonos jelről nincs adat.

```text
.OPTIONAL HEXMG_OBSERVE 1
FIRST circuit CELL.N4500 2250 GE 13.4
FIRST circuit CELL.N4502 2251 LE -2
.END OPTIONAL
```

A FIRST után az adaptív áramkör nevét, a szabad csomópontot, egy áramkörön belül egyedi előjel nélküli azonosítót, az összehasonlítást és a küszöböt kell megadni. GE esetén nagyobb vagy egyenlő, LE esetén kisebb vagy egyenlő érték számít találatnak. A küszöböt a csomópont koordinátáiban kell megadni. Ha a GUI 50 °C-hoz viszonyít, akkor a 63,4 °C-os jelzéshez 13,4 K tartozik.

A naplóban a HEXMG_MARK sor az áramkört, a kulcsot, az időt másodpercben és a mért értéket adja. Az egyes időparancsokat záró HEXMG_MARKS sorban az áramkör után a figyelt kulcsok száma, az eddigi összes jelzés száma, az adott időparancs elfogadott lépéseinek száma és a záró idő szerepel. Kulcsonként legfeljebb egy esemény készül. A visszavont és a figyelmeztetéssel átvett nem konvergens állapotokból nincs jelzés.

A jelzés önmagában nem korlátozza az időlépést. A lépésvezérléshez az ADAPTIVE_VOLTAGE és igény esetén az ADAPTIVE_DELTA marad használatban. A megfigyelés külön opcionális blokkban van, amelyet az ezt még nem ismerő olvasó teljes egészében kihagyhat.

## Ellenőrzés

A tests/adaptive_mark_runtime.py egy RC-kapcsolás áramimpulzusára a ténylegesen végrehajtott lépéseken önállóan oldja meg a visszafelé vett Euler-egyenletet. A 36 elfogadott időlépés és a mentett kimenet a figyeléssel és anélkül azonos. A 0,46-os küszöböt átlépő visszavont próbalépés után csak a későbbi tényleges elérés jelenik meg. Tizenegy hibás konfigurációt is ellenőriz a próba.
