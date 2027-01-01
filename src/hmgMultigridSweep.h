#pragma once
#include "hmgComponent.h"
#include <algorithm>
#include <limits>
#include <unordered_map>
#include <vector>

namespace nsHMG {

// Reuse fixed DC coefficients within one MG run. Each row keeps the
// original element order, including current sources. Unknowns with equal
// colour are read simultaneously. Coarse right hand sides are never cached.
class MultigridSweep {
    struct Term {
        size_t neighbour;
        double coefficient;
    };
    struct Row {
        NodeVariable* node;
        size_t end;
        double diagonal;
    };
    std::vector<Row> rows;
    std::vector<Term> terms;
    // A one-way GYR is a voltage-controlled current source. Store its
    // differential input, not a pre-evaluated current from the last sweep.
    struct Input { size_t plus, minus; };
    std::vector<Input> inputs;
    std::vector<double> voltage, rhs, delta;
    size_t black = 0;
    bool attempted = false;
    bool active = false;
    static constexpr size_t source = size_t(-1);

    // A nonlinear sweep still evaluates the physical functions at each
    // new state. Only the rows updated by this half-sweep need derivatives.
    // Repeated connections must retain every contribution to that row.
    struct Port {
        ComponentBase* element;
        NodeVariable* node;
        uns equation;
    };
    std::vector<Port> redPorts, blackPorts;
    bool nonlinear = false;
    bool stream = false;

    bool preparePorts(ComponentSubCircuit& grid, const std::unordered_map<NodeVariable*,size_t>& index) {
        bool eligible = true;
        grid.visitDCElements([&](ComponentBase& element) {
            if (!eligible || dynamic_cast<ComponentConstI*>(&element)) return;
            uns n = 0;
            if (dynamic_cast<ComponentConstR*>(&element)) n = 2;
            else if (dynamic_cast<Component_Function_Controlled_I_with_const_G*>(&element)) n = 2;
            else if (dynamic_cast<Component_Function_Controlled_I_with_const_GD*>(&element)) n = 4;
            else if (dynamic_cast<Component_Function_Controlled_I_with_const_GM*>(&element)) n = 3;
            else if (dynamic_cast<Component_Function_Controlled_I_with_const_GMD*>(&element)) n = 5;
            else { eligible = false; return; }
            for (uns i = 0; i < n; ++i) {
                auto* node = element.getNode(i);
                if (node->isGnd) continue;
                const auto it = index.find(node);
                if (it == index.end()) { eligible = false; return; }
                (it->second < black ? blackPorts : redPorts).push_back({&element,node,i});
            }
        });
        if (!eligible) {
            redPorts.clear();
            blackPorts.clear();
        }
        nonlinear = eligible;
        return eligible;
    }
    static void sweep(ComponentSubCircuit& grid, const std::vector<Port>& ports, double factor, bool red) {
        grid.calculateValueDC();
        grid.deleteYii(true);
        for (const Port& port : ports) {
            auto* element = port.element;
            double y = 0.;
            for (uns x = 0; x < element->getModel().getN_ExternalNodes(); ++x)
                if (element->getNode(x) == port.node)
                    y += element->getYDC(port.equation,x);
            port.node->incYiiDC(y);
        }
        grid.loadFtoD(true);
        grid.calculateCurrent(true);
        if (red) grid.GaussSeidelRed(true,factor);
        else grid.GaussSeidelBlack(true,factor);
    }

    bool prepare(ComponentSubCircuit& grid) {
        if (!grid.hasFixedSweepTopology()) return false;
        std::vector<NodeVariable*> nodes;
        grid.collectConvergenceNodes(nodes);
        black = grid.getModel().getN_N_Nodes();
        if (black > nodes.size() || nodes.empty()) return false;
        // A flat nonlinear level updates every unknown together. Selecting
        // active rows adds an indirect access without avoiding derivatives.
        if (SimControl::nNonlinComponents && black == nodes.size()) {
            stream = grid.canStreamFlatDC();
            return stream;
        }
        for (size_t i = 0; i < black; ++i)
            if (nodes[i] != grid.getInternalNode(i)) return false;
        std::unordered_map<NodeVariable*,size_t> index;
        index.reserve(nodes.size());
        for (size_t i = 0; i < nodes.size(); ++i)
            if (!index.emplace(nodes[i],i).second) return false;

        if (SimControl::nNonlinComponents) return preparePorts(grid,index);
        grid.calculateValueDC();
        grid.deleteYii(true);
        grid.calculateYiiDC();
        return makeRows(grid,nodes,index,false);
    }

