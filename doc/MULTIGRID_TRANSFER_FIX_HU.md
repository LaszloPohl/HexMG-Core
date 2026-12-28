# A multigrid kézi javítása az alapsolverben

**Kiindulás** a HexMG-Core `main` ágának `8fbb0559` változata, a fájl
`src/hmgComponent.cpp`. Csak ezt az egy forrásfájlt kell szerkeszteni.
A sorszámok az eredeti fájlra vonatkoznak. A leírásban alulról felfelé haladunk,
így a még hátralévő sorokat az előző beillesztés nem mozdítja el.
A kód az alapváltozaté. A gyorsított solver második mátrixát itt nem használjuk.

A [korábbi útmutató](FCI_NODE_ARGUMENTS_FIX_HU.md) kijavítja az ismétlődő
függvényargumentumokat és a simítás főátlóját. Ezek a módosítások másik
három fájlt érintenek. A függvénnyel leírt áramforrásokhoz mindkét javítás
kell. Az alábbi lépéseket az alapforrás külön másolatában, a korábbi
javítással együtt fordítottam és ellenőriztem.

## Miért kell hozzányúlni?

A legkisebb ellenpélda egyetlen földelt, egységnyi vezetés és egy 2 A-es
áramforrás. A pontos feszültség 2 V. Ha a vezetést az `FCI` elem
`F(X0,X1) = X1 − X0` függvénye valósítja meg, az első simítás helyes
eredményt ad. A következő viszont újra a nulla feszültséghez tartozó
áramot használja. A kilencedik lépésre 18 V adódott. A 6. pont javítja ezt.

A másik független hiba a különböző felbontású rácsok közötti értékátadásban
volt. Három azonos felépítésű, eltérő hőmérsékletű cellánál 11, 13 és 15 K
helyett háromszor 11 K került a finom rácsra. Ezt a későbbi simítás sokszor
elfedte. Az 1–5. pontban ezért az egyes műveleteket önmagukban is ellenőrizzük.

Végül a finom rácshoz is lefoglaltuk azt a teljes mátrixot, amelyet csak a
közvetlen megoldás használ. A 7–8. pontban a foglalást az első tényleges
redukcióig halasztjuk. A két utolsó pontot mindig együtt végezd el.

## 1. A célrács korábbi segédáramának törlése

A `hmgMultigrid::solveDC()` függvényben, a **3071. sor elé**,
közvetlenül a `prolongateUDC(destLevel, *this)` hívás elé kerüljön a sor.

```cpp
        gc.fullCircuitInstances[destLevel.indexFineFullCircuit].component->deleteF(true);
```

Egy adott finom rács valamelyik későbbi ciklusban már durva rácsként szolgál.
Ilyenkor az `F` vektorba a finomabb hálózatból érkező korrekció kerül.
Új számításkor, amikor ez a rács ismét önálló célrács lesz, az eredeti
feladatát kell megoldania. Az `F` törlése ezt biztosítja. A fizikai
gerjesztés a kapcsolásban megmarad. A sort csak egyszer, a V-ciklusok elé
tedd. A cikluson belül továbbra is szükség van az ott előálló segédáramra.

## 2. A másolható cellapárok ellenőrzése

Ugyanebben a függvényben a **3066. sor elé**, közvetlenül a
`CircuitStorage& gc = CircuitStorage::getInstance();` sor után illeszd
be az ellenőrzést. A legdurvább szint eredeti `deleteF(true)` hívása
megmarad.

```cpp
    if (levels.empty())
        throw hmgExcept("hmgMultigrid::solveDC", "No multigrid level.");
    for (const auto& level : levels) {
        const auto& fine = *gc.fullCircuitInstances[level.indexFineFullCircuit].component;
        const auto& coarse = *gc.fullCircuitInstances[level.indexCoarseFullCircuit].component;
        for (const auto& group : level.componentGroups) {
            if (!group.isCopy)
                continue;
            if (group.fineCells.size() != group.coarseCells.size())
                throw hmgExcept("hmgMultigrid::solveDC", "COPY needs the same number of fine and coarse cells.");
            for (uns i = 0; i < group.fineCells.size(); i++)
                if (group.fineCells[i] >= fine.getNContainedComponents() ||
                    group.coarseCells[i] >= coarse.getNContainedComponents() ||
                    !compatibleCopy(*fine.getContainedComponent(group.fineCells[i]),
                                    *coarse.getContainedComponent(group.coarseCells[i])))
                    throw hmgExcept("hmgMultigrid::solveDC", "Incompatible COPY pair %u.", i);
        }
    }
```

A **3062. sor elé**, vagyis még a `hmgMultigrid::solveDC()`
fejlécét megelőző csillagsor elé illeszd be a fájlon belüli
segédfüggvényt. Ez a `nsHMG` névtéren belül marad.

