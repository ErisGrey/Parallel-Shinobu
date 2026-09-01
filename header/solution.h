#ifndef SOLUTION_H
#define SOLUTION_H

#include <vector>
#include <iostream>
#include <string>
#include <numeric>
#include <algorithm>
#include <map>
#include <cmath>
#include <iomanip>
#include <limits>

#include "instance.h"

namespace scheduling
{

    struct JobScheduleInfo
    {
        std::string job_name = "UNKNOWN";
        int job_id = -1;
        int64_t processing_time = 0;
        double start_time = -1.0;
        double end_time = -1.0;
        std::string assigned_machine_name = "UNASSIGNED";
        int assigned_machine_id = -1;
    };

    class Solution
    {
    public:
        std::string status = "NOT_SOLVED";
        double lb = 0.0;
        double runtime_seconds = 0.0;
        std::string solver_name = "Unknown";
        std::vector<JobScheduleInfo> schedule; // Primary representation

        Solution() = default;

        // Calculates C_max based on the current 'schedule'. Returns NaN if invalid.
        double getMakespanValue() const;

        // Calculates Sum Cj based on the current 'schedule'. Returns NaN if invalid.
        double getObjectiveValue() const;

        // Checks feasibility (overlaps, energy, etc.) based on 'schedule' and instance.
        bool isFeasible(const InstanceData &instance) const;

        // Prints summary and optionally details. Requires instance for energy calc.
        void print(const InstanceData &instance, std::ostream &out = std::cout, bool print_details = true) const;

    private:
        std::map<std::string, double> getMachineMakespans() const;
        double calculateEnergyCost(const std::map<std::string, double> &makespans, const InstanceData &instance) const;
        bool checkMachineOverlaps() const;
    };

} // namespace scheduling

#endif // SOLUTION_H