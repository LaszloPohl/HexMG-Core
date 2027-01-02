//***********************************************************************
// HexMG component instance (cell) classes cpp
// Creation date:  2023. 01. 27.
// Creator:        Pohl László
//***********************************************************************


//***********************************************************************
#include "hmgComponent.h"
#include <limits>
#include <unordered_map>
#include <chrono>
#include "hmgOptimization.h"
#include "hmgMultigrid.hpp"
#include "hmgFieldConvergence.h"
#include "hmgPassiveCorrection.h"
#include "hmgMultigridSweep.h"
#include "hmgMultigridMix.h"
//***********************************************************************


//***********************************************************************
namespace nsHMG {
//***********************************************************************


//***********************************************************************
namespace {
double reducedDouble(double value) { return value; }
double reducedDouble(const xxt& value) { return hmg_to_double(value); }
bool nearReference(double value, const xxt& reference, double scale = 0) {
    const double ref = hmg_to_double(reference);
    return std::isfinite(value) && std::isfinite(ref) &&
        abs(xxt(value) - reference) <= xxt(1e-11) * std::max(std::abs(ref), scale);
}
bool matrixAgrees(const matrix<double>& value, const matrix<xxt>& reference) {
    if(value.get_row()!=reference.get_row() || value.get_col()!=reference.get_col()) return false;
    for(uns row=0;row<value.get_row();++row)for(uns col=0;col<value.get_col();++col)
        if(!nearReference(value.get_elem(row,col),reference.get_elem(row,col))) return false;
    return true;
}
bool vectorAgrees(const vektor<double>& value, const vektor<xxt>& reference, double scale) {
    if(value.size()!=reference.size()) return false;
    for(uns i=0;i<value.size();++i) if(!nearReference(value[i],reference[i],scale)) return false;
    return true;
}
double vectorScale(const vektor<xxt>& value) {
    double scale=0; for(uns i=0;i<value.size();++i) scale=std::max(scale,std::abs(hmg_to_double(value[i])));
    return scale;
}
}

void ComponentSubCircuit::forwsubsDC() {
// TO PARALLEL
//***********************************************************************
    for (auto& comp : components)
        if (comp->isEnabled) comp->forwsubs(true);
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
    if (model.solutionType == SolutionType::stFullMatrix) {
        if (!sfmrDC)
            allocForReductionDC();
        sfmrDC->forwsubs(); // Extended reference retained in this first validated implementation.
        useDoubleDC = false;
        if(sfmrDoubleDC) {
            try { sfmrDoubleDC->forwsubs(); }
            catch(const hmgExcept&) {
                if(optimization::precision==optimization::Precision::Double)throw;
                ++optimization::extendedFallbacks;
                sfmrDoubleDC=std::make_unique<TypedFullMatrixReductorDC<double>>(this);
                sfmrDoubleDC->alloc();
                return; // Extended reference succeeded; retry double on the next evaluation.
            }
            const double scale=std::max(vectorScale(sfmrDC->JA),vectorScale(sfmrDC->JB));
            useDoubleDC = matrixAgrees(sfmrDoubleDC->YRED,sfmrDC->YRED) &&
                matrixAgrees(sfmrDoubleDC->NZB,sfmrDC->NZB) && matrixAgrees(sfmrDoubleDC->NZBXA,sfmrDC->NZBXA) &&
                vectorAgrees(sfmrDoubleDC->JRED,sfmrDC->JRED,scale) &&
                vectorAgrees(sfmrDoubleDC->NZBJB,sfmrDC->NZBJB,vectorScale(sfmrDC->NZBJB));
            if(useDoubleDC) ++optimization::doubleSteps;
            else if(optimization::precision==optimization::Precision::Double)
                throw hmgExcept("LEVEL0 DOUBLE", "local reduction differs from the extended reference; use EXTENDED or AUTO");
            else ++optimization::extendedFallbacks;
        }
    }
    else if (model.solutionType == SolutionType::stSunRed)
        sunred.forwsubsDC();
}


//***********************************************************************
void ComponentSubCircuit::backsubsDC() {
// TO PARALLEL
// UA is input in subcircuits, it must be set with setV before calling its backsubs
//***********************************************************************
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
    if (model.solutionType == SolutionType::stFullMatrix) {
        if(useDoubleDC) {
            sfmrDC->backsubs(false);sfmrDoubleDC->backsubs(false);
            const double scale=std::max(vectorScale(sfmrDC->UA),vectorScale(sfmrDC->NZBJB));
            if(vectorAgrees(sfmrDoubleDC->UB,sfmrDC->UB,scale)) sfmrDoubleDC->commitValues();
            else if(optimization::precision==optimization::Precision::Double)
                throw hmgExcept("LEVEL0 DOUBLE", "local back substitution differs from the extended reference; use EXTENDED or AUTO");
            else { ++optimization::extendedFallbacks; sfmrDC->commitValues(); }
        } else sfmrDC->backsubs();
    }
    else if (model.solutionType == SolutionType::stSunRed)
        sunred.backsubsDC();
    for (auto& comp : components)
        if (comp->isEnabled) comp->backsubs(true);
}


//***********************************************************************
void ComponentSubCircuit::forwsubsAC() {
// TO PARALLEL
//***********************************************************************
    for (auto& comp : components)
        if (comp->isEnabled) comp->forwsubs(false);
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
    if (model.solutionType == SolutionType::stFullMatrix)
        sfmrAC->forwsubs();
    else if (model.solutionType == SolutionType::stSunRed)
        sunred.forwsubsAC();
}


//***********************************************************************
void ComponentSubCircuit::backsubsAC() {
// TO PARALLEL
// UA is input in subcircuits, it must be set with setV before calling its backsubs
//***********************************************************************
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
    if (model.solutionType == SolutionType::stFullMatrix)
        sfmrAC->backsubs();
    else if (model.solutionType == SolutionType::stSunRed)
        sunred.backsubsAC();
    for (auto& comp : components)
        if (comp->isEnabled) comp->backsubs(false);
}



//***********************************************************************
void ComponentSubCircuit::setONodeShifts(const ModelSubCircuit& model) {
//***********************************************************************
    ONodeShifts.clear();
    forwardedONodes = 0;

    cuns startOfONodes = model.getN_Start_Of_O_Nodes();
    cuns nONodes = model.getN_O_Nodes();
    if (nONodes == 0)
        return;

    auto setForwardeds = [&](const auto& componentsControllers) {
        for (const auto& compCtrl : componentsControllers) {
            const std::vector<CDNode>& nodesConnectedTo = compCtrl->def->nodesConnectedTo;
            const ComponentAndControllerModelBase& mod = *compCtrl->pModel;
            for (uns i = 0; i < mod.getN_O_Nodes(); ++i) {
                const CDNode& dest = nodesConnectedTo[mod.getN_Start_Of_O_Nodes() + i];
                if (dest.type != CDNodeType::cdntExternal || dest.index < startOfONodes || dest.index >= startOfONodes + nONodes)
                    continue;
                if (ONodeShifts.empty())
                    ONodeShifts.resize(nONodes, 0);
                uns & ONodeShifts_i = ONodeShifts[dest.index - startOfONodes];
                if (ONodeShifts_i == unsMax)
                    throw hmgExcept("ComponentSubCircuit::setONodeShifts", "Multiple writers for forwarded O%u", dest.index - startOfONodes);
                ONodeShifts_i = unsMax;
                ++forwardedONodes;
            }
        }
    };

    setForwardeds(components);
    setForwardeds(controllers);

    if (ONodeShifts.empty())
        return;

    // set non-forwardeds

    uns next = 0;
    for (uns& ONodeShifts_i : ONodeShifts)
        if (ONodeShifts_i != unsMax)
            ONodeShifts_i = next++;

    // A forwarded ONode cannot connect to an X or Y node

    for (const auto& comp : components) {
        const auto& mod = *comp->pModel;
        for (uns i = 0; i < mod.getN_X_Nodes() + mod.getN_Y_Nodes(); ++i) {
            const CDNode& dest = comp->def->nodesConnectedTo[i];
            if (dest.type == CDNodeType::cdntExternal && dest.index >= startOfONodes && dest.index < startOfONodes + nONodes && ONodeShift(dest.index - startOfONodes) == unsMax)
                throw hmgExcept("ComponentSubCircuit::setONodeShifts", "X or Y node connected to forwarded O%u", dest.index - startOfONodes);
        }
    }
}


//***********************************************************************
NodeVariable* ComponentAndControllerBase::getNodeVariableSimpleInterfaceNodeID(const SimpleInterfaceNodeID& nodeID) noexcept {
//***********************************************************************
    switch (nodeID.type) {
        case nvtNone: return nullptr;
        case nvtX: return getNode(nodeID.index);
        case nvtN: return getInternalNode(nodeID.index);
        case nvtY:
        case nvtA:
        case nvtO:
        case nvtB: {
            CDNode cdn;
            if (!pModel->SimpleInterfaceNodeIDToCDNode(cdn, nodeID))
                return nullptr;
            if (cdn.type == cdntExternal)
                return getNode(cdn.index);
            else if (cdn.type == cdntInternal)
                return getInternalNode(cdn.index);
            else
                return nullptr; // impossible
        }
        case nvtBG: {
            CircuitStorage& gc = CircuitStorage::getInstance();
            return gc.globalVariables[nodeID.index].get();
        }
        case nvtParam: return nullptr;
        case nvtRail: return &Rails::V[nodeID.index]->rail;
        case nvtGND: return &Rails::V[defaultNodeValueIndex].get()->rail;
        case nvtUnconnected: return nullptr;
        case nvtTime: return &SimControl::timeStepStop;
        case nvtDTime: return &SimControl::dt;
        case nvtFreq: return &SimControl::freq;
    }
    return nullptr;
}


//***********************************************************************
int HmgBuiltInFunction_Wave::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams) const noexcept {
//***********************************************************************
    uns functionBase = 1;
    switch (owner->getModel().modelType) {
        case ccmt_Function_Controlled_I_with_const_GD:  functionBase = 2; break;
        case ccmt_Function_Controlled_Node:             functionBase = 0; break;
        case ccmt_Function_Controlled_I_with_const_GMD: functionBase = 2; break;
        default:                                        functionBase = 1; break;
    }
    workField[index[0]] = getGeneratorValue(owner->def->params, functionBase);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_UNITT::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    workField[index[0]] = SimControl::timeStepStop.getValueDC() > rvt0 ? rvt1 : rvt0;
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_TIME::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    workField[index[0]] = SimControl::timeStepStop.getValueDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_DT::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    workField[index[0]] = SimControl::dt.getValueDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_FREQ::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    workField[index[0]] = SimControl::getFrequency();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_RAIL::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    workField[index[0]] = Rails::V[(uns)workField[index[2]]]->rail.getValueDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_LOAD::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(line.xSrc);
    if(nv != nullptr)
        workField[index[0]] = nv->getValueDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_LOADD::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(line.xSrc);
    if(nv != nullptr)
        workField[index[0]] = nv->getDDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_LOADI::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    if (line.xSrc.type == nvtX)
        workField[index[0]] = pComponentParams[0]->getCurrentDC(line.xSrc.index);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_LOADSTS::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(line.xSrc);
    if(nv != nullptr)
        workField[index[0]] = nv->getStepStartDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_STORE::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(line.xSrc);
    if(nv != nullptr)
        nv->setValueDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_STORED::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(line.xSrc);
    if(nv != nullptr)
        nv->setDDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_INCD::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(line.xSrc);
    if(nv != nullptr)
        nv->incDDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_STORESTS::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(line.xSrc);
    if(nv != nullptr)
        nv->setStepStartDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_ILOAD::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    SimpleInterfaceNodeID src = line.xSrc;
    src.index = (uns)(workField[index[2]] + 0.5);
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(src);
    if(nv != nullptr)
        workField[index[0]] = nv->getValueDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_ILOADD::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    SimpleInterfaceNodeID src = line.xSrc;
    src.index = (uns)(workField[index[2]] + 0.5);
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(src);
    if(nv != nullptr)
        workField[index[0]] = nv->getDDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_ILOADI::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    uns n = (uns)(workField[index[2]] + 0.5);
    if (line.xSrc.type == nvtX)
        workField[index[0]] = pComponentParams[0]->getCurrentDC(n);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_ILOADSTS::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    SimpleInterfaceNodeID src = line.xSrc;
    src.index = (uns)(workField[index[2]] + 0.5);
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(src);
    if(nv != nullptr)
        workField[index[0]] = nv->getStepStartDC();
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_ISTORE::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    SimpleInterfaceNodeID src = line.xSrc;
    src.index = (uns)(workField[index[2]] + 0.5);
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(src);
    if(nv != nullptr)
        nv->setValueDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_ISTORED::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    SimpleInterfaceNodeID src = line.xSrc;
    src.index = (uns)(workField[index[2]] + 0.5);
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(src);
    if(nv != nullptr)
        nv->setDDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_IINCD::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    SimpleInterfaceNodeID src = line.xSrc;
    src.index = (uns)(workField[index[2]] + 0.5);
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(src);
    if(nv != nullptr)
        nv->incDDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
int HmgBuiltInFunction_ISTORESTS::evaluate([[maybe_unused]] cuns* index, [[maybe_unused]] rvt* workField, [[maybe_unused]] ComponentAndControllerBase* owner, [[maybe_unused]] const LineDescription& line, [[maybe_unused]] ComponentAndControllerBase** pComponentParams)const noexcept {
//***********************************************************************
    SimpleInterfaceNodeID src = line.xSrc;
    src.index = (uns)(workField[index[2]] + 0.5);
    NodeVariable* nv = pComponentParams[0]->getNodeVariableSimpleInterfaceNodeID(src);
    if(nv != nullptr)
        nv->setStepStartDC(workField[index[0]]);
    return 0;
}


//***********************************************************************
bool CircuitStorage::processInstructions(IsInstruction*& first) {
//***********************************************************************
    bool isNotFinished = true;
    bool isImpossibleInstruction = false;
    while (first != nullptr) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing:                        break;
            case sitBatchController: {
                    auto* p=static_cast<IsBatchControllerInstruction*>(act);
                    if(p->circuit>=fullCircuitInstances.size()||!fullCircuitInstances[p->circuit].component)throw hmgExcept("BATCHCONTROLLER","Circuit must be created first");
                    auto& batches=fullCircuitInstances[p->circuit].batches;
                    for(const auto& b:batches)if(b->name==p->name)throw hmgExcept("BATCHCONTROLLER","Duplicate controller name: %.400s",p->name.c_str());
                    auto batch=std::make_unique<OpticalBatchController>(p->optical,p->nodes);batch->name=p->name;batch->level=p->level;batches.push_back(std::move(batch));
                }break;
            case sitCreate: {
                    IsCreateInstruction* pAct = static_cast<IsCreateInstruction*>(act);
                    createFullCircuit(pAct->modelID, pAct->GND, pAct->fullCircuitIndex);
                    fullCircuitInstances[pAct->fullCircuitIndex].component->resetNodes(true);
                    printf("Circuit created: %u components.\n", SimControl::nComponents.load());
                }
                break;
            case sitSave: {
                    IsSaveInstruction* pAct = static_cast<IsSaveInstruction*>(act);
                    std::vector<uns> probeIndex;
                    processSaveInstructions(first, probeIndex);
                    save(pAct->isSFIM, pAct->isHXIM, pAct->isRaw, pAct->isAppend, pAct->maxResultsPerRow, pAct->fileName, probeIndex);
                }
                break;
            case sitDefModelSubcircuit: {
                    IsDefModelSubcircuitInstruction* pAct = static_cast<IsDefModelSubcircuitInstruction*>(act);
                    
                    if (pAct->isReplace) {
                        ModelSubCircuit* ms = static_cast<ModelSubCircuit*>(models[pAct->index].get());
                        uns version = ms->version + 1;
                        models[pAct->index] = std::make_unique<ModelSubCircuit>(ms->externalNs, ms->internalNs, ms->solutionType != SolutionType::stFullMatrix, ms->solutionType, ms->srTreeInstructions);
                        ms = static_cast<ModelSubCircuit*>(models[pAct->index].get());
                        ms->version = version;
                    }
                    else {
                        if (pAct->index == models.size()) {
                            models.push_back(std::make_unique<ModelSubCircuit>(pAct->externalNs, pAct->internalNs,
                                pAct->solutionType != SolutionType::stFullMatrix, pAct->solutionType, pAct->solutionType == SolutionType::stSunRed ? sunredTrees[pAct->solutionDescriptionIndex].get() : nullptr));
                        }
                        else {
                            if (pAct->index > models.size())
                                models.resize(pAct->index + 1);
                            models[pAct->index] = std::make_unique<ModelSubCircuit>(pAct->externalNs, pAct->internalNs,
                                pAct->solutionType != SolutionType::stFullMatrix, pAct->solutionType, pAct->solutionType == SolutionType::stSunRed ? sunredTrees[pAct->solutionDescriptionIndex].get() : nullptr);
                        }
                    }

                    ModelSubCircuit* ms = static_cast<ModelSubCircuit*>(models[pAct->index].get());

                    ms->processInstructions(first);
                }
                break;
            case sitDefModelController: {
                    IsDefModelControllerInstruction* pAct = static_cast<IsDefModelControllerInstruction*>(act);

                    std::vector<DefaultNodeParameter> defaultNodeValues;
                    std::vector<uns> functionComponentParams;
                    NodeConnectionInstructions functionSources;

                    defaultNodeValues.reserve(pAct->nDefaultNodeValues);
                    for (uns i = 0; i < pAct->nDefaultNodeValues; i++) {
                        if (first == nullptr)
                            throw hmgExcept("CircuitStorage::processInstructions", "The instruction stream has ended during MODEL CONTROLLER definition.");
                        IsInstruction* fact = first;
                        first = first->next;
                        if (fact->instruction != sitDefaultNodeParameter)
                            throw hmgExcept("CircuitStorage::processInstructions", "CONTROLLER => default node parameter expected %u arrived", (uns)fact->instruction);
                        IsDefaultNodeParameterInstruction* pfAct = static_cast<IsDefaultNodeParameterInstruction*>(fact);
                        if (pfAct->nodePar.nodeID.type != nvtA && pfAct->nodePar.nodeID.type != nvtB)
                            throw hmgExcept("CircuitStorage::processInstructions", "CONTROLLER => default node value: A or B expected, %u arrived", (uns)pfAct->nodePar.nodeID.type);
                        defaultNodeValues.push_back(pfAct->nodePar);

                        delete fact;
                    }

                    functionComponentParams.reserve(pAct->nFunctionComponentParams);
                    for (uns i = 0; i < pAct->nFunctionComponentParams; i++) {
                        if (first == nullptr)
                            throw hmgExcept("CircuitStorage::processInstructions", "The instruction stream has ended during MODEL CONTROLLER definition.");
                        IsInstruction* fact = first;
                        first = first->next;
                        if (fact->instruction != sitUns)
                            throw hmgExcept("CircuitStorage::processInstructions", "CONTROLLER => function component parameter expected %u arrived", (uns)fact->instruction);
                        IsUnsInstruction* pfAct = static_cast<IsUnsInstruction*>(fact);
                        functionComponentParams.push_back(pfAct->data);

                        delete fact;
                    }

                    functionSources.load.reserve(pAct->nFunctionParamsLoad);
                    for (uns i = 0; i < pAct->nFunctionParamsLoad; i++) {
                        if (first == nullptr)
                            throw hmgExcept("CircuitStorage::processInstructions", "The instruction stream has ended during MODEL CONTROLLER definition.");
                        IsInstruction* fact = first;
                        first = first->next;
                        if (fact->instruction != sitNodeValue)
                            throw hmgExcept("CircuitStorage::processInstructions", "CONTROLLER => LOAD parameter expected %u arrived", (uns)fact->instruction);
                        IsNodeValueInstruction* pfAct = static_cast<IsNodeValueInstruction*>(fact);
                        NodeConnectionInstructions::ConnectionInstruction src;
                        if (pfAct->nodeID.type == nvtParam)
                            src.nodeOrVarType = NodeConnectionInstructions::sParam;
                        else if (pfAct->nodeID.type == nvtA)
                            src.nodeOrVarType = pfAct->nodeID.isStepStart ? NodeConnectionInstructions::sExternalNodeStepstart : NodeConnectionInstructions::sExternalNodeValue;
                        else if (pfAct->nodeID.type == nvtB)
                            src.nodeOrVarType = pfAct->nodeID.isStepStart ? NodeConnectionInstructions::sMVarStepstart : NodeConnectionInstructions::sMVarValue;
                        else if (pfAct->nodeID.type != nvtNone)
                            throw hmgExcept("CircuitStorage::processInstructions", "CONTROLLER LOAD => parameter, external control node, local var or - expected, %u arrived", (uns)pfAct->nodeID.type);
                        // a controller can only have control input nodes and output nodes as external nodes, no internal nodes
                        src.nodeOrVarIndex = pfAct->nodeID.index;
                        src.functionParamIndex = i == 0 ? 0 : i + 1; // there is return parameter
                        if (pfAct->nodeID.type != nvtNone)
                            functionSources.load.push_back(src);

                        delete fact;
                    }

                    functionSources.store.reserve(pAct->nFunctionParamsStore);
                    for (uns i = 0; i < pAct->nFunctionParamsStore; i++) {
                        if (first == nullptr)
                            throw hmgExcept("CircuitStorage::processInstructions", "The instruction stream has ended during MODEL CONTROLLER definition.");
                        IsInstruction* fact = first;
                        first = first->next;
                        if (fact->instruction != sitNodeValue)
                            throw hmgExcept("CircuitStorage::processInstructions", "CONTROLLER => STORE parameter expected %u arrived", (uns)fact->instruction);
                        IsNodeValueInstruction* pfAct = static_cast<IsNodeValueInstruction*>(fact);
                        NodeConnectionInstructions::ConnectionInstruction dest;
                        if (pfAct->nodeID.type == nvtA)
                            dest.nodeOrVarType = NodeConnectionInstructions::sExternalNodeValue;
                        else if (pfAct->nodeID.type == nvtB)
                            dest.nodeOrVarType = NodeConnectionInstructions::sMVarValue;
                        else if (pfAct->nodeID.type != nvtNone)
                            throw hmgExcept("CircuitStorage::processInstructions", "CONTROLLER STORE => A node, V var or - expected, %u arrived", (uns)pfAct->nodeID.type);
                        // a controller can only have control input nodes and output nodes as external nodes, no internal nodes
                        dest.nodeOrVarIndex = pfAct->nodeID.index;
                        dest.functionParamIndex = i == 0 ? 0 : i + 1; // there is return parameter
                        if (pfAct->nodeID.type != nvtNone)
                            functionSources.store.push_back(dest);

                        delete fact;
                    }

                    CircuitStorage& gc = CircuitStorage::getInstance();

                    HmgFunction* fu = pAct->functionType != biftCustom
                        ? HgmFunctionStorage::builtInFunctions[pAct->functionType].get()
                        : gc.functions[pAct->functionCustomIndex].get();

                    if (pAct->isReplace) {
                        [[maybe_unused]] ModelController* mc = static_cast<ModelController*>(models[pAct->index].get());
                        models[pAct->index] = std::make_unique<ModelController>(pAct->externalNs, pAct->internalNs.nBNodes, std::move(defaultNodeValues), 
                            std::move(functionSources), std::move(functionComponentParams), fu);
                    }
                    else {
                        if (pAct->index == models.size()) {
                            models.push_back(std::make_unique<ModelController>(pAct->externalNs, pAct->internalNs.nBNodes, std::move(defaultNodeValues),
                                std::move(functionSources), std::move(functionComponentParams), fu));
                        }
                        else {
                            if (pAct->index > models.size())
                                models.resize(pAct->index + 1);
                            models[pAct->index] = std::make_unique<ModelController>(pAct->externalNs, pAct->internalNs.nBNodes, std::move(defaultNodeValues),
                                std::move(functionSources), std::move(functionComponentParams), fu);
                        }
                    }
                    
                    delete act;
                    
                    if (first == nullptr)
                        throw hmgExcept("CircuitStorage::processInstructions", "The instruction stream has ended during MODEL CONTROLLER definition.");
                    
                    act = first;
                    first = first->next;
                    if (act->instruction != sitEndInstruction)
                        throw hmgExcept("CircuitStorage::processInstructions", "END CONTROLLER instruction expected, %u arrived", (uns)act->instruction);
                    
                    IsEndDefInstruction* pActe = static_cast<IsEndDefInstruction*>(act);
                    
                    if (pActe->whatEnds != sitDefModelController)
                        throw hmgExcept("CircuitStorage::processInstructions", "illegal ending instruction type (%u) in CONTROLLER definition", pActe->whatEnds);
                }
                break;
            case sitComponentInstance:              isImpossibleInstruction = true; break;
            case sitFunctionControlledComponentInstance: isImpossibleInstruction = true; break;
            case sitSunredTree: {
                    IsDefSunredInstruction* pAct = static_cast<IsDefSunredInstruction*>(act);

                    // pAct->isReplace can be ignored

                    if (pAct->index == sunredTrees.size()) {
                        sunredTrees.push_back(std::make_unique<hmgSunred::ReductionTreeInstructions>());
                    }
                    else  {
                        if (pAct->index > sunredTrees.size())
                            sunredTrees.resize(pAct->index + 1);
                        sunredTrees[pAct->index] = std::make_unique<hmgSunred::ReductionTreeInstructions>();
                    }

                    sunredTrees[pAct->index]->data.resize(pAct->levels);

                    processSunredTreeInstructions(first, pAct->index);
                }
                break;
            case sitSunredLevel:                    isImpossibleInstruction = true; break;
            case sitSunredReduction:                isImpossibleInstruction = true; break;
            case sitMultigrid: {
                    IsDefMultigridInstruction* pAct = static_cast<IsDefMultigridInstruction*>(act);

                    if (pAct->index == multiGrids.size()) {
                        multiGrids.push_back(std::make_unique<hmgMultigrid>());
                    }
                    else {
                        if (pAct->index > multiGrids.size())
                            multiGrids.resize(pAct->index + 1);
                        multiGrids[pAct->index] = std::make_unique<hmgMultigrid>();
                    }

                    multiGrids[pAct->index]->localNodeRestrictionTypes.reserve(pAct->nLocalNodeRestrictionTypes);
                    multiGrids[pAct->index]->localNodeProlongationTypes.reserve(pAct->nLocalNodeProlongationTypes);
                    multiGrids[pAct->index]->levels.reserve(pAct->nLevels);

                    processMultigridInstructions(first, pAct->index);
                }
                break;
            case sitMgLocals:                       isImpossibleInstruction = true; break;
            case sitMgLocalSimple:                  isImpossibleInstruction = true; break;
            case sitMgOneLocalSimple:               isImpossibleInstruction = true; break;
            case sitMgRecursiveInstr:               isImpossibleInstruction = true; break;
            case sitMgOneRecursiveInstr:            isImpossibleInstruction = true; break;
            case sitMgFineCoarse:                   isImpossibleInstruction = true; break;
            case sitMgNodeInstruction:              isImpossibleInstruction = true; break;
            case sitMgOne:                          isImpossibleInstruction = true; break;
            case sitMgComponentGroup:               isImpossibleInstruction = true; break;
            case sitRails: {
                    IsDefRailsInstruction* pAct = static_cast<IsDefRailsInstruction*>(act);
                    Rails::resize(pAct->rails + 1);
                    processRailsInstructions(first);
                    Rails::reset();
                }
                break;
            case sitRailValue:                      isImpossibleInstruction = true; break;
            case sitRailRange:                      isImpossibleInstruction = true; break;
            case sitPrintNode:                      isImpossibleInstruction = true; break;
            case sitNodeValue:                      isImpossibleInstruction = true; break;
            case sitDefaultNodeParameter:           isImpossibleInstruction = true; break;
            case sitParameterValue:                 isImpossibleInstruction = true; break;
            case sitComponentIndex:                 isImpossibleInstruction = true; break;
            case sitProbe: {
                    IsProbeInstruction* pAct = static_cast<IsProbeInstruction*>(act);
                    if (pAct->probeIndex == probes.size()) {
                        probes.push_back(std::make_unique<Probe>(Probe()));
                    }
                    else {
                        if (pAct->probeIndex > probes.size())
                            probes.resize(pAct->probeIndex + 1);
                        probes[pAct->probeIndex] = std::make_unique<Probe>(Probe());
                    }
                    probes[pAct->probeIndex]->probeType = (ProbeType)pAct->probeType;
                    probes[pAct->probeIndex]->fullCircuitID = pAct->fullCircuitID;
                    probes[pAct->probeIndex]->xy_k = pAct->xy_k;
                    probes[pAct->probeIndex]->z_k = pAct->z_k;
                    probes[pAct->probeIndex]->hflags = pAct->hflags;
                    strcpy_s(probes[pAct->probeIndex]->gridId, pAct->gridId);
                    strcpy_s(probes[pAct->probeIndex]->runId, pAct->runId);
                    probes[pAct->probeIndex]->nodes.reserve(pAct->nNodes);
                    processProbesInstructions(first, pAct->probeIndex);
                }
                break;
            case sitProbeNode:                      isImpossibleInstruction = true; break;
            case sitRun: {
                    for(const auto& rule:optimization::functionDerivatives)
                        if(!rule.bound)throw hmgExcept("FUNCTION_DERIVATIVE","Function not yet defined: %s / %s",rule.name.c_str(),rule.derivative.c_str());
                    IsRunInstruction* pAct = static_cast<IsRunInstruction*>(act);
                    const auto& run=pAct->data;
                    if(run.isMultigrid){for(const auto& circuit:fullCircuitInstances)if(!circuit.batches.empty())throw hmgExcept("BATCHCONTROLLER","Multigrid batch-controller scheduling is not implemented");}
                    else if((run.analysisType==atAC||run.analysisType==atTimeConst)&&!fullCircuitInstances.at(run.fullCircuitID).batches.empty())
                        throw hmgExcept("BATCHCONTROLLER","This type has no AC linearization; use the optical circuit export");
                    if (pAct->data.steps == 1) {
                        sim.run(pAct->data);
                    }
                    else {
                        if (first == nullptr || first->instruction != sitSave)
                            throw hmgExcept("CircuitStorage::processInstructions", ".RUN STEPS requires a following .SAVE RAW");
                        std::unique_ptr<IsSaveInstruction> pNext(static_cast<IsSaveInstruction*>(first));
                        first = first->next;
                        if (!pNext->isRaw || pNext->isSFIM || pNext->isHXIM)
                            throw hmgExcept("CircuitStorage::processInstructions", ".RUN STEPS requires RAW output");
                        std::vector<uns> probeIndex;
                        processSaveInstructions(first, probeIndex);
                        for (uns i = 0; i < pAct->data.steps; i++) {
                            sim.run(pAct->data);
                            pAct->data.isInitial = false;
                            save(false, false, true, pNext->isAppend || i != 0, pNext->maxResultsPerRow, pNext->fileName, probeIndex);
                        }
                    }
                }
                break;
            case sitUns:                            isImpossibleInstruction = true; break;
            case sitRvt:                            isImpossibleInstruction = true; break;
            case sitSet: {
                    IsSetInstruction* pAct = static_cast<IsSetInstruction*>(act);
                    if (pAct->nodeID.nodeID.type == nvtBG) {
                        NodeVariable* poi = vectorForcedGet(globalVariables, pAct->nodeID.nodeID.index).get();
                        if (poi == nullptr) {
                            globalVariables[pAct->nodeID.nodeID.index] = std::unique_ptr<NodeVariable>(new NodeVariable);
                            poi = globalVariables[pAct->nodeID.nodeID.index].get();
                            poi->setDefaultValueIndex(0, true);
                            poi->setId(pAct->nodeID.nodeID.index, 0, 0, 0);
                        }
                        poi->setValueDC(pAct->value);
                    }
                    else if (pAct->nodeID.nodeID.type == nvtX || pAct->nodeID.nodeID.type == nvtY || pAct->nodeID.nodeID.type == nvtA || pAct->nodeID.nodeID.type == nvtO || pAct->nodeID.nodeID.type == nvtN || pAct->nodeID.nodeID.type == nvtB) {
                        if (pAct->nodeID.componentID.size() == 0)
                            throw hmgExcept("CircuitStorage::processInstructions", ".SET: missing full circuit ID");
                        if(pAct->nodeID.componentID[0] >= fullCircuitInstances.size())
                            throw hmgExcept("CircuitStorage::processInstructions", ".SET: invalid full circuit ID (%u)", pAct->nodeID.componentID[0]);
                        ComponentSubCircuit* subckt = fullCircuitInstances[pAct->nodeID.componentID[0]].component.get();
                        if (pAct->nodeID.isController) {
                            for (uns i = 1; i < pAct->nodeID.componentID.size() - 1; i++) {
                                if (subckt->components.size() <= pAct->nodeID.componentID[i])
                                    throw hmgExcept("CircuitStorage::processInstructions", ".SET: invalid component index (%u), the subcircuit contains only %u components.",
                                        pAct->nodeID.componentID[i], (uns)subckt->components.size());
                                subckt = dynamic_cast<ComponentSubCircuit*>(subckt->components[pAct->nodeID.componentID[i]].get());
                                if (subckt == nullptr)
                                    throw hmgExcept("CircuitStorage::processInstructions", ".SET: only subcircuits can have internal variables");
                            }
                            if (subckt->controllers.size() <= pAct->nodeID.componentID.back())
                                throw hmgExcept("CircuitStorage::processInstructions", ".SET: invalid controller index (%u), the subcircuit contains only %u components.",
                                    pAct->nodeID.componentID.back(), (uns)subckt->components.size());
                            Controller* ctrl = static_cast<Controller*>(subckt->controllers[pAct->nodeID.componentID.back()].get());
                            cuns index = pAct->nodeID.nodeID.index;
                            if (pAct->nodeID.nodeID.type == nvtB) {
                                if (ctrl->mVars.size() <= index)
                                    throw hmgExcept("CircuitStorage::processInstructions", ".SET: trying to set a non-existent internal node (%u)", pAct->nodeID.nodeID.index);
                                ctrl->mVars[index].setValueDC(pAct->value);
                            }
                            else if (pAct->nodeID.nodeID.type == nvtA) {
                                if (ctrl->externalNodes.size() <= index)
                                    throw hmgExcept("CircuitStorage::processInstructions", ".SET: trying to set a non-existent external node (%u)", pAct->nodeID.nodeID.index);
                                ctrl->externalNodes[index]->setValueDC(pAct->value);
                            }
                            else
                                throw hmgExcept("CircuitStorage::processInstructions", ".SET: only A and B nodes can be set of a controller.");
                        }
                        else {
                            for (uns i = 1; i < pAct->nodeID.componentID.size(); i++) {
                                if (subckt->components.size() <= pAct->nodeID.componentID[i])
                                    throw hmgExcept("CircuitStorage::processInstructions", ".SET: invalid component index (%u), the subcircuit contains only %u components.",
                                        pAct->nodeID.componentID[i], (uns)subckt->components.size());
                                subckt = dynamic_cast<ComponentSubCircuit*>(subckt->components[pAct->nodeID.componentID[i]].get());
                                if (subckt == nullptr)
                                    throw hmgExcept("CircuitStorage::processInstructions", ".SET: only subcircuits can have internal variables");
                            }
                            CDNode cdn;
                            subckt->pModel->SimpleInterfaceNodeIDToCDNode(cdn, pAct->nodeID.nodeID);
                            if (cdn.type == cdntExternal) {
                                subckt->externalNodes[cdn.index]->setValueDC(pAct->value);
                            }
                            else if (cdn.type == cdntInternal) {
                                subckt->internalNodesAndVars[cdn.index].setValueDC(pAct->value);
                            }
                            else
                                throw hmgExcept("CircuitStorage::processInstructions", ".SET: program error: impossible code route");
                        }
                    }
                    else
                        throw hmgExcept("CircuitStorage::processInstructions", ".SET: only B nodes can be set.");
                }
                break;
            case sitFunction: {
                    IsFunctionInstruction* pAct = static_cast<IsFunctionInstruction*>(act);
                    processFunctionInstructions(first, pAct->functionIndex, pAct->nComponentPars, pAct->nParams, pAct->nVars, pAct->nCallInstructions);
                }
                break;
            case sitFunctionCall:                   isImpossibleInstruction = true; break;
            case sitFunctionParID:                  isImpossibleInstruction = true; break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitNothing)
                        throw hmgExcept("CircuitStorage::processInstructions", "illegal ending instruction type (%u) in global level", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("CircuitStorage::processInstructions", "unknown instruction type (%u)", act->instruction);
        }
        if(isImpossibleInstruction)
            throw hmgExcept("CircuitStorage::processInstructions", "%u is not a global instruction", act->instruction);
        delete act;
        if(!isNotFinished && first != nullptr)
            throw hmgExcept("CircuitStorage::processInstructions", "instruction after End Simulation instruction");
    }
    return isNotFinished;
}


