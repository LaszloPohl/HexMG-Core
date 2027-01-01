# Multigrid DC a helyi egyenletek ellenőrzésével

## Mit kap a felhasználó?

A régi modellben maradhat a `.RUN MG DC INITIAL` sor. A solver minden teljes V-ciklus után ellenőrzi a finom rácson kapott állapotot. Ha akár egyetlen ismeretlen egyenletének hibája túl nagy, vagy az állapot még érdemben változik, új ciklust kezd. Az automatikus futás akkor áll meg, ha két egymást követő ciklus végén mindkét feltétel teljesül. Ha 100 ciklus kevés, hibaüzenetet ad a legrosszabb helyi mérlegről, és nem lép tovább az eredményt mentő utasításra.

| Mit írjak a modellbe? | Mit jelent? |
|---|---|
| `.RUN MG DC INITIAL` | Kezdeti DC-gerjesztés, automatikus leállás, `ERR=1e-9`. |
| `.RUN MG DC` | Végső DC-gerjesztés, ugyanez az ellenőrzés. |
| `.RUN MG DC INITIAL ERR=1e-7` | Lazább állapot- és mérlegfeltétel. Az `ERR` pozitív, véges szám legyen. |
| `.RUN MG DC INITIAL ITER` | Pontosan egy V-ciklus a legfinomabb szinten. Diagnosztika. |
| `.RUN MG DC INITIAL ITERS=3` | Pontosan három ilyen ciklus. A solver a mérleget is kiírja. A `fixed count, not converged` felirat befejezetlen közelítésre figyelmeztet. |

Az `MG` a modellben adott név. Az `INITIAL` a gerjesztés kiválasztása. Az iterációk számára nincs hatása. Az optimalizált solverben a `MAX_ITERATIONS` beállítással a 100 ciklusos alapkorlát felülírható. Az itt megadott alapváltozatban ezt az `nVcycles` tag tárolja. A korlát a legfinomabb szintre vonatkozik. A közbülső rácsokon egy-egy V-ciklus készíti elő a következő kezdőértéket.

**Hatókör.** Az eljárás a már megadott többrácsos DC-kapcsolást oldja meg. A megfelelő durva modellek, az átviteli együtthatók és a határfeltételek megadása továbbra is a modell készítőjének feladata. Az AC- és időtartományi kérés most már azonnal egyértelmű hibát ad. Eddig ez az ág akkor is DC-re futott rá. Az egyenlethiba ellenőrzése a választott kapcsolásra érvényes. Önmagában nem igazolja, hogy a rács elég finom a fizikai feladathoz.

## Mi volt a hiba?

Két pont között legyen 1 S a vezetés, a föld felé mindkét oldalon 10⁻⁵ S. Az egyik ponton 1 A lép be, a másikon 1 A távozik. A két egyenlet összege alapján a két potenciál egymás ellentettje. Az első pont egyenlete ezért

```text
1 A = 10⁻⁵ S · U0 + 1 S · (U0 − U1)
U1 = −U0
U0 = 1 / 2,00001 V = 0,4999975000125 V
```

A két pont átlaga nulla, ezért az egyetlen durva csomópont nem érzékeli az eltérésüket. A régi két ciklus után mindössze 0,0196 V adódott. A solver kiszámított egy maradékot, de az értéke nem befolyásolta a leállást. A két pont külön-külön körülbelül 0,961 A-rel sértette meg a csomóponti törvényt. A két hiba előjeles összege közben végig nulla volt.

Az új ellenőrzés mindkét csomópontot külön vizsgálja. A példában 13 ciklus után ad eredményt. A kísérő próba a két vezetést és a gerjesztést egyszerre skálázza 10⁻¹⁵ és 10¹⁵ között. Így a helyes feszültség nem változik. Egy előre megadott, amperben kifejezett hibahatár a legkisebb áram mellett indokolatlanul könnyen teljesülne.

Külön ellenpélda az induláshoz ideiglenesen megkétszerezett vezetés. Itt mindkét föld felé mutató vezetés 1 S. A közös ág az induláskor 2 S, utána 1 S. Korábban a `_C_CURR_ITER` végig nullát láthatott, így 1/5 V-hoz tartott a megoldás. A javított változatban a durva kezdőérték kiszámításakor nulla az iteráció száma. Az első V-ciklustól kezdve a végleges képlet érvényesül, ezért az eredmény 1/3 V.

