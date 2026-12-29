#pragma once
#include "hmgComponent.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>
#include <vector>

namespace nsHMG::convergence {

// For G/R/I networks a small defect divided by a large local conductance
// need not imply a small potential error. Route the defect to the rails on
// a spanning tree. The energy of this flow bounds that of the true correction,
// which minimizes dissipation among all flows with the same divergence.
class PassiveCorrection {
    struct Sum {
        double hi = 0., lo = 0.;
        void add(double x) {
            const double s = hi + x;
            const double v = s - hi;
            lo += (hi - (s - v)) + (x - v);
            hi = s;
        }
        double value() const { return hi + lo; }
    };
    struct Link {
        size_t a, b;
        const ComponentBase* element;
        double g;
    };
    struct Step { size_t child, parent; double resistance; };
    std::vector<Link> links;
    std::vector<Step> order;
    std::vector<size_t> circuit;
    std::vector<double> path, energy, direction;
    bool supported = true;
    bool initialized = false;
    size_t ground = 0;

    static size_t root(std::vector<size_t>& parent, size_t i) {
        while (parent[i] != i) {
            parent[i] = parent[parent[i]];
            i = parent[i];
        }
        return i;
    }
    void prepare(ComponentSubCircuit& grid, const std::vector<NodeVariable*>& nodes) {
        initialized = true;
        ground = nodes.size();
        std::unordered_map<NodeVariable*,size_t> index;
        index.reserve(ground);
        for (size_t i = 0; i < ground; ++i) index.emplace(nodes[i],i);
        const auto id = [&](NodeVariable* node) {
            if (node->isGnd) return ground;
            const auto it = index.find(node);
            if (it != index.end()) return it->second;
            throw hmgExcept("convergence", "Missing passive node on finest grid");
        };
        grid.visitDCElements([&](ComponentBase& element) {
            if (!supported) return;
            const bool resistor = dynamic_cast<ComponentConstR*>(&element) != nullptr;
            if (!resistor && !dynamic_cast<ComponentConstI*>(&element)) {
                supported = false;
                return;
            }
            const double g = resistor ? element.getYDC(0,0) : 0.;
            if (g < 0 || !std::isfinite(g)) {
                supported = false;
                return;
            }
            const size_t a = id(element.getNode(0)), b = id(element.getNode(1));
            if (a != b) links.push_back({a,b,&element,g});
        });
        if (!supported) {
            links.clear();
            return;
        }

        // Kruskal with the largest conductances first. Independent networks
        // sharing only a reference rail need independent error estimates.
        std::stable_sort(links.begin(),links.end(),[](const Link& a, const Link& b) { return a.g > b.g; });
        std::vector<size_t> sets(ground+1);
        std::iota(sets.begin(),sets.end(),size_t{0});
        circuit = sets;
        struct Neighbour { size_t node; double r; };
        std::vector<std::vector<Neighbour>> tree(ground+1);
        for (const auto& link : links) {
            if (!link.g) break;
            if (link.a != ground && link.b != ground) {
                const auto a = root(circuit,link.a), b = root(circuit,link.b);
                circuit[a] = b;
            }
            const auto a = root(sets,link.a), b = root(sets,link.b);
            if (a == b) continue;
            sets[a] = b;
            tree[link.a].push_back({link.b,1./link.g});
            tree[link.b].push_back({link.a,1./link.g});
        }
        path.assign(ground+1,0.);
        order.reserve(ground+1);
        order.push_back({ground,ground,0.});
        for (size_t j = 0; j < order.size(); ++j) {
            const auto from = order[j];
            for (const auto& next : tree[from.child]) {
                if (next.node == from.parent) continue;
                order.push_back({next.node,from.child,next.r});
                path[next.node] = path[from.child] + next.r;
            }
        }
        if (order.size() != ground+1)
            throw hmgExcept("convergence", "Unreferenced passive network on finest grid");
        for (size_t i = 0; i < ground; ++i) circuit[i] = root(circuit,i);
    }

public:
    bool evaluate(ComponentSubCircuit& grid, const std::vector<NodeVariable*>& nodes) {
        if (!initialized) prepare(grid,nodes);
        if (!supported) return false;
        std::vector<Sum> residual(ground+1);
        for (const auto& link : links) {
            const double current = link.element->getCurrentDC(0);
            residual[link.a].add(current);
            residual[link.b].add(-current);
        }
        energy.assign(ground+1,0.);
        direction.assign(ground+1,0.);
        for (size_t j = ground; j > 0; --j) {
            const auto& edge = order[j];
            const auto& flow = residual[edge.child];
            residual[edge.parent].add(flow.hi);
            residual[edge.parent].add(flow.lo);
            direction[edge.child] = flow.value() * edge.resistance;
            energy[circuit[edge.child]] += flow.value() * direction[edge.child];
        }
        for (const auto& edge : order)
            direction[edge.child] += direction[edge.parent];
        return true;
    }

    // Cauchy-Schwarz along the path from the terminal to a prescribed rail.
    double bound(size_t i) const {
        return std::sqrt(path[i])*std::sqrt(energy[circuit[i]]);
    }

    // Tree-preconditioned steepest descent, one independent line search per
    // connected component. Further V-cycles must check the actual equations.
    void improve(const std::vector<NodeVariable*>& nodes) const {
        std::vector<double> norm(ground+1);
        for (const auto& link : links) {
            if (!link.g) break;
            const double v = direction[link.a] - direction[link.b];
            norm[circuit[link.a == ground ? link.b : link.a]] += link.g * v * v;
        }
        for (size_t i = 0; i < ground; ++i) {
            const auto k = circuit[i];
            if (norm[k] > 0) {
                const double value = nodes[i]->getValueDC() + (energy[k]/norm[k])*direction[i];
                if (!std::isfinite(value))
                    throw hmgExcept("convergence", "Invalid passive correction on finest grid");
                nodes[i]->setValueDC(value);
            }
        }
    }
};
}