//***********************************************************************
void CircuitStorage::processSunredTreeInstructions(IsInstruction*& first, uns currentTree) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("CircuitStorage::processSunredTreeInstructions", "The instruction stream has ended during sunred tree definition.");
    uns currentLevel = unsMax, nReductions = 0;
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        if (act->instruction != sitSunredReduction && currentLevel != unsMax) {
            if(nReductions != sunredTrees[currentTree]->data[currentLevel].size())
                throw hmgExcept("CircuitStorage::processSunredTreeInstructions", "Not enough or too many reductions in Tree %u Level %u (%u expected, %u arrived)", 
                    currentTree, currentLevel, nReductions, (uns)sunredTrees[currentTree]->data[currentLevel].size());
        }
        switch (act->instruction) {
            case sitNothing: break;
            case sitSunredLevel: {//instr.data[0].resize(2);
                    IsDefSunredLevelInstruction* pAct = static_cast<IsDefSunredLevelInstruction*>(act);
                    if(pAct->level == 0 || pAct->level > sunredTrees[currentTree]->data.size())
                        throw hmgExcept("CircuitStorage::processSunredTreeInstructions", "illegal destination level (%u)", pAct->level);
                    currentLevel = pAct->level - 1;
                    nReductions = pAct->nReductions;
                    sunredTrees[currentTree]->data[currentLevel].reserve(nReductions);
                }
                break;
            case sitSunredReduction: {//instr.data[0][0] = { 0, 1, 0, 2 };
                    IsDefSunredReductionInstruction* pAct = static_cast<IsDefSunredReductionInstruction*>(act);
                    sunredTrees[currentTree]->data[currentLevel].push_back(pAct->reduction);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitSunredTree)
                        throw hmgExcept("CircuitStorage::processSunredTreeInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("CircuitStorage::processSunredTreeInstructions", "%u is not a sunred tree instruction", act->instruction);
        }
        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("CircuitStorage::processSunredTreeInstructions", "The instruction stream has ended during sunred tree definition.");
    }
}


