// CountMILPSolver.h
// Compact MILP reformulation with 2-index x_{ij}, counting variables y_{ij},
// and per-machine cost variables theta_i.
#ifndef COUNT_MILP_SOLVER_H
#define COUNT_MILP_SOLVER_H

#include "solver.h"
#include <ilcplex/ilocplex.h>
#include <vector>
#include <string>

namespace scheduling
{

    class CountMILPSolver : public Solver
    {
    public:
        explicit CountMILPSolver(InstanceData data);
        Solution solve(double time_limit_seconds) override;

    private:
        IloEnv env_;
        std::vector<std::string> job_names_str_;
        std::vector<std::string> machine_names_str_;
    };

} // namespace scheduling

#endif // COUNT_MILP_SOLVER_H
