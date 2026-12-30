//***********************************************************************
// HexMG classes for the nodes of the circuits
// Creation date:  2023. 01. 24.
// Creator:        Pohl László
//***********************************************************************


//***********************************************************************
#ifndef HMG_CIRCUIT_NODE_HEADER
#define	HMG_CIRCUIT_NODE_HEADER
//***********************************************************************


//***********************************************************************
#include "hmgCommon.h"
#include "hmgException.h"
#include <atomic>
#include <memory>
#include <optional>
#include "hmgOptimization.h"
#include "hmgConvergenceMetric.h"
//***********************************************************************


//***********************************************************************
namespace nsHMG {
//***********************************************************************


//***********************************************************************
class ConcurrentValue {
//***********************************************************************
    cplx nonConcurrent;
    std::atomic<rvt> concurrentRe;
    std::atomic<rvt> concurrentIm;

    //***********************************************************************
    void fetch_add_core_concurrent(const cplx& value) noexcept {
    //***********************************************************************
        rvt tempRe{ concurrentRe.load(std::memory_order_relaxed) };
        rvt tempIm{ concurrentIm.load(std::memory_order_relaxed) };
        while (!concurrentRe.compare_exchange_strong(tempRe, tempRe + value.real(), std::memory_order_relaxed))
            ;
        while (!concurrentIm.compare_exchange_strong(tempIm, tempIm + value.imag(), std::memory_order_relaxed))
            ;
    }
    //***********************************************************************
    void fetch_add_core_nonconcurrent(const cplx& value) noexcept { nonConcurrent += value; }
    //***********************************************************************

    //***********************************************************************
    void fetch_add_core_concurrent(rvt value) noexcept {
    //***********************************************************************
        rvt temp{ concurrentRe.load(std::memory_order_relaxed) };
        while (!concurrentRe.compare_exchange_strong(temp, temp + value, std::memory_order_relaxed))
            ;
    }
    //***********************************************************************
    void fetch_add_core_nonconcurrent(rvt value) noexcept { nonConcurrent += value; }
    //***********************************************************************

public:
    //***********************************************************************
    explicit ConcurrentValue(cplx def = cplx0) noexcept : concurrentRe{ def.real() }, concurrentIm{ def.imag() }, nonConcurrent{ def } {}
    void store(const cplx& value, bool isConcurrent)noexcept { if (isConcurrent) { concurrentRe.store(value.real()); concurrentIm.store(value.imag()); } nonConcurrent = value; } // ! because of storeToNonConcurrent, nonConcurrent is always set (deleteD and deleteF)
    void store(rvt value, bool isConcurrent)noexcept { if (isConcurrent) concurrentRe.store(value); nonConcurrent = value; } // ! because of storeToNonConcurrent, nonConcurrent is always set (deleteD and deleteF)
    void storeToNonConcurrent(const cplx& value)noexcept { nonConcurrent = value; }
    void storeToNonConcurrent(rvt value)noexcept { nonConcurrent = value; }
    cplx loadCplx(bool isConcurrent)const noexcept { return isConcurrent ? cplx{ concurrentRe.load(), concurrentIm.load() } : nonConcurrent; }
    rvt loadRvt(bool isConcurrent)const noexcept { return isConcurrent ? concurrentRe.load() : nonConcurrent.real(); }
    cplx loadNonConcurrentCplx()const noexcept { return nonConcurrent; }
    rvt loadNonConcurrentRvt()const noexcept { return nonConcurrent.real(); }
    //const cplx& operator=(const cplx& value) = delete;
    //rvt operator=(rvt value) noexcept = delete;
    //***********************************************************************

    //***********************************************************************
    void fetch_add(const cplx& value, bool isConcurrent) noexcept {
    //***********************************************************************
        if(isConcurrent)
            fetch_add_core_concurrent(value);
        else 
            fetch_add_core_nonconcurrent(value);
    }