//***********************************************************************
void CircuitStorage::processMultigridInstructions(IsInstruction*& first, uns currentMg) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("CircuitStorage::processMultigridInstructions", "The instruction stream has ended during multigrid definition.");
    hmgMultigrid& mg = *multiGrids[currentMg];
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitMgLocals: {
                    IsDefMultigridLocalProlongationOrRestrictionInstructionsInstruction* pAct = static_cast<IsDefMultigridLocalProlongationOrRestrictionInstructionsInstruction*>(act);
                    
                    if (pAct->isRestrict) {
                        if (pAct->index == mg.localNodeRestrictionTypes.size()) {
                            mg.localNodeRestrictionTypes.push_back(LocalProlongationOrRestrictionInstructions());
                        }
                        else {
                            if (pAct->index > mg.localNodeRestrictionTypes.size())
                                mg.localNodeRestrictionTypes.resize(pAct->index + 1);
                            mg.localNodeRestrictionTypes[pAct->index] = LocalProlongationOrRestrictionInstructions();
                        }
                    }
                    else {
                        if (pAct->index == mg.localNodeProlongationTypes.size()) {
                            mg.localNodeProlongationTypes.push_back(LocalProlongationOrRestrictionInstructions());
                        }
                        else {
                            if (pAct->index > mg.localNodeProlongationTypes.size())
                                mg.localNodeProlongationTypes.resize(pAct->index + 1);
                            mg.localNodeProlongationTypes[pAct->index] = LocalProlongationOrRestrictionInstructions();
                        }
                    }
                    
                    LocalProlongationOrRestrictionInstructions& instr = pAct->isRestrict ? mg.localNodeRestrictionTypes[pAct->index] : mg.localNodeProlongationTypes[pAct->index];

                    instr.destComponentsNodes.clear();
                    instr.deepDestComponentNodes.clear();
                    instr.destComponentsNodes.reserve(pAct->nSimpleNodes);
                    instr.deepDestComponentNodes.reserve(pAct->nDeepNodes);

                    instr.processInstructions(first);
                }
                break;
            case sitMgFineCoarse: {
                    IsDefMultigridFineCoarseConnectionInstruction* pAct = static_cast<IsDefMultigridFineCoarseConnectionInstruction*>(act);
                    mg.levels.push_back(FineCoarseConnectionDescription());
                    FineCoarseConnectionDescription& fccd = mg.levels.back();

                    fccd.indexFineFullCircuit = pAct->indexFineFullCircuit;
                    fccd.indexCoarseFullCircuit = pAct->indexCoarseFullCircuit;
                    fccd.componentGroups.clear();
                    fccd.globalNodeRestrictions.clear();
                    fccd.globalNodeProlongations.clear();
                    fccd.componentGroups.reserve(pAct->nComponentGroups);
                    fccd.globalNodeRestrictions.reserve(pAct->nGlobalNodeRestrictions);
                    fccd.globalNodeProlongations.reserve(pAct->nGlobalNodeProlongations);

                    fccd.processInstructions(first);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitMultigrid)
                        throw hmgExcept("CircuitStorage::processMultigridInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("CircuitStorage::processMultigridInstructions", "%u is not a multigrid instruction", act->instruction);
        }

        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("CircuitStorage::processMultigridInstructions", "The instruction stream has ended during multigrid definition.");
    }
}


//***********************************************************************
void LocalProlongationOrRestrictionInstructions::processInstructions(IsInstruction*& first) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitMgLocalSimple: {
                    IsDefMgLocalNodeInstruction* pAct = static_cast<IsDefMgLocalNodeInstruction*>(act);
                    destComponentsNodes.emplace_back(LocalNodeInstruction());
                    LocalNodeInstruction& instr = destComponentsNodes.back();
                    instr.destIndex = pAct->destIndex;
                    instr.nodeID = pAct->nodeID;
                    instr.instr.reserve(pAct->nInstructions);
                    cuns nInstructions = pAct->nInstructions;

                    delete act;
                    if (first == nullptr)
                        throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");
                    
                    act = first;
                    first = first->next;
                    while (act->instruction == sitMgOneLocalSimple) {
                        IsDefMgOneLocalNodeInstruction* qAct = static_cast<IsDefMgOneLocalNodeInstruction*>(act);
                        instr.instr.push_back({ qAct->isDestLevel, qAct->srcIndex, qAct->nodeID, qAct->weight });
                        delete act;
                        if (first == nullptr)
                            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");
                        act = first;
                        first = first->next;
                    }
                    if (act->instruction == sitEndInstruction) {
                        IsEndDefInstruction* qAct = static_cast<IsEndDefInstruction*>(act);
                        if (qAct->whatEnds != sitMgLocalSimple)
                            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "illegal ending instruction type (%u)", qAct->whatEnds);
                        if(instr.instr.size() != nInstructions)
                            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u instruction expected, %u arrived", nInstructions, (uns)instr.instr.size());
                    }
                    else
                        throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u is not a local restriction / prolongation instruction", act->instruction);
                }
                break;
            case sitMgRecursiveInstr: {
                    IsDefMgRecursiveInstruction* pAct = static_cast<IsDefMgRecursiveInstruction*>(act);
                    deepDestComponentNodes.emplace_back(RecursiveInstruction());
                    RecursiveInstruction& instr = deepDestComponentNodes.back();
                    instr.nodeID.nodeID = pAct->nodeID;
                    instr.nodeID.componentID.reserve(pAct->compDepth);
                    instr.instr.reserve(pAct->nInstr);
                    cuns nInstructions = pAct->nInstr;
                    cuns compDepth = pAct->compDepth;

                    delete act;
                    if (first == nullptr)
                        throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");

                    act = first;
                    first = first->next;
                    while (act->instruction == sitMgOneRecursiveInstr || act->instruction == sitUns) {
                        if (act->instruction == sitMgOneRecursiveInstr) {
                            IsDefMgOneRecursiveInstruction* qAct = static_cast<IsDefMgOneRecursiveInstruction*>(act);
                            instr.instr.emplace_back(OneRecursiveInstruction());
                            OneRecursiveInstruction& one = instr.instr.back();
                            one.isDestLevel = qAct->isDestLevel;
                            one.weight = qAct->weight;
                            one.nodeID.nodeID = qAct->nodeID;
                            one.nodeID.componentID.reserve(qAct->compDepth);
                            cuns oneCompDept = qAct->compDepth;

                            delete act;
                            if (first == nullptr)
                                throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");

                            act = first;
                            first = first->next;
                            while (act->instruction == sitUns) {
                                IsUnsInstruction* rAct = static_cast<IsUnsInstruction*>(act);
                                one.nodeID.componentID.push_back(rAct->data);
                                delete act;
                                if (first == nullptr)
                                    throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");
                                act = first;
                                first = first->next;
                            }
                            if (act->instruction == sitEndInstruction) {
                                IsEndDefInstruction* rAct = static_cast<IsEndDefInstruction*>(act);
                                if (rAct->whatEnds != sitMgRecursiveInstr)
                                    throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "illegal ending instruction type (%u)", rAct->whatEnds);
                                if (one.nodeID.componentID.size() != oneCompDept)
                                    throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u component depth expected, %u arrived", oneCompDept, (uns)one.nodeID.componentID.size());
                            }
                            else
                                throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u is not a local restriction / prolongation instruction", act->instruction);
                        }
                        else {
                            IsUnsInstruction* qAct = static_cast<IsUnsInstruction*>(act);
                            instr.nodeID.componentID.push_back(qAct->data);
                            delete act;
                            if (first == nullptr)
                                throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");
                            act = first;
                            first = first->next;
                        }
                    }
                    if (act->instruction == sitEndInstruction) {
                        IsEndDefInstruction* qAct = static_cast<IsEndDefInstruction*>(act);
                        if (qAct->whatEnds != sitMgRecursiveInstr)
                            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "illegal ending instruction type (%u)", qAct->whatEnds);
                        if (instr.instr.size() != nInstructions)
                            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u instruction expected, %u arrived", nInstructions, (uns)instr.instr.size());
                        if (instr.nodeID.componentID.size() != compDepth)
                            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u component depth expected, %u arrived", compDepth, (uns)instr.nodeID.componentID.size());
                    }
                    else
                        throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u is not a local restriction / prolongation instruction", act->instruction);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitMgLocals)
                        throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "%u is not a local restriction / prolongation instruction", act->instruction);
        }

        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("LocalProlongationOrRestrictionInstructions::processInstructions", "The instruction stream has ended during multigrid definition.");
    }
}


//***********************************************************************
void FineCoarseConnectionDescription::processInstructions(IsInstruction*& first) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "The instruction stream has ended during multigrid definition.");
    CircuitStorage& gc = CircuitStorage::getInstance();
    InternalNodeSizePack dummyInternalPack;
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitMgNodeInstruction: {
                    IsDefMgNodeInstruction* pAct = static_cast<IsDefMgNodeInstruction*>(act);
                    
                    if (pAct->isRestrict)
                        globalNodeRestrictions.emplace_back(NodeInstruction());
                    else
                        globalNodeProlongations.emplace_back(NodeInstruction());
                    NodeInstruction& instr = pAct->isRestrict ? globalNodeRestrictions.back() : globalNodeProlongations.back();

                    ComponentSubCircuit& destSubckt = *gc.fullCircuitInstances[pAct->isRestrict ? indexCoarseFullCircuit : indexFineFullCircuit].component;
                    ComponentSubCircuit& srcSubckt  = *gc.fullCircuitInstances[pAct->isRestrict ? indexFineFullCircuit : indexCoarseFullCircuit].component;
                    CDNode dNode = SimpleInterfaceNodeID2CDNode(pAct->nodeID, destSubckt.pModel->externalNs, static_cast<const ModelSubCircuit*>(destSubckt.pModel)->internalNs);
                    if(dNode.type != cdntInternal)
                        throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "%s destination node must be internal", pAct->isRestrict ? ".GLOBALRESTRICTION" : ".GLOBALPROLONGATION");
                    instr.destNodeIndex = dNode.index;
                    instr.instr.reserve(pAct->nInstr);
                    cuns nInstr = pAct->nInstr;
                    bool isRestrict = pAct->isRestrict;

                    delete act;
                    if (first == nullptr)
                        throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "The instruction stream has ended during multigrid definition.");

                    act = first;
                    first = first->next;
                    while (act->instruction == sitMgOne) {
                        IsDefMgOneInstruction* qAct = static_cast<IsDefMgOneInstruction*>(act);

                        const ComponentBase* component = qAct->srcIndex == unsMax ? &srcSubckt : srcSubckt.components[qAct->srcIndex].get();
                        const ComponentSubCircuit* subckt = dynamic_cast<const ComponentSubCircuit*>(component);

                        CDNode sNode = SimpleInterfaceNodeID2CDNode(qAct->nodeID, component->pModel->externalNs, subckt == nullptr ? dummyInternalPack : static_cast<const ModelSubCircuit*>(subckt->pModel)->internalNs);
                        if (sNode.type != cdntInternal)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "%s SRC node must be internal", isRestrict ? ".GLOBALRESTRICTION" : ".GLOBALPROLONGATION");

                        instr.instr.push_back({ qAct->srcIndex, sNode.index, qAct->weight });

                        delete act;
                        if (first == nullptr)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "The instruction stream has ended during multigrid definition.");
                        act = first;
                        first = first->next;
                    }
                    if (act->instruction == sitEndInstruction) {
                        IsEndDefInstruction* qAct = static_cast<IsEndDefInstruction*>(act);
                        if (qAct->whatEnds != sitMgNodeInstruction)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "illegal ending instruction type (%u)", qAct->whatEnds);
                        if (instr.instr.size() != nInstr)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "%u instruction expected, %u arrived", nInstr, (uns)instr.instr.size());
                    }
                    else
                        throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "%u is not a global restriction / prolongation instruction", act->instruction);
                }
                break;
            case sitMgComponentGroup: {
                    IsDefMultigridComponentGroupInstruction* pAct = static_cast<IsDefMultigridComponentGroupInstruction*>(act);

                    componentGroups.emplace_back(ComponentGroup());
                    ComponentGroup& cg = componentGroups.back();

                    cg.isCopy = pAct->isCopy;
                    cg.localRestrictionIndex = pAct->localRestrictionIndex;
                    cg.localProlongationIndex = pAct->localProlongationIndex;
                    cg.fineCells.resize(pAct->nFineCells);
                    cg.coarseCells.resize(pAct->nCoarseCells);

                    delete act;
                    if (first == nullptr)
                        throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "The instruction stream has ended during multigrid definition.");

                    act = first;
                    first = first->next;

                    for (uns i = 0; i < cg.fineCells.size(); i++) {
                        if(act->instruction != sitUns)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "Not enough fine cell sent to the component group.");
                        IsUnsInstruction* qAct = static_cast<IsUnsInstruction*>(act);
                        cg.fineCells[i] = qAct->data;

                        delete act;
                        if (first == nullptr)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "The instruction stream has ended during multigrid definition.");
                        act = first;
                        first = first->next;
                    }

                    for (uns i = 0; i < cg.coarseCells.size(); i++) {
                        if (act->instruction != sitUns)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "Not enough coarse cell sent to the component group.");
                        IsUnsInstruction* qAct = static_cast<IsUnsInstruction*>(act);
                        cg.coarseCells[i] = qAct->data;

                        delete act;
                        if (first == nullptr)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "The instruction stream has ended during multigrid definition.");
                        act = first;
                        first = first->next;
                    }

                    if (act->instruction == sitEndInstruction) {
                        IsEndDefInstruction* qAct = static_cast<IsEndDefInstruction*>(act);
                        if (qAct->whatEnds != sitMgComponentGroup)
                            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "illegal ending instruction type (%u)", qAct->whatEnds);
                    }
                    else
                        throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "%u is not a global restriction / prolongation instruction", act->instruction);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitMgFineCoarse)
                        throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "%u is not a .LEVEL (.GLOBALRESTRICTION, .GLOBALPROLONGATION, .COMPONENTGROUP) instruction", act->instruction);
        }

        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("FineCoarseConnectionDescription::processInstructions", "The instruction stream has ended during multigrid definition.");
    }
}


//***********************************************************************
void CircuitStorage::processRailsInstructions(IsInstruction*& first) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("CircuitStorage::processSunredTreeInstructions", "The instruction stream has ended during RAILS definition.");
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitRailValue: {
                    IsDefRailValueInstruction* pAct = static_cast<IsDefRailValueInstruction*>(act);
                    Rails::SetVoltage(pAct->index, pAct->value);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitRails)
                        throw hmgExcept("CircuitStorage::processRailsInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("CircuitStorage::processRailsInstructions", "%u is not a RAILS instruction", act->instruction);
        }
        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("CircuitStorage::processRailsInstructions", "The instruction stream has ended during RAILS definition.");
    }
}


//***********************************************************************
void CircuitStorage::processProbesInstructions(IsInstruction*& first, uns currentProbe) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("CircuitStorage::processProbesInstructions", "The instruction stream has ended during PROBE node definition.");
    InternalNodeSizePack dummyInternalPack;
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitProbeNode: {
                    IsProbeNodeInstruction* pAct = static_cast<IsProbeNodeInstruction*>(act);

                    if (pAct->nodeID.nodeID.type == nvtBG) {
                        NodeVariable* poi = vectorForcedGet(globalVariables, pAct->nodeID.nodeID.index).get();
                        if (poi == nullptr) {
                            globalVariables[pAct->nodeID.nodeID.index] = std::unique_ptr<NodeVariable>(new NodeVariable);
                            poi = globalVariables[pAct->nodeID.nodeID.index].get();
                            poi->setDefaultValueIndex(0, true);
                            poi->setId(pAct->nodeID.nodeID.index, 0, 0, 0);
                        }
                    }

                    if (pAct->nodeID.isController) {
                        const ComponentBase* component = fullCircuitInstances[probes[currentProbe]->fullCircuitID].component.get();
                        const Controller* controller = nullptr;
                        for (uns i = 0; i < pAct->nodeID.componentID.size(); i++) {
                            const ComponentSubCircuit* subckt = dynamic_cast<const ComponentSubCircuit*>(component);
                            if (subckt == nullptr)
                                throw hmgExcept("CircuitStorage::processProbesInstructions", "PROBE node definition problem: [[[SUBCIRCUIT.]SUBCIRCUIT.]COMPONENT.]NODE required but COMPONENT found instead of a SUBCIRCUIT");
                            if (i < pAct->nodeID.componentID.size() - 1)
                                component = subckt->components[pAct->nodeID.componentID[i]].get();
                            else
                                controller = subckt->controllers[pAct->nodeID.componentID[i]].get();
                        }

                        DeepCDNodeID id = {
                            SimpleInterfaceNodeID2CDNode(pAct->nodeID.nodeID, controller->pModel->externalNs, InternalNodeSizePack{0, static_cast<const ModelController*>(controller->pModel)->nMVars}),
                            pAct->nodeID.componentID,
                            true
                        };
                        probes[currentProbe]->nodes.push_back(id);
                    }
                    else {
                        const ComponentBase* component = fullCircuitInstances[probes[currentProbe]->fullCircuitID].component.get();
                        for (uns i = 0; i < pAct->nodeID.componentID.size(); i++) {
                            const ComponentSubCircuit* subckt = dynamic_cast<const ComponentSubCircuit*>(component);
                            if (subckt == nullptr)
                                throw hmgExcept("CircuitStorage::processProbesInstructions", "PROBE node definition problem: [[[SUBCIRCUIT.]SUBCIRCUIT.]COMPONENT.]NODE required but COMPONENT found instead of a SUBCIRCUIT");
                            component = subckt->components[pAct->nodeID.componentID[i]].get();
                        }
                        const ComponentSubCircuit* subckt = dynamic_cast<const ComponentSubCircuit*>(component);
                        ;
                        DeepCDNodeID id = {
                            SimpleInterfaceNodeID2CDNode(pAct->nodeID.nodeID, component->pModel->externalNs, subckt == nullptr ? dummyInternalPack : static_cast<const ModelSubCircuit*>(subckt->pModel)->internalNs),
                            pAct->nodeID.componentID,
                            false
                        };
                        if (subckt == nullptr && id.nodeID.type != cdntExternal)
                            throw hmgExcept("CircuitStorage::processProbesInstructions", "PROBE node definition problem: internal node is allowed only for SUBCIRCUITS");
                        probes[currentProbe]->nodes.push_back(id);
                    }
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitProbe)
                        throw hmgExcept("CircuitStorage::processProbesInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("CircuitStorage::processProbesInstructions", "%u is not a PROBE instruction", act->instruction);
        }
        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("CircuitStorage::processProbesInstructions", "The instruction stream has ended during PROBE definition.");
    }
}


