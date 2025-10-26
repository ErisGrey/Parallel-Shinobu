      
#ifndef CPOPTIMIZER_SOLVER_H
#define CPOPTIMIZER_SOLVER_H

#include "solver.h"   // Base class
#include <ilcp/cp.h>   // CP Optimizer headers
#include <vector>
#include <string>

namespace scheduling {

class CPOptimizerSolver : public Solver {
public:
    explicit CPOptimizerSolver(InstanceData data);
    Solution solve(double time_limit_seconds) override;

private:
    IloEnv env_; // Keep env_ for resource management
    std::vector<std::string> job_names_str_;
    std::vector<std::string> machine_names_str_;
};

} // namespace scheduling
#endif // CPOPTIMIZER_SOLVER_H

    