#ifndef ORTOOLS_SOLVER_H
#define ORTOOLS_SOLVER_H

#include "solver.h" // Include the abstract base class
#include <string>
#include <vector>

// No need to include heavy OR-Tools headers here

namespace scheduling {

class OrToolsSolver : public Solver {
public:
    // Constructor: Pass instance data to base
    explicit OrToolsSolver(InstanceData data);

    // Override the pure virtual solve method
    Solution solve(double time_limit_seconds) override;

    // No private members needed if everything is done in solve()
};

} // namespace scheduling
#endif // ORTOOLS_SOLVER_H

    