```cpp
//***********************************************************************
static bool compatibleCopy(const ComponentBase& fine, const ComponentBase& coarse) {

    if (fine.getModel().modelType != coarse.getModel().modelType ||
        fine.getModel().getN_InternalNodes() != coarse.getModel().getN_InternalNodes() ||
        fine.getModel().getN_N_Nodes() != coarse.getModel().getN_N_Nodes())
        return false;
    const auto* h = dynamic_cast<const ComponentSubCircuit*>(&fine);
    if (!h)
        return true;
    const auto* H = dynamic_cast<const ComponentSubCircuit*>(&coarse);
    if (!H || h->getNContainedComponents() != H->getNContainedComponents())
        return false;
    for (uns i = 0; i < h->getNContainedComponents(); i++)
        if (!compatibleCopy(*h->getContainedComponent(i), *H->getContainedComponent(i)))
            return false;
    return true;
}
```

A `COPY` a két lista azonos sorszámú celláit párosítja. Az átvitelnél
a belső csomópontok és az aláramkörök azonos sorrendjére támaszkodunk.
Az elemértékek eltérhetnek. A kód a szerkezeti feltételeket vizsgálja,
a csomópontok fizikai jelentésének egyezését a hálózat készítője adja meg.
Különböző felépítés esetén név szerint megadott átadási szabály kell.

## 3. A felfelé küldött változás átadása az utána következő csomópontnak

A `ComponentSubCircuit::prolongateDHNCAddToUhDC` függvényben háromszor
szerepel a `destNode.incValue0DC(sumTemp);` sor. Mindhárom helyen meg
kell őrizni az adott csomópont korrekcióját, hogy egy későbbi `DEST`
hivatkozás azt olvashassa ki. Az eredeti növelő utasítások megmaradnak.

A **3056. és 3009. sor elé** egyaránt ezt illeszd be.

```cpp
            destNode.setDNonConcurrentDC(sumTemp);
```

A **2971. sor elé** ugyanez kell a külső ciklus behúzásával.

```cpp
        destNode.setDNonConcurrentDC(sumTemp);
```

Például ha egy finom oldali lapon már megvan a +2 K korrekció,
és a következő cella ezt fele súllyal használja, ebből +1 K-nak kell
átkerülnie. A korábbi kód a lap hőmérsékletét már módosította, de a
külön kiolvasott korrekció helyén még a régi áramegyenleg állhatott.

## 4. A durva rács javítás előtti állapotának felhasználása

A `ComponentSubCircuit::uHMinusRestrictUhToDHNCDC` függvényben a
**2928. és 2891. sorban** lévő `sumU += srcNode.getValue0DC() * src.weight;`
utasítást cseréld a következő négy sorra. A 2856. sor a globális átadásé,
az változatlan marad.

```cpp
                crvt restricted = src.isDestLevel
                    ? srcNode.getValue0DC() - srcNode.getDNonConcurrentDC()
                    : srcNode.getValue0DC();
                sumU += restricted * src.weight;
```

A `SRC` a finom hálóból olvas. A `DEST` a már kiszámított célpontot
használja fel. A durva megoldás ekkor már befejeződött. Ha például egy
durva pont 8 K-ről 11 K-re változott, a változás 3 K. Az eredeti,
leszűkített állapot felépítéséhez 11 − 3 = 8 K kell. Különben a 3 K egy
része kétszer kerülne bele a korrekcióba. A célpontra csak annak
kiszámítása után hivatkozz. A globális pontok készülnek el először,
utánuk a csoporton belüli egyszerű, majd mély hivatkozások.

## 5. A csoporton belül az azonos sorszámú cellákat kell párosítani

A `ComponentSubCircuit::prolongateUDC` függvény **2531. sorában**
a `coarseCells[i]` helyére `coarseCells[j]` kerüljön.

```cpp
                    comp->recursiveProlongRestrictCopy(true, rprProlongateU, coarse.components[componentGroup.coarseCells[j]].get());
```

A **2521–2523. sorokat** cseréld erre az egy sorra.

```cpp
    for (const auto& componentGroup : connections.componentGroups) {
```

A külső ciklusnak így nincs olyan számlálója, amelyet véletlenül a
cellapáron belüli `j` helyett használhatnánk. A másik négy átadási
függvényben a két lista indexe már eddig is azonos volt.

## 6. Új áram és új főátló minden megváltozott állapothoz

A `ComponentSubCircuit::relaxDC(uns nRelax)` függvényben a
**2479–2496. sorok** helyére kerüljön az alábbi törzs. A függvény
fejléce és a 2497. sorban lévő záró kapcsos zárójel marad.