## A két leállási feltétel

Legyen `u` az új, `p` az előző közelítés ugyanazon a ponton. A `d` a megoldandó egyenlet bal és jobb oldalának előjeles eltérése. A `m` az egyenletbe beírt egyes fizikai tagok abszolút értékeinek összege. Például egy elágazásnál a kifolyó és befolyó áramok nagyságát egyaránt hozzáadjuk. A durva rácshoz használt korrekciós forrásokat kihagyjuk. A `Yii` a simítás főátlójának legutóbbi értéke. Az `eps` az `rvt` típus gépi epszilonja. `U` az adott ponttal összefüggő finomrácsbeli ismeretlenek abszolút értékének maximuma az aktuális ciklus végén. Az egyszerre működő, de csak rögzített sínen keresztül találkozó áramköröknek külön U értékük van.

```text
s = max(|u|, |p|)
|u − p| / (1 + s)  ≤  ERR
|d|  ≤  ERR · m + |Yii| · (ERR · √eps · min(1, U) + 16 · eps · s)
```

Az első feltétel a változást méri. A második ellenőrzi, hogy ezen az értéken a kapcsolás egyenlete valóban teljesül-e. Ha az áram nagyon kicsi, a potenciálok kerekítése is érezhető áramhibát okozhat. A zárójel erre ad ráhagyást. A minimumra azért van szükség, mert különben egy 10⁻¹⁹ A-es gerjesztésre az első ciklus 15,7%-os hibával is elfogadható volna. Ha az egész válasz kicsi, a ráhagyás is csökken. Csak az adott pont értékével arányos ráhagyás viszont túl szigorú lenne. Egy 23 040 cellás hővezetési próbában a 4,27 K körüli csúcstól távol már egy 10⁻³⁵ K nagyságrendű melegedés megakasztotta a számítást. A másik szélső esetben egy különálló 1 V-os áramkör ugyanazt a földsínt használja, mint a 10⁻¹⁹ A-rel gerjesztett pár. Ha mindenhol az 1 V-hoz igazodna a ráhagyás, 2,48%-os hibával megállna a kisjelű ág. A kapcsolódó ismeretlenek szerinti csoportosítás ezt a hibát megszünteti. Egy elemen belül a különböző mértékegységű kapcsokat is összetartozónak tekintjük, így egy csatolt feladat nagyon kis jeleinek relatív hibáját továbbra is érdemes külön ellenőrizni. A főátlóval való szorzás az egyenlet egységére vált. A két számtényező gyakorlati választás, nem általános felső becslés a feszültség vagy a hőmérséklet hibájára. A `balance/limit` a második egyenlőtlenség két oldalának legnagyobb hányadosa. Ha mindkét oldal nulla, a hányadost itt nullának tekintjük.

A hibajelzésben a `node` a bejárt ismeretlenlista nullától induló indexe. A `d` az ott maradt előjeles eltérés. A `change` az egész modellen mért legnagyobb normált változás, ezért másik ponthoz is tartozhat. Az optimalizált változat `mean_s` adata a legfinomabb V-ciklusok átlagos ideje másodpercben, a mérlegellenőrzéssel együtt. A fájl beolvasása és a durva kezdőérték előállítása ezen kívül van.

## A kézi átvezetés sorrendje

A következő sorok a **HexMG-Core main 8fbb0559** alapváltozatához készültek. Előbb vezesd át az [FCI-argumentum és főátló](FCI_NODE_ARGUMENTS_FIX_HU.md), majd a [multigrid értékátadás](MULTIGRID_TRANSFER_FIX_HU.md) javítását. **A lent megadott sorszámok már e két javítás utáni állapotra vonatkoznak.** A hidegindítás külön módosítás. Annak beillesztésekor a sorszám helyett a függvénynév és a megadott sor alapján keresd meg a helyet.

Fájlonként alulról felfelé haladj. A „csere” a megadott első és utolsó sorra is vonatkozik. A „beszúrás” a megjelölt sort a helyén hagyja. A C++ blokkok az alapsolver külön példányában lefordított kódot tartalmazzák. A táblázatban említett optimalizált beállításokhoz nem kell új olvasót beépíteni.

## 1. A ciklus és a leállítás beállításai · `src/hmgMultigrid.hpp`

