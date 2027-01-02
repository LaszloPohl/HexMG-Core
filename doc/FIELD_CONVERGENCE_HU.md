# A teljes mező és a kiemelt mérések pontossága

Az optimalizált solverben a FIELD a közvetlen és a multigrid DC-megoldás, a kisjelű AC-számítás és az időlépések opcionális leállási feltétele. A régebbi és a RELATIVE mód működése megmarad. A közvetlen futásnál az ERR adja a mező relatív pontossági célját. Megadott iterációszám esetén nincs ilyen igazolás.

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

## Multigrid és a lassan eltűnő közös hiba

A `.RUN MG DC INITIAL ERR=1e-4` sor mellett ugyanaz az OPTIONAL blokk használható. A FIELD_NODE és a FIELD_PROBE helye mindig a legfinomabb áramkör. Két egymást követő V-ciklusnak kell teljesítenie a követelményeket. A solver összeveti a teljes ciklus előtti és utáni állapotot. Újraszámolja a finom rács áramait az eredeti forrásokkal, és figyeli az egyenletek maradéka osztva a helyi főátlóval adódó korrekciót is. Ezek helyi becslések. Erős csatolásnál a főátlós becslés a tényleges hibánál jóval kisebb lehet.

Két pont között legyen 1 S, és mindkét pontból a föld felé 10⁻⁹ S vezetés. Az egyik pont +1 A, a másik −1 A gerjesztést kap. Az első pontba további 2 nA-t adunk. A két egyenlet összege megadja, hogy a potenciálok átlaga 1 V. A két potenciál közel 1,5 és 0,5 V. Ha a durva áramkör túl erősen kötődik a földhöz, az átlag nagyon lassan változhat. Az első próbaváltozat a két értéket közel +0,5 és −0,5 V-nál is elfogadta.

**Kiegészítő ellenőrzés állandó pozitív vezetéseknél.** Az ellenállásokból és független áramforrásokból álló hálózatban a solver a legjobb vezető élekkel kezdve feszítőfát épít. A rögzített potenciálok korrekciója mind nulla, ezért ezek a fa közös gyökeréhez kapcsolódhatnak. Az egyes csomópontok áramhiányát a fa mentén összegzi a gyökér felé. A fa egy ágán az alatta összegyűlt áram folyik.

Legyen E = Σ Rₑ Iₑ² ennek az árameloszlásnak a teljesítménye. Az egyenletrendszer pontos korrekciójához tartozó árameloszlás energiája legfeljebb E, mert az összes azonos csomóponti mérlegű eloszlás közül a rezisztív hálózaté minimális. A csomópont és a gyökér közötti út ellenállásösszege legyen R. A Cauchy–Schwarz-egyenlőtlenséggel a csomópont potenciálhibájának felső becslése √R · √E. Különálló hálózatoknál E-t külön számoljuk. Két pont különbségére a két becslés összegét használjuk. Az összefüggés a számított áramhiányokra érvényes, az ágáramok képzésének kerekítési hibáját nem korlátozza.

Túl nagy becslésnél a fa feszültségeséseiből javítási irány készül. Az irány mentén a teljes vezetési hálózat adja az energiát minimalizáló lépéshosszt. A következő ciklusok ismét az eredeti egyenleteket ellenőrzik. A naplóban a `bound/limit` a becslés és a cél aránya, a `corrections` a kiegészítő lépések száma. Vezérelt vagy negatív vezetésű áramkörnél ez az energiaminimum nem feltételezhető, ott a ciklus és a helyi mérleg ellenőrzése működik.

A [105 ellenőrzés](../tests/field_multigrid_runtime.py) közt szerepel a gyenge földelés 28 változata, a külön védett kis jel, a hibásan megadott durva szint, a rögzített ciklusszám és a referencia nélküli hálózat.

## A V-ciklus költsége

Az optimalizált solverben, ha a FIELD módot kértük, állandó pozitív vezetéseknél a szint első használatakor összegyűjtjük az egyenletek együtthatóit. Az új V-ciklusban a korrekció forrástagja már más lehet, ezért a jobb oldalt a simító a rácsból veszi át. Az egy sorhoz tartozó ágak eredeti sorrendje megmarad. Az egyidejűleg frissítendő csomópontok mind ugyanabból az állapotból olvasnak. A valódi árammérleget továbbra is a teljes áramkör számítja.

