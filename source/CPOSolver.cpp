#include "../header/CPOSolver.h"
#include "../header/solution.h"
#include <stdexcept>
#include <numeric>
#include <vector>
#include <limits>

namespace scheduling
{

    // Helper function to convert IloAlgorithm::Status to string
    std::string CpoStatusToString(IloAlgorithm::Status status)
    {
        switch (status)
        {
        case IloAlgorithm::Optimal:
            return "Optimal";
        case IloAlgorithm::Feasible:
            return "Feasible";
        case IloAlgorithm::Infeasible:
            return "Infeasible";
        case IloAlgorithm::Unbounded:
            return "Unbounded";
        case IloAlgorithm::InfeasibleOrUnbounded:
            return "InfeasibleOrUnbounded";
        case IloAlgorithm::Error:
            return "Error";
        case IloAlgorithm::Unknown:
            return "Unknown";
        default:
            return "Other";
        }
    }

    CPOptimizerSolver::CPOptimizerSolver(InstanceData data)
        : Solver(std::move(data))
    {
        std::cout << "Initializing CPOptimizerSolver..." << std::endl;
        job_names_str_.resize(instance_data_.num_jobs);
        machine_names_str_.resize(instance_data_.num_machines);
        for (int j = 0; j < instance_data_.num_jobs; ++j)
            job_names_str_[j] = "J" + std::to_string(j + 1);
        for (int i = 0; i < instance_data_.num_machines; ++i)
            machine_names_str_[i] = "M" + std::to_string(i + 1);
    }

