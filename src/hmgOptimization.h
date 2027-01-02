#pragma once
#include <atomic>
#include <array>
#include <charconv>
#include <cmath>
#include <set>
#include <map>
#include <cctype>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "hmgCommon.h"
#include "hmgException.h"
#include "hmgFunctionGuard.h"

namespace nsHMG::optimization {
enum class Precision { Extended, Double, Auto };
inline bool enabled = false; // Explicitly enabled by the optimized executable.
inline Precision precision = Precision::Extended;
inline bool precisionSeen = false;
// SUNRED's DC elimination tree is independent of the LEVEL0 leaf mode.
// DOUBLE preserves the previous tree matrices unless explicitly overridden.
inline Precision sunredPrecision = Precision::Double;
inline bool sunredPrecisionSeen = false;
inline bool threadsSeen = false;
inline unsigned maxIterations = 0; // Zero preserves legacy full-solve bounds.
inline bool maxIterationsSeen = false;
struct TransientInitialTemperature {
    std::string circuit;
    double temperature = 0;
    unsigned circuitId = 0;
    bool started = false;
    bool defaultRails = false;
};
inline std::vector<TransientInitialTemperature> transientInitialTemperatures;
struct SmallSignalOperatingPoint { std::string circuit; unsigned circuitId=0; };
inline std::vector<SmallSignalOperatingPoint> smallSignalOperatingPoints;
struct ConvergenceProfile { double reference=0, stateAbsolute=1e-6, balanceAbsolute=1e-12; };
inline bool relativeConvergence = false;
// FIELD is opt-in. The residual limits are independent of the requested
// potential accuracy. A separate set of groups is built for each circuit.
inline bool fieldConvergence = false;
inline bool mgExtrapolate = false;
inline double fieldBalanceRelative = 1.e-8;
struct FieldNode {
    std::string circuit, node, group;
    double reference = 0;
    unsigned circuitId = 0;
    DeepInterfaceNodeID id;
};
enum class FieldAggregation { Point, Profile, Average, Sampled };
struct FieldProbe {
    FieldNode positive, negative; // "-" means the positive field's reference
    double absolute = 0;
    std::string series;
    FieldAggregation aggregation = FieldAggregation::Point;
    double weight = 1.;
    unsigned sample = 0;
    double fixedWeight = 0.;
};
inline std::vector<FieldNode> fieldNodes;
inline std::vector<FieldProbe> fieldProbes;
inline ConvergenceProfile convergenceDefault;
struct NodeConvergenceOption {
    std::string circuit, node;
    ConvergenceProfile profile;
    unsigned circuitId = 0;
    DeepInterfaceNodeID id;
};
inline std::vector<NodeConvergenceOption> convergenceNodes;
struct NewtonForwardLimit {
    std::string circuit, anode, cathode;
    double maximumStep=0;
    unsigned circuitId=0;
    DeepInterfaceNodeID anodeId, cathodeId;
};
inline std::vector<NewtonForwardLimit> newtonForwardLimits;
inline unsigned long long limitedNewtonSteps=0;
struct AdaptiveVoltage {
    std::string circuit;
    double relativeLimit=0, minimumStep=0;
    unsigned maximumIntermediateSteps=0, circuitId=0;
    bool acceptNonconverged=false;
};
struct AdaptiveVoltageNode {
    std::string circuit,node;
    unsigned circuitId=0;
    DeepInterfaceNodeID id;
    double absoluteLimit=0.; // zero selects the original relative voltage test
};
// Observations are independent of adaptive step control. Emit a single
// threshold event per key, only after an accepted, converged step.
struct AdaptiveMark {
    std::string circuit,node;
    unsigned key=0, circuitId=0;
    DeepInterfaceNodeID id;
    double threshold=0.;
    bool rising=false, emitted=false;
};
inline std::vector<AdaptiveMark> adaptiveMarks;
inline std::vector<AdaptiveVoltage> adaptiveVoltage;
inline std::vector<AdaptiveVoltageNode> adaptiveVoltageNodes;
inline std::vector<std::string> adaptiveNonconvergence;
struct AdaptiveSaveProbes {
    std::string circuit;
    std::vector<std::string> names;
    std::vector<unsigned> probeIds;
    unsigned circuitId=0;
    bool written=false;
};
inline std::vector<AdaptiveSaveProbes> adaptiveSaveProbes;
inline unsigned long long adaptiveAcceptedSteps=0,adaptiveRejectedSteps=0,adaptiveForcedSteps=0;

inline std::vector<function_guard::Rule> functionGuards;
inline std::vector<function_guard::RangeRule> functionRanges;
struct FunctionDerivative {
    std::string name, derivative;
    unsigned parameter=0, functionId=0, derivativeId=0;
    bool bound=false;
};
inline std::vector<FunctionDerivative> functionDerivatives;
inline bool unsupportedWarned = false;
inline std::atomic<unsigned long long> doubleSteps{0}, extendedFallbacks{0};
inline std::vector<std::string> tokens(std::string line) {
    const auto semicolon = line.find(';'), slash = line.find("//");
    line.resize(std::min(line.size(), std::min(semicolon, slash)));
    for (char& c : line) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    std::istringstream stream(line); std::vector<std::string> result; std::string token;
    while (stream >> token) result.push_back(token);
    return result;
}
inline bool knownHeader(const std::string& header, const std::string& file, unsigned line) {
    if (!enabled) return false;
    const auto t = tokens(header);
    if(t.size()>=3 && t[1]=="HEXMG_OPT" && t[2]=="1" && t.size()!=3)
        throw hmgExcept("HEXMG_OPT","invalid version-1 header in %s, line %u",file.c_str(),line);
    const bool known = t == std::vector<std::string>{".OPTIONAL", "HEXMG_OPT", "1"};
    if (t==std::vector<std::string>{".OPTIONAL","HEXMG_OBSERVE","1"}) return true;
    if (!known && !unsupportedWarned) { unsupportedWarned=true;std::cerr << "HEXMG_OPT: unsupported OPTIONAL header; block ignored\n"; }
    return known;
}
// Separate OPTIONAL block so previous solvers can skip observations.
inline void parseObservations(const std::vector<std::string>& lines, const std::string& file, unsigned first) {
    std::vector<AdaptiveMark> marks;
    std::set<std::pair<std::string,unsigned>> keys;
    for(const auto& item:adaptiveMarks)keys.emplace(item.circuit,item.key);
    for(unsigned i=0;i<lines.size();++i) {
        const auto t=tokens(lines[i]);
        if(t.empty())continue;
        const auto fail=[&]{throw hmgExcept("HEXMG_OBSERVE","Invalid or duplicate observation in %s, line %u",file.c_str(),first+i+1);};
        if(t.size()!=6 || t[0]!="FIRST" || (t[4]!="GE" && t[4]!="LE"))fail();
        AdaptiveMark mark;
        mark.circuit=t[1];mark.node=t[2];mark.rising=t[4]=="GE";
        const auto parseNumber=[](const std::string& text,auto& value) {
            const auto end=text.data()+text.size();
            const auto result=std::from_chars(text.data(),end,value);
            return result.ec==std::errc{} && result.ptr==end;
        };
        if(!parseNumber(t[3],mark.key) || !parseNumber(t[5],mark.threshold) ||
           !std::isfinite(mark.threshold) || !keys.emplace(mark.circuit,mark.key).second)fail();
        marks.push_back(std::move(mark));
    }
    for(auto& mark:marks)adaptiveMarks.push_back(std::move(mark));
}

inline void parse(const std::vector<std::string>& lines, const std::string& file, unsigned openingLine) {
    unsigned nextMax = maxIterations; bool seenMax = maxIterationsSeen;
    bool nextExtrapolate = mgExtrapolate;
    bool nextRelative = relativeConvergence, nextField = fieldConvergence;
    double nextBalance = fieldBalanceRelative;
    auto nextFieldNodes = fieldNodes;
    auto nextProbes = fieldProbes;
    auto nextProfile = convergenceDefault;
    auto nextNodes = convergenceNodes;
    auto nextLimits = newtonForwardLimits;
    auto nextAdaptive=adaptiveVoltage;
    auto nextAdaptiveNodes=adaptiveVoltageNodes;
    auto nextNonconvergence=adaptiveNonconvergence;
    auto nextSaves=adaptiveSaveProbes;
    auto nextGuards = functionGuards;
    auto nextRanges = functionRanges;
    auto nextDerivatives = functionDerivatives;
    auto nextTemperatures = transientInitialTemperatures;
    auto nextOperatingPoints = smallSignalOperatingPoints;
    std::set<std::pair<std::string,std::string>> nodeKeys;
    for(const auto& node:nextNodes) nodeKeys.emplace(node.circuit,node.node);
    for(const auto& node:nextFieldNodes) nodeKeys.emplace(node.circuit,node.node);
    std::set<std::array<std::string,4>> probeKeys, sampleKeys;
    std::map<std::pair<std::string,std::string>,std::pair<FieldAggregation,double>> series;
    for (const auto& probe : nextProbes) {
        if (probe.aggregation == FieldAggregation::Sampled)
            sampleKeys.insert({probe.positive.circuit,probe.series,std::to_string(probe.sample),probe.positive.node});
        else
            probeKeys.insert({probe.positive.circuit,probe.series,probe.positive.node,probe.negative.node});
        if (!probe.series.empty())
            series.emplace(std::make_pair(probe.positive.circuit,probe.series),
                std::make_pair(probe.aggregation,probe.absolute));
    }
    std::set<std::array<std::string,3>> limitKeys;
    for(const auto& limit:nextLimits)limitKeys.insert({limit.circuit,limit.anode,limit.cathode});
    std::set<std::pair<std::string,std::string>> adaptiveNodeKeys;
    for(const auto& node:nextAdaptiveNodes)adaptiveNodeKeys.emplace(node.circuit,node.node);
    auto next = precision; bool seenPrecision = precisionSeen, seenThreads = threadsSeen;
    auto nextSunred = sunredPrecision; bool seenSunred = sunredPrecisionSeen;
    for (unsigned i = 0; i < lines.size(); ++i) {
        const auto t = tokens(lines[i]); if (t.empty()) continue;
        const auto fail = [&] { throw hmgExcept("HEXMG_OPT", "invalid or repeated option in %s, line %u", file.c_str(), openingLine + i + 1); };
        if (t.size() == 3 && t[0] == "REDUCTION_PRECISION" && t[1] == "LEVEL0") {
            if (seenPrecision) fail();
            if (t[2] == "EXTENDED") next = Precision::Extended;
            else if (t[2] == "DOUBLE") next = Precision::Double;
            else if (t[2] == "AUTO") next = Precision::Auto;
            else fail();
            seenPrecision = true;
        } else if (t.size() == 3 && t[0] == "REDUCTION_PRECISION" && t[1] == "SUNRED") {
            if (seenSunred) fail();
            if (t[2] == "EXTENDED") nextSunred = Precision::Extended;
            else if (t[2] == "DOUBLE") nextSunred = Precision::Double;
            else fail();
            seenSunred = true;
        } else if (t.size() == 2 && t[0] == "THREADS" && (t[1] == "AUTO" || t[1] == "1")) {
            if (seenThreads) fail();
            seenThreads = true;
            std::cout << "HEXMG_OPT: numerical execution is serial\n";
        } else if (t.size()==2 && t[0]=="MG_EXTRAPOLATION" && t[1]=="STATELESS") {
            if (nextExtrapolate) fail();
            nextExtrapolate = true;
        } else if (t.size() == 2 && t[0] == "MAX_ITERATIONS") {
            if (seenMax) fail();
            const auto parsed = std::from_chars(t[1].data(), t[1].data() + t[1].size(), nextMax);
            if (parsed.ec != std::errc{} || parsed.ptr != t[1].data() + t[1].size() || nextMax == 0) fail();
            seenMax = true;
        } else if ((t.size()==5 && ((t[0]=="CONVERGENCE" && t[1]=="FIELD") ||
                                    t[0]=="FIELD_NODE" || t[0]=="FIELD_PROBE")) ||
                   (t.size()==6 && t[0]=="FIELD_PROFILE") || (t.size()==7 && (t[0]=="FIELD_AVERAGE" || t[0]=="FIELD_SAMPLE"))) {
            const auto number = [&](size_t i) {
                double v = 0;
                const auto end = t[i].data()+t[i].size();
                const auto result = std::from_chars(t[i].data(),end,v);
                if (result.ec!=std::errc{} || result.ptr!=end || !std::isfinite(v)) fail();
                return v;
            };
            if (t[0]=="CONVERGENCE") {
                if (nextRelative || !nextNodes.empty()) fail();
                nextRelative = nextField = true;
                nextBalance = number(3);
                nextProfile.reference = number(2);
                nextProfile.balanceAbsolute = number(4);
                if (!(nextBalance>0 && nextBalance<1 && nextProfile.balanceAbsolute>0)) fail();
            } else if (t[0]=="FIELD_NODE") {
                if (!nodeKeys.emplace(t[1],t[2]).second) fail();
                nextFieldNodes.push_back({t[1],t[2],t[3],number(4),0,{}});
            } else if (t[0]=="FIELD_SAMPLE") {
                // One interpolated sample in a profile. Its last weight
                // belongs to the fixed zero potential in deck coordinates.
                unsigned sample = 0;
                const char* end = t[3].data()+t[3].size();
                const std::from_chars_result id = std::from_chars(t[3].data(),end,sample);
                const double weight = number(5), fixed = number(6);
                if (id.ec!=std::errc{} || id.ptr!=end || !sample || t[2]=="-" || t[4]=="-" ||
                    weight<0 || fixed<0 || weight+fixed<=0 || weight+fixed>1.+1.e-12 ||
                    !sampleKeys.insert({t[1],t[2],std::to_string(sample),t[4]}).second) fail();
                const std::pair<FieldAggregation,double> settings{FieldAggregation::Sampled,0.};
                if (series.emplace(std::make_pair(t[1],t[2]),settings).first->second!=settings) fail();
                nextProbes.push_back({{t[1],t[4],{},0,0,{}},{t[1],"-",{},0,0,{}},
                    0.,t[2],FieldAggregation::Sampled,weight,sample,fixed});
            } else {
                const auto kind = t[0]=="FIELD_PROBE" ? FieldAggregation::Point :
                    (t[0]=="FIELD_PROFILE" ? FieldAggregation::Profile : FieldAggregation::Average);
                const size_t a = kind==FieldAggregation::Point ? 2 : 3;
                const auto name = a==2 ? std::string{} : t[2];
                const auto weight = kind==FieldAggregation::Average ? number(5) : 1.;
                const auto absolute = number(t.size()-1);
                if (t[a]==t[a+1] || !probeKeys.insert({t[1],name,t[a],t[a+1]}).second ||
                    weight<=0 || absolute<0 || t[a]=="-") fail();
                if (a==3) {
                    const auto settings = std::make_pair(kind,absolute);
                    const auto it = series.emplace(std::make_pair(t[1],name),settings).first;
                    if (name.empty() || name=="-" || it->second!=settings) fail();
                }
                nextProbes.push_back({{t[1],t[a],{},0,0,{}},{t[1],t[a+1],{},0,0,{}},
                    absolute,name,kind,weight});
            }
        } else if ((t.size() == 5 && t[0] == "CONVERGENCE" && t[1] == "RELATIVE") ||
                   (t.size() == 6 && t[0] == "CONVERGENCE_NODE")) {
            if (nextField) fail();
            const bool global = t[0] == "CONVERGENCE";
            ConvergenceProfile profile;
            const auto value = [&](size_t at) {
                double v = 0;
                const auto parsed = std::from_chars(t[at].data(), t[at].data()+t[at].size(), v);
                if (parsed.ec != std::errc{} || parsed.ptr != t[at].data()+t[at].size() || !std::isfinite(v)) fail();
                return v;
            };
            const size_t first = global ? 2 : 3;
            profile.reference=value(first); profile.stateAbsolute=value(first+1); profile.balanceAbsolute=value(first+2);
            if (profile.stateAbsolute <= 0 || profile.balanceAbsolute <= 0) fail();
            if (global) { if(nextRelative) fail(); nextRelative=true; nextProfile=profile; }
            else {
                if(!nodeKeys.emplace(t[1],t[2]).second) fail();
                nextNodes.push_back({t[1],t[2],profile,0,{}});
            }
        } else if(t.size()==5 && t[0]=="ADAPTIVE_VOLTAGE") {
            AdaptiveVoltage option;option.circuit=t[1];
            const auto number=[&](size_t at) {
                double v=0;const auto r=std::from_chars(t[at].data(),t[at].data()+t[at].size(),v);
                if(r.ec!=std::errc{}||r.ptr!=t[at].data()+t[at].size()||!std::isfinite(v)||v<=0)fail();
                return v;
            };
            option.relativeLimit=number(2);option.minimumStep=number(3);
            const auto parsed=std::from_chars(t[4].data(),t[4].data()+t[4].size(),option.maximumIntermediateSteps);
            if(parsed.ec!=std::errc{}||parsed.ptr!=t[4].data()+t[4].size())fail();
            for(const auto& previous:nextAdaptive)if(previous.circuit==option.circuit)fail();
            nextAdaptive.push_back(std::move(option));
        } else if(t.size()>=3 && t[0]=="ADAPTIVE_SAVE_PROBES") {
            for(const auto& previous:nextSaves)if(previous.circuit==t[1])fail();
            if(!std::all_of(t[1].begin(),t[1].end(),[](unsigned char c){return std::isalnum(c)||c=='_';}))fail();
            AdaptiveSaveProbes save;save.circuit=t[1];save.names.assign(t.begin()+2,t.end());
            std::set<std::string> unique(save.names.begin(),save.names.end());
            if(unique.size()!=save.names.size())fail();nextSaves.push_back(std::move(save));
        } else if(t.size()==3 && t[0]=="ADAPTIVE_NONCONVERGENCE" && t[2]=="ACCEPT_LAST") {
            if(std::find(nextNonconvergence.begin(),nextNonconvergence.end(),t[1])!=nextNonconvergence.end())fail();
            nextNonconvergence.push_back(t[1]);
        } else if(t.size()==4 && t[0]=="ADAPTIVE_DELTA") {
            if(!adaptiveNodeKeys.emplace(t[1],t[2]).second)fail();
            double limit=0.;
            const auto end=t[3].data()+t[3].size();
            const auto parsed=std::from_chars(t[3].data(),end,limit);
            if(parsed.ec!=std::errc{}||parsed.ptr!=end||!std::isfinite(limit)||limit<=0.)fail();
            nextAdaptiveNodes.push_back({t[1],t[2],0,{},limit});
        } else if(t.size()==3 && t[0]=="ADAPTIVE_VOLTAGE_NODE") {
            if(!adaptiveNodeKeys.emplace(t[1],t[2]).second)fail();
            nextAdaptiveNodes.push_back({t[1],t[2],0,{}});
        } else if(t.size()==5 && t[0]=="NEWTON_FORWARD_LIMIT") {
            NewtonForwardLimit limit;limit.circuit=t[1];limit.anode=t[2];limit.cathode=t[3];
            const auto parsed=std::from_chars(t[4].data(),t[4].data()+t[4].size(),limit.maximumStep);
            if(parsed.ec!=std::errc{} || parsed.ptr!=t[4].data()+t[4].size() ||
               !std::isfinite(limit.maximumStep) || limit.maximumStep<=0 || limit.anode==limit.cathode) fail();
            if(!limitKeys.insert({limit.circuit,limit.anode,limit.cathode}).second)fail();
            nextLimits.push_back(std::move(limit));
        } else if(t.size()==2 && t[0]=="SMALL_SIGNAL_OPERATING_POINT") {
            for(const auto& previous:nextOperatingPoints) if(previous.circuit==t[1]) fail();
            nextOperatingPoints.push_back({t[1],0});
        } else if(t.size()==3 && t[0]=="TRANSIENT_INITIAL_TEMPERATURE") {
            double temperature = 0;
            const auto parsed=std::from_chars(t[2].data(),t[2].data()+t[2].size(),temperature);
            if(parsed.ec!=std::errc{} || parsed.ptr!=t[2].data()+t[2].size() ||
               !std::isfinite(temperature) || temperature < -273.15) fail();
            for(const auto& previous:nextTemperatures) if(previous.circuit==t[1]) fail();
            nextTemperatures.push_back({t[1],temperature,0,false});
        } else if(t.size()==3 && t[0]=="TRANSIENT_INITIAL_STATE" && t[2]=="DEFAULT_RAILS") {
            for(const auto& previous:nextTemperatures) if(previous.circuit==t[1]) fail();
            nextTemperatures.push_back({t[1],0,0,false,true});
        } else if(t.size()==4 && t[0]=="FUNCTION_DERIVATIVE") {
            FunctionDerivative rule;rule.name=t[1];rule.derivative=t[3];
            if(t[2].size()<2||t[2][0]!='P')fail();
            const auto parsed=std::from_chars(t[2].data()+1,t[2].data()+t[2].size(),rule.parameter);
            if(parsed.ec!=std::errc{}||parsed.ptr!=t[2].data()+t[2].size())fail();
            for(const auto& previous:nextDerivatives)
                if(previous.name==rule.name&&previous.parameter==rule.parameter)fail();
            nextDerivatives.push_back(std::move(rule));
        } else if(t.size()==5 && t[0]=="FUNCTION_RANGE") {
            function_guard::RangeRule rule;rule.name=t[1];rule.selector=t[2];
            if(t[2]!="RET") {
                if(t[2].size()<2||(t[2][0]!='P'&&t[2][0]!='V'))fail();
                rule.target=t[2][0]=='P'?function_guard::RangeTarget::Parameter:function_guard::RangeTarget::Variable;
                const auto parsed=std::from_chars(t[2].data()+1,t[2].data()+t[2].size(),rule.index);
                if(parsed.ec!=std::errc{}||parsed.ptr!=t[2].data()+t[2].size())fail();
            }
            const auto bound=[&](size_t at)->std::optional<double> {
                if(t[at]=="*")return {};
                double value=0;const auto parsed=std::from_chars(t[at].data(),t[at].data()+t[at].size(),value);
                if(parsed.ec!=std::errc{}||parsed.ptr!=t[at].data()+t[at].size()||!std::isfinite(value))fail();
                return value;
            };
            rule.minimum=bound(3);rule.maximum=bound(4);
            if(rule.minimum&&rule.maximum&&*rule.minimum>*rule.maximum)fail();
            for(const auto& previous:nextRanges)
                if(previous.name==rule.name&&previous.target==rule.target&&previous.index==rule.index)fail();
            nextRanges.push_back(std::move(rule));
        } else if(t.size()==6 && t[0]=="FUNCTION_GUARD") {
            function_guard::Rule rule;rule.name=t[1];
            const auto index=[&](size_t at,char prefix) {
                unsigned result=0;
                if(t[at].size()<2||t[at][0]!=prefix)fail();
                const auto parsed=std::from_chars(t[at].data()+1,t[at].data()+t[at].size(),result);
                if(parsed.ec!=std::errc{}||parsed.ptr!=t[at].data()+t[at].size())fail();
                return result;
            };
            rule.parameter=index(2,'P');rule.variable=index(3,'V');
            const auto bound=[&](size_t at)->std::optional<double> {
                if(t[at]=="*")return {};
                double value=0;
                const auto parsed=std::from_chars(t[at].data(),t[at].data()+t[at].size(),value);
                if(parsed.ec!=std::errc{}||parsed.ptr!=t[at].data()+t[at].size()||!std::isfinite(value))fail();
                return value;
            };
            rule.minimum=bound(4);rule.maximum=bound(5);
            if(rule.minimum&&rule.maximum&&*rule.minimum>*rule.maximum)fail();
            for(const auto& previous:nextGuards)if(previous.name==rule.name)fail();
            nextGuards.push_back(std::move(rule));
        } else fail();
    }
    mgExtrapolate=nextExtrapolate;
    fieldConvergence=nextField; fieldBalanceRelative=nextBalance;
    fieldNodes=std::move(nextFieldNodes); fieldProbes=std::move(nextProbes);
    relativeConvergence=nextRelative; convergenceDefault=nextProfile; convergenceNodes=std::move(nextNodes);
    newtonForwardLimits=std::move(nextLimits);
    adaptiveVoltage=std::move(nextAdaptive);adaptiveVoltageNodes=std::move(nextAdaptiveNodes);
    adaptiveNonconvergence=std::move(nextNonconvergence);adaptiveSaveProbes=std::move(nextSaves);
    functionGuards=std::move(nextGuards);
    functionRanges=std::move(nextRanges);
    functionDerivatives=std::move(nextDerivatives);
    transientInitialTemperatures=std::move(nextTemperatures);
    smallSignalOperatingPoints=std::move(nextOperatingPoints);
    function_guard::enabled=!functionGuards.empty()||!functionRanges.empty()||!functionDerivatives.empty();
    maxIterations = nextMax; maxIterationsSeen = seenMax;
    precision = next; precisionSeen = seenPrecision; threadsSeen = seenThreads;
    sunredPrecision=nextSunred;sunredPrecisionSeen=seenSunred;
}
inline void report() {
    std::cout << "HEXMG_OPT: LEVEL0 " << (precision == Precision::Extended ? "EXTENDED" : precision == Precision::Double ? "DOUBLE" : "AUTO")
        << "; reference-checked double steps=" << doubleSteps.load()
        << "; extended fallbacks=" << extendedFallbacks.load()
        << "; adaptive accepted/rejected/forced=" << adaptiveAcceptedSteps << "/" << adaptiveRejectedSteps << "/" << adaptiveForcedSteps
        << "; limited Newton updates=" << limitedNewtonSteps
        << "; SUNRED DC " << (sunredPrecision==Precision::Extended?"EXTENDED":"DOUBLE")
        << (fieldConvergence ? "; AC FIELD\n" : "; AC unchanged\n");
}
}