A függvényvezérelt áramforrásoknál változhat az együttható. A két részlépésben csak az éppen frissítendő sorokhoz kellenek parciális deriváltak. Minden ilyen deriváltat az aktuális állapotban értékelünk ki. Ha egy kivezetést több helyre kötöttek, a saját egyenletének főátlóján az összes azonos csomópontú oszlop szerepel. Ha a feladat egyetlen csoportban frissíti a változóit, ez az egyszerűsítés kimarad.

## Választható extrapoláció

A következő két sor ugyanabban a `.OPTIONAL HEXMG_OPT 1` blokkban használható.

```text
CONVERGENCE FIELD 0 1e-8 1e-25
MG_EXTRAPOLATION STATELESS
```

A STATELESS kikötéssel a modell készítője azt vállalja, hogy egy adott iterációban az áramok és vezetőképességek ugyanazon potenciálokból újraszámolhatók. Belső állapotot változtató függvényhez, hiszterézishez, véletlen számokhoz és kapcsolást váltó vezérlőhöz ezt a sort hagyd ki. A program a vezérlőket és változó hálózati szerkezetet érintő egyes eseteket felismeri. Egy felhasználói függvény tisztaságát általánosan nem ellenőrzi.

A legfinomabb szinten a legutóbbi legfeljebb három V-ciklus és az új ciklus eredményéből próbálunk jobb állapotot képezni. Minden ciklus után elmentjük a potenciálokat és az egyenletek maradékát a helyi főátlóval osztva. Kis legkisebb négyzetes feladat adja az előző állapotokhoz tartozó súlyokat. Az összes súly összege egy. Közel azonos irányoknál, túl nagy súlynál és csekély várható javulásnál kimarad a próba.

A jelölt elfogadásához a teljes finom rácson újraszámított skálázott maradék négyzetösszegének és a legrosszabb helyi mérleghibának is csökkennie kell. Egyébként visszaáll a szokásos ciklus eredménye. A FIELD ellenőrzés és a két sikeres ciklus követelménye érvényben marad. A naplóban a `Multigrid mix` sor az elfogadott és a kipróbált állapotok számát adja. A megadott számú ciklus végrehajtása és a közvetlen megoldás ezt a kiegészítést kihagyja.

A lehetőség alapból ki van kapcsolva. A plusz értékelés és a tárolás miatt a futás kevesebb ciklussal is lehet lassabb.

## Kisjelű váltakozó gerjesztés

A munkapontot a DC-számítás határozza meg. Egy 25 °C körüli, 0,1 K amplitúdójú lengésnél a 0,0001-es relatív cél a 0,1 K amplitúdóból indul ki. Az AC-érték már eleve a változás komplex amplitúdója. Ezért a program itt nem vonja le a 25 °C-ot. Mezőnként a legnagyobb abszolút amplitúdó az alap, egy külön védett kétpontos mérésnél a két komplex érték különbségének nagysága. Az ellenőrzés a fázishibára is érzékeny.

Minden frekvencia nulláról indul. A solver megoldja a komplex egyenleteket, visszahelyettesíti a kapott értékeket, majd a maradékokra kiszámítja a következő javítást. Két egymást követő javításnak kell a határon belül maradnia, és a fizikai egyenletek mérlegének is mindkétszer teljesülnie kell. Egy frekvencián belül a változatlan együtthatómátrix redukcióját újra felhasználja. Frekvenciaváltáskor az elemek admittanciáját ismét megvizsgálja. A megengedett próbák száma alapból 12, külön beállításnál a MAX_ITERATIONS érvényes.

A numerikus kisjelű meredekség továbbra is jobboldali. A solver több lépésközt próbál ki a kivonás kerekítési hibájának csökkentésére. Csak egymáshoz közeli meredekségekből extrapolál. A maradék az így előállított linearizált egyenletre vonatkozik. A határ nem igazolja a munkapont fizikai helyességét vagy a derivált pontosságát töréspontban.