//***********************************************************************
// Distinguish storage loss from the error of the circuit solution. A
// FLOAT request stays FLOAT, even if a separate DOUBLE or RAW file contains
// the same signal. A difference is tested only when both nodes are saved.
void CircuitStorage::checkFieldImage(const Probe& probe, const SimulationToSaveData& data) const {
    const bool ac = (data.hflags & hftComplex) != 0;
    const bool field = (data.hflags & hftI) == 0;
    const auto circuit = probe.fullCircuitID;
    const auto value = [&](size_t i) {
        return ac ? data.saveValuesAC[i] : cplx{data.saveValuesDC[i],0.};
    };
    const auto rounded = [&](cplx v) {
        const auto part = [](double x) {
            if (!(std::abs(x) <= std::numeric_limits<float>::max()))
                throw hmgExcept("FIELD HXIM","Non-finite or out of range FLOAT sample. Use DOUBLE.");
            return double(float(x));
        };
        return cplx{part(v.real()),part(v.imag())};
    };
    const size_t count = ac ? data.saveValuesAC.size() : data.saveValuesDC.size();
    if (count != probe.nodes.size()) throw hmgExcept("FIELD HXIM","Inconsistent sample count");
    std::unordered_map<const NodeVariable*,size_t> watched;
    struct Pair {
        const NodeVariable* a;
        const NodeVariable* b;
        double reference;
    };
    std::vector<Pair> pairs;
    std::vector<convergence::Measurement> measurements;
    if (field) {
        std::unordered_map<const NodeVariable*,double> references;
        if (!ac && !optimization::fieldProbes.empty()) {
            for (const auto& item : optimization::fieldNodes)
                if (item.circuitId == circuit)
                    references.emplace(&limitNode(circuit,item.id),item.reference);
        }
        measurements = convergence::bindMeasurements(circuit,[&](const optimization::FieldProbe& item, size_t) {
            const auto* a = &limitNode(circuit,item.positive.id);
            const auto* b = item.negative.node == "-" ? nullptr : &limitNode(circuit,item.negative.id);
            watched.emplace(a,count);
            if (b) watched.emplace(b,count);
            const auto it = references.find(a);
            pairs.push_back({a,b,ac ? 0. : it==references.end() ? optimization::convergenceDefault.reference : it->second});
        });
    }
    double maximum = 0.;
    size_t index = 0;
    for (size_t i = 0; i < count; ++i) {
        const cplx v = value(i);
        const double loss = std::abs(rounded(v)-v);
        if (loss > maximum) { maximum = loss; index = i; }
        if (!watched.empty()) {
            const auto it = watched.find(&getNode(circuit,probe.nodes[i]));
            if (it != watched.end()) it->second = i;
        }
    }
    const auto sample = [&](size_t i) {
        const auto& pair = pairs[i];
        const auto a = watched.at(pair.a);
        const auto b = pair.b ? watched.at(pair.b) : 0;
        if (a == count || (pair.b && b == count))
            return convergence::Reading{{},{},{},{},false};
        const auto signal = value(a) - (pair.b ? value(b) : cplx{pair.reference,0.});
        const auto loss = (rounded(value(a))-value(a)) - (pair.b ? rounded(value(b))-value(b) : cplx0);
        return convergence::Reading{signal,loss,{},{},true,-pair.reference};
    };
    size_t checked = 0;
    for (const auto& m : measurements) {
        const auto v = m.evaluate(sample);
        const auto& item = m.option();
        if (v.seen < m.size()) {
            if (v.seen)
                std::printf("FIELD HXIM partial: %s %s %s=%zu/%zu. Group not checked.\n",
                    data.fileName.c_str(),item.series.c_str(),
                    item.aggregation==optimization::FieldAggregation::Sampled ? "terms" : "samples",v.seen,m.size());
            continue;
        }
        ++checked;
        const double limit = std::max(item.absolute,sim.requestedError()*v.scale);
        if (v.correction > limit)
            std::printf("FIELD HXIM warning: %s %s %s loss=%.17g limit=%.17g. Use DOUBLE or RAW for this measurement.\n",
                data.fileName.c_str(),item.series.empty() ? item.positive.node.c_str() : "series",
                item.series.empty() ? item.negative.node.c_str() : item.series.c_str(),v.correction,limit);
    }
    std::printf("FIELD HXIM FLOAT: %s rounding=%.17g sample=%zu protected=%zu\n",
        data.fileName.c_str(),maximum,maximum > 0. ? index+1 : 0,checked);
}

//***********************************************************************
void CircuitStorage::processSaveInstructions(IsInstruction*& first, std::vector<uns>& probeIndex) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("CircuitStorage::processSaveInstructions", "The instruction stream has ended during SAVE probe definition.");
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitUns: {
                    IsUnsInstruction* pAct = static_cast<IsUnsInstruction*>(act);
                    probeIndex.push_back(pAct->data);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitSave)
                        throw hmgExcept("CircuitStorage::processSaveInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("CircuitStorage::processSaveInstructions", "%u is not a SAVE instruction", act->instruction);
        }
        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("CircuitStorage::processSaveInstructions", "The instruction stream has ended during SAVE definition.");
    }
}


//***********************************************************************
void ModelSubCircuit::processInstructions(IsInstruction*& first) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("ModelSubCircuit::processInstructions", "The instruction stream has ended during subcircuit definition.");
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitComponentInstance: {
                    IsComponentInstanceInstruction* pAct = static_cast<IsComponentInstanceInstruction*>(act);

                    std::unique_ptr<ComponentDefinition> cd = std::make_unique<ComponentDefinition>();

                    cd->modelType = pAct->isBuiltIn ? cmtBuiltIn : cmtCustom;
                    cd->isDefaultRail = pAct->isDefaultRail;
                    cd->defaultValueRailIndex = pAct->defaultValueRailIndex;
                    cd->ctrlLevel = pAct->ctrlLevel;
                    cd->modelIndex = pAct->modelIndex;
                    cd->nodesConnectedTo.reserve(pAct->nNodes);
                    cd->params.reserve(pAct->nParams);
                    cd->componentParams.reserve(pAct->nComponentParams);

                    cd->processInstructions(first, *this);

                    std::vector<std::unique_ptr<ComponentDefinition>>& instanceStorage = pAct->isController ? controllers : components;

                    if (pAct->instanceIndex == instanceStorage.size()) {
                        instanceStorage.push_back(std::move(cd));
                    }
                    else {
                        if (pAct->instanceIndex > instanceStorage.size())
                            instanceStorage.resize(pAct->instanceIndex + 1);
                        instanceStorage[pAct->instanceIndex] = std::move(cd);
                    }
                }
                break;
            case sitFunctionControlledComponentInstance: {
                    IsFunctionControlledComponentInstanceInstruction* pAct = static_cast<IsFunctionControlledComponentInstanceInstruction*>(act);

                    ExternalConnectionSizePack xns;

                    if (pAct->modelIndex == bimFunc_Controlled_IG) {
                        xns.nXNodes = 2;
                        xns.nYNodes = pAct->nIN;
                        xns.nANodes = pAct->nCIN;
                        xns.nONodes = 0;
                        xns.nParams = 1 + pAct->nPar;
                        xns.nComponentT = 0;
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_IGD) {
                        xns.nXNodes = 4;
                        xns.nYNodes = pAct->nIN;
                        xns.nANodes = pAct->nCIN;
                        xns.nONodes = 0;
                        xns.nParams = 2 + pAct->nPar;
                        xns.nComponentT = 0;
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_Node) {
                        xns.nXNodes = 0;
                        xns.nYNodes = 0;
                        xns.nANodes = 1 + pAct->nCIN;
                        xns.nONodes = 0;
                        xns.nParams = pAct->nPar;
                        xns.nComponentT = 0;
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_IGM) {
                        xns.nXNodes = 3;
                        xns.nYNodes = pAct->nIN;
                        xns.nANodes = pAct->nCIN;
                        xns.nONodes = 0;
                        xns.nParams = 1 + pAct->nPar;
                        xns.nComponentT = 0;
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_IGMD) {
                        xns.nXNodes = 5;
                        xns.nYNodes = pAct->nIN;
                        xns.nANodes = pAct->nCIN;
                        xns.nONodes = 0;
                        xns.nParams = 2 + pAct->nPar;
                        xns.nComponentT = 0;
                    }
                    else
                        throw hmgExcept("ModelSubCircuit::processInstructions", "Function controlled component instance => unknown function controlled component (%u)", pAct->modelIndex);

                    NodeConnectionInstructions functionSources;

                    for (uns i = 0; i < pAct->nFunctionParams; i++) {
                        if (first == nullptr)
                            throw hmgExcept("ModelSubCircuit::processInstructions", "The instruction stream has ended during MODEL SUBCIRCUIT definition.");
                        IsInstruction* fact = first;
                        first = first->next;
                        if (fact->instruction != sitNodeValue)
                            throw hmgExcept("ModelSubCircuit::processInstructions", "Function controlled component instance => function parameter expected %u arrived", (uns)fact->instruction);
                        IsNodeValueInstruction* pfAct = static_cast<IsNodeValueInstruction*>(fact);
                        NodeConnectionInstructions::ConnectionInstruction src;
                        if (pfAct->nodeID.type == nvtParam) {
                            src.nodeOrVarType = NodeConnectionInstructions::sParam;
                            src.nodeOrVarIndex = pfAct->nodeID.index;
                        }
                        else {
                            CDNode cdn = SimpleInterfaceNodeID2CDNode(pfAct->nodeID, xns, internalNs); // internalNs is only a dummy because internal nodes of the component are not allowed to connect to the function (no reason in principle just I don't see why would it be needed)
                            if (cdn.type != cdntExternal)
                                throw hmgExcept("ModelSubCircuit::processInstructions", "Function controlled component instance => only external type node or parameter enabled as function parameter, %u found", (uns)pfAct->nodeID.type);
                            src.nodeOrVarType = pfAct->nodeID.isStepStart ? NodeConnectionInstructions::sExternalNodeStepstart : NodeConnectionInstructions::sExternalNodeValue;
                            src.nodeOrVarIndex = cdn.index;
                        }
                        src.functionParamIndex = i + 2; // = i == 0 ? 0 : i + 1; => no return parameter !
                        functionSources.load.push_back(src);

                        delete fact;
                    }

                    std::vector<uns> functionComponentParams;

                    for (uns i = 0; i < pAct->nFunctionComponentParams; i++) {
                        if (first == nullptr)
                            throw hmgExcept("ModelSubCircuit::processInstructions", "The instruction stream has ended during MODEL SUBCIRCUIT definition.");
                        IsInstruction* fact = first;
                        first = first->next;
                        if (fact->instruction != sitUns)
                            throw hmgExcept("ModelSubCircuit::processInstructions", "Function controlled component instance => function component parameter expected %u arrived", (uns)fact->instruction);
                        IsUnsInstruction* pfAct = static_cast<IsUnsInstruction*>(fact);
                        functionComponentParams.push_back(pfAct->data);

                        delete fact;
                    }

                    CircuitStorage& gc = CircuitStorage::getInstance();

                    if (pAct->modelIndex == bimFunc_Controlled_IG) {
                        HmgFunction* fv = pAct->isFunctionBuiltIn
                            ? HgmFunctionStorage::builtInFunctions[pAct->functionIndex].get()
                            : gc.functions[pAct->functionIndex].get();
                        gc.functionControlledBuiltInModels.push_back(std::make_unique<Model_Function_Controlled_I_with_const_G>(pAct->nIN, pAct->nCIN, 1 + pAct->nPar, functionSources, std::move(functionComponentParams), fv));
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_IGD) {
                        HmgFunction* fv = pAct->isFunctionBuiltIn
                            ? HgmFunctionStorage::builtInFunctions[pAct->functionIndex].get()
                            : gc.functions[pAct->functionIndex].get();
                        gc.functionControlledBuiltInModels.push_back(std::make_unique<Model_Function_Controlled_I_with_const_GD>(pAct->nIN, pAct->nCIN, 1 + pAct->nPar, functionSources, std::move(functionComponentParams), fv));
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_Node) {
                        HmgFunction* fv = pAct->isFunctionBuiltIn
                            ? HgmFunctionStorage::builtInFunctions[pAct->functionIndex].get()
                            : gc.functions[pAct->functionIndex].get();
                        gc.functionControlledBuiltInModels.push_back(std::make_unique<Model_Function_Controlled_Node>(1 + pAct->nCIN, 1 + pAct->nPar, functionSources, std::move(functionComponentParams), fv));
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_IGM) {
                        HmgFunction* fv = pAct->isFunctionBuiltIn
                            ? HgmFunctionStorage::builtInFunctions[pAct->functionIndex].get()
                            : gc.functions[pAct->functionIndex].get();
                        gc.functionControlledBuiltInModels.push_back(std::make_unique<Model_Function_Controlled_I_with_const_GM>(pAct->nIN, pAct->nCIN, 1 + pAct->nPar, functionSources, std::move(functionComponentParams), fv));
                    }
                    else if (pAct->modelIndex == bimFunc_Controlled_IGMD) {
                        HmgFunction* fv = pAct->isFunctionBuiltIn
                            ? HgmFunctionStorage::builtInFunctions[pAct->functionIndex].get()
                            : gc.functions[pAct->functionIndex].get();
                        gc.functionControlledBuiltInModels.push_back(std::make_unique<Model_Function_Controlled_I_with_const_GMD>(pAct->nIN, pAct->nCIN, 1 + pAct->nPar, functionSources, std::move(functionComponentParams), fv));
                    }
                    else
                        throw hmgExcept("ModelSubCircuit::processInstructions", "Function controlled component instance => unknown function controlled component (%u)", pAct->modelIndex);

                    std::unique_ptr<ComponentDefinition> cd = std::make_unique<ComponentDefinition>();

                    cd->modelType = cmtFunctionControlledBuiltIn;
                    cd->isDefaultRail = pAct->isDefaultRail;
                    cd->defaultValueRailIndex = pAct->defaultValueRailIndex;
                    cd->modelIndex = (uns)(gc.functionControlledBuiltInModels.size() - 1);
                    cd->nodesConnectedTo.reserve(pAct->nNodes);
                    cd->params.reserve(pAct->nParams);
                    cd->componentParams.reserve(pAct->nComponentParams);

                    cd->processInstructions(first, *this);

                    std::vector<std::unique_ptr<ComponentDefinition>>& instanceStorage = pAct->isController ? controllers : components;

                    if (pAct->instanceIndex == instanceStorage.size()) {
                        instanceStorage.push_back(std::move(cd));
                    }
                    else {
                        if (pAct->instanceIndex > instanceStorage.size())
                            instanceStorage.resize(pAct->instanceIndex + 1);
                        instanceStorage[pAct->instanceIndex] = std::move(cd);
                    }
                }
                break;
            case sitRailRange: {
                    IsRailNodeRangeInstruction* pAct = static_cast<IsRailNodeRangeInstruction*>(act);
                    forcedNodes.push_back(pAct->forcedNodeRange);
                }
                break;
            case sitPrintNode: {
                    IsPrintNodeInstruction* pAct = static_cast<IsPrintNodeInstruction*>(act);
                    printedNodes.push_back(pAct->printedNodeRange);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitDefModelSubcircuit)
                        throw hmgExcept("ModelSubCircuit::processInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("ModelSubCircuit::processInstructions", "%u is not a MODEL SUBCIRCUIT instruction", act->instruction);
        }
        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("ModelSubCircuit::processInstructions", "The instruction stream has ended during MODEL SUBCIRCUIT definition.");
    }
}


//***********************************************************************
void ComponentDefinition::processInstructions(IsInstruction*& first, const ModelSubCircuit& container) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("ComponentDefinition::processInstructions", "The instruction stream has ended during component definition.");
    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitNodeValue: {
                    IsNodeValueInstruction* pAct = static_cast<IsNodeValueInstruction*>(act);
                    nodesConnectedTo.push_back(SimpleInterfaceNodeID2CDNode(pAct->nodeID, container.externalNs, container.internalNs));
                }
                break;
            case sitParameterValue: {
                    IsParameterValueInstruction* pAct = static_cast<IsParameterValueInstruction*>(act);
                    params.push_back(ParameterInstance2CDParam(pAct->param, container.externalNs, container.internalNs));
                }
                break;
            case sitComponentIndex: {
                    IsComponentIndexInstruction* pAct = static_cast<IsComponentIndexInstruction*>(act);
                    componentParams.push_back(pAct->ci);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitComponentInstance)
                        throw hmgExcept("ComponentDefinition::processInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;
                }
                break;
        default:
            throw hmgExcept("ComponentDefinition::processInstructions", "%u is not a component instance instruction", act->instruction);
        }
        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("ComponentDefinition::processInstructions", "The instruction stream has ended during component instance definition.");
    }
}


//***********************************************************************
void CircuitStorage::processFunctionInstructions(IsInstruction*& first, uns functionIndex, uns nComponentParams, uns nParams, uns nVars, uns nCallInstructions) {
//***********************************************************************
    bool isNotFinished = true;
    if (isNotFinished && first == nullptr)
        throw hmgExcept("CircuitStorage::processFunctionInstructions", "The instruction stream has ended during sunred tree definition.");

    HgmCustomFunctionModel fvModel;
    fvModel.nComponentParams = nComponentParams;
    fvModel.nParams = nParams;
    fvModel.nLocal = nVars;
    for(const auto& rule:optimization::functionGuards)
        if(rule.functionId==functionIndex)fvModel.guard=rule;
    for(const auto& rule:optimization::functionRanges)
        if(rule.functionId==functionIndex)fvModel.ranges.push_back(rule);
    fvModel.lines.reserve(nCallInstructions);

    ParameterIdentifier parId;
    LineDescription lineDesc;

    // recursive call is not allowed because HmgF_CustomFunction::init() allocates memory for all contained function calls

    while (isNotFinished) {
        IsInstruction* act = first;
        first = first->next;
        switch (act->instruction) {
            case sitNothing: break;
            case sitUns: {
                    IsUnsInstruction* pAct = static_cast<IsUnsInstruction*>(act);
                    lineDesc.componentParams.push_back(pAct->data);
                }
                break;
            case sitRvt: {
                    IsRvtInstruction* pAct = static_cast<IsRvtInstruction*>(act);
                    lineDesc.moreValues.push_back(pAct->data);
                }
                break;
            case sitFunctionCall: {
                    IsFunctionCallInstruction* pAct = static_cast<IsFunctionCallInstruction*>(act);
                    
                    if (lineDesc.pFunction != nullptr)
                        fvModel.lines.push_back(std::move(lineDesc)); // storing the previous line

                    if (pAct->type == biftCustom) {
                        if (pAct->customIndex >= functions.size())
                            throw hmgExcept("CircuitStorage::processFunctionInstructions", "invalid custom function ID (%u)", pAct->customIndex);
                        lineDesc.pFunction = functions[pAct->customIndex].get();
                        if(lineDesc.pFunction == nullptr)
                            throw hmgExcept("CircuitStorage::processFunctionInstructions", "missing custom function (%u)", pAct->customIndex);
                    }
                    else {
                        lineDesc.pFunction = HgmFunctionStorage::builtInFunctions[pAct->type].get();
                    }

                    lineDesc.value = pAct->value;
                    lineDesc.componentParams.clear();
                    if (pAct->nComponentParams > 0)
                        lineDesc.componentParams.pars.reserve(pAct->nComponentParams);
                    lineDesc.parameters.clear();
                    if (pAct->nParameters > 0)
                        lineDesc.parameters.reserve(pAct->nParameters);
                    lineDesc.moreValues.clear();
                    if (pAct->nValues > 0)
                        lineDesc.moreValues.reserve(pAct->nValues);

                    lineDesc.jumpValue = (int)pAct->labelXID - (int)fvModel.lines.size(); // converting to relative address
                    lineDesc.xSrc = pAct->xSrc;
                }
                break;
            case sitFunctionParID: {
                    IsFunctionParIDInstruction* pAct = static_cast<IsFunctionParIDInstruction*>(act);
                    lineDesc.parameters.push_back(pAct->id);
                }
                break;
            case sitEndInstruction: {
                    IsEndDefInstruction* pAct = static_cast<IsEndDefInstruction*>(act);
                    if(pAct->whatEnds != sitFunction)
                        throw hmgExcept("CircuitStorage::processFunctionInstructions", "illegal ending instruction type (%u)", pAct->whatEnds);
                    isNotFinished = false;

                    if (lineDesc.pFunction != nullptr)
                        fvModel.lines.push_back(std::move(lineDesc)); // storing the last line
                }
                break;
            default:
                throw hmgExcept("CircuitStorage::processFunctionInstructions", "%u is not a function definition instruction", act->instruction);
        }
        delete act;
        if(isNotFinished && first == nullptr)
            throw hmgExcept("CircuitStorage::processFunctionInstructions", "The instruction stream has ended during function definition.");
    }

    if (functionIndex == functions.size()) {
        functions.push_back(std::make_unique<HmgF_CustomFunction>(fvModel));
    }
    else {
        if (functionIndex > functions.size())
            functions.resize(functionIndex + 1);
        functions[functionIndex] = std::make_unique<HmgF_CustomFunction>(fvModel);
    }
    // Resolve after either definition, allowing a derivative defined later.
    for(auto& rule:optimization::functionDerivatives) {
        if(rule.bound||rule.functionId>=functions.size()||rule.derivativeId>=functions.size()||
           !functions[rule.functionId]||!functions[rule.derivativeId])continue;
        functions[rule.functionId]->setAnalyticDerivative(rule.parameter,*functions[rule.derivativeId]);
        rule.bound=true;
    }
}


