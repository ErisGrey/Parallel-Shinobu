#ifndef HYBRID_MILP_SOLVER_H
#define HYBRID_MILP_SOLVER_H

#include "solver.h"
#include <ilcplex/ilocplex.h>
#include <string>
#include <vector>

namespace scheduling
{

    class HybridMILPSolver : public Solver
    {
    public:
        explicit HybridMILPSolver(InstanceData data);
        Solution solve(double time_limit_seconds) override;

    private:
        IloEnv env_;
        std::vector<std::string> job_names_str_;
        std::vector<std::string> machine_names_str_;
    };

} // namespace scheduling

#endif // HYBRID_MILP_SOLVER_H