## Mi marad meg a fájlban?

A megoldás pontossága és az eredmény tárolási pontossága különbözhet. FIELD módban a solver a FLOAT formátumú HXIM írásakor ellenőrzi a kerekítés hatását. Ha a veszteség önmagában nagyobb a megengedettnél, figyelmeztetést ír a naplóba. Kétpontos mérésnél ehhez mindkét csomópontnak szerepelnie kell a mentésben. A kért formátum és az eredmény alakja változatlan marad.

Például 25,0001 °C és 25 °C különbsége 0,0001 K. Ha kifejezetten erre kérünk 0,0001 relatív pontosságot, a megengedett eltérés 0,01 µK. A 25,0001 °C FLOAT-ra kerekítése közben körülbelül 0,818 µK vész el. Ilyenkor DOUBLE mentés vagy a különbség közvetlen tárolása célszerű. Az iterációk szaporítása a már kerekített adatot nem javítja.

A [célpróba](../tests/field_ac_runtime.py) önálló komplex RC-megoldást, ismételt frekvenciát, nagyon kis jelet, nagy vezetést, védett különbséget és mindkét fájlformátumot ellenőriz. Az [AC](../tests/ac_runtime.py) és a [nemlineáris AC](../tests/nonlinear_ac_runtime.py) teszt a --field kapcsolóval ugyanezt a pontossági módot használja.

## A hiszterézis ellenőrzése egy időlépésen belül

A `FIELD` azt vizsgálja, sikerült-e az adott időlépés egyenleteit megoldani. Egy hosszú lépés végén is teljesülhet ez a feltétel, miközben az átkapcsolás jelentős része két mentett kép közé esett. Az optimalizált solverben ezért külön megadható, hogy egy elfogadott belső lépés alatt mennyit változhat egy kiválasztott állapot. Az alábbi részletben az N0 hőmérséklet vagy melegedés, a B0 a HYS_1 által kiszámított fázishányad.

```text
.OPTIONAL HEXMG_OPT 1
CONVERGENCE FIELD 0 1e-8 1e-12
ADAPTIVE_VOLTAGE C 0.1 1e-11 4000
ADAPTIVE_DELTA C CELL.N0 3
ADAPTIVE_DELTA C CELL.B0 0.01
.END OPTIONAL
```

A két utolsó sor szerint két egymás utáni állapot között a hőmérséklet legfeljebb 3 K-t, a fázishányad legfeljebb 0,01-et változhat bármelyik irányban. Egy 0,24-ről 0,27-re növekvő hányad háromszoros túllépést jelent. A program visszaállítja a lépés eleji állapotot, beleértve a hiszterézist és a kondenzátorokat is. Ebben a példában az elvetett lépés hosszának 0,8/3 részével próbálja újra a megoldást. A legszigorúbb jel dönt. A mentési időpontok változatlanok.

A kiegészítés az `ADAPTIVE_VOLTAGE` időléptetőhöz tartozik. A sorban a 0,1 kizárólag a külön megjelölt relatív feszültségváltozásra vonatkozik. A példában ilyen csomópont nincs. A két utolsó szám a legkisebb megkísérelt belső időlépés másodpercben és a közbenső lépések felső határa két előírt időpont között. A maradék a végpont eléréséhez ennél rövidebb is lehet. Ha valamelyik határ miatt már nem lehet teljesíteni az abszolút változáskorlátot, a program hibát jelez. A régi relatív feszültségfigyelés továbbra is jelezhet kényszerített lépést például ugrásszerű gerjesztéskor. Egy csomópontot név szerint csak egyszer lehet megadni. A kapcsoló csak `FIELD` mellett használható, és kizárja az utolsó, nem konvergált állapot elfogadását.

Ha a modellben mindkét korlát szerepel, a következő lépés becslését a kettő közül a jobban kihasznált korlát határozza meg. Ha a nemlineáris számítás nem konvergált, a negyedére rövidített lépés sikeres megoldása után három elfogadott lépésen át nem növeljük a lépésközt. Ha egy ideális gerjesztés ugrásánál a relatív feszültségváltozás a rövidítéstől alig csökken, a program a legkisebb megengedett időlépéssel próbálkozik. Az állapot abszolút korlátja ekkor is érvényes.

