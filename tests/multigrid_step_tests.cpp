// Check individual FAS transfers before any later smoothing can mask a defect.
#include "hmgHMGFileReader.h"
#include "hmgInstructionQueue.h"
#include "hmgMultigrid.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    using namespace nsHMG;
    try {
        Rails::resize(1);
        Rails::reset();
        if (argc != 2)
            throw std::runtime_error("Specify a fresh fixture directory");
        const auto root = std::filesystem::absolute(argv[1]);
        if (!std::filesystem::create_directories(root))
            throw std::runtime_error("Fresh directory required");
        const auto path = root / "input.hmg";
        std::ofstream(path) << R"(HEXMG 1.0
.RAILS=1
.FUNCTION LINEAR P=2 V=1
_SUB RET P1 P0
.END FUNCTION LINEAR
.FUNCTION CURVED P=2 V=1
_SUB V0 P1 P0
_ADDC RET P0 1
_MUL RET RET V0
.END FUNCTION CURVED
.MODEL LEAF SUBCIRCUIT X=1 N=1
G1 G N0 X0 1
.END MODEL LEAF
.MODEL TILE SUBCIRCUIT X=1 N=1
A MODEL LEAF N0
G1 G N0 X0 1
.END MODEL TILE
.MODEL GRID SUBCIRCUIT N=1
A MODEL TILE N0
B MODEL TILE N0
C MODEL TILE N0
G1 G N0 GND 1
.END MODEL GRID
.CREATE COARSE GRID GND=R0
.CREATE FINE GRID GND=R0
.MODEL BRANCH SUBCIRCUIT X=1 N=1
GL FCI F=LINEAR(X0 X1) N0 X0 0
G2 G N0 GND 1
.END MODEL BRANCH
.MODEL SMOOTH SUBCIRCUIT N=4
GC G N0 GND 1
GF FCI F=LINEAR(X0 X1) N1 GND 0
GQ FCI F=CURVED(X0 X1) N2 GND 0
G3 G N3 GND 1
D MODEL BRANCH N3
.END MODEL SMOOTH
.CREATE S SMOOTH GND=R0
.END
)";
        HgmFunctionStorage::getInstance();
        HmgFileReader reader;
        reader.ReadFile(path.generic_string());
        InstructionStream stream;
        reader.convertToInstructionStream(stream);
        reader.clear();
        InstructionQueue queue;
        queue.addInstructionStream(stream);
        InstructionQueue::waitToFinish(queue);
        auto& circuits = CircuitStorage::getInstance().fullCircuitInstances;
        auto& coarse = *circuits.at(0).component;
        auto& fine = *circuits.at(1).component;
        auto& smooth = *circuits.at(2).component;
        unsigned checks = 0, failures = 0;
        const auto check = [&](const char* name, rvt actual, rvt expected, rvt tol = 1.e-10) {
            ++checks;
            if (!std::isfinite(actual) || std::abs(actual - expected) > tol) {
                if (failures < 38)
                    std::cerr << name << ": got " << actual << ", expected " << expected << '\n';
                ++failures;
            }
        };
        hmgMultigrid mg;
        FineCoarseConnectionDescription level;
        level.indexCoarseFullCircuit = 0;
        level.indexFineFullCircuit = 1;
        auto& copy = level.componentGroups.emplace_back();
        copy.isCopy = true;
        copy.fineCells = {0, 1, 2};
        copy.coarseCells = {0, 1, 2};
        level.globalNodeRestrictions.push_back({0, {{unsMax, 0, 1.}}});
        level.globalNodeProlongations = level.globalNodeRestrictions;
        const auto nodes = [](ComponentSubCircuit& grid) {
            std::array<NodeVariable*,7> result{grid.getInternalNode(0)};
            for (uns i = 0; i < 3; ++i) {
                auto* cell = const_cast<ComponentBase*>(grid.getContainedComponent(i));
                auto* leaf = const_cast<ComponentBase*>(cell->getContainedComponent(0));
                result[1 + 2*i] = cell->getInternalNode(0);
                result[2 + 2*i] = leaf->getInternalNode(0);
            }
            return result;
        };
        const auto H = nodes(coarse), h = nodes(fine);
        for (uns i = 0; i < H.size(); ++i) {
            H[i]->setValueDC(10. + i);
            h[i]->setValueDC(-1.);
        }
        fine.prolongateUDC(level, mg);
        for (uns i = 0; i < H.size(); ++i) {
            check("P", h[i]->getValue0DC(), 10. + i);
            h[i]->setValueDC(20. + i);
        }
        fine.restrictUDC(level, mg);
        for (uns i = 0; i < H.size(); ++i) {
            check("R", H[i]->getValue0DC(), 20. + i);
            h[i]->setDDC(3. + i);
            h[i]->setFDC(1. - i);
            H[i]->setDDC(7. - 2*i);
        }
        rvt trunc = 0.;
        for (uns i = 0; i < H.size(); ++i)
            trunc += (-4. + 3*i) * (-4. + 3*i);
        check("trunc", fine.restrictFDDC(level, mg), trunc);
        for (uns i = 0; i < H.size(); ++i) {
            check("FAS", H[i]->getFDC(), 2.*i - 3.);
            H[i]->setValueDC(30. - i);
        }
        fine.uHMinusRestrictUhToDHNCDC(level, mg);
        fine.prolongateDHNCAddToUhDC(level, mg);
        for (uns i = 0; i < H.size(); ++i)
            check("P correction", h[i]->getValue0DC(), 30. - i);

        // Global N0 feeds three tiles through their external node.
        // Each nested leaf then uses the just computed local destination.
        // R = P = W. W(x)[0]=x[0], W(x)[j]=.5*(x[j]+W(x)[parent(j)]).
        auto& local = mg.localNodeRestrictionTypes.emplace_back();
        copy.isCopy = false;
        for (uns i = 0; i < 3; ++i) {
            local.destComponentsNodes.push_back({i, {cdntInternal, 0}, {
                {false, i, {cdntInternal, 0}, .5}, {true, i, {cdntExternal, 0}, .5}}});
            local.deepDestComponentNodes.push_back({{{cdntInternal, 0}, {i, 0}}, {
                {false, {{cdntInternal, 0}, {i, 0}}, .5},
                {true, {{cdntExternal, 0}, {i, 0}}, .5}}});
        }
        mg.localNodeProlongationTypes = mg.localNodeRestrictionTypes;
        using Values = std::array<rvt, 7>;
        const auto W = [](Values v) {
            for (uns i = 1; i < v.size(); ++i)
                v[i] = .5 * (v[i] + v[(i%2) ? 0 : i - 1]);
            return v;
        };
        const Values x{5, 1, 2, 4, -2, 7, -4}, y{3, -1, 7, 0, 3, 5, -12};
        for (unsigned mode = 0; mode < 2; ++mode) {
            for (uns i = 0; i < H.size(); ++i) {
                H[i]->setIsConcurrent(mode == 1);
                h[i]->setIsConcurrent(mode == 1);
                H[i]->setValueDC(y[i]);
                h[i]->setDDC(45. - i);
            }
            fine.prolongateUDC(level, mg);
            for (uns i = 0; i < H.size(); ++i) {
                check("local P", h[i]->getValue0DC(), W(y)[i]);
                h[i]->setValueDC(x[i]);
                h[i]->setFDC(x[i]);
                h[i]->setDDC(y[i]);
                H[i]->setDDC(7. + i);
            }
            fine.restrictUDC(level, mg);
            fine.restrictFDDC(level, mg);
            for (uns i = 0; i < H.size(); ++i) {
                check("local R", H[i]->getValue0DC(), W(x)[i]);
                check("local FAS", H[i]->getFDC(), W(x)[i] + W(y)[i] - 7. - i);
                H[i]->setValueDC(W(x)[i] + y[i]);
            }
            fine.uHMinusRestrictUhToDHNCDC(level, mg);
            for (uns i = 0; i < H.size(); ++i) {
                check("local uH-R", H[i]->getDNonConcurrentDC(), y[i]);
                H[i]->setDNonConcurrentDC(y[i]); // test P independently
            }
            fine.prolongateDHNCAddToUhDC(level, mg);
            for (uns i = 0; i < H.size(); ++i)
                check("local P correction", h[i]->getValue0DC(), x[i] + W(y)[i]);
        }
        // Extra forcing from a previous V-cycle is not part of the next problem.
        mg.nVcycles = 0;
        mg.levels = {level};
        mg.solveDC();
        for (uns i = 0; i < H.size(); ++i)
            check("reset F", h[i]->getFDC(), 0.);

        // COPY transfers internal nodes position by position, never by group index.
        auto& groups = mg.levels[0].componentGroups;
        groups = {copy, copy};
        for (uns i = 0; i < 2; ++i) {
            groups[i].isCopy = true;
            groups[i].fineCells = i == 0 ? std::vector<uns>{0} : std::vector<uns>{1,2};
            groups[i].coarseCells = i == 0 ? std::vector<uns>{2} : std::vector<uns>{0,1};
        }
        for (uns i = 0; i < H.size(); ++i)
            H[i]->setValueDC(10. + i);
        fine.prolongateUDC(mg.levels[0], mg);
        for (uns i = 1; i < H.size(); ++i)
            check("COPY reordered", h[i]->getValue0DC(), 11. + (i + 3)%6);
        const auto rejected = [&]() {
            try { mg.solveDC(); }
            catch (const hmgExcept&) { return true; }
            return false;
        };
        groups[0].coarseCells.clear();
        check("mismatched count", rejected() ? 1. : 0., 1.);
        groups[0].coarseCells = {3};
        check("mismatched cell", rejected() ? 1. : 0., 1.);
        mg.levels.clear();
        check("empty hierarchy", rejected() ? 1. : 0., 1.);

        const auto red = const_cast<ComponentBase*>(smooth.getContainedComponent(4))->getInternalNode(0);
        const auto init = [&]() {
            for (uns i = 0; i < 4; ++i) {
                smooth.getInternalNode(i)->setValueDC(0.);
                smooth.getInternalNode(i)->setFDC(i == 3 ? 0. : 2.);
            }
            red->setValueDC(0.);
            red->setFDC(2.);
        };
        for (uns n : {1u, 2u, 3u, 6u, 9u}) {
            init();
            smooth.relaxDC(n);
            check("G", smooth.getInternalNode(0)->getValue0DC(), 2.);
            check("FCI-linear", smooth.getInternalNode(1)->getValue0DC(), 2., 1.e-6);
            rvt q = 0., r = 0., b = 0.;
            for (uns k = 0; k < n; ++k) {
                q += (2. - q * (1. + q)) / (1. + 2.*q);
                r = 1. + b/2.;
                b = r/2.;
            }
            check("FCI-quadratic", smooth.getInternalNode(2)->getValue0DC(), q, 1.e-6);
            check("red", red->getValue0DC(), r, 1.e-6);
            check("black", smooth.getInternalNode(3)->getValue0DC(), b, 1.e-6);
        }
        std::cout << checks << " tests, " << failures << " failures\n";
        return failures ? 1 : 0;
    }
    catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 2;
    }
    catch (...) {
        std::cerr << "Unexpected HexMG error\n";
        return 2;
    }
}