    //***********************************************************************
    void fetch_add(rvt value, bool isConcurrent) noexcept {
    //***********************************************************************
        if (isConcurrent)
            fetch_add_core_concurrent(value);
        else
            fetch_add_core_nonconcurrent(value);
    }

    //***********************************************************************
    void fetch_sub(const cplx& value, bool isConcurrent) noexcept { fetch_add(-value, isConcurrent); }
    void fetch_sub(rvt value, bool isConcurrent) noexcept { fetch_add(-value, isConcurrent); }
    //***********************************************************************
};


//***********************************************************************
struct NodeVariable {
//***********************************************************************
    //***********************************************************************
    struct Extension {
    //***********************************************************************
        // Variables that must retain their value after a DC-AC switch:
        cplx valueAC = cplx0;        // voltage/temperature/... of the node
        //***********************************************************************
        // Variables used alternately for DC and AC:
        rvt fieldTail = rvt0; // Low part of a FIELD iteration's accepted DC value.
        ConcurrentValue physicalMagnitude; // Reset only before physical current stamping.
        ConcurrentValue d;           // defect (current)
        cplx v = cplx0;              // error (voltage)
        cplx f = cplx0;              // multigrid defect
        ConcurrentValue yii;         // admitance for multigrid
        //***********************************************************************
    };
    //***********************************************************************
    std::optional<optimization::ConvergenceProfile> convergenceProfile;
    enum class ConvergenceRole { Potential, FlowConstraint, FlowMonitor };
    ConvergenceRole convergenceRole = ConvergenceRole::Potential;
    const NodeVariable* convergencePotential = nullptr;
    inline static rvt alpha = 1; // multiplicator for getValue
    //***********************************************************************
    // Variables that must retain their value after a DC-AC switch:
    rvt valueDC = rvt0;          // voltage/temperature/... of the node
    rvt stepStartDC = rvt0;      // starting value of a step in the time domain
    uns defaultValueIndex = unsMax;   // in Rails::V
    bool isConcurrent = true;
    bool isGnd = false;
    std::unique_ptr<Extension> extension;
    uns nid[4] = { 0 };
    //***********************************************************************
    // 
    //***********************************************************************
    NodeVariable() = default;
    void setId(uns id, uns parentId, uns parentParentId, uns parentParentParentId) noexcept {
        nid[0] = id; nid[1] = parentId; nid[2] = parentParentId; nid[3] = parentParentParentId;
    }
    void printNodeId()const noexcept {
        for (uns i = 3; i > 0; i--)
            if (nid[i] == 0)
                printf("X->");
            else if(nid[i]<2'000'000'000)
                printf("Component_%u->", nid[i] - 1);
            else
                printf("Controller_%u->", nid[i] - 1);
        printf("Node_%u-> ", nid[0]);
    }
    void extend() { if (!extension) extension = std::make_unique<Extension>(); }
    void reset() noexcept; // DC + AC
    void setIsConcurrent(bool is) noexcept { isConcurrent = is; }
    void setIsGnd(bool is) noexcept { isGnd = is; }
    void setDefaultValueIndex(uns dvi, bool isForced) noexcept { if (isForced || defaultValueIndex == unsMax) defaultValueIndex = dvi; }
    uns  getDefaultValueIndex() const noexcept { return defaultValueIndex; }
    rvt getValueDC()const noexcept { if (extension) return valueDC + extension->v.real() * alpha; else return valueDC; } // value + v*alpha
    rvt getValue0DC()const noexcept { return valueDC; }
    rvt getStepStartDC()const noexcept { return stepStartDC; }
    rvt getAcceptedValueDC()const noexcept { return valueDC; }
    void setValueAcceptedDC() noexcept { if (!extension) return; valueDC += extension->v.real() * alpha; extension->v = cplx0; } // accept the result of the current iteration with the current alpha
    void setValueAcceptedNoAlphaDC() noexcept {
        if (!extension) return;
        const rvt delta = extension->v.real();
        if (compensatedIteration) {
            // Error-free addition of the Newton step followed by a second
            // addition of its remainder to the low part of the old value.
            const auto tail = [](rvt x, rvt y, rvt sum) {
                const rvt b = sum-x;
                return (x-(sum-b))+(y-b);
            };
            const rvt high = valueDC + delta;
            const rvt low = extension->fieldTail + tail(valueDC,delta,high);
            valueDC = high + low;
            extension->fieldTail = tail(high,low,valueDC);
        } else valueDC += delta;
        extension->v = rvt0;
    }
    inline static bool compensatedIteration = false;
    rvt fieldTailDC() const noexcept {
        return extension && !isGnd ? extension->fieldTail : rvt0;
    }
    void setStepStartFromAcceptedDC() noexcept { stepStartDC = valueDC; }
    void setValueFromStepStartDC()noexcept { valueDC = stepStartDC; } // v is not cleared!
    void setValueFromStepStartAndClearVDC()noexcept { valueDC = stepStartDC; if (extension) extension->v = rvt0; }
    void setValueDC(rvt val)noexcept { valueDC = val; if (extension) extension->v = rvt0; }
    void setValue0DC(rvt val)noexcept { valueDC = val; }
    void incValue0DC(rvt val)noexcept { valueDC += val; }
    void setStepStartDC(rvt val)noexcept { stepStartDC = val; }
    void setDDC(rvt d_)noexcept { if (!isGnd) extension->d.store(d_, isConcurrent); }
    void setFDC(rvt f_)noexcept { extension->f = f_; }
    void setYiiDC(rvt y)noexcept { if (!isGnd) extension->yii.store(y, isConcurrent); }
    void setDNonConcurrentDC(rvt d_)noexcept { extension->d.storeToNonConcurrent(d_); }
    void setVDC(rvt v_)noexcept { extension->v = v_; }
    void incDDC(rvt d_)noexcept { if (!isGnd) extension->d.fetch_add(d_, isConcurrent); }
    void clearPhysicalMagnitude() noexcept {
        if(extension) extension->physicalMagnitude.store(rvt0,isConcurrent);
        convergenceRole=ConvergenceRole::Potential;
        convergencePotential=nullptr;
    }
    void addPhysicalCurrentDC(rvt current) noexcept {
        incDDC(current);
        if(optimization::relativeConvergence && !isGnd && extension)
            extension->physicalMagnitude.fetch_add(std::abs(current),isConcurrent);
    }
    void addPhysicalEquationDC(rvt residual, rvt magnitude, const NodeVariable* potential, ConvergenceRole role, bool replace=false) noexcept {
        if(replace) setDDC(residual); else incDDC(residual);
        if(optimization::relativeConvergence && !isGnd && extension) {
            convergenceRole=role; convergencePotential=potential;
            if(replace) extension->physicalMagnitude.store(magnitude,isConcurrent);
            else extension->physicalMagnitude.fetch_add(magnitude,isConcurrent);
        }
    }
    optimization::ConvergenceProfile effectiveConvergenceProfile() const {
        if(convergenceProfile) return *convergenceProfile;
        auto profile = convergencePotential && convergencePotential->convergenceProfile
            ? *convergencePotential->convergenceProfile : optimization::convergenceDefault;
        if(convergenceRole!=ConvergenceRole::Potential) {
            profile.reference=0;
            if(convergenceRole==ConvergenceRole::FlowConstraint) std::swap(profile.stateAbsolute,profile.balanceAbsolute);
            else profile.stateAbsolute=profile.balanceAbsolute;
        }
        return profile;
    }
    double relativeChangeError(double relative) const {
        const auto profile=effectiveConvergenceProfile();
        return convergence::normalized(getValueDC()-getAcceptedValueDC(),
            std::max(std::abs(getValueDC()-profile.reference),std::abs(getAcceptedValueDC()-profile.reference)),profile.stateAbsolute,relative);
    }
    double relativeBalanceError(double relative) const {
        const auto profile=effectiveConvergenceProfile();
        return convergence::normalized(getDDC(),extension->physicalMagnitude.loadRvt(isConcurrent),profile.balanceAbsolute,relative);
    }

    void incYiiDC(rvt y)noexcept { if (!isGnd) extension->yii.fetch_add(y, isConcurrent); }
    void deleteDDC()noexcept { if (!extension) return; if (!isGnd) extension->d.store(rvt0, isConcurrent); }
    void deleteYiiDC()noexcept { if (!isGnd) extension->yii.store(rvt0, isConcurrent); }
    void deleteFDC()noexcept { extension->f = rvt0; }
    void loadFtoDDC()noexcept { if (!isGnd) extension->d.store(extension->f, isConcurrent); }
    rvt getDDC()const noexcept { 
        return extension->d.loadRvt(isConcurrent); 
    }
    rvt getDNonConcurrentDC()const noexcept { return extension->d.loadNonConcurrentRvt(); }
    rvt getFDC()const noexcept { return extension->f.real(); }
    rvt getVDC()const noexcept { return extension->v.real(); }
    rvt getYiiDC()const noexcept { return extension->yii.loadRvt(isConcurrent); }
    //************************** AC functions *******************************
    void deleteDAC() { if (extension && !isGnd) extension->d.store(cplx0, isConcurrent); }
    void deleteYiiAC() { if (!isGnd) extension->yii.store(cplx0, isConcurrent); }
    void deleteFAC() { extension->f = cplx0; }
    void loadFtoDAC() { if (!isGnd) extension->d.store(extension->f, isConcurrent); }
    cplx getValueAC()const { return extension->valueAC + extension->v; }
    cplx getDAC()const noexcept { return extension->d.loadCplx(isConcurrent); }
    cplx getFAC()const noexcept { return extension->f; }
    cplx getDNonConcurrentAC()const noexcept { return extension->d.loadNonConcurrentCplx(); }
    cplx getVAC()const noexcept { return extension->v; }
    cplx getYiiAC()const noexcept { return extension->yii.loadCplx(isConcurrent); }
    // Only the physical AC evaluation collects magnitudes. Reduced
    // equations used in forward/back substitution are not physical branches.
    inline static bool collectBalanceAC = false;
    inline static bool compensateAC = false;
    void incDAC(ccplx& d_)noexcept {
        if (isGnd) return;
        extension->d.fetch_add(d_, isConcurrent);
        if (collectBalanceAC) extension->physicalMagnitude.fetch_add(std::abs(d_), isConcurrent);
    }
    void addEquationAC(ccplx& residual, ccplx& first, ccplx& second, bool replace = false) noexcept {
        if (isGnd) return;
        if (replace) extension->d.store(residual,isConcurrent);
        else extension->d.fetch_add(residual,isConcurrent);
        if (collectBalanceAC) {
            const double scale = std::abs(first) + std::abs(second);
            if (replace) extension->physicalMagnitude.store(scale,isConcurrent);
            else extension->physicalMagnitude.fetch_add(scale,isConcurrent);
        }
    }
    // A direct AC solve borrows the unused multigrid right hand side.
    // The calling scope preserves its previous contents.
    cplx fieldTailAC() const noexcept {
        return compensateAC && !isGnd && extension ? extension->f : cplx0;
    }
    static cplx sumTailAC(ccplx& x, ccplx& y, ccplx& sum) noexcept {
        const cplx b = sum-x;
        return (x-(sum-b))+(y-b);
    }
    cplx differenceAC(const NodeVariable& other) const noexcept {
        const cplx diff = getValueAC() - other.getValueAC();
        return compensateAC ? diff + (fieldTailAC() - other.fieldTailAC()) : diff;
    }
    void incYiiAC(ccplx& y)noexcept { if (!isGnd) extension->yii.fetch_add(y, isConcurrent); }
    void resetAC() noexcept { reset(); }
    void setValue0AC(ccplx& val)noexcept { extension->valueAC = val; }
    void incValue0AC(ccplx& val)noexcept { extension->valueAC += val; }
    cplx getValue0AC()const noexcept { return extension->valueAC; }
    void setValueAcceptedAC()noexcept {
        if (!extension) return;
        if (compensateAC && !isGnd) {
            const cplx high = extension->valueAC + extension->v;
            const cplx low = extension->f + sumTailAC(extension->valueAC,extension->v,high);
            extension->valueAC = high + low;
            extension->f = sumTailAC(high,low,extension->valueAC);
        } else extension->valueAC += extension->v;
        extension->v = cplx0;
    }
    void setDAC(const cplx& d_)noexcept { if (!isGnd) extension->d.store(d_, isConcurrent); }
    void setFAC(const cplx& f_)noexcept { extension->f = f_; }
    void setDNonConcurrentAC(const cplx& d_)noexcept { extension->d.storeToNonConcurrent(d_); }
    void setVAC(ccplx& v_)noexcept { extension->v = v_; }
    void setYiiAC(const cplx& y)noexcept { if (!isGnd) extension->yii.store(y, isConcurrent); }
    //***********************************************************************
    void printNode()const noexcept {
    //***********************************************************************
        std::cout << "ValueDC = " << valueDC << "     stepStartDC = " << stepStartDC << std::endl;
        std::cout << "v = " << extension->v << "     f = " << extension->f << "     yii = " << extension->yii.loadCplx(isConcurrent) << std::endl;
        std::cout << "d = " << extension->d.loadCplx(isConcurrent) << "     d.nonConcurrent = " << extension->d.loadNonConcurrentCplx() << "\n" << std::endl;
    }
};


//***********************************************************************
struct Param final {
//***********************************************************************
    NodeVariable* var = nullptr;
    rvt value = rvt0;
    rvt get()const noexcept { return var ? var->valueDC : value; }
};


//***********************************************************************
struct Rails {
//***********************************************************************

