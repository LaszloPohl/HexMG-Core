# Ismételt függvényargumentum és a multigrid főátlója

Kézi javítás az **alap HexMG-Core 8fbb055** forrásához. Az alábbi sorszámok
az eredeti, változatlan `src` fájlokra vonatkoznak. Egy fájlon belül
érdemes alulról felfelé haladni. A négy érintett elem az **FCI, FCID, FCIM
és FCIMD**. Az alapágat nem módosítottam. A leírt változtatásokat a
forrás külön másolatában fordítottam és próbáltam ki.

## Mi a két hiba?

Vegyük a `K(X0 X1 X0)` hívást. Az első és harmadik argumentum ugyanarról
a pontról kapja a feszültséget. A függvény értéke helyes, de a régi
`nodeToFunctionParam` az első helyet felülírja a harmadikkal.
A deriválás így csak a harmadik argumentumot változtatja meg.

Például `K(a,b,c) = (1 + 0,01c)(b − a)`. Ha X1 a föld, és X0 = u,
akkor K = −u − 0,01u². Az u szerinti derivált **−1 − 0,02u**.
A harmadik argumentum szerinti parciális derivált önmagában −0,01u.
A kezdő u = 0 pontban a helyes −1 helyett nullát kapunk. Ez a DC
iterációt és a munkapont körüli AC számítást is érinti.

A másik hiba akkor is fellép, ha mindegyik argumentum csak egyszer
szerepel. A `calculateYiiDC()` több sorban is a 0. sor deriváltját
adja a saját főátlóbeli elem helyett. Például a kétpólus második
kivezetésén +1,551 helyett −1,551 lett az érték. Az FCIM harmadik,
árammérő sorának 1-es tagja is kimaradt. A multigrid ezzel a főátlóval
számítja a simítás lépését. Ezt a 4. pont javítja.

## 1. A hmgFunction.hpp módosítása

A `HmgFunction` osztályban a **112–133. sort** cseréld a következő
teljes függvényre. A `devive` név az eredeti név. Az új két argumentum
alapértéke miatt a régi hívások változatlanul érvényesek.

```cpp
    rvt devive(cuns* index, crvt* cworkField, [[maybe_unused]] ComponentAndControllerBase* owner, cuns variableIndex, [[maybe_unused]] const LineDescription& line,
        [[maybe_unused]] ComponentAndControllerBase** pComponentParams,
        cuns* moreIndices = nullptr, uns nMore = 0)const noexcept {
    //***********************************************************************
        rvt* workField = const_cast<rvt*>(cworkField); // changes and restores so no change
        crvt value = workField[index[0]];
        crvt var = workField[index[variableIndex]];
        crvt dx = abs(var) * rvt(1.0e-9) + 1.0e-10;
        //crvt dx = abs(var) * rvt(1.0e-9) + 1.0e-5;
        //crvt dx = (abs(value) + abs(var)) * rvt(1.0e-9) + 1.0e-20;
        // All these arguments have the same original node value. Move them
        // together even at a kink, e.g. abs(X0-X0) is identically zero.
        workField[index[variableIndex]] += dx;
        for (uns i = 0; i < nMore; i++)
            workField[index[moreIndices[i]]] = var + dx;
        evaluate(index, workField, owner, line, pComponentParams);
        crvt ret1 = (workField[index[0]] - value) / dx;
        //workField[index[0]] = value;
        //workField[index[variableIndex]] = var;
        //workField[index[variableIndex]] -= dx;
        //evaluate(index, workField, owner, line, pComponentParams);
        //crvt ret2 = (workField[index[0]] - value) / dx;
        // restoring the workfield
        workField[index[0]] = value;
        workField[index[variableIndex]] = var;
        for (uns i = 0; i < nMore; i++)
            workField[index[moreIndices[i]]] = var;
        //return (ret1 - ret2) * 0.5;
        return ret1;
    }
```

Ugyanannak a pillanatnyi csomóponti értéknek minden előfordulását
egyszerre mozdítjuk el, a függvényt egyszer értékeljük ki, majd mindegyik
értéket visszaállítjuk. Így például az `abs(X0 − X0)` deriváltja nulla marad.

## 2. A hmgComponentModel.h módosítása

A négy `Model_Function_Controlled_I_with_const_…` osztályban cseréld ki a
következő sorokat. A táblázat két oszlopa egy-egy külön cserét jelent.

| Elem | Osztálynév vége | Tagváltozó sora | A konstruktorban cserélendő sorok |
|---|---|---:|---:|
| FCIMD | GMD | 473 | 484–491 |
| FCIM | GM | 440 | 451–458 |
| FCID | GD | 375 | 386–393 |
| FCI | G | 342 | 353–360 |

