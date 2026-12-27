//***********************************************************************
// HexMG common types and declarations
// Creation date:  2023. 01. 24.
// Creator:        Pohl László
//***********************************************************************


//***********************************************************************
#ifndef HMG_COMMON_HEADER
#define	HMG_COMMON_HEADER
//***********************************************************************

//***********************************************************************
#define HMG_PRECISE 2 // 0: rvt, 1: boost multiprecision, 2: QD
//***********************************************************************

//***********************************************************************
#include <iostream>
#include <cmath>
#include <complex>
#include <atomic>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstring>
#include <chrono>
#if HMG_PRECISE == 1
    #include <boost/multiprecision/cpp_bin_float.hpp>
#elif HMG_PRECISE == 2
#pragma warning(push, 3)
#include "qd_single.h" // https://github.com/lhprojects/qdpp
#pragma warning(pop)
#endif
//***********************************************************************


//***********************************************************************
namespace nsHMG {
//***********************************************************************


//***********************************************************************
using rvt = double;

#if HMG_PRECISE == 1
    #define hmg_to_double rvt // double és boost esetén ez kell, qd esetén a másik
    using xxt = boost::multiprecision::number<boost::multiprecision::cpp_bin_float<106, boost::multiprecision::digit_base_2, void, std::int32_t>>;
#elif HMG_PRECISE == 2
    #define hmg_to_double to_double
    using xxt = dd_real; // qd esetén ez kell, double és boost esetén a másik
#else
    #define hmg_to_double rvt // double és boost esetén ez kell, qd esetén a másik
    using xxt = rvt;
#endif

using uns = unsigned;
using siz = size_t;
using cuns = const uns;
using cint = const int;
using crvt = const rvt;
using cxxt = const xxt;
using csiz = const siz;
using cplx = std::complex<rvt>;
using xcplx = std::complex<xxt>;
using ccplx = const cplx;
using cxcplx = const xcplx;
using ush = unsigned short;
//***********************************************************************


//***********************************************************************
inline constexpr rvt hmgPi  = rvt(3.1415926535897932384626433832795);
inline constexpr rvt hmgE   = rvt(2.7182818284590452353602874713526);
inline constexpr rvt hmgK   = rvt(1.38064852e-23);
inline constexpr rvt hmgQ   = rvt(1.602176634e-19);
inline constexpr rvt hmgT0  = rvt(273.15);
inline constexpr rvt rvt0   = rvt(0);
inline constexpr rvt rvt1   = rvt(1);
inline constexpr cplx cplx0 = cplx(0);
inline constexpr siz siz0   = siz(0);
inline constexpr int returnInstructionID = 1'000'000'000;
inline constexpr uns unsMax = ~uns(0);
inline constexpr uns externalNodeFlag = uns(1 << 30);
inline constexpr uns maxRails = 1'048'576;
inline constexpr uns maxComponentPar = 12;
inline constexpr rvt gmax = 1.0e+012;
inline constexpr rvt gmin = 1.0e-012; // csak a VIN és MIN használja, ha e1-18, akkor elszáll a diódamodell
extern uns curretIterN;
//***********************************************************************


//***********************************************************************
enum NodeVarType {
//***********************************************************************
    nvtNone, nvtX, nvtY, nvtA, nvtO, nvtN, nvtB, 
    nvtBG, nvtParam, nvtRail, nvtGND, nvtUnconnected,
    nvtTime, nvtDTime, nvtFreq
};


//***********************************************************************
struct SimpleInterfaceNodeID {
//***********************************************************************
    NodeVarType type = nvtNone;
    uns index = 0;
    bool isStepStart = false; // only controllers
};


//***********************************************************************
struct DefaultNodeParameter {
//***********************************************************************
    SimpleInterfaceNodeID nodeID;
    rvt defaultValue = rvt0;
};


//***********************************************************************
enum SolutionType { stFullMatrix, stSunRed }; // , stMultiGrid
//***********************************************************************


//***********************************************************************
enum builtInModelType { bimtCustom, bimtConstR_1, bimtConstRD_1, 
    bimtConstR_2, bimtConstRD_2, bimtConstG_1, bimtConstGD_1, bimtConstG_2, bimtConstGD_2, 
    bimtConstGM_1, bimtConstGM_2, bimtConstGMD_1,
    bimtConstC_1, bimtConstC_2, bimtConstI_1, bimtConstI_2, 
    bimtConstV, bimtConst_V_Controlled_I, bimtConst_Controlled_I, 
    bimtGirator, bimtConstVIB, bimtConstVIN, bimtMIB, bimtMIN, 
    bimFunc_Controlled_IG, bimFunc_Controlled_IGD, bimFunc_Controlled_Node,
    bimFunc_Controlled_IGM, bimFunc_Controlled_IGMD,