```cpp
    const bool nonlinear = SimControl::nNonlinComponents != 0;
    const auto updateValues = [this]() {
        calculateValueDC();
        deleteYii(true);
        calculateYiiDC();
    };
    if (!nonlinear)
        updateValues();

    for (uns i = 0; i < nRelax; i++) {
        if (isContainedComponentWithInternalNode) {
            if (nonlinear)
                updateValues();
            loadFtoD(true);
            calculateCurrent(true);
            GaussSeidelRed(true);
        }
        if (nonlinear)
            updateValues();
        loadFtoD(true);
        calculateCurrent(true);
        GaussSeidelBlack(true);
    }
```

A piros lépés az aláramkörök belső pontjait, a fekete a felső szint
saját pontjait módosítja. Függvénnyel számított áram esetén már az első
részlépés után is megváltozhat az áram és annak deriváltja. Az
`updateValues` ezért a második részlépés előtt is újraszámítja őket.
Ha csak állandó együtthatók vannak, a főátló egyszer készül el. Ha nincsen
belső pontot tartalmazó alkatrész, a felesleges első részlépés elmarad.
Ekkor egyidejű Jacobi-lépést kapunk. Ettől még egy adott hálón lehet lassú
vagy sikertelen a konvergencia.

## 7. A finom rács teljes DC-mátrixát ne foglaljuk le előre

A `ComponentSubCircuit::buildOrReplace` függvény végén a **2025. sor**
`allocForReductionDC();` hívását cseréld az alábbi részre.

```cpp
    if (parentId == 0 && model.solutionType == SolutionType::stFullMatrix)
        sfmrDC.reset();
    else
        allocForReductionDC();
```

A `parentId == 0` jelöli a teljes áramkör tetejét. A normál SUNRED-fa
és a beágyazott cellák foglalási módja megmarad. Ha a program az egész
áramkört újra felépíti, a régi mátrix már nem biztos, hogy megfelelő méretű.
A `reset()` ilyenkor felszabadítja.

## 8. A mátrix létrehozása a közvetlen megoldás első lépésében

A `ComponentSubCircuit::forwsubsDC` függvényben a **26–27. sort**
cseréld erre a blokkra. A következő `else if` a SUNRED-ághoz tartozik, marad.

```cpp
    if (model.solutionType == SolutionType::stFullMatrix) {
        if (!sfmrDC)
            allocForReductionDC();
        sfmrDC->forwsubs();
    }
```

Ha ez a legdurvább rács, vagy közvetlenül kérjük a teljes mátrixos
megoldást, a mátrix az első előrehelyettesítés előtt elkészül. A második
lépéstől újrahasználjuk. Az AC-mátrixokat ez a módosítás nem érinti.

## Ellenőrzés

1. A [műveletpróba](../tests/multigrid_step_tests.cpp) 140 értéket
   ellenőriz. Külön vizsgálja a másolást, a segédáramot, a lefelé és
   felfelé történő átadást, a belső és külső pontok simítását és a hibás
   csoport elutasítását. A program egy még nem létező könyvtárat vár.
2. A [parancssori próba](../tests/multigrid_feedback_runtime.py) csak a
   solver futtatható állományát igényli. A mérők dupla pontosságú HXIM
   fájlt írnak. A parancsot a Core mappájából indítsd, új kimeneti névvel.

```powershell
python tests/multigrid_feedback_runtime.py --solver "teljes\ut\HexMG.exe" --output "proba_mg_01"
```

A második ellenőrzés 24 kapcsolásban 224 eredményt hasonlít össze.
A négy vizsgált pont egyenletes esetben 1, 2, 2, 2 K, eltérő gerjesztéssel
1, 1, 2, 3 K. Két- és háromszintű megoldást, újrafuttatást és az ezt
követő közvetlen DC-megoldást is kér. Az alapforrás javított másolatában
és az optimalizált változatban egyaránt 4,61·10⁻¹³ K volt a legnagyobb eltérés.

A 4096 független csomópontos memóriaellenőrzésben a gyorsított futtató
csúcsfoglalása 525,46 MiB-ról 13,95 MiB-ra csökkent. A próba egyetlen
durva pontot és 4096 önálló vezetés–áramforrás párt tartalmaz. Ebből
összekapcsolt, összetett hálózatra nem következik ugyanekkora gyorsulás
vagy memóriacsökkenés.

**Korlát.** A ciklusszám és a simítások száma e javításokkal változatlan.
A solver továbbra is végezhet túl kevés vagy túl sok lépést. A sikeres
kilépés mellé ellenőrizd a finom hálón a helyi áramegyenlegeket és egy
ismert megoldású próba eltérését is.
