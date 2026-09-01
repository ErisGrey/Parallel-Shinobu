#ifndef INSTANCE_H
#define INSTANCE_H

#include <vector>
#include <cstdint>
#include <string>

namespace scheduling
{

  int64_t CalculateEnergyUpperBound(
      int num_machines,
      int num_jobs,
      const std::vector<int64_t> &processing_times, // Assumes original order
      const std::vector<int64_t> &unit_costs        // Assumes sorted l_i
  );

  struct InstanceData
  {
    std::string filepath;
    std::string ins_name;
    int num_machines;
    int num_jobs;
    double ctrl_factor;
    double energy_up_bound;
    std::vector<int64_t> processing_times;
    std::vector<int64_t> unit_costs;

    // Constructor mặc định
    InstanceData() : num_machines(0), num_jobs(0), ctrl_factor(0.0), energy_up_bound(0.0) {}

    // Constructor cũ vẫn hữu ích
    InstanceData(int m, int n, double factor,
                 std::vector<int64_t> p_times,
                 std::vector<int64_t> u_costs)
        : num_machines(m), num_jobs(n), ctrl_factor(factor),
          energy_up_bound(0.0),
          processing_times(std::move(p_times)),
          unit_costs(std::move(u_costs)) {}

    int64_t CalculateEnergyLimitHat() const;
  };

  bool ReadInstanceFromFile(const std::string &filename, InstanceData &out_data);

} // namespace scheduling

#endif // INSTANCE_H