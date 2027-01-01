# Adaptív időlépés feszültségváltozás alapján

2026-11-14. Csak a `codex/optimized-solver` ág új képessége; a hivatalos
alapváltozatot nem módosítottuk.

```text
.OPTIONAL HEXMG_OPT 1
ADAPTIVE_VOLTAGE circuit 0.1 1e-9 140
ADAPTIVE_VOLTAGE_NODE circuit CELL.N0
ADAPTIVE_NONCONVERGENCE circuit ACCEPT_LAST
ADAPTIVE_SAVE_PROBES circuit TP0 TP1
.END OPTIONAL
```

Az első sor relatív feszültségváltozás-korlátot, minimumlépést [s] és a két
RUN-végpont közötti elfogadott köztes lépések korlátját adja. Nulla darab
korlátlan. Minden ellenőrzött fizikai potenciálcsomópontra külön NODE sor
kell. A feltétel `abs(Vúj−Vrégi)/(abs(Vrégi)+1e-6) <= határ`.

Nagy változásnál teljes visszaállítás és minimumlépés következik; elfogadás
után legfeljebb nyolcszorozódik a lépés. A kért végpontot nem lépi át.
A minimum vagy darabszámkorlát nagyobb változást megengedhet, naplózva.
A kritérium változáskorlát, nem helyi időintegrálási hibabecslés.

Konvergenciahiba esetén felezett lépéssel próbál újra a minimumig. Alapból
ott is hibával áll le. Az opcionális ACCEPT_LAST csak ekkor enged véges,
anyagérvényesség szempontjából elfogadható, de nem konvergált állapotot.
Az időpont, lépésköz és egyenleghiba `HEXMG_WARNING NONCONVERGED_STEP`
sorként kerül a naplóba. Anyaghiba, nem véges állapot és más kivétel nem
alakulhat megengedett konvergenciahibává. A darabszámkorlát önmagában nem
engedélyez nem konvergált lépést. ITER/ITERS és multigrid együttes használat
elutasított; a futásnak konvergenciakritérium szerint kell működnie.

A SAVE_PROBES az elfogadott köztes időpontokat az `adaptive_CIRCUIT.res`
fájlba írja, RAW időpont/lépésköz/mért érték sorrendben. Csak ugyanahhoz az
áramkörhöz tartozó V/I probe adható meg. A RUN-végpontot a rendes SAVE
utasítás menti, nincs ismételt végpont. Az elvetett próbákból nincs sor.

`TimeState`: a csomópontok, korábbi elfogadott értékek, kapacitáselőzmények,
függvény- és vezérlőmunkaterek, valamint idővezérlés számszerű állapota.
A topológia nem változik; a mátrix és az áramok a visszaállítás után
újraszámolódnak. A checkpoint csak elfogadás után frissül. A végpontnál
néhány gépi kerekítési egység maradványa nem hoz létre hamis plusz lépést.

Célzott referencia a GUI-tároló `tools/solver/adaptive_voltage_reference.py`
eszközével: 87 ellenőrzés / 21 natív futás. Független RC és hiszterézis,
elfogadott időpontok adaptivitás nélküli újrajátszása, felezéses konvergencia,
szigorú/ACCEPT_LAST ág, anyagvédelem, mérésmentés és hibás bemenetek.
A GUI projekt–solver–HXRP próbája további 143 ellenőrzés / 4 futás.
Ez nem minden VO₂-modell konvergenciájának bizonyítása.

A forró csatorna, szimmetriatörés és eltérő csatornahely önmagában nem hiba.
Az egyenletek teljesülése, a mérlegek, a tér- és időfelbontás érzékenysége
és a megoldási ágak külön értékelendők. Az opt-in nem konvergált eredmény
megjelölése akkor is megmarad, ha a kialakult csatornakép fizikailag hihető.

A sikertelen relatív konvergencia naplója a legnagyobb állapotváltozás
csomópontját, régi/új értékét és referenciaértékét is kiírja. A mérleghiba
külön szerepel; egyik küszöbe sem változott.

## A darabszámkorlát elérése konvergenciahiba esetén

A 2027. január 1-jei javítás a relatív feszültségváltozás alapján működő időléptetést érinti. A darabszám az elfogadott köztes időpontokat számolja két kért végpont között. A sikertelen próbák nem fogyasztják a keretet. A 0 továbbra is korlátlan számú köztes időpontot enged.

Például egy kapacitást az egységnyi lineáris vezetéssel és köbös árammal párhuzamosan 5 A-rel táplálunk. A feszültség kezdetben nulla. A kért végpont 1 s, az iterációs korlát 3, a legkisebb megengedett lépés 1 µs. A [futtatható próba](../tests/adaptive_limit_runtime.py) az elfogadott időpontokon külön felezéssel oldja meg az egyenletet.

    (u − u_előző) / Δt + u + u³ = 5

Az első elfogadott időpont 0,0625 s. Ha csak egy köztes állapot engedélyezett, a következő próbának már az 1 s végpontot kell elérnie. A régi változat a sikertelen iteráció után ismét felezett, és összesen kilenc köztes ponttal ért célba. A javított változat ilyenkor az elért korlátot és az eredeti konvergenciahibát jelzi. A legutóbbi elfogadott állapotot visszaállítja. Az ACCEPT_LAST továbbra is csak a minimumlépéshez tartozó engedmény. A korlát elérése nem engedélyezi nagyobb, sikertelen lépés elfogadását.

A javítás az optimalizált solver opcionális vezérlésére vonatkozik. A közönséges TIMESTEP parancs, az alapsolver és a fájlformátum változatlan.
