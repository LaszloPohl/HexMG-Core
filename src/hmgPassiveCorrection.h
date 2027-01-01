#pragma once
#include "hmgComponent.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <limits>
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
    std::vector<double> local;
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
        local.clear();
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
        if (!local.empty()) return local[i];
        return std::sqrt(path[i])*std::sqrt(energy[circuit[i]]);
    }

    // A weak link can join a sensitive probe to a large, distant source.
    // The global energy bound then transfers far too much uncertainty.
    // If |e_j| <= b_j, the physical conductance equation implies
    // |e_i| <= (|residual_i| + sum(g_ij*b_j))/sum(g_ij).
    // Both bounds remain valid, so retain their minimum. A fixed rail has
    // no error. This neither changes a potential nor relaxes a tolerance.
    void tighten() {
        std::vector<Sum> residual(ground+1), diagonal(ground+1), incoming(ground+1);
        for (const auto& link : links) {
            const double value = link.element->getCurrentDC(0);
            residual[link.a].add(value);
            residual[link.b].add(-value);
            diagonal[link.a].add(link.g);
            diagonal[link.b].add(link.g);
        }
        local.resize(ground+1);
        for (size_t i = 0; i < ground; ++i)
            local[i] = std::sqrt(path[i])*std::sqrt(energy[circuit[i]]);
        for (unsigned pass = 0; pass < 16; ++pass) {
            std::fill(incoming.begin(),incoming.end(),Sum{});
            for (const auto& link : links) {
                if (!link.g) break;
                incoming[link.a].add(link.g*local[link.b]);
                incoming[link.b].add(link.g*local[link.a]);
            }
            bool changed = false;
            for (size_t i = 0; i < ground; ++i) {
                const double g = diagonal[i].value();
                if (!(g>0.) || !std::isfinite(g)) continue;
                const double candidate = (std::abs(residual[i].value())+incoming[i].value())/g;
                const double safe = candidate*(1.+16.*std::numeric_limits<double>::epsilon());
                if (safe >= 0. && safe < local[i]) {
                    local[i] = safe;
                    changed = true;
                }
            }
            if (!changed) break;
        }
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