//***********************************************************************
void ComponentSubCircuit::allocForReductionDC() {
//***********************************************************************
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
    if (model.solutionType == SolutionType::stFullMatrix || model.solutionType == SolutionType::stSunRed) {
        if (model.solutionType == SolutionType::stFullMatrix) {
            if (!sfmrDC)
                sfmrDC = std::make_unique<SubCircuitFullMatrixReductorDC>(this);
            sfmrDC->alloc();
            // LEVEL0 is a structural leaf, never a parent circuit or multigrid level.
            bool leaf=true;
            for(const auto& component:components)
                if(dynamic_cast<const ComponentSubCircuit*>(component.get())) { leaf=false;break; }
            if(leaf && optimization::precision!=optimization::Precision::Extended) {
                if(!sfmrDoubleDC)sfmrDoubleDC=std::make_unique<TypedFullMatrixReductorDC<double>>(this);
                sfmrDoubleDC->alloc();
            } else sfmrDoubleDC.reset();
            useDoubleDC=false;
        }
        else if (model.solutionType == SolutionType::stSunRed) {
            sunred.buildTree(*model.srTreeInstructions, this);
            sunred.allocDC();
        }
    }
}


//***********************************************************************
void ComponentSubCircuit::allocForReductionAC() {
//***********************************************************************
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
    if (model.solutionType == SolutionType::stFullMatrix || model.solutionType == SolutionType::stSunRed) {
        if (model.solutionType == SolutionType::stFullMatrix) {
            if (!sfmrAC)
                sfmrAC = std::make_unique<SubCircuitFullMatrixReductorAC>(this);
            sfmrAC->alloc();
        }
        else if (model.solutionType == SolutionType::stSunRed) {
            sunred.allocAC();
        }
    }
}


//***********************************************************************
void ComponentSubCircuit::buildOrReplace(uns id, uns parentId, uns parentParentId, uns parentParentParentId) {
//***********************************************************************
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*pModel);
    if (version == model.getVersion()) {
        
        // this subcircuit (and the directly contained components) didn't change but deeper (e.g. components[n]->components[k]) could
        // => recursive traversal of the component tree and buildOrReplace
        // => recursive update of isJacobianMXSymmetrical

        // replacing

        csiz nComponent = model.components.size();
        for (size_t i = 0; i < components.size(); i++)
            if (components[i]->isEnabled) components[i]->buildOrReplace((uns)(i + 1), id, parentId, parentParentParentId);
        for (size_t i = 0; i < controllers.size(); i++)
            if (controllers[i]->isEnabled) controllers[i]->buildOrReplace((uns)(i + 2'000'000'001), id, parentId, parentParentParentId);

        // isJacobianMXSymmetrical

        bool isSymmDC = true;
        bool isSymmAC = true;
        for (siz i = 0; i < nComponent && (isSymmDC || isSymmAC); i++) {
            isSymmDC = isSymmDC && components[i]->isJacobianMXSymmetrical(true);
            isSymmAC = isSymmAC && components[i]->isJacobianMXSymmetrical(false);
        }
        isJacobianMXSymmetricalDC_ = isSymmDC;
        isJacobianMXSymmetricalAC_ = isSymmAC;

        // isContainedComponentWithInternalNode

        bool isInternalNode = false;
        for (siz i = 0; i < nComponent && !isInternalNode; i++) {
            isInternalNode = components[i]->pModel->getN_InternalNodes() > 0;
            if (!isInternalNode) {
                const ComponentSubCircuit* pSubckt = dynamic_cast<ComponentSubCircuit*>(components[i].get());
                if (pSubckt)
                    isInternalNode = pSubckt->isContainedComponentWithInternalNode;
            }
        }
        isContainedComponentWithInternalNode = isInternalNode;

        return;
    }

    // nodes:
    // - allocates memory for internal nodes and vars
    // - if there are unconnected external nodes, allocates memory for then at the end of internalNodesAndVars, and sets the unconnected nodes to them
    // - sets the forced nodes

    uns nUnconnectedExtNode = 0;
    cuns nEndExtNodes = model.getN_ExternalNodes();
    for (uns i = 0; i < nEndExtNodes; i++) {
        if (externalNodes[i] == nullptr)
            nUnconnectedExtNode++;
    }

    uns nUnconnectedNodeIndex = model.internalNs.nNNodes + model.internalNs.nBNodes; // = the number of internal nodes
    
    nInternalNodesAndVars = nUnconnectedNodeIndex + nUnconnectedExtNode;
    internalNodesAndVars.resize(nInternalNodesAndVars);

    for (uns i = 0; i < model.internalNs.nBNodes; i++)
        internalNodesAndVars[model.internalNs.nNNodes + i].setDefaultValueIndex(0, true);

    for (uns i = 0; i < nInternalNodesAndVars; i++)
        internalNodesAndVars[i].setId(i, id, parentId, parentParentId);

    for (uns i = 0; i < nEndExtNodes; i++) {
        if (externalNodes[i] == nullptr)
            externalNodes[i] = &internalNodesAndVars[nUnconnectedNodeIndex++];
    }

    for (const auto& forced : model.forcedNodes) {
        if (forced.isExternal)
            for (uns i = forced.nodeStartIndex; i <= forced.nodeStopIndex; i++)
                externalNodes[i]->setDefaultValueIndex(forced.defaultRailIndex, true);
        else
            for (uns i = forced.nodeStartIndex; i <= forced.nodeStopIndex; i++)
                internalNodesAndVars[i].setDefaultValueIndex(forced.defaultRailIndex, true);
    }

    // creating components and controllers

    //*******************************************************
    // Here we don't examine that the contained components are enabled or not (defalult is enabled)
    //*******************************************************

    csiz nComponent = model.components.size();
    components.resize(nComponent);
    for (siz i = 0; i < nComponent; i++) {
        const ComponentDefinition& cDef = *model.components[i];
        uns defNodeIndex = cDef.isDefaultRail ? cDef.defaultValueRailIndex : this->defaultNodeValueIndex;
        const ComponentAndControllerModelBase* iModel = cDef.modelType == cmtBuiltIn
            ? CircuitStorage::getInstance().builtInModels[cDef.modelIndex].get()
            : (
                cDef.modelType == cmtCustom 
                ? CircuitStorage::getInstance().models[cDef.modelIndex].get()
                : CircuitStorage::getInstance().functionControlledBuiltInModels[cDef.modelIndex].get()
            );
        components[i] = std::unique_ptr<ComponentBase>(static_cast<ComponentBase*>(iModel->makeComponent(&cDef, defNodeIndex)));
    }

    csiz nControllers = model.controllers.size();
    controllers.resize(nControllers);
    for (siz i = 0; i < nControllers; i++) {
        const ComponentDefinition& cDef = *model.controllers[i];
        uns defNodeIndex = cDef.isDefaultRail ? cDef.defaultValueRailIndex : this->defaultNodeValueIndex;
        const ComponentAndControllerModelBase* iModel = cDef.modelType == cmtBuiltIn
            ? CircuitStorage::getInstance().builtInModels[cDef.modelIndex].get()
            : (
                cDef.modelType == cmtCustom
                ? CircuitStorage::getInstance().models[cDef.modelIndex].get()
                : nullptr // a controller 
            );
        if (iModel == nullptr)
            throw hmgExcept("ComponentSubCircuit::buildOrReplace", "Invalid controller type.");
        controllers[i] = std::unique_ptr<Controller>(dynamic_cast<Controller*>(iModel->makeComponent(&cDef, defNodeIndex)));
        if (controllers[i].get() == nullptr)
            throw hmgExcept("ComponentSubCircuit::buildOrReplace", "controllers[%u] is not a controller.", i);
    }

    setONodeShifts(model);

    // setting external nodes, parameters and component parameters (CT) of the contained components and controllers

    for (siz i = 0; i < nComponent; i++) {
        ComponentBase& comp = *components[i].get();
        for (siz j = 0; j < comp.def->nodesConnectedTo.size(); j++) {
            const CDNode& cdn = comp.def->nodesConnectedTo[j];
            if (cdn.type != CDNodeType::cdntUnconnected) {
                comp.setNode(j,
                    cdn.type == CDNodeType::cdntInternal ? &internalNodesAndVars[cdn.index]
                    : cdn.type == CDNodeType::cdntExternal ? externalNodes[cdn.index]
                    : cdn.type == CDNodeType::cdntRail ? &Rails::V[cdn.index].get()->rail
                    : cdn.type == CDNodeType::cdntGnd ? &Rails::V[defaultNodeValueIndex].get()->rail
                    : nullptr // unconnected node or var, never gets here
                );
            }
        }
    }

    for (siz i = 0; i < nControllers; i++) {
        Controller& cont = *controllers[i].get();
        for (siz j = 0; j < cont.def->nodesConnectedTo.size(); j++) {
            const CDNode& cdn = cont.def->nodesConnectedTo[j];
            if (cdn.type != CDNodeType::cdntUnconnected) {
                cont.setNode(j,
                    cdn.type == CDNodeType::cdntInternal ? &internalNodesAndVars[cdn.index]
                    : cdn.type == CDNodeType::cdntExternal ? externalNodes[cdn.index]
                    : cdn.type == CDNodeType::cdntRail ? &Rails::V[cdn.index].get()->rail
                    : cdn.type == CDNodeType::cdntGnd ? &Rails::V[defaultNodeValueIndex].get()->rail
                    : nullptr // unconnected node or var, never gets here
                );
            }
        }
    }

    for (siz i = 0; i < nComponent; i++) {
        ComponentBase& comp = *components[i].get();
        for (siz j = 0; j < comp.def->params.size(); j++) {
            const CDParam& cdp = comp.def->params[j];
            Param par;
            switch (cdp.type) {
                case CDParamType::cdptValue:
                    par.value = cdp.value;
                    break;
                case CDParamType::cdptGlobalVariable:
                    par.var = vectorForcedGet(CircuitStorage::getInstance().globalVariables, cdp.index).get();
                    if (par.var == nullptr) {
                        CircuitStorage::getInstance().globalVariables[cdp.index] = std::unique_ptr<NodeVariable>(new NodeVariable);
                        par.var = CircuitStorage::getInstance().globalVariables[cdp.index].get();
                        CircuitStorage::getInstance().globalVariables[cdp.index]->setId(cdp.index, 0, 0, 0);
                    }
                    par.var->setDefaultValueIndex(0, true);
                    break;
                case CDParamType::cdptParam:
                    par = pars[cdp.index];
                    break;
                case CDParamType::cdptInternalNode:
                    par.var = &internalNodesAndVars[cdp.index];
                    break;
                case CDParamType::cdptExternalNode:
                    par.var = externalNodes[cdp.index];
                    break;
            }
            comp.setParam(j,par);
        }
    }

    for (siz i = 0; i < nControllers; i++) {
        Controller& cont = *controllers[i].get();
        for (siz j = 0; j < cont.def->params.size(); j++) {
            const CDParam& cdp = cont.def->params[j];
            Param par;
            switch (cdp.type) {
                case CDParamType::cdptValue:
                    par.value = cdp.value;
                    break;
                case CDParamType::cdptGlobalVariable:
                    par.var = vectorForcedGet(CircuitStorage::getInstance().globalVariables, cdp.index).get();
                    if (par.var == nullptr) {
                        CircuitStorage::getInstance().globalVariables[cdp.index] = std::unique_ptr<NodeVariable>(new NodeVariable);
                        par.var = CircuitStorage::getInstance().globalVariables[cdp.index].get();
                        CircuitStorage::getInstance().globalVariables[cdp.index]->setId(cdp.index, 0, 0, 0);
                    }
                    par.var->setDefaultValueIndex(0, true);
                    break;
                case CDParamType::cdptParam:
                    par = pars[cdp.index];
                    break;
                case CDParamType::cdptInternalNode:
                    par.var = &internalNodesAndVars[cdp.index];
                    break;
                case CDParamType::cdptExternalNode:
                    par.var = externalNodes[cdp.index];
                    break;
            }
            cont.setParam(j, par);
        }
    }

    for (siz i = 0; i < nComponent; i++) {
        ComponentBase& comp = *components[i].get();
        for (siz j = 0; j < comp.def->componentParams.size(); j++) {
            const ComponentIndex& cpi = comp.def->componentParams[j];
            ComponentAndControllerBase* pComp = cpi.isForwarded
                                                ? componentParams[cpi.index] 
                                                : (cpi.isController 
                                                    ? static_cast<ComponentAndControllerBase*>(controllers[cpi.index].get()) 
                                                    : cpi.index == unsMax ? this : static_cast<ComponentAndControllerBase*>(components[cpi.index].get()));
            comp.setComponentParam(j, pComp);
        }
    }

    for (siz i = 0; i < nControllers; i++) {
        Controller& cont = *controllers[i].get();
        for (siz j = 0; j < cont.def->componentParams.size(); j++) {
            const ComponentIndex& cpi = cont.def->componentParams[j];
            ComponentAndControllerBase* pComp = cpi.isForwarded
                ? componentParams[cpi.index]
                : (cpi.isController
                    ? static_cast<ComponentAndControllerBase*>(controllers[cpi.index].get())
                    : cpi.index == unsMax ? this : static_cast<ComponentAndControllerBase*>(components[cpi.index].get()));
            cont.setComponentParam(j, pComp);
        }
    }

    // building / replacing

    for (siz i = 0; i < nComponent; i++) {
        components[i]->buildOrReplace((uns)(i + 1), id, parentId, parentParentParentId);
    }

    for (siz i = 0; i < nControllers; i++) {
        controllers[i]->buildOrReplace((uns)(i + 2'000'000'001), id, parentId, parentParentParentId);
    }

    // isJacobianMXSymmetrical

    bool isSymmDC = true;
    bool isSymmAC = true;
    for (siz i = 0; i < nComponent && (isSymmDC || isSymmAC); i++) {
        isSymmDC = isSymmDC && components[i]->isJacobianMXSymmetrical(true);
        isSymmAC = isSymmAC && components[i]->isJacobianMXSymmetrical(false);
    }
    isJacobianMXSymmetricalDC_ = isSymmDC;
    isJacobianMXSymmetricalAC_ = isSymmAC;

    // isContainedComponentWithInternalNode

    bool isInternalNode = false;
    for (siz i = 0; i < nComponent && !isInternalNode; i++) {
        isInternalNode = components[i]->pModel->getN_InternalNodes() > 0;
        if (!isInternalNode) {
            const ComponentSubCircuit* pSubckt = dynamic_cast<ComponentSubCircuit*>(components[i].get());
            if (pSubckt)
                isInternalNode = pSubckt->isContainedComponentWithInternalNode;
        }
    }
    isContainedComponentWithInternalNode = isInternalNode;

    // set isConcurrent for normal internal nodes (for control internal nodes it does not change! (control internal node can be an internal node of a component))

    for (siz i = 0; i < model.internalNodeIsConcurrent.size(); i++)
        internalNodesAndVars[i].setIsConcurrent(model.internalNodeIsConcurrent[i]);

    // Allocations

    if (parentId == 0 && model.solutionType == SolutionType::stFullMatrix) {
        sfmrDC.reset();
        sfmrDoubleDC.reset();
        useDoubleDC = false;
    }
    else
        allocForReductionDC();

    // structure is up to date

    version = model.getVersion();
}


//***********************************************************************
template<class Scalar>
void TypedFullMatrixReductorDC<Scalar>::forwsubs() {
//***********************************************************************
    ComponentSubCircuit& subckt = *pSubCircuit;
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*subckt.pModel);
    const bool isSymm = subckt.isJacobianMXSymmetrical(true);

    YAwork.zero_unsafe();
    XATwork.zero_unsafe();
    XBwork.zero_unsafe();
    YBwork.zero_unsafe();
    JA.zero(); // the defect of the external nodes is addad to the defect of the subckt component's JB so here not used
    // JB.zero(); // initialized with the defect of the internal nodes

    [[maybe_unused]] cuns A1_nIONodes = model.getN_X_Nodes();
    [[maybe_unused]] cuns A2_nNINodes = model.getN_Y_Nodes();
    cuns B1_nNInternalNodes = model.getN_N_Nodes();
    cuns B2_nNONodes = model.getN_O_Nodes();
    cuns ONodes_start = model.getN_Start_Of_O_Nodes();
    cuns NONodes_end = ONodes_start + B2_nNONodes; // end index of normal ONodes

    // defect of the internal nodes

    for (uns i = 0; i < B1_nNInternalNodes; i++)
        JB[i] = -subckt.internalNodesAndVars[i].getDDC(); // JB initialized here

    if (B2_nNONodes != 0) { // some internal nodes are routed out (they are stored among the external nodes)
        for (uns i = 0; i < B2_nNONodes; i++)
            if (subckt.ONodeShift(i) != unsMax)
                JB[B1_nNInternalNodes + subckt.ONodeShift(i)] = -subckt.externalNodes[ONodes_start + i]->getDDC();
    }

    // admittance + defect of the contained components

    for (uns i = 0; i < subckt.getNContainedComponents(); i++) {
        ComponentBase& compInstance = *const_cast<ComponentBase*>(subckt.getContainedComponent(i));
        if (compInstance.isEnabled) {
            const ComponentAndControllerModelBase& compModel = compInstance.getModel();
            const ComponentDefinition& compDef = *compInstance.def;
            cuns nIO = compModel.getN_X_Nodes();
            cuns nAx = nIO + (isSymm ? 0 : compModel.getN_Y_Nodes());
            for (uns rowSrc = 0; rowSrc < nIO; rowSrc++) {

                // ground connections disappear

                if (compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntRail || compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntGnd || compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntUnconnected)
                    continue;

                // what is the destination?
                // if normal ONode among the external nodes, it must be handled as an internal node

                bool isA;
                uns yDest = compDef.nodesConnectedTo[rowSrc].index;
                if (B2_nNONodes != 0) {
                    if (compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntExternal) {
                        if (yDest >= ONodes_start && yDest < NONodes_end) { // internal node as normal (=to be reduced) ONode
                            isA = false; // false: ONode
                            yDest = B1_nNInternalNodes + subckt.ONodeShift(yDest - ONodes_start);
                        }
                        else isA = true;
                    }
                    else isA = false; // false: internal
                }
                else isA = compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntExternal; // false: internal

                uns externalIndex1 = isA ? yDest : 0;
                uns internalIndex1 = isA ? 0 : yDest;

                // loading J

                if (isA) {
                    if (yDest >= JA.size())
                        throw  hmgExcept("SubCircuitFullMatrixReductorDC::forwsubs", "Connecting a Component Normal node to an external Basic node (A node) is not allowed.");
                    JA[yDest] += compInstance.getJreducedDC(rowSrc);
                }
                else {
                    if(yDest>= JB.size())
                        throw  hmgExcept("SubCircuitFullMatrixReductorDC::forwsubs", "Connecting a Component Normal node to an internal Basic node (B node) is not allowed.");
                    JB[yDest] += compInstance.getJreducedDC(rowSrc);
                }

                // admittances 

                for (uns colSrc = isSymm ? rowSrc : 0; colSrc < nAx; colSrc++) { // in symmetric matrices the admittances should be increased only once(y[i,j] and y[j,i] would be the same)
                    const CDNode& nct = compDef.nodesConnectedTo[colSrc];
                    if (!(nct.type == CDNodeType::cdntInternal || nct.type == CDNodeType::cdntExternal))
                        continue;
                    crvt adm = compInstance.getYDC(rowSrc, colSrc);

                    if (adm == rvt0)
                        continue;

                    // INode connected to ControlInternalNode

                    if (nct.type == CDNodeType::cdntInternal && nct.index >= B1_nNInternalNodes) {
                        continue;
                    }

                    // what is the destination?
                    // if normal ONode among the external nodes, it must be handled as an internal node

                    bool isUp;
                    uns xDest = nct.index;
                    if (B2_nNONodes != 0) {
                        if (nct.type == CDNodeType::cdntExternal) {
                            if (xDest >= ONodes_start && xDest < NONodes_end) { // internal node as normal (=to be reduced) ONode
                                isUp = false; // false: ONode
                                xDest = B1_nNInternalNodes + subckt.ONodeShift(xDest - ONodes_start);
                            }
                            else isUp = true;
                        }
                        else isUp = false; // false: internal
                    }
                    else isUp = nct.type == CDNodeType::cdntExternal; // false: internal

                    uns externalIndex2 = isUp ? xDest : 0;
                    uns internalIndex2 = isUp ? 0 : xDest;

                    // add admittance

                    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
                    // Az isA-t és az isUp-ot megcseréltem, mert az isA a J vektornál jelenti, hogy A-ban van, de a mátrixnál pont a másik oldalt!
                    // Kérdés, hogy ez stimmel-e mindenhol, mert az Ynodes miatt XAT és XB mérete különbözhet.
                    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

                    if (isUp) {
                        if (isA) {  // YA
                            YAwork.get_elem(externalIndex1, externalIndex2) += adm; // get_elem_unsafe cannot be used because yDest > xDest possible
                        }
                        else { // XA
                            if (isSymm) {
                                XBwork[externalIndex1 + externalIndex2][internalIndex1 + internalIndex2] += adm; // (!) in symm case XA is not used, XB is XAT; indices switched;
                            }
                            else {
                                XATwork[externalIndex1 + externalIndex2][internalIndex1 + internalIndex2] += adm;
                            }
                        }
                    }
                    else {
                        if (isA) { // XB
                            XBwork[externalIndex1 + externalIndex2][internalIndex1 + internalIndex2] += adm;
                        }
                        else { // YB
                            YBwork.get_elem(internalIndex1, internalIndex2) += adm; // get_elem_unsafe cannot be used because yDest > xDest possible
                        }
                    }
                }
            }
        }
    }

    // Refresh matrices

    bool isJacobiChanged = !isInitializedDC;
    if (isInitializedDC) {
        isJacobiChanged = YAcopy.refresh_unsafe(YAwork);
        if (!isSymm) isJacobiChanged = XATcopy.refresh_unsafe(XATwork) || isJacobiChanged;
        isJacobiChanged = XBcopy.refresh_unsafe(XBwork) || isJacobiChanged;
        isJacobiChanged = YBcopy.refresh_unsafe(YBwork) || isJacobiChanged;
    }
    else {
        YAcopy.copy_unsafe(YAwork);
        if (!isSymm) XATcopy.copy_unsafe(XATwork);
        XBcopy.copy_unsafe(XBwork);
        YBcopy.copy_unsafe(YBwork);
    }

    // reduce (=Jacobi)

    if (isJacobiChanged) {
        isInitializedDC = false;
        if (isSymm) {
            NZB.copy_from_symm_to_nonsymm(YBcopy);
            NZB.math_symm_ninv_of_nonsymm();
            NZBXA.math_mul_t_unsafe(NZB, XBcopy);
            NZBXAT.transp(NZBXA);
            YRED.math_add_mul_t_symm(YAcopy, XBcopy, NZBXAT);
        }
        else {
            NZB.copy_unsafe(YBcopy);
            NZB.math_ninv_np();
            NZBXA.math_mul_t_unsafe(NZB, XATcopy);
            NZBXAT.transp(NZBXA);
            YRED.math_add_mul_t_unsafe(YAcopy, XBcopy, NZBXAT);
        }
        // One external and one internal potential. When the port is
        // connected only to the internal node, conservation gives
        // A = -Z (or A = -X). Factor the Schur complement A-X*Z/B
        // before subtracting almost equal terms. In particular a
        // floating leaf has exactly zero admittance, in either precision.
        if (YRED.get_row() == 1 && YRED.get_col() == 1 &&
            YBcopy.get_row() == 1 && YBcopy.get_col() == 1) {
            const Scalar a = YAcopy.get_elem(0, 0), b = YBcopy.get_elem(0, 0);
            const Scalar x = XBcopy.get_elem(0, 0);
            const Scalar z = isSymm ? x : XATcopy.get_elem(0, 0);
            if (a == -z || a == -x) {
                const Scalar rest = b + (a == -z ? x : z);
                if (abs(rest) < abs(b) * 0.5)
                    YRED.get_elem(0, 0) = a * (rest / b);
            }
        }
        isInitializedDC = true;
    }

    // forward (=defects)

    math_mul(NZBJB, NZB, JB);
    math_add_mul(JRED, JA, XBcopy, NZBJB);
}


//***********************************************************************
template<class Scalar>
void TypedFullMatrixReductorDC<Scalar>::backsubs(bool commit) {
//***********************************************************************
    ComponentSubCircuit& subckt = *pSubCircuit;
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*subckt.pModel);
    [[maybe_unused]] const bool isSymm = subckt.isJacobianMXSymmetrical(true);

    // fill UA

    cuns A1_nIONodes = model.getN_X_Nodes();
    cuns A2_nNINodes = model.getN_Y_Nodes();
    cuns nA = A1_nIONodes + A2_nNINodes;

    for (uns i = 0; i < nA; i++) {
        UA[i] = subckt.externalNodes[i]->getVDC();
    }

    // backward

    if (UB.size() == 1)      math_1_add_mul_ub(UB, NZBJB, NZBXA, UA);
    else if (UB.size() == 2) math_2_add_mul_ub(UB, NZBJB, NZBXA, UA);
    else                         math_add_mul(UB, NZBJB, NZBXA, UA);

    if(commit)commitValues();
}

template<class Scalar>
void TypedFullMatrixReductorDC<Scalar>::commitValues() {
    ComponentSubCircuit& subckt=*pSubCircuit;
    const ModelSubCircuit& model=static_cast<const ModelSubCircuit&>(*subckt.pModel);
    cuns B1_nNInternalNodes=model.getN_N_Nodes(), B2_nNONodes=model.getN_O_Nodes();
    // v of the internal nodes

    for (uns i = 0; i < B1_nNInternalNodes; i++)
        subckt.internalNodesAndVars[i].setVDC(reducedDouble(UB[i]));

    if (B2_nNONodes != 0) { // some internal nodes are routed out (they are stored among the external nodes)
        cuns ONodes_start = model.getN_Start_Of_O_Nodes();
        for (uns i = 0; i < B2_nNONodes; i++)
            if (subckt.ONodeShift(i) != unsMax)
                subckt.externalNodes[ONodes_start + i]->setVDC(reducedDouble(UB[B1_nNInternalNodes + subckt.ONodeShift(i)]));
    }
}


//***********************************************************************
template class TypedFullMatrixReductorDC<xxt>;
template class TypedFullMatrixReductorDC<double>;

void SubCircuitFullMatrixReductorAC::forwsubs() {
//***********************************************************************
    ComponentSubCircuit& subckt = *pSubCircuit;
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*subckt.pModel);
    const bool isSymm = subckt.isJacobianMXSymmetrical(false);

    const bool reuse = SimControl::reuseACReduction;
    if (!reuse) {
        YA.zero_unsafe();
        XAT.zero_unsafe();
        XB.zero_unsafe();
        YB_NZB.zero_unsafe();
    }
    JA.zero(); // the defect of the external nodes is addad to the defect of the subckt component's JB so here not used

    [[maybe_unused]] cuns A1_nIONodes = model.getN_X_Nodes();
    [[maybe_unused]] cuns A2_nNINodes = model.getN_Y_Nodes();
    cuns B1_nNInternalNodes = model.getN_N_Nodes();
    cuns B2_nNONodes = model.getN_O_Nodes();
    cuns ONodes_start = model.getN_Start_Of_O_Nodes();
    cuns NONodes_end = ONodes_start + B2_nNONodes; // end index of normal ONodes

    // defect of the internal nodes

    for (uns i = 0; i < B1_nNInternalNodes; i++)
        JB[i] = -subckt.internalNodesAndVars[i].getDAC(); // JB initialized here

    if (B2_nNONodes != 0) { // some internal nodes are routed out (they are stored among the external nodes)
        for (uns i = 0; i < B2_nNONodes; i++)
            if (subckt.ONodeShift(i) != unsMax)
                JB[B1_nNInternalNodes + subckt.ONodeShift(i)] = -subckt.externalNodes[ONodes_start + i]->getDAC();
    }

    // admittance + defect of the contained components

    for (uns i = 0; i < subckt.getNContainedComponents(); i++) {
        const ComponentBase& compInstance = *subckt.getContainedComponent(i);
        if (compInstance.isEnabled) {
            const ComponentAndControllerModelBase& compModel = compInstance.getModel();
            const ComponentDefinition& compDef = *compInstance.def;
            cuns nIO = compModel.getN_X_Nodes();
            cuns nAx = nIO + (isSymm ? 0 : compModel.getN_Y_Nodes());
            for (uns rowSrc = 0; rowSrc < nIO; rowSrc++) {

                // ground connections disappear

                if (compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntRail || compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntGnd || compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntUnconnected)
                    continue;

                // what is the destination?
                // if normal ONode among the external nodes, it must be handled as an internal node

                bool isA;
                uns yDest = compDef.nodesConnectedTo[rowSrc].index;
                if (B2_nNONodes != 0) {
                    if (compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntExternal) {
                        if (yDest >= ONodes_start && yDest < NONodes_end) { // internal node as normal (=to be reduced) ONode
                            isA = false; // false: ONode
                            yDest = B1_nNInternalNodes + subckt.ONodeShift(yDest - ONodes_start);
                        }
                        else isA = true;
                    }
                    else isA = false; // false: internal
                }
                else isA = compDef.nodesConnectedTo[rowSrc].type == CDNodeType::cdntExternal; // false: internal

                uns externalIndex1 = isA ? yDest : 0;
                uns internalIndex1 = isA ? 0 : yDest;

                // loading J

                if (isA)
                    JA[yDest] += compInstance.getJreducedAC(rowSrc);
                else
                    JB[yDest] += compInstance.getJreducedAC(rowSrc);
                if (reuse) continue;

                // admittances 

                for (uns colSrc = isSymm ? rowSrc : 0; colSrc < nAx; colSrc++) { // in symmetric matrices the admittances should be increased only once(y[i,j] and y[j,i] would be the same)
                    if (compDef.nodesConnectedTo[colSrc].type == CDNodeType::cdntRail || compDef.nodesConnectedTo[colSrc].type == CDNodeType::cdntGnd || compDef.nodesConnectedTo[colSrc].type == CDNodeType::cdntUnconnected)
                        continue;
                    ccplx adm = compInstance.getYAC(rowSrc, colSrc);

                    // what is the destination?
                    // if normal ONode among the external nodes, it must be handled as an internal node

                    bool isUp;
                    uns xDest = compDef.nodesConnectedTo[colSrc].index;
                    if (B2_nNONodes != 0) {
                        if (compDef.nodesConnectedTo[colSrc].type == CDNodeType::cdntExternal) {
                            if (xDest >= ONodes_start && xDest < NONodes_end) { // internal node as normal (=to be reduced) ONode
                                isUp = false; // false: ONode
                                xDest = B1_nNInternalNodes + subckt.ONodeShift(xDest - ONodes_start);
                            }
                            else isUp = true;
                        }
                        else isUp = false; // false: internal
                    }
                    else isUp = compDef.nodesConnectedTo[colSrc].type == CDNodeType::cdntExternal; // false: internal

                    uns externalIndex2 = isUp ? xDest : 0;
                    uns internalIndex2 = isUp ? 0 : xDest;

                    // add admittance

                    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
                    // Az isA-t és az isUp-ot megcseréltem, mert az isA a J vektornál jelenti, hogy A-ban van, de a mátrixnál pont a másik oldalt!
                    // Kérdés, hogy ez stimmel-e mindenhol, mert az Ynodes miatt XAT és XB mérete különbözhet.
                    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

                    if (isUp) {
                        if (isA) {  // YA
                            YA.get_elem(externalIndex1, externalIndex2) += adm; // get_elem_unsafe cannot be used because yDest > xDest possible
                        }
                        else { // XA
                            if (isSymm) {
                                XB[externalIndex1 + externalIndex2][internalIndex1 + internalIndex2] += adm; // (!) in symm case XA is not used, XB is XAT; indices switched; ??
                            }
                            else {
                                XAT[externalIndex1 + externalIndex2][internalIndex1 + internalIndex2] += adm;
                            }
                        }
                    }
                    else {
                        if (isA) { // XB
                            XB[externalIndex1 + externalIndex2][internalIndex1 + internalIndex2] += adm;
                        }
                        else { // YB
                            if (isSymm) {
                                if(internalIndex1 > internalIndex2) // always put in the upper triangle
                                    YB_NZB.get_elem(internalIndex2, internalIndex1) += adm;
                                else
                                    YB_NZB.get_elem(internalIndex1, internalIndex2) += adm;
                            }
                            else {
                                YB_NZB.get_elem(internalIndex1, internalIndex2) += adm;
                            }
                        }
                    }
                }
            }
        }
    }


    // reduce (=Jacobi)

    if (!reuse && isSymm) {
        YB_NZB.symmetrize_from_upper();
        YB_NZB.math_symm_ninv_of_nonsymm();
        NZBXA.math_mul_t_unsafe(YB_NZB, XB);
        NZBXAT.transp(NZBXA);
        YRED.math_add_mul_t_symm(YA, XB, NZBXAT);
    }
    else if (!reuse) {
        YB_NZB.math_ninv_np();
        NZBXA.math_mul_t_unsafe(YB_NZB, XAT);
        NZBXAT.transp(NZBXA);
        YRED.math_add_mul_t_unsafe(YA, XB, NZBXAT);
    }

    // forward (=defects)

    math_mul(NZBJB, YB_NZB, JB);
    math_add_mul(JRED, JA, XB, NZBJB);
}


