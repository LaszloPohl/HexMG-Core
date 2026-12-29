#pragma once
#include "hmgComponent.h"
#include <algorithm>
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
        if (SimControl::nNonlinComponents && black == nodes.size()) return false;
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
            const bool resistor = dynamic_cast<ComponentConstR*>(&element) != nullptr;
            if (!resistor && !dynamic_cast<ComponentConstI*>(&element)) {
                eligible = false;
                return;
            }
            const auto a = id(element.getNode(0)), b = id(element.getNode(1));
            const double value = element.getComponentValue().getValueDC();
            if (!std::isfinite(value) || (resistor && value <= 0.) || a == b) {
                eligible = false;
                return;
            }
            edges.push_back({a,b,resistor ? value : 0.,resistor ? 0. : value});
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
    void apply(size_t first, size_t last, double weight) {
        size_t j = first ? rows[first-1].end : 0;
        for (size_t i = first; i < last; ++i) {
            double d = rhs[i];
            for (; j < rows[i].end; ++j) {
                const auto t = terms[j];
                if (t.neighbour == source) d += t.coefficient;
                else d += t.coefficient * (voltage[t.neighbour] - voltage[i]);
            }
            delta[i] = rows[i].diagonal ? weight * (d / rows[i].diagonal) : 0.;
        }
        for (size_t i = first; i < last; ++i) voltage[i] += delta[i];
    }

public:
    void relax(ComponentSubCircuit& grid, unsigned n, double weight, bool finalStep = false) {
        if (!attempted) {
            attempted = true;
            active = prepare(grid);
        }
        if (!active) {
            grid.relaxDC(n,weight,finalStep);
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
