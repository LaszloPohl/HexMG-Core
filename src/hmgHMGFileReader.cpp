//***********************************************************************
// HexMG HMG File Converter Source
// Creation date:  2021. 06. 20.
// Creator:        László Pohl
//***********************************************************************

//***********************************************************************
#define _CRT_SECURE_NO_WARNINGS
//***********************************************************************
#include <iostream>
#include "hmgHMGFileReader.h"
#include "hmgMultigrid.hpp"
#include "hmgOptimization.h"
#include <cstdio>
#include <stack>
#include <set>
#include <charconv>
#include "hmgBinaryInput.h"
#include <filesystem>
#include <fstream>
//***********************************************************************


//***********************************************************************
namespace nsHMG {
//***********************************************************************


//***********************************************************************
struct FileFunctionNameID {
//***********************************************************************
    const char* functionName = nullptr;
    builtInFunctionType id = biftInvalid;
};


//***********************************************************************
FileFunctionNameID biftNameID[] = {
//***********************************************************************
    { "CONST",	bift_CONST },
    { "COPY",	bift_CONST },
    { "CPYC",	bift_CONST },   // the same
    { "C_PI",	bift_C_PI },
    { "PRINT",	bift_PRINT },
    { "PRINTLN",	bift_PRINTLN },
    { "NOP",	bift_NOP },
    { "C_2PI",	bift_C_2PI },
    { "C_PI2",	bift_C_PI2 },
    { "C_E",	bift_C_E },
    { "C_T0",	bift_C_T0 },
    { "C_K",	bift_C_K },
    { "C_Q",	bift_C_Q },
    { "C_CURR_ITER", bift_C_CI},
    { "ADD",	bift_ADD },
    { "SUB",	bift_SUB },
    { "MUL",	bift_MUL },
    { "DIV",	bift_DIV },
    { "IDIV",	bift_IDIV },
    { "MOD",	bift_MOD },
    { "TRUNC",	bift_TRUNC },
    { "ROUND",	bift_ROUND },
    { "CEIL",	bift_CEIL },
    { "FLOOR",	bift_FLOOR },
    { "ADDC",	bift_ADDC },
    { "SUBC",	bift_SUBC },
    { "MULC",	bift_MULC },
    { "DIVC",	bift_DIVC },
    { "IDIVC",	bift_IDIVC },
    { "MODC",	bift_MODC },
    { "CADD",	bift_CADD },
    { "CSUB",	bift_CSUB },
    { "CMUL",	bift_CMUL },
    { "CDIV",	bift_CDIV },
    { "CIDIV",	bift_CIDIV },
    { "CMOD",	bift_CMOD },
    { "NEG",	bift_NEG },
    { "INV",	bift_INV },
    { "SQRT",	bift_SQRT },
    { "POW",	bift_POW },
    { "POWC",	bift_POWC },
    { "CPOW",	bift_CPOW },
    { "SIGN",	bift_SIGN },
    { "EXP",	bift_EXP },
    { "NEXP",	bift_NEXP },
    { "IEXP",	bift_IEXP },
    { "INEXP",	bift_INEXP },
    { "NIEXP",	bift_INEXP },   // !
    { "LN",	    bift_LN },
    { "LOG",	bift_LOG },
    { "CLOG",	bift_CLOG },
    { "ABS",	bift_ABS },
    { "ASIN",	bift_ASIN },
    { "ACOS",	bift_ACOS },
    { "ATAN",	bift_ATAN },
    { "ASINH",	bift_ASINH },
    { "ACOSH",	bift_ACOSH },
    { "ATANH",	bift_ATANH },
    { "SIN",	bift_SIN },
    { "COS",	bift_COS },
    { "TAN",	bift_TAN },
    { "SINH",	bift_SINH },
    { "COSH",	bift_COSH },
    { "TANH",	bift_TANH },
    { "RATIO",	bift_RATIO },
    { "PWL",	bift_PWL },
    { "DERIV",	bift_DERIV },
    { "DERIVC",	bift_DERIVC },
    { "VLENGTH2",	bift_VLENGTH2 },
    { "VLENGTH3",	bift_VLENGTH3 },
    { "DISTANCE2",	bift_DISTANCE2 },
    { "DISTANCE3",	bift_DISTANCE3 },
    { "WAVE",	bift_WAVE },
    { "GT",	    bift_GT },
    { "ST", 	bift_ST },
    { "GE",	    bift_GE },
    { "SE",	    bift_SE },
    { "EQ",	    bift_EQ },
    { "NEQ",	bift_NEQ },
    { "GT0",	bift_GT0 },
    { "ST0",	bift_ST0 },
    { "GE0",	bift_GE0 },
    { "SE0",	bift_SE0 },
    { "EQ0",	bift_EQ0 },
    { "NEQ0",	bift_NEQ0 },
    { "AND",	bift_AND },
    { "OR",	    bift_OR },
    { "NOT",	bift_NOT },
    { "JMP",	bift_JMP },
    { "JGT",	bift_JGT },
    { "JST",	bift_JST },
    { "JGE",	bift_JGE },
    { "JSE",	bift_JSE },
    { "JEQ",	bift_JEQ },
    { "JNEQ",	bift_JNEQ },
    { "JGT0",	bift_JGT0 },
    { "JST0",	bift_JST0 },
    { "JGE0",	bift_JGE0 },
    { "JSE0",	bift_JSE0 },
    { "JEQ0",	bift_JEQ0 },
    { "JNEQ0",	bift_JNEQ0 },
    { "CPY",	bift_CPY },
    { "CGT",	bift_CGT },
    { "CST",	bift_CST },
    { "CGE",	bift_CGE },
    { "CSE",	bift_CSE },
    { "CEQ",	bift_CEQ },
    { "CNEQ",	bift_CNEQ },
    { "CGT0",	bift_CGT0 },
    { "CST0",	bift_CST0 },
    { "CGE0",	bift_CGE0 },
    { "CSE0",	bift_CSE0 },
    { "CEQ0",	bift_CEQ0 },
    { "CNEQ0",	bift_CNEQ0 },
    { "TGT",	bift_TGT },
    { "TST",	bift_TST },
    { "TGE",	bift_TGE },
    { "TSE",	bift_TSE },
    { "TEQ",	bift_TEQ },
    { "TNEQ",	bift_TNEQ },
    { "TGT0",	bift_TGT0 },
    { "TST0",	bift_TST0 },
    { "TGE0",	bift_TGE0 },
    { "TSE0",	bift_TSE0 },
    { "TEQ0",	bift_TEQ0 },
    { "TNEQ0",	bift_TNEQ0 },
    { "CGTC",	bift_CGTC },
    { "CSTC",	bift_CSTC },
    { "CGEC",	bift_CGEC },
    { "CSEC",	bift_CSEC },
    { "CEQC",	bift_CEQC },
    { "CNEQC",	bift_CNEQC },
    { "CGT0C",	bift_CGT0C },
    { "CST0C",	bift_CST0C },
    { "CGE0C",	bift_CGE0C },
    { "CSE0C",	bift_CSE0C },
    { "CEQ0C",	bift_CEQ0C },
    { "CNEQ0C",	bift_CNEQ0C },
    { "RETURN",	bift_JMPR },
    { "RGT",	bift_JGTR },
    { "RST",	bift_JSTR },
    { "RGE",	bift_JGER },
    { "RSE",	bift_JSER },
    { "REQ",	bift_JEQR },
    { "RNEQ",	bift_JNEQR },
    { "RGT0",	bift_JGT0R },
    { "RST0",	bift_JST0R },
    { "RGE0",	bift_JGE0R },
    { "RSE0",	bift_JSE0R },
    { "REQ0",	bift_JEQ0R },
    { "RNEQ0",	bift_JNEQ0R },
    { "CGTR",	bift_CGTR },
    { "CSTR",	bift_CSTR },
    { "CGER",	bift_CGER },
    { "CSER",	bift_CSER },
    { "CEQR",	bift_CEQR },
    { "CNEQR",	bift_CNEQR },
    { "CGT0R",	bift_CGT0R },
    { "CST0R",	bift_CST0R },
    { "CGE0R",	bift_CGE0R },
    { "CSE0R",	bift_CSE0R },
    { "CEQ0R",	bift_CEQ0R },
    { "CNEQ0R",	bift_CNEQ0R },
    { "TGTR",	bift_TGTR },
    { "TSTR",	bift_TSTR },
    { "TGER",	bift_TGER },
    { "TSER",	bift_TSER },
    { "TEQR",	bift_TEQR },
    { "TNEQR",	bift_TNEQR },
    { "TGT0R",	bift_TGT0R },
    { "TST0R",	bift_TST0R },
    { "TGE0R",	bift_TGE0R },
    { "TSE0R",	bift_TSE0R },
    { "TEQ0R",	bift_TEQ0R },
    { "TNEQ0R",	bift_TNEQ0R },
    { "CGTCR",	bift_CGTCR },
    { "CSTCR",	bift_CSTCR },
    { "CGECR",	bift_CGECR },
    { "CSECR",	bift_CSECR },
    { "CEQCR",	bift_CEQCR },
    { "CNEQCR",	bift_CNEQCR },
    { "CGT0CR",	bift_CGT0CR },
    { "CST0CR",	bift_CST0CR },
    { "CGE0CR",	bift_CGE0CR },
    { "CSE0CR",	bift_CSE0CR },
    { "CEQ0CR",	bift_CEQ0CR },
    { "CNEQ0CR",bift_CNEQ0CR },
    { "UNIT",	bift_UNIT },
    { "UNITT",	bift_UNITT },
    { "URAMP",	bift_URAMP },
    { "TIME",	bift_TIME },
    { "DT",	    bift_DT },
    { "FREQ",	bift_FREQ },
    { "RAIL",	bift_RAIL },
    { "LOAD",	    bift_LOAD },
    { "LOADD",	    bift_LOADD },
    { "LOADI",	    bift_LOADI },
    { "LOADSTS",	bift_LOADSTS },
    { "STORE",	    bift_STORE },
    { "STORED",	    bift_STORED },
    { "INCD",	    bift_INCD },
    { "STORESTS",	bift_STORESTS },
    { "ILOAD",	    bift_ILOAD },
    { "ILOADD",	    bift_ILOADD },
    { "ILOADI",	    bift_ILOADI },
    { "ILOADSTS",	bift_ILOADSTS },
    { "ISTORE",	    bift_ISTORE },
    { "ISTORED",	bift_ISTORED },
    { "IINCD",	    bift_IINCD },
    { "ISTORESTS",	bift_ISTORESTS },
    { "HYS_1",      bift_HYS_1 }
};


//***********************************************************************
builtInFunctionType identifyFileFunctionType(const char* functionName) {
//***********************************************************************
    if (*functionName == '_')
        functionName++;
    for (const auto& pair : biftNameID)
        if (strcmp(functionName, pair.functionName) == 0)
            return pair.id;
    return biftInvalid;
}


//***********************************************************************
std::string getPath(const std::string& fileNameWithPath) {
//***********************************************************************
    size_t separator = fileNameWithPath.length(); // points to the terminating zero
    while (separator > 0 && fileNameWithPath[separator] != '/' && fileNameWithPath[separator] != '\\')
        separator--;
    if (separator == 0)
        return std::string{ "" };
    return fileNameWithPath.substr(0, separator + 1);
}


//***********************************************************************
void readWave(HMGFileComponentInstanceLine& pxline, LineTokenizer& tok, const char* fileName, uns firstLine, const char* line) {
// Reads the generator waveform data: SINE, PULSE, PWL
//***********************************************************************

    // wave type

    const char* token = tok.getActToken();
    const waveType wavTyp =   strcmp(token, "SINE" ) == 0 ? wtSine
                            : strcmp(token, "PULSE") == 0 ? wtPulse
                            : strcmp(token, "PWL"  ) == 0 ? wtPWL
                            : wtNone;

    if (wavTyp == wtNone || !tok.isSepOpeningBracket)
        throw hmgExcept("readWave", "Expected SINE, PULSE or PWL in %s, line %u: %s", fileName, firstLine, line);

    // read wave parameters

    std::vector<rvt> wParams;

    do {
        const char* text = tok.getNextToken(fileName, firstLine);
        rvt x = 0;
        if (!spiceTextToRvt(text, x) || !std::isfinite(x))
            throw hmgExcept("readWave", "Invalid waveform number (%s) in %s, line %u: %s", text, fileName, firstLine, line);
        wParams.push_back(x);
    } while (!tok.isSepClosingBracket);

    tok.skipSeparatorsAndSetIsSeparators();

    if (wavTyp == wtSine) {
        if (wParams.size() < 3 || wParams.size() > 7)
            throw hmgExcept("readWave", "SINE needs 3 to 7 numbers in %s, line %u: %s", fileName, firstLine, line);
        wParams.resize(7, 0);
        if (wParams[2] <= 0 || wParams[3] < 0 || wParams[4] < 0 || wParams[6] < 0)
            throw hmgExcept("readWave", "Invalid SINE frequency, delay, decay or count in %s, line %u: %s", fileName, firstLine, line);
    }
    else if (wavTyp == wtPulse) {
        if (wParams.size() != 7 && wParams.size() != 8)
            throw hmgExcept("readWave", "PULSE needs 7 or 8 numbers in %s, line %u: %s", fileName, firstLine, line);
        wParams.resize(8, 0);
        if (wParams[7] < 0 || wParams[7] != std::trunc(wParams[7]))
            throw hmgExcept("readWave", "PULSE Ncycles must be a nonnegative integer in %s, line %u: %s", fileName, firstLine, line);
        constexpr rvt eps = 8 * std::numeric_limits<rvt>::epsilon();
        if (wParams[2] < 0 || wParams[3] < 0 || wParams[4] < 0 || wParams[5] < 0 ||
            wParams[6] <= 0 || wParams[3] + wParams[4] + wParams[5] > wParams[6] * (1 + eps))
            throw hmgExcept("readWave", "Invalid PULSE timing in %s, line %u: %s", fileName, firstLine, line);
    }
    else if (wavTyp == wtPWL) {
        if (wParams.size() < 4 || wParams.size() % 2 != 0)
            throw hmgExcept("readWave", "PWL requires pairs in %s, line %u: %s", fileName, firstLine, line);
        for (siz j = 2; j < wParams.size(); j += 2)
            if (wParams[j] <= wParams[j - 2])
                throw hmgExcept("readWave", "PWL times must increase in %s, line %u: %s", fileName, firstLine, line);
    }
    else
        throw hmgExcept("readWave", "Unknown waveTyp value (%d)", (int)wavTyp);

    // read and store the other params

    cuns modelIndex = pxline.modelIndex;
    const bool isVoltage = modelIndex == bimtConstV || modelIndex == bimtConstVIB || modelIndex == bimtConstVIN;
    const bool isAC = isVoltage || modelIndex == bimtConstI_1 || modelIndex == bimtConstI_2 || modelIndex == bimtConst_V_Controlled_I;
    if (modelIndex == bimtConstI_2)
        pxline.params[4].value = 1;
    bool seen[5]{};
    while (!tok.isSepEOL) {

        // param name

        const char* parName = tok.getNextToken(fileName, firstLine);
        uns index = 0;
        if (isAC && strcmp(parName, "AC") == 0)     index = 2;
        if (isAC && strcmp(parName, "PHI") == 0)    index = 3;
        if (strcmp(parName, "G") == 0 && isVoltage) index = 4;
        if (strcmp(parName, "MUL") == 0 && modelIndex == bimtConstI_2) index = 4;
        if (index == 0 || seen[index])
            throw hmgExcept("readWave", "Invalid or duplicate source option in %s, line %u: %s", fileName, firstLine, line);
        seen[index] = true;

        // param value

        const char* text = tok.getNextToken(fileName, firstLine);
        rvt x = 0;
        if (!spiceTextToRvt(text, x) || !std::isfinite(x))
            throw hmgExcept("readWave", "Invalid waveform number (%s) in %s, line %u: %s", text, fileName, firstLine, line);
        pxline.params[index].value = x;
        if (isVoltage && index == 4 && x <= 0)
            throw hmgExcept("readWave", "G must be positive (%g) in %s, line %u: %s", (double)pxline.params[index].value, fileName, firstLine, line);
    }

    // store wave

    pxline.params.emplace_back().value = (int)wavTyp;
    for (rvt x : wParams)
        pxline.params.emplace_back().value = x;
}


//***********************************************************************
bool ReadALine::open(const std::string& filePath, const std::string& fileName) {
//***********************************************************************
    fileNameIndex = unsigned(names.size());
    names.push_back(FileNameAndPath(filePath, fileName));
    if (fp != nullptr)
        fclose(fp);
    fp = fopen((filePath + fileName).c_str(), "rb");
    is_open = fp != nullptr;
    is_EOF = !is_open;
    actLine = 0;
    if (is_EOF)
        return false;
    binaryData.clear(); binaryPosition=0;
    try { binaryInput=readBinaryHmg(fp,binaryData); } catch(const std::exception& e) { fclose(fp);fp=nullptr;is_open=false;is_EOF=true;throw hmgExcept("ReadALine::open", "%s in %s",e.what(),fileName.c_str()); }
    readNextBlock();
    return true;
}


//***********************************************************************
// OPTIONAL is a physical-file filter, before INCLUDE and '+' processing.
// actLine already denotes the physical line at the current cursor.
bool ReadALine::skipOptionalBlock() {
    constexpr char opening[] = ".OPTIONAL";
    constexpr char closing[] = ".END OPTIONAL";
    constexpr unsigned openingSize = sizeof(opening) - 1;
    for (unsigned i = 0; i < openingSize; ++i) {
        const int ch = peekRawChar(i);
        if (ch == EOF || toupper(static_cast<unsigned char>(ch)) != opening[i])
            return false;
    }
    const int after = peekRawChar(openingSize);
    if (!(after == EOF || isspace(static_cast<unsigned char>(after)) ||
          after == ';' || (after == '/' && peekRawChar(openingSize + 1) == '/')))
        return false; // .OPTIONALLY is not an OPTIONAL directive.

    const unsigned openingLine = actLine;
    const auto missingEnd = [&]() {
        throw hmgExcept("ReadALine::skipOptionalBlock",
            "missing .END OPTIONAL in the same file as .OPTIONAL in %s, line %u",
            names[fileNameIndex].name.c_str(), openingLine);
    };
    int ch;
    std::string header;
    while ((ch = getRawChar()) != EOF && ch != '\n') { if(header.size()<256)header.push_back(static_cast<char>(ch)); }
    const bool interpret=optimization::knownHeader(header,names[fileNameIndex].name,openingLine);
    std::vector<std::string> lines;
    size_t optionBytes=0;
    if (ch == EOF) missingEnd();
    if (peekRawChar(0) == '\r') getRawChar(); // historical LF-CR support
    ++actLine;

    for (;;) {
        // A bounded, whitespace-normalized prefix is enough to recognize the
        // end marker. Arbitrarily long skipped lines do not grow memory.
        std::string prefix, raw;
        bool comment = false;
        while ((ch = getRawChar()) != EOF && ch != '\n') {
            if(interpret) {
                if(raw.size()>=4096 || lines.size()>=1000000 || ++optionBytes>64u*1024u*1024u)throw hmgExcept("HEXMG_OPT","option block too large in %s, line %u",names[fileNameIndex].name.c_str(),openingLine);
                raw.push_back(static_cast<char>(ch));
            }
            if (comment) continue;
            if (ch == ';' || (ch == '/' && peekRawChar(0) == '/')) {
                comment = true;
                continue;
            }
            if (isspace(static_cast<unsigned char>(ch))) {
                if (!prefix.empty() && prefix.back() != ' ' && prefix.size() <= sizeof(closing))
                    prefix.push_back(' ');
            }
            else if (prefix.size() <= sizeof(closing))
                prefix.push_back(static_cast<char>(toupper(static_cast<unsigned char>(ch))));
        }
        if (!prefix.empty() && prefix.back() == ' ') prefix.pop_back();
        if (ch == '\n') {
            if (peekRawChar(0) == '\r') getRawChar();
            ++actLine;
        }
        if (prefix == closing) {
            if(interpret) {
                if(optimization::tokens(header)[1]=="HEXMG_OBSERVE")
                    optimization::parseObservations(lines,names[fileNameIndex].name,openingLine);
                else optimization::parse(lines,names[fileNameIndex].name,openingLine);
            }
            return true;
        }
        if(interpret)lines.push_back(raw); // first closing marker, no nesting
        if (ch == EOF) missingEnd(); // never continue in a parent/include file
    }
}


void ReadALine::appendLine(char* result, unsigned resultSize, LineInfo& lineInfo) {
//***********************************************************************
    if (!is_open || fp == nullptr || resultSize == 0)
        return;
    if (pInclude != nullptr) {
        pInclude->appendLine(result, resultSize, lineInfo);
        if (pInclude->isEOF()) {
            delete pInclude;
            pInclude = nullptr;
        }
        return;
    }
    actLine++;
    bool isNotFinished = true, isPeek = true;
    bool inQuote = false;
    enum States { stStart, stEOF, stEOL, stCommentLine };
    States st = stStart;
    while (isNotFinished) {
        if (st == stStart && skipOptionalBlock()) continue;
        int ch = isPeek ? peekChar() : getChar();
        if (ch == EOF)
            st = stEOF;
        else if (ch == '\n')
            st = stEOL;
        if (ch == '\"')
            inQuote = !inQuote;
        if (!inQuote)
            ch = toupper(ch);
        switch (st) {
            case stStart:
                if (isspace(ch) || ch == '*' || ch == ';') {
                    st = stCommentLine;
                    getChar();
                    isPeek = false;
                }
                else if (ch == '/' && (isPeek ? peekChar2() == '/' : peekChar() == '/')) {
                    st = stCommentLine;
                    getChar();
                    getChar();
                    isPeek = false;
                }
                else if (ch == '+') {
                    actLine--;
                    LineInfo liTemp = lineInfo;
                    unsigned eolIndex = 0;
                    while (result[eolIndex] != 0)
                        eolIndex++;
                    getChar(); // ignore '+'
                    getLine(result + eolIndex, resultSize - eolIndex, liTemp, true);
                    lineInfo.lastLine = liTemp.lastLine;
                    return;
                }
                else {
                    actLine--;
                    return;
                }
                break;
            case stCommentLine: // ignores everything in the line
                break;
        }
        if (st == stEOL) {
            if(isPeek)
                getChar();
            if (peekChar() == '\r') // if the line is finished with \n\r
                getChar();
            actLine++;
            st = stStart;
            isPeek = true;
        }
        if (st == stEOF) {
            isNotFinished = false;
        }
    }
}


//***********************************************************************
bool ReadALine::getLine(char* result, unsigned resultSize, LineInfo& lineInfo, bool isContinue) {
//***********************************************************************
    if (!is_open || fp == nullptr || resultSize == 0)
        return false;
    result[0] = 0;
    if (pInclude != nullptr) { // all branches are finished with return
        if (!pInclude->getLine(result, resultSize, lineInfo)) {
            delete pInclude;
            pInclude = nullptr;
            // nothing usable in the inculde file, continue reading this file
            return getLine(result, resultSize, lineInfo);
        }
        else {
            if (pInclude->isEOF()) {
                delete pInclude;
                pInclude = nullptr;
                if (result[0] == 0)
                    return getLine(result, resultSize, lineInfo);
                return true;
            }
            return true;
        }
    }
    bool isNotFinished = true;
    bool inQuote = false;
    actLine++;
    enum States{ stStart, stEOF, stEOL, stCommentLine, stNormalRead, stSpace, stIncludeCheck };
    States st = isContinue ? stNormalRead :stStart;
    const char* includeString = ".INCLUDE";
    unsigned resultIndex = 0, includeIndex = 0;
    while (isNotFinished) {
        if (st == stStart && skipOptionalBlock()) continue;
        int ch = getChar();
        if (ch == EOF)
            st = stEOF;
        else if (ch == '\n')
            st = stEOL;
        if (ch == '\"')
            inQuote = !inQuote;
        if (!inQuote)
            ch = toupper(ch);
        switch (st) {
            case stStart:
                if (isspace(ch) || ch == '*' || ch == ';')
                    st = stCommentLine;
                else if (ch == '/' && peekChar() == '/')
                    st = stCommentLine;
                else if (ch == '+')
                    throw hmgExcept("ReadALine::getLine", "unexpected starting + in line %u of %s", actLine, names[fileNameIndex].name.c_str());
                else if (ch == '.') {
                    st = stIncludeCheck;
                    includeIndex = 1;
                }
                else {
                    result[resultIndex++] = char(ch);
                    lineInfo.firstLine = actLine;
                    lineInfo.sourceIndex = fileNameIndex;
                    st = stNormalRead;
                }
                break;
            case stCommentLine: // ignores everything in the line
                break;
            case stIncludeCheck:
                if (includeIndex == 8) {
                    if (isspace(ch)) {
                        if (pInclude != nullptr)
                            throw hmgExcept("ReadALine::getLine", "program error: include when there is open include file (line %u of %s)", actLine, names[fileNameIndex].name.c_str());
                        std::string includeFileNameAndPath;
                        int cc;
                        // ignores leading whitespaces
                        while (isspace(cc = peekChar()) && cc != EOF && cc != '\n' && cc != '\r')
                            getChar();
                        while ((cc = getChar()) != EOF && cc != '\n' && cc != '\r')
                            includeFileNameAndPath.push_back(char(cc));
                        if (includeFileNameAndPath.length() == 0)
                            throw hmgExcept("ReadALine::getLine", "missing .INCLUDE filename (line %u of %s)", actLine, names[fileNameIndex].name.c_str());
                        std::string newPath, newName;
                        filePathAndNameCreator(names[fileNameIndex].path, includeFileNameAndPath, newPath, newName);
                        pInclude = new ReadALine;
                        if (!pInclude->open(newPath, newName))
                            throw hmgExcept("ReadALine::getLine", "cannot open include file %s (line %u of %s)", includeFileNameAndPath.c_str(), actLine, names[fileNameIndex].name.c_str());
                        actLine--;
                        return getLine(result, resultSize, lineInfo); // will read from the include
                    }
                    // else jump forward
                }
                else if (includeString[includeIndex++] == ch)
                    break;
                else
                    includeIndex--; // the last character was different, should not copy
                // we can be here in two ways: if !isspace after .INCLUDE or includeString[includeIndex++] != ch
                if (resultIndex + includeIndex >= resultSize)
                    throw hmgExcept("ReadALine::getLine", "line is too long (line %u of %s)", actLine, names[fileNameIndex].name.c_str());
                for(unsigned i=0; i< includeIndex; i++)
                    result[resultIndex++] = includeString[i];
                lineInfo.firstLine = actLine;
                lineInfo.sourceIndex = fileNameIndex;
                st = stNormalRead;
                // !!!! intentionally there is no break here because case stNormalRead will process ch
            case stNormalRead:
label_NR:
                if (ch>=0 && isspace(char(ch)))
                    st = stSpace;
                else if (ch == ';')
                    st = stCommentLine;
                else if (ch == '/' && peekChar() == '/')
                    st = stCommentLine;
                else {
                    if (resultIndex + 1 >= resultSize)
                        throw hmgExcept("ReadALine::getLine", "line is too long (line %u of %s)", actLine, names[fileNameIndex].name.c_str());
                    result[resultIndex++] = char(ch);
                }
                break;
            case stSpace:
                if (ch >= 0 && isspace(ch))
                    break;
                if (resultIndex + 2 >= resultSize)
                    throw hmgExcept("ReadALine::getLine", "line is too long (line %u of %s)", actLine, names[fileNameIndex].name.c_str());
                result[resultIndex++] = ' ';
                st = stNormalRead;
                goto label_NR;
                break;
        }
        if (st == stEOL) {
            if(peekChar()=='\r') // if the line is finished with \n\r
                getChar();
            if (resultIndex > 0) {
                result[resultIndex] = 0;
                lineInfo.lastLine = actLine;
                appendLine(result, resultSize, lineInfo);
                bool isIdentical = true;
                for (unsigned i = 0; isIdentical && i < 8; i++)
                    if (result[i] != includeString[i])
                        isIdentical = false;
                if(isIdentical)
                    throw hmgExcept("ReadALine::getLine", ".INCLUDE line cannot be broken (line %u of %s)", actLine, names[fileNameIndex].name.c_str());
                isNotFinished = false;
            }
            else {
                actLine++; // the function starts with actLine++, so only if we read more than one line in the loop
                st = stStart;
            }
        }
        if (st == stEOF) {
            if (resultIndex == 0)
                return false;
            result[resultIndex] = 0;
            lineInfo.lastLine = actLine;
            isNotFinished = false;
        }
    }
    if (resultIndex > 0 && result[resultIndex - 1] == ' ')
        result[resultIndex - 1] = 0;
    return true;
}


//***********************************************************************
bool GlobalHMGFileNames::textToDeepInterfaceNodeID(char* token, uns fullCircuitIndex, DeepInterfaceNodeID& dest) {
//***********************************************************************
    dest = DeepInterfaceNodeID{};

//    uns componentIndex = 0;
    HMGFileModelDescription* currentComponent = modelData[fullCircuitData[fullCircuitIndex]->modelID];
    if (currentComponent == nullptr) 
        return false;
    ExternalConnectionSizePack externalNs = currentComponent->externalNs;
    InternalNodeSizePack internalNs = currentComponent->internalNs;
    while (true) {
        uns i = 0;

        while (token[i] != '\0' && token[i] != '.')
            i++;
        if (token[i] != '.')
            break;

        token[i] = '\0'; // STEPSTART is hiden from the remaining part of this function !
        bool is_stepstart = false;
        if (strcmp(token + i + 1, "STEPSTART") == 0) {
            dest.nodeID.isStepStart = true;
            is_stepstart = true;
            // stepstart is not implemented in probe handling, textToDeepInterfaceNodeID is OK, but...
            TODO("STEPSTART is not accepted for probes");
            break;
        }

        if (currentComponent == nullptr)
            return false;
        if (!currentComponent->instanceListIndex.contains(token))
            throw hmgExcept("GlobalHMGFileNames::textToDeepInterfaceNodeID", "unknown instance name (%s)", token);
        uns ci = currentComponent->instanceListIndex[token];
        HMGFileComponentInstanceLine* pxline = currentComponent->instanceList[ci];
        dest.isController = pxline->isController;
        dest.componentID.push_back(pxline->instanceIndex);
        if (pxline->isBuiltIn) {
            currentComponent = nullptr;
            externalNs = pxline->probeExternalNs;
            internalNs = pxline->probeInternalNs;
        }
        else {
            currentComponent = modelData[pxline->modelIndex];
            externalNs = currentComponent->externalNs; 
            internalNs = currentComponent->internalNs;
        }
        if (is_stepstart)
            break;
        token[i] = '.';
//        componentIndex++;
        token += i + 1;
    }

    if (strcmp(token, "0") == 0) { 
        dest.nodeID.type = nvtRail; 
        dest.nodeID.index = 0; 
        return true; 
    }

    if (strcmp(token, "GND") == 0) { 
        dest.nodeID.type = nvtGND; 
        dest.nodeID.index = 0; 
        return true; 
    }

    if (token[0] == 'B' && token[1] == 'G') {
        dest.nodeID.type = nvtBG;
        if (!globalVarNames.contains(token)) {
            dest.nodeID.index = (uns)globalVarNames.size();
            globalVarNames[token] = dest.nodeID.index;
        }
        else
            dest.nodeID.index = globalVarNames[token];
        return true;
    }

    const size_t length = strlen(token);
    if (length < 2 || token[1] < '0' || token[1] > '9') 
        return false;

    uns index = 0;
    const auto parsed = std::from_chars(token + 1, token + length, index);
    if (parsed.ec != std::errc{} || parsed.ptr != token + length) return false;
    uns count = 0;
    switch (token[0]) {
        case 'X': dest.nodeID.type = nvtX; count = externalNs.nXNodes; break;
        case 'Y': dest.nodeID.type = nvtY; count = externalNs.nYNodes; break;
        case 'A': dest.nodeID.type = nvtA; count = externalNs.nANodes; break;
        case 'O': dest.nodeID.type = nvtO; count = externalNs.nONodes; break;
        case 'N': dest.nodeID.type = nvtN; count = internalNs.nNNodes; break;
        case 'B': dest.nodeID.type = nvtB; count = internalNs.nBNodes; break;
        case 'R': dest.nodeID.type = nvtRail; dest.nodeID.index = index; return index <= HMGFileListItem::globalNRails;
        default: return false;
    }
    if (index >= count) return false;
    dest.nodeID.index = index;
    return true;
}


//***********************************************************************
bool GlobalHMGFileNames::textToDeepInterfaceVarID(char* token, DeepInterfaceNodeID& dest) {
// dest constains the full circuit ID
//***********************************************************************
    dest.componentID.clear();
    if (strcmp(token, "0") == 0) {
        dest.nodeID.index = unsMax;
        return true;
    }
    uns componentIndex = 0;
    HMGFileModelDescription* currentComponent = nullptr;
    while (true) {
        uns i = 0;
        while (token[i] != '\0' && token[i] != '.')
            i++;
        if (token[i] == '.') {
            token[i] = '\0';
            if (currentComponent == nullptr) {
                if (!dest.componentID.empty() || !fullCircuitNames.contains(token))
                    return false;
                uns fullCircuitIndex = fullCircuitNames[token];
                dest.componentID.push_back(fullCircuitIndex);
                currentComponent = modelData[fullCircuitData[fullCircuitIndex]->modelID];
            }
            else {
                uns ci = currentComponent->instanceListIndex[token];
                // dest.componentID.push_back(ci);
                HMGFileComponentInstanceLine* pxline = currentComponent->instanceList[ci];
                dest.isController = pxline->isController;
                dest.componentID.push_back(pxline->instanceIndex);
                currentComponent = pxline->isBuiltIn ? nullptr : modelData[pxline->modelIndex];
            }
            token[i] = '.';
            componentIndex++;
            token += i + 1;
        }
        else {
            if (!textToSimpleInterfaceNodeID(token, dest.nodeID, globalVarNames))
                return false;
            return true;
        }
    }
}


//***********************************************************************
bool GlobalHMGFileNames::textToDeepCDNodeID(char* token, uns fullCircuitIndex, DeepCDNodeID& dest) {
//***********************************************************************
    dest.componentID.clear();
    if (strcmp(token, "0") == 0) {
        dest.nodeID.index = unsMax;
        return true;
    }
    uns componentIndex = 0;
    HMGFileModelDescription* currentComponent = modelData[fullCircuitData[fullCircuitIndex]->modelID];
    while (true) {
        uns i = 0;
        while (token[i] != '\0' && token[i] != '.')
            i++;
        if (token[i] == '.') {
            token[i] = '\0';
            if (currentComponent == nullptr)
                return false;
            uns ci = currentComponent->instanceListIndex[token];
            //dest.componentID.push_back(ci);
            HMGFileComponentInstanceLine* pxline = currentComponent->instanceList[ci];
            dest.isController = pxline->isController;
            dest.componentID.push_back(pxline->instanceIndex);
            currentComponent = pxline->isBuiltIn ? nullptr : modelData[pxline->modelIndex];
            token[i] = '.';
            componentIndex++;
            token += i + 1;
        }
        else {
            if (!textToCDNode(token, dest.nodeID, globalVarNames))
                return false;
            return true;
        }
    }
}


//***********************************************************************
bool GlobalHMGFileNames::textRawToDeepCDNodeID(char* token, DeepCDNodeID& dest) {
//***********************************************************************
    dest.componentID.clear();
    while (true) {
        uns i = 0;
        while (token[i] != '\0' && token[i] != '.')
            i++;
        if (token[i] == '.') {
            token[i] = '\0';
            uns ci = 0;
            if (sscanf_s(token, "%u", &ci) != 1)
                return false;
            dest.componentID.push_back(ci);
            token[i] = '.';
            token += i + 1;
        }
        else {
            if (!textToCDNode(token, dest.nodeID, globalVarNames))
                return false;
            return true;
        }
    }
}


//***********************************************************************
void HmgFileReader::ReadFile(const std::string& fileNameWithPath) {
//***********************************************************************
    char line[MAX_LINE_LENGHT];
    LineInfo lineInfo;
    ReadALine reader;
    std::string newPath, newName, path0;

    // open .hmg and check it is a HEXMG file and version is OK.

    filePathAndNameCreator(path0, fileNameWithPath, newPath, newName);
    if(!reader.open(newPath, newName))
        throw hmgExcept("HmgFileReader::ReadFile", "cannot open %s", fileNameWithPath.c_str());

    if(!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
        throw hmgExcept("HmgFileReader::ReadFile", "cannot read first line from %s", fileNameWithPath.c_str());

    LineTokenizer lineToken;
    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    if (strcmp(token, "HEXMG") != 0)
        throw hmgExcept("HmgFileReader::ReadFile", "The .hmg file must start with HEXMG, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    uns mainVersion, subVersion;
    if (sscanf(token, "%u.%u", &mainVersion, &subVersion) != 2)
        throw hmgExcept("HmgFileReader::ReadFile", "The first line must be HEXMG mainversion.subversion, HEXMG %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    if (mainVersion > 1 || subVersion > 0)
        throw hmgExcept("HmgFileReader::ReadFile", "Supported .hmg version is <= 1.0, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // reading the simulation

    globalCircuit.Read(reader, line, lineInfo);
    for(auto& rule:optimization::functionDerivatives) {
        const auto& names=HMGFileListItem::globalNames;
        const auto source=names.functionNames.find(rule.name),target=names.functionNames.find(rule.derivative);
        if(source==names.functionNames.end()||target==names.functionNames.end())
            throw hmgExcept("FUNCTION_DERIVATIVE","Unknown function in %s P%u %s",rule.name.c_str(),rule.parameter,rule.derivative.c_str());
        rule.functionId=source->second;rule.derivativeId=target->second;
        const auto* function=names.functionData[rule.functionId];
        const auto* derivative=names.functionData[rule.derivativeId];
        if(rule.parameter>=function->nParams||function->nParams!=derivative->nParams||
           function->nComponentParams!=derivative->nComponentParams)
            throw hmgExcept("FUNCTION_DERIVATIVE","Parameter index or function signature mismatch: %s P%u %s",rule.name.c_str(),rule.parameter,rule.derivative.c_str());
    }
    for(auto& rule:optimization::functionGuards) {
        const auto& names=HMGFileListItem::globalNames;
        const auto found=names.functionNames.find(rule.name);
        if(found==names.functionNames.end())throw hmgExcept("FUNCTION_GUARD","Unknown function %s",rule.name.c_str());
        rule.functionId=found->second;
        const auto* function=names.functionData[rule.functionId];
        if(rule.parameter>=function->nParams||rule.variable>=function->declaredVars)
            throw hmgExcept("FUNCTION_GUARD","Invalid parameter/local index for %s",rule.name.c_str());
    }
    for(auto& rule:optimization::functionRanges) {
        const auto& names=HMGFileListItem::globalNames;
        const auto found=names.functionNames.find(rule.name);
        if(found==names.functionNames.end())throw hmgExcept("FUNCTION_RANGE","Unknown function %s",rule.name.c_str());
        rule.functionId=found->second;
        const auto* function=names.functionData[rule.functionId];
        if((rule.target==function_guard::RangeTarget::Parameter&&rule.index>=function->nParams)||
           (rule.target==function_guard::RangeTarget::Variable&&rule.index>=function->declaredVars))
            throw hmgExcept("FUNCTION_RANGE","Invalid parameter/local index for %s",rule.name.c_str());
    }
    for(auto& option:optimization::smallSignalOperatingPoints) {
        const auto& names=HMGFileListItem::globalNames.fullCircuitNames;
        const auto circuit=names.find(option.circuit);
        if(circuit==names.end()) throw hmgExcept("SMALL_SIGNAL_OPERATING_POINT","Unknown circuit %s",option.circuit.c_str());
        option.circuitId=circuit->second;
    }
    for(auto& option:optimization::transientInitialTemperatures) {
        const auto& names=HMGFileListItem::globalNames.fullCircuitNames;
        const auto circuit=names.find(option.circuit);
        if(circuit==names.end()) throw hmgExcept(option.defaultRails?"TRANSIENT_INITIAL_STATE":"TRANSIENT_INITIAL_TEMPERATURE","Unknown circuit %s",option.circuit.c_str());
        option.circuitId=circuit->second;
    }
    for(const auto& circuit:optimization::adaptiveNonconvergence) {
        const auto control=std::find_if(optimization::adaptiveVoltage.begin(),optimization::adaptiveVoltage.end(),
            [&](const auto& item){return item.circuit==circuit;});
        if(control==optimization::adaptiveVoltage.end())throw hmgExcept("ADAPTIVE_NONCONVERGENCE","Missing ADAPTIVE_VOLTAGE for %s",circuit.c_str());
        control->acceptNonconverged=true;
    }
    for(auto& option:optimization::adaptiveVoltage) {
        const auto& names=HMGFileListItem::globalNames.fullCircuitNames;
        const auto circuit=names.find(option.circuit);
        if(circuit==names.end())throw hmgExcept("ADAPTIVE_VOLTAGE","Unknown circuit %s",option.circuit.c_str());
        option.circuitId=circuit->second;
        if(std::none_of(optimization::adaptiveVoltageNodes.begin(),optimization::adaptiveVoltageNodes.end(),
            [&](const auto& node){return node.circuit==option.circuit;}))
            throw hmgExcept("ADAPTIVE_VOLTAGE","No monitored nodes for %s",option.circuit.c_str());
    }
    for(auto& save:optimization::adaptiveSaveProbes) {
        auto& names=HMGFileListItem::globalNames;
        const auto control=std::find_if(optimization::adaptiveVoltage.begin(),optimization::adaptiveVoltage.end(),
            [&](const auto& item){return item.circuit==save.circuit;});
        if(control==optimization::adaptiveVoltage.end())throw hmgExcept("ADAPTIVE_SAVE_PROBES","Missing ADAPTIVE_VOLTAGE for %s",save.circuit.c_str());
        save.circuitId=control->circuitId;
        for(const auto& name:save.names) {
            const auto found=names.probeNames.find(name);
            if(found==names.probeNames.end())throw hmgExcept("ADAPTIVE_SAVE_PROBES","Unknown probe %s",name.c_str());
            const auto* probe=names.probeData[found->second];
            if(probe->fullCircuitID!=save.circuitId || (probe->probeType!=ptV&&probe->probeType!=ptI))
                throw hmgExcept("ADAPTIVE_SAVE_PROBES","Expected voltage/current probe in the same circuit: %s",name.c_str());
            save.probeIds.push_back(found->second);
        }
    }
    for(auto& mark:optimization::adaptiveMarks) {
        auto& names=HMGFileListItem::globalNames;
        const auto control=std::find_if(optimization::adaptiveVoltage.begin(),optimization::adaptiveVoltage.end(),
            [&](const auto& item){return item.circuit==mark.circuit;});
        if(control==optimization::adaptiveVoltage.end())
            throw hmgExcept("HEXMG_OBSERVE","Missing ADAPTIVE_VOLTAGE for %s",mark.circuit.c_str());
        mark.circuitId=control->circuitId;
        std::vector<char> node(mark.node.begin(),mark.node.end());node.push_back(0);
        if(!names.textToDeepInterfaceNodeID(node.data(),mark.circuitId,mark.id) || mark.id.isController ||
           mark.id.nodeID.isStepStart || mark.id.nodeID.type!=nvtN)
            throw hmgExcept("HEXMG_OBSERVE","Expected a free node: %s",mark.node.c_str());
    }
    for(auto& option:optimization::adaptiveVoltageNodes) {
        auto& names=HMGFileListItem::globalNames;
        const auto control=std::find_if(optimization::adaptiveVoltage.begin(),optimization::adaptiveVoltage.end(),
            [&](const auto& item){return item.circuit==option.circuit;});
        const bool absolute=option.absoluteLimit>0.;
        const auto* key=absolute?"ADAPTIVE_DELTA":"ADAPTIVE_VOLTAGE_NODE";
        if(control==optimization::adaptiveVoltage.end())throw hmgExcept(key,"Missing ADAPTIVE_VOLTAGE for %s",option.circuit.c_str());
        if(absolute && (control->acceptNonconverged || !optimization::fieldConvergence))
            throw hmgExcept(key,"Absolute state limits require FIELD and converged time steps");
        option.circuitId=control->circuitId;
        std::vector<char> node(option.node.begin(),option.node.end());node.push_back(0);
        if(!names.textToDeepInterfaceNodeID(node.data(),option.circuitId,option.id)||option.id.isController||option.id.nodeID.isStepStart||
           (option.id.nodeID.type!=nvtN&&option.id.nodeID.type!=nvtX&&option.id.nodeID.type!=nvtY&&option.id.nodeID.type!=nvtO&&
            !(absolute && option.id.nodeID.type==nvtB)))
            throw hmgExcept(key,"Unsupported adaptive node: %s",option.node.c_str());
    }
    for(auto& option:optimization::newtonForwardLimits) {
        auto& names=HMGFileListItem::globalNames;
        const auto circuit=names.fullCircuitNames.find(option.circuit);
        if(circuit==names.fullCircuitNames.end()) throw hmgExcept("NEWTON_FORWARD_LIMIT","Unknown circuit %s",option.circuit.c_str());
        option.circuitId=circuit->second;
        const auto bind=[&](const std::string& text,DeepInterfaceNodeID& id) {
            std::vector<char> node(text.begin(),text.end());node.push_back(0);
            if(!names.textToDeepInterfaceNodeID(node.data(),option.circuitId,id) || id.isController || id.nodeID.isStepStart ||
               (id.nodeID.type!=nvtX && id.nodeID.type!=nvtY && id.nodeID.type!=nvtA && id.nodeID.type!=nvtO &&
                id.nodeID.type!=nvtN && id.nodeID.type!=nvtRail && id.nodeID.type!=nvtGND))
                throw hmgExcept("NEWTON_FORWARD_LIMIT","Expected a circuit potential node: %s",text.c_str());
        };
        bind(option.anode,option.anodeId);bind(option.cathode,option.cathodeId);
    }
    if (!optimization::convergenceNodes.empty() && !optimization::relativeConvergence)
        throw hmgExcept("convergence", "CONVERGENCE_NODE requires CONVERGENCE RELATIVE");
    if (!optimization::fieldConvergence && (!optimization::fieldNodes.empty() || !optimization::fieldProbes.empty()))
        throw hmgExcept("convergence", "FIELD_NODE and FIELD_PROBE require CONVERGENCE FIELD");
    if (optimization::mgExtrapolate && !optimization::fieldConvergence)
        throw hmgExcept("convergence", "MG_EXTRAPOLATION requires CONVERGENCE FIELD");
    const auto resolveConvergenceNode = [](auto& option) {
        auto& names=HMGFileListItem::globalNames;
        const auto circuit=names.fullCircuitNames.find(option.circuit);
        if(circuit==names.fullCircuitNames.end()) throw hmgExcept("convergence", "Unknown circuit %s",option.circuit.c_str());
        option.circuitId=circuit->second;
        std::vector<char> node(option.node.begin(),option.node.end()); node.push_back(0);
        if(!names.textToDeepInterfaceNodeID(node.data(),option.circuitId,option.id) || option.id.isController ||
           option.id.nodeID.isStepStart || option.id.nodeID.type==nvtBG || option.id.nodeID.type==nvtRail || option.id.nodeID.type==nvtGND)
            throw hmgExcept("convergence", "Expected a solved circuit node: %s",option.node.c_str());
    };
    for(auto& option : optimization::convergenceNodes) resolveConvergenceNode(option);
    for(auto& option : optimization::fieldNodes) resolveConvergenceNode(option);
    for(auto& probe : optimization::fieldProbes) {
        resolveConvergenceNode(probe.positive);
        if (probe.negative.node!="-") resolveConvergenceNode(probe.negative);
    }

    //most("Read");
    //globalCircuit.ProcessXLines();
    //most("ProcessXLines");
    //globalCircuit.ProcessExpressionNames(&globalCircuit.itemList);
    //most("ProcessExpressionNames");
}


//***********************************************************************
void HMGFileModelDescription::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read subcircuit head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".MODEL") != 0)
        throw hmgExcept("HMGFileModelDescription::Read", ".MODEL expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // read model name

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    fullName = lineToken.getActToken();

    if (globalNames.modelNames.contains(fullName))
        throw hmgExcept("HMGFileModelDescription::Read", ".MODEL %s redefinition in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    modelIndex = (uns)globalNames.modelNames.size();
    globalNames.modelNames[fullName] = modelIndex;
    vectorForcedSet(globalNames.modelData, this, modelIndex);

    // read model type

    if (!lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
        throw hmgExcept("HMGFileModelDescription::Read", ".MODEL type expected, %s arrived in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if(strcmp(lineToken.getActToken(), "SUBCIRCUIT") == 0)
        modelType = hfmtSubcircuit;
    else if (strcmp(lineToken.getActToken(), "CONTROLLER") == 0)
        modelType = hfmtController;
    else
        throw hmgExcept("HMGFileModelDescription::Read", "unknown model type, %s arrived in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);


    // read node, variable and parameter numbers

    externalNs.zero();
    internalNs.zero();

    if (!lineToken.isSepEOL && !lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
        throw hmgExcept("HMGFileModelDescription::Read", "node/parameter=number expected, %s arrived in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    while (!lineToken.isSepEOL) {
        if      (readNodeOrParNumber(line, lineToken, reader, lineInfo, "X", externalNs.nXNodes));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "N", internalNs.nNNodes));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "P", externalNs.nParams));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "Y", externalNs.nYNodes));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "A", externalNs.nANodes));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "O", externalNs.nONodes));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "B", internalNs.nBNodes));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "CT", externalNs.nComponentT));
        else if (strcmp(lineToken.getActToken(), "SUNRED") == 0) {
            solutionType = stSunRed;
            lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            solutionDescriptionIndex = globalNames.sunredTreeNames.at(lineToken.getActToken());
        }
        else
            throw hmgExcept("HMGFileModelDescription::Read", "unknown node/parameter type, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if(!lineToken.isSepEOL && !lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
            throw hmgExcept("HMGFileModelDescription::Read", "simple node name expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    }

    if (modelType == hfmtSubcircuit)
        ReadOrReplaceBodySubcircuit(reader, line, lineInfo);
    else if (modelType == hfmtController)
        ReadOrReplaceBodyController(reader, line, lineInfo);
    else
        throw hmgExcept("HMGFileModelDescription::Read", "Internal error: unknown model type (%u)", modelType);
}


//***********************************************************************
void HMGFileModelDescription::Replace(HMGFileModelDescription* parent, ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    isReplacer = true;
    pParent = parent;
    modelIndex = pParent->modelIndex;
    fullName = parent->fullName;
    if (modelType == hfmtSubcircuit)
        ReadOrReplaceBodySubcircuit(reader, line, lineInfo);
    else if (modelType == hfmtController)
        ReadOrReplaceBodyController(reader, line, lineInfo);
    else
        throw hmgExcept("HMGFileModelDescription::Read", "Internal error: unknown model type (%u)", modelType);
}


//***********************************************************************
void HMGFileModelDescription::ReadOrReplaceBodySubcircuit(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    bool isModelNotEnded = true;
    LineTokenizer lineToken;

    do {
        if(!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
            throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", "incomplete .MODEL definition (%s), missing .END in %s", fullName.c_str(), reader.getFileName(lineInfo).c_str());
        if (line[0] == '.') {
            lineToken.init(line);
            const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, ".END") == 0) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (strcmp(token, "MODEL") != 0)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".END MODEL expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (fullName != token)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".END MODEL %s expected, %s arrived in %s, line %u", fullName.c_str(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                isModelNotEnded = false;
            }
            else if (strcmp(token, ".MODEL") == 0) {
                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".MODEL in .MODEL not allowed in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            }
            else if (strcmp(token, ".DEFAULTRAIL") == 0) {
                lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                SimpleInterfaceNodeID rail;
                if (!textToSimpleInterfaceNodeID(lineToken.getActToken(), rail, globalNames.globalVarNames) || rail.type != nvtRail)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAIL: missing rail ID in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                while (!lineToken.isSepEOL) {
                    SimpleInterfaceNodeID node;
                    lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (!textToSimpleInterfaceNodeID(lineToken.getActToken(), node, globalNames.globalVarNames))
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAIL: wrong node ID in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    if (!checkNodeValidity(node))
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAIL: invalid node index: %u in %s, line %u: %s", node.index, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    if (defaults.size() > 0 && defaults.back().rail == rail.index && defaults.back().type == node.type) {
                        auto& last = defaults.back();
                        if (node.index == last.start_index - 1)
                            last.start_index--;
                        else if (node.index == last.stop_index + 1)
                            last.stop_index++;
                        else
                            defaults.push_back({ rail.index, node.type, node.index, node.index });
                    }
                    else
                        defaults.push_back({ rail.index, node.type, node.index, node.index });
                }
            }
            else if (strcmp(token, ".DEFAULTRAILRANGE") == 0) {
                lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                SimpleInterfaceNodeID rail;
                if (!textToSimpleInterfaceNodeID(lineToken.getActToken(), rail, globalNames.globalVarNames) || rail.type != nvtRail)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAILRANGE: missing rail ID in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                SimpleInterfaceNodeID node1, node2;
                lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (!textToSimpleInterfaceNodeID(lineToken.getActToken(), node1, globalNames.globalVarNames))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAILRANGE: wrong node ID in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (!textToSimpleInterfaceNodeID(lineToken.getActToken(), node2, globalNames.globalVarNames))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAILRANGE: wrong node ID in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                if (!checkNodeValidity(node1))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAILRANGE: invalid node index: %u in %s, line %u: %s", node1.index, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                if (!checkNodeValidity(node2))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAILRANGE: invalid node index: %u in %s, line %u: %s", node2.index, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                if(node1.type != node2.type)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".DEFAULTRAILRANGE: node range required in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                defaults.push_back({ rail.index, node1.type, node1.index < node2.index ? node1.index : node2.index, node1.index < node2.index ? node2.index : node1.index });
            }
            else if (strcmp(token, ".PRINTNODE") == 0) {
                while (!lineToken.isSepEOL) {
                    SimpleInterfaceNodeID node;
                    lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (!textToSimpleInterfaceNodeID(lineToken.getActToken(), node, globalNames.globalVarNames))
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".PRINTNODE: wrong node ID in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    if (!checkNodeValidity(node))
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", ".PRINTNODE: invalid node index: %u in %s, line %u: %s", node.index, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    if (printnodes.size() > 0 && printnodes.back().type == node.type) {
                        auto& last = printnodes.back();
                        if (node.index == last.start_index - 1)
                            last.start_index--;
                        else if (node.index == last.stop_index + 1)
                            last.stop_index++;
                        else
                            printnodes.push_back({ 0, node.type, node.index, node.index });
                    }
                    else
                        printnodes.push_back({ 0, node.type, node.index, node.index });
                }
            }
            else
                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBody", "unrecognised token (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else {
            HMGFileComponentInstanceLine* pxline = new HMGFileComponentInstanceLine;
            instanceList.push_back(pxline);

            lineToken.init(line);

            // component name

            const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            std::string instanceName = token;
            pxline->isController = false;

            // component type

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            pxline->modelIndex = unsMax;

            uns nodenum = 2, parnum = 1, compnum = 0;
            uns startONodes = unsMax, stopONodes = unsMax;
            if (strcmp(token, "MODEL") == 0) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                pxline->isBuiltIn = false;
                try { pxline->modelIndex = globalNames.modelNames.at(token); }
                catch (const std::out_of_range&) {
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised MODEL (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                const HMGFileModelDescription& mod = *globalNames.modelData[pxline->modelIndex];
                nodenum = mod.externalNs.nXNodes + mod.externalNs.nYNodes + mod.externalNs.nANodes + mod.externalNs.nONodes;
                parnum = mod.externalNs.nParams;
                compnum = mod.externalNs.nComponentT;
                pxline->isController = mod.modelType == hfmtController;
                if (mod.externalNs.nONodes != 0) {
                    startONodes = mod.externalNs.nXNodes + mod.externalNs.nYNodes + mod.externalNs.nANodes;
                    stopONodes = startONodes + mod.externalNs.nONodes - 1;
                }
            }
            else if (strcmp(token,      "R") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstR_1; }
            else if (strcmp(token,     "RD") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstRD_1; parnum = 2; nodenum = 4; }
            else if (strcmp(token,     "R2") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstR_2;  parnum = 2; }
            else if (strcmp(token,    "RD2") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstRD_2; parnum = 3; nodenum = 4; }
            else if (strcmp(token,      "G") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstG_1; }
            else if (strcmp(token,     "GD") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstGD_1; parnum = 2; nodenum = 4; }
            else if (strcmp(token,     "G2") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstG_2;  parnum = 2; }
            else if (strcmp(token,    "GD2") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstGD_2; parnum = 3; nodenum = 4; }
            else if (strcmp(token,     "GM") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstGM_1; parnum = 1; nodenum = 3; }
            else if (strcmp(token,    "GM2") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstGM_2; parnum = 2; nodenum = 3; }
            else if (strcmp(token,    "GMD") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstGMD_1; parnum = 2; nodenum = 5; }

            else if (strcmp(token,      "C") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstC_1; }
            else if (strcmp(token,     "C2") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstC_2;  parnum = 2; }
            else if (strcmp(token,      "L") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstL_1; }
            else if (strcmp(token,      "I") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstI_1;  parnum = 4; }
            else if (strcmp(token,     "I2") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstI_2;  parnum = 5; }
            else if (strcmp(token,      "V") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstV;    parnum = 5; }
            else if (strcmp(token,     "IV") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConst_V_Controlled_I;   parnum = 4; nodenum = 4; }
            else if (strcmp(token,    "GYR") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtGirator;   parnum = 2; nodenum = 4; }
            else if (strcmp(token,    "VIB") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstVIB;  parnum = 5; nodenum = 3; startONodes = 2; stopONodes = 2; }
            else if (strcmp(token,    "VIN") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConstVIN;  parnum = 5; nodenum = 3; }
            else if (strcmp(token,    "MIB") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtMIB;       parnum = 1; nodenum = 3; startONodes = 2; stopONodes = 2; }
            else if (strcmp(token,    "MIN") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtMIN;       parnum = 1; nodenum = 3; }
            else if (strcmp(token,     "IC") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtConst_Controlled_I; nodenum = 3; parnum = 1; }
            else if (strcmp(token, "XDIODE") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtXDiode;   parnum = 1; nodenum = 3; }
            else if (strcmp(token,  "HYS_1") == 0) { pxline->isBuiltIn = true; pxline->modelIndex = bimtHYS_1;    parnum = 3; nodenum = 2; pxline->isController = true; }
            else if (strcmp(token,    "FCI") == 0 || strcmp(token, "FCID") == 0 || strcmp(token, "FCB") == 0 || strcmp(token, "FCIM") == 0 || strcmp(token, "FCIMD") == 0) {
                pxline->isBuiltIn = true; 

                pxline->modelIndex = bimFunc_Controlled_IG;
                if(strcmp(token, "FCB") == 0)
                    pxline->modelIndex = bimFunc_Controlled_Node; // !
                else if (strcmp(token, "FCID") == 0)
                    pxline->modelIndex = bimFunc_Controlled_IGD;
                else if (strcmp(token, "FCIM") == 0)
                    pxline->modelIndex = bimFunc_Controlled_IGM;
                else if (strcmp(token, "FCIMD") == 0)
                    pxline->modelIndex = bimFunc_Controlled_IGMD;

                pxline->isFunctionControlled = true;
                bool isNotFinished = true;
                do {
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "Y", pxline->nIN)) {
                        if (pxline->modelIndex == bimFunc_Controlled_Node)
                            throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "FCB component cannot have Y nodes, A nodes should be used instead in %s, line %u", line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    }
                    else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "A",    pxline->nCin));
                    else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "P",    pxline->nPar));
                    else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "CT",   pxline->nCT));
                    else if (strcmp(lineToken.getActToken(), "F") == 0) {
                        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                        if (token[0] == '_') { // built in function
                            pxline->isFunctionBuiltIn = true;
                            pxline->functionIndex = identifyFileFunctionType(token);
                            if (pxline->functionIndex == biftInvalid)
                                throw hmgExcept("HMGFileFunction::ReadOrReplaceBodySubcircuit", "unknown built in function: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            
                            cuns nCT = HgmFunctionStorage::builtInFunctions[pxline->functionIndex]->getN_ComponentParam();

                            for (uns i = 0; i < nCT; i++) {
                                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                uns CTIndex = 0;
                                if (strcmp(token, "_THIS") == 0) {
                                    CTIndex = unsMax;
                                }
                                else {
                                    if (token[0] != 'C' || token[1] != 'T')
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "CT expected, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    if (sscanf_s(token + 2, "%u", &CTIndex) != 1)
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised CT index (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                }
                                pxline->functionComponentParams.push_back(CTIndex);

                                cuns nPar = HgmFunctionStorage::builtInFunctions[pxline->functionIndex]->getN_Param();

                                for (uns j = 0; j < nPar; j++) {
                                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                    pxline->functionParams.emplace_back(SimpleInterfaceNodeID());
                                    if (!textToSimpleInterfaceNodeID(token, pxline->functionParams.back(), globalNames.globalVarNames))
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                }
                            }
                        }
                        else {
                            pxline->isFunctionBuiltIn = false;

                            if (!globalNames.functionNames.contains(token))
                                throw hmgExcept("HMGFileFunction::ReadOrReplaceBodySubcircuit", "unknown function name %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

                            pxline->functionIndex = globalNames.functionNames[token];

                            cuns nCT = globalNames.functionData[pxline->functionIndex]->nComponentParams;

                            for (uns i = 0; i < nCT; i++) {
                                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                uns CTIndex = 0;
                                if (strcmp(token, "_THIS") == 0) {
                                    CTIndex = unsMax;
                                }
                                else {
                                    if (token[0] != 'C' || token[1] != 'T')
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "CT expected, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    if (sscanf_s(token + 2, "%u", &CTIndex) != 1)
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised CT index (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                }
                                pxline->functionComponentParams.push_back(CTIndex);
                            }

                            cuns nPar = globalNames.functionData[pxline->functionIndex]->nParams;

                            for (uns i = 0; i < nPar; i++) {
                                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                pxline->functionParams.emplace_back(SimpleInterfaceNodeID());
                                if (!textToSimpleInterfaceNodeID(token, pxline->functionParams.back(), globalNames.globalVarNames))
                                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                        }
                        switch (pxline->modelIndex) {
                            case bimFunc_Controlled_IG:
                                nodenum = 2 + pxline->nIN + pxline->nCin;
                                parnum = 1 + pxline->nPar;
                                compnum = pxline->nCT;
                                break;
                            case bimFunc_Controlled_IGD:
                                nodenum = 4 + pxline->nIN + pxline->nCin;
                                parnum = 2 + pxline->nPar;
                                compnum = pxline->nCT;
                                break;
                            case bimFunc_Controlled_Node:
                                nodenum = 1 + pxline->nIN + pxline->nCin;
                                parnum = pxline->nPar;
                                compnum = pxline->nCT;
                                break;
                            case bimFunc_Controlled_IGM:
                                nodenum = 3 + pxline->nIN + pxline->nCin;
                                parnum = 1 + pxline->nPar;
                                compnum = pxline->nCT;
                                break;
                            case bimFunc_Controlled_IGMD:
                                nodenum = 5 + pxline->nIN + pxline->nCin;
                                parnum = 2 + pxline->nPar;
                                compnum = pxline->nCT;
                                break;
                            default:
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "program error: unknown function controlled component");
                        }
                        isNotFinished = false;
                    }
                    else
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unknown node/parameter type, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                } while (isNotFinished);
            }
            // don't forget to set pxline->isController if needed !
            // don't forget to set startONodes and stopONodes if there are normal O nodes !

            // node number check for probes

            if (pxline->isBuiltIn) {
                ExternalConnectionSizePack & prExt = pxline->probeExternalNs;
                prExt.nXNodes = nodenum; // XNode only components
                if (pxline->isFunctionControlled) {
                    prExt.nXNodes = nodenum - pxline->nIN - pxline->nCin;
                    prExt.nYNodes = pxline->nIN;
                    prExt.nANodes = pxline->nCin;
                    if (pxline->modelIndex == bimFunc_Controlled_Node) {
                        prExt.nXNodes = 0; 
                        prExt.nANodes = nodenum;
                    }
                }
                else {
                    switch (pxline->modelIndex) {
                        case bimtConst_V_Controlled_I:  prExt.nXNodes = 2; prExt.nYNodes = 2;   break;
                        case bimtConst_Controlled_I:    prExt.nXNodes = 2; prExt.nANodes = 1;   break;
                        case bimtConstVIB: 
                        case bimtMIB:                   prExt.nXNodes = 2; prExt.nONodes = 1;   break;
                        case bimtXDiode:                prExt.nXNodes = 2; prExt.nYNodes = 1;   break;
                        case bimtConstL_1:              pxline->probeInternalNs.nNNodes  = 1;   break;
                        case bimtHYS_1:                 prExt.nXNodes = 0; prExt.nANodes = 2;   break;
                        default: 
                            break;
                    }
                }
            }

            // read component parameters, nodes and parameters
            
            if (pxline->modelIndex == unsMax) 
                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised component type (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

            if (pxline->isController) {
                lineToken.storePosition();
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (strcmp(token, "CTRL_LEVEL") == 0) {
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if(sscanf_s(token, "%u", &pxline->ctrlLevel) != 1)
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "Missing CTRL_LEVEL value in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                else
                    lineToken.loadPosition();
            }
            
            for (uns i = 0; i < compnum; i++) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                uns CTIndex = 0;
                bool isCTController = false;
                bool isCTForwarded = false;
                if (strcmp(token, "_THIS") == 0) {
                    CTIndex = unsMax;
                }
                else if (componentInstanceNameIndex.contains(token)) {
                    CTIndex = componentInstanceNameIndex[token];
                }
                else if (controllerInstanceNameIndex.contains(token)) {
                    CTIndex = controllerInstanceNameIndex[token];
                    isCTController = true;
                }
                else if (token[0] == 'C' || token[1] == 'T') {
                    isCTForwarded = true;
                    if (sscanf_s(token + 2, "%u", &CTIndex) != 1)
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised CT index (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                else
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "CT expected, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                pxline->componentParams.push_back({ CTIndex, isCTController, isCTForwarded });
            }
            for (uns i = 0; i < nodenum; i++) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                pxline->nodes.emplace_back(SimpleInterfaceNodeID());
                if (!textToSimpleInterfaceNodeID(token, pxline->nodes.back(), globalNames.globalVarNames))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                if (i >= startONodes && i <= stopONodes && pxline->nodes.back().type == nvtA)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "output O node cannot drive input A node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                if (pxline->nodes.back().type == nvtUnconnected) {
                    if (startONodes == unsMax || i < startONodes || i > stopONodes)
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "NONE node connection allowed only for normal output nodes (OUT) in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                if (pxline->nodes.back().type == nvtX && pxline->nodes.back().index >= externalNs.nXNodes) {
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "X node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nXNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                if (pxline->nodes.back().type == nvtY && pxline->nodes.back().index >= externalNs.nYNodes) {
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "Y node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nYNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                if (pxline->nodes.back().type == nvtA && pxline->nodes.back().index >= externalNs.nANodes) {
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "A node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nANodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                if (pxline->nodes.back().type == nvtO && pxline->nodes.back().index >= externalNs.nONodes) { // nvtA, nvtO, nvtN, nvtB
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "O node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nONodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                if (pxline->nodes.back().type == nvtN && pxline->nodes.back().index >= internalNs.nNNodes) {
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "N node index must be < %u, %s arrived in %s, line %u: %s", internalNs.nNNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                if (pxline->nodes.back().type == nvtB && pxline->nodes.back().index >= internalNs.nBNodes) {
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "B node index must be < %u, %s arrived in %s, line %u: %s", internalNs.nBNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
            }
            for (uns i = 0; i < parnum; i++) {
                pxline->params.emplace_back(ParameterInstance());
            }
            if (pxline->isBuiltIn) {
                switch (pxline->modelIndex) {
                    case bimtConstV:    pxline->params[4].value = gmax; break;
                    case bimtConstVIB:  pxline->params[4].value = gmax; break;
                    case bimtConstVIN:  pxline->params[4].value = gmax; break;
                    case bimtMIB:       pxline->params[0].value = gmax; break;
                    case bimtMIN:       pxline->params[0].value = gmax; break;
                }
            }
            for (uns i = 0; i < parnum; i++) { // the actual number of parameters can be less than the formal parameter number, the missing parameters are 0 values
                if (lineToken.isSepEOL)
                    break;
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (i == 0 && pxline->isBuiltIn && lineToken.isSepOpeningBracket) {
                    cuns id = pxline->modelIndex;
                    if (id == bimtConstV || id == bimtConstVIN || id == bimtConstVIB || id == bimtConstI_1 || id == bimtConstI_2 ||
                        id == bimtConst_V_Controlled_I || id == bimtConst_Controlled_I) {
                        readWave(*pxline, lineToken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                        break;
                    }
                }
                if (strcmp(token, "DEFAULTRAIL") == 0)
                    break;
                if (pxline->isBuiltIn && (pxline->modelIndex == bimtConstI_1 || pxline->modelIndex == bimtConstI_2)) {
                    uns index = parnum;
                    bool isNextNeeded = true;
                    if (strcmp(token, "DC0") == 0) index = 0;
                    else if (strcmp(token, "DC") == 0) index = 1;
                    else if (strcmp(token, "AC") == 0) index = 2;
                    else if (strcmp(token, "PHI") == 0) index = 3;
                    else if (strcmp(token, "MUL") == 0) index = 4; // for bimtConstI_1 index = 4 == parnum => the error is handled in the next if-else section => it cannot be in an else branch
                    else if (i == 0 || i == 1) { index = i; isNextNeeded = false; }
                    if (index < parnum) {
                        if (isNextNeeded)
                            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                        if (isalpha(token[0])) { // parameter / variable / node
                            if (!textToSimpleInterfaceNodeID(token, pxline->params[index].param, globalNames.globalVarNames))
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised parameter/variable/node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            switch (pxline->params[index].param.type) {
                                case nvtX:
                                    if (pxline->params[index].param.index >= externalNs.nXNodes) {
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "X node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nXNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    }
                                    break;
                                case nvtY:
                                    if (pxline->params[index].param.index >= externalNs.nYNodes) {
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "Y node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nYNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    }
                                    break;
                                case nvtA:
                                    if (pxline->params[index].param.index >= externalNs.nANodes) {
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "A node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nANodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    }
                                    break;
                                case nvtO:
                                    if (pxline->params[index].param.index >= externalNs.nONodes) {
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "O node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nONodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    }
                                    break;
                                case nvtN:
                                    if (pxline->params[index].param.index >= internalNs.nNNodes) {
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "N node index must be < %u, %s arrived in %s, line %u: %s", internalNs.nNNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    }
                                    break;
                                case nvtB:
                                    if (pxline->params[index].param.index >= internalNs.nBNodes) {
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "B node index must be < %u, %s arrived in %s, line %u: %s", internalNs.nBNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    }
                                    break;
                                case nvtParam:
                                    if (pxline->params[index].param.index >= externalNs.nParams) {
                                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "P parameter index must be < %u, %s arrived in %s, line %u: %s", externalNs.nParams, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                    }
                                    break;
                            }
                        }
                        else { // value
                            if (!spiceTextToRvt(token, pxline->params[index].value))
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                        }
                        continue;
                    }
                }
                // this part cannot be put in else section ! (see above):
                if (isalpha(token[0])) { // parameter / variable / node
                    if (!textToSimpleInterfaceNodeID(token, pxline->params[i].param, globalNames.globalVarNames))
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised parameter/variable/node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    switch (pxline->params[i].param.type) {
                        case nvtX:
                            if (pxline->params[i].param.index >= externalNs.nXNodes) {
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "X node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nXNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                            break;
                        case nvtY:
                            if (pxline->params[i].param.index >= externalNs.nYNodes) {
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "Y node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nYNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                            break;
                        case nvtA:
                            if (pxline->params[i].param.index >= externalNs.nANodes) {
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "A node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nANodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                            break;
                        case nvtO:
                            if (pxline->params[i].param.index >= externalNs.nONodes) {
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "O node index must be < %u, %s arrived in %s, line %u: %s", externalNs.nONodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                            break;
                        case nvtN:
                            if (pxline->params[i].param.index >= internalNs.nNNodes) {
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "N node index must be < %u, %s arrived in %s, line %u: %s", internalNs.nNNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                            break;
                        case nvtB:
                            if (pxline->params[i].param.index >= internalNs.nBNodes) {
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "B node index must be < %u, %s arrived in %s, line %u: %s", internalNs.nBNodes, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                            break;
                        case nvtParam:
                            if (pxline->params[i].param.index >= externalNs.nParams) {
                                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "P parameter index must be < %u, %s arrived in %s, line %u: %s", externalNs.nParams, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            }
                            break;
                    }
                }
                else { // value
                    if (!spiceTextToRvt(token, pxline->params[i].value))
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
            }

            if (pxline->isFunctionControlled && pxline->isFunctionBuiltIn && pxline->functionIndex == bift_WAVE) {
                if (pxline->nPar > 0 || pxline->nIN > 0 || pxline->nCin > 0 || pxline->nCT > 0)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "P, Y, A or CT cannot be used with _WAVE in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                readWave(*pxline, lineToken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            }

            if (!lineToken.isSepEOL) {
                bool isDefRail = (strcmp(token, "DEFAULTRAIL") == 0);
                if (!isDefRail) { // for e.g. current source the parameters can be less than the formal number of paramteres
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    isDefRail = (strcmp(token, "DEFAULTRAIL") == 0);
                }
                if (isDefRail) {
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    SimpleInterfaceNodeID rail;
                    if (!textToSimpleInterfaceNodeID(lineToken.getActToken(), rail, globalNames.globalVarNames) || rail.type != nvtRail)
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "DEFAULTRAIL: missing rail ID in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    pxline->isDefaultRail = true;
                    pxline->defaultValueRailIndex = rail.index;
                }
                else
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "unrecognised line ending (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            }

            // controller instance or node instance => setting instance index

            if (pxline->isController) {
                if (controllerInstanceNameIndex.contains(instanceName))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "%s redefinition in %s, line %u: %s", instanceName.c_str(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                pxline->instanceIndex = (uns)controllerInstanceNameIndex.size();
                controllerInstanceNameIndex[instanceName] = pxline->instanceIndex;
            }
            else {
                if (componentInstanceNameIndex.contains(instanceName))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodySubcircuit", "%s redefinition in %s, line %u: %s", instanceName.c_str(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                pxline->instanceIndex = (uns)componentInstanceNameIndex.size();
                componentInstanceNameIndex[instanceName] = pxline->instanceIndex;
            }
            instanceListIndex[instanceName] = (uns)instanceListIndex.size();
        }
    } while (isModelNotEnded);
}


//***********************************************************************
void HMGFileModelDescription::ReadOrReplaceBodyController(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    bool isModelNotEnded = true;
    LineTokenizer lineToken;
    LineInfo loadLineInfo{}, storeLineInfo{};

    do {
        if (!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
            throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "incomplete .MODEL definition (%s), missing .END in %s", fullName.c_str(), reader.getFileName(lineInfo).c_str());
        lineToken.init(line);
        const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (strcmp(token, "INIT") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            defaultNodeValues.emplace_back(DefaultNodeParameter());
            if (!textToSimpleInterfaceNodeID(token, defaultNodeValues.back().nodeID, globalNames.globalVarNames))
                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "INIT: wrong node/var ID (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if(!spiceTextToRvt(token, defaultNodeValues.back().defaultValue))
                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "INIT value expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "FUNCTION") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            if (token[0] == '_') { // built in function
                functionType = identifyFileFunctionType(token);
                if (functionType == biftInvalid || functionType == bift_WAVE)
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "unknown built in function: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                functionCustomIndex = unsMax;
            }
            else {
                functionType = biftCustom;
                if (!globalNames.functionNames.contains(token))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "unknown function name %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                functionCustomIndex = globalNames.functionNames[token];
            }

            cuns nCT = functionType == biftCustom ? globalNames.functionData[functionCustomIndex]->nComponentParams : HgmFunctionStorage::builtInFunctions[functionType]->getN_ComponentParam();

            for (uns i = 0; i < nCT; i++) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                uns CTIndex = 0;
                if (strcmp(token, "_THIS") == 0) {
                    CTIndex = unsMax;
                }
                else {
                    if (token[0] != 'C' || token[1] != 'T')
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "CT expected, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    if (sscanf_s(token + 2, "%u", &CTIndex) != 1)
                        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "unrecognised CT index (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
                functionComponentParams.push_back(CTIndex);
            }
        }
        else if (strcmp(token, "LOAD") == 0) {
            loadLineInfo = lineInfo;
            while (!lineToken.isSepEOL) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                functionParamsLoad.emplace_back(SimpleInterfaceNodeID());
                if (strcmp(token, "-") == 0) {
                    functionParamsLoad.back().type = nvtNone;
                }
                else if (!textToSimpleInterfaceNodeID(token, functionParamsLoad.back(), globalNames.globalVarNames))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            }
        }
        else if (strcmp(token, "STORE") == 0) {
            storeLineInfo = lineInfo;
            while (!lineToken.isSepEOL) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                functionParamsStore.emplace_back(SimpleInterfaceNodeID());
                if (strcmp(token, "-") == 0) {
                    functionParamsStore.back().type = nvtNone;
                }
                else if (!textToSimpleInterfaceNodeID(token, functionParamsStore.back(), globalNames.globalVarNames))
                    throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            }
        }
        else if (strcmp(token, ".END") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "MODEL") != 0)
                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", ".END MODEL expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (fullName != token)
                throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", ".END MODEL %s expected, %s arrived in %s, line %u", fullName.c_str(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            isModelNotEnded = false;
        }
    } while (isModelNotEnded);
    if (functionType == biftInvalid)
        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "CONTROLLER %s has no FUNCTION in %s, line %u", fullName.c_str(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // LOAD/STORE lists address RET followed by P0..P(n-1), never V locals.

    size_t nParams = functionType == biftCustom ? globalNames.functionData[functionCustomIndex]->nParams : HgmFunctionStorage::builtInFunctions[functionType]->getN_Param();
    if (functionParamsLoad.size() > nParams + 1)
        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "CONTROLLER %s LOAD has %u entries; at most RET + %u parameters allowed in %s, line %u",
            fullName.c_str(), (uns)functionParamsLoad.size(), (uns)nParams, reader.getFileName(loadLineInfo).c_str(), loadLineInfo.firstLine);
    if (functionParamsStore.size() > nParams + 1)
        throw hmgExcept("HMGFileModelDescription::ReadOrReplaceBodyController", "CONTROLLER %s STORE has %u entries; at most RET + %u parameters allowed in %s, line %u",
            fullName.c_str(), (uns)functionParamsStore.size(), (uns)nParams, reader.getFileName(storeLineInfo).c_str(), storeLineInfo.firstLine);
}


//***********************************************************************
void HMGFileRails::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read Rails head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".RAILS") != 0)
        throw hmgExcept("HMGFileRails::Read", ".RAILS expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // read rails number (optional)

    if (lineToken.isSepEOL)
        throw hmgExcept("HMGFileRails::Read", "empty .RALIS line: %s in %s, line %u", line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    if (lineToken.isSepAssignment) {
        if (!lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
            throw hmgExcept("HMGFileRails::Read", ".RALIS=number expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (sscanf_s(lineToken.getActToken(), "%u", &nRails) != 1)
            throw hmgExcept("HMGFileRails::Read", ".RALIS=number is not a number, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (nRails > maxRails)
            throw hmgExcept("HMGFileRails::Read", ".RALIS=number must be <= %u, %s arrived (%s) in %s, line %u", maxRails, lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        globalNRails = nRails;
    }

    // read rail values

    while (!lineToken.isSepEOL) {
        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        SimpleInterfaceNodeID nid;
        if (!textToSimpleInterfaceNodeID(token, nid, globalNames.globalVarNames))
            throw hmgExcept("HMGFileRails::Read", "unrecognised rail (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        if (nid.type != nvtRail)
            throw hmgExcept("HMGFileRails::Read", "not a rail (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        uns railIndex = nid.index;
        if(railIndex > globalNRails)
            throw hmgExcept("HMGFileRails::Read", "rail index must be <= the number of rails (%u), %s arrived (%s) in %s, line %u", globalNRails, lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        
        rvt value = rvt0;
        uns position = 0;
        lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (!spiceTextToRvt(lineToken.getActToken(), position, value))
            throw hmgExcept("HMGFileRails::Read", "R%u=rail value expected, %s arrived (%s) in %s, line %u", railIndex, lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        railValues.push_back(std::pair<uns, rvt>(railIndex, value));
    }
}


//***********************************************************************
void HMGFileCreate::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read Create head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".CREATE") != 0)
        throw hmgExcept("HMGFileCreate::Read", ".CREATE expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // FullCircuit name

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if (globalNames.fullCircuitNames.contains(token))
        throw hmgExcept("HMGFileCreate::Read", ".CREATE %s redefinition in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    fullCircuitIndex = (uns)globalNames.fullCircuitNames.size();
    globalNames.fullCircuitNames[token] = fullCircuitIndex;
    vectorForcedSet(globalNames.fullCircuitData, this, fullCircuitIndex);

    // model ID

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    try { modelID = globalNames.modelNames.at(token); }
    catch (const std::out_of_range&) {
        throw hmgExcept("HMGFileCreate::Read", "unrecognised MODEL (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    }
    const HMGFileModelDescription& mod = *globalNames.modelData[modelID];
    if (mod.modelType != HMGFileModelDescription::hfmtSubcircuit)
        throw hmgExcept("HMGFileCreate::Read", "the created model (%s) must be SUBCIRCUIT in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

    // GND

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if (strcmp(token, "GND") != 0)
        throw hmgExcept("HMGFileCreate::Read", "GND expected, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    SimpleInterfaceNodeID nid;
    if (!textToSimpleInterfaceNodeID(token, nid, globalNames.globalVarNames))
        throw hmgExcept("HMGFileCreate::Read", "unrecognised rail (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    if(nid.type != nvtRail)
        throw hmgExcept("HMGFileCreate::Read", "not a rail (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    GND = nid.index;
}


//***********************************************************************
void HMGFileProbe::Read(ReadALine& reader, char* line, LineInfo& lineInfo, bool isContinue) {
//***********************************************************************
    LineTokenizer lineToken;

    // read probe head

    lineToken.init(line);
    char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".PROBE") != 0)
        throw hmgExcept("HMGFileProbe::Read", ".PROBE expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // probe name

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if(globalNames.probeNames.contains(token) != isContinue)
        throw hmgExcept("HMGFileProbe::Read", "Program error: globalNames.probeNames.contains(token) != isContinue");
    if (!isContinue) {
        probeIndex = (uns)globalNames.probeNames.size();
        globalNames.probeNames[token] = probeIndex;
        vectorForcedSet(globalNames.probeData, this, probeIndex);

        // probe type

        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

        if (     strcmp(token, "V"       ) == 0) probeType = ptV;
        else if (strcmp(token, "I"       ) == 0) probeType = ptI;
        else if (strcmp(token, "VSUM"    ) == 0) probeType = ptVSum;
        else if (strcmp(token, "VAVERAGE") == 0) probeType = ptVAverage;
        else if (strcmp(token, "ISUM"    ) == 0) probeType = ptISum;
        else if (strcmp(token, "IAVERAGE") == 0) probeType = ptIAverage;
        else if (strcmp(token, "FIM"     ) == 0) {
            
            probeType = ptSFIM;

            if (lineToken.isSepEOL)
                throw hmgExcept("HMGFileProbe::Read", "empty .PROBE line: %s in %s, line %u", line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (sscanf_s(lineToken.getActToken(), "%u", &xy_k) != 1)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE xy_k is not a number, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (sscanf_s(lineToken.getActToken(), "%u", &z_k) != 1)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE z_k is not a number, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            if (xy_k + z_k > 12)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE xy_k+z_k must be <= 12, %u arrived (%s) in %s, line %u", xy_k + z_k, line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        }
        else if (strcmp(token, "HXIM"     ) == 0) {
            
            probeType = ptHXIM;

            if (lineToken.isSepEOL)
                throw hmgExcept("HMGFileProbe::Read", "empty .PROBE line: %s in %s, line %u", line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "DEF")!=0)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE DEF expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            hflag = 0;
            if (strcmp(token, "FLOAT") == 0)
                ;
            else if (strcmp(token, "DOUBLE") == 0)
                hflag |= hftDouble;
            else
                throw hmgExcept("HMGFileProbe::Read", ".PROBE FLOAT|DOUBLE expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "V") == 0)
                ;
            else if (strcmp(token, "I") == 0)
                hflag |= hftI;
            else
                throw hmgExcept("HMGFileProbe::Read", ".PROBE V|I expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            gridId = token;
            if(!is_UUID(gridId))
                throw hmgExcept("HMGFileProbe::Read", "UUID expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            runId = token;
            if (!is_UUID(runId))
                throw hmgExcept("HMGFileProbe::Read", "UUID expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        }
        else
            throw hmgExcept("HMGFileProbe::Read", "Unknown probe type (%s) in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

        // fullCircuit

        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        try { fullCircuitID = globalNames.fullCircuitNames.at(token); }
        catch (const std::out_of_range&) {
            throw hmgExcept("HMGFileProbe::Read", "unrecognised full circuit (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
    }
    else {

        // probe type

        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (strcmp(token, "V") == 0) {
            if(probeType != ptV)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "I") == 0) {
            if (probeType != ptI)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "VSUM") == 0) {
            if (probeType != ptVSum)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "VAVERAGE") == 0) {
            if (probeType != ptVAverage)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "ISUM") == 0) {
            if (probeType != ptISum)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "IAVERAGE") == 0) {
            if (probeType != ptIAverage)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "FIM") == 0) {
            if (probeType != ptSFIM)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

            uns new_k;
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (sscanf_s(lineToken.getActToken(), "%u", &new_k) != 1)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE xy_k is not a number, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (new_k != xy_k)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE xy_k is not the same number as previously (%u!=%u), (%s) in %s, line %u", new_k, xy_k, line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (sscanf_s(lineToken.getActToken(), "%u", &new_k) != 1)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE z_k is not a number, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (new_k != z_k)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE z_k is not the same number as previously (%u!=%u), (%s) in %s, line %u", new_k, z_k, line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        }
        else if (strcmp(token, "HXIM") == 0) {
            if (probeType != ptHXIM)
                throw hmgExcept("HMGFileProbe::Read", "A different node type than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "NODES") != 0)
                throw hmgExcept("HMGFileProbe::Read", ".PROBE NODES expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        }
        else
            throw hmgExcept("HMGFileProbe::Read", "Unknown probe type (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

        // fullCircuit

        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        uns newFullCircID;
        try { newFullCircID = globalNames.fullCircuitNames.at(token); }
        catch (const std::out_of_range&) {
            throw hmgExcept("HMGFileProbe::Read", "unrecognised MODEL (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        if (newFullCircID != fullCircuitID)
            throw hmgExcept("HMGFileProbe::Read", "A different full circuit ID than previously specified: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    }

    while (!lineToken.isSepEOL) {
        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        DeepInterfaceNodeID pnid;
        if(!globalNames.textToDeepInterfaceNodeID(token, fullCircuitID, pnid))
            throw hmgExcept("HMGFileProbe::Read", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        nodes.push_back(pnid);
    }
}


//***********************************************************************
void HMGFileBatchController::Read(ReadALine& reader,char* line,LineInfo& lineInfo) try {
    LineTokenizer tokenizer;tokenizer.init(line);
    char* currentToken=nullptr;const auto next=[&]{currentToken=tokenizer.getNextToken(reader.getFileName(lineInfo).c_str(),lineInfo.firstLine);return currentToken;};
    next();data.name=next();const std::string circuit=next();
    if(data.name.empty()||!globalNames.fullCircuitNames.contains(circuit))throw hmgExcept("BATCHCONTROLLER","Unknown circuit or missing name");
    data.circuit=globalNames.fullCircuitNames.at(circuit);bool type=false,level=false,file=false;std::string filename;
    while(!tokenizer.isSepEOL){const std::string key=next();
        if(key=="TYPE"&&!type){type=true;if(std::string(next())!="OPTICAL_RAYS")throw hmgExcept("BATCHCONTROLLER","Unknown TYPE");}
        else if(key=="CTRL_LEVEL"&&!level){level=true;const std::string value=next();const auto parsed=std::from_chars(value.data(),value.data()+value.size(),data.level);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size())throw hmgExcept("BATCHCONTROLLER","Invalid CTRL_LEVEL");}
        else if(key=="FILE"&&!file){file=true;if(!tokenizer.getQuotedText())throw hmgExcept("BATCHCONTROLLER","Quoted FILE required");filename=currentToken;}
        else throw hmgExcept("BATCHCONTROLLER","Unknown or duplicate parameter: %.200s",key.c_str());
    }
    if(!type||!level||!file||filename.empty())throw hmgExcept("BATCHCONTROLLER","TYPE, CTRL_LEVEL and FILE are required");
    const auto utf8Path=[](const std::string& s){return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()),s.size()));};
    auto path=utf8Path(filename);if(path.is_relative())path=utf8Path(reader.getFilePath(lineInfo)).parent_path()/path;
    std::ifstream input(path,std::ios::binary|std::ios::ate);if(!input)throw hmgExcept("BATCHCONTROLLER","Cannot open FILE: %.400s",filename.c_str());
    const auto length=input.tellg();if(length<0||static_cast<std::uintmax_t>(length)>SIZE_MAX)throw hmgExcept("BATCHCONTROLLER","Invalid file size");
    input.seekg(0);
    auto parsed=std::make_shared<hexmg::optics::File>(hexmg::optics::decode(input,static_cast<std::size_t>(length)));data.nodes.resize(parsed->bindings.size());
    for(std::size_t i=0;i<parsed->bindings.size();++i){const auto& b=parsed->bindings[i];if(b.address.empty())continue;
        auto address=b.address;if(!globalNames.textToDeepInterfaceNodeID(address.data(),data.circuit,data.nodes[i])||data.nodes[i].isController||data.nodes[i].nodeID.isStepStart)
            throw hmgExcept("BATCHCONTROLLER","Invalid binding: %.400s",b.address.c_str());}
    std::set<std::string> destinations;
    const auto output=[&](std::uint32_t id){if(id==hexmg::optics::noBinding)return;const auto& node=data.nodes[id];
        if(node.nodeID.type!=nvtB)throw hmgExcept("BATCHCONTROLLER","Output must be a B variable: %.400s",parsed->bindings[id].address.c_str());
        std::string key;for(auto index:node.componentID)key+=std::to_string(index)+'.';key+='B'+std::to_string(node.nodeID.index);
        if(!destinations.insert(key).second)throw hmgExcept("BATCHCONTROLLER","Duplicate output variable");};
    for(const auto& cell:parsed->cells)for(auto id:cell.outputs)output(id);for(auto id:parsed->exits)output(id);
    data.optical=std::move(parsed);
} catch(const hmgExcept&) { throw; }
  catch(const std::exception& error) {
    throw hmgExcept("BATCHCONTROLLER","%.500s in %.200s, line %u",error.what(),reader.getFileName(lineInfo).c_str(),lineInfo.firstLine);
}

void HMGFileRun::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read Run head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".RUN") != 0)
        throw hmgExcept("HMGFileRun::Read", ".RUN expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // fullCircuitID

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if (globalNames.fullCircuitNames.contains(token)) {
        data.fullCircuitID = globalNames.fullCircuitNames[token];
        data.isMultigrid = false;
    }
    else if (globalNames.multigridNames.contains(token)) {
        data.fullCircuitID = globalNames.multigridNames[token];
        data.isMultigrid = true;
        data.err = hmgMultigrid::defaultErr;
    }
    else
        throw hmgExcept("HMGFileRun::Read", "unrecognised full circuit name or multigrid name (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

    // analysisType

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    if (     strcmp(token, "DC")        == 0)   data.analysisType = atDC;
    else if (strcmp(token, "TIMESTEP")  == 0)   data.analysisType = atTimeStep;
    else if (strcmp(token, "AC")        == 0)   data.analysisType = atAC;
    else if (strcmp(token, "TIMECONST") == 0) { data.analysisType = atTimeConst; data.iterNumSPD = 5; }
    else
        throw hmgExcept("HMGFileRun::Read", "unrecognised analysis type (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

    bool hasSteps = false;
    uns nTimeValues = 0;
    while (!lineToken.isSepEOL) {
        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (strcmp(token, "INITIAL") == 0) data.isInitial = true;
        else if (strcmp(token, "ITER") == 0) data.iterNumSPD = 1;
        else if (strcmp(token, "ITERS") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            const char* end = token + std::strlen(token);
            const auto parsed = std::from_chars(token, end, data.iterNumSPD);
            if (parsed.ec != std::errc{} || parsed.ptr != end || data.iterNumSPD == 0)
                throw hmgExcept("HMGFileRun::Read",
                    "ITERS must be a positive integer (%s) in %s, line %u: %s",
                    token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "STEPS") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            const char* end = token + std::strlen(token);
            const auto count = std::from_chars(token, end, data.steps);
            if (hasSteps || count.ec != std::errc{} || count.ptr != end || data.steps == 0)
                throw hmgExcept("HMGFileRun::Read", "STEPS must occur once and be a positive integer (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            hasSteps = true;
        }
        else if (strcmp(token, "PRE") == 0) data.isPre = true;
        else if (strcmp(token, "ERR") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (!spiceTextToRvt(token, data.err))
                throw hmgExcept("HMGFileRun::Read", "unrecognised ERR value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "T") == 0) {
            nTimeValues++;
            data.isDT = false;
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (!spiceTextToRvt(token, data.fTauDtT) || !std::isfinite(data.fTauDtT) || data.fTauDtT <= 0)
                throw hmgExcept("HMGFileRun::Read", "unrecognised T value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "DT") == 0) {
            nTimeValues++;
            data.isDT = true;
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (!spiceTextToRvt(token, data.fTauDtT) || !std::isfinite(data.fTauDtT) || data.fTauDtT <= 0)
                throw hmgExcept("HMGFileRun::Read", "unrecognised DT value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "TAU") == 0) {
            nTimeValues++;
            data.isTau = true;
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (!spiceTextToRvt(token, data.fTauDtT) || !std::isfinite(data.fTauDtT) || data.fTauDtT <= 0)
                throw hmgExcept("HMGFileRun::Read", "unrecognised TAU value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "F") == 0) {
            nTimeValues++;
            data.isTau = false;
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (!spiceTextToRvt(token, data.fTauDtT) || !std::isfinite(data.fTauDtT) || data.fTauDtT <= 0)
                throw hmgExcept("HMGFileRun::Read", "unrecognised F value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "SPD") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (sscanf_s(token, "%u", &data.iterNumSPD) != 1 || data.iterNumSPD == 0)
                throw hmgExcept("HMGFileRun::Read", "unrecognised SPD number (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else
            throw hmgExcept("HMGFileRun::Read", "Unknown RUN specifier (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    }
    if (hasSteps && (data.analysisType != atTimeStep || data.isMultigrid || !data.isDT || nTimeValues != 1))
        throw hmgExcept("HMGFileRun::Read", "STEPS requires TIMESTEP with one positive DT in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
}


//***********************************************************************
void HMGFileSave::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read Run head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".SAVE") != 0)
        throw hmgExcept("HMGFileSave::Read", ".RUN expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // save types and filename

    while (true) {
        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (strcmp(token, "RAW") == 0) isRaw = true;
        else if (strcmp(token, "FIM") == 0)  isSFIM = true;
        else if (strcmp(token, "HXIM") == 0) isHXIM = true;
        else if (strcmp(token, "APPEND") == 0) isAppend = true;
        else if (strcmp(token, "MAXRESULTSPERROW") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (sscanf_s(token, "%u", &maxResultsPerRow) != 1)
                throw hmgExcept("HMGFileSave::Read", "unrecognised MAXRESULTSPERROW number (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else if (strcmp(token, "FILE") == 0) {
            if(!lineToken.getQuotedText())
                throw hmgExcept("HMGFileSave::Read", "cannot find filename in \"\" in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            fileName = token; // token points to lineToken.token
            break;
        }
        else
            throw hmgExcept("HMGFileSave::Read", "unrecognised parameter name (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        if(lineToken.isSepEOL)
            throw hmgExcept("HMGFileSave::Read", "cannot find FILE= in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    }

    // probes

    while (!lineToken.isSepEOL) {
        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (globalNames.probeNames.contains(token))
            probeIDs.push_back(globalNames.probeNames.at(token));
        else
            throw hmgExcept("HMGFileSave::Read", "in a .SAVE FIM line unknown probe: %s, in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    }
    if ((isSFIM || isHXIM) && probeIDs.size() != 1)
        throw hmgExcept("HMGFileSave::Read", "in a .SAVE FIM/HXIM line exactly 1 FIM/HXIM probe must be given, in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
}


//***********************************************************************
void HMGFileSet::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read Set head

    lineToken.init(line);
    char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".SET") != 0)
        throw hmgExcept("HMGFileSet::Read", ".SET expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // B ID

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if (!globalNames.textToDeepInterfaceVarID(token, varID))
        throw hmgExcept("HMGFileSet::Read", "unrecognised B node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    //if (varID.nodeID.type != nvtB && varID.nodeID.type != nvtBG)
    //    throw hmgExcept("HMGFileSet::Read", "not a B node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

    // value

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if (!spiceTextToRvt(token, value))
        throw hmgExcept("HMGFileSet::Read", "unrecognised value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
}


//***********************************************************************
void HMGFileSunredTree::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read SunredTree head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".SUNREDTREE") != 0)
        throw hmgExcept("HMGFileSunredTree::Read", ".SUNREDTREE expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // read tree name

    if (lineToken.isSepEOL || lineToken.isSepOpeningBracket)
        throw hmgExcept("HMGFileSunredTree::Read", "missing .SUNREDTREE name in %s, line %u", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if (!lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
        throw hmgExcept("HMGFileSunredTree::Read", "simple .SUNREDTREE name expected, %s arrived in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    
    fullName = lineToken.getActToken();
    
    if (globalNames.sunredTreeNames.contains(fullName))
        throw hmgExcept("HMGFileSunredTree::Read", ".SUNREDTREE %s redefinition in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    sunredTreeIndex = (uns)globalNames.sunredTreeNames.size();
    globalNames.sunredTreeNames[fullName] = sunredTreeIndex;

    ReadOrReplaceBody(reader, line, lineInfo);
}


//***********************************************************************
void HMGFileSunredTree::Replace(HMGFileSunredTree* parent, ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    isReplacer = true;
    pParent = parent;
    sunredTreeIndex = pParent->sunredTreeIndex;
    fullName = parent->fullName;
    ReadOrReplaceBody(reader, line, lineInfo);
}


//***********************************************************************
void HMGFileSunredTree::ReadOrReplaceBody(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    bool isSunredTreeNotEnded = true;
    LineTokenizer lineToken;
    std::set<CellID> srcCheck, destCheck;

    do {
        if(!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
            throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "incomplete .SUNREDTREE definition, missing .END in %s", reader.getFileName(lineInfo).c_str());
        if (line[0] != '.') {
            lineToken.init(line);
            const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "RED") == 0) {
                CellID dest, src1, src2;

                // read

                if(sscanf(line, "%*s %u %u %u %u %u %u", &dest.level, &dest.index, &src1.level, &src1.index, &src2.level, &src2.index) != 6)
                    throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "wrong RED format, %s arrived in %s, line %u", 
                        line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                
                // error check
                
                if(!srcCheck.insert(src1).second)
                    throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "SUNRED cell reduced more than once (src1): %s in %s, line %u",
                        line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (!srcCheck.insert(src2).second)
                    throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "SUNRED cell reduced more than once (src2): %s in %s, line %u",
                        line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (!destCheck.insert(dest).second)
                    throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "calculation of a SUNRED cell is allowed only once, here the destination cell is repeated: %s in %s, line %u",
                        line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if( dest.level == 0)
                    throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "destination level cannot be 0: %s in %s, line %u",
                        line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

                // store

                if (reductions.size() < dest.level)
                    reductions.resize(dest.level);
                vectorForcedSet(reductions[dest.level - 1], { src1.level, src1.index, src2.level, src2.index, true }, dest.index);
            }
            else
                throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "unknown .SUNREDTREE instruction or missing .END, %s arrived in %s, line %u", 
                    line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        }
        else {
            lineToken.init(line);
            const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, ".END") == 0) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if(strcmp(token, "SUNREDTREE") != 0)
                    throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", ".END SUNREDTREE expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if(fullName != token)
                    throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", ".END SUNREDTREE %s expected, %s arrived in %s, line %u: %s", fullName.c_str(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                for (size_t i = 0; i < reductions.size(); i++)
                    for (size_t j = 0; j < reductions[i].size(); j++)
                        if (!reductions[i][j].isValid)
                            throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "SUNREDTREE %s: undefined destination cell [level = %u, index = %u]", fullName.c_str(), (uns)(i + 1), (uns)j);
                isSunredTreeNotEnded = false;
            }
            else
                throw hmgExcept("HMGFileSunredTree::ReadOrReplaceBody", "unrecognised token (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
    } while (isSunredTreeNotEnded);
}


//***********************************************************************
void HMGFileMultiGrid::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read MultiGrid head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".MULTIGRID") != 0)
        throw hmgExcept("HMGFileMultiGrid::Read", ".MULTIGRID expected, %s found in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // read MultiGrid name

    if (lineToken.isSepEOL || lineToken.isSepOpeningBracket)
        throw hmgExcept("HMGFileMultiGrid::Read", "missing .MULTIGRID name in %s, line %u", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    if (!lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
        throw hmgExcept("HMGFileMultiGrid::Read", "simple .MULTIGRID name expected, %s arrived in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    
    fullName = lineToken.getActToken();
    
    if (globalNames.multigridNames.contains(fullName))
        throw hmgExcept("HMGFileMultiGrid::Read", ".MULTIGRID %s redefinition in %s, line %u", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    multigridIndex = (uns)globalNames.multigridNames.size();
    globalNames.multigridNames[fullName] = multigridIndex;

    ReadOrReplaceBody(reader, line, lineInfo);
}


//***********************************************************************
void HMGFileMultiGrid::Replace(HMGFileMultiGrid* parent, ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    isReplacer = true;
    pParent = parent;
    multigridIndex = pParent->multigridIndex;
    fullName = parent->fullName;
    ReadOrReplaceBody(reader, line, lineInfo);
}


//***********************************************************************
void HMGFileMultiGrid::ReadOrReplaceBody(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    bool isMultigridNotEnded = true;
    LineTokenizer lineToken;

    do {
        if (!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "incomplete .SUNREDTREE definition, missing .END in %s", reader.getFileName(lineInfo).c_str());
        lineToken.init(line);
        char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        uns code = 0;
        if (strcmp(token, ".LEVEL") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            uns lvl = 0;
            if(sscanf_s(token, "%u", &lvl) != 1)
                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".LEVEL number expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            if (lvl > maxRails || lvl == 0)
                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".LEVEL number must be >0 and < %u, %s arrived in %s, line %u: %s", maxRails, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            if (levels.size() < lvl)
                levels.resize(lvl);
            InterfaceFineCoarseConnectionDescription& level = levels[lvl - 1];

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "COARSE") != 0)
                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".LEVEL %u must be followed COARSE=, %s arrived in %s, line %u: %s", lvl, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            try { level.indexCoarseFullCircuit = globalNames.fullCircuitNames.at(token); }
            catch (const std::out_of_range&) {
                throw hmgExcept("HMGFileCreate::Read", "unrecognised full circuit (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            }

            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "FINE") != 0)
                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".LEVEL %u COARSE=<fullcircuit name> must be followed FINE=, %s arrived in %s, line %u: %s", lvl, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            try { level.indexFineFullCircuit = globalNames.fullCircuitNames.at(token); }
            catch (const std::out_of_range&) {
                throw hmgExcept("HMGFileCreate::Read", "unrecognised full circuit (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            }
            HMGFileModelDescription* coarseFullCircuit = globalNames.modelData[globalNames.fullCircuitData[level.indexCoarseFullCircuit]->modelID];
            HMGFileModelDescription* fineFullCircuit = globalNames.modelData[globalNames.fullCircuitData[level.indexFineFullCircuit]->modelID];

            bool isLevelNotEnded = true;
            do {
                if (!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
                    throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "incomplete .LEVEL definition, missing .END in %s", reader.getFileName(lineInfo).c_str());
                lineToken.init(line);
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

                if (strcmpC(token, ".GLOBALRESTRICTION", 1, code) == 0 || strcmpC(token, ".GLOBALPROLONGATION", 2, code) == 0) {
                    if (code == 1)  level.globalNodeRestrictions.emplace_back(InterfaceNodeInstruction());
                    else            level.globalNodeProlongations.emplace_back(InterfaceNodeInstruction());
                    InterfaceNodeInstruction& instr = code == 1 ? level.globalNodeRestrictions.back() : level.globalNodeProlongations.back();
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (!textToSimpleInterfaceNodeID(token, instr.nodeID, globalNames.globalVarNames))
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    if(instr.nodeID.type != nvtN && instr.nodeID.type != nvtB)
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "in .GLOBALRESTRICTION and .GLOBALPROLONGATION only internal node types (N and B) allowed, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    
                    bool isRestrictionProlongationNotEnded = true;
                    do {
                        if (!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
                            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "incomplete .%s definition, missing .END in %s", code == 1 ? "GLOBALRESTRICTION" : "GLOBALPROLONGATION", reader.getFileName(lineInfo).c_str());
                        lineToken.init(line);
                        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

                        if (strcmp(token, "SRC") == 0) {
                            DeepInterfaceNodeID pnid;
                            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                            if (!globalNames.textToDeepInterfaceNodeID(token, code == 1 ? level.indexFineFullCircuit : level.indexCoarseFullCircuit, pnid))
                                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

                            rvt weight;
                            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                            if (!spiceTextToRvt(token, weight))
                                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised weight value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

                            instr.instr.push_back({ pnid.componentID.size() == 0 ? unsMax : (uns)pnid.componentID[0], pnid.nodeID, weight });
                        }
                        else if (strcmp(token, ".END") == 0) {
                            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                            if (strcmp(token, code == 1 ? "GLOBALRESTRICTION" : "GLOBALPROLONGATION") != 0)
                                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END %s expected, %s arrived in %s, line %u: %s", code == 1 ? "GLOBALRESTRICTION" : "GLOBALPROLONGATION", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                            // I'm lazy, I don't check the node name
                            isRestrictionProlongationNotEnded = false;
                        }
                        else
                            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised token (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

                    } while (isRestrictionProlongationNotEnded);
                }
                else if (strcmp(token, ".COMPONENTGROUP") == 0) {
                    level.componentGroups.emplace_back(ComponentGroup());
                    ComponentGroup& cg = level.componentGroups.back();
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (lineToken.isSepEOL && strcmp(token, "COPY") == 0) {
                        cg.isCopy = true;
                    }
                    else {
                        cg.isCopy = false;
                        
                        if (!globalNames.localRestrictionTypeNames.contains(token))
                            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unknown LOCALRESTRICTIONTYPE: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                        cg.localRestrictionIndex = globalNames.localRestrictionTypeNames[token];
                        
                        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                        
                        if (!globalNames.localProlongationTypeNames.contains(token))
                            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unknown LOCALPROLONGATIONTYPE: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                        cg.localProlongationIndex = globalNames.localProlongationTypeNames[token];
                    }

                    bool isComponentGroupNotEnded = true;
                    do {
                        if (!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
                            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "incomplete .COMPONENTGROUP definition, missing .END in %s", reader.getFileName(lineInfo).c_str());
                        lineToken.init(line);
                        token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

                        if (strcmp(token, "FINE") == 0) {
                            while (!lineToken.isSepEOL) {
                                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                if(!fineFullCircuit->instanceListIndex.contains(token))
                                    throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unknown component name: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                
                                cg.fineCells.push_back(fineFullCircuit->instanceListIndex[token]);
                            }
                        }
                        else if (strcmp(token, "COARSE") == 0) {
                            while (!lineToken.isSepEOL) {
                                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                if (!coarseFullCircuit->instanceListIndex.contains(token))
                                    throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unknown component name: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

                                cg.coarseCells.push_back(coarseFullCircuit->instanceListIndex[token]);
                            }
                        }
                        else if (strcmp(token, ".END") == 0) {
                            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                            if (strcmp(token, "COMPONENTGROUP") != 0)
                                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END COMPONENTGROUP expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                            isComponentGroupNotEnded = false;
                        }
                        else
                            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised token (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

                    } while (isComponentGroupNotEnded);
                }
                else if (strcmp(token, ".END") == 0) {
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (strcmp(token, "LEVEL") != 0)
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END LEVEL expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    uns tmp = unsMax;
                    if (sscanf_s(token, "%u", &tmp) != 1 || tmp != lvl)
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END LEVEL %u expected, %s arrived in %s, line %u: %s", lvl, token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    isLevelNotEnded = false;
                }
                else
                    throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised token in .LEVEL group (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            } while (isLevelNotEnded);
        }
        else if (strcmpC(token, ".LOCALRESTRICTIONTYPE", 1, code) == 0 || strcmpC(token, ".LOCALPROLONGATIONTYPE", 2, code) == 0) {
            bool isRestrict = false;
            uns lrtIndex = 0;
            if (code == 1) {
                isRestrict = true;
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (globalNames.localRestrictionTypeNames.contains(token))
                    throw hmgExcept("HMGFileMultiGrid::Read", ".LOCALRESTRICTIONTYPE %s redefinition in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                lrtIndex = (uns)globalNames.localRestrictionTypeNames.size();
                globalNames.localRestrictionTypeNames[token] = lrtIndex;
                localNodeRestrictionTypes.emplace_back(LocalProlongationOrRestrictionInstructions());
            }
            else {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (globalNames.localProlongationTypeNames.contains(token))
                    throw hmgExcept("HMGFileMultiGrid::Read", ".LOCALPROLONGATIONTYPE %s redefinition in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                lrtIndex = (uns)globalNames.localProlongationTypeNames.size();
                globalNames.localProlongationTypeNames[token] = lrtIndex;
                localNodeProlongationTypes.emplace_back(LocalProlongationOrRestrictionInstructions());
            }

            LocalProlongationOrRestrictionInstructions& rest = isRestrict ? localNodeRestrictionTypes.back() : localNodeProlongationTypes.back();
            bool isRestrictionProlongationNotEnded = true;
            LocalProlongationOrRestrictionInstructions::RecursiveInstruction recursive;
            bool isDeep = false;
            do {
                if (!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
                    throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "incomplete .%s definition, missing .END in %s", isRestrict ? "LOCALRESTRICTIONTYPE" : "LOCALPROLONGATIONTYPE", reader.getFileName(lineInfo).c_str());
                lineToken.init(line);
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

                bool isToPush = false;
                bool isDestNode = false;
                bool isSrcDest = false;
                if (strcmp(token, ".DESTNODE") == 0) {
                    isToPush = recursive.nodeID.nodeID.type != cdntNone;
                    isDestNode = true;
                }
                else if (strcmpC(token, "SRC", 1, code) == 0 || strcmpC(token, "DEST", 2, code) == 0) {
                    recursive.instr.emplace_back(LocalProlongationOrRestrictionInstructions::OneRecursiveInstruction());
                    recursive.instr.back().isDestLevel = code == 2;
                    isSrcDest = true;
                }
                else if (strcmp(token, ".END") == 0) {
                    isToPush = recursive.nodeID.nodeID.type != cdntNone;
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (strcmp(token, isRestrict ? "LOCALRESTRICTIONTYPE" : "LOCALPROLONGATIONTYPE") != 0)
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END %s expected, %s arrived in %s, line %u: %s", isRestrict ? "LOCALRESTRICTIONTYPE" : "LOCALPROLONGATIONTYPE", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if(isRestrict && globalNames.localRestrictionTypeNames[token] != lrtIndex)
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END LOCALRESTRICTIONTYPE: incorrect identifier in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    if (!isRestrict && globalNames.localProlongationTypeNames[token] != lrtIndex)
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END LOCALPROLONGATIONTYPE: incorrect identifier in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    isRestrictionProlongationNotEnded = false;
                }
                else
                    throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised token (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

                if (isToPush) {
                    if (isDeep) {
                        rest.deepDestComponentNodes.push_back(std::move(recursive));
                    }
                    else {
                        rest.destComponentsNodes.emplace_back(LocalProlongationOrRestrictionInstructions::LocalNodeInstruction());
                        auto& dest = rest.destComponentsNodes.back();
                        dest.destIndex = recursive.nodeID.componentID[0];
                        dest.nodeID = recursive.nodeID.nodeID;
                        for (const auto& instr : recursive.instr) {
                            dest.instr.push_back({ instr.isDestLevel, instr.nodeID.componentID[0], instr.nodeID.nodeID, instr.weight });
                        }
                    }
                }
                if (isDestNode) {
                    recursive = LocalProlongationOrRestrictionInstructions::RecursiveInstruction();
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (!globalNames.textRawToDeepCDNodeID(token, recursive.nodeID))
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    isDeep = recursive.nodeID.componentID.size() > 1;
                }
                if (isSrcDest) {
                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (!globalNames.textRawToDeepCDNodeID(token, recursive.instr.back().nodeID))
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised node (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                    isDeep = isDeep || recursive.instr.back().nodeID.componentID.size() > 1;

                    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                    if (!spiceTextToRvt(token, recursive.instr.back().weight))
                        throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised value (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }

            } while (isRestrictionProlongationNotEnded);
        }
        else if (strcmp(token, ".END") == 0) {
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, "MULTIGRID") != 0)
                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END MULTIGRID expected, %s arrived in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (fullName != token)
                throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", ".END MULTIGRID %s expected, %s arrived in %s, line %u: %s", fullName.c_str(), token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            for (size_t i = 0; i < levels.size(); i++)
                if (levels[i].indexFineFullCircuit == unsMax)
                    throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "MULTIGRID %s: undefined level [level = %u]", fullName.c_str(), (uns)(i + 1));
            isMultigridNotEnded = false;
        }
        else
            throw hmgExcept("HMGFileMultiGrid::ReadOrReplaceBody", "unrecognised token (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    } while (isMultigridNotEnded);
}


//***********************************************************************
void HMGFileFunction::ReadParams(FunctionDescription& dest, uns nPar, LineTokenizer& lineToken, ReadALine& reader, char* line, LineInfo& lineInfo, bool isNoRetValue) {
//***********************************************************************
    if (nPar == 0 || isNoRetValue) { // if no param, 1 param is set as RET
        ParameterIdentifier id;
        id.parType = ptParam;
        id.parIndex = 0;
        dest.parameters.push_back(id);
    }
    for (uns i = 0; i < nPar; i++) {
        char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        ParameterIdentifier id;
        if (token[0] == '+' || token[0] == '-' || token[0] == '.' || isdigit(token[0])) {
            rvt constant = rvt0;
            if (!spiceTextToRvt(token, constant))
                throw hmgExcept("HMGFileFunction::ReadParams", "value is not a number: %s in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            id.parType = ptLocalVar;
            if (constants.contains(constant)) {
                id.parIndex = constants[constant];
            }
            else {
                constants[constant] = nVars;
                id.parIndex = nVars;
                nVars++;
            }
        }
        else if (token[0] == 'R' && token[1] == 'E' && token[2] == 'T') { // ! indexField[0] = ret
            id.parType = ptParam;
            id.parIndex = 0;
        }
        else if (token[0] == 'F' && token[1] == 'R' && token[2] == 'E' && token[3] == 'T') { // ! indexField[0] = ret
            id.parType = ptPrev;
            id.parIndex = 0;
        }
        else {
            if (token[0] == 'P')
                id.parType = ptParam;
            else if (token[0] == 'V')
                id.parType = ptLocalVar;
            else if (token[0] == 'F')
                id.parType = ptPrev;
            else
                throw hmgExcept("HMGFileFunction::ReadParams", "unknown parameter type, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            
            if (sscanf_s(token + 1, "%u", &id.parIndex) != 1)
                throw hmgExcept("HMGFileFunction::ReadParams", "not a number, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            
            if (id.parType == ptParam && id.parIndex >= nParams)
                throw hmgExcept("HMGFileFunction::ReadParams", "parameter index >= number of parameters in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            if (id.parType == ptLocalVar && id.parIndex >= nVars)
                throw hmgExcept("HMGFileFunction::ReadParams", "variable index >= number of variables in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

            // ! indexField[0] = ret, indexField[1] = work field starts, indexField[2...nParam+2-1] = params !

            if (id.parType == ptParam || id.parType == ptPrev)
                id.parIndex += 2;
        }
        dest.parameters.push_back(id);
    }
}


//***********************************************************************
void HMGFileFunction::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    LineTokenizer lineToken;

    // read function head

    lineToken.init(line);
    const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    // check line

    if (strcmp(token, ".FUNCTION") != 0)
        throw hmgExcept("HMGFileFunction::Read", ".FUNCTION expected, %s found in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);

    // read model name

    token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);

    if (globalNames.functionNames.contains(token))
        throw hmgExcept("HMGFileFunction::Read", ".FUNCTION %s redefinition in %s, line %u: %s", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    functionIndex = (uns)globalNames.functionNames.size();
    globalNames.functionNames[token] = functionIndex;
    vectorForcedSet(globalNames.functionData, this, functionIndex);

    // read variable and parameter numbers

    if (!lineToken.isSepEOL && !lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
        throw hmgExcept("HMGFileFunction::Read", "P/V=number expected, %s arrived in %s, line %u: %s", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
    while (!lineToken.isSepEOL) {
        if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "P", nParams));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "V", nVars));
        else if (readNodeOrParNumber(line, lineToken, reader, lineInfo, "CT", nComponentParams));
        else
            throw hmgExcept("HMGFileFunction::Read", "unknown node/parameter type, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        if (!lineToken.isSepEOL && !lineToken.getNextTokenSimple(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine))
            throw hmgExcept("HMGFileFunction::Read", "simple node name expected, %s arrived (%s) in %s, line %u", lineToken.getActToken(), line, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
    }

    // read function lines

    declaredVars = nVars;
    bool isFunctionNotEnded = true;
    uns labelnum = 0;
    char labelstring[100];

    do {
        if (!reader.getLine(line, MAX_LINE_LENGHT, lineInfo))
            throw hmgExcept("HMGFileFunction::Read", "incomplete .FUNCTION definition, missing .END in %s", reader.getFileName(lineInfo).c_str());
        
        lineToken.init(line);
        char* btoken = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
        
        if (strcmp(btoken, ".END") == 0) {
            btoken = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(btoken, "FUNCTION") != 0)
                throw hmgExcept("HMGFileFunction::Read", ".END FUNCTION expected, %s arrived in %s, line %u: %s", btoken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            btoken = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (!globalNames.functionNames.contains(btoken))
                throw hmgExcept("HMGFileFunction::Read", "END .FUNCTION %s: unknown function name in %s, line %u: %s", lineToken.getActToken(), reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            if (globalNames.functionNames[btoken] != functionIndex)
                throw hmgExcept("HMGFileFunction::Read", ".END FUNCTION %s: wrong function name in %s, line %u: %s", btoken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
            isFunctionNotEnded = false;
        }
        else {

            // label

            sprintf(labelstring, "@label%u", labelnum);

            if (btoken[strlen(btoken) - 1] == ':') {
                if (labels.contains(btoken))
                    throw hmgExcept("HMGFileFunction::Read", "%s label redefinition in %s, line %u: %s", btoken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                labels[btoken] = (uns)labels.size();
                btoken = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            }
            else {
                labels[labelstring] = (uns)labels.size();
                labelnum++;
            }
            
            // called function

            instructions.emplace_back(FunctionDescription());
            FunctionDescription& func = instructions.back();
            if (btoken[0] == '_') { // built in function
                func.type = identifyFileFunctionType(btoken);
                if (func.type == biftInvalid || func.type == bift_WAVE)
                    throw hmgExcept("HMGFileFunction::Read", "unknown built in function: %s in %s, line %u: %s", btoken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                switch (func.type) {
                    case bift_CONST:    ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;
                    case bift_C_PI:     ReadParams(func, 1, lineToken, reader, line, lineInfo, false); break;
                    case bift_PRINT:
                    case bift_PRINTLN:  ReadParams(func, 1, lineToken, reader, line, lineInfo, true); break;
                    case bift_NOP:      ReadParams(func, 0, lineToken, reader, line, lineInfo, true); break;
                    case bift_C_2PI:
                    case bift_C_PI2:
                    case bift_C_E:
                    case bift_C_T0:
                    case bift_C_K:
                    case bift_C_Q:
                    case bift_C_CI:     ReadParams(func, 1, lineToken, reader, line, lineInfo, false); break;

                    case bift_ADD:
                    case bift_SUB:
                    case bift_MUL:
                    case bift_DIV:
                    case bift_IDIV:
                    case bift_MOD:      ReadParams(func, 3, lineToken, reader, line, lineInfo, false); break;
                    case bift_TRUNC:
                    case bift_ROUND:
                    case bift_CEIL:
                    case bift_FLOOR:    ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_ADDC:
                    case bift_SUBC:
                    case bift_MULC:
                    case bift_DIVC:
                    case bift_IDIVC:
                    case bift_MODC:     ReadParams(func, 2, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;
                    case bift_CADD:
                    case bift_CSUB:
                    case bift_CMUL:
                    case bift_CDIV:                    
                    case bift_CIDIV:
                    case bift_CMOD:     ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        break;
                    case bift_NEG:
                    case bift_INV:
                    case bift_SQRT:     ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_POW:      ReadParams(func, 3, lineToken, reader, line, lineInfo, false); break;
                    case bift_POWC:     ReadParams(func, 2, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;
                    case bift_CPOW:     ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        break;
                    case bift_SIGN:
                    case bift_EXP:
                    case bift_NEXP:
                    case bift_IEXP:
                    case bift_INEXP:
                    case bift_LN:       ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_LOG:      ReadParams(func, 2, lineToken, reader, line, lineInfo, false);
                                        if (lineToken.isSepEOL) func.type = bift_LN;
                                        else ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        break;
                    case bift_CLOG:     ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        break;

                    case bift_ABS:
                    case bift_ASIN:
                    case bift_ACOS:
                    case bift_ATAN:
                    case bift_ASINH:
                    case bift_ACOSH:
                    case bift_ATANH:
                    case bift_SIN:
                    case bift_COS:
                    case bift_TAN:
                    case bift_SINH:
                    case bift_COSH:
                    case bift_TANH:     ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_RATIO:    ReadParams(func, 4, lineToken, reader, line, lineInfo, false); break;

                    case bift_PWL: {
                            ReadParams(func, 2, lineToken, reader, line, lineInfo, false);
                            rvt x, y;
                            while (!lineToken.isSepEOL) {
                                btoken = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                if (!spiceTextToRvt(btoken, x))
                                    throw hmgExcept("HMGFileFunction::Read", "x value not a number: %s in %s, line %u: %s", btoken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                if(lineToken.isSepEOL)
                                    throw hmgExcept("HMGFileFunction::Read", "unexpected end of line: y value is missing in %s, line %u: %s", reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                btoken = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                                if (!spiceTextToRvt(btoken, y))
                                    throw hmgExcept("HMGFileFunction::Read", "y value not a number: %s in %s, line %u: %s", btoken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                                func.values.push_back(x);
                                func.values.push_back(y);
                            }
                        }
                        break;
                    case bift_DERIV:    ReadParams(func, 4, lineToken, reader, line, lineInfo, false); break;
                    case bift_DERIVC:   ReadParams(func, 3, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;
                    case bift_VLENGTH2: ReadParams(func, 3, lineToken, reader, line, lineInfo, false); break;
                    case bift_VLENGTH3: ReadParams(func, 4, lineToken, reader, line, lineInfo, false); break;
                    case bift_DISTANCE2:ReadParams(func, 5, lineToken, reader, line, lineInfo, false); break;
                    case bift_DISTANCE3:ReadParams(func, 7, lineToken, reader, line, lineInfo, false); break;

                    case bift_GT:
                    case bift_ST:
                    case bift_GE:
                    case bift_SE:
                    case bift_EQ:
                    case bift_NEQ:      ReadParams(func, 3, lineToken, reader, line, lineInfo, false); break;

                    case bift_GT0:
                    case bift_ST0:
                    case bift_GE0:
                    case bift_SE0:
                    case bift_EQ0:
                    case bift_NEQ0:     ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_AND:
                    case bift_OR:       ReadParams(func, 3, lineToken, reader, line, lineInfo, false); break;

                    case bift_NOT:      ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_JMP:      ReadLabel(func, lineToken, reader, lineInfo);
                                        ReadParams(func, 0, lineToken, reader, line, lineInfo, true);
                                        break;
                    case bift_JGT:
                    case bift_JST:
                    case bift_JGE:
                    case bift_JSE:
                    case bift_JEQ:
                    case bift_JNEQ:     ReadLabel(func, lineToken, reader, lineInfo);
                                        ReadParams(func, 2, lineToken, reader, line, lineInfo, true); 
                                        break;

                    case bift_JGT0:
                    case bift_JST0:
                    case bift_JGE0:
                    case bift_JSE0:
                    case bift_JEQ0:
                    case bift_JNEQ0:    ReadLabel(func, lineToken, reader, lineInfo);
                                        ReadParams(func, 1, lineToken, reader, line, lineInfo, true);
                                        break;

                    case bift_CPY:      ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_CGT:
                    case bift_CST:
                    case bift_CGE:
                    case bift_CSE:
                    case bift_CEQ:
                    case bift_CNEQ:     ReadParams(func, 4, lineToken, reader, line, lineInfo, false); break;

                    case bift_CGT0:
                    case bift_CST0:
                    case bift_CGE0:
                    case bift_CSE0:
                    case bift_CEQ0:
                    case bift_CNEQ0:    ReadParams(func, 3, lineToken, reader, line, lineInfo, false); break;

                    case bift_TGT:
                    case bift_TST:
                    case bift_TGE:
                    case bift_TSE:
                    case bift_TEQ:
                    case bift_TNEQ:     ReadParams(func, 5, lineToken, reader, line, lineInfo, false); break;

                    case bift_TGT0:
                    case bift_TST0:
                    case bift_TGE0:
                    case bift_TSE0:
                    case bift_TEQ0:
                    case bift_TNEQ0:    ReadParams(func, 4, lineToken, reader, line, lineInfo, false); break;

                    case bift_CGTC:
                    case bift_CSTC:
                    case bift_CGEC:
                    case bift_CSEC:
                    case bift_CEQC:
                    case bift_CNEQC:    ReadParams(func, 3, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;
                    case bift_CGT0C:
                    case bift_CST0C:
                    case bift_CGE0C:
                    case bift_CSE0C:
                    case bift_CEQ0C:
                    case bift_CNEQ0C:   ReadParams(func, 2, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;

                    case bift_JMPR:     ReadParams(func, 0, lineToken, reader, line, lineInfo, true); 
                                        break;
                    case bift_JGTR:
                    case bift_JSTR:
                    case bift_JGER:
                    case bift_JSER:
                    case bift_JEQR:
                    case bift_JNEQR:    ReadParams(func, 2, lineToken, reader, line, lineInfo, true);
                                        break;
                    case bift_JGT0R:
                    case bift_JST0R:
                    case bift_JGE0R:
                    case bift_JSE0R:
                    case bift_JEQ0R:
                    case bift_JNEQ0R:   ReadParams(func, 2, lineToken, reader, line, lineInfo, true);
                                        break;

                    case bift_CGTR:
                    case bift_CSTR:
                    case bift_CGER:
                    case bift_CSER:
                    case bift_CEQR:
                    case bift_CNEQR:    ReadParams(func, 4, lineToken, reader, line, lineInfo, false); break;

                    case bift_CGT0R:
                    case bift_CST0R:
                    case bift_CGE0R:
                    case bift_CSE0R:
                    case bift_CEQ0R:
                    case bift_CNEQ0R:   ReadParams(func, 3, lineToken, reader, line, lineInfo, false); break;

                    case bift_TGTR:
                    case bift_TSTR:
                    case bift_TGER:
                    case bift_TSER:
                    case bift_TEQR:
                    case bift_TNEQR:    ReadParams(func, 5, lineToken, reader, line, lineInfo, false); break;

                    case bift_TGT0R:
                    case bift_TST0R:
                    case bift_TGE0R:
                    case bift_TSE0R:
                    case bift_TEQ0R:
                    case bift_TNEQ0R:   ReadParams(func, 4, lineToken, reader, line, lineInfo, false); break;

                    case bift_CGTCR:
                    case bift_CSTCR:
                    case bift_CGECR:
                    case bift_CSECR:
                    case bift_CEQCR:
                    case bift_CNEQCR:   ReadParams(func, 3, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;
                    case bift_CGT0CR:
                    case bift_CST0CR:
                    case bift_CGE0CR:
                    case bift_CSE0CR:
                    case bift_CEQ0CR:
                    case bift_CNEQ0CR:  ReadParams(func, 2, lineToken, reader, line, lineInfo, false);
                                        ReadValue(func, lineToken, reader, line, lineInfo);
                                        break;

                    case bift_UNIT:     ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;
                    case bift_UNITT:    ReadParams(func, 1, lineToken, reader, line, lineInfo, false); break;
                    case bift_URAMP:    ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_TIME:
                    case bift_DT:
                    case bift_FREQ:     ReadParams(func, 1, lineToken, reader, line, lineInfo, false); break;

                    case bift_RAIL:     ReadParams(func, 2, lineToken, reader, line, lineInfo, false); break;

                    case bift_LOAD:
                    case bift_LOADD:
                    case bift_LOADI:
                    case bift_LOADSTS:  ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        ReadNodeVariable(func, lineToken, reader, line, lineInfo, true);
                                        break;
                    case bift_STORE:
                    case bift_STORED:
                    case bift_INCD:
                    case bift_STORESTS: ReadNodeVariable(func, lineToken, reader, line, lineInfo, true);
                                        ReadParams(func, 1, lineToken, reader, line, lineInfo, true);
                                        break;
                    case bift_ILOAD:
                    case bift_ILOADD:
                    case bift_ILOADI:
                    case bift_ILOADSTS: ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        ReadNodeVariable(func, lineToken, reader, line, lineInfo, false);
                                        ReadParams(func, 1, lineToken, reader, line, lineInfo, false);
                                        break;
                    case bift_ISTORE:
                    case bift_ISTORED:
                    case bift_IINCD:
                    case bift_ISTORESTS:ReadNodeVariable(func, lineToken, reader, line, lineInfo, false);
                                        ReadParams(func, 2, lineToken, reader, line, lineInfo, true);
                                        break;
                    case bift_HYS_1:    ReadParams(func, 5, lineToken, reader, line, lineInfo, false); break;

                    default:
                        throw hmgExcept("HMGFileFunction::Read", "unknown built in function type ID (%u) in %s, line %u: %s", func.type, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                }
            }
            else { // custom function
                
                if (!globalNames.functionNames.contains(btoken))
                    throw hmgExcept("HMGFileFunction::Read", "unknown function name %s in %s, line %u: %s", btoken, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
                
                func.type = biftCustom;
                func.customIndex = globalNames.functionNames[btoken];

                HMGFileFunction* f = globalNames.functionData[func.customIndex];
                cuns nCompPar = f->nComponentParams;
                cuns nPar = f->nParams;

                ReadComponentParams(func, nCompPar, lineToken, reader, line, lineInfo);
                // Custom calls include an explicit result before their input parameters.
                ReadParams(func, nPar + 1, lineToken, reader, line, lineInfo, false);
            }
        }
    } while (isFunctionNotEnded);

    // inserting the consts az constant instructions at the begein of the function

    if (constants.size() != 0) {
        std::vector<FunctionDescription> copyInstr;
        for (const auto& [key, value] : constants) {
            copyInstr.emplace_back(FunctionDescription());
            FunctionDescription& func = copyInstr.back();
            func.type = bift_CONST;
            ParameterIdentifier id;
            id.parType = ptLocalVar;
            id.parIndex = value;
            func.parameters.push_back(id);
            func.value = key;
        }
        copyInstr.insert(
            copyInstr.end(),
            std::make_move_iterator(instructions.begin()),
            std::make_move_iterator(instructions.end())
        );
        instructions.clear();
        instructions.swap(copyInstr);
    }

    // jump labels to ID

    for (uns i = 0; i < instructions.size(); i++) {
        FunctionDescription& func = instructions[i];
        if (func.labelXID == unsMax) {
            if (!labels.contains(func.labelName))
                throw hmgExcept("HMGFileFunction::Read", "%s jump label missing in %s function", func.labelName.c_str(), token); // token contains the function name
            func.labelXID = labels[func.labelName] + (uns)constants.size(); // if there are inserted constant intructions, the labels are shifted
        }
    }
}


//***********************************************************************
void HMGFileGlobalDescription::Read(ReadALine& reader, char* line, LineInfo& lineInfo) {
//***********************************************************************
    bool isStop = false;
    LineTokenizer lineToken;

    while(!isStop && reader.getLine(line, MAX_LINE_LENGHT, lineInfo)) {

        if (line[0] == '.') {
            lineToken.init(line);
            const char* token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            if (strcmp(token, ".MODEL") == 0) {
                HMGFileModelDescription* pModel = new HMGFileModelDescription;
                itemList.push_back(pModel);
                pModel->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".PROBE") == 0) {
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                if (globalNames.probeNames.contains(token)) {
                    globalNames.probeData[globalNames.probeNames[token]]->Read(reader, line, lineInfo, true);
                }
                else {
                    HMGFileProbe* pCreate = new HMGFileProbe;
                    itemList.push_back(pCreate);
                    pCreate->Read(reader, line, lineInfo, false);
                }
            }
            else if (strcmp(token, ".SUNREDTREE") == 0) {
                HMGFileSunredTree* pSunredTree = new HMGFileSunredTree;
                itemList.push_back(pSunredTree);
                pSunredTree->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".MULTIGRID") == 0) {
                HMGFileMultiGrid* pMultiGrid = new HMGFileMultiGrid;
                itemList.push_back(pMultiGrid);
                pMultiGrid->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".RAILS") == 0) {
                HMGFileRails* pRails = new HMGFileRails;
                itemList.push_back(pRails);
                pRails->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".FUNCTION") == 0) {
                HMGFileFunction* pFunction = new HMGFileFunction;
                itemList.push_back(pFunction);
                pFunction->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".BATCHCONTROLLER") == 0) {
                auto* batch=new HMGFileBatchController;itemList.push_back(batch);batch->Read(reader,line,lineInfo);
            }
            else if (strcmp(token, ".CREATE") == 0) {
                HMGFileCreate* pCreate = new HMGFileCreate;
                itemList.push_back(pCreate);
                pCreate->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".RUN") == 0) {
                HMGFileRun* pRun = new HMGFileRun;
                itemList.push_back(pRun);
                pRun->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".SAVE") == 0) {
                HMGFileSave* pSave = new HMGFileSave;
                itemList.push_back(pSave);
                pSave->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".SET") == 0) {
                HMGFileSet* pSet = new HMGFileSet;
                itemList.push_back(pSet);
                pSet->Read(reader, line, lineInfo);
            }
            else if (strcmp(token, ".END") == 0) {
                isStop = true;
            }
/*///            else if (strcmp(token, ".REPLACE") == 0) {
                // az eredeti komponens NameToIndex-eit használja, így akárhány replace után is ugyanarra a névre ugyanazt az indexet adja, 
                // de amúgy üresen indul
                token = lineToken.getNextToken(reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
                while (*token == '@')token++;
                while (*token == ':')token++;
                // subcktNames, controllerNames, componentTemplateNames, modelNames
                unsigned index;
                if ((index = globalNames.subcktNames.find(token)) != 0) {
                    SpiceSubcktDescription* psubckt = new SpiceSubcktDescription;
                    itemList.push_back(psubckt);
                    psubckt->Replace(globalNames.subcktData[index], reader, line, lineInfo);
                    //vectorForcedSet(globalNames.subcktData, psubckt, psubckt->subcktIndex); // a tényleges csere majd a szimulációnál lesz
                }
                else if ((index = globalNames.controllerNames.find(token)) != 0) {
                    SpiceControllerDescription* pController = new SpiceControllerDescription;
                    itemList.push_back(pController);
                    pController->Replace(globalNames.controllerData[index], reader, line, lineInfo);
                    //vectorForcedSet(globalNames.controllerData, pController, pController->controllerIndex);
                }
                else if ((index = globalNames.componentTemplateNames.find(token)) != 0) {
                    SpiceComponentTemplateLine* pCompTemp = new SpiceComponentTemplateLine;
                    itemList.push_back(pCompTemp);
                    pCompTemp->Replace(globalNames.componentTemplateData[index], reader, line, lineInfo, fullName);
                    //vectorForcedSet(globalNames.componentTemplateData, pCompTemp, pCompTemp->componentTemplateIndex);
                }
                else if ((index = globalNames.modelNames.find(token)) != 0) {
                    TODO("HMGFileGlobalDescription::Read: .REPLACE .MODEL");
                }
                else
                    throw hmgExcept("HMGFileGlobalDescription::Read", "unrecognised .REPLACE name (%s) arrived in %s, line %u", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine);
            }
*///            
            else
                throw hmgExcept("HMGFileGlobalDescription::Read", "unrecognised token (%s) in %s, line %u: %s", token, reader.getFileName(lineInfo).c_str(), lineInfo.firstLine, line);
        }
        else
            throw("HMGFileGlobalDescription::Read", "this line type is not supported yet in Hex Open: %s", line);
    }
}


}
