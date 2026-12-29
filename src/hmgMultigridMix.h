#pragma once
#include "hmgCircuitNode.hpp"
#include <vector>
#include <array>
#include <cstdio>
#include <cmath>

namespace nsHMG {

// Form a trial state from recent V-cycle outputs by least squares on
// unpreconditioned defects, normalized by the local diagonal. Verify the
// resulting nonlinear equations before allowing this state into a new cycle.
class MultigridMix {
    struct Frame { std::vector<double> state, defect; };
    static constexpr unsigned depth = 3;
    std::array<Frame,depth+1> frames;
    unsigned current = 0, count = 0;
    unsigned trials = 0, accepted = 0;
public:
    template<class Evaluate>
    void propose(const std::vector<NodeVariable*>& nodes, const Evaluate& evaluate) {
        const auto n = nodes.size();
        auto& next = frames[current];
        next.state.resize(n);
        next.defect.resize(n);
        double initial = 0., largest = 0.;
        for (size_t i = 0; i < n; ++i) {
            const auto& node = *nodes[i];
            const double diagonal = node.getYiiDC();
            if (!diagonal || !std::isfinite(diagonal)) { count=0; return; }
            next.state[i] = node.getValueDC();
            next.defect[i] = node.getDDC()/diagonal;
            initial += next.defect[i]*next.defect[i];
            largest = (std::max)(largest,node.relativeBalanceError(optimization::fieldBalanceRelative));
        }
        const unsigned m = count;
        const unsigned index = current;
        count = (std::min)(count+1,depth);
        current = (current+1) % (depth+1);
        if (!m || !(initial>0) || !std::isfinite(initial) || largest<=1.) return;
        const auto prior = [&](unsigned j)->const Frame& {
            return frames[(index+depth-j) % (depth+1)];
        };

        // Small regularized Gram system with normalized columns.
        double gram[depth][depth]{}, rhs[depth]{}, scale[depth]{};
        for (size_t i = 0; i < n; ++i) {
            double diff[depth]{};
            for (unsigned j = 0; j < m; ++j) {
                diff[j] = prior(j).defect[i] - next.defect[i];
                rhs[j] -= diff[j]*next.defect[i];
                for (unsigned k = 0; k <= j; ++k)
                    gram[j][k] += diff[j]*diff[k];
            }
        }
        for (unsigned j = 0; j < m; ++j) {
            if (!(gram[j][j]>0.)) return;
            scale[j] = std::sqrt(gram[j][j]);
            rhs[j] /= scale[j];
            for (unsigned k = 0; k <= j; ++k) {
                double d = gram[j][k]/scale[j]/scale[k];
                for (unsigned l = 0; l < k; ++l) d -= gram[j][l]*gram[k][l];
                if (j==k) {
                    if (!(d>1.e-10)) return;
                    gram[j][k] = std::sqrt(d+1.e-10);
                } else {
                    gram[j][k] = d/gram[k][k];
                    rhs[j] -= gram[j][k]*rhs[k];
                }
            }
            rhs[j] /= gram[j][j];
        }
        double gain = 0.;
        for (unsigned j = 0; j < m; ++j) gain += rhs[j]*rhs[j];
        if (gain < .1*initial) return;
        for (unsigned j = m; j-- > 0;) {
            for (unsigned k = j+1; k < m; ++k) rhs[j] -= gram[k][j]*rhs[k];
            rhs[j] /= gram[j][j];
        }
        for (unsigned j = 0; j < m; ++j) {
            rhs[j] /= scale[j];
            if (!std::isfinite(rhs[j]) || std::abs(rhs[j])>3.) return;
        }
        ++trials;
        bool valid = true;
        for (size_t i = 0; i < n; ++i) {
            double v = next.state[i];
            for (unsigned j = 0; j < m; ++j)
                v += rhs[j]*(prior(j).state[i]-next.state[i]);
            if (!std::isfinite(v)) { valid = false; break; }
            nodes[i]->setValueDC(v);
        }
        if (valid) valid = evaluate(true);
        double trial = 0., balance = 0.;
        for (auto* node : nodes) {
            if (!valid || !std::isfinite(node->getDDC()) ||
                !std::isfinite(node->getYiiDC()) || !node->getYiiDC() ||
                !std::isfinite(node->extension->physicalMagnitude.loadRvt(node->isConcurrent))) {
                valid = false;
                break;
            }
            const double d = node->getDDC()/node->getYiiDC();
            trial += d*d;
            balance = (std::max)(balance,node->relativeBalanceError(optimization::fieldBalanceRelative));
        }
        if (valid && trial < initial && balance < largest) {
            ++accepted;
        } else {
            for (size_t i = 0; i < n; ++i) nodes[i]->setValueDC(next.state[i]);
            evaluate(false);
        }
    }

    void report() const {
        std::printf("Multigrid mix: %u accepted of %u trials\n",accepted,trials);
    }
};
}
