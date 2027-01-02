#pragma once
#include "hmgOptimization.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <map>
#include <vector>

namespace nsHMG::convergence {

// A profile has one scale for all its samples. An average is a single
// signed (in AC, complex) observable. Apply abs only after averaging.
struct Reading {
    cplx signal{}, step{}, change{}, tail{};
    bool available = true;
    double fixedSignal = 0.; // zero potential relative to the field reference
};

struct MeasurementError {
    double scale = 0., correction = 0., storage = 0.;
    size_t seen = 0;
};

class Measurement {
    // Scale all weights in a series by the same power of two. This avoids
    // overflow of the weight sum without rounding each normalized ratio.
    struct Sum {
        double high = 0., low = 0.;
        void add(double x) {
            const double s = high + x;
            const double b = s - high;
            low += (high - (s-b)) + (x-b);
            high = s;
        }
        void product(double x, double w) {
            const double y = x*w;
            add(y);
            add(std::fma(x,w,-y));
        }
        double value() const { return high + low; }
    };
    struct Components {
        Sum real, imag;
        void add(ccplx& x, double weight) {
            real.product(x.real(),weight);
            imag.product(x.imag(),weight);
        }
        cplx value() const { return {real.value(),imag.value()}; }
    };
    struct Term {
        size_t ordinal;
        double weight;
        unsigned sample;
        double fixed;
    };
    const optimization::FieldProbe* target;
    std::vector<Term> terms;
    size_t sampleCount = 0;
    double maxWeight = 0.;
    int exponent = 0;

public:
    explicit Measurement(const optimization::FieldProbe& first) : target(&first) {}
    const optimization::FieldProbe& option() const { return *target; }
    size_t first() const { return terms.front().ordinal; }
    size_t size() const { return terms.size(); }

    size_t samples() const { return sampleCount ? sampleCount : terms.size(); }

    void add(size_t ordinal, double weight, unsigned sample = 0, double fixed = 0.) {
        maxWeight = std::max(maxWeight,weight);
        terms.push_back({ordinal,weight,sample,fixed});
    }
    void normalize() {
        if (option().aggregation == optimization::FieldAggregation::Sampled) {
            std::stable_sort(terms.begin(),terms.end(),[](const Term& a,const Term& b) {
                return a.sample < b.sample;
            });
            sampleCount = 0;
            for (size_t i = 0; i < terms.size();) {
                cuns sample = terms[i].sample;
                Sum sum;
                do {
                    sum.add(terms[i].weight);
                    sum.add(terms[i].fixed);
                    ++i;
                } while (i < terms.size() && terms[i].sample==sample);
                if (std::abs(sum.value()-1.)>1.e-10)
                    throw hmgExcept("convergence", "FIELD_SAMPLE weights must sum to one in %s", option().series.c_str());
                ++sampleCount;
            }
            return;
        }
        if (option().aggregation != optimization::FieldAggregation::Average) return;
        exponent = std::ilogb(maxWeight)+1+int(std::ceil(std::log2(double(terms.size()))));
        for (auto& t : terms) {
            const double scaled = std::scalbn(t.weight,-exponent);
            if (scaled<=0. || std::scalbn(scaled,exponent)!=t.weight)
                throw hmgExcept("convergence", "Incompatible FIELD_AVERAGE weights in %s", option().series.c_str());
            t.weight = scaled;
        }
    }

    template<class Read>
    MeasurementError evaluate(const Read& read) const {
        const bool mean = option().aggregation == optimization::FieldAggregation::Average;
        MeasurementError r;
        Components signal, step, change, tail;
        Sum weights;
        const bool sampled = option().aggregation == optimization::FieldAggregation::Sampled;
        for (size_t i = 0; i < terms.size(); ++i) {
            const Term& t = terms[i];
            const Reading x = read(t.ordinal);
            // The caller reports an incomplete HXIM instead of testing a
            // reconstructed profile with missing nodes. Keep counting the
            // available terms but never mix them with the next sample.
            if (!x.available) continue;
            if (r.seen!=i) {
                ++r.seen;
                continue;
            }
            ++r.seen;
            for (const auto& v : {x.signal,x.step,x.change,x.tail})
                if (!std::isfinite(std::abs(v)))
                    throw hmgExcept("convergence", "Non-finite measurement in FIELD");
            if (mean || sampled) {
                signal.add(x.signal,t.weight);
                if (t.fixed>0.) signal.real.product(x.fixedSignal,t.fixed);
                // Keep the unresolved part separate from the rounded state.
                signal.add(x.tail,t.weight);
                step.add(x.step,t.weight);
                change.add(x.change,t.weight);
                tail.add(x.tail,t.weight);
                weights.add(t.weight);
                if (sampled) {
                    weights.add(t.fixed);
                    if (i+1==terms.size() || t.sample!=terms[i+1].sample) {
                        // Interpolate each physical sample before comparing
                        // it to the common maximum along the profile.
                        const double w = weights.value();
                        r.scale = std::max(r.scale,std::abs(signal.value())/w);
                        r.correction = std::max({r.correction,std::abs(step.value())/w,std::abs(change.value())/w});
                        r.storage = std::max(r.storage,std::abs(tail.value())/w);
                        signal = {}; step = {}; change = {}; tail = {}; weights = {};
                    }
                }
            } else {
                r.scale = std::max(r.scale,std::abs(x.signal+x.tail));
                r.correction = std::max({r.correction,std::abs(x.step),std::abs(x.change)});
                r.storage = std::max(r.storage,std::abs(x.tail));
            }
        }
        if (mean && r.seen==terms.size()) {
            const double w = weights.value();
            r.scale = std::abs(signal.value())/w;
            r.correction = std::max(std::abs(step.value()),std::abs(change.value()))/w;
            r.storage = std::abs(tail.value())/w;
        }
        if (!std::isfinite(r.scale) || !std::isfinite(r.correction) || !std::isfinite(r.storage))
            throw hmgExcept("convergence", "Non-finite result of FIELD measurement");
        return r;
    }
};

// The caller resolves the names once. Each ordinal indexes exactly the
// same pair of nodes in the solver and in the output precision check.
template<class Bind>
std::vector<Measurement> bindMeasurements(unsigned circuit, const Bind& bind) {
    std::vector<Measurement> groups;
    std::map<std::string,size_t> named;
    size_t ordinal = 0;
    for (const auto& p : optimization::fieldProbes) {
        if (p.positive.circuitId != circuit) continue;
        const size_t j = p.series.empty() ? groups.size() :
            named.emplace(p.series,groups.size()).first->second;
        if (j==groups.size()) groups.emplace_back(p);
        auto& m = groups[j];
        bind(p,m.size() ? m.first() : ordinal);
        m.add(ordinal++,p.weight,p.sample,p.fixedWeight);
    }
    for (auto& m : groups) m.normalize();
    return groups;
}
}
