// MILPSolver.cpp
// Position-from-end MILP (mô hình docx bao_cao_drone_CO2):
//   x[i][j][k] = 1 nếu drone i thực hiện job j tại vị trí k (đếm từ cuối, k=1 là chuyến cuối)
//   min Σ k · p_j · x[i][j][k]
// Loại bỏ big-M và biến completion-time. Ràng buộc CO2 = Σ unit_cost[i]·p_j·x ≤ U_hat.
#include "../header/MILPSolver.h"
#include "../header/solution.h"
#include <iostream>
#include <numeric>
#include <algorithm>
#include <utility>

namespace scheduling {

static std::string CplexStatusToString(IloAlgorithm::Status status) {
    switch (status) {
        case IloAlgorithm::Optimal: return "Optimal";
        case IloAlgorithm::Feasible: return "Feasible";
        case IloAlgorithm::Infeasible: return "Infeasible";
        case IloAlgorithm::Unbounded: return "Unbounded";
        case IloAlgorithm::InfeasibleOrUnbounded: return "InfeasibleOrUnbounded";
        case IloAlgorithm::Error: return "Error";
        default: return "Unknown";
    }
}

MILPSolver::MILPSolver(InstanceData data) : Solver(std::move(data)) {
    job_names_str_.resize(instance_data_.num_jobs + 1);
    machine_names_str_.resize(instance_data_.num_machines);

    job_names_str_[0] = "Dummy";
    for (int j = 1; j <= instance_data_.num_jobs; ++j)
        job_names_str_[j] = "J" + std::to_string(j);

    for (int i = 0; i < instance_data_.num_machines; ++i)
        machine_names_str_[i] = "M" + std::to_string(i + 1);
}

Solution MILPSolver::solve(double time_limit_seconds) {
    Solution result;
    result.solver_name = "CPLEX MILP (position-from-end)";

    IloTimer timer(env_);
    timer.start();

    try {
        const int n = instance_data_.num_jobs;
        const int m = instance_data_.num_machines;
        const auto& p = instance_data_.processing_times; // p[j], j=0..n-1
        const auto& l = instance_data_.unit_costs;       // l[i], sorted asc

        std::cout << "Building position-from-end MILP: " << n
                  << " jobs, " << m << " drones..." << std::endl;

        IloModel model(env_);
        IloCplex cplex(model);

        // x[i][j][k], i in [0,m), j in [0,n), k in [1,n]
        IloArray<IloArray<IloBoolVarArray>> x(env_, m);
        for (int i = 0; i < m; ++i) {
            x[i] = IloArray<IloBoolVarArray>(env_, n);
            for (int j = 0; j < n; ++j) {
                x[i][j] = IloBoolVarArray(env_, n + 1);
                for (int k = 1; k <= n; ++k) {
                    std::string nm = "x_" + std::to_string(i) + "_" +
                                     std::to_string(j) + "_" + std::to_string(k);
                    x[i][j][k] = IloBoolVar(env_, nm.c_str());
                }
            }
        }

        // C1: mỗi job được phục vụ đúng 1 lần
        for (int j = 0; j < n; ++j) {
            IloExpr e(env_);
            for (int i = 0; i < m; ++i)
                for (int k = 1; k <= n; ++k)
                    e += x[i][j][k];
            model.add(e == 1);
            e.end();
        }

        // C2: mỗi ô (drone, vị trí) chứa ≤ 1 job
        for (int i = 0; i < m; ++i) {
            for (int k = 1; k <= n; ++k) {
                IloExpr e(env_);
                for (int j = 0; j < n; ++j)
                    e += x[i][j][k];
                model.add(e <= 1);
                e.end();
            }
        }

        // C3: lấp đầy liên tục — vị trí k+1 chỉ được dùng nếu vị trí k đã dùng
        for (int i = 0; i < m; ++i) {
            for (int k = 1; k < n; ++k) {
                IloExpr lhs(env_), rhs(env_);
                for (int j = 0; j < n; ++j) {
                    lhs += x[i][j][k + 1];
                    rhs += x[i][j][k];
                }
                model.add(lhs <= rhs);
                lhs.end();
                rhs.end();
            }
        }

        // C5: ngân sách CO2  Σ l[i]·p[j]·x ≤ U_hat
        IloExpr energy(env_);
        for (int i = 0; i < m; ++i)
            for (int j = 0; j < n; ++j)
                for (int k = 1; k <= n; ++k)
                    energy += static_cast<IloNum>(l[i]) *
                              static_cast<IloNum>(p[j]) * x[i][j][k];
        model.add(energy <= static_cast<IloNum>(instance_data_.CalculateEnergyLimitHat()));
        energy.end();

        // C8 (eco-priority + symmetry break): chỉ áp giữa các drone có cùng unit_cost
        // (cùng "loại"). Giữa các loại khác nhau, C8 sẽ cắt nghiệm tối ưu nên bỏ.
        for (int i = 0; i + 1 < m; ++i) {
            if (l[i] != l[i + 1]) continue;
            IloExpr lhs(env_), rhs(env_);
            for (int j = 0; j < n; ++j) {
                for (int k = 1; k <= n; ++k) {
                    lhs += x[i][j][k];
                    rhs += x[i + 1][j][k];
                }
            }
            model.add(lhs >= rhs);
            lhs.end();
            rhs.end();
        }

        // Mục tiêu: min Σ k · p_j · x[i][j][k]  (trọng số k = vị trí từ cuối → SPT-like)
        IloExpr obj(env_);
        for (int i = 0; i < m; ++i)
            for (int j = 0; j < n; ++j)
                for (int k = 1; k <= n; ++k)
                    obj += static_cast<IloNum>(k) *
                           static_cast<IloNum>(p[j]) * x[i][j][k];
        model.add(IloMinimize(env_, obj));
        obj.end();

        cplex.setParam(IloCplex::Param::TimeLimit, time_limit_seconds);
        cplex.setParam(IloCplex::Param::Threads, 1);
        // Ép gap = 0 (cả tương đối và tuyệt đối) để chỉ chấp nhận nghiệm tối ưu chứng minh được.
        cplex.setParam(IloCplex::Param::MIP::Tolerances::MIPGap, 0.0);
        cplex.setParam(IloCplex::Param::MIP::Tolerances::AbsMIPGap, 0.0);
        // cplex.setOut(env_.getNullStream());

        bool found = cplex.solve();
        result.status = CplexStatusToString(cplex.getStatus());
        result.lb = cplex.getBestObjValue();

        if (found) {
            // Tái dựng lịch: với mỗi drone, sắp xếp job theo k giảm dần
            // (k lớn = xử lý trước, k=1 = chuyến cuối).
            std::vector<std::vector<std::pair<int, int>>> per_machine(m); // (k, job)
            for (int i = 0; i < m; ++i) {
                for (int k = 1; k <= n; ++k) {
                    for (int j = 0; j < n; ++j) {
                        if (cplex.getValue(x[i][j][k]) > 0.5) {
                            per_machine[i].emplace_back(k, j);
                        }
                    }
                }
            }

            result.schedule.reserve(n);
            for (int i = 0; i < m; ++i) {
                auto& v = per_machine[i];
                std::sort(v.begin(), v.end(),
                          [](const auto& a, const auto& b) { return a.first > b.first; });
                double current_time = 0.0;
                for (const auto& kj : v) {
                    int j = kj.second;
                    JobScheduleInfo info;
                    info.job_id = j;
                    info.job_name = job_names_str_[j + 1];
                    info.processing_time = p[j];
                    info.start_time = current_time;
                    current_time += static_cast<double>(p[j]);
                    info.end_time = current_time;
                    info.assigned_machine_id = i;
                    info.assigned_machine_name = machine_names_str_[i];
                    result.schedule.push_back(info);
                }
            }
        }

    } catch (const IloException& e) {
        result.status = "ERROR (ILOEXCEPTION)";
        env_.error() << e << std::endl;
    }

    timer.stop();
    result.runtime_seconds = timer.getTime();
    return result;
}

} // namespace scheduling