    Solution CPOptimizerSolver::solve(double time_limit_seconds)
    {
        Solution result;
        result.solver_name = "CP Optimizer";

        std::cout << "\nSolving with CP Optimizer (TimeLimit: " << time_limit_seconds << "s)..." << std::endl;
        IloTimer timer(env_);
        timer.start();

        try
        {
            IloModel model(env_);
            IloCP cp(model);

            const int nJobs = instance_data_.num_jobs;
            const int nMachines = instance_data_.num_machines;
            if (nJobs <= 0 || nMachines <= 0)
                throw std::runtime_error("Invalid job/machine count.");

            IloIntArray pTimes(env_, nJobs);
            IloNumArray unitCosts(env_, nMachines);
            for (int j = 0; j < nJobs; ++j)
                pTimes[j] = instance_data_.processing_times[j];
            for (int i = 0; i < nMachines; ++i)
                unitCosts[i] = static_cast<IloNum>(instance_data_.unit_costs[i]);

            int64_t u_hat_int = instance_data_.CalculateEnergyLimitHat();
            if (u_hat_int < 0)
                throw std::runtime_error("Invalid energy limit calculation.");
            IloNum energy_limit = static_cast<IloNum>(u_hat_int);

            IloArray<IloIntervalVarArray> assignmentVars(env_, nJobs);
            IloIntervalVarArray jobTasks(env_, nJobs);
            IloIntervalSequenceVarArray machineSequences(env_, nMachines);
            IloIntExprArray machineMakespanExprs(env_, nMachines);
            IloNumExpr totalEnergyCostExpr(env_);

            IloArray<char *> jobNamesCStr(env_, nJobs);
            IloArray<char *> machineNamesCStr(env_, nMachines);
            for (int j = 0; j < nJobs; ++j)
                jobNamesCStr[j] = (char *)job_names_str_[j].c_str();
            for (int i = 0; i < nMachines; ++i)
                machineNamesCStr[i] = (char *)machine_names_str_[i].c_str();

            for (IloInt j = 0; j < nJobs; ++j)
            {
                assignmentVars[j] = IloIntervalVarArray(env_, nMachines);
                jobTasks[j] = IloIntervalVar(env_, jobNamesCStr[j]);
                for (IloInt i = 0; i < nMachines; ++i)
                {
                    assignmentVars[j][i] = IloIntervalVar(env_, pTimes[j]);
                    assignmentVars[j][i].setName((job_names_str_[j] + "_on_" + machine_names_str_[i]).c_str());
                    assignmentVars[j][i].setOptional();
                }
                model.add(IloAlternative(env_, jobTasks[j], assignmentVars[j]));
            }

            for (IloInt i = 0; i < nMachines; ++i)
            {
                IloIntervalVarArray machineAssignTasks(env_, nJobs);
                IloIntExprArray machineTaskEndExprs(env_, nJobs);
                for (IloInt j = 0; j < nJobs; ++j)
                {
                    machineAssignTasks[j] = assignmentVars[j][i];
                    machineTaskEndExprs[j] = IloEndOf(assignmentVars[j][i]);
                }
                machineSequences[i] = IloIntervalSequenceVar(env_, machineAssignTasks, machineNamesCStr[i]);
                model.add(IloNoOverlap(env_, machineSequences[i]));
                machineMakespanExprs[i] = IloMax(machineTaskEndExprs); // Correct makespan expr
            }

            totalEnergyCostExpr = IloNumExpr(env_);
            for (IloInt i = 0; i < nMachines; ++i)
            {
                totalEnergyCostExpr += machineMakespanExprs[i] * unitCosts[i];
            }
            model.add(totalEnergyCostExpr <= energy_limit);

            // --- LPT-like Precedence Constraints using IloIfThen ---
            std::cout << "Info: Adding local precedence constraints (shorter of pair first) using IloIfThen." << std::endl;
            for (int j1 = 0; j1 < nJobs; ++j1)
            {
                for (int j2 = 0; j2 < nJobs; ++j2)
                {
                    if (j1 == j2)
                        continue;

                    if (pTimes[j1] > pTimes[j2])
                    { // If job j1 is LONGER than job j2
                        for (int i = 0; i < nMachines; ++i)
                        {
                            // Condition: Both jobs j1 and j2 are assigned to machine i
                            // Use the && operator to combine the two IloPresenceOf constraints
                            IloConstraint condition = IloPresenceOf(env_, assignmentVars[j1][i]) && IloPresenceOf(env_, assignmentVars[j2][i]);

                            // Consequence: Job j2 (SHORTER) must finish before job j1 (LONGER) starts
                            IloConstraint consequence = (IloEndOf(assignmentVars[j2][i]) <= IloStartOf(assignmentVars[j1][i]));

                            // Add the implication: If condition is true, then consequence must be true.
                            model.add(IloIfThen(env_, condition, consequence));
                        }
                    }
                }
            }
            // --- End of LPT-like Precedence Constraints ---

            IloIntExpr totalCompletionTime(env_);
            for (IloInt j = 0; j < nJobs; ++j)
                totalCompletionTime += IloEndOf(jobTasks[j]); // Correct
            model.add(IloMinimize(env_, totalCompletionTime));

            // // makespan
            // IloIntExpr makespan = IloMax(machineMakespanExprs);
            // model.add(IloMinimize(env_, makespan));

            cp.setParameter(IloCP::TimeLimit, time_limit_seconds);
            cp.setParameter(IloCP::LogVerbosity, IloCP::Quiet);
            cp.setParameter(IloCP::SearchType, IloCP::DepthFirst);
            cp.setParameter(IloCP::Workers, 1);

            bool found = cp.solve();
            // FIX: Use helper function to convert status enum to string
            result.status = CpoStatusToString(cp.getStatus());
            result.runtime_seconds = cp.getInfo(IloCP::SolveTime);

            if (found)
            {
                result.schedule.reserve(nJobs);
                for (IloInt j = 0; j < nJobs; ++j)
                {
                    JobScheduleInfo info;
                    info.job_id = j;
                    info.job_name = job_names_str_[j];
                    info.processing_time = instance_data_.processing_times[j];
                    try
                    {
                        info.start_time = -1.0;
                        info.end_time = -1.0;
                        info.assigned_machine_name = "UNASSIGNED";
                        info.assigned_machine_id = -1;

                        // FIX: Check end time instead of domain size
                        info.end_time = cp.getEnd(jobTasks[j]);

                        if (info.end_time >= 0)
                        {
                            info.start_time = cp.getStart(jobTasks[j]);
                            for (IloInt i = 0; i < nMachines; ++i)
                            {
                                if (cp.isPresent(assignmentVars[j][i]))
                                {
                                    info.assigned_machine_name = machine_names_str_[i];
                                    info.assigned_machine_id = i;
                                    break;
                                }
                            }
                            if (info.assigned_machine_name == "UNASSIGNED")
                            {
                                env_.warning() << "Job " << info.job_name << " has time but no machine.";
                                info.assigned_machine_name = "ERROR";
                            }
                        }
                        else
                        {
                            env_.warning() << "Job task " << info.job_name << " has invalid end time.";
                            info.assigned_machine_name = "ERROR";
                        }
                    }
                    catch (const IloException &e)
                    {
                        env_.warning() << "Error details job " << info.job_name << ": " << e << std::endl;
                        info.start_time = -1.0;
                        info.end_time = -1.0;
                        info.assigned_machine_name = "ERROR";
                    }
                    result.schedule.push_back(info);
                }
            }
        }
        catch (const IloException &e)
        {
            timer.stop();
            result.runtime_seconds = timer.getTime();
            env_.error() << "Concert exception: " << e << std::endl;
            result.status = "ERROR (ILOEXCEPTION)";
            result.schedule.clear();
        }
        catch (const std::exception &e)
        {
            timer.stop();
            result.runtime_seconds = timer.getTime();
            env_.error() << "Standard exception: " << e.what() << std::endl;
            result.status = "ERROR (STDEXCEPTION)";
            result.schedule.clear();
        }
        catch (...)
        {
            timer.stop();
            result.runtime_seconds = timer.getTime();
            env_.error() << "Unknown exception occurred." << std::endl;
            result.status = "ERROR (UNKNOWN)";
            result.schedule.clear();
        }

        if (result.runtime_seconds <= 0.0 && result.status.find("ERROR") == std::string::npos)
        {
            timer.stop();
            result.runtime_seconds = timer.getTime();
        }

        return result;
    }

} // namespace scheduling