    bool makeRows(ComponentSubCircuit& grid, const std::vector<NodeVariable*>& nodes,
                  std::unordered_map<NodeVariable*,size_t>& index, bool tangent) {
        // Keep prescribed rails separate from the unknowns.
        std::vector<size_t> count(nodes.size());
        struct Edge { size_t a, b; double g, current; };
        std::vector<Edge> edges;
        bool eligible = true;
        const auto id = [&](NodeVariable* p) {
            if (p->isGnd) return index.emplace(p,index.size()).first->second;
            auto hit = index.find(p);
            if (hit != index.end()) return hit->second;
            eligible = false;
            return source;
        };
        grid.visitDCElements([&](ComponentBase& element) {
            if (!eligible) return;
            if (!tangent && dynamic_cast<ComponentGirator*>(&element)) {
                const double gain = -element.getYDC(0,2);
                if (element.getYDC(2,0) != 0. || !std::isfinite(gain)) {
                    // A reciprocal gyrator keeps the generic relaxation.
                    eligible = false;
                    return;
                }
                const auto a = id(element.getNode(0)), b = id(element.getNode(1));
                const auto pos = id(element.getNode(2)), neg = id(element.getNode(3));
                if (!eligible || !gain || a == b || pos == neg) return;
                // The high indices below "source" encode input pairs.
                // Neither the drive nor its return creates a reverse term.
                inputs.push_back({pos,neg});
                const auto tag = source-inputs.size();
                if (a<count.size()) { edges.push_back({a,tag,gain,0.}); ++count[a]; }
                if (b<count.size()) { edges.push_back({b,tag,-gain,0.}); ++count[b]; }
                return;
            }
            const bool resistor = dynamic_cast<ComponentConstR*>(&element) != nullptr;
            const bool branch = tangent && element.getModel().getN_ExternalNodes() == 2 &&
                                dynamic_cast<Component_Function_Controlled_I_with_const_G*>(&element);
            if (!resistor && !branch && !dynamic_cast<ComponentConstI*>(&element)) {
                eligible = false;
                return;
            }
            const auto a = id(element.getNode(0)), b = id(element.getNode(1));
            double value = element.getComponentValue().getValueDC();
            if (branch) {
                // A symmetric positive approximation for a stand-alone
                // two-terminal law. Reject active or multi-port devices.
                const double u = element.getYDC(0,0), v = element.getYDC(1,1);
                if (!(u>0. && v>0.)) { eligible=false; return; }
                value = .5*u + .5*v;
            }
            if (!std::isfinite(value) || (resistor && value <= 0.) || a == b) {
                eligible = false;
                return;
            }
            edges.push_back({a,b,(resistor || branch) ? value : 0.,(resistor || branch) ? 0. : value});
            if (a < count.size()) ++count[a];
            if (b < count.size()) ++count[b];
        });
        if (!eligible) return false;
        rows.reserve(nodes.size());
        size_t size = 0;
        for (size_t i = 0; i < nodes.size(); ++i) {
            const auto start = size;
            size += count[i];
            rows.push_back({nodes[i],size,nodes[i]->getYiiDC()});
            count[i] = start;
        }
        terms.resize(size);
        for (auto e : edges) {
            if (e.a < nodes.size())
                terms[count[e.a]++] = {e.g ? e.b : source,e.g ? e.g : e.current};
            if (e.b < nodes.size())
                terms[count[e.b]++] = {e.g ? e.a : source,e.g ? e.g : -e.current};
        }
        voltage.resize(index.size());
        for (const auto& pair : index)
            if (pair.second >= nodes.size())
                voltage[pair.second] = pair.first->getValueDC();
        delta.resize(nodes.size());
        rhs.resize(nodes.size());
        return true;
    }
    template<bool driven>
    void sweepRows(size_t first, size_t last, double weight) {
        size_t j = first ? rows[first-1].end : 0;
        for (size_t i = first; i < last; ++i) {
            double d = rhs[i];
            for (; j < rows[i].end; ++j) {
                const auto t = terms[j];
                if (t.neighbour == source) {
                    d += t.coefficient;
                    continue;
                }
                if constexpr (driven) {
                    if (t.neighbour >= voltage.size()) {
                        const auto pair = inputs[source-t.neighbour-1];
                        d += t.coefficient * (voltage[pair.plus] - voltage[pair.minus]);
                        continue;
                    }
                }
                d += t.coefficient * (voltage[t.neighbour] - voltage[i]);
            }
            delta[i] = rows[i].diagonal ? weight * (d / rows[i].diagonal) : 0.;
        }
        for (size_t i = first; i < last; ++i) voltage[i] += delta[i];
    }