//***********************************************************************
void SubCircuitFullMatrixReductorAC::backsubs() {
//***********************************************************************
    ComponentSubCircuit& subckt = *pSubCircuit;
    const ModelSubCircuit& model = static_cast<const ModelSubCircuit&>(*subckt.pModel);
    [[maybe_unused]] const bool isSymm = subckt.isJacobianMXSymmetrical(false);

    // fill UA

    cuns A1_nIONodes = model.getN_X_Nodes();
    cuns A2_nNINodes = model.getN_Y_Nodes();
    cuns nA = A1_nIONodes + A2_nNINodes;
    cuns B1_nNInternalNodes = model.getN_N_Nodes();
    cuns B2_nNONodes = model.getN_O_Nodes();

    for (uns i = 0; i < nA; i++) {
        UA[i] = subckt.externalNodes[i]->getVAC();
    }

    // backward

    if (UB.size() == 1)      math_1_add_mul_ub(UB, NZBJB, NZBXA, UA);
    else if (UB.size() == 2) math_2_add_mul_ub(UB, NZBJB, NZBXA, UA);
    else                         math_add_mul(UB, NZBJB, NZBXA, UA);

    // v of the internal nodes

    for (uns i = 0; i < B1_nNInternalNodes; i++)
        subckt.internalNodesAndVars[i].setVAC(UB[i]);

    if (B2_nNONodes != 0) { // some internal nodes are routed out (they are stored among the external nodes)
        cuns ONodes_start = model.getN_Start_Of_O_Nodes();
        for (uns i = 0; i < B2_nNONodes; i++)
            if (subckt.ONodeShift(i) != unsMax)
                subckt.externalNodes[ONodes_start + i]->setVAC(UB[B1_nNInternalNodes + subckt.ONodeShift(i)]);
    }
}


//***********************************************************************
void ComponentSubCircuit::solveDC() {
//***********************************************************************
    calculateValueDC();
    loadFtoD(true); // ! this is a multigrid-specific instruction, in normal case (e.g. sunred), D is deleted
    calculateCurrent(true);
    //ComponentBase::DefectCollector d = collectCurrentDefectDC();
    //ComponentBase::DefectCollector v = collectVoltageDefectDC();
    forwsubs(true);
    backsubs(true);
    acceptIterationDC(true); // value += v
    acceptStepDC(); // stepstart = value
}


//***********************************************************************
void ComponentSubCircuit::relaxDC(uns nRelax, rvt weight, bool finalFullStep) {
//***********************************************************************
    const bool nonlinear = SimControl::nNonlinComponents != 0;
    const auto updateValues = [this]() {
        calculateValueDC();
        deleteYii(true);
        calculateYiiDC();
    };
    if (!nonlinear)
        updateValues();

    for (uns i = 0; i < nRelax; i++) {
        const rvt w = (finalFullStep && i + 1 == nRelax) ? 1. : weight;
        if (isContainedComponentWithInternalNode) {
            if (nonlinear)
                updateValues();
            loadFtoD(true);
            calculateCurrent(true);
            GaussSeidelRed(true, w);
        }
        if (nonlinear)
            updateValues();
        loadFtoD(true);
        calculateCurrent(true);
        GaussSeidelBlack(true, w);
    }
}