A [20 célpróba](../tests/adaptive_delta_runtime.py) egy 1 Ω-os és 1 F-os párhuzamos RC-tagot is tartalmaz. Az első másodpercben 1 A a gerjesztés, a következőben nulla. Minden elfogadott lépésre külön kiszámítottuk az új értéket az (u + I·Δt)/(1 + Δt) képlettel, majd a hiszterézisállapotot is. A 21. lépés után a fázishányad 1, a 36. lépés végén 0,34179575. A nagyobb, sikertelen próbák nem hagytak nyomot a mentett megoldásban.

A változás korlátozása önmagában nem becsüli meg az időbeli diszkretizáció hibáját. A két végpont közötti rövid, ugyanoda visszatérő impulzus észrevétlen maradhat. Az ismert gerjesztési töréspontokat továbbra is külön időpontként kell felvenni. Az opcionális blokkot figyelmen kívül hagyó alapsolver számára a szükséges időpontokat közönséges `.RUN` utasításokban kell rögzíteni.

## Egy mérési vonal vagy egy teljes felület védelme

A fenti két hőmérsékletből kétféle mérés készülhet. Kérhetjük az összes pont értékét egy görbéhez. Kérhetjük a teljes érzékelő átlagos melegedését is. A következő négy sort ugyanabban az opcionális blokkban, a korábbi `FIELD_PROBE` sor helyén lehet kipróbálni.

```text
FIELD_PROFILE C LINE N0 - 0
FIELD_PROFILE C LINE N1 - 0
FIELD_AVERAGE C FACE N0 - 1 0
FIELD_AVERAGE C FACE N1 - 3 0
```

A LINE két pontja 30 K és 0,1 K melegedést mutat. A görbe legnagyobb abszolút értéke 30 K, ezért 0,0001-es relatív céllal mindkét pontnál legfeljebb 0,003 K korrekció fér bele. Ha a 0,1 K érték önmagában is fontos, a korábbi pontmérési sort a négy sor mellett is meg lehet tartani. Így erre az egy pontra 0,00001 K lesz a szigorúbb cél.

A FACE érzékelő egyik negyedén az első, háromnegyedén a második pont értékét használjuk. Az átlagos melegedés (30 + 3 × 0,1) / 4 = 7,575 K. Ennél a cél 0,0007575 K. A számítás a korrekciókat is előjelesen átlagolja, ezért az ellentétes eltérések kiegyenlíthetik egymást. Az összes pont megbízhatóságához a LINE feltétel is kell. AC-ben a solver a komplex jeleket átlagolja, majd az eredő amplitúdóját veszi. Két azonos amplitúdójú, ellenfázisú jel azonos súllyal nulla átlagot ad.

A sorban az utasítást az áramkör, a mérés neve, az első és a második pont követi. A `-` az első pont saját referenciáját jelenti. Átlagolásnál ezután a pozitív súly, például a pont által képviselt felület következik. A program eloszt a súlyok összegével. Mindkét típusnál az utolsó szám a megengedett abszolút hiba alsó korlátja. Nulla körüli átlaghoz érdemes a fizikailag még fontos legkisebb értéket megadni. Egy néven belül a mérés típusa, a fizikai mező és az abszolút korlát legyen azonos. Egy pontpár egy mérésben egyszer szerepelhet. Többször lefedett részlapok esetén előbb össze kell adni az azonos pontpárok súlyait.

A naplóban a `FIELD measurement` sor a legszigorúbban kihasznált mérés jelét, határát, korrekcióját és tárolási hibáját mutatja. A `FIELD HXIM warning` egy külön lépést ellenőriz. Megmutatja, ha a FLOAT-képbe mentett értékekből már nem állítható elő a mérés a kért pontossággal. Ha a kimenet a mérésnek csak egy részét tartalmazza, a `FIELD HXIM partial` sor jelzi, hány minta volt benne. Ilyenkor a program az egész mérésre nem igazolja a mentés pontosságát.

