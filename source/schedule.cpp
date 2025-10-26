// schedule.cpp

#include "../header/schedule.h"
#include "../header/instance.h"

#include <vector>
#include <numeric>
#include <iostream>
#include <string>
#include <map>
#include <cmath>
#include <algorithm>
#include <tuple>
#include <stdexcept>
#include <limits>
#include <fstream>      // *** THÊM: Để xử lý file output ***
#include <iomanip>      // *** THÊM: Để định dạng output (số thập phân) ***

// OR-Tools includes (giữ nguyên)
#include "ortools/sat/cp_model.h"
#include "ortools/sat/model.h"
#include "ortools/sat/sat_parameters.pb.h"
#include "ortools/util/time_limit.h"

namespace scheduling {

void SolveSchedulingEnergyConstraint(const InstanceData& instance, const std::string& instance_id_tag) {
    // --- Truy cập dữ liệu và Tiền xử lý ---
    const int num_machines = instance.num_machines;
    const int num_jobs = instance.num_jobs;
    const std::vector<int64_t>& processing_times = instance.processing_times;
    const std::vector<int64_t>& unit_costs = instance.unit_costs;
    const double ctrl_factor = instance.ctrl_factor; // Lấy ctrl_factor

    // (Giữ nguyên các kiểm tra đầu vào cơ bản của bạn)
    // ...

    // Tính toán các giá trị cần thiết
    const int64_t total_processing_time =
        std::accumulate(processing_times.begin(), processing_times.end(), 0LL);
    // Sửa lỗi: Gọi hàm thành viên đúng của đối tượng instance
    const int64_t energy_limit_hat = instance.CalculateEnergyLimitHat(); // U_hat (Upper bound được *cho*)
    const int64_t energy_lower_bound = (num_machines > 0 && !unit_costs.empty()) ? (unit_costs[0] * total_processing_time) : 0; // U_underline
    const int64_t energy_upper_bound = CalculateEnergyUpperBound(num_machines, num_jobs, processing_times, unit_costs); // U_bar
    std::cout << "--- Instance Data (Solver) ---" << std::endl;
    // (In ra các thông tin cơ bản như cũ)
    std::cout << "Num Machines (m): " << num_machines << std::endl;
    std::cout << "Num Jobs (n): " << num_jobs << std::endl;
    std::cout << "Processing Times (pj): "; for(int64_t p : processing_times) std::cout << p << " "; std::cout << std::endl;
    std::cout << "Unit Costs (li): "; for(int64_t l : unit_costs) std::cout << l << " "; std::cout << std::endl;
    std::cout << "Control Factor: " << ctrl_factor << std::endl;
    std::cout << "Sum(pj): " << total_processing_time << std::endl;
    std::cout << "Energy Lower Bound (U_underline): " << energy_lower_bound << std::endl;
    std::cout << "Energy Limit (U_hat): " << energy_limit_hat << std::endl;
    std::cout << "Instance ID Tag: " << instance_id_tag << std::endl; // In ID instance

    // --- Biến lưu trữ kết quả để ghi file ---
    std::string result_status_str = "UNKNOWN";
    double result_objective = -1.0;      // Giá trị mục tiêu (Sum Cj)
    int64_t result_realized_energy = -1; // Chi phí năng lượng thực tế
    double result_runtime = 0.0;         // Thời gian chạy của solver
    bool proceed_to_solve = true;       // Cờ kiểm soát việc chạy solver
    double lb_obj = 0.0;
    double up_obj = 0.0;
    // --- Kiểm tra điều kiện không khả thi sớm ---
    if (num_machines <= 0 || num_jobs < 0) { // Thêm kiểm tra num_jobs < 0
         std::cerr << "Error: Invalid number of machines or jobs." << std::endl;
         result_status_str = "ERROR (INVALID INPUT)";
         proceed_to_solve = false;
    } else if (num_jobs == 0) {
        std::cout << "No jobs to schedule. Feasible solution with objective 0." << std::endl;
        result_status_str = "FEASIBLE (NO JOBS)";
        result_objective = 0;
        result_realized_energy = 0;
        proceed_to_solve = false;
    } else if (energy_limit_hat < energy_lower_bound) {
        std::cerr << "Error: Energy Limit (U_hat=" << energy_limit_hat
                  << ") < Lower Bound (U_underline=" << energy_lower_bound
                  << "). No feasible solution." << std::endl;
        result_status_str = "INFEASIBLE (PRE-CHECK)";
        proceed_to_solve = false;
    } else if (!std::is_sorted(unit_costs.begin(), unit_costs.end()) ||
               !std::all_of(unit_costs.begin(), unit_costs.end(), [](int64_t c){ return c > 0; })) {
         std::cerr << "Error: Unit costs validation failed (must be sorted non-decreasing and positive)." << std::endl;
         result_status_str = "ERROR (INVALID COSTS)";
         proceed_to_solve = false;
    }

    std::cout << "---------------------------\n" << std::endl;

    if (proceed_to_solve) {
        using operations_research::sat::CpModelBuilder;
        using operations_research::sat::BoolVar;
        using operations_research::sat::IntVar;
        using operations_research::sat::IntervalVar;
        using operations_research::sat::LinearExpr;
        using operations_research::sat::CpSolverResponse;
        using operations_research::sat::CpSolverStatus;
        using operations_research::sat::CpSolverStatus_Name;
        using operations_research::sat::Solve;
        using operations_research::sat::SolutionIntegerValue;
        using operations_research::sat::SolutionBooleanValue;
        using operations_research::sat::SatParameters;
        using operations_research::sat::SolveWithParameters;
        using operations_research::sat::Model; // Thêm Model

        CpModelBuilder cp_model;
        const int64_t horizon = total_processing_time; // Horizon hợp lý

        // --- Khai báo biến ---
        std::vector<IntVar> end_vars(num_jobs);
        std::map<std::pair<int, int>, BoolVar> x;
        std::map<std::pair<int, int>, IntervalVar> task_intervals;
        std::map<std::pair<int, int>, IntVar> task_starts;
        std::map<std::pair<int, int>, IntVar> task_ends;
        std::vector<IntVar> machine_makespans(num_machines);

        // --- Tạo biến và ràng buộc cơ bản ---
        for (int j = 0; j < num_jobs; ++j) {
            end_vars[j] = cp_model.NewIntVar({0, horizon}).WithName("C_" + std::to_string(j));
            std::vector<BoolVar> machine_assignments_for_job_j;
            for (int i = 0; i < num_machines; ++i) {
                x[{j, i}] = cp_model.NewBoolVar().WithName("x_" + std::to_string(j) + "_" + std::to_string(i));
                machine_assignments_for_job_j.push_back(x[{j, i}]);
                task_starts[{j, i}] = cp_model.NewIntVar({0, horizon}).WithName("start_" + std::to_string(j) + "_" + std::to_string(i));
                task_ends[{j, i}] = cp_model.NewIntVar({0, horizon}).WithName("end_" + std::to_string(j) + "_" + std::to_string(i));

                task_intervals[{j, i}] = cp_model.NewOptionalIntervalVar(
                    task_starts[{j, i}],
                    processing_times[j],
                    task_ends[{j, i}],
                    x[{j, i}]
                );
                // Liên kết Cj với task_end tương ứng nếu task được thực thi
                cp_model.AddEquality(end_vars[j], task_ends[{j, i}])
                    .OnlyEnforceIf(x[{j, i}]);
            }
            // Mỗi job chạy trên đúng 1 máy
            cp_model.AddExactlyOne(machine_assignments_for_job_j);
        }

        // --- Ràng buộc NoOverlap và Makespan ---
        for (int i = 0; i < num_machines; ++i) {
            machine_makespans[i] = cp_model.NewIntVar({0, horizon}).WithName("makespan_" + std::to_string(i));
            std::vector<IntervalVar> intervals_on_machine;
            std::vector<LinearExpr> machine_end_exprs; // Dùng LinearExpr cho AddMaxEquality
             machine_end_exprs.push_back(0); // Đảm bảo vector không rỗng, makespan ít nhất là 0

            for (int j = 0; j < num_jobs; ++j) {
                intervals_on_machine.push_back(task_intervals[{j, i}]);
                // Thêm biểu thức end của interval *chỉ khi* nó được thực thi trên máy này
                // Sử dụng EndExpr() vì nó trả về 0 nếu interval không active
                 machine_end_exprs.push_back(task_intervals[{j, i}].EndExpr());
            }
            if (!intervals_on_machine.empty()) {
                cp_model.AddNoOverlap(intervals_on_machine);
            }
             // Tính makespan là max của các end time trên máy đó
             cp_model.AddMaxEquality(machine_makespans[i], machine_end_exprs);
        }


        // --- Ràng buộc năng lượng ---
        LinearExpr total_energy_cost;
        for (int i = 0; i < num_machines; ++i) {
            // Quan trọng: Đảm bảo unit_costs[i] là kiểu int64_t
            total_energy_cost += LinearExpr::Term(machine_makespans[i], unit_costs[i]);
        }
        cp_model.AddLessOrEqual(total_energy_cost, energy_limit_hat);

        // --- Mục tiêu ---
        LinearExpr objective_expr;
        for (int j = 0; j < num_jobs; ++j) {
            objective_expr += end_vars[j];
        }
        cp_model.Minimize(objective_expr);

        // --- Giải mô hình ---
        std::cout << "Solving the model..." << std::endl;
        SatParameters parameters;
        parameters.set_log_search_progress(false);
        parameters.set_max_time_in_seconds(600.0); // Thời gian giới hạn 10 phút
        parameters.set_use_combined_no_overlap(false); // Thử nghiệm
        parameters.set_num_search_workers(1);     // Số luồng (điều chỉnh theo CPU)

        Model model; // Tạo đối tượng Model
        // Thêm tham số vào Model (cách mới hơn)
        // *model.Add(NewSatParameters(parameters)); // Dòng này không cần thiết nếu dùng SolveWithParameters
        // const CpSolverResponse response = SolveCpModel(cp_model.Build(), &model); // Cách cũ hơn

        // Sử dụng SolveWithParameters để áp dụng tham số
        const CpSolverResponse response = SolveWithParameters(cp_model.Build(), parameters);


        // --- Xử lý kết quả Solver ---
        result_status_str = CpSolverStatus_Name(response.status()); // Lấy trạng thái dạng chuỗi
        result_runtime = response.wall_time();                   // Lấy thời gian chạy

        std::cout << "\n--- Solver Results ---" << std::endl;
        if (response.status() == CpSolverStatus::OPTIMAL ||
            response.status() == CpSolverStatus::FEASIBLE) {
            std::cout << "Status: " << result_status_str << std::endl;
            result_objective = response.objective_value(); // Lấy giá trị mục tiêu
            lb_obj = response.best_objective_bound(); // Lấy giá trị mục tiêu dưới
            up_obj = response.objective_value(); // Lấy giá trị mục tiêu trên   
            std::cout << "Objective (Sum Cj): " << result_objective << std::endl;

            int64_t current_realized_energy = 0;
            std::cout << "\nMachine Makespans & Costs:" << std::endl;
            for (int i = 0; i < num_machines; ++i) {
                int64_t makespan_val = SolutionIntegerValue(response, machine_makespans[i]);
                current_realized_energy += makespan_val * unit_costs[i];
                std::cout << "  Machine " << i << " (l=" << unit_costs[i] << "): Makespan (C_max_" << i << ") = " << makespan_val << std::endl;
            }
            result_realized_energy = current_realized_energy; // Lưu năng lượng thực tế
            std::cout << "Realized Total Energy Cost: " << result_realized_energy
                      << " (Limit: " << energy_limit_hat << ")" << std::endl;

             // (Giữ nguyên phần in lịch trình chi tiết nếu muốn)
             std::cout << "\nSchedule Details:" << std::endl;
             std::map<int, std::vector<std::tuple<int, int64_t, int64_t>>> schedule;
             // ... (code trích xuất và in schedule như cũ) ...
              for (int j = 0; j < num_jobs; ++j) {
                for (int i = 0; i < num_machines; ++i) {
                    if (SolutionBooleanValue(response, x[{j, i}])) {
                        int64_t start_val = SolutionIntegerValue(response, task_starts[{j, i}]);
                        int64_t end_val = SolutionIntegerValue(response, task_ends[{j, i}]);
                        schedule[i].emplace_back(j, start_val, end_val);
                        break;
                    }
                }
            }
             for(int i = 0; i < num_machines; ++i) {
                std::cout << "  Machine " << i << " (l=" << unit_costs[i] << "):" << std::endl;
                if (schedule.count(i)) {
                    auto& tasks = schedule[i];
                    std::sort(tasks.begin(), tasks.end(), [](const auto& a, const auto& b){
                        return std::get<1>(a) < std::get<1>(b);
                    });
                    std::string task_str = "    ";
                    for (const auto& task : tasks) {
                        int job_id = std::get<0>(task);
                        int64_t start_t = std::get<1>(task);
                        int64_t end_t = std::get<2>(task);
                        task_str += "Job " + std::to_string(job_id) +
                                    "[" + std::to_string(start_t) + "-" + std::to_string(end_t) + "] -> ";
                    }
                    if (task_str.length() > 4) task_str.resize(task_str.length() - 4);
                     std::cout << task_str << std::endl;
                } else {
                     std::cout << "    (No jobs assigned)" << std::endl;
                }
            }


        } else {
            std::cout << "Solver Status: " << result_status_str << std::endl;
             // Objective và Energy sẽ giữ giá trị mặc định -1
        }
        std::cout << "--------------------" << std::endl;

    } else { // Trường hợp không chạy solver do pre-check fail
         std::cout << "\n--- Solver Results ---" << std::endl;
         std::cout << "Status: " << result_status_str << std::endl;
         std::cout << "--------------------" << std::endl;
    }

    // --- Ghi kết quả ra file CSV ---
    const std::string results_filename = "scheduling_results.csv";
    std::ofstream results_file;
    bool write_header = false;

    // Kiểm tra file có tồn tại và có rỗng không để quyết định ghi header
    std::ifstream check_file(results_filename);
    if (!check_file.good() || check_file.peek() == std::ifstream::traits_type::eof()) {
        write_header = true;
    }
    check_file.close();

    // Mở file ở chế độ append (thêm vào cuối)
    results_file.open(results_filename, std::ios::app);

    if (!results_file.is_open()) {
        std::cerr << "Error: Could not open results file '" << results_filename << "' for writing!" << std::endl;
    } else {
        // Ghi header nếu cần
        if (write_header) {
            results_file << "InstanceID,Machines,Jobs,CtrlFactor,"
                         << "EnergyLowerBound,EnergyLimitHat,EnergyUpBound,SolverStatus,"
                         << "ObjectiveSumCj,Lowerbound,Upperbound,RealizedEnergy,RuntimeSeconds\n";
        }

        // Ghi dữ liệu của lần chạy này
        results_file << instance_id_tag << ","; // Tên instance (or_nb)
        results_file << num_machines << ",";    // Số máy
        results_file << num_jobs << ",";        // Số job
        results_file << std::fixed << std::setprecision(4) << ctrl_factor << ","; // ctrl_factor (số thực)
        results_file << std::fixed << std::setprecision(0); // Chuyển về định dạng số nguyên cho energy
        results_file << energy_lower_bound << ",";  // Giới hạn dưới năng lượng
        results_file << energy_limit_hat << ",";    // Giới hạn trên năng lượng (U_hat)
        results_file << energy_upper_bound << ","; // Giới hạn trên năng lượng (U_hat)
        results_file << result_status_str << ",";   // Trạng thái solver

        // Ghi objective và realized energy (hoặc N/A nếu không có)
        if (result_objective >= 0) {

             results_file << std::fixed << std::setprecision(2) << result_objective << ","; // Objective (có thể là số thực)
             results_file << std::fixed << std::setprecision(2) << lb_obj << ","; // Objective (có thể là số thực)
             results_file << std::fixed << std::setprecision(2) << up_obj << ","; // Objective (có thể là số thực)
        } else {
             results_file << "N/A,";
        }
        if (result_realized_energy >= 0) {
            results_file << std::fixed << std::setprecision(0) << result_realized_energy << ","; // Năng lượng thực tế (nguyên)
        } else {
            results_file << "N/A,";
        }

        results_file << std::fixed << std::setprecision(4) << result_runtime << "\n"; // Thời gian chạy (số thực)

        results_file.close();
        std::cout << "\nResults appended to " << results_filename << std::endl;
    }
     std::cout << "--- Function End ---" << std::endl;
}

}