    //***********************************************************************
    class OneRail {
    //***********************************************************************
        friend struct Rails;
        rvt defaultNodeValue = rvt0;
    public:
        NodeVariable rail;
        explicit OneRail(uns defValueIndex) noexcept { rail.setDefaultValueIndex(defValueIndex, true); }
        rvt getDefaultNodeValue()const noexcept { return defaultNodeValue; }
    };

    //***********************************************************************
    inline static std::vector<std::unique_ptr<OneRail>> V;
    //***********************************************************************

    //***********************************************************************
    static void resize(uns newSize) {
    //***********************************************************************
        while (V.size() < newSize) {
            V.push_back(std::make_unique<OneRail>(uns(V.size())));
            V.back()->rail.extend();
        }
    }

    //***********************************************************************
    static void reset() {
    //***********************************************************************
        for (auto& v : V) {
            v->rail.reset();
            v->rail.setIsGnd(true);
        }
    }

    //***********************************************************************
    static void SetVoltage(uns nodeIndex, rvt value) {
    //***********************************************************************
        if (nodeIndex > 0)
            const_cast<rvt&>(V[nodeIndex]->defaultNodeValue) = value;
    }

};


//***********************************************************************
inline void NodeVariable::reset() noexcept {
//***********************************************************************
    if (extension) {
        if (!isGnd) extension->d.store(rvt0, isConcurrent);
        extension->v = cplx0;
        extension->f = cplx0;
        if (!isGnd) extension->yii.store(cplx0, isConcurrent);
        extension->valueAC = cplx0;
    }
    stepStartDC = valueDC = Rails::V[defaultValueIndex]->getDefaultNodeValue();
}


//***********************************************************************
}
//***********************************************************************


//***********************************************************************
#endif
//***********************************************************************