A `std::vector<uns> nodeToFunctionParam;` tagváltozó helyébe ez kerül.

```cpp
    FunctionNodeParameters nodeToFunctionParam;
```

A konstruktor nyolc sorából, a `nodeToFunctionParam.resize` sortól a
`for` ciklus záró kapcsos zárójeléig, ez az egy sor marad.

```cpp
            nodeToFunctionParam.build(getN_X_Nodes() + getN_Y_Nodes(), functionSources);
```

A **334. sor elé**, közvetlenül a négy osztály közül az első elé illeszd
be az alábbi osztályt. A `Model_Function_Controlled_Node` osztály
a 401. sorban kezdődik, azt hagyd változatlanul. Az értékadó elemnek
nincs ilyen áramegyenlete.

```cpp
// A node can supply more than one argument of a function. Keep their
// indices together. Fixed parameters and step-start values are not unknowns.
class FunctionNodeParameters {
    std::vector<uns> first, param;
public:
    void build(uns nNodes, const NodeConnectionInstructions& functionSources) {
        first.resize(nNodes + 1);
        param.clear();
        param.reserve(functionSources.load.size());
        for (uns x = 0; x < nNodes; x++) {
            first[x] = static_cast<uns>(param.size());
            for (const auto& src : functionSources.load)
                if (src.nodeOrVarType == NodeConnectionInstructions::sExternalNodeValue && src.nodeOrVarIndex == x)
                    param.push_back(src.functionParamIndex);
        }
        first[nNodes] = static_cast<uns>(param.size());
    }

    rvt derivative(uns x, const HmgFunction& function, cuns* index, crvt* workField,
            ComponentAndControllerBase* owner, ComponentAndControllerBase** pComponentParams) const noexcept {
        if (first.empty() || x >= first.size() - 1 || first[x] == first[x + 1])
            return rvt0;
        cuns i = first[x];
        return function.devive(index, workField, owner, param[i], LineDescription(), pComponentParams,
            &param[i] + 1, first[x + 1] - i - 1);
    }
};
```

Az x bemenethez tartozó argumentumok a `param` tömbben a
`first[x]` indextől a `first[x+1]` előtti utolsó helyig vannak.
A lépés eleji érték az aktuális iterációban rögzített, így például az
`X0.STEPSTART` nem kap elmozdítást. A táblát csak a modell létrehozásakor
kell felépíteni.

## 3. A hmgComponent.h négy deriváltja

Mind a négy helyen a `rvt dFv_per_dUi = x < …` kezdetű négy sort kell
cserélni a `: rvt0;` sorral együtt. Az előtte lévő `model` és az utána
lévő `gmax` korlát marad. A típusnév esetenként eltér.

**FCIMD, 3462–3465. sor**

```cpp
        rvt dFv_per_dUi = model.nodeToFunctionParam.derivative(x, *model.controlFunction,
            &model.indexField[0], &workField[0], const_cast<Component_Function_Controlled_I_with_const_GMD*>(this),
            functionComponentParams.empty() ? nullptr : const_cast<ComponentAndControllerBase**>(&functionComponentParams.front()));
```

**FCIM, 3202–3205. sor**

```cpp
        rvt dFv_per_dUi = model.nodeToFunctionParam.derivative(x, *model.controlFunction,
            &model.indexField[0], &workField[0], const_cast<Component_Function_Controlled_I_with_const_GM*>(this),
            functionComponentParams.empty() ? nullptr : const_cast<ComponentAndControllerBase**>(&functionComponentParams.front()));
```

**FCID, 2953–2956. sor**

```cpp
        rvt dFv_per_dUi = model.nodeToFunctionParam.derivative(x, *model.controlFunction,
            &model.indexField[0], &workField[0], const_cast<Component_Function_Controlled_I_with_const_GD*>(this),
            functionComponentParams.empty() ? nullptr : const_cast<ComponentAndControllerBase**>(&functionComponentParams.front()));
```

**FCI, 2723–2726. sor**

```cpp
        rvt dFv_per_dUi = model.nodeToFunctionParam.derivative(x, *model.controlFunction,
            &model.indexField[0], &workField[0], const_cast<Component_Function_Controlled_I_with_const_G*>(this),
            functionComponentParams.empty() ? nullptr : const_cast<ComponentAndControllerBase**>(&functionComponentParams.front()));
```

## 4. A hmgComponent.h négy főátlója