//***********************************************************************
void ComponentSubCircuit::prolongateUDC(const FineCoarseConnectionDescription& connections, const hmgMultigrid& multigrid) {
//***********************************************************************

    CircuitStorage& gc = CircuitStorage::getInstance();
    ComponentSubCircuit& coarse = *gc.fullCircuitInstances[connections.indexCoarseFullCircuit].component;

    // internal nodes

    for (const auto& instruction : connections.globalNodeProlongations) {
        rvt sumU = rvt0;
        for (const auto& src : instruction.instr) {
            const NodeVariable& srcNode = (src.srcComponentIndex == unsMax) ? coarse.internalNodesAndVars[src.srcNodeIndex] : *coarse.components[src.srcComponentIndex]->getInternalNode(src.srcNodeIndex);
            sumU += srcNode.getValue0DC() * src.weight;
        }
        NodeVariable& destNode = internalNodesAndVars[instruction.destNodeIndex];
        destNode.setValue0DC(sumU);
    }

    // contained components

    for (const auto& componentGroup : connections.componentGroups) {

        // the same cell in both levels

        if (componentGroup.isCopy) {
            for (uns j = 0; j < componentGroup.fineCells.size(); j++) { // size of fineCells and coarseCells must be the same
                auto& comp = components[componentGroup.fineCells[j]];
                if(comp->isEnabled)
                    comp->recursiveProlongRestrictCopy(true, rprProlongateU, coarse.components[componentGroup.coarseCells[j]].get());
            }
            continue;
        }
        
        const LocalProlongationOrRestrictionInstructions& instructions = multigrid.localNodeProlongationTypes[componentGroup.localProlongationIndex];

        // top level components
        
//        for (const auto& dest : instructions.destComponentsNodes) {
        for (uns j = 0; j < instructions.destComponentsNodes.size(); j++) {
            const auto& dest = instructions.destComponentsNodes[j];

            rvt sumU = rvt0;
            
            for (const auto& src : dest.instr) {
                
                ComponentBase* srcComponent = src.isDestLevel ? components[componentGroup.fineCells[src.srcIndex]].get() : coarse.components[componentGroup.coarseCells[src.srcIndex]].get();
                
                const NodeVariable& srcNode = src.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.index);
                sumU += srcNode.getValue0DC() * src.weight;
            }

            NodeVariable& destNode = dest.nodeID.type == cdntExternal
                ? *components[componentGroup.fineCells[dest.destIndex]]->getNode(dest.nodeID.index)
                : *components[componentGroup.fineCells[dest.destIndex]]->getInternalNode(dest.nodeID.index);

            destNode.setValue0DC(sumU);
        }

        // deep components (in most cases there are no deep components)

        for (const auto& dest : instructions.deepDestComponentNodes) {

            // calculating the voltage
            
            rvt sumU = rvt0;
            
            for (const auto& src : dest.instr) {

                // getting the starting component

                ComponentBase* srcComponent = src.isDestLevel
                    ? components[componentGroup.fineCells[src.nodeID.componentID[0]]].get()
                    : coarse.components[componentGroup.coarseCells[src.nodeID.componentID[0]]].get();

                // going through the chain

                for (uns j = 1; j < src.nodeID.componentID.size(); j++) {
                    srcComponent = static_cast<ComponentSubCircuit*>(srcComponent)->components[src.nodeID.componentID[j]].get();
                }

                // adding the weighted node value

                const NodeVariable& srcNode = src.nodeID.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.nodeID.index);
                sumU += srcNode.getValue0DC() * src.weight;
            }

            // finding the destination component: the starting component

            ComponentBase* destComponent = components[componentGroup.fineCells[dest.nodeID.componentID[0]]].get();

            // finding the destination component: going through the chain

            for (uns j = 1; j < dest.nodeID.componentID.size(); j++) {
                destComponent = static_cast<ComponentSubCircuit*>(destComponent)->components[dest.nodeID.componentID[j]].get();
            }

            // setting the voltage

            NodeVariable& destNode = dest.nodeID.nodeID.type == cdntExternal
                ? *destComponent->getNode(dest.nodeID.nodeID.index)
                : *destComponent->getInternalNode(dest.nodeID.nodeID.index);

            destNode.setValue0DC(sumU);
        }
    }
}


//***********************************************************************
void ComponentSubCircuit::restrictUDC(const FineCoarseConnectionDescription& connections, const hmgMultigrid& multigrid) {
//***********************************************************************

    CircuitStorage& gc = CircuitStorage::getInstance();
    ComponentSubCircuit& coarse = *gc.fullCircuitInstances[connections.indexCoarseFullCircuit].component;

    // internal nodes

    for (const auto& instruction : connections.globalNodeRestrictions) {
        rvt sumU = rvt0;
        for (const auto& src : instruction.instr) {
            const NodeVariable& srcNode = (src.srcComponentIndex == unsMax) ? internalNodesAndVars[src.srcNodeIndex] : *components[src.srcComponentIndex]->getInternalNode(src.srcNodeIndex);
            sumU += srcNode.getValue0DC() * src.weight;
        }
        NodeVariable& destNode = coarse.internalNodesAndVars[instruction.destNodeIndex];
        destNode.setValue0DC(sumU);
    }

    // contained components

    for (const auto& componentGroup : connections.componentGroups) {

        // the same cell in both levels

        if (componentGroup.isCopy) {
            for (uns i = 0; i < componentGroup.fineCells.size(); i++) { // size of fineCells and coarseCells must be the same
                auto& comp = components[componentGroup.fineCells[i]];
                if (comp->isEnabled)
                    comp->recursiveProlongRestrictCopy(true, rprRestrictU, coarse.components[componentGroup.coarseCells[i]].get());
            }
            continue;
        }

        const LocalProlongationOrRestrictionInstructions& instructions = multigrid.localNodeRestrictionTypes[componentGroup.localRestrictionIndex];

        // top level components

        for (const auto& dest : instructions.destComponentsNodes) {

            rvt sumU = rvt0;

            for (const auto& src : dest.instr) {

                ComponentBase* srcComponent = src.isDestLevel ? coarse.components[componentGroup.coarseCells[src.srcIndex]].get() : components[componentGroup.fineCells[src.srcIndex]].get();

                const NodeVariable& srcNode = src.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.index);
                sumU += srcNode.getValue0DC() * src.weight;
            }

            NodeVariable& destNode = dest.nodeID.type == cdntExternal
                ? *coarse.components[componentGroup.coarseCells[dest.destIndex]]->getNode(dest.nodeID.index)
                : *coarse.components[componentGroup.coarseCells[dest.destIndex]]->getInternalNode(dest.nodeID.index);

            destNode.setValue0DC(sumU);
        }

        // deep components (in most cases there are no deep components)

        for (const auto& dest : instructions.deepDestComponentNodes) {

            // calculating the voltage

            rvt sumU = rvt0;

            for (const auto& src : dest.instr) {

                // getting the starting component

                ComponentBase* srcComponent = src.isDestLevel
                    ? coarse.components[componentGroup.coarseCells[src.nodeID.componentID[0]]].get()
                    : components[componentGroup.fineCells[src.nodeID.componentID[0]]].get();

                // going through the chain

                for (uns i = 1; i < src.nodeID.componentID.size(); i++) {
                    srcComponent = static_cast<ComponentSubCircuit*>(srcComponent)->components[src.nodeID.componentID[i]].get();
                }

                // adding the weighted node value

                const NodeVariable& srcNode = src.nodeID.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.nodeID.index);
                sumU += srcNode.getValue0DC() * src.weight;
            }

            // finding the destination component: the starting component

            ComponentBase* destComponent = coarse.components[componentGroup.coarseCells[dest.nodeID.componentID[0]]].get();

            // finding the destination component: going through the chain

            for (uns i = 1; i < dest.nodeID.componentID.size(); i++) {
                destComponent = static_cast<ComponentSubCircuit*>(destComponent)->components[dest.nodeID.componentID[i]].get();
            }

            // setting the voltage

            NodeVariable& destNode = dest.nodeID.nodeID.type == cdntExternal
                ? *destComponent->getNode(dest.nodeID.nodeID.index)
                : *destComponent->getInternalNode(dest.nodeID.nodeID.index);

            destNode.setValue0DC(sumU);
        }
    }
}


//***********************************************************************
rvt ComponentSubCircuit::restrictFDDC(const FineCoarseConnectionDescription& connections, const hmgMultigrid& multigrid) {
// fH = R(fh) + dH – R(dh), ret: sum (dHi – R(dh)i)^2
//***********************************************************************

    CircuitStorage& gc = CircuitStorage::getInstance();
    ComponentSubCircuit& coarse = *gc.fullCircuitInstances[connections.indexCoarseFullCircuit].component;

    rvt truncationError = rvt0;

    // internal nodes

    for (const auto& instruction : connections.globalNodeRestrictions) {
        rvt sumRfh = rvt0;
        rvt sumRdh = rvt0;
        for (const auto& src : instruction.instr) {
            const NodeVariable& srcNode = (src.srcComponentIndex == unsMax) ? internalNodesAndVars[src.srcNodeIndex] : *components[src.srcComponentIndex]->getInternalNode(src.srcNodeIndex);
            sumRfh += srcNode.getFDC() * src.weight;
            sumRdh += srcNode.getDDC() * src.weight;
        }
        NodeVariable& destNode = coarse.internalNodesAndVars[instruction.destNodeIndex];
        crvt dH = destNode.getDDC();
        truncationError += square(sumRdh - dH);
        destNode.setFDC(sumRfh + sumRdh - dH);
    }

    // contained components

    for (const auto& componentGroup : connections.componentGroups) {

        // the same cell in both levels

        if (componentGroup.isCopy) {
            for (uns i = 0; i < componentGroup.fineCells.size(); i++) { // size of fineCells and coarseCells must be the same
                auto& comp = components[componentGroup.fineCells[i]];
                if (comp->isEnabled)
                    truncationError += comp->recursiveProlongRestrictCopy(true, rprRestrictFDD, coarse.components[componentGroup.coarseCells[i]].get());
            }
            continue;
        }

        const LocalProlongationOrRestrictionInstructions& instructions = multigrid.localNodeRestrictionTypes[componentGroup.localRestrictionIndex];

        // top level components

        for (const auto& dest : instructions.destComponentsNodes) {

            rvt sumRfh = rvt0;
            rvt sumRdh = rvt0;

            for (const auto& src : dest.instr) {

                ComponentBase* srcComponent = src.isDestLevel ? coarse.components[componentGroup.coarseCells[src.srcIndex]].get() : components[componentGroup.fineCells[src.srcIndex]].get();

                const NodeVariable& srcNode = src.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.index);
                sumRfh += srcNode.getFDC() * src.weight;
                sumRdh += srcNode.getDDC() * src.weight;

            }

            NodeVariable& destNode = dest.nodeID.type == cdntExternal
                ? *coarse.components[componentGroup.coarseCells[dest.destIndex]]->getNode(dest.nodeID.index)
                : *coarse.components[componentGroup.coarseCells[dest.destIndex]]->getInternalNode(dest.nodeID.index);
                
            crvt dH = destNode.getDDC();
            truncationError += square(sumRdh - dH);
            destNode.setFDC(sumRfh + sumRdh - dH);
        }

        // deep components (in most cases there are no deep components)

        for (const auto& dest : instructions.deepDestComponentNodes) {

            // calculating the voltage

            rvt sumRfh = rvt0;
            rvt sumRdh = rvt0;

            for (const auto& src : dest.instr) {

                // getting the starting component

                ComponentBase* srcComponent = src.isDestLevel
                    ? coarse.components[componentGroup.coarseCells[src.nodeID.componentID[0]]].get()
                    : components[componentGroup.fineCells[src.nodeID.componentID[0]]].get();

                // going through the chain

                for (uns i = 1; i < src.nodeID.componentID.size(); i++) {
                    srcComponent = static_cast<ComponentSubCircuit*>(srcComponent)->components[src.nodeID.componentID[i]].get();
                }

                // adding the weighted node value

                const NodeVariable& srcNode = src.nodeID.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.nodeID.index);
                sumRfh += srcNode.getFDC() * src.weight;
                sumRdh += srcNode.getDDC() * src.weight;
            }

            // finding the destination component: the starting component

            ComponentBase* destComponent = coarse.components[componentGroup.coarseCells[dest.nodeID.componentID[0]]].get();

            // finding the destination component: going through the chain

            for (uns i = 1; i < dest.nodeID.componentID.size(); i++) {
                destComponent = static_cast<ComponentSubCircuit*>(destComponent)->components[dest.nodeID.componentID[i]].get();
            }

            // setting the voltage

            NodeVariable& destNode = dest.nodeID.nodeID.type == cdntExternal
                ? *destComponent->getNode(dest.nodeID.nodeID.index)
                : *destComponent->getInternalNode(dest.nodeID.nodeID.index);

            crvt dH = destNode.getDDC();
            truncationError += square(sumRdh - dH);
            destNode.setFDC(sumRfh + sumRdh - dH);
        }
    }
    return truncationError;
}


//***********************************************************************
void ComponentSubCircuit::uHMinusRestrictUhToDHNCDC(const FineCoarseConnectionDescription& connections, const hmgMultigrid& multigrid) {
// dH_NonConcurrent = uH – R(uh)
//***********************************************************************

    CircuitStorage& gc = CircuitStorage::getInstance();
    ComponentSubCircuit& coarse = *gc.fullCircuitInstances[connections.indexCoarseFullCircuit].component;

    // internal nodes

    for (const auto& instruction : connections.globalNodeRestrictions) {
        rvt sumU = rvt0;
        for (const auto& src : instruction.instr) {
            const NodeVariable& srcNode = (src.srcComponentIndex == unsMax) ? internalNodesAndVars[src.srcNodeIndex] : *components[src.srcComponentIndex]->getInternalNode(src.srcNodeIndex);
            sumU += srcNode.getValue0DC() * src.weight;
        }
        NodeVariable& destNode = coarse.internalNodesAndVars[instruction.destNodeIndex];
        crvt uH = destNode.getValue0DC();
        destNode.setDNonConcurrentDC(uH - sumU);
    }

    // contained components

    for (const auto& componentGroup : connections.componentGroups) {

        // the same cell in both levels

        if (componentGroup.isCopy) {
            for (uns i = 0; i < componentGroup.fineCells.size(); i++) { // size of fineCells and coarseCells must be the same
                auto& comp = components[componentGroup.fineCells[i]];
                if (comp->isEnabled)
                    comp->recursiveProlongRestrictCopy(true, rpruHMinusRestrictUhToDHNC, coarse.components[componentGroup.coarseCells[i]].get());
            }
            continue;
        }

        const LocalProlongationOrRestrictionInstructions& instructions = multigrid.localNodeRestrictionTypes[componentGroup.localRestrictionIndex];

        // top level components

        for (const auto& dest : instructions.destComponentsNodes) {

            rvt sumU = rvt0;

            for (const auto& src : dest.instr) {

                ComponentBase* srcComponent = src.isDestLevel ? coarse.components[componentGroup.coarseCells[src.srcIndex]].get() : components[componentGroup.fineCells[src.srcIndex]].get();

                const NodeVariable& srcNode = src.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.index);
                crvt restricted = src.isDestLevel
                    ? srcNode.getValue0DC() - srcNode.getDNonConcurrentDC()
                    : srcNode.getValue0DC();
                sumU += restricted * src.weight;

            }

            NodeVariable& destNode = dest.nodeID.type == cdntExternal
                ? *coarse.components[componentGroup.coarseCells[dest.destIndex]]->getNode(dest.nodeID.index)
                : *coarse.components[componentGroup.coarseCells[dest.destIndex]]->getInternalNode(dest.nodeID.index);

            crvt uH = destNode.getValue0DC();
            destNode.setDNonConcurrentDC(uH - sumU);
        }

        // deep components (in most cases there are no deep components)

        for (const auto& dest : instructions.deepDestComponentNodes) {

            // calculating the voltage

            rvt sumU = rvt0;

            for (const auto& src : dest.instr) {

                // getting the starting component

                ComponentBase* srcComponent = src.isDestLevel
                    ? coarse.components[componentGroup.coarseCells[src.nodeID.componentID[0]]].get()
                    : components[componentGroup.fineCells[src.nodeID.componentID[0]]].get();

                // going through the chain

                for (uns i = 1; i < src.nodeID.componentID.size(); i++) {
                    srcComponent = static_cast<ComponentSubCircuit*>(srcComponent)->components[src.nodeID.componentID[i]].get();
                }

                // adding the weighted node value

                const NodeVariable& srcNode = src.nodeID.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.nodeID.index);
                crvt restricted = src.isDestLevel
                    ? srcNode.getValue0DC() - srcNode.getDNonConcurrentDC()
                    : srcNode.getValue0DC();
                sumU += restricted * src.weight;
            }

            // finding the destination component: the starting component

            ComponentBase* destComponent = coarse.components[componentGroup.coarseCells[dest.nodeID.componentID[0]]].get();

            // finding the destination component: going through the chain

            for (uns i = 1; i < dest.nodeID.componentID.size(); i++) {
                destComponent = static_cast<ComponentSubCircuit*>(destComponent)->components[dest.nodeID.componentID[i]].get();
            }

            // setting the voltage

            NodeVariable& destNode = dest.nodeID.nodeID.type == cdntExternal
                ? *destComponent->getNode(dest.nodeID.nodeID.index)
                : *destComponent->getInternalNode(dest.nodeID.nodeID.index);

            crvt uH = destNode.getValue0DC();
            destNode.setDNonConcurrentDC(uH - sumU);
        }
    }
}


//***********************************************************************
void ComponentSubCircuit::prolongateDHNCAddToUhDC(const FineCoarseConnectionDescription& connections, const hmgMultigrid& multigrid) {
// uh = uh + P(dH_NonConcurrent)
//***********************************************************************

    CircuitStorage& gc = CircuitStorage::getInstance();
    ComponentSubCircuit& coarse = *gc.fullCircuitInstances[connections.indexCoarseFullCircuit].component;

    // internal nodes

    for (const auto& instruction : connections.globalNodeProlongations) {
        rvt sumTemp = rvt0;
        for (const auto& src : instruction.instr) {
            const NodeVariable& srcNode = (src.srcComponentIndex == unsMax) ? coarse.internalNodesAndVars[src.srcNodeIndex] : *coarse.components[src.srcComponentIndex]->getInternalNode(src.srcNodeIndex);
            sumTemp += srcNode.getDNonConcurrentDC() * src.weight;
        }
        NodeVariable& destNode = internalNodesAndVars[instruction.destNodeIndex];
        destNode.setDNonConcurrentDC(sumTemp);
        destNode.incValue0DC(sumTemp);
    }

    // contained components

    for (const auto& componentGroup : connections.componentGroups) {

        // the same cell in both levels

        if (componentGroup.isCopy) {
            for (uns i = 0; i < componentGroup.fineCells.size(); i++) { // size of fineCells and coarseCells must be the same
                auto& comp = components[componentGroup.fineCells[i]];
                if (comp->isEnabled)
                    comp->recursiveProlongRestrictCopy(true, rprProlongateDHNCAddToUh, coarse.components[componentGroup.coarseCells[i]].get());
            }
            continue;
        }

        const LocalProlongationOrRestrictionInstructions& instructions = multigrid.localNodeProlongationTypes[componentGroup.localProlongationIndex];

        // top level components

        for (const auto& dest : instructions.destComponentsNodes) {

            rvt sumTemp = rvt0;

            for (const auto& src : dest.instr) {

                ComponentBase* srcComponent = src.isDestLevel ? components[componentGroup.fineCells[src.srcIndex]].get() : coarse.components[componentGroup.coarseCells[src.srcIndex]].get();

                const NodeVariable& srcNode = src.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.index);
                sumTemp += srcNode.getDNonConcurrentDC() * src.weight;
            }

            NodeVariable& destNode = dest.nodeID.type == cdntExternal
                ? *components[componentGroup.fineCells[dest.destIndex]]->getNode(dest.nodeID.index)
                : *components[componentGroup.fineCells[dest.destIndex]]->getInternalNode(dest.nodeID.index);

            destNode.setDNonConcurrentDC(sumTemp);
            destNode.incValue0DC(sumTemp);
        }

        // deep components (in most cases there are no deep components)

        for (const auto& dest : instructions.deepDestComponentNodes) {

            // calculating the voltage

            rvt sumTemp = rvt0;

            for (const auto& src : dest.instr) {

                // getting the starting component

                ComponentBase* srcComponent = src.isDestLevel
                    ? components[componentGroup.fineCells[src.nodeID.componentID[0]]].get()
                    : coarse.components[componentGroup.coarseCells[src.nodeID.componentID[0]]].get();

                // going through the chain

                for (uns i = 1; i < src.nodeID.componentID.size(); i++) {
                    srcComponent = static_cast<ComponentSubCircuit*>(srcComponent)->components[src.nodeID.componentID[i]].get();
                }

                // adding the weighted node value

                const NodeVariable& srcNode = src.nodeID.nodeID.type == cdntExternal ? *srcComponent->getNode(src.nodeID.nodeID.index) : *srcComponent->getInternalNode(src.nodeID.nodeID.index);
                sumTemp += srcNode.getDNonConcurrentDC() * src.weight;
            }

            // finding the destination component: the starting component

            ComponentBase* destComponent = components[componentGroup.fineCells[dest.nodeID.componentID[0]]].get();

            // finding the destination component: going through the chain

            for (uns i = 1; i < dest.nodeID.componentID.size(); i++) {
                destComponent = static_cast<ComponentSubCircuit*>(destComponent)->components[dest.nodeID.componentID[i]].get();
            }

            // setting the voltage

            NodeVariable& destNode = dest.nodeID.nodeID.type == cdntExternal
                ? *destComponent->getNode(dest.nodeID.nodeID.index)
                : *destComponent->getInternalNode(dest.nodeID.nodeID.index);

            destNode.setDNonConcurrentDC(sumTemp);
            destNode.incValue0DC(sumTemp);
        }
    }
}