    void apply(size_t first, size_t last, double weight) {
        if (inputs.empty()) sweepRows<false>(first,last,weight);
        else sweepRows<true>(first,last,weight);
    }

public:
    // Final correction on the finest grid. Solve A*du = physical defect
    // starting at zero. The small du is never added to the large potential
    // during the sweeps. Fixed rails have zero correction.
    bool refine(ComponentSubCircuit& grid, const std::vector<NodeVariable*>& nodes, double relative,
                double fieldScale) {
        // A directed transfer is not a symmetric matrix. The conjugate
        // gradient correction must never be attempted on this level.
        // A flat device sweep stores no matrix rows to refine.
        if (!active || stream || !inputs.empty()) return false;
        // Coarse correction can leave roundoff far from a source, where
        // the local state is nearly zero. Permit a correction trial there
        // too. Acceptance still requires the original physical balances.
        const auto scale = [fieldScale](const NodeVariable& node) {
            return (std::max)(std::abs(node.getValue0DC()),fieldScale);
        };
        if (nonlinear) {
            bool needed = false;
            for (const auto* node : nodes) {
                if (node->relativeBalanceError(relative) <= 1.) continue;
                if (std::abs(node->getDDC()) > 64.*std::numeric_limits<double>::epsilon()*
                    std::abs(node->getYiiDC())*scale(*node)) return false;
                needed = true;
            }
            if (!needed) return false;
            std::unordered_map<NodeVariable*,size_t> index;
            for (size_t i=0; i<nodes.size(); ++i) index.emplace(nodes[i],i);
            MultigridSweep tangent;
            tangent.active = tangent.makeRows(grid,nodes,index,true);
            return tangent.refine(grid,nodes,relative,fieldScale);
        }
        std::vector<size_t> subset;
        bool needed = false;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& row = rows[i];
            const auto& node = *row.node;
            if (!(row.diagonal > 0.) || node.getVDC() != 0.) return false;
            const double resolution = 64.*std::numeric_limits<double>::epsilon()
                                      *scale(node)*row.diagonal;
            const auto profile = node.effectiveConvergenceProfile();
            const auto magnitude = node.extension->physicalMagnitude.loadRvt(node.isConcurrent);
            const double limit = std::fma(relative,magnitude,profile.balanceAbsolute);
            if (std::abs(node.getDDC()) > limit) {
                if (std::abs(node.getDDC()) > resolution) return false;
                needed = true;
            }
            if (limit <= resolution) subset.push_back(i);
        }
        if (!needed) return false;

        // Only solve the principal submatrix on the poorly resolved rows.
        // Fixed correction outside that set is zero. The full balance must
        // still be checked after this trial, including all of its neighbours.
        std::vector<double> correction(rows.size()), direction(voltage.size());
        double norm = 0.;
        for (size_t i : subset) {
            rhs[i] = rows[i].node->getDDC();
            direction[i] = rhs[i]/rows[i].diagonal;
            norm += direction[i]*rhs[i];
        }
        for (unsigned j = 0; j < 320 && norm > 0.; ++j) {
            double divisor = 0.;
            for (size_t i : subset) {
                double d = 0.;
                for (size_t k = i ? rows[i-1].end : 0; k < rows[i].end; ++k) {
                    const auto t = terms[k];
                    if (t.neighbour != source)
                        d += t.coefficient * (direction[i] - direction[t.neighbour]);
                }
                delta[i] = d;
                divisor += d*direction[i];
            }
            if (!(divisor > 0.) || !std::isfinite(divisor)) return false;
            double next = 0.;
            bool done = true;
            for (size_t i : subset) {
                correction[i] += (norm/divisor)*direction[i];
                rhs[i] -= (norm/divisor)*delta[i];
                next += rhs[i]*(rhs[i]/rows[i].diagonal);
                const auto& node = *rows[i].node;
                const double limit = std::fma(relative,node.extension->physicalMagnitude.loadRvt(node.isConcurrent),
                                              node.effectiveConvergenceProfile().balanceAbsolute);
                if (std::abs(rhs[i]) > .1*limit) done = false;
            }
            if (done) break;
            for (size_t i : subset)
                direction[i] = rhs[i]/rows[i].diagonal + (next/norm)*direction[i];
            norm = next;
        }
        for (size_t i : subset)
            if (!std::isfinite(correction[i]) ||
                std::abs(correction[i]) > 8192.*std::numeric_limits<double>::epsilon()*
                                         scale(*rows[i].node)) return false;
        for (size_t i = 0; i < rows.size(); ++i) {
            auto& node = *rows[i].node;
            node.extension->fieldTail = 0.;
            node.setVDC(correction[i]);
            node.setValueAcceptedNoAlphaDC();
        }
        return true;
    }

    void relax(ComponentSubCircuit& grid, unsigned n, double weight, bool finalStep = false) {
        if (!attempted) {
            attempted = true;
            active = prepare(grid);
        }
        if (!active) {
            grid.relaxDC(n,weight,finalStep);
            return;
        }
        if (stream) {
            for (unsigned j = 0; j < n; ++j)
                grid.streamFlatDC(finalStep && j+1 == n ? 1. : weight);
            return;
        }
        if (nonlinear) {
            for (unsigned j = 0; j < n; ++j) {
                const double factor = finalStep && j+1 == n ? 1. : weight;
                if (!redPorts.empty()) sweep(grid,redPorts,factor,true);
                sweep(grid,blackPorts,factor,false);
            }
            return;
        }
        for (size_t i = 0; i < rows.size(); ++i) {
            voltage[i] = rows[i].node->getValue0DC();
            rhs[i] = rows[i].node->getFDC();
        }
        for (unsigned j = 0; j < n; ++j) {
            const double factor = finalStep && j+1 == n ? 1. : weight;
            apply(black,rows.size(),factor);
            apply(0,black,factor);
        }
        for (size_t i = 0; i < rows.size(); ++i) rows[i].node->setValue0DC(voltage[i]);
    }
};
}