A [31 célpróba](../tests/field_measurement_runtime.py) között szerepel az a hétcsomópontos hálózat is, ahol az első megoldás kerekítési maradékát a korábbi nulla ágáramokhoz viszonyítva a lépéskeresés túlzottan lerövidítette a korrekciót. Állandó ellenállásokból, vezetésekből és áramforrásokból álló, vezérlő nélküli hálózatban a FIELD most teljes lépést tesz. A helyi mérleget és a két egymást követő korrekciót továbbra is ellenőrzi. Az ellenpéldán a 101 sikertelen frissítés helyett három lépés elég.

## Nagy közös szint melletti kis különbségek

Egy hosszú, oldalról jól hűtött rúd távoli végén az egymás melletti cellák alig adnak át hőt. Ha az áramot két közel azonos hőmérséklet különbségéből számítjuk, az utolsó tárolható helyiérték is nagyobb hőáramot képviselhet a megengedett egyensúlyhibánál. A ciklusszám emelése önmagában ezen nem segít.

A FIELD üzemű multigrid a legfinomabb szinten megkeresi azokat a sorokat, amelyek megengedett egyensúlyhibája kisebb a 64 ε |u| Yᵢᵢ értéknél. Itt ε a double relatív gépi pontossága, u a csomópont állapota és Yᵢᵢ a helyi átlós vezetés. Ha másutt még nagy a maradék, a szokásos ciklus folytatódik. Ha már csak ilyen sorok hibásak és az eltérésük is belefér ebbe a tartományba, a program külön számolja a kis korrekciót. Ezt nulláról indítva, átlósan előkondicionált konjugáltgradiens-módszerrel, legfeljebb 320 lépésben oldja meg. A tartományon kívüli korrekció nulla.

Ez az eljárás rögzített kapcsolású, pozitív vezetéseket és állandó áramforrásokat tartalmazó rácson használható. Kétpólusú FCI-ág esetén két pozitív átlós érintővezetés számtani közepe adja az adott ág közelítését a korrekcióhoz. A program a próba után az eredeti elemekkel újra kiértékeli a teljes hálózatot, a szomszédokat is beleértve. A helyi mérleget és a kijelölt mérések pontosságát továbbra is teljesíteni kell. A naplóban a `Multigrid compensated balances` sor jelzi a korrekciók számát.

Két csomópont közvetlen kivonásánál a függvénykiértékelő figyelembe veszi a tárolt értékekhez tartozó maradékot. Ha a függvény felülírja valamelyik paramétert, a korrekció ettől a ponttól már nem használható. Egy külön védett feszültségkülönbség továbbra is lehet túl kicsi az előírt pontosságú tároláshoz. Ezt az esetet a [gyenge jelek próbája](../tests/field_multigrid_runtime.py) külön ellenőrzi.

Az egyszerű kétpólusú DC-hálózatoknál a Newton-lépés hosszának kiválasztásakor az azonos fizikai mennyiséghez tartozó sorok közös skálát kapnak. Így egy kezdetben árammentes sor önmagában nem rövidíti le az egész lépést. A végleges egyensúlyvizsgálat minden sorra külön érvényes. Tárolókkal végzett időlépéshez, vezérlőkhöz és többpólusú elektrotermikus eszközökhöz megmarad a helyi lépésválasztás.

### Ha a durva rács korrekciója szétfut

A finom rácson a FIELD feltétel ellenőrzése előtt a solver megvizsgálja az állapotot, a csomóponti mérleget, az ágáramok abszolút összegét, a tűrést és az átlós vezetést. Érvénytelen extrapolációs próbánál visszaállítja a korábbi állapotot. Ha a rendes V-ciklus eredménye érvénytelen, a program közli a ciklus és a csomópont sorszámát, és hibával tér vissza. A hibás eredményt nem írja ki.

A próba két eltérő hővezetésű rétegsoron is szükséges volt. A hőmérsékletet a geometriai távolság arányában átadó változat az ötödik ciklusban túlcsordult. A rétegeken átvezető hőellenállás arányában interpolálva mindkét modell konvergált. Az áramkörszimulátor általános modellből nem tudja kitalálni a helyes átadási súlyokat. Ezeket a fájl készítője adja meg. A javítás az optimalizált solver FIELD üzemére vonatkozik.