A korábbi két V-ciklushoz ciklusonként 1000 elő- és 1000 utósimítás tartozott. A két-két simítással a finom rácson a gyorsan váltakozó hibát csökkentjük, a lassan változó részt a durva rácsra bízzuk. A 0,77-es súlyt a kísérleti sorban választottuk. A korábbi `errorRate` mezőt az új leállási feltétel váltja fel.

**Csere a 38. sorban.** A `void solveDC();` részlet azonosítja a helyet.

A második paraméter a szándékosan rögzített ciklusszám. A harmadik az automatikus futás választható felső határa. A paraméter nélküli C++ hívás érvényes marad.

```cpp
    void solveDC(rvt err = defaultErr, uns requestedCycles = 0, uns maxCycles = 0);
```

**Csere a 28–31. sorban.** A `uns nVcycles = 2;` részlet azonosítja a helyet.

A korábbi négy tag helyére az alábbi öt sor kerüljön. A nulla `nVcycles` érték a belső értékátadási próbához van fenntartva.

```cpp
    static constexpr rvt defaultErr = 1.e-9;
    uns nVcycles = 100; // Maximum on the finest grid; 0 is prolongation only for internal tests.
    uns nPreSmoothings = 2;
    uns nPostSmoothings = 2;
    rvt damping = 0.77;
```

## 2. A helyi egyenlet tagjainak nagysága · `src/hmgCircuitNode.hpp`

A szokásos DC-számítás a `d` egyenlegben előjelesen adja össze a tagokat. Csak az ellenőrző bejárásban van szükségünk az abszolút értékek összegére is. A következő kód az alapsolver jelenlegi, egyszálú futtatására épül. A kapcsoló a teljes ellenőrző bejárás alatt állandó.

**Csere a 167. sorban.** A `void incDDC(` részlet azonosítja a helyet.

A már ott lévő `incDDC` helyére kerül a kapcsoló, a nullázás és az új összeadó tagfüggvény. A földponthoz tartozó egyenletet nem kell összegyűjteni.

```cpp
    inline static bool measureBalance = false;
    void clearPhysicalMagnitude() noexcept {
        if (extension) extension->physicalMagnitude.store(rvt0, isConcurrent);
    }
    void incDDC(rvt d_) noexcept {
        if (isGnd) return;
        extension->d.fetch_add(d_, isConcurrent);
        if (measureBalance)
            extension->physicalMagnitude.fetch_add(std::abs(d_), isConcurrent);
    }
```

**Csere a 162. sorban.** A `void setDDC(` részlet azonosítja a helyet.

Az egyenletet egyszerre megadó elemeknél a nagyságot ugyanúgy felül kell írni, ahogy magát az előjeles tagot is.

```cpp
    void setDDC(rvt d_) noexcept {
        if (isGnd) return;
        extension->d.store(d_, isConcurrent);
        if (measureBalance)
            extension->physicalMagnitude.store(std::abs(d_), isConcurrent);
    }
```

**Beszúrás a 112. sor elé.** A `ConcurrentValue yii;` részlet azonosítja a helyet.

Az új tároló ugyanannak a bővítésnek a tagja legyen, mint a főátló.

```cpp
        ConcurrentValue physicalMagnitude;
```

## 3. A vizsgált ismeretlenek és a súlyozott simítás · `src/hmgComponent.h`

A felső szint csomópontjain kívül meg kell vizsgálni a belső csomópontokat és az elemhez rendelt áramismeretleneket is. A kapcsolás bejárása ugyanúgy rekurzív marad, mint az értékek kiszámításakor.

**Csere a 4385. sorban.** A `void relaxDC(uns nRelax);` részlet azonosítja a helyet.

A `ComponentSubCircuit` osztályban gyűjtsd össze az ismeretleneket, és vedd fel az aktív elemeket bejáró függvényt a `relaxDC` új deklarációjával együtt. A megosztott O pontnál a saját sorral rendelkező szintet vesszük figyelembe.

