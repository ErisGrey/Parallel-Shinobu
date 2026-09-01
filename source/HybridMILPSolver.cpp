#include "../header/HybridMILPSolver.h"
#include "../header/solution.h"
#include <algorithm>
#include <iostream>
#include <numeric>
#include <utility>

namespace scheduling
{

static std::string CplexStatusToString(IloAlgorithm::Status status)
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
        default:
            return "Unknown";
    }
}

HybridMILPSolver::HybridMILPSolver(InstanceData data) : Solver(std::move(data))
{
    job_names_str_.resize(instance_data_.num_jobs);
    machine_names_str_.resize(instance_data_.num_machines);

    for (int j = 0; j < instance_data_.num_jobs; ++j)
        job_names_str_[j] = "J" + std::to_string(j + 1);

    for (int i = 0; i < instance_data_.num_machines; ++i)
        machine_names_str_[i] = "M" + std::to_string(i + 1);
}

Solution HybridMILPSolver::solve(double time_limit_seconds)
{
    Solution result;
    result.solver_name = "CPLEX Hybrid MILP";

    IloTimer timer(env_);
    timer.start();

    try
    {
        const int n = instance_data_.num_jobs;
        const int m = instance_data_.num_machines;
        const auto &original_p = instance_data_.processing_times;
        const auto &l = instance_data_.unit_costs;
        const IloNum u_hat = static_cast<IloNum>(instance_data_.CalculateEnergyLimitHat());

        std::vector<int> sorted_jobs(n);
        std::iota(sorted_jobs.begin(), sorted_jobs.end(), 0);
        std::sort(sorted_jobs.begin(), sorted_jobs.end(),
                  [&](int a, int b)
                  {
                      if (original_p[a] != original_p[b])
                          return original_p[a] < original_p[b];
                      return a < b;
                  });

        std::vector<IloNum> p(n);
        for (int j = 0; j < n; ++j)
            p[j] = static_cast<IloNum>(original_p[sorted_jobs[j]]);

        std::cout << "Building hybrid MILP: " << n << " jobs, "
                  << m << " drones, U_hat=" << u_hat << "..." << std::endl;

        IloModel model(env_);
        IloCplex cplex(model);

        IloArray<IloBoolVarArray> x(env_, m);
        IloArray<IloNumVarArray> y(env_, m);
        IloNumVarArray theta(env_, m);

        for (int i = 0; i < m; ++i)
        {
            x[i] = IloBoolVarArray(env_, n);
            y[i] = IloNumVarArray(env_, n, 0.0, IloInfinity, ILOFLOAT);
            theta[i] = IloNumVar(env_, 0.0, IloInfinity, ILOFLOAT);

            theta[i].setName(("theta_" + std::to_string(i)).c_str());
            for (int j = 0; j < n; ++j)
            {
                x[i][j].setName(("x_" + std::to_string(i) + "_" + std::to_string(j)).c_str());
                y[i][j].setName(("y_" + std::to_string(i) + "_" + std::to_string(j)).c_str());
            }
        }

        IloExpr obj(env_);
        for (int i = 0; i < m; ++i)
            obj += theta[i];
        model.add(IloMinimize(env_, obj));
        obj.end();

        for (int j = 0; j < n; ++j)
        {
            IloExpr assign(env_);
            for (int i = 0; i < m; ++i)
                assign += x[i][j];
            model.add(assign == 1);
            assign.end();
        }

        IloExpr energy(env_);
        for (int i = 0; i < m; ++i)
            for (int j = 0; j < n; ++j)
                energy += static_cast<IloNum>(l[i]) * p[j] * x[i][j];
        model.add(energy <= u_hat);
        energy.end();

        for (int i = 0; i < m; ++i)
        {
            for (int j = 0; j < n; ++j)
            {
                const IloNum suffix_size = static_cast<IloNum>(n - j);
                model.add(y[i][j] <= suffix_size * x[i][j]);

                IloExpr suffix(env_);
                for (int k = j; k < n; ++k)
                    suffix += x[i][k];
                model.add(y[i][j] >= suffix - suffix_size * (1 - x[i][j]));
                suffix.end();
            }
        }

        for (int i = 0; i < m; ++i)
        {
            IloExpr theta_lb(env_);
            for (int j = 0; j < n; ++j)
                theta_lb += p[j] * y[i][j];
            model.add(theta[i] >= theta_lb);
            theta_lb.end();
        }

        cplex.setParam(IloCplex::Param::TimeLimit, time_limit_seconds);
        cplex.setParam(IloCplex::Param::Threads, 1);
        cplex.setParam(IloCplex::Param::MIP::Tolerances::MIPGap, 0.0);
        cplex.setParam(IloCplex::Param::MIP::Tolerances::AbsMIPGap, 0.0);

        const bool found = cplex.solve();
        result.status = CplexStatusToString(cplex.getStatus());
        try
        {
            result.lb = cplex.getBestObjValue();
        }
        catch (const IloException &)
        {
            result.lb = 0.0;
        }

        if (found)
        {
            result.schedule.reserve(n);
            for (int i = 0; i < m; ++i)
            {
                double current_time = 0.0;
                for (int j = 0; j < n; ++j)
                {
                    if (cplex.getValue(x[i][j]) <= 0.5)
                        continue;

                    const int original_job = sorted_jobs[j];
                    JobScheduleInfo info;
                    info.job_id = original_job;
                    info.job_name = job_names_str_[original_job];
                    info.processing_time = original_p[original_job];
                    info.start_time = current_time;
                    current_time += static_cast<double>(original_p[original_job]);
                    info.end_time = current_time;
                    info.assigned_machine_id = i;
                    info.assigned_machine_name = machine_names_str_[i];
                    result.schedule.push_back(info);
                }
            }
        }
    }
    catch (const IloException &e)
    {
        result.status = "ERROR (ILOEXCEPTION)";
        env_.error() << e << std::endl;
    }

    timer.stop();
    result.runtime_seconds = timer.getTime();
    return result;
}

} // namespace scheduling
