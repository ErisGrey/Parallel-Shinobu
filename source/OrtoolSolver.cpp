// Refactored OrToolsSolver.cpp with SPT indexing
#include "../header/OrtoolSolver.h"
#include "../header/solution.h"
#include "ortools/sat/cp_model.h"
#include "ortools/sat/model.h"
#include "ortools/sat/sat_parameters.pb.h"
#include <vector>
#include <map>
#include <tuple>
#include <limits>
#include <numeric>
#include <algorithm>
#include <stdexcept>

namespace scheduling
{

    OrToolsSolver::OrToolsSolver(InstanceData data)
        : Solver(std::move(data))
    {
        std::cout << "Initializing OR-Tools Solver..." << std::endl;
    }

    Solution OrToolsSolver::solve(double time_limit_seconds)
    {
        Solution result;
        result.solver_name = "OR-Tools CP-SAT";

        try
        {
            using namespace operations_research::sat;

            const int nJobs = instance_data_.num_jobs;
            const int nMachines = instance_data_.num_machines;

            if (nJobs <= 0 || nMachines <= 0)
                throw std::runtime_error("Invalid job/machine count.");

            const auto &pTimes = instance_data_.processing_times;
            const auto &unitCosts = instance_data_.unit_costs;
            const int64_t energy_limit = instance_data_.CalculateEnergyLimitHat();
            std::cout << "Energy limit (hat): " << energy_limit << std::endl;
            struct JobInfo
            {
                int original_id;
                int64_t p;
            };

            std::vector<JobInfo> jobs;
            for (int j = 0; j < nJobs; ++j)
            {
                jobs.push_back({j, pTimes[j]});
            }

            std::sort(jobs.begin(), jobs.end(), [](const JobInfo &a, const JobInfo &b)
                      { return a.p < b.p; });

            const int64_t totalProcessingTime = std::accumulate(pTimes.begin(), pTimes.end(), 0LL);
            const int64_t horizon = std::max<int64_t>(1, totalProcessingTime);

            CpModelBuilder cp_model;

            std::vector<IntVar> end_vars(nJobs);
            std::map<std::pair<int, int>, BoolVar> x;
            std::map<std::pair<int, int>, IntervalVar> task_intervals;
            std::map<std::pair<int, int>, IntVar> task_starts;
            std::map<std::pair<int, int>, IntVar> task_ends;
            std::vector<IntVar> machine_makespans(nMachines);

            std::vector<std::string> machine_names_str(nMachines);
            for (int i = 0; i < nMachines; ++i)
            {
                machine_names_str[i] = "M" + std::to_string(i + 1);
            }

            for (int spt_j = 0; spt_j < nJobs; ++spt_j)
            {
                const int original_j = jobs[spt_j].original_id;
                const int64_t p_j = jobs[spt_j].p;

                end_vars[spt_j] = cp_model.NewIntVar({0, horizon})
                                      .WithName("C_J" + std::to_string(original_j + 1));

                std::vector<BoolVar> assignments;

                for (int i = 0; i < nMachines; ++i)
                {
                    std::string suffix = "_J" + std::to_string(original_j + 1) + "_" + machine_names_str[i];

                    x[{spt_j, i}] = cp_model.NewBoolVar().WithName("x" + suffix);
                    assignments.push_back(x[{spt_j, i}]);

                    task_starts[{spt_j, i}] = cp_model.NewIntVar({0, horizon}).WithName("start" + suffix);
                    task_ends[{spt_j, i}] = cp_model.NewIntVar({0, horizon}).WithName("end" + suffix);

                    task_intervals[{spt_j, i}] = cp_model.NewOptionalIntervalVar(
                                                             task_starts[{spt_j, i}],
                                                             p_j,
                                                             task_ends[{spt_j, i}],
                                                             x[{spt_j, i}])
                                                     .WithName("interval" + suffix);

                    cp_model.AddEquality(end_vars[spt_j], task_ends[{spt_j, i}])
                        .OnlyEnforceIf(x[{spt_j, i}]);
                }

                cp_model.AddExactlyOne(assignments);
            }

            LinearExpr total_energy_cost;

            for (int i = 0; i < nMachines; ++i)
            {
                machine_makespans[i] = cp_model.NewIntVar({0, horizon})
                                           .WithName("makespan_" + machine_names_str[i]);

                std::vector<IntervalVar> machine_intervals;
                std::vector<LinearExpr> machine_end_exprs;
                machine_end_exprs.push_back(0);

                for (int spt_j = 0; spt_j < nJobs; ++spt_j)
                {
                    machine_intervals.push_back(task_intervals[{spt_j, i}]);
                    machine_end_exprs.push_back(task_intervals[{spt_j, i}].EndExpr());
                }

                cp_model.AddNoOverlap(machine_intervals);
                cp_model.AddMaxEquality(machine_makespans[i], machine_end_exprs);

                total_energy_cost += LinearExpr::Term(machine_makespans[i], unitCosts[i]);
            }

            cp_model.AddLessOrEqual(total_energy_cost, energy_limit);

            for (int i = 0; i < nMachines; ++i)
            {
                for (int j = 0; j < nMachines; ++j)
                {
                    if (i == j)
                        continue;
                    if (unitCosts[i] < unitCosts[j])
                    {
                        cp_model.AddGreaterOrEqual(machine_makespans[i], machine_makespans[j]);
                    }
                }
            }

            LinearExpr objective;
            for (int spt_j = 0; spt_j < nJobs; ++spt_j)
            {
                objective += end_vars[spt_j];
            }
            cp_model.Minimize(objective);

            SatParameters parameters;
            parameters.set_max_time_in_seconds(time_limit_seconds);
            parameters.set_num_search_workers(1);
            parameters.set_log_search_progress(true);

            const CpSolverResponse response = SolveWithParameters(cp_model.Build(), parameters);

            result.runtime_seconds = response.wall_time();
            result.status = CpSolverStatus_Name(response.status());
            result.lb = response.best_objective_bound();

            if (response.status() == CpSolverStatus::OPTIMAL || response.status() == CpSolverStatus::FEASIBLE)
            {
                for (int spt_j = 0; spt_j < nJobs; ++spt_j)
                {
                    const int original_j = jobs[spt_j].original_id;

                    JobScheduleInfo info;
                    info.job_id = original_j;
                    info.job_name = "J" + std::to_string(original_j + 1);
                    info.processing_time = jobs[spt_j].p;
                    info.start_time = -1;
                    info.end_time = -1;
                    info.assigned_machine_id = -1;
                    info.assigned_machine_name = "UNASSIGNED";

                    for (int i = 0; i < nMachines; ++i)
                    {
                        if (SolutionBooleanValue(response, x.at({spt_j, i})))
                        {
                            info.assigned_machine_id = i;
                            info.assigned_machine_name = machine_names_str[i];
                            info.start_time = SolutionIntegerValue(response, task_starts.at({spt_j, i}));
                            info.end_time = SolutionIntegerValue(response, task_ends.at({spt_j, i}));
                            break;
                        }
                    }

                    result.schedule.push_back(info);
                }

                std::sort(result.schedule.begin(), result.schedule.end(),
                          [](const JobScheduleInfo &a, const JobScheduleInfo &b)
                          {
                              return a.job_id < b.job_id;
                          });
            }
        }
        catch (const std::exception &e)
        {
            result.runtime_seconds = 0;
            result.status = "ERROR (STDEXCEPTION)";
            result.schedule.clear();
            std::cerr << "OR-Tools error: " << e.what() << std::endl;
        }

        return result;
    }

} // namespace scheduling