### Gyengén csatolt hideg pont

A durvább rácsról visszaadott korrekció kerekítési hibája a távoli, majdnem hideg cellában a legnagyobb melegedés kerekítési hibájával is összemérhető. A solver a kompenzált korrekció kipróbálásához egy már beállt, egyetlen mértékegységű mező teljes skáláját is figyelembe veszi. Az eredeti helyi mérleget és a mérőhely saját tűrését a javítás után is teljesíteni kell.

Passzív hálózaton a teljes energiából becsült hibahatár a gyengén csatolt mérőhelyen túl nagy lehet. Ha csak ez tartja fel a leállást, a solver csomópontonként szűkíti a becslést. Összeadja a helyi maradék abszolút értékét és a szomszédok hibakorlátait a megfelelő vezetésekkel szorozva, majd a vezetésösszeggel oszt. A föld hibája nulla. Legfeljebb 16 menet fut, és minden ponton megmarad az addigi kisebb korlát. Ez az ellenőrzés pozitív vezetéseket és független áramforrásokat feltételez.

A hárompontos próba első csomópontjának feszültsége körülbelül 0,27 V. A második és a harmadik jele 10⁻¹⁵ V alatti. A mérőhely nélküli és a két külön védett változatban az analitikus megoldás adja az összehasonlítást.

## Kis kapocsfeszültség nagy közös potenciál mellett

Ha 75 V-on egy 10⁹ S vezetésen 16 mA folyik, a két végpont között 16 pV esik. A két külön tárolt potenciál kivonása ekkor már az áram szempontjából fontos számjegyeket veszít. A FIELD iterációban az FCI, FCIM, FCID és FCIMD ugyanazt a kompenzált kapocsfeszültséget használja az állandó vezetéshez, a vezérlőfüggvény két kapocspotenciált közvetlenül kivonó műveletéhez, a mért áramhoz és a disszipációhoz. Egy felhasználói függvény tetszőleges közbenső kifejezése ettől még nem lesz nagy pontosságú.

A [96 próbában](../tests/controlled_field_runtime.py) azonos kapocsáramból számoltam a várt feszültséget és a két hőcsomópont melegedését. Az összvezetés 0, 25 vagy 100 százalékát adta az állandó tag, a többit a vezérlőfüggvény. Mindkét bekötési irány, mindkét áramirány és mindkét közös potenciál szerepelt. A korábbi változat 36 esetben megállt az árammérlegnél, a javított mind a 96-ot teljesítette.

## Optikai visszacsatolás és időlépések

A tömbösített optikai kontroller a teljes külső iteráció során frissíti a cellák teljesítményét. A Newton-mátrixból hiányzik ennek a változásnak a deriváltja. A CoB példában a próbalépésre számolt mérleg emiatt ismételten az eredeti lépés körülbelül egymilliomodát választotta. FIELD módban, ilyen kontroller mellett a DC-megoldás most az egész külső lépést végrehajtja. A komponensek saját lépéskorlátja, az árammérleg és a két egymást követő megerősítés megmarad.

Rögzített hosszúságú időlépés első becslésekor a korábbi hőáram akár nulla is lehet. Ekkor a blokkos első becslést a solver egészben veszi át. A második korrekciótól ismét kipróbálhat rövidebb lépéseket. Az adaptív időlépés korábbi csillapítása változatlan. Az első becslés önmagában nem fejezheti be az iterációt.

Az ellenőrzésben a GUI-n keresztül öt-öt optikai futás készült hagyományos és mezőhöz viszonyított feltétellel. A 306 kimeneti szám legnagyobb abszolút eltérése 5,56·10⁻¹⁷ alatt maradt. A numerikus értékek különböző fizikai mennyiségekhez tartoznak.

## Egyirányú mérés multigrid-simítás közben

A réteges hővezetési hálózatban egy kimeneti csomópont a két
cellaközép hőmérsékletének súlyozott összegét tárolhatja. Az egyirányú
GYR elem úgy vezérli ezt a csomópontot, hogy a mért cellákból nem vesz
fel áramot. A finom szinten sok százezer ilyen mérés szerepelhet.