```cpp
    void collectConvergenceNodes(std::vector<NodeVariable*>& nodes) override {
        const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
        for (uns i = 0; i < model.getN_N_Nodes(); i++)
            if (internalNodesAndVars[i].extension && !internalNodesAndVars[i].isGnd)
                nodes.push_back(&internalNodesAndVars[i]);
        for (uns i = 0; i < model.getN_O_Nodes(); i++) {
            if (ONodeShift(i) == unsMax) continue;
            NodeVariable* node = externalNodes[model.getN_Start_Of_O_Nodes() + i];
            if (node->extension && !node->isGnd)
                nodes.push_back(node);
        }
        for (auto& comp : components)
            if (comp->isEnabled) comp->collectConvergenceNodes(nodes);
    }
    template<class Visitor>
    void visitDCElements(const Visitor& visit) {
        for (auto& comp : components) {
            if (!comp->isEnabled) continue;
            if (auto* sub = dynamic_cast<ComponentSubCircuit*>(comp.get()))
                sub->visitDCElements(visit);
            else
                visit(*comp);
        }
    }
    void relaxDC(uns nRelax, rvt weight = 1., bool finalFullStep = false); // f-et is figyelembe kell venni!
```

**Csere a 4067. sorban.** A `incValue0DC(d / y);` részlet azonosítja a helyet.

A fekete lépésben a kiszámított változást szorozzuk a súllyal. Az AC-ág érintetlen marad.

```cpp
                    internalNodesAndVars[i].incValue0DC(weight * (d / y));
```

**Csere a 4057. sorban.** A `void GaussSeidelBlack(` részlet azonosítja a helyet.

A fekete lépés deklarációja is vegye át a súlyt.

```cpp
    void GaussSeidelBlack([[maybe_unused]] bool isDC, rvt weight = 1.) {
```

**Csere a 4054. sorban.** A `if (comp->isEnabled) comp->jacobiIteration(isDC);` részlet azonosítja a helyet.

A piros lépés DC-ben az alárendelt elemeknek is átadja a súlyt. Az ezt megelőző `for` sor a helyén marad.

```cpp
            if (comp->isEnabled) {
                if (isDC) comp->dampedJacobiDC(weight);
                else comp->jacobiIteration(false);
            }
```

**Csere a 4048. sorban.** A `void GaussSeidelRed(` részlet azonosítja a helyet.

A piros lépés első sora helyére kerül az új virtuális tagfüggvény és a módosított függvényfej. A régi függvénytörzs rögtön utánuk folytatódik.

```cpp
    void dampedJacobiDC(rvt weight) noexcept override {
        GaussSeidelRed(true, weight);
        GaussSeidelBlack(true, weight);
    }
    void GaussSeidelRed([[maybe_unused]] bool isDC, rvt weight = 1.) {
```

**Beszúrás a 2375. sor elé.** A `rvt calculateResidual(` részlet azonosítja a helyet.

A `ComponentMIB` osztályban vedd fel az elemhez rendelt áramot is, ha külön ismeretlen.

```cpp
    void collectConvergenceNodes(std::vector<NodeVariable*>& nodes) override {
        if (possibleCurrentNode && !possibleCurrentNode->isGnd)
            nodes.push_back(possibleCurrentNode.get());
    }
```

**Beszúrás a 1982. sor elé.** A `rvt calculateResidual(` részlet azonosítja a helyet.

A `ComponentConstVIB` osztályban ugyanerre van szükség. Ez másik osztály, ezért itt is kell a teljes blokk.

```cpp
    void collectConvergenceNodes(std::vector<NodeVariable*>& nodes) override {
        if (possibleCurrentNode && !possibleCurrentNode->isGnd)
            nodes.push_back(possibleCurrentNode.get());
    }
```

**Beszúrás a 161. sor elé.** A `virtual void jacobiIteration(` részlet azonosítja a helyet.

A közös ősosztály két alapértelmezett műveletet kap. Az eredeti `jacobiIteration` deklaráció marad.

```cpp
    virtual void collectConvergenceNodes(std::vector<NodeVariable*>&) {}
    virtual void dampedJacobiDC(rvt) noexcept { jacobiIteration(true); }
```

## 4. A V-ciklus és a tényleges leállítás · `src/hmgComponent.cpp`

A legalsó kódrészletben lezárjuk a fizikai mérleget. A ciklus elejét, a segédváltozókat és a simításokat csak ezután módosítjuk. A fájl köztes állapota a 4. fejezet befejezéséig még nem fordítható.

**Csere a 3199–3202. sorban.** A `destGrid.calculateCurrent(true);` részlet azonosítja a helyet.

A `destGrid.calculateValueDC()` és a `destGrid.deleteD(true)` marad. Az utánuk következő négy sort cseréld a teljes blokkra. Az eredeti 3203–3205. sor három záró kapcsos zárójele maradjon meg. A `calculateCurrent(true)` hívás alatt aktív a mérés. A függvény nem dob kivételt. Utána rögtön visszaállítjuk a kapcsolót.

