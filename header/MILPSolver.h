// MILPSolver.h
#ifndef MILP_SOLVER_H
#define MILP_SOLVER_H

#include "solver.h"
#include <ilcplex/ilocplex.h>
#include <vector>
#include <string>

namespace scheduling
{

    class MILPSolver : public Solver
    {
    public:
        explicit MILPSolver(InstanceData data);
        Solution solve(double time_limit_seconds) override;

    private:
        IloEnv env_;
        std::vector<std::string> job_names_str_;
        std::vector<std::string> machine_names_str_;
    };

} // namespace scheduling

#endif // MILP_SOLVER_H