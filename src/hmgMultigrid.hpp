//***********************************************************************
// HexMG Multigrid Engine
// Creation date:  2023. 04. 12.
// Creator:        Pohl László
//***********************************************************************


//***********************************************************************
#ifndef HMG_MULTIGRID_HEADER
#define	HMG_MULTIGRID_HEADER
//***********************************************************************


//***********************************************************************
#include "hmgCommon.h"
#include "hmgMatrix.hpp"
//***********************************************************************


//***********************************************************************
namespace nsHMG {
//***********************************************************************


//***********************************************************************
struct hmgMultigrid {
//***********************************************************************
    static constexpr rvt defaultErr = 1.e-9;
    uns nVcycles = 100; // Maximum on the finest grid; 0 is prolongation only for internal tests.
    uns nPreSmoothings = 2;
    uns nPostSmoothings = 2;
    rvt damping = 0.77;

    std::vector<LocalProlongationOrRestrictionInstructions> localNodeRestrictionTypes;
    std::vector<LocalProlongationOrRestrictionInstructions> localNodeProlongationTypes;
    std::vector<FineCoarseConnectionDescription> levels; // 0 is the coarsest multigrid level, sunred level is not included because these are the destination levels

    //***********************************************************************
    void solveDC(rvt err = defaultErr, uns requestedCycles = 0, uns maxCycles = 0);
    //***********************************************************************
};


}

#endif