//***********************************************************************
static bool compatibleCopy(const ComponentBase& fine, const ComponentBase& coarse) {

    if (fine.getModel().modelType != coarse.getModel().modelType ||
        fine.getModel().getN_InternalNodes() != coarse.getModel().getN_InternalNodes() ||
        fine.getModel().getN_N_Nodes() != coarse.getModel().getN_N_Nodes())
        return false;
    const auto* h = dynamic_cast<const ComponentSubCircuit*>(&fine);
    if (!h)
        return true;
    const auto* H = dynamic_cast<const ComponentSubCircuit*>(&coarse);
    if (!H || h->getNContainedComponents() != H->getNContainedComponents())
        return false;
    for (uns i = 0; i < h->getNContainedComponents(); i++)
        if (!compatibleCopy(*h->getContainedComponent(i), *H->getContainedComponent(i)))
            return false;
    return true;
}
//***********************************************************************
void hmgMultigrid::solveDC(rvt err, uns requestedCycles, uns maxCycles) {
//***********************************************************************
    CircuitStorage& gc = CircuitStorage::getInstance();
    if (levels.empty())
        throw hmgExcept("hmgMultigrid::solveDC", "No multigrid level.");
    if (!std::isfinite(err) || err <= rvt0)
        throw hmgExcept("hmgMultigrid::solveDC", "Invalid ERR=%g.", err);
    for (const auto& level : levels) {
        const auto& fine = *gc.fullCircuitInstances[level.indexFineFullCircuit].component;
        const auto& coarse = *gc.fullCircuitInstances[level.indexCoarseFullCircuit].component;
        for (const auto& group : level.componentGroups) {
            if (!group.isCopy)
                continue;
            if (group.fineCells.size() != group.coarseCells.size())
                throw hmgExcept("hmgMultigrid::solveDC", "COPY needs the same number of fine and coarse cells.");
            for (uns i = 0; i < group.fineCells.size(); i++)
                if (group.fineCells[i] >= fine.getNContainedComponents() ||
                    group.coarseCells[i] >= coarse.getNContainedComponents() ||
                    !compatibleCopy(*fine.getContainedComponent(group.fineCells[i]),
                                    *coarse.getContainedComponent(group.coarseCells[i])))
                    throw hmgExcept("hmgMultigrid::solveDC", "Incompatible COPY pair %u.", i);
        }
    }
    curretIterN = 0;
    gc.fullCircuitInstances[levels[0].indexCoarseFullCircuit].component->deleteF(true);
    gc.fullCircuitInstances[levels[0].indexCoarseFullCircuit].component->solveDC();
    // The local magnitudes are used only for the final physical balance
    // of a V-cycle and are cleared there. Skip this extra work on coarse
    // equations and at intermediate iterates. Restore on exceptional exit.
    struct BalanceScope {
        const bool saved = optimization::relativeConvergence;
        BalanceScope() { optimization::relativeConvergence = false; }
        ~BalanceScope() { optimization::relativeConvergence = saved; }
    } balanceScope;
    const bool reuse = optimization::fieldConvergence && !requestedCycles;
    std::vector<MultigridSweep> sweeps(reuse ? levels.size() : 0);
    for (uns iDestLevel = 0; iDestLevel < levels.size(); iDestLevel++) {
        const FineCoarseConnectionDescription& destLevel = levels[iDestLevel];

        gc.fullCircuitInstances[destLevel.indexFineFullCircuit].component->deleteF(true);
        gc.fullCircuitInstances[destLevel.indexFineFullCircuit].component->prolongateUDC(destLevel, *this);

        // Intermediate levels provide a starting value. Only the finest
        // physical problem must meet the requested DC accuracy.
        const bool finest = iDestLevel + 1 == levels.size();
        const uns limit = finest ? (requestedCycles ? requestedCycles : (maxCycles ? maxCycles : nVcycles))
                                 : (nVcycles ? 1u : 0u);
        ComponentSubCircuit& destGrid = *gc.fullCircuitInstances[destLevel.indexFineFullCircuit].component;
        std::vector<NodeVariable*> nodes;
        std::vector<rvt> previous, smallState;
        std::vector<uns> group;
        const bool fieldMode = finest && optimization::fieldConvergence && !requestedCycles;
        convergence::FieldCheck fields;
        convergence::PassiveCorrection passive;
        MultigridMix mix;
        const bool combine = fieldMode && optimization::mgExtrapolate;
        if (combine && !destGrid.hasFixedSweepTopology())
            throw hmgExcept("MG_EXTRAPOLATION", "Expected a stateless grid with constant topology");
        double passiveRatio = -1.;
        uns corrections = 0, refinements = 0;
        uns confirmations = 0;
        if (finest && limit) {
            destGrid.collectConvergenceNodes(nodes);
            if (fieldMode) {
                const auto circuit = destLevel.indexFineFullCircuit;
                // Keep circuit order for the reductions in mixing, tangent
                // refinement and the passive error bound. Heap addresses vary
                // across runs. Repeated ports refer to a single unknown.
                std::unordered_map<const NodeVariable*,size_t> index;
                index.reserve(nodes.size());
                size_t count = 0;
                for (auto* node : nodes) {
                    if (!index.emplace(node,count).second) continue;
                    nodes[count++] = node;
                    node->convergenceProfile.reset();
                }
                nodes.resize(count);
                const auto resolve = [&](const auto& option) {
                    const auto* node = &CircuitStorage::limitNode(circuit, option.id);
                    const auto pos = index.find(node);
                    if (pos == index.end())
                        throw hmgExcept("convergence", "Unsolved fine-grid node: %s", option.node.c_str());
                    return pos->second;
                };
                for (const auto& level : levels) {
                    for (const auto& item : optimization::fieldNodes)
                        if (item.circuitId == level.indexCoarseFullCircuit)
                            throw hmgExcept("convergence", "FIELD_NODE must target the finest grid");
                    for (const auto& probe : optimization::fieldProbes)
                        if (probe.positive.circuitId == level.indexCoarseFullCircuit)
                            throw hmgExcept("convergence", "FIELD_PROBE must target the finest grid");
                }
                fields.prepareIndexed(circuit, nodes, resolve);
                for (const auto* node : nodes) previous.push_back(node->getValueDC());
            } else {
                previous.reserve(nodes.size());
                // A large signal must not mask a weak, independent network
                // just because they share a reference rail. Join only unknowns
                // that occur together on an enabled component.
                std::unordered_map<NodeVariable*, uns> index;
                index.reserve(nodes.size());
                group.reserve(nodes.size());
                for (uns i = 0; i < nodes.size(); i++) {
                    previous.push_back(nodes[i]->getValueDC());
                    const auto found = index.emplace(nodes[i], i);
                    group.push_back(found.first->second);
                }
                auto root = [&](uns i) {
                    while (i != group[i]) {
                        group[i] = group[group[i]];
                        i = group[i];
                    }
                    return i;
                };
                destGrid.visitDCElements([&](ComponentBase& comp) {
                    uns first = unsMax;
                    for (uns j = 0; j < comp.getModel().getN_ExternalNodes(); j++) {
                        const auto pos = index.find(comp.getNode(j));
                        if (pos == index.end()) continue;
                        const uns other = root(pos->second);
                        if (first == unsMax) first = other;
                        else group[other] = first;
                    }
                });
                for (uns i = 0; i < group.size(); i++)
                    group[i] = root(i);
                smallState.resize(nodes.size());
            }
        }
        uns post = nPostSmoothings;
        rvt lastError = std::numeric_limits<rvt>::infinity();
        const auto started = std::chrono::steady_clock::now();
        for (uns iV = 0; iV < limit; iV++) {
            // Iteration zero is reserved for initialization laws.
            curretIterN = iV + 1;

            // downward line of the V

            uns iDown = iDestLevel + 1;
            do {
                iDown--; // iDestLevel to 0, iDestLevel and 0 included (0 is the coarsest destination(!) level)
                    
                const FineCoarseConnectionDescription& hLevel = levels[iDown];
                ComponentSubCircuit& hGrid = *gc.fullCircuitInstances[hLevel.indexFineFullCircuit].component;
                ComponentSubCircuit& HGrid = *gc.fullCircuitInstances[hLevel.indexCoarseFullCircuit].component;

                // TODO: controllers; where?

                // relax

                if (reuse) sweeps[iDown].relax(hGrid,nPreSmoothings,damping);
                else hGrid.relaxDC(nPreSmoothings, damping);
                //hGrid.printNodesDC();
                //HGrid.printNodesDC();

                // Lh

                hGrid.calculateValueDC();
                hGrid.deleteD(true);
                hGrid.calculateCurrent(true);

                // R(uh)

                hGrid.restrictUDC(hLevel, *this);

                // LH

                HGrid.calculateValueDC();
                HGrid.deleteD(true);
                HGrid.calculateCurrent(true);

                // fH

                hGrid.restrictFDDC(hLevel, *this); // fH = R(fh) + R(dh) - dH

            } while (iDown != 0);

            // solve the coarsest grid (= level -1)

            gc.fullCircuitInstances[levels[0].indexCoarseFullCircuit].component->solveDC(); // d0 += f0 kell!

            // upward line of the V

            for (uns iUp = 0; iUp <= iDestLevel; iUp++) {
                    
                const FineCoarseConnectionDescription& hLevel = levels[iUp];
                ComponentSubCircuit& hGrid = *gc.fullCircuitInstances[hLevel.indexFineFullCircuit].component;

                // uh

                hGrid.uHMinusRestrictUhToDHNCDC(hLevel, *this); // dH_NonConcurrent = uH – R(uh)
                hGrid.prolongateDHNCAddToUhDC(hLevel, *this);   // uh += P(dH_NonConcurrent)

                // relax

                // The last undamped sweep also solves uncoupled diagonal rows exactly.
                const auto count = iUp == iDestLevel ? post : nPostSmoothings;
                if (reuse) sweeps[iUp].relax(hGrid,count,damping,true);
                else hGrid.relaxDC(count,damping,true);
            }

            if (!finest) continue;
            // Re-evaluate the physical equations, without a coarse-grid RHS.
            const auto evaluate = [&](bool trial) {
                destGrid.calculateValueDC();
                if (fieldMode && SimControl::nNonlinComponents) {
                    destGrid.deleteYii(true);
                    destGrid.calculateYiiDC();
                }
                destGrid.deleteD(true);
                for (NodeVariable* node : nodes)
                    node->clearPhysicalMagnitude();
                {
                    const bool saved = optimization::relativeConvergence;
                    optimization::relativeConvergence = true;
                    destGrid.calculateCurrent(true);
                    optimization::relativeConvergence = saved;
                }
                if (trial && (function_guard::failure.reason || function_guard::rangeFailure.rule)) {
                    // There was no pending error before this trial. Discard
                    // its diagnostics and re-evaluate the saved state.
                    function_guard::failure = {};
                    function_guard::rangeFailure = {};
                    return false;
                }
                CircuitStorage::RequireValidFunctionState(destLevel.indexFineFullCircuit);
                // Mixing and compensated sweeps both read the local balance
                // before FieldCheck::measure. Reject an invalid trial while the
                // last valid state is still available for restoration.
                if (fieldMode) for (uns i = 0; i < nodes.size(); ++i) {
                    const auto& node = *nodes[i];
                    const double u = node.getValueDC();
                    const double d = node.getDDC();
                    const double m = node.extension->physicalMagnitude.loadRvt(node.isConcurrent);
                    const double tolerance = std::fma(optimization::fieldBalanceRelative, m,
                                                      node.effectiveConvergenceProfile().balanceAbsolute);
                    if (std::isfinite(u) && std::isfinite(d) && std::isfinite(m) && m >= 0.
                        && std::isfinite(tolerance) && tolerance > 0. && std::isfinite(node.getYiiDC())) continue;
                    if (trial) return false;
                    throw hmgExcept("hmgMultigrid::solveDC",
                        "Non-finite fine-grid state or invalid balance in cycle %u, node %u: u=%g d=%g magnitude=%g tolerance=%g diagonal=%g.",
                        iV+1, i, u, d, m, tolerance, node.getYiiDC());
                }
                return true;
            };
            evaluate(false);
            if (combine) mix.propose(nodes,evaluate);
            rvt maxChange = rvt0;
            rvt maxBalance = rvt0;
            uns worst = 0;
            if (fieldMode) {
                // Refine a stalled branch balance without weakening its
                // tolerance. Check the original physical currents again and
                // include the unsaved low part in all measurement errors.
                bool refined = false;
                if (iV) {
                    struct Compensation {
                        bool saved = NodeVariable::compensatedIteration;
                        Compensation() { NodeVariable::compensatedIteration = true; }
                        ~Compensation() { NodeVariable::compensatedIteration = saved; }
                    } compensation;
                    refined = sweeps[iDestLevel].refine(destGrid,nodes,optimization::fieldBalanceRelative,
                                                        fields.refinementScale());
                    if (refined) {
                        ++refinements;
                        evaluate(false);
                    }
                }
                const double stateRatio = fields.measure(err, &previous, refined);
                maxChange = stateRatio * err;
                for (uns i = 0; i < nodes.size(); ++i) {
                    const auto& node = *nodes[i];
                    const double ratio = node.relativeBalanceError(optimization::fieldBalanceRelative);
                    if (ratio > maxBalance) {
                        maxBalance = ratio;
                        worst = i;
                    }
                    previous[i] = node.getValueDC();
                    if (refined) nodes[i]->extension->fieldTail = 0.;
                }
            } else {
                const rvt eps = std::numeric_limits<rvt>::epsilon();
                std::fill(smallState.begin(), smallState.end(), rvt0);
                for (uns i = 0; i < nodes.size(); i++) {
                    rvt& peak = smallState[group[i]];
                    peak = (std::max)(peak, std::abs(nodes[i]->getValueDC()));
                }
                for (uns i = 0; i < nodes.size(); i++) {
                    const NodeVariable& node = *nodes[i];
                    const rvt u = node.getValueDC();
                    const rvt d = node.getDDC();
                    const rvt m = node.extension->physicalMagnitude.loadRvt(node.isConcurrent);
                    if (!std::isfinite(u) || !std::isfinite(previous[i]) || !std::isfinite(d) || !std::isfinite(m))
                        throw hmgExcept("hmgMultigrid::solveDC", "Non-finite value in cycle %u, node %u.", iV + 1, i);
                    const rvt scale = (std::max)(std::abs(u), std::abs(previous[i]));
                    const rvt change = std::abs(u - previous[i]) / (1. + scale);
                    // Use the physical branch sum for relative balance. The diagonal
                    // converts the near-zero state allowance and rounding in u to
                    // the units of this equation, even for very weak conductances.
                    const rvt peak = (std::min)(smallState[group[i]], rvt(1.));
                    const rvt du = err * std::sqrt(eps) * peak + 16. * eps * scale;
                    const rvt allowed = err * m + du * std::abs(node.getYiiDC());
                    if (!std::isfinite(allowed) || !std::isfinite(change))
                        throw hmgExcept("hmgMultigrid::solveDC", "Invalid scale in cycle %u, node %u.", iV + 1, i);
                    const rvt balance = d == rvt0 ? rvt0 : (allowed > rvt0 ? std::abs(d) / allowed :
                                                           std::numeric_limits<rvt>::infinity());
                    maxChange = (std::max)(maxChange, change);
                    if (balance > maxBalance) {
                        maxBalance = balance;
                        worst = i;
                    }
                    previous[i] = u;
                }
            }
            if (fieldMode && ((maxChange <= err && maxBalance <= 1.) || (iV+1)%8 == 0)
                    && passive.evaluate(destGrid,nodes)) {
                passiveRatio = fields.checkBounds(err,passive);
                if (passiveRatio > 1. && maxChange <= err && maxBalance <= 1. && fields.hasMeasurements()) {
                    passive.tighten();
                    passiveRatio = fields.checkBounds(err,passive);
                }
                if (passiveRatio > 1.) {
                    maxChange = (std::max)(maxChange, rvt(passiveRatio * err));
                    if (iV+1 < limit) {
                        passive.improve(nodes);
                        ++corrections;
                    }
                }
            }
            const rvt error = (std::max)(maxChange / err, maxBalance);
            confirmations = error <= 1. ? confirmations + 1 : 0;
            const bool converged = confirmations >= 2;
            // A coarse correction can leave short waves on the finest grid.
            // Increase only its post-smoothing if eight cycles do not remove
            // a decade of error and the state is still changing. When only
            // local balance remains, keep working at the current cost.
            // Never adapt an explicitly fixed run.
            if (!requestedCycles && !converged && iV + 1 < limit && (iV + 1) % 8 == 0) {
                if (maxChange > err && error > lastError / 10. && post < 32)
                    post = (std::min)(2 * post, 32u);
                lastError = error;
            }
            if (iV + 1 == limit || (!requestedCycles && converged)) {
                if (fieldMode) {
                    fields.reportMeasurement();
                    if (combine) mix.report();
                    if (refinements) std::printf("Multigrid compensated balances: %u\n",refinements);
                    if (passiveRatio >= 0)
                        std::printf("Multigrid passive: bound/limit=%.9g corrections=%u\n", passiveRatio, corrections);
                    std::printf("Multigrid FIELD: cycle=%u state/limit=%.9g probe/limit=%.9g balance/limit=%.9g confirmations=%u\n",
                        iV+1, fields.fieldError, fields.probeError, maxBalance, confirmations);
                }
                if (!requestedCycles && !converged)
                    throw hmgExcept("hmgMultigrid::solveDC",
                        "Did not converge in %u V-cycles: change=%g ERR=%g balance/limit=%g node=%u d=%g.",
                        iV + 1, maxChange, err, maxBalance, worst, nodes[worst]->getDDC());
                const double mean = std::chrono::duration<double>(std::chrono::steady_clock::now() - started)
                    .count() / (iV + 1);
                std::printf("Multigrid DC: cycles=%u change=%.9g ERR=%.9g balance/limit=%.9g post=%u mean_s=%.9g %s\n",
                    iV + 1, maxChange, err, maxBalance, post, mean, converged ? "converged" : "fixed count, not converged");
                break;
            }
        }
    }
}


//***********************************************************************
}
//***********************************************************************
