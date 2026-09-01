#pragma once

#include <vector>
#include <string>

// CPLEX headers
#include <ilcplex/ilocplex.h>
#include "instance.h"
#include "solver.h"
#include "solution.h"
ILOSTLBEGIN

namespace scheduling {

// ============================================================
// DATA STRUCTURES
// ============================================================
// Một "column" trong RMP: lịch trình của 1 máy
struct Column
{
    int machine;           // Máy thực hiện
    std::vector<int> jobs; // Danh sách jobs (đã sort theo SPT)
    double cost;           // SPT cost = sum p[j] * (R - r)
    double load;           // Tổng processing time = sum p[j]
};

// Kết quả của pricing subproblem
struct PricingResult
{
    double reduced_cost;   // Reduced cost của column mới
    std::vector<int> jobs; // Tập jobs trong column mới
};

// ============================================================
// COLUMN GENERATION SOLVER
// ============================================================

class ColumnGenerationSolver : public Solver
{
public:
    // ── Constructor ──────────────────────────────────────────
    explicit ColumnGenerationSolver(const InstanceData &instance_data);

    // ── Public interface ─────────────────────────────────────
    // Phase 1 (CG) + Phase 2 (IP với CPLEX MIP solver)
    Solution solve(double time_limit_seconds) override;

private:
    // ── Core pricing & cost ───────────────────────────────────

    // SPT cost của một tập jobs: sum p[jobs[r]] * (R - r)
    double computeSPTCost(const std::vector<double> &p,
                          const std::vector<int> &jobs);

    // Pricing subproblem: DP tìm column reduced cost âm nhất
    std::vector<PricingResult> solvePricing(
                        int n, const std::vector<double> &p,
                        double c_i, double mu_i,
                        const std::vector<double> &pi,
                        double sigma,
                        bool   exact,
                        double heur_threshold);

    // ── Column pool ───────────────────────────────────────────

    // Sinh các columns khởi tạo (round-robin + cheapest machine + empty)
    std::vector<Column> generateInitialColumns(int m, int n,
                                               const std::vector<double> &p,
                                               const std::vector<double> &c,
                                               double U_hat);
};

} // namespace scheduling