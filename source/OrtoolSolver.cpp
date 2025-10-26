
#include "../header/OrtoolSolver.h"
#include "../header/solution.h"
#include "ortools/sat/cp_model.h"
#include "ortools/sat/model.h"
#include "ortools/sat/sat_parameters.pb.h"
#include "ortools/util/time_limit.h"
#include <vector>
#include <map>
#include <tuple>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace scheduling
{

    // --- Constructor ---
    OrToolsSolver::OrToolsSolver(InstanceData data)
        : Solver(std::move(data))
    {
        std::cout << "Initializing OrToolsSolver..." << std::endl;
    }

    // --- Solve Method ---
    Solution OrToolsSolver::solve(double time_limit_seconds)
    {
        Solution result; // Create the result object
        result.solver_name = "OR-Tools CP-SAT";

        try
        { // Wrap OR-Tools logic in try-catch for standard exceptions
            int64_t u_hat_int = instance_data_.CalculateEnergyLimitHat();
            double energy_limit = static_cast<double>(u_hat_int);

            std::cout << "\nSolving with OR-Tools CP-SAT (TimeLimit: " << time_limit_seconds << "s)..." << std::endl;

            using operations_research::sat::BoolVar;
            using operations_research::sat::CpModelBuilder;
            using operations_research::sat::CpSolverResponse;
            using operations_research::sat::CpSolverStatus;
            using operations_research::sat::CpSolverStatus_Name;
            using operations_research::sat::IntervalVar;
            using operations_research::sat::IntVar;
            using operations_research::sat::LinearExpr;
            using operations_research::sat::SatParameters;
            using operations_research::sat::SolutionIntegerValue;
            using operations_research::sat::SolveWithParameters;

            CpModelBuilder cp_model;

            const int nJobs = instance_data_.num_jobs;
            const int nMachines = instance_data_.num_machines;
            if (nJobs <= 0 || nMachines <= 0)
                throw std::runtime_error("Invalid job/machine count.");

            const auto &pTimes = instance_data_.processing_times;
            const auto &unitCosts = instance_data_.unit_costs; // int64_t

            const int64_t totalProcessingTime = std::accumulate(pTimes.begin(), pTimes.end(), 0LL);
            // Ensure horizon is at least 1, even if totalProcessingTime is 0
            const int64_t horizon = (totalProcessingTime > 0) ? totalProcessingTime : 1;

            std::vector<IntVar> end_vars(nJobs);
            std::map<std::pair<int, int>, BoolVar> x;
            std::map<std::pair<int, int>, IntervalVar> task_intervals;
            std::map<std::pair<int, int>, IntVar> task_starts;
            std::map<std::pair<int, int>, IntVar> task_ends;
            std::vector<IntVar> machine_makespans(nMachines);

            std::vector<std::string> job_names_str(nJobs);
            std::vector<std::string> machine_names_str(nMachines);
            for (int j = 0; j < nJobs; ++j)
                job_names_str[j] = "J" + std::to_string(j + 1);
            for (int i = 0; i < nMachines; ++i)
                machine_names_str[i] = "M" + std::to_string(i + 1);

            // --- Create variables and basic assignment constraints ---
            for (int j = 0; j < nJobs; ++j)
            {
                end_vars[j] = cp_model.NewIntVar({0, horizon}).WithName("C_" + job_names_str[j]);
                std::vector<BoolVar> assignments_j;
                for (int i = 0; i < nMachines; ++i)
                {
                    std::string suffix = "_" + job_names_str[j] + "_" + machine_names_str[i];
                    x[{j, i}] = cp_model.NewBoolVar().WithName("x" + suffix);
                    assignments_j.push_back(x[{j, i}]);
                    task_starts[{j, i}] = cp_model.NewIntVar({0, horizon}).WithName("start" + suffix);
                    task_ends[{j, i}] = cp_model.NewIntVar({0, horizon}).WithName("end" + suffix);
                    task_intervals[{j, i}] = cp_model.NewOptionalIntervalVar(
                                                         task_starts[{j, i}], pTimes[j], task_ends[{j, i}], x[{j, i}])
                                                 .WithName("interval" + suffix);
                    cp_model.AddEquality(end_vars[j], task_ends[{j, i}]).OnlyEnforceIf(x[{j, i}]);
                }
                cp_model.AddExactlyOne(assignments_j);
            }

            // --- NoOverlap and Makespan Constraints ---
            LinearExpr total_energy_cost_expr;
            for (int i = 0; i < nMachines; ++i)
            {
                machine_makespans[i] = cp_model.NewIntVar({0, horizon}).WithName("makespan_" + machine_names_str[i]);
                std::vector<IntervalVar> intervals_on_machine;
                std::vector<LinearExpr> machine_end_exprs;
                machine_end_exprs.push_back(0); // Ensure not empty
                for (int j = 0; j < nJobs; ++j)
                {
                    intervals_on_machine.push_back(task_intervals[{j, i}]);
                    machine_end_exprs.push_back(task_intervals[{j, i}].EndExpr());
                }
                if (!intervals_on_machine.empty())
                    cp_model.AddNoOverlap(intervals_on_machine);
                cp_model.AddMaxEquality(machine_makespans[i], machine_end_exprs);
                total_energy_cost_expr += LinearExpr::Term(machine_makespans[i], unitCosts[i]);
            }

            // --- Energy Constraint ---
            cp_model.AddLessOrEqual(total_energy_cost_expr, static_cast<int64_t>(energy_limit));

            for (int i = 0; i < nMachines; i++)
            {
                for (int j = 0; j < nMachines; j++)
                {
                    if (i == j)
                        continue;
                    if (unitCosts[i] <= unitCosts[j])
                        cp_model.AddGreaterOrEqual(machine_makespans[i], machine_makespans[j]);
                }
            }

            // *** THÊM RÀNG BUỘC LPT CỤC BỘ (NẾU MUỐN) ***
            std::cout << "Info: Adding local LPT precedence constraints." << std::endl;
            // for (int j1 = 0; j1 < nJobs; ++j1) {
            //     for (int j2 = 0; j2 < nJobs; ++j2) {
            //         if (j1 == j2) continue; // Không so sánh công việc với chính nó
            //         if (pTimes[j1] > pTimes[j2]) {
            //             for (int i = 0; i < nMachines; ++i) {
            //                 cp_model.AddLessOrEqual(task_ends[{j2, i}], task_starts[{j1, i}])
            //                     .OnlyEnforceIf({x[{j1, i}], x[{j2, i}]});
            //             }
            //         }

            //     }
            // }
            // *** KẾT THÚC RÀNG BUỘC LPT CỤC BỘ ***

            // --- Objective ---
            LinearExpr objective_expr;
            for (int j = 0; j < nJobs; ++j)
                objective_expr += end_vars[j];
            cp_model.Minimize(objective_expr);

            // --- Solve ---
            SatParameters parameters;
            parameters.set_max_time_in_seconds(time_limit_seconds);
            parameters.set_log_search_progress(true);
            parameters.set_num_search_workers(1); // Adjust if needed

            const CpSolverResponse response = SolveWithParameters(cp_model.Build(), parameters);
            result.runtime_seconds = response.wall_time();
            result.status = CpSolverStatus_Name(response.status());

            // --- Process Results into Solution Object ---
            if (response.status() == CpSolverStatus::OPTIMAL || response.status() == CpSolverStatus::FEASIBLE)
            {
                result.schedule.reserve(nJobs);
                for (int j = 0; j < nJobs; ++j)
                {
                    JobScheduleInfo info;
                    info.job_id = j;
                    info.job_name = job_names_str[j];
                    info.processing_time = pTimes[j];
                    info.start_time = -1.0; // Default invalid
                    info.end_time = -1.0;
                    info.assigned_machine_name = "UNASSIGNED";
                    info.assigned_machine_id = -1;
                    bool found_assignment = false;

                    for (int i = 0; i < nMachines; ++i)
                    {
                        bool is_assigned_here = false;
                        try
                        {
                            // Check assignment boolean first. Use count to avoid exception if key missing.
                            if (x.count({j, i}))
                            {
                                is_assigned_here = SolutionBooleanValue(response, x.at({j, i}));
                            }
                            else
                            {
                                std::cerr << "Error ORT: Boolean variable x[" << j << "," << i << "] not found in map." << std::endl;
                                // Decide how to handle this - maybe skip this machine for this job?
                                continue; // Skip to next machine if var doesn't exist
                            }
                        }
                        catch (const std::exception &e_bool)
                        {
                            std::cerr << "Error ORT: Checking assignment bool for job " << info.job_name << " on machine " << i << ": " << e_bool.what() << std::endl;
                            info.assigned_machine_name = "ERROR_BOOL_CHECK";
                            found_assignment = true; // Mark as found to prevent "NO_ASSIGN" error later, but it's an error state
                            break;                   // Stop checking machines for this job
                        }

                        if (is_assigned_here)
                        {
                            found_assignment = true;
                            info.assigned_machine_name = machine_names_str[i];
                            info.assigned_machine_id = i;

                            try
                            {
                                if (task_starts.count({j, i}))
                                {
                                    info.start_time = SolutionIntegerValue(response, task_starts.at({j, i}));
                                }
                                else
                                {
                                    std::cerr << "Warning ORT: Start variable missing for assigned task " << info.job_name << " on " << info.assigned_machine_name << std::endl;
                                    throw std::runtime_error("Start variable missing"); // Trigger catch block
                                }

                                if (task_ends.count({j, i}))
                                {
                                    info.end_time = SolutionIntegerValue(response, task_ends.at({j, i}));
                                }
                                else
                                {
                                    std::cerr << "Warning ORT: End variable missing for assigned task " << info.job_name << " on " << info.assigned_machine_name << std::endl;
                                    throw std::runtime_error("End variable missing"); // Trigger catch block
                                }
                            }
                            catch (const std::exception &e_time)
                            {
                                std::cerr << "Warning ORT: Could not get valid start/end time for assigned task "
                                          << info.job_name << " on " << info.assigned_machine_name << ": " << e_time.what() << std::endl;
                                info.start_time = -1.0; // Revert to invalid on error
                                info.end_time = -1.0;
                                info.assigned_machine_name = "ERROR_TIME"; // Indicate specific error
                            }
                            break; // Found the assigned machine, exit inner loop
                        }
                    }
                    if (!found_assignment && result.status != "INFEASIBLE" && info.assigned_machine_name == "UNASSIGNED")
                    {
                        std::cerr << "Warning ORT: No assignment found for job " << info.job_name
                                  << " (Status: " << result.status << ")" << std::endl;
                        info.assigned_machine_name = "ERROR_NO_ASSIGN";
                    }
                    result.schedule.push_back(info);
                } // End job loop
            }
        }
        catch (const std::exception &e)
        {
            result.runtime_seconds = 0; // Or use a timer if needed
            std::cerr << "Standard exception during OR-Tools solve: " << e.what() << std::endl;
            result.status = "ERROR (STDEXCEPTION)";
            result.schedule.clear();
        }
        catch (...)
        {
            result.runtime_seconds = 0;
            std::cerr << "Unknown exception occurred during OR-Tools solve." << std::endl;
            result.status = "ERROR (UNKNOWN)";
            result.schedule.clear();
        }

        return result; // Return the populated Solution object
    }

}