    bimtConstL_1, bimtXDiode, bimtHYS_1,
    
    bimtSize }; // bimtSize have to be the last one
//***********************************************************************


//***********************************************************************
enum ComponentAndControllerModelType {
//***********************************************************************
    ccmt_ConstR_1, ccmt_ConstRD_1, ccmt_ConstR_2, ccmt_ConstRD_2, 
    ccmt_ConstG_1, ccmt_ConstGD_1, ccmt_ConstG_2, ccmt_ConstGD_2,
    ccmt_ConstGM_1, ccmt_ConstGM_2, ccmt_ConstGMD_1,
    ccmt_ConstC_1, ccmt_ConstC_2, ccmt_ConstI_1, ccmt_ConstI_2,
    ccmt_ConstV, ccmt_Const_V_Controlled_I_1, ccmt_Girator,
    ccmt_ConstVIB, ccmt_ConstVIN, ccmt_MIB, ccmt_MIN, ccmt_ConstIC,
    ccmt_Function_Controlled_I_with_const_G, ccmt_Function_Controlled_I_with_const_GD, 
    ccmt_Function_Controlled_Node, ccmt_Function_Controlled_I_with_const_GM,
    ccmt_Function_Controlled_I_with_const_GMD, ccmt_Controller, ccmt_SubCircuit
};


//***********************************************************************
enum componentModelType { cmtBuiltIn, cmtCustom, cmtFunctionControlledBuiltIn };
//***********************************************************************


//***********************************************************************
enum controllerOperationStage { cosLoad, cosEvaluateAndStore };
//***********************************************************************


//***********************************************************************
enum builtInFunctionType {
//***********************************************************************
    biftInvalid, biftCustom,
    
    bift_CONST, bift_C_PI, bift_PRINT, bift_PRINTLN, bift_NOP, bift_C_2PI, 
    bift_C_PI2, bift_C_E, bift_C_T0, bift_C_K, bift_C_Q, bift_C_CI,
    
    bift_ADD, bift_SUB, bift_MUL, bift_DIV, bift_IDIV, bift_MOD, 
    bift_TRUNC, bift_ROUND, bift_CEIL, bift_FLOOR, 
    bift_ADDC, bift_SUBC, bift_MULC, bift_DIVC, bift_IDIVC, bift_MODC,
    bift_CADD, bift_CSUB, bift_CMUL, bift_CDIV, bift_CIDIV, bift_CMOD,
    bift_NEG, bift_INV, bift_SQRT, bift_POW, bift_POWC, bift_CPOW, bift_SIGN,
    bift_EXP, bift_NEXP, bift_IEXP, bift_INEXP, bift_LN, bift_LOG,
    bift_CLOG,
    bift_ABS, bift_ASIN,bift_ACOS, bift_ATAN, bift_ASINH, bift_ACOSH,
    bift_ATANH,
    bift_SIN, bift_COS, bift_TAN, bift_SINH, bift_COSH, bift_TANH,
    bift_RATIO, bift_PWL, bift_DERIV, bift_DERIVC, bift_VLENGTH2,
    bift_VLENGTH3, bift_DISTANCE2, bift_DISTANCE3,

    bift_WAVE,
    
    bift_GT, bift_ST, bift_GE, bift_SE, bift_EQ, bift_NEQ, bift_GT0, 
    bift_ST0, bift_GE0, bift_SE0, bift_EQ0, bift_NEQ0, bift_AND,
    bift_OR, bift_NOT,
    
    bift_JMP, bift_JGT, bift_JST, bift_JGE, bift_JSE, bift_JEQ, bift_JNEQ,
    bift_JGT0, bift_JST0, bift_JGE0, bift_JSE0, bift_JEQ0, bift_JNEQ0,
    
    bift_CPY, bift_CGT, bift_CST, bift_CGE, bift_CSE, bift_CEQ, bift_CNEQ,
    bift_CGT0, bift_CST0, bift_CGE0, bift_CSE0, bift_CEQ0, bift_CNEQ0,
    
    bift_TGT, bift_TST, bift_TGE, bift_TSE, bift_TEQ, bift_TNEQ,
    bift_TGT0, bift_TST0, bift_TGE0, bift_TSE0, bift_TEQ0, bift_TNEQ0,
    
    bift_CGTC, bift_CSTC, bift_CGEC, bift_CSEC, bift_CEQC, bift_CNEQC,
    bift_CGT0C, bift_CST0C, bift_CGE0C, bift_CSE0C, bift_CEQ0C, bift_CNEQ0C,

    bift_JMPR, bift_JGTR, bift_JSTR, bift_JGER, bift_JSER, bift_JEQR, bift_JNEQR,
    bift_JGT0R, bift_JST0R, bift_JGE0R, bift_JSE0R, bift_JEQ0R, bift_JNEQ0R,