```cpp
            for (NodeVariable* node : nodes)
                node->clearPhysicalMagnitude();
            {
                const bool saved = NodeVariable::measureBalance;
                NodeVariable::measureBalance = true;
                destGrid.calculateCurrent(true);
                NodeVariable::measureBalance = saved;
            }
            rvt maxChange = rvt0;
            rvt maxBalance = rvt0;
            const rvt eps = std::numeric_limits<rvt>::epsilon();
            std::fill(smallState.begin(), smallState.end(), rvt0);
            for (uns i = 0; i < nodes.size(); i++) {
                rvt& peak = smallState[group[i]];
                peak = (std::max)(peak, std::abs(nodes[i]->getValueDC()));
            }
            uns worst = 0;
            for (uns i = 0; i < nodes.size(); i++) {
                const NodeVariable& node = *nodes[i];
                const rvt u = node.getValueDC();
                const rvt d = node.getDDC();
                const rvt m = node.extension->physicalMagnitude.loadRvt(node.isConcurrent);
                if (!std::isfinite(u) || !std::isfinite(previous[i]) || !std::isfinite(d) || !std::isfinite(m))
                    throw hmgExcept("hmgMultigrid::solveDC", "Non-finite value in cycle %u, node %u.", iV + 1, i);
                const rvt scale = (std::max)(std::abs(u), std::abs(previous[i]));
                const rvt change = std::abs(u - previous[i]) / (1. + scale);
                // Use the physical branch sum for relative balance. The diagonal
                // converts the near-zero state allowance and rounding in u to
                // the units of this equation, even for very weak conductances.
                const rvt peak = (std::min)(smallState[group[i]], rvt(1.));
                const rvt du = err * std::sqrt(eps) * peak + 16. * eps * scale;
                const rvt allowed = err * m + du * std::abs(node.getYiiDC());
                if (!std::isfinite(allowed) || !std::isfinite(change))
                    throw hmgExcept("hmgMultigrid::solveDC", "Invalid scale in cycle %u, node %u.", iV + 1, i);
                const rvt balance = d == rvt0 ? rvt0 : (allowed > rvt0 ? std::abs(d) / allowed :
                                                       std::numeric_limits<rvt>::infinity());
                maxChange = (std::max)(maxChange, change);
                if (balance > maxBalance) {
                    maxBalance = balance;
                    worst = i;
                }
                previous[i] = u;
            }
            const rvt error = (std::max)(maxChange / err, maxBalance);
            confirmations = error <= 1. ? confirmations + 1 : 0;
            const bool converged = confirmations >= 2;
            // A coarse correction can leave short waves on the finest grid.
            // Increase only its post-smoothing if eight cycles do not remove
            // a decade of error and the state is still changing. When only
            // local balance remains, keep working at the current cost.
            // Never adapt an explicitly fixed run.
            if (!requestedCycles && !converged && iV + 1 < limit && (iV + 1) % 8 == 0) {
                if (maxChange > err && error > lastError / 10. && post < 32)
                    post = (std::min)(2 * post, 32u);
                lastError = error;
            }
            if (iV + 1 == limit || (!requestedCycles && converged)) {
                if (!requestedCycles && !converged)
                    throw hmgExcept("hmgMultigrid::solveDC",
                        "Did not converge in %u V-cycles: change=%g ERR=%g balance/limit=%g node=%u d=%g.",
                        iV + 1, maxChange, err, maxBalance, worst, nodes[worst]->getDDC());
                std::printf("Multigrid DC: cycles=%u change=%.9g ERR=%.9g balance/limit=%.9g post=%u %s\n",
                    iV + 1, maxChange, err, maxBalance, post, converged ? "converged" : "fixed count, not converged");
                break;
            }
```

**Csere a 3194–3196. sorban.** A `// residual` részlet azonosítja a helyet.

A korábbi `// residual` megjegyzéstől a `destGrid` helyi deklarációjának végéig cserélj. A célrácsra mutató referencia ezután a ciklus előtt készül.

```cpp
            if (!finest) continue;
            // Re-evaluate the physical equations, without a coarse-grid RHS.
```

**Csere a 3191. sorban.** A `hGrid.relaxDC(nPostSmoothings);` részlet azonosítja a helyet.

