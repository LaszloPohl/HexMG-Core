#pragma once
#include "hmgCircuitNode.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <vector>

namespace nsHMG::convergence {

// A field is local to one full circuit. Nodes of different physical
// dimensions must be placed in different groups. AUX has balance only.
class FieldCheck {
    struct Member {
        const NodeVariable* node;
        size_t group;
        double reference;
    };
    struct Probe {
        size_t positive, negative;
        double absolute;
    };
    struct Maximum {
        double scale = 0, change = 0, storage = 0;
        size_t count = 0;
    };
    std::vector<Member> members;
    std::vector<Probe> probes;
    std::vector<Maximum> maxima;
    static constexpr size_t none = std::numeric_limits<size_t>::max();

    static double ratio(double error, double signal, double relative, double absolute = 0) {
        const double target = std::max(relative * std::abs(signal), absolute);
        if (!std::isfinite(error) || !std::isfinite(signal) || !std::isfinite(target))
            throw hmgExcept("convergence", "Non-finite field correction or target");
        if (target > 0) return error / target;
        if (signal == 0 && error == 0) return 0;
        return std::numeric_limits<double>::infinity();
    }
    static double correction(const NodeVariable& node) {
        // Retain a Newton correction even if adding it is rounded away.
        const double step = node.getVDC() * NodeVariable::alpha;
        if (!std::isfinite(step) || !std::isfinite(node.getValueDC()) || !std::isfinite(node.getAcceptedValueDC()))
            throw hmgExcept("convergence", "Invalid field value or correction");
        return step;
    }
    static double pendingTail(const NodeVariable& node) {
        const double a = node.getAcceptedValueDC();
        const double sum = node.getValueDC();
        const double b = sum - a;
        return node.fieldTailDC() + ((a - (sum - b)) + (correction(node) - b));
    }
public:
    double fieldError = 0, probeError = 0, storedError = 0, correctionError = 0, fieldStorage = 0;
    template<class Resolve>
    void prepare(unsigned circuit, const std::vector<NodeVariable*>& nodes, const Resolve& resolve) {
        std::map<std::string,size_t> groups{{"DEFAULT",0}};
        members.reserve(nodes.size());
        for (auto node : nodes) members.push_back({node,0,optimization::convergenceDefault.reference});
        const auto index = [&](const optimization::FieldNode& item) {
            const auto node = resolve(item);
            return size_t(std::lower_bound(nodes.begin(), nodes.end(), node, std::less<NodeVariable*>{}) - nodes.begin());
        };
        std::vector<bool> used(nodes.size());
        for (const auto& option : optimization::fieldNodes) {
            if (option.circuitId != circuit) continue;
            const size_t i = index(option);
            if (used[i]) throw hmgExcept("convergence", "Repeated field node %s", option.node.c_str());
            used[i] = true;
            members[i].reference = option.reference;
            members[i].group = option.group == "AUX" ? none :
                groups.emplace(option.group,groups.size()).first->second;
        }
        maxima.resize(groups.size());
        for (const auto& probe : optimization::fieldProbes) {
            if (probe.positive.circuitId != circuit) continue;
            const size_t a = index(probe.positive);
            const size_t b = probe.negative.node == "-" ? none : index(probe.negative);
            if (a == b || members[a].group == none || (b != none && members[a].group != members[b].group))
                throw hmgExcept("convergence", "Expected distinct solved potentials of one field in FIELD_PROBE");
            probes.push_back({a,b,probe.absolute});
        }
    }

    // A bound on each potential can also be used for a protected difference.
    template<class Estimate>
    double checkBounds(double relative, const Estimate& estimate) const {
        double largest = 0;
        for (size_t i = 0; i < members.size(); ++i) {
            const size_t group = members[i].group;
            if (group != none)
                largest = std::max(largest,ratio(estimate.bound(i),maxima[group].scale,relative));
        }
        for (const auto& probe : probes) {
            const auto& member = members[probe.positive];
            const double b = probe.negative == none ? member.reference :
                members[probe.negative].node->getValueDC();
            const double signal = member.node->getValueDC() - b;
            const double limit = estimate.bound(probe.positive)
                + (probe.negative == none ? 0. : estimate.bound(probe.negative));
            largest = std::max(largest,ratio(limit,signal,relative,probe.absolute));
        }
        return largest;
    }

