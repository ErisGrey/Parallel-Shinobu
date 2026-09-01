#include "../header/solution.h"
#include <vector>
#include <map>
#include <limits>
#include <cmath>
#include <algorithm>
#include <iomanip>

namespace scheduling {

double Solution::getMakespanValue() const {
    if (schedule.empty()) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    double max_cj = 0.0;
    for (const auto& job_info : schedule) {
        if (job_info.end_time < 0) {
            std::cerr << "Warning: Invalid end time for job "
                      << job_info.job_name
                      << " (makespan calc)." << std::endl;
            return std::numeric_limits<double>::quiet_NaN();
        }
        max_cj = std::max(max_cj, job_info.end_time);
    }

    return max_cj;
}

double Solution::getObjectiveValue() const {
    if (schedule.empty()) {
         return std::numeric_limits<double>::quiet_NaN();
    }

    double sum_cj = 0.0;
    for (const auto& job_info : schedule) {
        if (job_info.end_time < 0) {
            std::cerr << "Warning: Invalid end time for job " << job_info.job_name << " (objective calc)." << std::endl;
            return std::numeric_limits<double>::quiet_NaN();
        }
        sum_cj += job_info.end_time;
    }
    return sum_cj;
}

bool Solution::isFeasible(const InstanceData& instance) const {
     if (schedule.empty() || status.find("FEASIBLE") == std::string::npos) {
         return false;
     }

     // 1. Check job coverage and basic validity
     if (schedule.size() != static_cast<size_t>(instance.num_jobs)) {
          std::cerr << "Feasibility Check Failed: Job count mismatch." << std::endl;
          return false;
     }
      std::vector<bool> job_present(instance.num_jobs, false);
      for (const auto& job_info : schedule) {
          if (job_info.job_id < 0 || job_info.job_id >= instance.num_jobs) {
              std::cerr << "Feasibility Check Failed: Invalid job_id." << std::endl; return false;
          }
          if (job_present[job_info.job_id]) {
              std::cerr << "Feasibility Check Failed: Job scheduled multiple times." << std::endl; return false;
          }
           job_present[job_info.job_id] = true;
           if (job_info.start_time < 0 || job_info.end_time < job_info.start_time ||
               std::abs((job_info.end_time - job_info.start_time) - job_info.processing_time) > 1e-6 )
           {
               std::cerr << "Feasibility Check Failed: Invalid timing for job " << job_info.job_name << "." << std::endl; return false;
           }
            if (job_info.assigned_machine_name == "UNASSIGNED" || job_info.assigned_machine_name == "ERROR") {
                 std::cerr << "Feasibility Check Failed: Job " << job_info.job_name << " not assigned." << std::endl; return false;
            }
      }

     // 2. Check machine overlaps
     if (!checkMachineOverlaps()) { return false; }

     // 3. Check Energy Constraint
     auto makespans = getMachineMakespans();
     if (makespans.empty() && !schedule.empty()) {
         std::cerr << "Feasibility Check Failed: Cannot determine makespans." << std::endl; return false;
     }
     double calculated_energy = calculateEnergyCost(makespans, instance);
     if (calculated_energy < 0) {
         std::cerr << "Feasibility Check Failed: Cannot calculate energy cost." << std::endl; return false;
     }
     int64_t energy_limit_hat = instance.CalculateEnergyLimitHat();
     if (energy_limit_hat < 0) {
          std::cerr << "Feasibility Check Failed: Cannot calculate energy limit." << std::endl; return false;
     }
     if (calculated_energy > static_cast<double>(energy_limit_hat) + 1e-6) {
         std::cerr << "Feasibility Check Failed: Energy constraint violated." << std::endl; return false;
     }

     return true; // All checks passed
}

void Solution::print(const InstanceData& instance, std::ostream& out, bool print_details) const {
    out << "\n--- Solution Summary [" << solver_name << "] ---" << std::endl;
    out << "Solver Status: " << status << std::endl;
    out << "Runtime (s): " << std::fixed << std::setprecision(4) << runtime_seconds << std::endl;

    double objective = getObjectiveValue();

    if (!std::isnan(objective)) {
        out << "Objective (Sum Cj): " << std::fixed << std::setprecision(2) << objective << std::endl;

        auto makespans = getMachineMakespans();
        double energy = calculateEnergyCost(makespans, instance);
        int64_t limit = instance.CalculateEnergyLimitHat();

        if (energy >= 0 && limit >= 0) {
            out << "Calculated Energy Cost: " << energy << " (Limit: " << limit << ")" << std::endl;
            if (energy > static_cast<double>(limit) + 1e-6) {
                out << "  WARNING: Energy constraint violated!" << std::endl;
            }
        } else {
            out << "Calculated Energy Cost: N/A" << std::endl;
        }

        if (print_details && !schedule.empty()) {
            out << "\nJob Schedule Details:" << std::endl;
            auto sorted_jobs = schedule;
            std::sort(sorted_jobs.begin(), sorted_jobs.end(), [](const auto& a, const auto& b){
                 if (a.end_time != b.end_time) return a.end_time < b.end_time;
                 if (a.start_time != b.start_time) return a.start_time < b.start_time;
                 return a.job_name < b.job_name;
             });
            for(const auto& detail : sorted_jobs) {
                out << "  " << std::left << std::setw(5) << detail.job_name
                    << " (p=" << std::right << std::setw(3) << detail.processing_time << "):"
                    << "\tStart=" << std::right << std::setw(6) << detail.start_time
                    << ",\tEnd=" << std::right << std::setw(6) << detail.end_time
                    << " on " << detail.assigned_machine_name << std::endl;
            }
        }
    } else {
        out << "Objective: N/A" << std::endl;
    }
    out << "----------------------------------" << std::endl;
}

// --- Private Helper Method Implementations ---

std::map<std::string, double> Solution::getMachineMakespans() const {
    std::map<std::string, double> makespans;
    if (schedule.empty()) return makespans;
    bool error_found = false;
    for (const auto& job_info : schedule) {
        if (job_info.assigned_machine_name == "UNASSIGNED" || job_info.assigned_machine_name == "ERROR") continue;
        if (job_info.end_time < 0) { error_found = true; break; }
        makespans[job_info.assigned_machine_name] = std::max(makespans[job_info.assigned_machine_name], job_info.end_time);
    }
    return error_found ? std::map<std::string, double>{} : makespans;
}

double Solution::calculateEnergyCost(const std::map<std::string, double>& makespans, const InstanceData& instance) const {
    if (makespans.empty() && !schedule.empty()) return -1.0;
    double total_energy = 0.0;
    std::map<std::string, int64_t> name_to_cost;
    for(size_t i = 0; i < instance.unit_costs.size(); ++i) {
        name_to_cost["M" + std::to_string(i+1)] = instance.unit_costs[i];
    }
    for (const auto& pair : makespans) {
        if (pair.second < 0) return -1.0; // Invalid makespan
        auto it = name_to_cost.find(pair.first);
        if (it == name_to_cost.end()) return -1.0; // Cost not found
        total_energy += pair.second * static_cast<double>(it->second);
    }
    return total_energy;
}

bool Solution::checkMachineOverlaps() const {
    std::map<std::string, std::vector<const JobScheduleInfo*>> machine_schedules;
    for (const auto& job_info : schedule) {
        if (job_info.assigned_machine_name != "UNASSIGNED" && job_info.assigned_machine_name != "ERROR" && job_info.start_time >= 0) {
            machine_schedules[job_info.assigned_machine_name].push_back(&job_info);
        }
    }
    for (auto const& [machine_name, jobs_on_machine] : machine_schedules) {
        if (jobs_on_machine.size() <= 1) continue;
        auto sorted_jobs = jobs_on_machine;
        std::sort(sorted_jobs.begin(), sorted_jobs.end(), [](const auto* a, const auto* b) { return a->start_time < b->start_time; });
        for (size_t i = 0; i < sorted_jobs.size() - 1; ++i) {
            if (sorted_jobs[i]->end_time > sorted_jobs[i + 1]->start_time + 1e-9) {
                std::cerr << "Feasibility Check Failed: Overlap on " << machine_name << "." << std::endl;
                return false;
            }
        }
    }
    return true;
}

} // namespace scheduling