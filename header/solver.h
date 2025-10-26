      
#ifndef SOLVER_H
#define SOLVER_H

#include "instance.h"
#include "solution.h"
// ... other necessary includes (string, vector, cstdint, iostream) ...

namespace scheduling {

// Abstract Solver Base Class
class Solver {
public:
    explicit Solver(InstanceData data) : instance_data_(std::move(data)) {}
    virtual ~Solver() = default;

    // Derived classes implement this to solve and return the result object.
    virtual Solution solve(double time_limit_seconds) = 0;

    const InstanceData& getInstanceData() const { return instance_data_; }

protected:
    InstanceData instance_data_;

private:
    Solver(const Solver&) = delete;
    Solver& operator=(const Solver&) = delete;
};

} // namespace scheduling
#endif // SOLVER_H

    