    // Complex amplitudes are perturbations about the operating point. In
    // particular, a thermal field has no ambient offset in an AC solve.
    double measureAC(double relative) {
        const auto pending = [](const NodeVariable& node) {
            return node.fieldTailAC() + NodeVariable::sumTailAC(
                node.getValue0AC(),node.getVAC(),node.getValueAC());
        };
        std::fill(maxima.begin(),maxima.end(),Maximum{});
        fieldError = probeError = storedError = fieldStorage = 0;
        bool active = false;
        for (const auto& member : members) {
            const auto& node = *member.node;
            if (!std::isfinite(std::abs(node.getValueAC())) || !std::isfinite(std::abs(node.getVAC())))
                throw hmgExcept("convergence", "Non-finite AC value or correction");
            if (member.group == none || node.convergenceRole != NodeVariable::ConvergenceRole::Potential) continue;
            active = true;
            auto& m = maxima[member.group];
            ++m.count;
            const cplx tail = pending(node);
            m.scale = std::max(m.scale,std::abs(node.getValueAC()+tail));
            m.change = std::max(m.change,std::abs(node.getVAC()));
            m.storage = std::max(m.storage,std::abs(tail));
        }
        if (!active) throw hmgExcept("convergence","No solved physical potential in AC FIELD mode");
        for (const auto& m : maxima) if (m.count) {
            fieldError = std::max(fieldError,ratio(m.change+m.storage,m.scale,relative));
            fieldStorage = std::max(fieldStorage,ratio(m.storage,m.scale,relative));
        }
        for (const auto& probe : probes) {
            const auto& a = *members[probe.positive].node;
            const auto* b = probe.negative == none ? nullptr : members[probe.negative].node;
            if (a.convergenceRole != NodeVariable::ConvergenceRole::Potential ||
                (b && b->convergenceRole != NodeVariable::ConvergenceRole::Potential))
                throw hmgExcept("convergence","FIELD_PROBE cannot target an auxiliary current");
            const cplx tail = pending(a) - (b ? pending(*b) : cplx0);
            const cplx signal = (a.getValueAC() - (b ? b->getValueAC() : cplx0)) + tail;
            const cplx step = a.getVAC() - (b ? b->getVAC() : cplx0);
            const double scale = std::abs(signal);
            probeError = std::max(probeError,ratio(std::abs(step)+std::abs(tail),scale,relative,probe.absolute));
            storedError = std::max(storedError,ratio(std::abs(tail),scale,relative,probe.absolute));
        }
        return std::max(fieldError,probeError);
    }

    // On the finest MG level compare the two ends of a whole V-cycle.
    // Also inspect the remaining diagonal correction in physical units.
    // This is a local check, not an inverse-Jacobian error bound.
    double measure(double relative, const std::vector<rvt>* previous = nullptr) {
        if (previous && previous->size() != members.size())
            throw hmgExcept("convergence", "Mismatched multigrid field snapshot");
        const auto beforeValue = [&](size_t i) {
            return previous ? (*previous)[i] : members[i].node->getAcceptedValueDC();
        };
        const auto update = [&](const NodeVariable& node) {
            if (!previous) return correction(node);
            const double diagonal = node.getYiiDC();
            const double defect = node.getDDC();
            if (!std::isfinite(diagonal) || !std::isfinite(defect))
                throw hmgExcept("convergence", "Non-finite fine-grid residual");
            if (diagonal == 0) {
                if (defect != 0) throw hmgExcept("convergence", "Nonzero fine-grid residual on a zero diagonal");
                return 0.;
            }
            return defect / diagonal;
        };
        std::fill(maxima.begin(), maxima.end(), Maximum{});
        fieldError = probeError = storedError = correctionError = fieldStorage = 0;
        bool active = false;
        for (size_t i = 0; i < members.size(); ++i) {
            const auto& member = members[i];
            const auto& node = *member.node;
            const double step = update(node);
            if (member.group == none || node.convergenceRole != NodeVariable::ConvergenceRole::Potential) continue;
            auto& m = maxima[member.group];
            active = true;
            ++m.count;
            const double signal = node.getValueDC() - member.reference;
            const double change = node.getValueDC() - beforeValue(i);
            const double remainder = previous ? 0. : pendingTail(node);
            m.scale = std::max(m.scale, std::abs(signal + remainder));
            m.change = std::max({m.change, std::abs(step), std::abs(change)});
            m.storage = std::max(m.storage, std::abs(remainder));
        }
        if (!active) throw hmgExcept("convergence", "No solved physical potential in FIELD mode");
        for (const auto& m : maxima) if (m.count) {
            fieldStorage = std::max(fieldStorage, ratio(m.storage, m.scale, relative));
            correctionError = std::max(correctionError, ratio(m.change, m.scale, relative));
            fieldError = std::max(fieldError, ratio(m.change + m.storage, m.scale, relative));
        }
        for (const auto& probe : probes) {
            const auto& member = members[probe.positive];
            const auto& a = *member.node;
            const auto* b = probe.negative == none ? nullptr : members[probe.negative].node;
            if (a.convergenceRole != NodeVariable::ConvergenceRole::Potential ||
                (b && b->convergenceRole != NodeVariable::ConvergenceRole::Potential))
                throw hmgExcept("convergence", "FIELD_PROBE cannot target an auxiliary current");
            const double before = beforeValue(probe.positive) - (b ? beforeValue(probe.negative) : member.reference);
            const double after = a.getValueDC() - (b ? b->getValueDC() : member.reference);
            const double step = update(a) - (b ? update(*b) : 0.);
            // A small difference between two large numbers may be impossible
            // to resolve even when their individual corrections are tiny.
            const double remainder = previous ? 0. : pendingTail(a) - (b ? pendingTail(*b) : 0.);
            const double signal = after + remainder;
            const double error = std::max(std::abs(step), std::abs(after - before));
            storedError = std::max(storedError, ratio(std::abs(remainder), signal, relative, probe.absolute));
            correctionError = std::max(correctionError, ratio(error, signal, relative, probe.absolute));
            probeError = std::max(probeError, ratio(error + std::abs(remainder), signal, relative, probe.absolute));
        }
        return std::max(fieldError, probeError);
    }
};
}
