//***********************************************************************
// HexMG function (expression) classes
// Creation date:  2023. 03. 02.
// Creator:        Pohl László
//***********************************************************************


//***********************************************************************
#ifndef HMG_FUNCTION_HEADER
#define	HMG_FUNCTION_HEADER
//***********************************************************************


//***********************************************************************
#include <cmath>
#include <algorithm>
#include "hmgCommon.h"
#include "hmgException.h"
#include "hmgFunctionGuard.h"
//***********************************************************************


//***********************************************************************
namespace nsHMG {
//***********************************************************************


//***********************************************************************
class ComponentAndControllerBase;
class HmgFunction;
//***********************************************************************


//***********************************************************************
enum ParameterType { ptParam, ptLocalVar, ptPrev }; // prev: index field of the previous function (or the owner function, if no previous)
//***********************************************************************


//***********************************************************************
struct ParameterIdentifier{
//***********************************************************************
    ParameterType parType = ptParam;
    uns parIndex = 0;
};


//***********************************************************************
struct LineDescription {
//***********************************************************************
    //***********************************************************************
    enum CompParPassingMethodType { cppmtNullptr, cppmtOne, cppmtNeighbours, cppmtGeneral };
    //***********************************************************************

    //***********************************************************************
    struct ComponentParams {
    //***********************************************************************
        CompParPassingMethodType compParPassing = cppmtNullptr;
        std::vector<uns> pars;
        //***********************************************************************
        void push_back(uns value) {
        //***********************************************************************
            pars.push_back(value);
            if (value == unsMax) { // unsMax means VG => nullpointer should be passed
                compParPassing = cppmtGeneral;
            }
            if (compParPassing != cppmtGeneral) {
                if (pars.size() == 1) 
                    compParPassing = cppmtOne;
                else 
                    compParPassing = pars[pars.size() - 2] + 1 == pars[pars.size() - 1] ? cppmtNeighbours : cppmtGeneral;
            }
            if (compParPassing == cppmtGeneral && pars.size() > maxComponentPar)
                throw hmgExcept("LineDescription::ComponentParams::push_back", "too much component parameter to a function (>%u)", maxComponentPar);
        }
        //***********************************************************************
        void clear() {
        //***********************************************************************
            pars.clear();
            compParPassing = cppmtNullptr;
        }
    };
    //***********************************************************************
    const HmgFunction* pFunction = nullptr;
    rvt value = rvt0;
    ComponentParams componentParams;
    std::vector<ParameterIdentifier> parameters;    // parameters[0] is the return
    std::vector<rvt> moreValues;                    // _PWL uses
    int jumpValue = 0;
    SimpleInterfaceNodeID xSrc;
    //***********************************************************************
};


//***********************************************************************
class HmgFunction {
//***********************************************************************
protected:
    uns nComponentParam = 0;
    uns nParam = 0;
    uns nIndexField = 0;    // in most built in function nIndexField = nParam + 2 (ret and workfield index)
    uns nWorkingField = 0;  // only custom functions need workfield, built in functions can use C++ variables
    uns nSpecialParam = 0;  // value, jump label (only information, not used for any purpose)
    struct AnalyticDerivative {
        const HmgFunction* function=nullptr;
        std::vector<uns> index;
        // Numerical execution is serial. Evaluation never calls devive:
        // this private, preallocated scratch cannot alter the physical state.
        mutable std::vector<rvt> work;
    };
    std::vector<AnalyticDerivative> analyticDerivatives;
public:
    //***********************************************************************
    HmgFunction(uns nComponentParam_, uns nParam_, uns nIndexField_, uns nWorkingField_, uns nSpecialParam_) 
        : nComponentParam{ nComponentParam_ }, nParam{ nParam_ }, nIndexField{ nIndexField_ }, nWorkingField{ nWorkingField_ }, nSpecialParam{ nSpecialParam_ } {}
    virtual ~HmgFunction() = default;
    //***********************************************************************
    virtual int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept = 0;
    // owner is Component_Function_Controlled_I_with_const_G or Controller
    // return: true if the caller function must be exit (ifr instruction), false: every other cases
    //***********************************************************************
    struct TerminalDrop {
        uns first = 0, second = 0;
        rvt low = 0.;
    };
    virtual int evaluateWithDifference(cuns* index, rvt* work, ComponentAndControllerBase* owner,
        ComponentAndControllerBase** params, uns, uns, rvt) const noexcept {
        return evaluate(index, work, owner, LineDescription(), params);
    }
    inline static bool refineDerivativeAC = false;
    rvt devive(cuns* index, crvt* cworkField, [[maybe_unused]] ComponentAndControllerBase* owner, cuns variableIndex, [[maybe_unused]] const LineDescription& line,
        [[maybe_unused]] ComponentAndControllerBase** pComponentParams,
        cuns* moreIndices = nullptr, uns nMore = 0, const TerminalDrop* drop = nullptr)const noexcept {
    //***********************************************************************
        // A supplied derivative is a partial with respect to one argument.
        // Sum all partials if any one of these arguments has an analytic rule.
        if (nMore && !analyticDerivatives.empty()) {
            const auto analytic = [&](uns p) {
                return p >= 2 && p - 2 < analyticDerivatives.size() && analyticDerivatives[p - 2].function;
            };
            if (analytic(variableIndex) || std::any_of(moreIndices, moreIndices + nMore, analytic)) {
                rvt sum = devive(index, cworkField, owner, variableIndex, line, pComponentParams, nullptr, 0, drop);
                for (uns i = 0; i < nMore; i++)
                    sum += devive(index, cworkField, owner, moreIndices[i], line, pComponentParams, nullptr, 0, drop);
                return sum;
            }
        }
        if(variableIndex>=2&&variableIndex-2<analyticDerivatives.size()) {
            const auto& derivative=analyticDerivatives[variableIndex-2];
            if(derivative.function) {
                std::fill(derivative.work.begin(),derivative.work.end(),rvt0);
                derivative.work[0]=std::numeric_limits<rvt>::quiet_NaN();
                for(uns p=0;p<nParam;++p)derivative.work[1+p]=cworkField[index[2+p]];
                function_guard::DerivativeScope derivativeScope;
                derivative.function->evaluate(derivative.index.data(),derivative.work.data(),owner,line,pComponentParams);
                const rvt result=derivative.work[0];
                if(!std::isfinite(result))
                    function_guard::record(nullptr,owner,cworkField[index[variableIndex]],result,"nonfinite FUNCTION_DERIVATIVE result");
                return result;
            }
        }
        rvt* workField = const_cast<rvt*>(cworkField); // changes and restores so no change
        crvt value = workField[index[0]];
        crvt var = workField[index[variableIndex]];
        crvt dx = abs(var) * rvt(1.0e-9) + 1.0e-10;
        //crvt dx = abs(var) * rvt(1.0e-9) + 1.0e-5;
        //crvt dx = (abs(value) + abs(var)) * rvt(1.0e-9) + 1.0e-20;
        // All these arguments have the same original node value. Move them
        // together even at a kink, e.g. abs(X0-X0) is identically zero.
        workField[index[variableIndex]] += dx;
        for (uns i = 0; i < nMore; i++)
            workField[index[moreIndices[i]]] = var + dx;
        function_guard::DerivativeScope derivativeScope;
        // The accepted value includes the low part of the terminal
        // difference. Omission from a perturbed value adds low / dx to
        // even an unrelated thermal derivative of an electrical current.
        const auto evaluateSample = [&] {
            if (drop && drop->low != 0.)
                evaluateWithDifference(index, workField, owner, pComponentParams, drop->first, drop->second, drop->low);
            else
                evaluate(index, workField, owner, line, pComponentParams);
        };
        evaluateSample();
        const rvt actual = drop ? (var + dx) - var : dx;
        rvt ret1 = (workField[index[0]] - value) / (actual > 0. ? actual : dx);
        if (refineDerivativeAC && std::isfinite(ret1)) {
            // Keep the right-hand convention, also at a corner. A larger
            // forward difference reduces cancellation. Extrapolate only
            // while successive slopes are consistent with a smooth branch.
            rvt h = (var + dx) - var;
            if (h > 0) ret1 = (workField[index[0]] - value) / h;
            rvt slope = ret1;
            const rvt eps = 16 * std::numeric_limits<rvt>::epsilon();
            for (rvt factor : {16.,256.,4096.}) {
                const rvt sample = var + factor * dx;
                const rvt step = sample - var;
                if (!std::isfinite(sample) || !(step > h && h > 0) ||
                    (var < 0 && sample >= 0)) break;
                workField[index[variableIndex]] = sample;
                for (uns i = 0; i < nMore; ++i) workField[index[moreIndices[i]]] = sample;
                workField[index[0]] = value;
                evaluateSample();
                const rvt other = (workField[index[0]]-value)/step;
                const rvt roundoff = eps*(std::abs(value)+std::abs(workField[index[0]]))/h;
                if (!std::isfinite(other) || std::abs(other-slope) >
                    roundoff + 1.e-3*std::max(std::abs(slope),std::abs(other))) break;
                const rvt candidate = slope + (slope-other)*(h/(step-h));
                if (!std::isfinite(candidate)) break;
                ret1 = candidate;
                slope = other;
                h = step;
            }
        }
        //workField[index[0]] = value;
        //workField[index[variableIndex]] = var;
        //workField[index[variableIndex]] -= dx;
        //evaluate(index, workField, owner, line, pComponentParams);
        //crvt ret2 = (workField[index[0]] - value) / dx;
        // restoring the workfield
        workField[index[0]] = value;
        workField[index[variableIndex]] = var;
        for (uns i = 0; i < nMore; i++)
            workField[index[moreIndices[i]]] = var;
        //return (ret1 - ret2) * 0.5;
        if(function_guard::enabled&&!std::isfinite(ret1))
            function_guard::record(nullptr,owner,var,ret1,"nonfinite numerical derivative");
        return ret1;
    }
    void setAnalyticDerivative(uns parameter,const HmgFunction& function) {
        if(parameter>=nParam||nParam!=function.nParam||nComponentParam!=function.nComponentParam)
            throw hmgExcept("FUNCTION_DERIVATIVE","Invalid derivative signature");
        if(analyticDerivatives.empty())analyticDerivatives.resize(nParam);
        auto& derivative=analyticDerivatives[parameter];
        derivative.function=&function;
        derivative.index.resize(function.nIndexField);
        derivative.work.resize(1+nParam+function.nWorkingField);
        derivative.index[0]=0;derivative.index[1]=1+nParam;
        for(uns p=0;p<nParam;++p)derivative.index[2+p]=1+p;
        function.fillIndexField(derivative.index.data());
    }
    uns getN_ComponentParam()const noexcept { return nComponentParam; }
    uns getN_Param()const noexcept { return nParam; }
    uns getN_IndexField()const noexcept { return nIndexField; }
    uns getN_WorkingField()const noexcept { return nWorkingField; }
    uns getN_SpecialParam()const noexcept { return nSpecialParam; }
    virtual void fillIndexField([[maybe_unused]] uns* indexField)const noexcept {};
};


//***********************************************************************
class HgmFunctionStorage {
//***********************************************************************
    HgmFunctionStorage();
public:
    HgmFunctionStorage(const HgmFunctionStorage&) = delete;
    HgmFunctionStorage& operator=(const HgmFunctionStorage&) = delete;
    inline static std::vector<std::unique_ptr<HmgFunction>> builtInFunctions;
    //***********************************************************************
    static HgmFunctionStorage& getInstance() { // singleton
    //***********************************************************************
        static HgmFunctionStorage instance;
        return instance;
    }

};


//----------------------------------------------------------------------------


//***********************************************************************
class HmgBuiltInFunction_CONST final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CONST() : HmgFunction{ 0, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_C_PI final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_PI() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = hmgPi;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_PRINT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_PRINT() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        printf("> %g ", workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_PRINTLN final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_PRINTLN() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        printf("> %g <\n", workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_NOP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_NOP() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_C_2PI final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_2PI() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = 2 * hmgPi;
        return 0;
    }
};



//***********************************************************************
class HmgBuiltInFunction_C_PI2 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_PI2() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = 0.5 * hmgPi;
        return 0;
    }
};