A legutolsó simítást teljes súllyal végezzük, hogy a független diagonális egyenletek pontosan beálljanak. Az utósimítás számát csak az aktuális célrácson változtatjuk.

```cpp
                // The last undamped sweep also solves uncoupled diagonal rows exactly.
                hGrid.relaxDC(iUp == iDestLevel ? post : nPostSmoothings, damping, true);
```

**Csere a 3167–3169. sorban.** A `rvt truncErr = hGrid.restrictFDDC(` részlet azonosítja a helyet.

A durva jobb oldal képzése marad. A levágási hiba helyi változója és az azt másoló két sor feleslegessé válik.

```cpp
                hGrid.restrictFDDC(hLevel, *this); // fH = R(fh) + R(dh) - dH
```

**Csere a 3145. sorban.** A `hGrid.relaxDC(nPreSmoothings);` részlet azonosítja a helyet.

Az elősimítás átveszi a súlyt.

```cpp
                hGrid.relaxDC(nPreSmoothings, damping);
```

**Csere a 3128–3129. sorban.** A `for (uns iV = 0; iV < nVcycles; iV++)` részlet azonosítja a helyet.

Cseréld a ciklus fejlécét és a `truncationError` inicializálását. Az ismeretleneket az első V-ciklus előtt egyszer gyűjtjük össze. Az azonos elemen szereplő ismeretlenek csoportját egyesítjük. A rögzített sínek nem ismeretlenek, így kihagyjuk őket. Az indexelő táblára csak itt van szükség. Nyolc ciklusonként ellenőrizzük, hogy legalább tizedére csökkent-e a hiba az előző ellenőrzés óta. Ha ez nem teljesül, és az állapot még érdemben változik, fokozatosan legfeljebb 32-re növeljük az utósimítások számát. Az első nyolc ciklus adja az összehasonlítás alapját.

```cpp
        // Intermediate levels provide a starting value. Only the finest
        // physical problem must meet the requested DC accuracy.
        const bool finest = iDestLevel + 1 == levels.size();
        const uns limit = finest ? (requestedCycles ? requestedCycles : (maxCycles ? maxCycles : nVcycles))
                                 : (nVcycles ? 1u : 0u);
        ComponentSubCircuit& destGrid = *gc.fullCircuitInstances[destLevel.indexFineFullCircuit].component;
        std::vector<NodeVariable*> nodes;
        std::vector<rvt> previous, smallState;
        std::vector<uns> group;
        if (finest && limit) {
            destGrid.collectConvergenceNodes(nodes);
            previous.reserve(nodes.size());
            // A large signal must not mask a weak, independent network
            // just because they share a reference rail. Join only unknowns
            // that occur together on an enabled component.
            std::unordered_map<NodeVariable*, uns> index;
            index.reserve(nodes.size());
            group.reserve(nodes.size());
            for (uns i = 0; i < nodes.size(); i++) {
                previous.push_back(nodes[i]->getValueDC());
                const auto found = index.emplace(nodes[i], i);
                group.push_back(found.first->second);
            }
            auto root = [&](uns i) {
                while (i != group[i]) {
                    group[i] = group[group[i]];
                    i = group[i];
                }
                return i;
            };
            destGrid.visitDCElements([&](ComponentBase& comp) {
                uns first = unsMax;
                for (uns j = 0; j < comp.getModel().getN_ExternalNodes(); j++) {
                    const auto pos = index.find(comp.getNode(j));
                    if (pos == index.end()) continue;
                    const uns other = root(pos->second);
                    if (first == unsMax) first = other;
                    else group[other] = first;
                }
            });
            for (uns i = 0; i < group.size(); i++)
                group[i] = root(i);
            smallState.resize(nodes.size());
        }
        uns post = nPostSmoothings;
        rvt lastError = std::numeric_limits<rvt>::infinity();
        uns confirmations = 0;
        for (uns iV = 0; iV < limit; iV++) {
            // Iteration zero is reserved for initialization laws.
            curretIterN = iV + 1;
```

**Beszúrás a 3120. sor elé.** A `gc.fullCircuitInstances[levels[0].indexCoarseFullCircuit].component->deleteF(true);` részlet azonosítja a helyet.

Új futáskor a durva induló megoldáshoz nullázd az iterációszámot. Ezzel az előző futás számlálója sem marad meg.

```cpp
    curretIterN = 0;
```

**Beszúrás a 3104. sor elé.** A `for (const auto& level : levels)` részlet azonosítja a helyet.