Állandó együtthatók mellett az optimalizált solver eltárolja a vezérlő
csomópontpárt és a szorzót. A sor kiszámításakor minden alkalommal az
akkor érvényes két feszültség különbségét használja. Az azonos bemenetek
kioltják egymást. A két kimeneti pontra ellenkező előjellel kerül az áram.
Mindkét irányban ható GYR esetén a solver a korábbi általános simítást
végzi. Az egyirányú tagok mátrixa általában aszimmetrikus, ezért az ilyen
szinten nem indul konjugált gradiensű utókorrekció.

A `tests/multigrid_readout_runtime.py` próba kétféle referenciaszint,
öt kimeneti és öt bemeneti bekötés, valamint négy együtthatópár
kombinációit hasonlítja közvetlenül felírt kétszer kettes egyenletrendszerhez.
A 200 eset legnagyobb abszolút eltérése 5,17·10⁻¹¹ alatt volt. Nincs új
HMG-kulcsszó vagy új pontossági feltétel.

## Numerikus derivált kis ágáramnál

Az optimalizált solverben a FIELD a kerekítés miatt elvesző feszültségrészt a vezérelt áramforrás két fő kivezetése közötti különbséghez hozzáadja. Ezt az elfogadott állapoton és a deriválthoz szükséges, kissé megváltoztatott bemeneten egyaránt meg kell tenni. Ha csak az első értékben van benne a korrekció, a két áram különbségéből képzett meredekség hibája a perturbációval osztva felerősödik. Akkor is hibás villamos meredekséget kaphatunk, amikor éppen a hőmérsékletet változtatjuk.

A két végpontot a modell ugyanabban a paraméterkiosztásban azonosítja mindkét kiértékeléshez. A numerikus különbséget a ténylegesen ábrázolható bemeneti lépéssel osztjuk. Az analitikus derivált, az elfogadás két egymás utáni ellenőrzése és az előírt csomóponti mérlegküszöb változatlan. Az új feltétel az optimalizált változat saját FIELD számábrázolásához tartozik.

A [hatcellás próba](../tests/electrode_field_runtime.py) két rétegben három-három cellát helyez egymás mellé. A feszültségkülönbség 1 V. A két középső cella és a közös lap potenciálja a szimmetria miatt 0,5 V. A két cella hőmérséklete eltérhet. A felmelegedés megváltoztatja az ellenállásokat, a közös lapon az áram mégis zérus. Ezen a ponton a kis hiba el tudta téríteni az egész Newton-lépést.

Két polaritás, három érintkezési szélesség, három hőfoktényező és két abszolút mérlegküszöb 36 külön bemenetet ad. A szigorúbb 10⁻²⁵-ös határ célzott numerikus terhelés. A korábbi változatban a 36 futás közül 12 megakadt. A módosítás után mind a 36 lefutott. A teszt a mentett 19 ismeretlenből újraszámolja a villamos és a termikus csomóponti mérleget, az energiaegyenleget és a polaritáscsere hatását is. A mérlegfeltételt a solver a mentett double értékeknél nagyobb belső pontossággal ellenőrzi.

## A hideg, árammal táplált ellenállás első lépése

Nulla kezdőpotenciálnál egy ellenállás Joule-hője is nulla. A kezdeti termikus mérleg minden tagja eltűnhet. Az első villamos megoldás után már van hőforrás. A Newton-lépés hosszának keresése közben a régi nulla mérleghez tartozó abszolút küszöb olyan erősen büntette ezt a hőt, hogy az áramforrás feszültsége gyakorlatilag nem tudott elindulni. A 0,25 V-os mintában a program 101 korrekció után még mindig 0,281 A körüli hibával állt meg.

Az első DC-korrekció előtt megjelöljük azokat a sorokat, amelyekben a beérkező áramok nagysága és az előjeles maradék is pontosan nulla. A javasolt teljes lépésből ezekhez egyetlen keresési skálát veszünk át, amely minden rövidített próbán változatlan. A régi nulla maradék súlyozott értéke így is nulla. Sem a helyi árammérleg feltétele, sem a melegedés és a potenciál hibahatára nem változik. A már gerjesztett sorok és az időtartomány változatlanul működnek.

