//***********************************************************************
// HexMG Simulation Source
// Creation date:  2021. 09. 14.
// Creator:        László Pohl
//***********************************************************************


//***********************************************************************
#include "hmgComponent.h"
#include "hmgSimulation.h"
#include <cmath>
#include <chrono>
#include <cstdio>
#include "hmgOptimization.h"
#include "hmgFieldConvergence.h"
//***********************************************************************


//***********************************************************************
namespace nsHMG {
//***********************************************************************


//***********************************************************************
void bench_now(const std::string& phase) {
    using Clock = std::chrono::steady_clock;
    const auto now = Clock::now();
    static const auto start = now;
    static auto previous = now;
    const std::chrono::duration<double> elapsed = now - start;
    const std::chrono::duration<double> delta = now - previous;
    previous = now;
    std::printf("t=%14.7f sec, dt=%14.7f sec: %s\n", elapsed.count(), delta.count(), phase.c_str());
    std::fflush(stdout);
}

void Simulation::iterate() {
//***********************************************************************

}

//***********************************************************************
uns curretIterN = 0;
//***********************************************************************


//***********************************************************************
// The legacy defect metric is intentionally retained: it is not relative.
static inline rvt defectError(const ComponentBase::DefectCollector& d) {
//***********************************************************************
    const rvt e = (d.nodeNum == 0 ? rvt0 : d.sumDefect / d.nodeNum) + d.maxDefect;
    if (!(std::isfinite(e) && e >= rvt0))
        throw hmgExcept("defectError", "Non-finite or invalid iteration defect");
    return e;
}


//***********************************************************************
static inline void requireValidErr(rvt e) {
//***********************************************************************
    if (!(std::isfinite(e) && e > rvt0))
        throw hmgExcept("requireValidErr", "ERR must be finite and positive: %g", e);
}


//***********************************************************************
static inline void requireConverged(rvt e, rvt limit) {
    if (!(std::isfinite(e) && e <= limit))
        throw ConvergenceFailure("requireConverged", "Did not converge: error=%g, ERR=%g", e, limit);
}

// The cold DC predictor defers both heat and its derivative. A warm
// relative update can still lag the derivative alone, as before.
namespace {
struct DissipationStartup {
    explicit DissipationStartup(bool lag, bool defer = false) {
        SimControl::lagDissipationJacobian = lag;
        SimControl::deferInitialPower = defer;
    }
    ~DissipationStartup() {
        SimControl::lagDissipationJacobian = false;
        SimControl::deferInitialPower = false;
    }
};
}

// A separate path leaves the legacy and multigrid stopping rules unchanged.
void Simulation::runRelativeDC(bool timeStep, uns requestedIterations, bool canRetry) {
    if(requestedIterations==0) requireValidErr(err);
    const double relative=requestedIterations ? RunData{}.err : err;
    auto& storage=CircuitStorage::getInstance();
    std::vector<NodeVariable*> nodes;
    storage.fullCircuitInstances[fullCircuitID].component->collectConvergenceNodes(nodes);
    std::sort(nodes.begin(),nodes.end(),std::less<NodeVariable*>{});
    nodes.erase(std::unique(nodes.begin(),nodes.end()),nodes.end());
    for(auto* node:nodes) node->convergenceProfile.reset();
    std::set<NodeVariable*> configured;
    const auto resolve = [&](const auto& option) {
        const ComponentBase* component=storage.fullCircuitInstances[fullCircuitID].component.get();
        for(auto index:option.id.componentID) {
            const auto* sub=dynamic_cast<const ComponentSubCircuit*>(component);
            if(!sub || index>=sub->getNContainedComponents()) throw hmgExcept("convergence","Invalid component path %s",option.node.c_str());
            component=sub->getContainedComponent(index);
        }
        const auto* sub=dynamic_cast<const ComponentSubCircuit*>(component);
        DeepCDNodeID id{SimpleInterfaceNodeID2CDNode(option.id.nodeID,component->pModel->externalNs,
            sub?static_cast<const ModelSubCircuit*>(sub->pModel)->getInternalNodeSizes():InternalNodeSizePack{}),option.id.componentID,false};
        if(id.nodeID.type!=cdntInternal && id.nodeID.type!=cdntExternal)
            throw hmgExcept("convergence","Not a solved node: %s",option.node.c_str());
        auto* node=const_cast<NodeVariable*>(&storage.getNode(fullCircuitID,id));
        if(!std::binary_search(nodes.begin(),nodes.end(),node,std::less<NodeVariable*>{}))
            throw hmgExcept("convergence","Unsolved node: %s",option.node.c_str());
        return node;
    };
    for(const auto& option:optimization::convergenceNodes) {
        if(option.circuitId!=fullCircuitID) continue;
        auto* node=resolve(option);
        if(!configured.insert(node).second)
            throw hmgExcept("convergence","Unsolved or aliased repeated node: %s",option.node.c_str());
        node->convergenceProfile=option.profile;
    }
    const bool fieldMode = optimization::fieldConvergence && !requestedIterations;
    const double balanceRelative = fieldMode ? optimization::fieldBalanceRelative : relative;
    convergence::FieldCheck fields;
    if (fieldMode) fields.prepare(fullCircuitID, nodes, resolve);
    struct Compensation {
        bool previous = NodeVariable::compensatedIteration;
        explicit Compensation(bool enabled) { NodeVariable::compensatedIteration = enabled; }
        ~Compensation() { NodeVariable::compensatedIteration = previous; }
    } compensation(fieldMode);
    if (fieldMode) for (auto* node : nodes) node->extension->fieldTail = 0;
    const auto refresh=[&](bool timed = false) {
        for(auto* node:nodes) node->clearPhysicalMagnitude();
        CircuitStorage::CalculateControllersDC(fullCircuitID);
        if(timed) bench_now("CalculateControllersDC");
        CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
        if(timed) bench_now("CalculateValuesAndCurrentsDC");
    };
    const NodeVariable* stateWorst=nullptr;
    double stateOld=0, stateNew=0, stateAbsolute=0, stateReference=0;
    const auto measure=[&](bool change) {
        if (change && fieldMode) return fields.measure(relative);
        convergence::Collector result;
        for(auto* node:nodes) {
            try {
                const double error=change?node->relativeChangeError(relative):node->relativeBalanceError(balanceRelative);
                if(change && error>result.maximum()) {
                    stateWorst=node;stateOld=node->getAcceptedValueDC();stateNew=node->getValueDC();
                    const auto profile=node->effectiveConvergenceProfile();
                    stateAbsolute=profile.stateAbsolute;stateReference=profile.reference;
                }
                result.add(error);
            }
            catch(const std::exception& e) {
                throw hmgExcept("convergence","Circuit %u node %u/%u/%u/%u %s: %s",fullCircuitID,
                    node->nid[3],node->nid[2],node->nid[1],node->nid[0],change?"state":"balance",e.what());
            }
        }
        return result.maximum();
    };
    // Backtrack adaptive steps and FIELD updates. Preserve legacy and fixed counts.
    // Scales are frozen at the previous iterate, so growth of the physical
    // current cannot disguise a growing residual during the search.
    // A fixed G/R/I circuit is linear. Its first complete solve establishes
    // the local current scales. The previous (often zero) scales can turn
    // last-bit cancellation in the first solution into an apparent increase
    // of the merit function and damp away even an exact linear correction.
    auto& circuit = *storage.fullCircuitInstances[fullCircuitID].component;
    bool linear = fieldMode && circuit.hasFixedSweepTopology();
    // In a two-terminal conduction network a previously quiet row can
    // stall a whole Newton step. Keep the local search for controlled
    // multi-port devices and for a transient step with stored energy.
    bool conduction = linear && !timeStep;
    if (linear) circuit.visitDCElements([&](ComponentBase& element) {
        if ((!linear && !conduction) || dynamic_cast<ComponentConstR*>(&element) ||
            dynamic_cast<ComponentConstI*>(&element)) return;
        linear = false;
        if (element.getModel().getN_ExternalNodes()!=2 ||
            !dynamic_cast<Component_Function_Controlled_I_with_const_G*>(&element))
            conduction = false;
    });
    // Optical power is recomputed by the batch controller outside the
    // Jacobian. The DC residual of a trial point cannot predict that update.
    // Keep Newton limits and both final checks, but take the full outer step.
    const bool opticalDc = !timeStep && !storage.fullCircuitInstances[fullCircuitID].batches.empty();
    const bool adaptiveStep=timeStep && !requestedIterations && std::any_of(
        optimization::adaptiveVoltage.begin(),optimization::adaptiveVoltage.end(),
        [&](const auto& control){return control.circuitId==fullCircuitID;});
    const bool backtrack=fieldMode ? !linear && !opticalDc : adaptiveStep;
    // At a fixed time step the startup predictor is a block solve, not
    // a Newton direction. The initial (often zero) heat rates are not
    // valid weights for it. Search from the first physical iterate.
    const bool searchPredictor=fieldMode && (!timeStep || adaptiveStep);
    TimeState iterationCheckpoint;
    if (backtrack) {
        storage.fullCircuitInstances[fullCircuitID].component->collectTimeState(iterationCheckpoint);
        if (fieldMode) for (auto* node : nodes) iterationCheckpoint.add(node->extension->fieldTail);
        iterationCheckpoint.prepare();
    }
    std::vector<std::pair<double,double>> residualScales;
    if(backtrack)residualScales.resize(nodes.size());
    std::vector<unsigned char> quietAtStart;
    const auto merit=[&] {
        double sum=0;
        for(size_t i=0;i<nodes.size();++i){
            const double value=convergence::normalized(nodes[i]->getDDC(),residualScales[i].first,residualScales[i].second,balanceRelative);
            sum+=value*value;
        }
        return sum;
    };
    curretIterN=0;
    double stateError=0, balanceError=0;
    unsigned confirmations=0, unresolved=0, stalled=0;
    const unsigned limit=requestedIterations?requestedIterations:
        optimization::maxIterations?optimization::maxIterations:(timeStep?100u:101u);
    {
        // Before the first electrical solve the entire supply voltage can
        // appear on a single half-cell. Do not feed this fictitious heat
        // into the initial thermal predictor. Keep every other heat source.
        const bool cold = !timeStep && !requestedIterations && !circuitsWithDCState.contains(fullCircuitID);
        DissipationStartup predictor(cold, cold);
        refresh(!timeStep);
    }
    (void)measure(false); // Reject an invalid starting physical state before reduction.
    do {
        // One block-Picard startup update avoids a negative linearized
        // Joule source during startup. Every candidate, including the first,
        // is tested with the full physical heat, residuals and guards.
        const auto priorLimits = optimization::limitedNewtonSteps;
        bool shortened = false, noDescent = false;
        const bool search=backtrack && (curretIterN>0 || searchPredictor);
        double oldMerit=0;
        if(search){
            for(size_t i=0;i<nodes.size();++i)residualScales[i]={nodes[i]->extension->physicalMagnitude.loadRvt(nodes[i]->isConcurrent),nodes[i]->effectiveConvergenceProfile().balanceAbsolute};
            if (conduction) fields.scaleSearch(residualScales);
            else if (fieldMode && !timeStep && !curretIterN) {
                quietAtStart.resize(nodes.size());
                for (size_t i=0; i<nodes.size(); ++i)
                    quietAtStart[i] = residualScales[i].first==0. && nodes[i]->getDDC()==0.;
            }
            oldMerit=merit();
        }
        {
            DissipationStartup startup(curretIterN==0 && requestedIterations==0);
            CircuitStorage::ForwsubsBacksubsDC(fullCircuitID);
        }
        if(!timeStep && curretIterN==0) bench_now("ForwsubsBacksubsDC");
        if(search)iterationCheckpoint.capture();
        stateError=measure(true);
        CircuitStorage::AcceptIterationDC(fullCircuitID);
        if(!timeStep && curretIterN==0) bench_now("AcceptIterationDC");
        // Refresh the accepted candidate under the physical law, not the
        // iteration-zero initialization law. The next Jacobian needs this
        // same cached function value as the base of its numerical derivative.
        ++curretIterN;
        refresh(!timeStep && curretIterN==1); // Includes capacitor currents before accepting the step history.
        balanceError=measure(false);
        // An entire field can be unexcited at startup (e.g. a source
        // disabled during initialization). Its old residuals are
        // all zero, so filling its missing scale leaves oldMerit unchanged.
        if (search && conduction && curretIterN==1)
            fields.scaleSearch(residualScales,true);
        // Current-driven Joule heat first appears after the initial
        // electrical solve. A previously idle thermal row has neither a
        // scale nor a defect. Freeze its first physical scale for every
        // trial on this line. Never change the convergence checks.
        if (curretIterN==1 && !quietAtStart.empty()) {
            for (size_t i=0; i<nodes.size(); ++i) {
                if (quietAtStart[i])
                    residualScales[i].first=nodes[i]->extension->physicalMagnitude.loadRvt(nodes[i]->isConcurrent);
            }
        }
        if(search && balanceError>1 && merit()>oldMerit){
            double bestMerit=merit(),bestFactor=1;
            for(unsigned trial=1;trial<=(fieldMode ? 20u : 8u);++trial){
                const double factor=std::ldexp(1.,-static_cast<int>(trial));
                iterationCheckpoint.restore();
                for(auto* node:nodes)node->setVDC(node->getVDC()*factor);
                stateError=measure(true);CircuitStorage::AcceptIterationDC(fullCircuitID);refresh();
                const double value=merit();
                if(value<bestMerit){bestMerit=value;bestFactor=factor;}
                if(value<=oldMerit*(1-1e-4*factor))break;
            }
            iterationCheckpoint.restore();
            for(auto* node:nodes)node->setVDC(node->getVDC()*bestFactor);
            stateError=measure(true);CircuitStorage::AcceptIterationDC(fullCircuitID);refresh();
            balanceError=measure(false);
            shortened = bestFactor < 1;
            noDescent = bestFactor<=1./256 && bestMerit>=oldMerit*(1.-1.e-4);
            std::cout<<"NEWTON_BACKTRACK factor="<<bestFactor<<" merit="<<oldMerit<<" -> "<<bestMerit<<"\n";
        }
        if (fieldMode) {
            // The caller can restore the full time-step checkpoint. Do not
            // shortcut DC, fixed time steps, or a last attempt at minimum dt.
            stalled = noDescent && balanceError>1 && curretIterN>1 ? stalled+1 : 0;
            if(canRetry && stalled>=2)
                throw ConvergenceFailure("convergence","No descent in two damped steps of circuit %u",fullCircuitID);
            // Only a subsequent full solve at the accepted physical state
            // may confirm a small correction. Never use a damped predictor.
            if (curretIterN>1 && !shortened && priorLimits==optimization::limitedNewtonSteps &&
                NodeVariable::alpha==1 && stateError<=1 && balanceError<=1)
                ++confirmations;
            else confirmations=0;
            const bool limitedOutput = (fields.storedError>1 || fields.fieldStorage>1) && fields.correctionError<=.01 &&
                balanceError<=1 && curretIterN>1 &&
                !shortened && priorLimits==optimization::limitedNewtonSteps;
            unresolved = limitedOutput ? unresolved+1 : 0;
            std::cout << "Field iter " << curretIterN << " field=" << fields.fieldError << " probe="
                      << fields.probeError << " balance=" << balanceError << " confirmations=" << confirmations
                      << " storage=" << fields.storedError << " field_storage=" << fields.fieldStorage << std::endl;
            if (unresolved>=3) fields.reportMeasurement();
            if (unresolved>=3 && fields.fieldStorage>1)
                throw ConvergenceFailure("convergence","Circuit %u FIELD cannot resolve the requested state in stored potentials (ratio=%g). Use a referenced state.",
                                         fullCircuitID,fields.fieldStorage);
            if (unresolved>=3)
                throw ConvergenceFailure("convergence","Circuit %u FIELD_PROBE cannot resolve the requested difference in stored potentials (ratio=%g). Use a referenced state or a direct difference measurement.",
                                         fullCircuitID,fields.storedError);
        }
        std::cout << "Relative iter " << curretIterN << " state=" << stateError << " balance=" << balanceError << std::endl;
        if(!timeStep) bench_now(curretIterN==1 ? "Initial DC residual" : "iteration");
    } while(curretIterN<limit && (requestedIterations || stateError>1 || balanceError>1 || (fieldMode && confirmations<2)));
    if (fieldMode) fields.reportMeasurement();
    if (fieldMode && confirmations<2 && stateError<=1 && balanceError<=1)
        throw ConvergenceFailure("convergence","Circuit %u lacks two full field corrections in %u updates",fullCircuitID,curretIterN);
    if(!requestedIterations && !(stateError<=1 && balanceError<=1)) {
        if(stateWorst && stateError>1)
            std::cout<<"Convergence state node="<<stateWorst->nid[3]<<'/'<<stateWorst->nid[2]<<'/'<<stateWorst->nid[1]<<'/'<<stateWorst->nid[0]
                <<" old="<<stateOld<<" new="<<stateNew<<" absolute="<<stateAbsolute<<" reference="<<stateReference
                <<" role="<<static_cast<int>(stateWorst->convergenceRole)<<"\n";
        const NodeVariable* worst=nullptr;double worstError=0;
        for(const auto* node:nodes){const double value=node->relativeBalanceError(balanceRelative);if(value>worstError){worst=node;worstError=value;}}
        if(worst){const auto profile=worst->effectiveConvergenceProfile();
            std::cout<<"Convergence balance node="<<worst->nid[3]<<'/'<<worst->nid[2]<<'/'<<worst->nid[1]<<'/'<<worst->nid[0]
                <<" residual="<<worst->getDDC()<<" magnitude="<<worst->extension->physicalMagnitude.loadRvt(worst->isConcurrent)
                <<" absolute="<<profile.balanceAbsolute<<" role="<<static_cast<int>(worst->convergenceRole)<<"\n";}
    }
    if(!requestedIterations && !(stateError<=1 && balanceError<=1))
        throw ConvergenceFailure("convergence","Circuit %u did not converge in %u updates: normalized state=%g, balance=%g (both must be <=1)",
            fullCircuitID,curretIterN,stateError,balanceError);
    CircuitStorage::AcceptStepDC(fullCircuitID);
    circuitsWithDCState.insert(fullCircuitID);
}

void Simulation::runDC(uns requestedIterations) {
//***********************************************************************
    if (optimization::relativeConvergence) {
        runRelativeDC(false, requestedIterations);
        return;
    }
    if (requestedIterations == 0)
        requireValidErr(err);

    curretIterN = 0;
    CircuitStorage& gc = CircuitStorage::getInstance();

    bench_now("start DC");
    CircuitStorage::CalculateControllersDC(fullCircuitID);
    bench_now("CalculateControllersDC");
    {
        const bool cold = !requestedIterations && !circuitsWithDCState.contains(fullCircuitID);
        DissipationStartup predictor(cold, cold);
        CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
        bench_now("CalculateValuesAndCurrentsDC");
        CircuitStorage::ForwsubsBacksubsDC(fullCircuitID);
    }
    ComponentBase::DefectCollector firstVoltageDefect =
        gc.fullCircuitInstances[fullCircuitID].component->collectVoltageDefectDC();
    bench_now("ForwsubsBacksubsDC");
    CircuitStorage::AcceptIterationDC(fullCircuitID);
    bench_now("AcceptIterationDC");

    curretIterN++;

    CircuitStorage::CalculateControllersDC(fullCircuitID);
    bench_now("CalculateControllersDC");
    CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
    bench_now("CalculateValuesAndCurrentsDC");

    rvt max_error = defectError(firstVoltageDefect) +
        defectError(gc.fullCircuitInstances[fullCircuitID].component->collectCurrentDefectDC());
    if (!std::isfinite(max_error))
        throw hmgExcept("Simulation::runDC", "Non-finite first iteration");

    for (uns i = 0; requestedIterations != 0 ? i < requestedIterations - 1 : (i == 0 || max_error > err) &&
        curretIterN < (optimization::maxIterations ? optimization::maxIterations : 101u); i++) {
        CircuitStorage::ForwsubsBacksubsDC(fullCircuitID);
        ComponentBase::DefectCollector v = gc.fullCircuitInstances[fullCircuitID].component->collectVoltageDefectDC();
        CircuitStorage::AcceptIterationDC(fullCircuitID);
        curretIterN++;
        CircuitStorage::CalculateControllersDC(fullCircuitID);
        CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
        ComponentBase::DefectCollector c = gc.fullCircuitInstances[fullCircuitID].component->collectCurrentDefectDC();

        rvt cErr = defectError(c);
        rvt vErr = defectError(v);
        max_error = cErr + vErr;
        if (!std::isfinite(max_error))
            throw hmgExcept("Simulation::runDC", "Non-finite iteration");
        std::cout << "Iter " << (i + 1) << "    error = " << max_error << "    I error = " << cErr << "    V error = " << vErr << std::endl;
#ifdef HMG_DEBUGPRINT
        std::cout << std::endl;
        gc.fullCircuitInstances[fullCircuitID].component->printNodeValueDC(0);
#endif
        bench_now("iteration");
    }

    if (requestedIterations == 0)
        requireConverged(max_error, err);

    CircuitStorage::AcceptStepDC(fullCircuitID);
    circuitsWithDCState.insert(fullCircuitID);
}

//***********************************************************************
void Simulation::runTimeStep(uns requestedIterations) {
//***********************************************************************
    if (optimization::relativeConvergence) {
        runRelativeDC(true, requestedIterations);
        return;
    }
    if (requestedIterations == 0)
        requireValidErr(err);
    curretIterN = 0;
    rvt max_error = 1000.0 * err;
    CircuitStorage& gc = CircuitStorage::getInstance();
    for (uns i = 0; requestedIterations != 0 ? i < requestedIterations : (i == 0 || max_error > err) &&
        i < (optimization::maxIterations ? optimization::maxIterations : 100u); i++) {
        CircuitStorage::CalculateControllersDC(fullCircuitID);
        CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
        ComponentBase::DefectCollector c = gc.fullCircuitInstances[fullCircuitID].component->collectCurrentDefectDC();
        CircuitStorage::ForwsubsBacksubsDC(fullCircuitID);
        ComponentBase::DefectCollector v = gc.fullCircuitInstances[fullCircuitID].component->collectVoltageDefectDC();
        CircuitStorage::AcceptIterationDC(fullCircuitID);
        curretIterN++;
        max_error = defectError(c) + defectError(v);
        if (!std::isfinite(max_error))
            throw hmgExcept("Simulation::runTimeStep", "Non-finite iteration");
        std::cout << "    error = " << max_error << std::endl;
    }

    if (requestedIterations == 0)
        requireConverged(max_error, err);

    CircuitStorage::CalculateControllersDC(fullCircuitID);
    CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
    (void)defectError(gc.fullCircuitInstances[fullCircuitID].component->collectCurrentDefectDC());
    CircuitStorage::AcceptStepDC(fullCircuitID);
#ifdef HMG_DEBUGPRINT
    std::cout << std::endl;
    gc.fullCircuitInstances[fullCircuitID].component->printNodeValueDC(0);
#endif
}

void Simulation::runAdaptiveTimeStep(const RunData& runData, const optimization::AdaptiveVoltage& control) {
    const auto previousPrecision=std::cout.precision(17);
    struct RestorePrecision { std::streamsize value; ~RestorePrecision(){std::cout.precision(value);} } precision{previousPrecision};
    if(runData.iterNumSPD)throw hmgExcept("ADAPTIVE_VOLTAGE","ITER/ITERS cannot certify convergence of an adaptive step");
    requireValidErr(err);
    auto& storage=CircuitStorage::getInstance();
    auto* component=storage.fullCircuitInstances[fullCircuitID].component.get();
    TimeState checkpoint;
    component->collectTimeState(checkpoint);
    checkpoint.add(&SimControl::timeStepStart);checkpoint.add(&SimControl::timeStepStop);
    checkpoint.add(&SimControl::dt);checkpoint.add(&SimControl::iter);checkpoint.add(&SimControl::stepError);
    checkpoint.add(timeFreqValue);checkpoint.add(dtValue);
    checkpoint.prepare();
    unsigned acceptedIteration=curretIterN;
    const auto restore=[&] {checkpoint.restore();curretIterN=acceptedIteration;};
    std::vector<const NodeVariable*> monitored;
    std::vector<std::pair<const NodeVariable*,double>> absolute;
    std::vector<std::pair<optimization::AdaptiveMark*,const NodeVariable*>> observations;
    size_t observed=0,emitted=0;
    for(auto& item:optimization::adaptiveMarks)if(item.circuitId==fullCircuitID) {
        ++observed;
        if(item.emitted)++emitted;
        else observations.emplace_back(&item,&CircuitStorage::limitNode(fullCircuitID,item.id));
    }
    for(const auto& node:optimization::adaptiveVoltageNodes) {
        if(node.circuitId!=fullCircuitID)continue;
        const auto* v=&CircuitStorage::limitNode(fullCircuitID,node.id);
        if(node.absoluteLimit>0.)absolute.emplace_back(v,node.absoluteLimit);
        else monitored.push_back(v);
    }
    const rvt target=runData.isDT?SimControl::timeStepStop.getValueDC()+runData.fTauDtT:runData.fTauDtT;
    rvt acceptedTime=SimControl::timeStepStop.getValueDC();
    if(!std::isfinite(target)||target<=acceptedTime)throw hmgExcept("ADAPTIVE_VOLTAGE","Target time must be finite and later than accepted time");
    rvt step=target-acceptedTime;
    unsigned intermediate=0, holdGrowth=0;
    while(acceptedTime<target) {
        const bool countLimit=control.maximumIntermediateSteps && intermediate>=control.maximumIntermediateSteps;
        if(countLimit)step=target-acceptedTime;
        std::vector<rvt> previous;previous.reserve(monitored.size()+absolute.size());
        for(const auto* node:monitored)previous.push_back(node->getAcceptedValueDC());
        for(const auto& v:absolute)previous.push_back(v.first->getAcceptedValueDC());
        double rejectedChange=0.;
        while(true) {
            step=std::min(step,target-acceptedTime);
            const rvt candidate=acceptedTime+step;
            const rvt rounding=8*std::numeric_limits<rvt>::epsilon()*std::max(std::abs(target),std::abs(candidate));
            const rvt trialEnd=step>=target-acceptedTime || target-candidate<=rounding?target:candidate;
            if(!(trialEnd>acceptedTime))throw hmgExcept("ADAPTIVE_VOLTAGE","Time step is below representable resolution at %g s",acceptedTime);
            SimControl::stepTransientWithTStop(trialEnd);
            timeFreqValue=trialEnd;dtValue=SimControl::dt.getValueDC();
            SimControl::stepError.setValueDC(rvt0);
            bool nonconverged=false;
            try {
                try {
                    if(!absolute.empty() && step>control.minimumStep && !countLimit)
                        runRelativeDC(true,0,true);
                    else runTimeStep();
                }
                catch(const ConvergenceFailure& error) {
                    // The final attempt cannot be split again once the requested
                    // number of intermediate states has been committed. ACCEPT_LAST
                    // remains restricted to steps at or below minimumStep.
                    if(countLimit && step>control.minimumStep)
                        throw ConvergenceFailure("ADAPTIVE_VOLTAGE",
                            "Intermediate-step limit of %u reached before %g s. Cannot retry: %s",
                            control.maximumIntermediateSteps,target,error.what());
                    if(countLimit && !absolute.empty())throw;
                    if(step>control.minimumStep) {
                        restore();++optimization::adaptiveRejectedSteps;
                        std::cout<<"ADAPTIVE_VOLTAGE: rejected nonconverged t="<<trialEnd<<" dt="<<step<<" s\n";
                        if(!absolute.empty())holdGrowth=3;
                        step=std::max(control.minimumStep,step/(absolute.empty()?2:4));continue;
                    }
                    if(!control.acceptNonconverged)throw;
                    // Only a finite, material-valid last iterate is admissible.
                    // The residual is refreshed with OLD histories before accept.
                    CircuitStorage::CalculateControllersDC(fullCircuitID);
                    CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
                    checkpoint.requireFinite();
                    const rvt defect=defectError(component->collectCurrentDefectDC());
                    CircuitStorage::AcceptStepDC(fullCircuitID);nonconverged=true;
                    std::cout<<"HEXMG_WARNING NONCONVERGED_STEP circuit="<<control.circuit<<" t="<<trialEnd
                        <<" dt="<<dtValue<<" defect="<<defect<<" "<<error.what();
                }
                checkpoint.requireFinite();
                rvt maximumChange=0;
                for(size_t i=0;i<monitored.size();++i) {
                    const rvt value=monitored[i]->getAcceptedValueDC();
                    const rvt change=std::abs(value-previous[i])/(std::abs(previous[i])+rvt(1e-6));
                    if(!std::isfinite(change))throw hmgExcept("ADAPTIVE_VOLTAGE","Non-finite monitored voltage");
                    maximumChange=std::max(maximumChange,change);
                }
                double ratio=0.;
                for(size_t i=0;i<absolute.size();++i) {
                    const auto [node,limit]=absolute[i];
                    const double delta=std::abs(node->getAcceptedValueDC()-previous[monitored.size()+i]);
                    if(!std::isfinite(delta))throw hmgExcept("ADAPTIVE_DELTA","Non-finite monitored state");
                    ratio=std::max(ratio,delta/limit);
                }
                if(ratio>1.) {
                    if(step<=control.minimumStep || countLimit)
                        throw hmgExcept("ADAPTIVE_DELTA","State limit exceeded (ratio=%g) at %s",ratio,
                            countLimit?"intermediate-step limit":"minimum step");
                    restore();++optimization::adaptiveRejectedSteps;
                    std::cout<<"ADAPTIVE_DELTA: rejected ratio="<<ratio<<" dt="<<step<<" s\n";
                    step=std::max(control.minimumStep,step*std::clamp(.8/ratio,.125,.5));
                    continue;
                }
                const bool tooLarge=maximumChange>control.relativeLimit;
                if(tooLarge && step>control.minimumStep && !countLimit) {
                    restore();++optimization::adaptiveRejectedSteps;
                    std::cout<<"ADAPTIVE_VOLTAGE: rejected change="<<maximumChange<<" dt="<<step<<" s\n";
                    const double excess=maximumChange/control.relativeLimit;
                    // Large source jumps are independent of dt. For smaller
                    // changes avoid restarting at the minimum on every retry.
                    if(!absolute.empty() && excess<4. && (!rejectedChange || maximumChange<.95*rejectedChange))
                        step=std::max(control.minimumStep,step*(.75/excess));
                    else step=control.minimumStep;
                    rejectedChange=maximumChange;
                    continue;
                }
                if(!absolute.empty())std::cout<<"ADAPTIVE_DELTA: ratio="<<ratio<<"\n";
                acceptedTime=SimControl::timeStepStop.getValueDC();
                if(tooLarge) {
                    ++optimization::adaptiveForcedSteps;
                    std::cout<<"ADAPTIVE_VOLTAGE: change limit exceeded at "<<(countLimit?"intermediate-step limit":"minimum step")<<"; ";
                }
                std::cout<<"ADAPTIVE_VOLTAGE: accepted t="<<acceptedTime<<" dt="<<dtValue<<" change="<<maximumChange
                    <<" converged="<<(!nonconverged)<<"\n";
                ++optimization::adaptiveAcceptedSteps;
                if(observed) {
                    if(!nonconverged)for(auto [item,node]:observations) {
                        if(item->emitted)continue;
                        const double value=node->getAcceptedValueDC();
                        if(!std::isfinite(value) || (item->rising?value<item->threshold:value>item->threshold))continue;
                        item->emitted=true;++emitted;
                        std::cout<<"HEXMG_MARK "<<control.circuit<<" "<<item->key<<" "<<acceptedTime<<" "<<value<<"\n";
                    }
                    if(acceptedTime>=target)
                        std::cout<<"HEXMG_MARKS "<<control.circuit<<" "<<observed<<" "<<emitted<<" "
                                 <<(intermediate+1)<<" "<<acceptedTime<<"\n";
                }
                if(acceptedTime<target) {
                    ++intermediate;
                    for(auto& save:optimization::adaptiveSaveProbes)if(save.circuitId==fullCircuitID) {
                        const std::string file="adaptive_"+save.circuit+".res";
                        storage.save(false,false,true,save.written,unsMax,file.c_str(),save.probeIds);
                        save.written=true;
                    }
                }
                checkpoint.capture();acceptedIteration=curretIterN;
                // Keep the relative-only schedule unchanged. After a limited
                // state change, leave headroom and avoid repeated overshoots.
                if(absolute.empty())step=std::min(target-acceptedTime,step*8);
                else {
                    // A forced voltage jump at minimum dt should not pin
                    // a purely resistive response to the minimum forever.
                    const double used=tooLarge?ratio:std::max(ratio,maximumChange/control.relativeLimit);
                    double growth=std::clamp(.8/std::max(.1,used),.8,4.);
                    if(holdGrowth) {
                        --holdGrowth;
                        growth=std::min(growth,1.);
                    } else if(curretIterN>7)growth=std::min(growth,1.25);
                    step=std::min(target-acceptedTime,std::max(control.minimumStep,step*growth));
                }
                break;
            } catch(...) {restore();throw;}
        }
    }
}

void Simulation::runAC() {

//***********************************************************************
    CircuitStorage& gc = CircuitStorage::getInstance();
    auto* component=gc.fullCircuitInstances[fullCircuitID].component.get();
    // Zero denotes the artificial first DC/Newton update in legacy junction
    // functions. A supplied operating point is already a physical state.
    // Keep the caller's counter intact, including when validation throws.
    struct PhysicalIteration {
        uns previous=curretIterN;
        PhysicalIteration() { if(curretIterN==0)curretIterN=1; }
        ~PhysicalIteration() { curretIterN=previous; }
    } physicalIteration;
    // Refresh functions at the supplied/current real state, without a Newton
    // solve, node reset or timestep acceptance. Capacitor DC current/history
    // must survive AC inserted between two time steps.
    CircuitStorage::CalculateControllersDC(fullCircuitID);
    struct PreparingSmallSignal {
        PreparingSmallSignal() { SimControl::preparingSmallSignal=true; }
        ~PreparingSmallSignal() { SimControl::preparingSmallSignal=false; }
    };
    {
        PreparingSmallSignal scope;
        CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
    }
    std::vector<NodeVariable*> state;
    component->collectConvergenceNodes(state);
    for(const auto* node:state) if(!std::isfinite(node->getValueDC()))
        throw hmgExcept("SMALL_SIGNAL_OPERATING_POINT","Non-finite state in circuit %u",fullCircuitID);
    (void)defectError(component->collectCurrentDefectDC());
    if (!circuitsBuiltForAC.contains(fullCircuitID)) {
        component->buildForAC();
        circuitsBuiltForAC.insert(fullCircuitID);
    }
    const auto solve = [&]() {
        component->forwsubs(false);
        CircuitStorage::RequireValidFunctionState(fullCircuitID);
        component->backsubs(false);
        CircuitStorage::RequireValidFunctionState(fullCircuitID);
    };
    if (!optimization::fieldConvergence) {
        component->deleteD(false);
        component->calculateCurrent(false);
        CircuitStorage::RequireValidFunctionState(fullCircuitID);
        solve();
        component->acceptIterationAndStepAC();
        component->deleteD(false);
        component->calculateCurrent(false);
    } else {
        requireValidErr(err);
        std::sort(state.begin(),state.end(),std::less<NodeVariable*>{});
        state.erase(std::unique(state.begin(),state.end()),state.end());
        const auto resolve = [&](const auto& option) {
            auto* node = const_cast<NodeVariable*>(&CircuitStorage::limitNode(fullCircuitID,option.id));
            if (!std::binary_search(state.begin(),state.end(),node,std::less<NodeVariable*>{}))
                throw hmgExcept("convergence","Unsolved AC node: %s",option.node.c_str());
            return node;
        };
        convergence::FieldCheck fields;
        fields.prepare(fullCircuitID,state,resolve);
        struct ACWorkspace {
            const std::vector<NodeVariable*>& nodes;
            std::vector<cplx> saved;
            explicit ACWorkspace(const std::vector<NodeVariable*>& list) : nodes(list) {
                saved.reserve(nodes.size());
                for (auto* node : nodes) {
                    // Each frequency is an independent linear system. A
                    // previous, nonzero solution would make a zero drive
                    // converge to tiny round-off instead of exactly zero.
                    node->setValue0AC(cplx0);
                    node->setVAC(cplx0);
                    saved.push_back(node->getFAC());
                    node->setFAC(cplx0);
                }
                HmgFunction::refineDerivativeAC = true;
                NodeVariable::compensateAC = true;
            }
            ~ACWorkspace() {
                SimControl::reuseACReduction = false;
                HmgFunction::refineDerivativeAC = false;
                NodeVariable::compensateAC = false;
                NodeVariable::collectBalanceAC = false;
                for (size_t i = 0; i < nodes.size(); ++i) nodes[i]->setFAC(saved[i]);
            }
        } scratch(state);
        const auto refresh = [&]() {
            component->deleteD(false);
            for (auto* node : state) node->extension->physicalMagnitude.store(0.,node->isConcurrent);
            NodeVariable::collectBalanceAC = true;
            component->calculateCurrent(false);
            NodeVariable::collectBalanceAC = false;
            CircuitStorage::RequireValidFunctionState(fullCircuitID);
            double result = 0.;
            for (const auto* node : state) {
                const double scale = node->extension->physicalMagnitude.loadRvt(node->isConcurrent);
                result = std::max(result,convergence::normalized(std::abs(node->getDAC()),scale,
                    node->effectiveConvergenceProfile().balanceAbsolute,optimization::fieldBalanceRelative));
            }
            return result;
        };
        refresh();
        unsigned confirmed = 0;
        for (unsigned i = 1; ; ++i) {
            solve();
            SimControl::reuseACReduction = true;
            const double change = fields.measureAC(err);
            component->acceptIterationAndStepAC();
            const double balance = refresh();
            confirmed = change <= 1. && balance <= 1. ? confirmed+1 : 0;
            if (confirmed >= 2) {
                fields.reportMeasurement();
                std::printf("AC FIELD: steps=%u field=%.9g probe=%.9g balance=%.9g\n",
                    i,fields.fieldError,fields.probeError,balance);
                break;
            }
            if (i >= (optimization::maxIterations ? optimization::maxIterations : 12)) {
                fields.reportMeasurement();
                if (fields.storedError > 1.)
                    throw ConvergenceFailure("convergence","AC FIELD_PROBE cannot resolve the requested difference in stored potentials (ratio=%g)",fields.storedError);
                throw ConvergenceFailure("convergence","Circuit %u failed AC FIELD checks in %u steps (field=%g, probe=%g, balance=%g)",
                    fullCircuitID,i,fields.fieldError,fields.probeError,balance);
            }
        }
    }
    circuitsWithDCState.insert(fullCircuitID);
#ifdef HMG_DEBUGPRINT
    std::cout << std::endl;
    gc.fullCircuitInstances[fullCircuitID].component->printNodeValueAC(0);
#endif
}


//***********************************************************************
void Simulation::run(const RunData& runData) {
//***********************************************************************

    analysisType = runData.analysisType;
    err = runData.err;
    fullCircuitID = runData.fullCircuitID;
    dtValue = rvt0;

    // ******************************************************************
    // MULTIGRID
    // ******************************************************************

    if (runData.isMultigrid) {
        if (analysisType != atDC)
            throw hmgExcept("Simulation::run", "Multigrid supports DC only.");
        requireValidErr(err);
        if(!optimization::adaptiveVoltage.empty())throw hmgExcept("ADAPTIVE_VOLTAGE","Multigrid adaptive execution is not implemented");
        if(!optimization::smallSignalOperatingPoints.empty())
            throw hmgExcept("SMALL_SIGNAL_OPERATING_POINT","Operating-point initialization is not implemented for multigrid runs");
        if(!optimization::transientInitialTemperatures.empty())
            throw hmgExcept("TRANSIENT_INITIAL_TEMPERATURE","Thermal initialization is not implemented for multigrid runs");
        if(!optimization::functionGuards.empty()||!optimization::functionRanges.empty())throw hmgExcept("FUNCTION_GUARD","Guarded functions are not implemented for multigrid runs");
        if(optimization::relativeConvergence && !optimization::fieldConvergence)
            throw hmgExcept("convergence","Relative convergence is not implemented for multigrid runs");

        if (runData.isInitial)
            SimControl::setInitialDC();
        else
            SimControl::setFinalDC();
        // TODO: runData.isPre
        timeFreqValue = rvt0;
        dtValue = rvt0;

        CircuitStorage& gc = CircuitStorage::getInstance();
        gc.multiGrids[runData.fullCircuitID]->solveDC(err, runData.iterNumSPD, optimization::maxIterations); // fullCircuitID used as choosing the multigrid (in most cases only one multigrid is defined => fullCircuitID == 0
#ifdef HMG_DEBUGPRINT
        std::cout << std::endl;

        gc.fullCircuitInstances[1].component->printNodeValueDC(0);
        std::cout << std::endl;
        gc.fullCircuitInstances[0].component->printNodeValueDC(0);
#endif
        return;
    }

    // ******************************************************************
    // END MULTIGRID
    // ******************************************************************

    bool thermalInitialized = false;
    if(analysisType==atTimeStep) {
        for(auto& option:optimization::transientInitialTemperatures) {
            if(option.circuitId!=fullCircuitID || (option.started && !runData.isInitial)) continue;
            SimControl::setInitialDC();
            timeFreqValue=rvt0; dtValue=rvt0;
            SimControl::stepError.setValueDC(rvt0);
            auto* component=CircuitStorage::getInstance().fullCircuitInstances[fullCircuitID].component.get();
            component->resetNodes(true);
            if(!option.defaultRails) component->initializeThermalNodes(option.temperature);
            CircuitStorage::CalculateControllersDC(fullCircuitID);
            CircuitStorage::CalculateValuesAndCurrentsDC(fullCircuitID);
            CircuitStorage::AcceptStepDC(fullCircuitID);
            option.started=true; circuitsWithDCState.insert(fullCircuitID); thermalInitialized=true;
            if(option.defaultRails) std::cout << "HEXMG_OPT: transient initial state DEFAULT_RAILS; no DC solve\n";
            else std::cout << "HEXMG_OPT: transient initial temperature " << option.temperature << " C; no DC solve\n";
        }
    }
    const bool suppliedOperatingPoint=(analysisType==atAC || analysisType==atTimeConst) &&
        std::any_of(optimization::smallSignalOperatingPoints.begin(),optimization::smallSignalOperatingPoints.end(),
            [&](const auto& option) { return option.circuitId==fullCircuitID; });
    if(suppliedOperatingPoint && !circuitsWithDCState.contains(fullCircuitID))
        std::cout << "HEXMG_OPT: small signal from supplied/current state; no DC solve\n";
    if (!thermalInitialized && !suppliedOperatingPoint && ((!circuitsWithDCState.contains(fullCircuitID) && (analysisType == atTimeStep || analysisType == atAC || analysisType == atTimeConst)) || (analysisType == atTimeStep && runData.isInitial))) {
        SimControl::setInitialDC();
        // TODO: runData.isPre
        timeFreqValue = rvt0;
        dtValue = rvt0;
        SimControl::stepError.setValueDC(rvt0);
        // ITER/ITERS on a timestep does not limit its automatic initial DC.
        // ERR is ignored for a fixed-step request, including this hidden solve.
        const rvt requestedErr = err;
        if (analysisType == atTimeStep && runData.iterNumSPD != 0) err = RunData{}.err;
        runDC();
        err = requestedErr;
    }
    switch (analysisType) {
        case atDC: {
            if(runData.isInitial)
                SimControl::setInitialDC();
            else
                SimControl::setFinalDC();
            // TODO: runData.isPre
            timeFreqValue = rvt0;
            dtValue = rvt0;
            SimControl::stepError.setValueDC(rvt0);
            runDC(runData.iterNumSPD);
        }
        break;
        case atTimeStep: {
            const auto adaptive=std::find_if(optimization::adaptiveVoltage.begin(),optimization::adaptiveVoltage.end(),
                [&](const auto& control){return control.circuitId==fullCircuitID;});
            if(adaptive!=optimization::adaptiveVoltage.end()) {runAdaptiveTimeStep(runData,*adaptive);break;}

            if (runData.isDT)
                SimControl::stepTransientWithDT(runData.fTauDtT);
            else
                SimControl::stepTransientWithTStop(runData.fTauDtT);
            // TODO: runData.isPre
            timeFreqValue = SimControl::timeStepStop.getValueDC();
            dtValue = SimControl::dt.getValueDC();
            SimControl::stepError.setValueDC(rvt0);
            std::cout << "Time = " << timeFreqValue << " s\n";
            runTimeStep(runData.iterNumSPD);
        }
        break;
        case atAC: {
            SimControl::setComplexFrequencyForAC(runData.fTauDtT);
            timeFreqValue = SimControl::getFrequency();
            runAC();
        }
        break;
        case atTimeConst: {
            if (runData.isTau)
                SimControl::setComplexFrequencyForTimeConst(rvt1 / (2 * hmgPi * runData.fTauDtT), runData.iterNumSPD);
            else
                SimControl::setComplexFrequencyForTimeConst(runData.fTauDtT, runData.iterNumSPD);
            timeFreqValue = SimControl::getFrequency();
            isTau = runData.isTau;
            runAC();
        }
        break;
        default:
            throw hmgExcept("Simulation::run", "unknown analysis Type: %u", (uns)analysisType);
    }
}


}
