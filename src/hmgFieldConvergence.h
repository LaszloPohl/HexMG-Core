#pragma once
#include "hmgCircuitNode.hpp"
#include "hmgFieldMeasurement.h"
#include <algorithm>
#include <cstdio>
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
    };
    struct Maximum {
        double scale = 0, change = 0, storage = 0;
        size_t count = 0;
    };
    std::vector<Member> members;
    std::vector<Probe> probes;
    std::vector<Measurement> measurements;
    std::vector<Maximum> maxima;
    const optimization::FieldProbe* worstMeasurement = nullptr;
    MeasurementError worstReading;
    double measurementLimit = 0.;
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
    bool hasMeasurements() const { return !measurements.empty(); }
    double fieldError = 0, probeError = 0, storedError = 0, correctionError = 0, fieldStorage = 0;
    template<class Resolve>
    void prepare(unsigned circuit, const std::vector<NodeVariable*>& nodes, const Resolve& resolve) {
        const auto index = [&](const optimization::FieldNode& item) {
            const auto node = resolve(item);
            const auto pos = std::lower_bound(nodes.begin(), nodes.end(), node, std::less<NodeVariable*>{});
            if (pos==nodes.end() || *pos!=node)
                throw hmgExcept("convergence", "Unsolved field node %s", item.node.c_str());
            return size_t(pos - nodes.begin());
        };
        prepareIndexed(circuit,nodes,index);
    }

    template<class Index>
    void prepareIndexed(unsigned circuit, const std::vector<NodeVariable*>& nodes, const Index& index) {
        std::map<std::string,size_t> groups{{"DEFAULT",0}};
        members.reserve(nodes.size());
        for (auto node : nodes) members.push_back({node,0,optimization::convergenceDefault.reference});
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
        measurements = bindMeasurements(circuit,[&](const optimization::FieldProbe& probe, size_t first) {
            const size_t a = index(probe.positive);
            const size_t b = probe.negative.node == "-" ? none : index(probe.negative);
            if (a == b || members[a].group == none || (b != none && members[a].group != members[b].group))
                throw hmgExcept("convergence", "Expected distinct solved potentials of one field in FIELD_PROBE");
            if (first < probes.size() && members[probes[first].positive].group!=members[a].group)
                throw hmgExcept("convergence", "Expected one field in measurement %s", probe.series.c_str());
            probes.push_back({a,b});
        });
    }

    // Separate units in the line search. A quiet row must not dominate a
    // Newton direction through its near-zero old branch sum. This changes
    // only the ranking of trial steps, never the physical stopping test.
    void scaleSearch(std::vector<std::pair<double,double>>& scales, bool initial = false) const {
        std::vector<double> peak(maxima.size());
        for (size_t i = 0; i < members.size(); ++i) {
            const auto& m = members[i];
            if (m.group != none && m.node->convergenceRole == NodeVariable::ConvergenceRole::Potential)
                peak[m.group] = std::max(peak[m.group],initial ?
                    m.node->extension->physicalMagnitude.loadRvt(m.node->isConcurrent) : scales[i].first);
        }
        for (size_t i = 0; i < members.size(); ++i) {
            const auto& m = members[i];
            if (m.group != none && m.node->convergenceRole == NodeVariable::ConvergenceRole::Potential)
                if (!initial || !scales[i].first) scales[i].first = peak[m.group];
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
        const auto bound = [&](size_t i) {
            const auto& probe = probes[i];
            const auto& member = members[probe.positive];
            const double b = probe.negative == none ? member.reference :
                members[probe.negative].node->getValueDC();
            const double signal = member.node->getValueDC() - b;
            const double limit = estimate.bound(probe.positive)
                + (probe.negative == none ? 0. : estimate.bound(probe.negative));
            // The terms are nonnegative bounds. Even opposite signal
            // directions cannot cancel uncertainty in a protected average.
            return Reading{signal,limit,{},{},true,-member.reference};
        };
        for (const auto& m : measurements) {
            const auto v = m.evaluate(bound);
            largest = std::max(largest,ratio(v.correction,v.scale,relative,m.option().absolute));
        }
        return largest;
    }

private:
    template<class Read>
    double measurementError(double relative, const Read& read) {
        worstMeasurement = nullptr;
        for (const auto& m : measurements) {
            const auto v = m.evaluate(read);
            const double absolute = m.option().absolute;
            storedError = std::max(storedError,ratio(v.storage,v.scale,relative,absolute));
            correctionError = std::max(correctionError,ratio(v.correction,v.scale,relative,absolute));
            const double error = ratio(v.correction+v.storage,v.scale,relative,absolute);
            if (!worstMeasurement || error > probeError) {
                worstMeasurement = &m.option();
                worstReading = v;
                worstReading.seen = m.samples();
                measurementLimit = std::max(absolute,relative*v.scale);
                probeError = error;
            }
        }
        return std::max(fieldError,probeError);
    }
public:
    void reportMeasurement() const {
        if (!worstMeasurement) return;
        const auto& item = *worstMeasurement;
        if (item.series.empty() && probeError <= 1.) return;
        std::printf("FIELD measurement %s %s %s samples=%zu scale=%.17g limit=%.17g correction=%.17g storage=%.17g\n",
            item.positive.circuit.c_str(),item.series.empty() ? item.positive.node.c_str() :
                item.aggregation==optimization::FieldAggregation::Average ? "average" : "profile",
            item.series.empty() ? item.negative.node.c_str() : item.series.c_str(),worstReading.seen,
            worstReading.scale,measurementLimit,worstReading.correction,worstReading.storage);
    }

    // Complex amplitudes are perturbations about the operating point. In
    // particular, a thermal field has no ambient offset in an AC solve.
    double measureAC(double relative) {
        const auto pending = [](const NodeVariable& node) {
            return node.fieldTailAC() + NodeVariable::sumTailAC(
                node.getValue0AC(),node.getVAC(),node.getValueAC());
        };
        std::fill(maxima.begin(),maxima.end(),Maximum{});
        fieldError = probeError = storedError = correctionError = fieldStorage = 0;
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
        return measurementError(relative,[&](size_t i) {
            const auto& probe = probes[i];
            const auto& a = *members[probe.positive].node;
            const auto* b = probe.negative == none ? nullptr : members[probe.negative].node;
            if (a.convergenceRole != NodeVariable::ConvergenceRole::Potential ||
                (b && b->convergenceRole != NodeVariable::ConvergenceRole::Potential))
                throw hmgExcept("convergence","FIELD_PROBE cannot target an auxiliary current");
            const cplx tail = pending(a) - (b ? pending(*b) : cplx0);
            const cplx signal = a.getValueAC() - (b ? b->getValueAC() : cplx0);
            const cplx step = a.getVAC() - (b ? b->getVAC() : cplx0);
            return Reading{signal,step,cplx0,tail};
        });
    }

    // Scale of the preceding full V-cycle. Use a shared scale only if
    // every unknown belongs to the same physical field. A mixed circuit
    // must not use a temperature maximum to correct a small voltage.
    double refinementScale() const {
        for (const auto& m : maxima)
            if (m.count == members.size() && std::isfinite(m.scale) && m.change <= 1.e-6*m.scale)
                return m.scale;
        return 0.;
    }

    // On the finest MG level compare the two ends of a whole V-cycle.
    // Also inspect the remaining diagonal correction in physical units.
    // This is a local check, not an inverse-Jacobian error bound.
    double measure(double relative, const std::vector<rvt>* previous = nullptr, bool refined = false) {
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
            const double remainder = previous && !refined ? 0. : pendingTail(node);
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
        return measurementError(relative,[&](size_t i) {
            const auto& probe = probes[i];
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
            const double remainder = previous && !refined ? 0. : pendingTail(a) - (b ? pendingTail(*b) : 0.);
            return Reading{after,step,after-before,remainder,true,-member.reference};
        });
    }
};
}