Üres szintlista vizsgálata után, a szinteket ellenőrző ciklus elé kerüljön a pontosság ellenőrzése.

```cpp
    if (!std::isfinite(err) || err <= rvt0)
        throw hmgExcept("hmgMultigrid::solveDC", "Invalid ERR=%g.", err);
```

**Csere a 3099. sorban.** A `void hmgMultigrid::solveDC()` részlet azonosítja a helyet.

A definícióban az alapértelmezett értékeket nem ismételjük meg.

```cpp
void hmgMultigrid::solveDC(rvt err, uns requestedCycles, uns maxCycles) {
```

**Csere a 2506. sorban.** A `GaussSeidelBlack(true);` részlet azonosítja a helyet.

A `relaxDC` fekete lépése is a helyi súlyt kapja.

```cpp
        GaussSeidelBlack(true, w);
```

**Csere a 2500. sorban.** A `GaussSeidelRed(true);` részlet azonosítja a helyet.

A piros lépést ugyanazzal a súllyal hívd.

```cpp
            GaussSeidelRed(true, w);
```

**Beszúrás a 2495. sor elé.** A `if (isContainedComponentWithInternalNode)` részlet azonosítja a helyet.

A `relaxDC` ciklusának legelején válaszd ki az adott lépés súlyát.

```cpp
        const rvt w = (finalFullStep && i + 1 == nRelax) ? 1. : weight;
```

**Csere a 2483. sorban.** A `void ComponentSubCircuit::relaxDC(uns nRelax)` részlet azonosítja a helyet.

A `relaxDC` definíciójának első sora változik.

```cpp
void ComponentSubCircuit::relaxDC(uns nRelax, rvt weight, bool finalFullStep) {
```

**Beszúrás a 10. sor elé.** A `#include "hmgMultigrid.hpp"` részlet azonosítja a helyet.

A két fejléc a gépi epszilon, a végtelen érték és a csomópontok cím szerinti keresése miatt szükséges.

```cpp
#include <limits>
#include <unordered_map>
```

## 5. A futtatóparancs beolvasása · `src/hmgHMGFileReader.cpp`

Az alapértéket ott adjuk meg, ahol már kiderült, hogy a név többrácsos modellhez tartozik, de az olvasó még nem dolgozta fel az `ERR` paramétert. Így a közönséges DC-futtatás alapértéke változatlan marad.

**Beszúrás a 2007. sor elé.** A `data.isMultigrid = true;` részlet azonosítja a helyet.

Közvetlenül a megadott értékadás után, még a lezáró kapcsos zárójel előtt legyen az új sor.

```cpp
        data.err = hmgMultigrid::defaultErr;
```

**Beszúrás a 12. sor elé.** A `#include <cstdio>` részlet azonosítja a helyet.

A deklaráció eléréséhez add hozzá a fejlécet.

```cpp
#include "hmgMultigrid.hpp"
```

## 6. A beolvasott paraméterek átadása · `src/hmgSimulation.cpp`

A két változtatás az `if (runData.isMultigrid)` blokkon belül van. A gerjesztés kiválasztását és a többi futási ágat hagyd változatlanul.

**Csere a 256. sorban.** A `gc.multiGrids[runData.fullCircuitID]->solveDC();` részlet azonosítja a helyet.

A multigrid hívás kapja meg az `ERR` értékét és a kifejezetten kért ciklusszámot.

```cpp
        gc.multiGrids[runData.fullCircuitID]->solveDC(err, runData.iterNumSPD); // fullCircuitID used as choosing the multigrid (in most cases only one multigrid is defined => fullCircuitID == 0
```

**Beszúrás a 246. sor elé.** A `if (runData.isMultigrid)` részlet azonosítja a helyet.

A blokk elején, az eredeti `if (runData.isInitial)` elé illeszd be.

```cpp
        if (analysisType != atDC)
            throw hmgExcept("Simulation::run", "Multigrid supports DC only.");
        requireValidErr(err);
```

## Ellenőrzés fordítás után

Másold a [kétcsomópontos próbát](../tests/multigrid_convergence_runtime.py) az ellenőrző mappába. A következő parancsban cseréld a solver elérési útját a sajátodra. A célmappa még ne létezzen, mert így nem lehet egy korábbi eredményt tévedésből visszaolvasni.

