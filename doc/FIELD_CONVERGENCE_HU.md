# A teljes mező és a kiemelt mérések pontossága

Az optimalizált solverben a FIELD a közvetlen DC-megoldás és az időlépések opcionális leállási feltétele. A régebbi és a RELATIVE mód működése megmarad. A közvetlen futásnál az ERR adja a mező relatív pontossági célját. Megadott iterációszám esetén nincs ilyen igazolás. Az AC- és multigrid-eljáráshoz külön hibavizsgálat szükséges.

## Példa két melegedéssel

```text
HEXMG 1.0
.OPTIONAL HEXMG_OPT 1
CONVERGENCE FIELD 25 1e-8 1e-12
FIELD_PROBE C N1 - 0
.END OPTIONAL
.RAILS=2 R1=25
.MODEL M SUBCIRCUIT N=2
L G N0 GND 1
R G N1 GND 1
J I N0 GND DC=30 DC0=30
K I N1 GND DC=0.1 DC0=0.1
.END MODEL M
.CREATE C M GND=R1
.RUN C DC INITIAL ERR=1e-4
.END
```

A két csomópont hőmérséklete 55 és 25,1 °C. A közös határ 30 × 0,0001 = 0,003 K. N1 saját követelménye 0,1 × 0,0001 = 0,00001 K. Ha a FIELD_PROBE sort kihagyjuk, mindkét csomópontra a közös határ marad. A kisebb melegedés így önmagában nem hosszabbítja meg a számítást.

A javított alapsolver kihagyja az OPTIONAL blokkot. A teljes kapcsolás a blokkon kívül van. Ugyanazt a modellt lehet futtatni, az új pontossági ellenőrzés kizárólag az ezt ismerő optimalizált változatban működik.

## Paraméterek

* A `CONVERGENCE FIELD 25 1e-8 1e-12` sorrendje a mező referenciaszintje, a helyi mérleg relatív és abszolút tűrése. A mérleghatár a csomópontra csatlakozó ágáramok abszolút összegének 10⁻⁸-szorosa és 10⁻¹² összege. Ezek kísérleti értékek. Az abszolút rész mértékegysége az adott egyenlet szerinti A vagy W. Kis áramú feladatoknál különösen ellenőrizendő. A 60 DC-próbában az abszolút rész 10⁻²⁵ volt.
* A `FIELD_NODE C N1 CHIP 25` külön CHIP csoportba teszi az N1 csomópontot, 25-ös referenciaszinttel. A különböző mezőket a bemenet készítője azonosítja. A meg nem nevezett potenciálok a DEFAULT csoportba tartoznak. Az AUX csoport és a felismert segédáramok a mérlegellenőrzésben részt vesznek, a mező maximumában nem. Azonos csoportnév másik áramkörben külön maximumhoz tartozik.
* A `FIELD_PROBE C N1 - 0` az N1 eltérését védi a rá érvényes referenciától. A `FIELD_PROBE C N0 N1 1e-7` az azonos csoportba tartozó két potenciál különbségét vizsgálja. A saját relatív határ és az utolsó számmal megadott, nemnegatív abszolút határ közül a nagyobb érvényes. Pontosan nulla jelnél és nulla abszolút határnál csak nulla becsült hiba fogadható el.

## Mit ellenőriz a program?

A fizikai állapotban újraszámolt egyenletek alapján a következő teljes Newton-lépés adja a helyi korrekció becslését. A solver megőrzi a korrekció kerekítéskor elvesző részét is. Az állandó vezetésű ágakban a kis feszültségkülönbséghez ezt is felhasználja. A mentett potenciál továbbra is egyetlen szám. A mentéskor elvesző rész külön beleszámít a hibabecslésbe. Ez különösen akkor fontos, ha két, 1 V körüli feszültség különbségéből szeretnénk egy nagy vezetés áramát visszaszámolni.

A mező legnagyobb abszolút korrekciója és a tárolási bizonytalanság együtt legfeljebb az adott mező legnagyobb referenciaeltérésének ERR-szerese lehet. A mérési különbségnél a két előjeles korrekció különbségét vizsgáljuk. A fizikai mérleg az elfogadott állapotra külön teljesítendő. A kezdő lépés után két egymást követő, rövidítés nélküli teljes lépésnek kell megfelelnie. A nemlineáris számításnál ez helyi hibabecslés. Másik stabil állapot, rácshiba vagy túl hosszú időlépés ellen nem ad védelmet.

A naplóban a field, probe és balance a megengedett értékhez viszonyított arány. Az 1 vagy kisebb érték felel meg. A storage és a field_storage mutatja a tárolás hozzájárulását. A confirmations a sikeres teljes ellenőrzések száma. Ha a mérleg és a korrekció már kicsi, de három teljes próbán át a kerekítés miatt meghiúsul a feltétel, a solver ezt célzottan jelzi. Ilyenkor célszerű közvetlenül a melegedést vagy a keresett különbséget tárolni.

A kapcsolásban megadott függvények és más alkatrészek nem váltanak át általános kiterjesztett pontosságra. A kompenzáció az iteráción belüli állapotösszeadásra és az állandó vezetésű ágakra vonatkozik. A magasabb memóriaigényhez a visszalépéshez megőrzött állapot is hozzájárul.

A [parancssori próba](../tests/field_runtime.py) ellenőrzi a lehűlést, külön mezőket, az ábrázolhatóság alatti kis jelet, hibás beállításokat, a nulla jelet és a rövid iterációs korlátot.
