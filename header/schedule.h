// header/schedule.h
#ifndef SCHEDULE_H
#define SCHEDULE_H

#include "../header/instance.h" // Include instance data definition
#include <string> // Cần cho std::string

namespace scheduling {

// Hàm giải quyết, nhận InstanceData và một định danh instance (ví dụ: or_nb)
void SolveSchedulingEnergyConstraint(const InstanceData& instance, const std::string& instance_id_tag);

} // namespace scheduling

#endif // SCHEDULE_H