//***********************************************************************
class HmgBuiltInFunction_C_E final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_E() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = hmgE;
        return 0;
    }
};



//***********************************************************************
class HmgBuiltInFunction_C_T0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_T0() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = hmgT0;
        return 0;
    }
};



//***********************************************************************
class HmgBuiltInFunction_C_K final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_K() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = hmgK;
        return 0;
    }
};



//***********************************************************************
class HmgBuiltInFunction_C_Q final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_Q() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = hmgQ;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_C_CI final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_C_CI() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = curretIterN;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ADD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ADD() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] + workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SUB final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SUB() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] - workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_MUL final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_MUL() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] * workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_DIV final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_DIV() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] / workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_IDIV final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_IDIV() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = trunc(workField[index[2]] / workField[index[3]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_MOD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_MOD() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] - trunc(workField[index[2]] / workField[index[3]]) * workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TRUNC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TRUNC() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = trunc(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ROUND final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ROUND() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = round(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEIL final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEIL() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = ceil(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_FLOOR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_FLOOR() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = floor(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ADDC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ADDC() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] + line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SUBC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SUBC() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] - line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_MULC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_MULC() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] * line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_DIVC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_DIVC() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] / line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_IDIVC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_IDIVC() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = trunc(workField[index[2]] / line.value);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_MODC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_MODC() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] - trunc(workField[index[2]] / line.value) * line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CADD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CADD() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = line.value + workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSUB final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSUB() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = line.value - workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CMUL final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CMUL() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = line.value * workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CDIV final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CDIV() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = line.value / workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CIDIV final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CIDIV() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = trunc(line.value / workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CMOD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CMOD() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = line.value - trunc(line.value / workField[index[2]]) * workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_NEG final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_NEG() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = -workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_INV final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_INV() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = rvt1 / workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SQRT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SQRT() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = sqrt(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_POW final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_POW() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = realPower(workField[index[2]], workField[index[3]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_POWC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_POWC() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = realPower(workField[index[2]], line.value);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CPOW final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CPOW() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = realPower(line.value, workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SIGN final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SIGN() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        rvt x = workField[index[2]];
        workField[index[0]] = x < 0.0 ? -1.0 : (x == 0.0 ? 0.0 : 1.0);
        return 0;
    }
};


//***********************************************************************
inline constexpr rvt HMG_MAX_EXP = 200.0;
//***********************************************************************


//***********************************************************************
class HmgBuiltInFunction_EXP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_EXP() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        rvt x = workField[index[2]];
        workField[index[0]] = x > HMG_MAX_EXP ? exp(HMG_MAX_EXP) : exp(x);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_NEXP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_NEXP() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        rvt x = -workField[index[2]];
        workField[index[0]] = x > HMG_MAX_EXP ? exp(HMG_MAX_EXP) : exp(x);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_IEXP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_IEXP() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        rvt x = rvt1 / workField[index[2]];
        workField[index[0]] = x > HMG_MAX_EXP ? exp(HMG_MAX_EXP) : exp(x);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_INEXP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_INEXP() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        rvt x = -rvt1 / workField[index[2]];
        workField[index[0]] = x > HMG_MAX_EXP ? exp(HMG_MAX_EXP) : exp(x);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_NIEXP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_NIEXP() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        rvt x = -rvt1 / workField[index[2]];
        workField[index[0]] = x > HMG_MAX_EXP ? exp(HMG_MAX_EXP) : exp(x);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_LN final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_LN() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = realLog(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_LOG final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_LOG() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = realLog(workField[index[3]]) / std::log(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CLOG final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CLOG() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = realLog(workField[index[2]]) / std::log(line.value);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ABS final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ABS() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = abs(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ASIN final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ASIN() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = asin(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ACOS final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ACOS() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = acos(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ATAN final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ATAN() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = atan(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ASINH final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ASINH() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = asinh(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ACOSH final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ACOSH() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = acosh(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ATANH final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ATANH() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = atanh(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SIN final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SIN() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = sin(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_COS final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_COS() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = cos(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TAN final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TAN() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = tan(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SINH final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SINH() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = sinh(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_COSH final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_COSH() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = cosh(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TANH final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TANH() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = tanh(workField[index[2]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_RATIO final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_RATIO() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = (rvt1 - workField[index[2]]) * workField[index[3]] + workField[index[2]] * workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_PWL final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_PWL() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        
        crvt x = workField[index[2]];
        rvt& y = workField[index[0]];
        size_t last = (line.moreValues.size() / 2 - 1) * 2;

        if (line.moreValues.size() < 2) { y = x;                        return 0; }
        if (line.moreValues.size() < 4) { y = line.moreValues[1];       return 0; }
        if (x <= line.moreValues[0])    { y = line.moreValues[1];       return 0; }
        if (x >= line.moreValues[last]) { y = line.moreValues[last + 1];return 0; }
        
        uns second = 2;
        while (line.moreValues[second] < x)
            second += 2;

        crvt x1 = line.moreValues[second - 2];
        crvt y1 = line.moreValues[second - 1];
        crvt x2 = line.moreValues[second];
        crvt y2 = line.moreValues[second + 1];

        y = y1 + (y2 - y1) * (x - x1) / (x2 - x1);

        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_DERIV final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_DERIV() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = (workField[index[2]] - workField[index[3]]) / workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_DERIVC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_DERIVC() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = (workField[index[2]] - workField[index[3]]) / line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_VLENGTH2 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_VLENGTH2() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = sqrt(workField[index[2]] * workField[index[2]] + workField[index[3]] * workField[index[3]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_VLENGTH3 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_VLENGTH3() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = sqrt(workField[index[2]] * workField[index[2]] + workField[index[3]] * workField[index[3]] + workField[index[4]] * workField[index[4]]);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_DISTANCE2 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_DISTANCE2() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        crvt dx = workField[index[2]] - workField[index[4]];
        crvt dy = workField[index[3]] - workField[index[5]];
        workField[index[0]] = sqrt(dx * dx + dy * dy);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_DISTANCE3 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_DISTANCE3() : HmgFunction{ 0, 6, 8, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        crvt dx = workField[index[2]] - workField[index[5]];
        crvt dy = workField[index[3]] - workField[index[6]];
        crvt dz = workField[index[4]] - workField[index[7]];
        workField[index[0]] = sqrt(dx * dx + dy * dy + dz * dz);
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_Wave final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_Wave() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams) const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_GT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_GT() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ST final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ST() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] < workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_GE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_GE() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] >= workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SE() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] <= workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_EQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_EQ() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] == workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_NEQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_NEQ() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_GT0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_GT0() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_ST0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ST0() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] < rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_GE0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_GE0() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] >= rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_SE0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_SE0() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] <= rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_EQ0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_EQ0() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] == rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_NEQ0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_NEQ0() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_AND final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_AND() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != rvt0 && workField[index[3]] != rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_OR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_OR() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != rvt0 || workField[index[3]] != rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_NOT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_NOT() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] == rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JMP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JMP() : HmgFunction{ 0, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return line.jumpValue;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGT final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JGT() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] > workField[index[3]] ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JST final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JST() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] < workField[index[3]] ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JGE() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] >= workField[index[3]] ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JSE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JSE() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] <= workField[index[3]] ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JEQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JEQ() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] == workField[index[3]] ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JNEQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JNEQ() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] != workField[index[3]] ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGT0 final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JGT0() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] > rvt0 ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JST0 final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JST0() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] < rvt0 ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGE0 final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JGE0() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] >= rvt0 ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JSE0 final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JSE0() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] <= rvt0 ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JEQ0 final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JEQ0() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] == rvt0 ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JNEQ0 final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JNEQ0() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] != rvt0 ? line.jumpValue : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CPY final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CPY() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGT() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > workField[index[3]])
            workField[index[0]] = workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CST final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CST() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < workField[index[3]])
            workField[index[0]] = workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGE() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= workField[index[3]])
            workField[index[0]] = workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSE() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= workField[index[3]])
            workField[index[0]] = workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQ() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == workField[index[3]])
            workField[index[0]] = workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQ() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != workField[index[3]])
            workField[index[0]] = workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGT0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGT0() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > rvt0)
            workField[index[0]] = workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CST0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CST0() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < rvt0)
            workField[index[0]] = workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGE0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGE0() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= rvt0)
            workField[index[0]] = workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSE0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSE0() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= rvt0)
            workField[index[0]] = workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQ0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQ0() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == rvt0)
            workField[index[0]] = workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQ0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQ0() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != rvt0)
            workField[index[0]] = workField[index[3]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGT() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TST final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TST() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] < workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGE() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] >= workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TSE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TSE() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] <= workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TEQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TEQ() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] == workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TNEQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TNEQ() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGT0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGT0() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > rvt0 ? workField[index[3]] : workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TST0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TST0() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] < rvt0 ? workField[index[3]] : workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGE0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGE0() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] >= rvt0 ? workField[index[3]] : workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TSE0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TSE0() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] <= rvt0 ? workField[index[3]] : workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TEQ0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TEQ0() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] == rvt0 ? workField[index[3]] : workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TNEQ0 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TNEQ0() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != rvt0 ? workField[index[3]] : workField[index[4]];
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGTC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGTC() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > workField[index[3]])
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSTC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSTC() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < workField[index[3]])
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGEC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGEC() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= workField[index[3]])
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSEC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSEC() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= workField[index[3]])
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQC() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == workField[index[3]])
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQC final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQC() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != workField[index[3]])
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGT0C final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGT0C() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > rvt0)
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CST0C final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CST0C() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < rvt0)
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGE0C final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGE0C() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= rvt0)
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSE0C final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSE0C() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= rvt0)
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQ0C final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQ0C() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == rvt0)
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQ0C final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQ0C() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != rvt0)
            workField[index[0]] = line.value;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JMPR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JMPR() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return returnInstructionID;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGTR final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JGTR() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] > workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JSTR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JSTR() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] < workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGER final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JGER() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] >= workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JSER final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JSER() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] <= workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JEQR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JEQR() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] == workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JNEQR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_JNEQR() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] != workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGT0R final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JGT0R() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] > rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JST0R final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JST0R() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] < rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JGE0R final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JGE0R() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] >= rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JSE0R final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JSE0R() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] <= rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JEQ0R final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JEQ0R() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] == rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_JNEQ0R final : public HmgFunction {
//***********************************************************************
public:
    HmgBuiltInFunction_JNEQ0R() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        return workField[index[2]] != rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGTR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGTR() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > workField[index[3]]) {
            workField[index[0]] = workField[index[4]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSTR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSTR() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < workField[index[3]]) {
            workField[index[0]] = workField[index[4]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGER final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGER() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= workField[index[3]]) {
            workField[index[0]] = workField[index[4]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSER final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSER() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= workField[index[3]]) {
            workField[index[0]] = workField[index[4]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQR() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == workField[index[3]]) {
            workField[index[0]] = workField[index[4]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQR() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != workField[index[3]]) {
            workField[index[0]] = workField[index[4]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGT0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGT0R() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > rvt0) {
            workField[index[0]] = workField[index[3]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CST0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CST0R() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < rvt0) {
            workField[index[0]] = workField[index[3]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGE0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGE0R() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= rvt0) {
            workField[index[0]] = workField[index[3]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSE0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSE0R() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= rvt0) {
            workField[index[0]] = workField[index[3]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQ0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQ0R() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == rvt0) {
            workField[index[0]] = workField[index[3]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQ0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQ0R() : HmgFunction{ 0, 2, 4, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != rvt0) {
            workField[index[0]] = workField[index[3]];
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGTR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGTR() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return workField[index[2]] > workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TSTR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TSTR() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] < workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return workField[index[2]] < workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGER final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGER() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] >= workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return workField[index[2]] >= workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TSER final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TSER() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] <= workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return workField[index[2]] <= workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TEQR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TEQR() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] == workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return workField[index[2]] == workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TNEQR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TNEQR() : HmgFunction{ 0, 4, 6, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != workField[index[3]] ? workField[index[4]] : workField[index[5]];
        return workField[index[2]] != workField[index[3]] ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGT0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGT0R() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > rvt0 ? workField[index[3]] : workField[index[4]];
        return workField[index[2]] > rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TST0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TST0R() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] < rvt0 ? workField[index[3]] : workField[index[4]];
        return workField[index[2]] < rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TGE0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TGE0R() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] >= rvt0 ? workField[index[3]] : workField[index[4]];
        return workField[index[2]] >= rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TSE0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TSE0R() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] <= rvt0 ? workField[index[3]] : workField[index[4]];
        return workField[index[2]] <= rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TEQ0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TEQ0R() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] == rvt0 ? workField[index[3]] : workField[index[4]];
        return workField[index[2]] == rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TNEQ0R final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TNEQ0R() : HmgFunction{ 0, 3, 5, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] != rvt0 ? workField[index[3]] : workField[index[4]];
        return workField[index[2]] != rvt0 ? returnInstructionID : 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGTCR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGTCR() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > workField[index[3]]) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSTCR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSTCR() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < workField[index[3]]){
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGECR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGECR() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= workField[index[3]]) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSECR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSECR() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= workField[index[3]]) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQCR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQCR() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == workField[index[3]]) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQCR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQCR() : HmgFunction{ 0, 2, 4, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != workField[index[3]]) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGT0CR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGT0CR() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] > rvt0) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CST0CR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CST0CR() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] < rvt0) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CGE0CR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CGE0CR() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] >= rvt0) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CSE0CR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CSE0CR() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] <= rvt0) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CEQ0CR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CEQ0CR() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] == rvt0) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_CNEQ0CR final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_CNEQ0CR() : HmgFunction{ 0, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        if (workField[index[2]] != rvt0) {
            workField[index[0]] = line.value;
            return returnInstructionID;
        }
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_UNIT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_UNIT() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > rvt0 ? rvt1 : rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_UNITT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_UNITT() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_URAMP final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_URAMP() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        workField[index[0]] = workField[index[2]] > rvt0 ? workField[index[2]] : rvt0;
        return 0;
    }
};