```powershell
python .\multigrid_convergence_runtime.py --solver .\hexmg.exe --output .\proba-mg --manual
```

A kézi változattal **41 sikeres eset** a várt eredmény. A megelőző változattal a hiba bemutatására a `--manual` helyett használd a `--previous` kapcsolót és egy másik célmappát. Az optimalizált solverben egy további próba a `MAX_ITERATIONS` felülírást ellenőrzi.

| Vizsgálat | Várt eredmény |
|---|---|
| 20 kapcsolás eltérő vezetésekkel és gerjesztéssel | A próbában a legnagyobb helyi áramhiba a gerjesztés 3,66·10⁻¹¹ része alatt maradt. |
| Változatlan vezetések, 10⁻⁶, 10⁻¹², 10⁻¹⁶ és 10⁻¹⁹ A | Mindkét feszültség relatív hibája 3·10⁻⁹ alatt marad. |
| Független 1 V-os ág a kisjelű hálózattal közös földsínen | A négy próba mindegyikében 3·10⁻⁹ alatt marad a kisjelű rész relatív hibája. |
| `ERR=1e-3`, `1e-7` és `1e-12` | 6, 11 és 17 ciklus. A közvetlenül számolt feszültséghiba is csökken. |
| `ITER` és `ITERS=3` | Egy és három ciklus, a befejezetlen állapot megjelölésével. |
| Nulla gerjesztés | Két sikeres ciklus az automatikus leállás előtt. |
| Nulla vagy negatív `ERR`, AC és időbeli kérések | Egyértelmű hiba, új kimenet nélkül. |
| A föld felé visszatérő ág nélküli példában nettó 1 A beáramlik | A cikluskorlát elérése után hiba, új kimenet nélkül. |
| A vezérlőfüggvény kizárólag induláskor kétszerezi a vezetést | Az első pont 1/3 V, a második −1/3 V. |

A korábbi [két- és háromszintes próba](../tests/multigrid_feedback_runtime.py) is szükséges, mert a kétcsomópontos kapcsolásban nincs helyi átviteli sablon. A kézi ellenőrzőpéldányban 224 értékellenőrzésből a legnagyobb eltérés 5,48·10⁻¹² volt. A [külön átviteli próba](../tests/multigrid_runtime.py) hat kapcsolása és a C++ lépéspróba 140 ellenőrzése is sikerült.

A `doc/personal notes/mgproba.hmg` hálózatán mind a 24 külső és a 16 belső pontot kiolvastam. A közvetlen háromlépéses DC-érték a legmelegebb vizsgált ponton 90,541404229 °C, az automatikus multigridé 90,541404091 °C. A 40 pont legnagyobb eltérése 1,39·10⁻⁷ K alatt maradt. Ez a régi, sokat simító két ciklussal is pontos példa volt. A hibát az ellenkező irányban gerjesztett két pont mutatja ki.

## Egyszintű alkatrészlista bejárása elektrotermikus simításkor

A FIELD multigrid egy szintjén, ha a csomópontok mind a fekete csoportba tartoznak, az összes potenciál változatlan marad az utolsó alkatrész áramának kiszámításáig. A simító kihasználhatja ezt. Egyszer végigjárja a csomópontokat, törli az átlót és betölti a jobb oldalt. Ezután minden alkatrésznél egymás után értékeli ki az állapotot, az átló hozzájárulását és az áramot. A csoport megoldása továbbra is az összes alkatrész után következik.

A gyorsítás az állandó ellenállást, az áramforrást és a más alkatrészek paramétereit közvetlenül nem használó FCI és FCID elemeket engedi meg. A függvényellenőrzés, külső áramok, kontrollerek, kikapcsolt ágak, belső csomópontok és más alkatrészek megtartják a szokásos kiértékelést. Az ág nem állít össze szimmetrikus mátrixot, ezért a lineáris végkorrekció sem fut rajta.

A multigrid_flat_field_runtime.py két és három szinten, két előjellel és eltérő hőfoktényezőkkel ellenőrzi a megismételt MG-futást és az ezt követő közvetlen DC-számítást. A 14 112, 25 970 és 44 982 cellás lemezeken a két változat ugyanazt a kimeneti képet és ciklusszámot adta, mindkét futási sorrendben. A legnagyobb modellen egy ciklus ideje 1,46–1,49 s-ról 1,05–1,11 s-ra változott. A normál prioritású Windows-próba alatt más vizsgálatok is futottak.