    bift_CGTR, bift_CSTR, bift_CGER, bift_CSER, bift_CEQR, bift_CNEQR,
    bift_CGT0R, bift_CST0R, bift_CGE0R, bift_CSE0R, bift_CEQ0R, bift_CNEQ0R,

    bift_TGTR, bift_TSTR, bift_TGER, bift_TSER, bift_TEQR, bift_TNEQR,
    bift_TGT0R, bift_TST0R, bift_TGE0R, bift_TSE0R, bift_TEQ0R, bift_TNEQ0R,

    bift_CGTCR, bift_CSTCR, bift_CGECR, bift_CSECR, bift_CEQCR, bift_CNEQCR,
    bift_CGT0CR, bift_CST0CR, bift_CGE0CR, bift_CSE0CR, bift_CEQ0CR, bift_CNEQ0CR,

    bift_UNIT, bift_UNITT, bift_URAMP, bift_TIME, bift_DT, bift_FREQ,
    bift_RAIL,

    bift_LOAD, bift_LOADD, bift_LOADI, bift_LOADSTS, bift_STORE, bift_STORED,
    bift_INCD, bift_STORESTS,
    bift_ILOAD, bift_ILOADD, bift_ILOADI,bift_ILOADSTS,  bift_ISTORE, bift_ISTORED,
    bift_IINCD, bift_ISTORESTS,

    bift_HYS_1,

    biftSize
};


//***********************************************************************
inline rvt cutToPrint(rvt value) noexcept { return abs(value) < rvt(1e-15) ? rvt0 : value; }
inline cplx cutToPrint(cplx value) noexcept { return abs(value) < rvt(1e-15) ? cplx0 : value; }
//***********************************************************************
template<typename T>
inline T square(T value) { return value * value; }
inline rvt absSquare(cplx value) { return value.real() * value.real() + value.imag() * value.imag(); }
//***********************************************************************



//***********************************************************************
enum StreamInstructionType {
//***********************************************************************
    sitNothing = 0, sitCreate, sitSave,

    sitDefModelSubcircuit, sitDefModelController,

    sitComponentInstance, sitFunctionControlledComponentInstance, 
    sitSunredTree, sitSunredLevel, sitSunredReduction,

    sitMultigrid, sitMgLocals, sitMgLocalSimple, sitMgOneLocalSimple,
    sitMgRecursiveInstr, sitMgOneRecursiveInstr, sitMgFineCoarse,
    sitMgNodeInstruction, sitMgOne, sitMgComponentGroup,

    sitRails, sitRailValue, sitRailRange, sitPrintNode, sitNodeValue, 
    sitDefaultNodeParameter, sitParameterValue, sitComponentIndex,

    sitProbe, sitProbeNode, sitRun, sitUns, sitRvt,
    sitSet,

    sitFunction, sitFunctionCall, sitFunctionParID,