//***********************************************************************
class HmgBuiltInFunction_TIME final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_TIME() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_DT final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_DT() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_FREQ final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_FREQ() : HmgFunction{ 0, 0, 2, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_RAIL final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_RAIL() : HmgFunction{ 0, 1, 3, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_LOAD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_LOAD() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_LOADD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_LOADD() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_LOADI final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_LOADI() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_LOADSTS final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_LOADSTS() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_STORE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_STORE() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_STORED final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_STORED() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_INCD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_INCD() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_STORESTS final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_STORESTS() : HmgFunction{ 1, 0, 2, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_ILOAD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ILOAD() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_ILOADD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ILOADD() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_ILOADI final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ILOADI() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_ILOADSTS final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ILOADSTS() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_ISTORE final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ISTORE() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_ISTORED final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ISTORED() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_IINCD final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_IINCD() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_ISTORESTS final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_ISTORESTS() : HmgFunction{ 1, 1, 3, 0, 1 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override;
};


//***********************************************************************
class HmgBuiltInFunction_HYS_1 final : public HmgFunction{
//***********************************************************************
public:
    HmgBuiltInFunction_HYS_1() : HmgFunction{ 0, 5, 7, 0, 0 } {}
    int evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
        // P0=T, P1=T1, P2=T2, P3=W, RET=H, P4=H.STEPSTART
        crvt T = workField[index[2]];
        crvt T1 = workField[index[3]];
        crvt T2 = workField[index[4]];
        crvt W = workField[index[5]];
        crvt HS = workField[index[6]];
        crvt W2 = 0.5 * W;  // P3 => V0
        crvt TK = T1 - W2;  // P1 => V1
        crvt TV = T2 + W2;  // P2 => V2
        crvt TM = T2 - T1;  // V3
        crvt TN = T1 + W2;  // V4
        crvt TC = HS * TM + T1; // P4 => V5
        crvt TL = TC - W2;  // V6
        crvt TR = TC + W2;  // V7
        if (T <= TK) {  workField[index[0]] = rvt0; return 0; } // P0
        if (T >= TV) {  workField[index[0]] = rvt1; return 0; }
        crvt V8 = (T - TK) / TM;
        if (T < TL)  {  workField[index[0]] = V8;   return 0; }
        if (T <= TR) {  workField[index[0]] = HS;   return 0; }
        workField[index[0]] = (T - TN) / TM;
        return 0;
    }
};


//----------------------------------------------------------------------------


//***********************************************************************
class HgmCustomFunctionModel {
//***********************************************************************
public:
    //***********************************************************************
    uns nComponentParams = 0;
    uns nParams = 0;
    uns nLocal = 0;
    std::optional<function_guard::Rule> guard;
    std::vector<function_guard::RangeRule> ranges;
    std::vector<LineDescription> lines;
    //***********************************************************************
};


//***********************************************************************
class HmgF_CustomFunction final : public HmgFunction {
//***********************************************************************
    HgmCustomFunctionModel model;
    //***********************************************************************
    void init()noexcept {
    //***********************************************************************
        nComponentParam = model.nComponentParams;
        nParam = model.nParams;
        nIndexField = 2 + nParam;
        nWorkingField = model.nLocal;
        nSpecialParam = 0;
        uns maximumChildWork = 0;
        for (const auto& line : model.lines) {
            nIndexField += line.pFunction->getN_IndexField();
            // fillIndexField places every sequential child immediately after
            // this function's locals. Siblings reuse that same scratch; only
            // nested depth, not the number of calls, increases live storage.
            maximumChildWork = std::max(maximumChildWork, line.pFunction->getN_WorkingField());
        }
        nWorkingField += maximumChildWork;
    }
public:
    //***********************************************************************
    explicit HmgF_CustomFunction(HgmCustomFunctionModel model_) noexcept : HmgFunction{ 0, 0, 0, 0, 0 }, model(std::move(model_)) { init(); }
    //***********************************************************************
    void fillIndexField(uns* indexField)const noexcept override {
    //***********************************************************************
        // indexField[0] = ret, caller fills
        // indexField[1] = work field starts, caller fills
        // indexField[2...nParam+2-1] = params, caller fills
        // local variables are not in indexField, only in workField => workField[indexField[1] + localVariableIndex]
        uns prev = 0;
        uns base = model.nParams + 2;
        for (const auto& line : model.lines) {
            
            // ret index

            switch (line.parameters[0].parType) {
                case ParameterType::ptParam:
                    indexField[base] = indexField[line.parameters[0].parIndex]; // = params[parIndex]
                    break;
                case ParameterType::ptLocalVar:
                    indexField[base] = indexField[1] + line.parameters[0].parIndex; // = workField[parIndex] a.k.a localvariable[parIndex]
                    break;
                case ParameterType::ptPrev:
                    indexField[base] = indexField[prev + line.parameters[0].parIndex]; // = previous function index field [parIndex]
                    break;
            }
            
            // workField index

            indexField[base + 1] = indexField[1] + model.nLocal;
            
            // params

            cuns nParams = line.pFunction->getN_Param();
            for (uns i = 0; i < nParams; i++) {
                switch (line.parameters[i + 1].parType) {
                    case ParameterType::ptParam:
                        indexField[base + 2 + i] = indexField[line.parameters[i + 1].parIndex]; // = params[parIndex]
                        break;
                    case ParameterType::ptLocalVar:
                        indexField[base + 2 + i] = indexField[1] + line.parameters[i + 1].parIndex; // = workField[parIndex] a.k.a localvariable[parIndex]
                        break;
                    case ParameterType::ptPrev:
                        indexField[base + 2 + i] = indexField[prev + line.parameters[i + 1].parIndex]; // = previous function index field [parIndex]
                        break;
                }
            }
            
            // function fills

            line.pFunction->fillIndexField(indexField + base);
            prev = base;
            base += line.pFunction->getN_IndexField();
        }
    }
    //***********************************************************************
    int evaluate([[maybe_unused]] cuns* indexField, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& ownerLine, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept override {
    //***********************************************************************
        return evaluateWithDifference(indexField,workField,owner,pComponentParams,0,0,0.);
    }
    // A compensated branch voltage can be much smaller than the common
    // potential. Only a subtraction between the original two input slots
    // receives that difference. Assigning to either slot invalidates it.
    int evaluateWithDifference(cuns* indexField, rvt* workField, ComponentAndControllerBase* owner,
            ComponentAndControllerBase** pComponentParams, uns first, uns second, rvt low) const noexcept override {
        // Parameters are checked before execution; computed locals/RET on all
        // exits. Synthetic derivative samples are not accepted physical states.
        if(!function_guard::derivativeDepth) {
            bool valid=true;
            for(const auto& rule:model.ranges)
                if(rule.target==function_guard::RangeTarget::Parameter)
                    valid=function_guard::checkRange(rule,owner,workField[indexField[2+rule.index]])&&valid;
            if(!valid){workField[indexField[0]]=0;return 0;}
            for(const auto& rule:model.ranges) {
                if(rule.target==function_guard::RangeTarget::Parameter)continue;
                bool inputAlias=false;
                if(rule.target==function_guard::RangeTarget::Result)
                    for(unsigned p=0;p<model.nParams;++p)inputAlias|=indexField[0]==indexField[2+p];
                // An in-place call already has a defined RET input; clearing
                // it would destroy the parameter before evaluating the law.
                if(!inputAlias)workField[rule.target==function_guard::RangeTarget::Result?indexField[0]:indexField[1]+rule.index]
                    =std::numeric_limits<double>::quiet_NaN();
            }
        }
        struct RangeScope {
            const std::vector<function_guard::RangeRule>& rules;
            const ComponentAndControllerBase* owner;
            cuns* indices; rvt* values;
            ~RangeScope() {
                if(function_guard::derivativeDepth)return;
                for(const auto& rule:rules)
                    if(rule.target!=function_guard::RangeTarget::Parameter)
                        function_guard::checkRange(rule,owner,values[rule.target==function_guard::RangeTarget::Result?indices[0]:indices[1]+rule.index]);
            }
        } rangeScope{model.ranges,owner,indexField,workField};
        // Capture input before the function can modify parameter storage.
        // A NaN sentinel prevents stale/unassigned locals passing the guard.
        struct GuardScope {
            const function_guard::Rule* rule;
            const ComponentAndControllerBase* owner;
            double temperature;
            rvt* conductivity;
            rvt* result;
            ~GuardScope() {
                if(!rule||function_guard::derivativeDepth)return;
                function_guard::check(*rule,owner,temperature,*conductivity);
                if(!std::isfinite(*result))function_guard::record(rule,owner,temperature,*conductivity,"nonfinite function result");
            }
        } check{model.guard?&*model.guard:nullptr,owner,
            model.guard?workField[indexField[2+model.guard->parameter]]:0,
            model.guard?workField+indexField[1]+model.guard->variable:nullptr,workField+indexField[0]};
        if(check.rule)*check.conductivity=std::numeric_limits<double>::quiet_NaN();
        uns base = model.nParams + 2;
        for (uns i = 0; i < model.lines.size(); i++) {
            const auto& line = model.lines[i];
            int jumpValue = 0;
            switch (line.componentParams.compParPassing) {
                case LineDescription::cppmtNullptr:
                    jumpValue = line.pFunction->evaluate(indexField + base, workField, owner, line, nullptr);
                    break;
                case LineDescription::cppmtOne:
                case LineDescription::cppmtNeighbours:
                    jumpValue = line.pFunction->evaluate(indexField + base, workField, owner, line, pComponentParams + line.componentParams.pars[0]); // if pars[i] == unsMax, compParPassing must be cppmtGeneral
                    break;
                default: {
                        ComponentAndControllerBase* fwCompPars[maxComponentPar];
                        for (uns j = 0; j < line.componentParams.pars.size(); j++)
                            fwCompPars[j] = line.componentParams.pars[j] == unsMax ? nullptr : pComponentParams[line.componentParams.pars[j]]; // VG or CT
                        jumpValue = line.pFunction->evaluate(indexField + base, workField, owner, line, fwCompPars);
                    }
                    break;
            }
            if (low != 0. && line.pFunction->getN_IndexField() > 0) {
                const auto* op = indexField + base;
                if (dynamic_cast<const HmgBuiltInFunction_SUB*>(line.pFunction)) {
                    if (op[2]==first && op[3]==second) workField[op[0]] += low;
                    if (op[2]==second && op[3]==first) workField[op[0]] -= low;
                }
                if (op[0]==first || op[0]==second) low = 0.;
            }
            if (jumpValue != 0) { // jump instruction
                if (jumpValue == returnInstructionID) // return instruction
                    return 0;
                if (jumpValue < 0) { // jump back
                    while (jumpValue != 0) {
                        i--;
                        base -= model.lines[i].pFunction->getN_IndexField();
                        jumpValue++;
                    }
                }
                else { // jump forward
                    while (jumpValue != 0) {
                        base += model.lines[i].pFunction->getN_IndexField();
                        i++;
                        jumpValue--;
                    }
                }
                i--; // neutralize i++ in for
            }
            else base += line.pFunction->getN_IndexField();
        }
        return 0;
    }
};


//***********************************************************************
inline HgmFunctionStorage::HgmFunctionStorage() {
//***********************************************************************
    builtInFunctions.resize(builtInFunctionType::biftSize);
    builtInFunctions[builtInFunctionType::bift_CONST] = std::make_unique<HmgBuiltInFunction_CONST>();
    builtInFunctions[builtInFunctionType::bift_C_PI] = std::make_unique<HmgBuiltInFunction_C_PI>();
    builtInFunctions[builtInFunctionType::bift_PRINT] = std::make_unique<HmgBuiltInFunction_PRINT>();
    builtInFunctions[builtInFunctionType::bift_PRINTLN] = std::make_unique<HmgBuiltInFunction_PRINTLN>();
    builtInFunctions[builtInFunctionType::bift_NOP] = std::make_unique<HmgBuiltInFunction_NOP>();
    builtInFunctions[builtInFunctionType::bift_C_2PI] = std::make_unique<HmgBuiltInFunction_C_2PI>();
    builtInFunctions[builtInFunctionType::bift_C_PI2] = std::make_unique<HmgBuiltInFunction_C_PI2>();
    builtInFunctions[builtInFunctionType::bift_C_E] = std::make_unique<HmgBuiltInFunction_C_E>();
    builtInFunctions[builtInFunctionType::bift_C_T0] = std::make_unique<HmgBuiltInFunction_C_T0>();
    builtInFunctions[builtInFunctionType::bift_C_K] = std::make_unique<HmgBuiltInFunction_C_K>();
    builtInFunctions[builtInFunctionType::bift_C_Q] = std::make_unique<HmgBuiltInFunction_C_Q>();
    builtInFunctions[builtInFunctionType::bift_C_CI] = std::make_unique<HmgBuiltInFunction_C_CI>();
    builtInFunctions[builtInFunctionType::bift_ADD] = std::make_unique<HmgBuiltInFunction_ADD>();
    builtInFunctions[builtInFunctionType::bift_SUB] = std::make_unique<HmgBuiltInFunction_SUB>();
    builtInFunctions[builtInFunctionType::bift_MUL] = std::make_unique<HmgBuiltInFunction_MUL>();
    builtInFunctions[builtInFunctionType::bift_DIV] = std::make_unique<HmgBuiltInFunction_DIV>();
    builtInFunctions[builtInFunctionType::bift_IDIV] = std::make_unique<HmgBuiltInFunction_IDIV>();
    builtInFunctions[builtInFunctionType::bift_MOD] = std::make_unique<HmgBuiltInFunction_MOD>();
    builtInFunctions[builtInFunctionType::bift_TRUNC] = std::make_unique<HmgBuiltInFunction_TRUNC>();
    builtInFunctions[builtInFunctionType::bift_ROUND] = std::make_unique<HmgBuiltInFunction_ROUND>();
    builtInFunctions[builtInFunctionType::bift_CEIL] = std::make_unique<HmgBuiltInFunction_CEIL>();
    builtInFunctions[builtInFunctionType::bift_FLOOR] = std::make_unique<HmgBuiltInFunction_FLOOR>();
    builtInFunctions[builtInFunctionType::bift_ADDC] = std::make_unique<HmgBuiltInFunction_ADDC>();
    builtInFunctions[builtInFunctionType::bift_SUBC] = std::make_unique<HmgBuiltInFunction_SUBC>();
    builtInFunctions[builtInFunctionType::bift_MULC] = std::make_unique<HmgBuiltInFunction_MULC>();
    builtInFunctions[builtInFunctionType::bift_DIVC] = std::make_unique<HmgBuiltInFunction_DIVC>();
    builtInFunctions[builtInFunctionType::bift_IDIVC] = std::make_unique<HmgBuiltInFunction_IDIVC>();
    builtInFunctions[builtInFunctionType::bift_MODC] = std::make_unique<HmgBuiltInFunction_MODC>();
    builtInFunctions[builtInFunctionType::bift_CADD] = std::make_unique<HmgBuiltInFunction_CADD>();
    builtInFunctions[builtInFunctionType::bift_CSUB] = std::make_unique<HmgBuiltInFunction_CSUB>();
    builtInFunctions[builtInFunctionType::bift_CMUL] = std::make_unique<HmgBuiltInFunction_CMUL>();
    builtInFunctions[builtInFunctionType::bift_CDIV] = std::make_unique<HmgBuiltInFunction_CDIV>();
    builtInFunctions[builtInFunctionType::bift_CIDIV] = std::make_unique<HmgBuiltInFunction_CIDIV>();
    builtInFunctions[builtInFunctionType::bift_CMOD] = std::make_unique<HmgBuiltInFunction_CMOD>();
    builtInFunctions[builtInFunctionType::bift_NEG] = std::make_unique<HmgBuiltInFunction_NEG>();
    builtInFunctions[builtInFunctionType::bift_INV] = std::make_unique<HmgBuiltInFunction_INV>();
    builtInFunctions[builtInFunctionType::bift_SQRT] = std::make_unique<HmgBuiltInFunction_SQRT>();
    builtInFunctions[builtInFunctionType::bift_POW] = std::make_unique<HmgBuiltInFunction_POW>();
    builtInFunctions[builtInFunctionType::bift_POWC] = std::make_unique<HmgBuiltInFunction_POWC>();
    builtInFunctions[builtInFunctionType::bift_CPOW] = std::make_unique<HmgBuiltInFunction_CPOW>();
    builtInFunctions[builtInFunctionType::bift_SIGN] = std::make_unique<HmgBuiltInFunction_SIGN>();
    builtInFunctions[builtInFunctionType::bift_EXP] = std::make_unique<HmgBuiltInFunction_EXP>();
    builtInFunctions[builtInFunctionType::bift_NEXP] = std::make_unique<HmgBuiltInFunction_NEXP>();
    builtInFunctions[builtInFunctionType::bift_IEXP] = std::make_unique<HmgBuiltInFunction_IEXP>();
    builtInFunctions[builtInFunctionType::bift_INEXP] = std::make_unique<HmgBuiltInFunction_INEXP>();
    builtInFunctions[builtInFunctionType::bift_LN] = std::make_unique<HmgBuiltInFunction_LN>();
    builtInFunctions[builtInFunctionType::bift_LOG] = std::make_unique<HmgBuiltInFunction_LOG>();
    builtInFunctions[builtInFunctionType::bift_CLOG] = std::make_unique<HmgBuiltInFunction_CLOG>();
    builtInFunctions[builtInFunctionType::bift_ABS] = std::make_unique<HmgBuiltInFunction_ABS>();
    builtInFunctions[builtInFunctionType::bift_ASIN] = std::make_unique<HmgBuiltInFunction_ASIN>();
    builtInFunctions[builtInFunctionType::bift_ACOS] = std::make_unique<HmgBuiltInFunction_ACOS>();
    builtInFunctions[builtInFunctionType::bift_ATAN] = std::make_unique<HmgBuiltInFunction_ATAN>();
    builtInFunctions[builtInFunctionType::bift_ASINH] = std::make_unique<HmgBuiltInFunction_ASINH>();
    builtInFunctions[builtInFunctionType::bift_ACOSH] = std::make_unique<HmgBuiltInFunction_ACOSH>();
    builtInFunctions[builtInFunctionType::bift_ATANH] = std::make_unique<HmgBuiltInFunction_ATANH>();
    builtInFunctions[builtInFunctionType::bift_SIN] = std::make_unique<HmgBuiltInFunction_SIN>();
    builtInFunctions[builtInFunctionType::bift_COS] = std::make_unique<HmgBuiltInFunction_COS>();
    builtInFunctions[builtInFunctionType::bift_TAN] = std::make_unique<HmgBuiltInFunction_TAN>();
    builtInFunctions[builtInFunctionType::bift_SINH] = std::make_unique<HmgBuiltInFunction_SINH>();
    builtInFunctions[builtInFunctionType::bift_COSH] = std::make_unique<HmgBuiltInFunction_COSH>();
    builtInFunctions[builtInFunctionType::bift_TANH] = std::make_unique<HmgBuiltInFunction_TANH>();
    builtInFunctions[builtInFunctionType::bift_RATIO] = std::make_unique<HmgBuiltInFunction_RATIO>();
    builtInFunctions[builtInFunctionType::bift_PWL] = std::make_unique<HmgBuiltInFunction_PWL>();
    builtInFunctions[builtInFunctionType::bift_DERIV] = std::make_unique<HmgBuiltInFunction_DERIV>();
    builtInFunctions[builtInFunctionType::bift_DERIVC] = std::make_unique<HmgBuiltInFunction_DERIVC>();
    builtInFunctions[builtInFunctionType::bift_VLENGTH2] = std::make_unique<HmgBuiltInFunction_VLENGTH2>();
    builtInFunctions[builtInFunctionType::bift_VLENGTH3] = std::make_unique<HmgBuiltInFunction_VLENGTH3>();
    builtInFunctions[builtInFunctionType::bift_DISTANCE2] = std::make_unique<HmgBuiltInFunction_DISTANCE2>();
    builtInFunctions[builtInFunctionType::bift_DISTANCE3] = std::make_unique<HmgBuiltInFunction_DISTANCE3>();
    builtInFunctions[builtInFunctionType::bift_WAVE] = std::make_unique<HmgBuiltInFunction_Wave>();
    builtInFunctions[builtInFunctionType::bift_GT] = std::make_unique<HmgBuiltInFunction_GT>();
    builtInFunctions[builtInFunctionType::bift_ST] = std::make_unique<HmgBuiltInFunction_ST>();
    builtInFunctions[builtInFunctionType::bift_GE] = std::make_unique<HmgBuiltInFunction_GE>();
    builtInFunctions[builtInFunctionType::bift_SE] = std::make_unique<HmgBuiltInFunction_SE>();
    builtInFunctions[builtInFunctionType::bift_EQ] = std::make_unique<HmgBuiltInFunction_EQ>();
    builtInFunctions[builtInFunctionType::bift_NEQ] = std::make_unique<HmgBuiltInFunction_NEQ>();
    builtInFunctions[builtInFunctionType::bift_GT0] = std::make_unique<HmgBuiltInFunction_GT0>();
    builtInFunctions[builtInFunctionType::bift_ST0] = std::make_unique<HmgBuiltInFunction_ST0>();
    builtInFunctions[builtInFunctionType::bift_GE0] = std::make_unique<HmgBuiltInFunction_GE0>();
    builtInFunctions[builtInFunctionType::bift_SE0] = std::make_unique<HmgBuiltInFunction_SE0>();
    builtInFunctions[builtInFunctionType::bift_EQ0] = std::make_unique<HmgBuiltInFunction_EQ0>();
    builtInFunctions[builtInFunctionType::bift_NEQ0] = std::make_unique<HmgBuiltInFunction_NEQ0>();
    builtInFunctions[builtInFunctionType::bift_AND] = std::make_unique<HmgBuiltInFunction_AND>();
    builtInFunctions[builtInFunctionType::bift_OR] = std::make_unique<HmgBuiltInFunction_OR>();
    builtInFunctions[builtInFunctionType::bift_NOT] = std::make_unique<HmgBuiltInFunction_NOT>();
    builtInFunctions[builtInFunctionType::bift_JMP] = std::make_unique<HmgBuiltInFunction_JMP>();
    builtInFunctions[builtInFunctionType::bift_JGT] = std::make_unique<HmgBuiltInFunction_JGT>();
    builtInFunctions[builtInFunctionType::bift_JST] = std::make_unique<HmgBuiltInFunction_JST>();
    builtInFunctions[builtInFunctionType::bift_JGE] = std::make_unique<HmgBuiltInFunction_JGE>();
    builtInFunctions[builtInFunctionType::bift_JSE] = std::make_unique<HmgBuiltInFunction_JSE>();
    builtInFunctions[builtInFunctionType::bift_JEQ] = std::make_unique<HmgBuiltInFunction_JEQ>();
    builtInFunctions[builtInFunctionType::bift_JNEQ] = std::make_unique<HmgBuiltInFunction_JNEQ>();
    builtInFunctions[builtInFunctionType::bift_JGT0] = std::make_unique<HmgBuiltInFunction_JGT0>();
    builtInFunctions[builtInFunctionType::bift_JST0] = std::make_unique<HmgBuiltInFunction_JST0>();
    builtInFunctions[builtInFunctionType::bift_JGE0] = std::make_unique<HmgBuiltInFunction_JGE0>();
    builtInFunctions[builtInFunctionType::bift_JSE0] = std::make_unique<HmgBuiltInFunction_JSE0>();
    builtInFunctions[builtInFunctionType::bift_JEQ0] = std::make_unique<HmgBuiltInFunction_JEQ0>();
    builtInFunctions[builtInFunctionType::bift_JNEQ0] = std::make_unique<HmgBuiltInFunction_JNEQ0>();
    builtInFunctions[builtInFunctionType::bift_CPY] = std::make_unique<HmgBuiltInFunction_CPY>();
    builtInFunctions[builtInFunctionType::bift_CGT] = std::make_unique<HmgBuiltInFunction_CGT>();
    builtInFunctions[builtInFunctionType::bift_CST] = std::make_unique<HmgBuiltInFunction_CST>();
    builtInFunctions[builtInFunctionType::bift_CGE] = std::make_unique<HmgBuiltInFunction_CGE>();
    builtInFunctions[builtInFunctionType::bift_CSE] = std::make_unique<HmgBuiltInFunction_CSE>();
    builtInFunctions[builtInFunctionType::bift_CEQ] = std::make_unique<HmgBuiltInFunction_CEQ>();
    builtInFunctions[builtInFunctionType::bift_CNEQ] = std::make_unique<HmgBuiltInFunction_CNEQ>();
    builtInFunctions[builtInFunctionType::bift_CGT0] = std::make_unique<HmgBuiltInFunction_CGT0>();
    builtInFunctions[builtInFunctionType::bift_CST0] = std::make_unique<HmgBuiltInFunction_CST0>();
    builtInFunctions[builtInFunctionType::bift_CGE0] = std::make_unique<HmgBuiltInFunction_CGE0>();
    builtInFunctions[builtInFunctionType::bift_CSE0] = std::make_unique<HmgBuiltInFunction_CSE0>();
    builtInFunctions[builtInFunctionType::bift_CEQ0] = std::make_unique<HmgBuiltInFunction_CEQ0>();
    builtInFunctions[builtInFunctionType::bift_CNEQ0] = std::make_unique<HmgBuiltInFunction_CNEQ0>();
    builtInFunctions[builtInFunctionType::bift_TGT] = std::make_unique<HmgBuiltInFunction_TGT>();
    builtInFunctions[builtInFunctionType::bift_TST] = std::make_unique<HmgBuiltInFunction_TST>();
    builtInFunctions[builtInFunctionType::bift_TGE] = std::make_unique<HmgBuiltInFunction_TGE>();
    builtInFunctions[builtInFunctionType::bift_TSE] = std::make_unique<HmgBuiltInFunction_TSE>();
    builtInFunctions[builtInFunctionType::bift_TEQ] = std::make_unique<HmgBuiltInFunction_TEQ>();
    builtInFunctions[builtInFunctionType::bift_TNEQ] = std::make_unique<HmgBuiltInFunction_TNEQ>();
    builtInFunctions[builtInFunctionType::bift_TGT0] = std::make_unique<HmgBuiltInFunction_TGT0>();
    builtInFunctions[builtInFunctionType::bift_TST0] = std::make_unique<HmgBuiltInFunction_TST0>();
    builtInFunctions[builtInFunctionType::bift_TGE0] = std::make_unique<HmgBuiltInFunction_TGE0>();
    builtInFunctions[builtInFunctionType::bift_TSE0] = std::make_unique<HmgBuiltInFunction_TSE0>();
    builtInFunctions[builtInFunctionType::bift_TEQ0] = std::make_unique<HmgBuiltInFunction_TEQ0>();
    builtInFunctions[builtInFunctionType::bift_TNEQ0] = std::make_unique<HmgBuiltInFunction_TNEQ0>();
    builtInFunctions[builtInFunctionType::bift_CGTC] = std::make_unique<HmgBuiltInFunction_CGTC>();
    builtInFunctions[builtInFunctionType::bift_CSTC] = std::make_unique<HmgBuiltInFunction_CSTC>();
    builtInFunctions[builtInFunctionType::bift_CGEC] = std::make_unique<HmgBuiltInFunction_CGEC>();
    builtInFunctions[builtInFunctionType::bift_CSEC] = std::make_unique<HmgBuiltInFunction_CSEC>();
    builtInFunctions[builtInFunctionType::bift_CEQC] = std::make_unique<HmgBuiltInFunction_CEQC>();
    builtInFunctions[builtInFunctionType::bift_CNEQC] = std::make_unique<HmgBuiltInFunction_CNEQC>();
    builtInFunctions[builtInFunctionType::bift_CGT0C] = std::make_unique<HmgBuiltInFunction_CGT0C>();
    builtInFunctions[builtInFunctionType::bift_CST0C] = std::make_unique<HmgBuiltInFunction_CST0C>();
    builtInFunctions[builtInFunctionType::bift_CGE0C] = std::make_unique<HmgBuiltInFunction_CGE0C>();
    builtInFunctions[builtInFunctionType::bift_CSE0C] = std::make_unique<HmgBuiltInFunction_CSE0C>();
    builtInFunctions[builtInFunctionType::bift_CEQ0C] = std::make_unique<HmgBuiltInFunction_CEQ0C>();
    builtInFunctions[builtInFunctionType::bift_CNEQ0C] = std::make_unique<HmgBuiltInFunction_CNEQ0C>();
    builtInFunctions[builtInFunctionType::bift_JMPR] = std::make_unique<HmgBuiltInFunction_JMPR>();
    builtInFunctions[builtInFunctionType::bift_JGTR] = std::make_unique<HmgBuiltInFunction_JGTR>();
    builtInFunctions[builtInFunctionType::bift_JSTR] = std::make_unique<HmgBuiltInFunction_JSTR>();
    builtInFunctions[builtInFunctionType::bift_JGER] = std::make_unique<HmgBuiltInFunction_JGER>();
    builtInFunctions[builtInFunctionType::bift_JSER] = std::make_unique<HmgBuiltInFunction_JSER>();
    builtInFunctions[builtInFunctionType::bift_JEQR] = std::make_unique<HmgBuiltInFunction_JEQR>();
    builtInFunctions[builtInFunctionType::bift_JNEQR] = std::make_unique<HmgBuiltInFunction_JNEQR>();
    builtInFunctions[builtInFunctionType::bift_JGT0R] = std::make_unique<HmgBuiltInFunction_JGT0R>();
    builtInFunctions[builtInFunctionType::bift_JST0R] = std::make_unique<HmgBuiltInFunction_JST0R>();
    builtInFunctions[builtInFunctionType::bift_JGE0R] = std::make_unique<HmgBuiltInFunction_JGE0R>();
    builtInFunctions[builtInFunctionType::bift_JSE0R] = std::make_unique<HmgBuiltInFunction_JSE0R>();
    builtInFunctions[builtInFunctionType::bift_JEQ0R] = std::make_unique<HmgBuiltInFunction_JEQ0R>();
    builtInFunctions[builtInFunctionType::bift_JNEQ0R] = std::make_unique<HmgBuiltInFunction_JNEQ0R>();
    builtInFunctions[builtInFunctionType::bift_CGTR] = std::make_unique<HmgBuiltInFunction_CGTR>();
    builtInFunctions[builtInFunctionType::bift_CSTR] = std::make_unique<HmgBuiltInFunction_CSTR>();
    builtInFunctions[builtInFunctionType::bift_CGER] = std::make_unique<HmgBuiltInFunction_CGER>();
    builtInFunctions[builtInFunctionType::bift_CSER] = std::make_unique<HmgBuiltInFunction_CSER>();
    builtInFunctions[builtInFunctionType::bift_CEQR] = std::make_unique<HmgBuiltInFunction_CEQR>();
    builtInFunctions[builtInFunctionType::bift_CNEQR] = std::make_unique<HmgBuiltInFunction_CNEQR>();
    builtInFunctions[builtInFunctionType::bift_CGT0R] = std::make_unique<HmgBuiltInFunction_CGT0R>();
    builtInFunctions[builtInFunctionType::bift_CST0R] = std::make_unique<HmgBuiltInFunction_CST0R>();
    builtInFunctions[builtInFunctionType::bift_CGE0R] = std::make_unique<HmgBuiltInFunction_CGE0R>();
    builtInFunctions[builtInFunctionType::bift_CSE0R] = std::make_unique<HmgBuiltInFunction_CSE0R>();
    builtInFunctions[builtInFunctionType::bift_CEQ0R] = std::make_unique<HmgBuiltInFunction_CEQ0R>();
    builtInFunctions[builtInFunctionType::bift_CNEQ0R] = std::make_unique<HmgBuiltInFunction_CNEQ0R>();
    builtInFunctions[builtInFunctionType::bift_TGTR] = std::make_unique<HmgBuiltInFunction_TGTR>();
    builtInFunctions[builtInFunctionType::bift_TSTR] = std::make_unique<HmgBuiltInFunction_TSTR>();
    builtInFunctions[builtInFunctionType::bift_TGER] = std::make_unique<HmgBuiltInFunction_TGER>();
    builtInFunctions[builtInFunctionType::bift_TSER] = std::make_unique<HmgBuiltInFunction_TSER>();
    builtInFunctions[builtInFunctionType::bift_TEQR] = std::make_unique<HmgBuiltInFunction_TEQR>();
    builtInFunctions[builtInFunctionType::bift_TNEQR] = std::make_unique<HmgBuiltInFunction_TNEQR>();
    builtInFunctions[builtInFunctionType::bift_TGT0R] = std::make_unique<HmgBuiltInFunction_TGT0R>();
    builtInFunctions[builtInFunctionType::bift_TST0R] = std::make_unique<HmgBuiltInFunction_TST0R>();
    builtInFunctions[builtInFunctionType::bift_TGE0R] = std::make_unique<HmgBuiltInFunction_TGE0R>();
    builtInFunctions[builtInFunctionType::bift_TSE0R] = std::make_unique<HmgBuiltInFunction_TSE0R>();
    builtInFunctions[builtInFunctionType::bift_TEQ0R] = std::make_unique<HmgBuiltInFunction_TEQ0R>();
    builtInFunctions[builtInFunctionType::bift_TNEQ0R] = std::make_unique<HmgBuiltInFunction_TNEQ0R>();
    builtInFunctions[builtInFunctionType::bift_CGTCR] = std::make_unique<HmgBuiltInFunction_CGTCR>();
    builtInFunctions[builtInFunctionType::bift_CSTCR] = std::make_unique<HmgBuiltInFunction_CSTCR>();
    builtInFunctions[builtInFunctionType::bift_CGECR] = std::make_unique<HmgBuiltInFunction_CGECR>();
    builtInFunctions[builtInFunctionType::bift_CSECR] = std::make_unique<HmgBuiltInFunction_CSECR>();
    builtInFunctions[builtInFunctionType::bift_CEQCR] = std::make_unique<HmgBuiltInFunction_CEQCR>();
    builtInFunctions[builtInFunctionType::bift_CNEQCR] = std::make_unique<HmgBuiltInFunction_CNEQCR>();
    builtInFunctions[builtInFunctionType::bift_CGT0CR] = std::make_unique<HmgBuiltInFunction_CGT0CR>();
    builtInFunctions[builtInFunctionType::bift_CST0CR] = std::make_unique<HmgBuiltInFunction_CST0CR>();
    builtInFunctions[builtInFunctionType::bift_CGE0CR] = std::make_unique<HmgBuiltInFunction_CGE0CR>();
    builtInFunctions[builtInFunctionType::bift_CSE0CR] = std::make_unique<HmgBuiltInFunction_CSE0CR>();
    builtInFunctions[builtInFunctionType::bift_CEQ0CR] = std::make_unique<HmgBuiltInFunction_CEQ0CR>();
    builtInFunctions[builtInFunctionType::bift_CNEQ0CR] = std::make_unique<HmgBuiltInFunction_CNEQ0CR>();
    builtInFunctions[builtInFunctionType::bift_UNIT] = std::make_unique<HmgBuiltInFunction_UNIT>();
    builtInFunctions[builtInFunctionType::bift_UNITT] = std::make_unique<HmgBuiltInFunction_UNITT>();
    builtInFunctions[builtInFunctionType::bift_URAMP] = std::make_unique<HmgBuiltInFunction_URAMP>();
    builtInFunctions[builtInFunctionType::bift_TIME] = std::make_unique<HmgBuiltInFunction_TIME>();
    builtInFunctions[builtInFunctionType::bift_DT] = std::make_unique<HmgBuiltInFunction_DT>();
    builtInFunctions[builtInFunctionType::bift_FREQ] = std::make_unique<HmgBuiltInFunction_FREQ>();
    builtInFunctions[builtInFunctionType::bift_RAIL] = std::make_unique<HmgBuiltInFunction_RAIL>();
    builtInFunctions[builtInFunctionType::bift_LOAD]    = std::make_unique<HmgBuiltInFunction_LOAD>();
    builtInFunctions[builtInFunctionType::bift_LOADD]   = std::make_unique<HmgBuiltInFunction_LOADD>();
    builtInFunctions[builtInFunctionType::bift_LOADI]   = std::make_unique<HmgBuiltInFunction_LOADI>();
    builtInFunctions[builtInFunctionType::bift_LOADSTS] = std::make_unique<HmgBuiltInFunction_LOADSTS>();
    builtInFunctions[builtInFunctionType::bift_STORE]   = std::make_unique<HmgBuiltInFunction_STORE>();
    builtInFunctions[builtInFunctionType::bift_STORED] = std::make_unique<HmgBuiltInFunction_STORED>();
    builtInFunctions[builtInFunctionType::bift_INCD]    = std::make_unique<HmgBuiltInFunction_INCD>();
    builtInFunctions[builtInFunctionType::bift_STORESTS] = std::make_unique<HmgBuiltInFunction_STORESTS>();
    builtInFunctions[builtInFunctionType::bift_ILOAD]   = std::make_unique<HmgBuiltInFunction_ILOAD>();
    builtInFunctions[builtInFunctionType::bift_ILOADD]  = std::make_unique<HmgBuiltInFunction_ILOADD>();
    builtInFunctions[builtInFunctionType::bift_ILOADI]  = std::make_unique<HmgBuiltInFunction_ILOADI>();
    builtInFunctions[builtInFunctionType::bift_ILOADSTS] = std::make_unique<HmgBuiltInFunction_ILOADSTS>();
    builtInFunctions[builtInFunctionType::bift_ISTORE]  = std::make_unique<HmgBuiltInFunction_ISTORE>();
    builtInFunctions[builtInFunctionType::bift_ISTORED] = std::make_unique<HmgBuiltInFunction_ISTORED>();
    builtInFunctions[builtInFunctionType::bift_IINCD]   = std::make_unique<HmgBuiltInFunction_IINCD>();
    builtInFunctions[builtInFunctionType::bift_ISTORESTS] = std::make_unique<HmgBuiltInFunction_ISTORESTS>();
    builtInFunctions[builtInFunctionType::bift_HYS_1]   = std::make_unique<HmgBuiltInFunction_HYS_1>();
}


//***********************************************************************
struct NodeConnectionInstructions {
//***********************************************************************
    enum NodeOrVarType { sExternalNodeValue, sExternalNodeStepstart, sParam, sMVarValue, sMVarStepstart };
    struct ConnectionInstruction {
        NodeOrVarType nodeOrVarType = sExternalNodeValue; // here external = out
        uns functionParamIndex = 0;
        uns nodeOrVarIndex = 0;
    };
    std::vector<ConnectionInstruction> load;
    std::vector<ConnectionInstruction> store; // for controllers
};



}
//***********************************************************************


//***********************************************************************
#endif
//***********************************************************************