Ugyanebben a négy osztályban a `void calculateYiiDC() noexcept override`
**belső részét** váltsd ki egy-egy hívással. A függvény fejléce, a
nyitó és a függvényt lezáró kapcsos zárójel a helyén marad.

| Elem | Törlendő belső sorok | A teljes új törzs |
|---|---:|---|
| FCIMD | 3508–3540 | `addPortDiagonalDC(externalNodes, 5);` |
| FCIM | 3243–3257 | `addPortDiagonalDC(externalNodes, 3);` |
| FCID | 2992–3018 | `addPortDiagonalDC(externalNodes, 4);` |
| FCI | 2756–2770 | `addPortDiagonalDC(externalNodes, 2);` |

A `ComponentBase` osztályban a **175. sor után**, a
`virtual void calculateYiiDC() noexcept = 0;` deklarációt követően
illeszd be ezt a segédfüggvényt.

```cpp
    // Sum the physical diagonal after identifying ports wired to the same node.
    // Control inputs have columns but no current equation of their own.
    void addPortDiagonalDC(const std::vector<NodeVariable*>& nodes, uns nRows) noexcept {
        for (uns y = 0; y < nRows; y++) {
            rvt Y = rvt0;
            for (uns x = 0; x < nodes.size(); x++)
                if (nodes[x] == nodes[y])
                    Y += getYDC(y, x);
            nodes[y]->incYiiDC(Y);
        }
    }
```

Az y sor tényleges kivezetés. Az x oszlop minden olyan bemenet lehet,
amelyik ugyanarra a fizikai pontra kötődik. Ha például Y0 is az első
kivezetésre csatlakozik, a 0. sor X0 és Y0 szerinti változása összeadódik.
A külön vezérlőbemenethez nem tartozik új áramegyenlet. Az AC főátlót
a vizsgált alapverzió már így kezeli.

## 5. Ellenőrzés

Az alábbi bemenet önálló HMG fájl. Ennek ugyanazzal az eredménnyel kell
lefutnia akkor is, ha a két X0 helyett a függvényen belül használod
kétszer az első paramétert.

```text
HEXMG 1.0
.RAILS=1
.FUNCTION K P=3 V=1
_MULC RET P2 0.01
_ADDC RET RET 1
_SUB V0 P1 P0
_MUL RET RET V0
.END FUNCTION K
.MODEL MAIN SUBCIRCUIT N=1
B FCI F=K(X0 X1 X0) N0 GND 0
I I N0 GND DC0=1 DC=1 AC=1
.END MODEL MAIN
.CREATE CIR MAIN GND=R0
.PROBE P V CIR N0
.RUN CIR DC INITIAL ERR=1e-10
.SAVE RAW FILE="dc.txt" P
.RUN CIR AC F=1000
.SAVE RAW FILE="ac.txt" P
```

Az egységnyi áram hatására u + 0,01u² = 1. A pozitív gyök **0,9901951359 V**.
A kisjelű feszültség 1/(1 + 0,02u) = **0,9805806757 V**, a képzetes része
nulla. A numerikus derivált miatt az AC eredmény utolsó néhány jegye
eltérhet. A hat értékes jegyű szöveges fájlban 0.990195 és 0.98058 látható.
A javítás előtti ismételt hívás száz iteráció után sem konvergált.
Ha a javított kód egyből jó eredményt ad, az első hibát már ellenőrizted.
A főátlót az alábbi külön alkatrészpróba ellenőrzi.

A [futtatható bemeneti próba](../tests/repeated_arguments_runtime.py)
az alapsolver külön példányán 10, az optimalizált változaton 40 DC–AC
párt ellenőrzött dupla pontosságú HXIM adatokkal. Futtatáskor az
`--output` értéke új könyvtár legyen. Az analitikus opció csak az
optimalizált változatra vonatkozik.

```powershell
python tests/repeated_arguments_runtime.py --solver D:/sajat/hexmg.exe --output D:/sajat/proba1
```

A [közvetlen C++ próba](../tests/function_port_tests.cpp) az elemek által
ténylegesen beírt áramok középpontos differenciáját használja. Az eredeti
optimalizált változaton 864 ellenőrzésből 396 tért el. Csak az 1–3. pont
után 45 eltérés maradt, mind a simítás főátlóján. A 4. pont után a
külön lefordított alapváltozatban és az optimalizáltban egyaránt 0 az
eltérés. A próba az alapváltozatnál saját `main` függvénnyel fut, ezért
a szokásos `hmgMain.cpp` helyett a tesztfordításban egy üres
`nsHMG::bench_now(const std::string&)` időmérő is szükséges. A rendes
solver fordításához ilyen pótlás nem kell.