    sitEndInstruction
};


//***********************************************************************
enum ProbeType {
//***********************************************************************
    ptV, ptI, ptVSum, ptVAverage, ptISum, ptIAverage, ptSFIM, ptHXIM
};


//***********************************************************************
enum HFlagType {
//***********************************************************************
    hftDouble = 1, hftComplex = 2, hftI = 4
};


//***********************************************************************
enum waveType {
//***********************************************************************
    wtNone, wtSine, wtPulse, wtPWL 
};


//***********************************************************************
struct ExternalConnectionSizePack {
//***********************************************************************
    uns nXNodes = 0;
    uns nYNodes = 0;
    uns nANodes = 0;
    uns nONodes = 0;
    uns nParams = 0;
    uns nComponentT = 0;
    void zero() { nXNodes = nYNodes = nANodes = nONodes = nParams = nComponentT = 0; }
};


//***********************************************************************
struct InternalNodeSizePack {
//***********************************************************************
    uns nNNodes = 0;
    uns nBNodes = 0;
    void zero() { nNNodes = nBNodes = 0; }
};


//***********************************************************************
struct ReductionInstruction {
//***********************************************************************
    uns cell1Level = 0;
    uns cell1Index = 0;
    uns cell2Level = 0;
    uns cell2Index = 0;
};


//***********************************************************************
struct ParameterInstance {
//***********************************************************************
    SimpleInterfaceNodeID param; // if a parameter is forwarded, this is the index of the parameter in the input param list, otherwise 0
    rvt value = rvt0; // if a value is given, paramIndex=0
};


//***********************************************************************
enum AnalysisType {
//***********************************************************************
    atDC, atTimeStep, atAC, atTimeConst
};


//***********************************************************************
void bench_now(const std::string& what_happened);
void bench_print();
//***********************************************************************


//***********************************************************************
template<typename T>
inline bool vectorForcedSet(std::vector<T>& v, const T& x, size_t index) {
//***********************************************************************
    if (index < v.size()) {
        v[index] = x;
        return true;
    }
    else if (index == v.size()) {
        v.push_back(x);
        return false;
    }
    else {
        v.resize(index + 1); // zeros the new elements
        v[index] = x;
        return false;
    }
}


//***********************************************************************
template<typename T>
inline T& vectorForcedGet(std::vector<T>& v, size_t index) {
//***********************************************************************
    if (index > v.size()) {
        v.resize(index + 1); // zeros the new elements
    }
    else if (index == v.size()) {
        v.emplace_back(T());
    }
    return v[index];
}


//***********************************************************************
inline int strcmpC(const char* str1, const char* str2, uns code, uns& retCode) {
//***********************************************************************
    int res = strcmp(str1, str2);
    if (res == 0)
        retCode = code;
    return res;
}


//***********************************************************************
inline rvt& getRe(cplx& c) { return reinterpret_cast<rvt(&)[2]>(c)[0]; }
inline rvt& getIm(cplx& c) { return reinterpret_cast<rvt(&)[2]>(c)[1]; }
//***********************************************************************
   

//***********************************************************************
inline rvt realPower(rvt x, rvt y) noexcept {
//***********************************************************************
    if (x < 0.0 && y != std::trunc(y)) return 0.0;
    return std::pow(x, y);
}


//***********************************************************************
inline rvt realLog(rvt x) noexcept {
//***********************************************************************
    const rvt a = std::ldexp(1.0, -332);
    return x >= a ? std::log(x) : std::log(a) - 1.0 + x / a;
}


//***********************************************************************
struct DeepInterfaceNodeID {
//***********************************************************************
    SimpleInterfaceNodeID nodeID;
    std::vector<uns> componentID;
    bool isController = false;
};


//***********************************************************************
struct DefaultRailRange {
//***********************************************************************
    uns rail = 0;
    NodeVarType type = nvtNone;
    uns start_index = 0;
    uns stop_index = 0;
};


//***********************************************************************
struct ForcedNodeDef {
//***********************************************************************
    uns defaultRailIndex = 0;
    uns nodeStartIndex = 0;
    uns nodeStopIndex = 0;
    bool isExternal = false;
};


//***********************************************************************
struct RunData {
//***********************************************************************
    uns fullCircuitID = 0;
    AnalysisType analysisType = atDC;
    bool isInitial = false;
    bool isPre = false; // successive approximation
    bool isDT = false;  // TIMESTEP: T or DT
    bool isTau = false; // fTau is f or tau (f=1/(2*PI*TAU))
    bool isMultigrid = false;
    uns iterNumSPD = 0; // DC/TIMESTEP: number of iteration steps, if 0 => until convergence; TIMECONST: STEP PER DECADE
    uns steps = 1;
    rvt err = 0.0001;
    rvt fTauDtT = 1;
};


//***********************************************************************
struct ComponentIndex {
//***********************************************************************
    uns index = 0;
    bool isController = false;
    bool isForwarded = false;  // if true, isController is meaningless (we don't know what the sender function sent)
};


//***********************************************************************
struct SimulationToSaveData {
//***********************************************************************
    bool isSFIM = false;
    bool isHXIM = false;
    bool isRaw = false;
    bool isAppend = false;
    bool isTau = false;
    uns xy_k = 0;
    uns z_k = 0;
    uns hflags = 0;
    char gridId[33] = { '\0' };
    char runId[33] = { '\0' };
    AnalysisType analysisType = atDC;
    uns maxResultsPerRow = 100;
    rvt timeFreqValue = rvt0;
    rvt dtValue = rvt0;
    std::string fileName;
    std::vector<rvt> saveValuesDC;
    std::vector<cplx> saveValuesAC;
    SimulationToSaveData* next = nullptr;
};



//***********************************************************************
enum CDNodeType { cdntNone, cdntInternal, cdntExternal, cdntRail, cdntGnd, cdntGlobalVariable, cdntUnconnected };
struct CDNode { CDNodeType type = cdntNone; uns index = 0; }; // ! default type must be cdntNone!
enum CDParamType { cdptValue, cdptGlobalVariable, cdptParam, cdptInternalNode, cdptExternalNode };
struct CDParam { CDParamType type = CDParamType::cdptValue; uns index = 0; rvt value = rvt0; };
//***********************************************************************


//***********************************************************************
struct DeepCDNodeID {
//***********************************************************************
    CDNode nodeID;
    std::vector<uns> componentID;
    bool isController = false;
};


//***********************************************************************
struct PrintNodeDef {
//***********************************************************************
    CDNodeType type;
    uns nodeStartIndex = 0;
    uns nodeStopIndex = 0;
};


//#define HMG_DEBUGPRINT
//***********************************************************************


//***********************************************************************
}
//***********************************************************************


//***********************************************************************
#endif
//***********************************************************************