A multigrid_flat_field_runtime.py tesztben a melegedés 1 K. A vezetőképesség 1 + α·θ, az áramforrás I = U·(1 + α), az alapra menő hővezetés U²·(1 + α). Így a Joule-hő és a távozó hő pontosan egyenlő a megadott U és θ mellett. A közvetlen, a többszintű és az ismételt megoldás mind a 72 ellenőrzött értéke 10⁻⁸-on belül volt.

## A multigrid ismételhetősége

A legfinomabb szinten a FIELD módszer a csomópontok többször szereplő címeit kiszűri. A korábbi változat növekvő cím szerint rendezte az ismeretleneket. Az MG_EXTRAPOLATION módszer ebben a sorrendben adta össze a legkisebb négyzetes feladat skalárszorzatait. Két indításnál eltérhet a lefoglalt memóriaterületek egymáshoz viszonyított helye. Emiatt az összeadás kerekítése is változhatott.

Most az áramkör bejárásakor az első előfordulás helye határozza meg a sorrendet. A mutatókból épített indexben csak keresünk. A mérési pontok és a külön beállított csomópontok ugyanazt a sorszámot kapják, mint a korrekció összetevői. A közvetlen DC-számításban megmaradt a korábbi keresés.

A GUI többszintű lemezpróbájának 1. feladatán (23 × 17 × 7 cella, felületi mérésekkel) 40 szöveges és 40 bináris indításban a korábbi 16204ff változat három különböző képsorozatot adott. A két összevetett munkapont legnagyobb eltérése 4,44·10⁻¹⁶ K volt. Az új sorrenddel a 80 kimenet bitenként egyezett. A 16 modell, háromféle hálózat és kétféle analízis mind a 96 HMG–HMGB párján egyeztek a HXIM- és mérési fájlok. Az egyezés erre a fordításra és gépre vonatkozik.

## Köztes helyen felvett minta · FIELD_SAMPLE

A minta helye például egy háromszög alapú hasáb belsejébe eshet.
Ilyenkor a GUI több csomópontból számítja a hőmérsékletet. A következő
beállításban az S1 vonal első pontja az N0 és az N1 egyenlő súlyú átlaga.
A második pontban az N1 súlya 75%, a rögzített nulla potenciálé 25%.

```text
.OPTIONAL HEXMG_OPT 1
CONVERGENCE FIELD 0 1e-8 1e-12
MAX_ITERATIONS 10
FIELD_SAMPLE CIR S1 1 N0 0.5 0
FIELD_SAMPLE CIR S1 1 N1 0.5 0
FIELD_SAMPLE CIR S1 2 N1 0.75 0.25
.END OPTIONAL
```

A mezők sorban az áramkör, a mérési sorozat, a pozitív egész mintaszám,
a csomópont, a csomópont súlya és a nulla potenciál súlya. Egy mintán
belül a csomópont nem ismétlődhet. Egy másik mintában újra felhasználható.
A súlyok nemnegatívak, mintánként együtt egyet adnak. A sorok sorrendje
és a mintaszámok közötti kihagyások nem változtatják meg a csoportosítást.
A rögzített pontnak nincs Newton-korrekciója. Ha a viszonyítási alap r,
a mintához a nulla potenciál −r értékkel járul hozzá. AC esetén ez nulla.

N0 = 8 K és N1 = −6 K esetén a két vizsgált melegedés 1 K és −4,5 K.
A közös skála ezért 4,5 K. A 0,0001-es relatív célhoz 0,00045 K tartozik.
A korrekciót és az ábrázolási veszteséget is az értékekkel azonos
súlyokkal kell összegezni, utána lehet a vonal maximumát venni.
Ha két különálló pontra külön skála kell, kapjanak eltérő sorozatnevet.
Hiányos FLOAT képnél a program kiírja az elérhető tagok számát, és ezt
a csoportot a kimenet kerekítési vizsgálatából kihagyja.

A tests/field_sample_runtime.py 23 működési és elutasítási próbája
ellenőrzi többek között a majdnem kioltó tagokat, a nem nulla referenciát,
az eltérő mintasorrendet és a hibás súlyokat.
