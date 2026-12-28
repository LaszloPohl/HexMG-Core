// Check the full component residual. No use of the derivative implementation
// to construct the expected result, including in the smoother diagonal.
#include "hmgHMGFileReader.h"
#include "hmgInstructionQueue.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    using namespace nsHMG;
    try {
        Rails::resize(1);
        Rails::reset();
        if (argc != 2)
            throw std::runtime_error("Specify a fresh fixture directory");
        const auto root = std::filesystem::absolute(argv[1]);
        if (!std::filesystem::create_directories(root))
            throw std::runtime_error("Fresh directory required");
        const auto path = root / "input.hmg";
        std::ofstream(path) << R"(HEXMG 1.0
.FUNCTION LAW P=6 V=2
_SUB V0 P1 P0
_MULC V1 P2 .07
_ADDC V1 V1 1.5
_MUL RET V1 V0
_MUL V0 P3 P4
_MULC V0 V0 .23
_ADD RET RET V0
_SUB RET RET P5
.END FUNCTION LAW
.FUNCTION EQUAL P=3 V=1
_SUB V0 P0 P2
_ABS RET V0
_ADD RET RET P1
.END FUNCTION EQUAL
.MODEL M SUBCIRCUIT N=6
A FCI Y=1 F=LAW(X0 X1 X0 Y0 Y0 X0.STEPSTART) N0 N1 N2 .1
B FCIM Y=1 F=LAW(X0 X1 X0 Y0 Y0 X0.STEPSTART) N0 N1 N2 N3 .1
C FCID Y=1 F=LAW(X0 X1 X0 Y0 Y0 X0.STEPSTART) N0 N1 N2 N3 N4 .3 .1
D FCIMD Y=1 F=LAW(X0 X1 X0 Y0 Y0 X0.STEPSTART) N0 N1 N2 N3 N4 N5 .3 .1
E FCI Y=1 F=LAW(X0 X1 X0 Y0 Y0 X0) N0 N1 N1 .1
F FCIM Y=1 F=LAW(X0 X1 X0 Y0 Y0 X1) N0 N1 N2 N0 .1
G FCID Y=1 F=LAW(X0 X1 X0 Y0 Y0 X2) N0 N1 N2 N2 N1 .3 .1
H FCIMD Y=1 F=LAW(X0 X1 X0 Y0 Y0 X4) N0 N1 N2 N3 N3 N3 .3 .1
I FCI F=EQUAL(X0 X1 X0) N0 N1 .1
.END MODEL M
.CREATE C M GND=R0
.END
)";
        HgmFunctionStorage::getInstance();
        HmgFileReader reader;
        reader.ReadFile(path.generic_string());
        InstructionStream stream;
        reader.convertToInstructionStream(stream);
        reader.clear();
        InstructionQueue queue;
        queue.addInstructionStream(stream);
        InstructionQueue::waitToFinish(queue);
        auto& circuit = *CircuitStorage::getInstance().fullCircuitInstances[0].component;
        unsigned checks = 0, failures = 0, diagonalFailures = 0;
        for (uns item = 0; item < 9; ++item) {
            auto* part = const_cast<ComponentBase*>(circuit.getContainedComponent(item));
            const uns rows = 2 + item % 4;
            const uns cols = rows + (item == 8 ? 0 : 1);
            for (const rvt v : { rvt(-.7), rvt(.2), rvt(1.1) }) {
                const std::array<rvt,6> state{v, .24, .38, 1.2, -.4, 2.};
                std::vector<NodeVariable*> nodes;
                for (uns x = 0; x < cols; ++x) {
                    auto* node = part->getNode(x);
                    if (std::find(nodes.begin(), nodes.end(), node) != nodes.end())
                        continue;
                    node->extend();
                    node->setValueDC(state[x]);
                    nodes.push_back(node);
                }
                const auto stamp = [&]() {
                    for (auto* node : nodes)
                        node->deleteDDC();
                    part->calculateValueDC();
                    part->calculateCurrent(true);
                    std::vector<rvt> residual;
                    for (auto* node : nodes)
                        residual.push_back(node->getDDC());
                    return residual;
                };
                for (auto* column : nodes) {
                    const rvt u = column->getValueDC();
                    const rvt h = 1.e-5;
                    column->setValueDC(u + h);
                    const auto plus = stamp();
                    column->setValueDC(u - h);
                    const auto minus = stamp();
                    column->setValueDC(u);
                    const auto restored = stamp();
                    for (auto* node : nodes)
                        node->deleteYiiDC();
                    part->calculateYiiDC();
                    for (uns j = 0; j < nodes.size(); ++j) {
                        auto* row = nodes[j];
                        const rvt expected = -(plus[j] - minus[j]) / (2 * h);
                        const auto check = [&](cplx actual, const char* name, bool diagonal) {
                            ++checks;
                            if (!std::isfinite(std::abs(actual)) ||
                                std::abs(actual - expected) > 4.e-6 * std::max(rvt1, std::abs(expected))) {
                                if (failures < 12)
                                    std::cerr << name << " element " << item << " row " << j << ' '
                                              << actual << " expected " << expected << '\n';
                                ++failures;
                                if (diagonal)
                                    ++diagonalFailures;
                            }
                        };
                        rvt dc = rvt0;
                        cplx ac = cplx0;
                        for (uns y = 0; y < rows; ++y)
                            if (part->getNode(y) == row)
                                for (uns x = 0; x < cols; ++x)
                                    if (part->getNode(x) == column) {
                                        dc += part->getYDC(y, x);
                                        ac += part->getYAC(y, x);
                                    }
                        check(dc, "DC", false);
                        check(ac, "AC", false);
                        if (row == column)
                            check(row->getYiiDC(), "Yii", true);
                    }
                    if (restored != stamp())
                        throw std::runtime_error("Current changed during derivative evaluation");
                }
            }
        }
        std::cout << checks << " tests, " << failures << " failures, including "
                  << diagonalFailures << " DC relaxation diagonal failures\n";
        return failures ? 1 : 0;
    }
    catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 2;
    }
    catch (...) {
        std::cerr << "Unexpected HexMG error\n";
        return 2;
    }
}
