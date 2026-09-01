// ============================================================
//  column_generation.cpp
//  Cải tiến:
//    1. Reverse DP  — O(n·R_max) thay vì O(n·R_max²)
//    2. Multi-column per machine — mỗi lần pricing trả về mọi k tốt
//    3. Dual Smoothing (EMA) — giảm oscillation, hội tụ mượt hơn
//    4. Adaptive heuristic threshold
//    5. Rolling-row memory để tiết kiệm RAM
//
//  Header cần đổi signature solvePricing:
//    - Cũ: PricingResult solvePricing(...)
//    + Mới: std::vector<PricingResult> solvePricing(...)
// ============================================================

#include "../header/column_generation.h"
#include <chrono>
#include <iostream>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <set>

ILOSTLBEGIN

namespace scheduling
{

    // ============================================================
    // CONSTRUCTOR
    // ============================================================

    ColumnGenerationSolver::ColumnGenerationSolver(const InstanceData &instance_data)
        : Solver(instance_data) {}

    // ============================================================
    // HELPER: SPT cost
    // ============================================================

    double ColumnGenerationSolver::computeSPTCost(const std::vector<double> &p,
                                                  const std::vector<int> &jobs)
    {
        int sz = (int)jobs.size();
        double cost = 0.0;
        for (int r = 0; r < sz; ++r)
            cost += p[jobs[r]] * (sz - r);
        return cost;
    }

    // ============================================================
    //  REVERSE-DP PRICING  —  O(n · R_max) per call
    //
    //  Định nghĩa:
    //    dp[j][k] = chi phí net tối thiểu khi chọn đúng k job từ {j, ..., n-1}
    //
    //  Transition (j từ n-1 xuống 0):
    //    skip : dp[j][k] = dp[j+1][k]
    //    incl : dp[j][k] = dp[j+1][k-1] + p[j]·k − π[j] − σ·c_i·p[j]
    //
    //  Đúng vì: job j khi thuộc k job được chọn từ {j..n-1}
    //           đóng góp p[j]·k = p[job] × (# job từ nó đến cuối, kể cả nó)
    //           — đúng với công thức SPT.
    //
    //  Trả về: tất cả cột có RC âm, sort theo RC tăng dần (âm nhất trước).
    //          Nếu không có cột âm → trả về cột tốt nhất để tính LB.
    // ============================================================

    std::vector<PricingResult> ColumnGenerationSolver::solvePricing(
        int n, const std::vector<double> &p,
        double c_i, double mu_i,
        const std::vector<double> &pi,
        double sigma,
        bool exact,
        double heur_threshold) // ngưỡng adaptive, mặc định -1e-1
    {
        const double INF = 1e20;
        const double EPS_RC = 1e-6;

        int m_inst = instance_data_.num_machines;

        // ── FIX 1: Exact mode phải dùng R_max = n để LB hợp lệ ────────
        // Heuristic mode vẫn giữ truncation để tiết kiệm thời gian.
        int R_max;
        if (exact)
        {
            R_max = n; // Phải xét đủ mọi k để LB là lower bound hợp lệ
        }
        else
        {
            R_max = std::min(n, std::max(40, 2 * n / std::max(m_inst, 1)));
        }

        // ── Rolling-row DP (tiết kiệm RAM) ─────────────────────────
        // dp_nxt[k] = dp[j+1][k],  dp_cur[k] = dp[j][k]
        std::vector<double> dp_nxt(R_max + 1, INF);
        std::vector<double> dp_cur(R_max + 1, INF);
        dp_nxt[0] = 0.0; // base: dp[n][0] = 0

        // Bảng chosen[j][k]: job j có được chọn không khi có k job từ {j..n-1}?
        // Cần để backtrack lấy danh sách job.
        std::vector<std::vector<int8_t>> chosen(n, std::vector<int8_t>(R_max + 1, 0));

        for (int j = n - 1; j >= 0; --j)
        {
            std::fill(dp_cur.begin(), dp_cur.end(), INF);
            double fixed = -pi[j] - sigma * c_i * p[j];
            int k_max_j = std::min(n - j, R_max);

            for (int k = 0; k <= k_max_j; ++k)
            {
                double val_skip = dp_nxt[k];
                double val_incl = INF;
                if (k >= 1 && dp_nxt[k - 1] < INF)
                    val_incl = dp_nxt[k - 1] + p[j] * (double)k + fixed;

                if (val_incl < val_skip)
                {
                    dp_cur[k] = val_incl;
                    chosen[j][k] = 1;
                }
                else
                {
                    dp_cur[k] = val_skip;
                    chosen[j][k] = 0;
                }
            }
            std::swap(dp_cur, dp_nxt);
            // Sau swap: dp_nxt = dp[j][*]
        }
        // dp_nxt[k] bây giờ = dp[0][k], tức là chi phí net tối ưu
        // khi chọn đúng k job từ toàn bộ {0..n-1}.

        // ── Hàm tiện ích: backtrack lấy job list ───────────────────
        auto backtrack = [&](int k) -> std::vector<int>
        {
            std::vector<int> jobs;
            int rem = k;
            for (int j = 0; j < n && rem > 0; ++j)
                if (chosen[j][rem])
                {
                    jobs.push_back(j);
                    --rem;
                }
            return jobs;
        };

        // ── Thu thập kết quả ────────────────────────────────────────
        std::vector<PricingResult> results;
        double threshold = exact ? -EPS_RC : heur_threshold;

        for (int k = 0; k <= R_max; ++k)
        {
            if (dp_nxt[k] >= INF)
                continue;
            double rc = dp_nxt[k] - mu_i;
            if (rc >= threshold)
                continue; // không đủ âm

            PricingResult pr;
            pr.reduced_cost = rc;
            pr.jobs = backtrack(k);
            results.push_back(std::move(pr));
        }

        // Sort: RC âm nhất trước
        std::sort(results.begin(), results.end(),
                  [](const PricingResult &a, const PricingResult &b)
                  { return a.reduced_cost < b.reduced_cost; });

        // Heuristic: giới hạn số cột để tránh column explosion
        if (!exact && (int)results.size() > 5)
            results.resize(5);

        // Nếu không có cột âm → trả best để tính LB
        if (results.empty())
        {
            PricingResult best;
            best.reduced_cost = 0.0;
            double best_val = INF;
            for (int k = 0; k <= R_max; ++k)
            {
                if (dp_nxt[k] < INF && dp_nxt[k] - mu_i < best_val)
                {
                    best_val = dp_nxt[k] - mu_i;
                    best.reduced_cost = best_val;
                    best.jobs = backtrack(k);
                }
            }
            results.push_back(std::move(best));
        }

        return results;
    }

    // ============================================================
    // INITIAL COLUMNS
    // ============================================================

    std::vector<Column> ColumnGenerationSolver::generateInitialColumns(
        int m, int n, const std::vector<double> &p,
        const std::vector<double> &c, double U_hat)
    {
        std::vector<Column> cols;

        auto addScheduleToPool = [&](std::vector<std::vector<int>> &machine_jobs)
        {
            for (int i = 0; i < m; ++i)
            {
                Column col;
                col.machine = i;
                col.jobs = machine_jobs[i];
                std::sort(col.jobs.begin(), col.jobs.end(),
                          [&](int a, int b)
                          { return p[a] < p[b]; });
                col.cost = computeSPTCost(p, col.jobs);
                col.load = 0;
                for (int j : col.jobs)
                    col.load += p[j];
                cols.push_back(col);
            }
        };

        // 1. Cột rỗng
        {
            std::vector<std::vector<int>> s(m);
            addScheduleToPool(s);
        }

        // 2. Dồn hết vào máy 0
        {
            std::vector<std::vector<int>> s(m);
            for (int j = 0; j < n; ++j)
                s[0].push_back(j);
            addScheduleToPool(s);
        }

        // 3. Round-Robin
        {
            std::vector<std::vector<int>> s(m);
            for (int j = 0; j < n; ++j)
                s[j % m].push_back(j);
            addScheduleToPool(s);
        }

        // 4. Reverse Round-Robin
        {
            std::vector<std::vector<int>> s(m);
            for (int j = 0; j < n; ++j)
                s[(n - 1 - j) % m].push_back(j);
            addScheduleToPool(s);
        }

        // 5. Heuristic dịch chuyển năng lượng
        {
            std::vector<std::vector<int>> s(m);
            for (int j = 0; j < n; ++j)
                s[0].push_back(j);
            double U = 0.0;
            for (int j = 0; j < n; ++j)
                U += c[0] * p[j];
            while (!s[0].empty())
            {
                int x = s[0].front();
                double remaining = U_hat - U;
                int theta = 0;
                for (int h = m - 1; h >= 1; --h)
                    if (p[x] * (c[h] - c[0]) <= remaining)
                    {
                        theta = h;
                        break;
                    }
                if (theta == 0)
                    break;
                s[0].erase(s[0].begin());
                s[theta].push_back(x);
                U += p[x] * (c[theta] - c[0]);
            }
            addScheduleToPool(s);
        }

        // 6. Randomized (10 kịch bản)
        srand(12345);
        for (int iter = 0; iter < 10; ++iter)
        {
            std::vector<std::vector<int>> s(m);
            for (int j = 0; j < n; ++j)
                s[rand() % m].push_back(j);
            addScheduleToPool(s);
        }

        std::cout << "  [Hinit] Generated " << cols.size()
                  << " initial columns to warm-start RMP." << std::endl;
        return cols;
    }

    // ============================================================
    // LOWER BOUNDS (file-local helpers)
    // ============================================================

    static double computePreemptionLB(int m, int n, const std::vector<double> &p)
    {
        double lb = 0.0;
        for (int j = 0; j < n; ++j)
            lb += p[n - 1 - j] * (j / m + 1);
        return lb;
    }

    static double computeLoadLB(int m, int n, const std::vector<double> &p)
    {
        double total = 0.0;
        for (int j = 0; j < n; ++j)
            total += p[j];
        return total / m;
    }

    // ============================================================
    // MAIN SOLVER
    // ============================================================

    Solution ColumnGenerationSolver::solve(double time_limit_seconds)
    {
        (void)time_limit_seconds; // chưa dùng đến, có thể thêm time check trong loop CG sau này
        Solution solution;
        solution.solver_name = "ColumnGeneration";

        IloEnv env;
        try
        {
            IloInt n = instance_data_.num_jobs;
            IloInt m = instance_data_.num_machines;
            double U_hat = instance_data_.CalculateEnergyLimitHat();

            std::vector<double> p(instance_data_.processing_times.begin(),
                                  instance_data_.processing_times.end());
            std::vector<double> c(instance_data_.unit_costs.begin(),
                                  instance_data_.unit_costs.end());
            std::sort(p.begin(), p.end());

            std::vector<Column> all_columns =
                generateInitialColumns(m, n, p, c, U_hat);

            auto buildJobFlags = [&](const Column &col)
            {
                std::vector<bool> flags(n, false);
                for (int j : col.jobs)
                    flags[j] = true;
                return flags;
            };

            // ══════════════════════════════════════════════════════════
            // PHASE 1: COLUMN GENERATION
            // ══════════════════════════════════════════════════════════
            std::cout << "========================================" << std::endl;
            std::cout << "  PHASE 1: COLUMN GENERATION            " << std::endl;
            std::cout << "========================================" << std::endl;

            const int CG_MAX_ITER = 100000;
            const double EPS = 1e-6;
            double lp_optimal = 0.0;
            std::cout << "Energy limit (U_hat): " << U_hat << std::endl;

            {
                std::set<std::pair<int, std::vector<int>>> seen_col_keys;
                for (const auto &col : all_columns)
                {
                    std::vector<int> sj = col.jobs;
                    std::sort(sj.begin(), sj.end());
                    seen_col_keys.insert({col.machine, sj});
                }

                // double prev_lp = 1e20;
                // int stall_count = 0;

                double preempt_lb = computePreemptionLB(m, n, p);
                double load_lb = computeLoadLB(m, n, p);
                std::cout << "  Preemption LB = " << preempt_lb
                          << "  |  Avg load LB = " << load_lb << std::endl;

                double best_lb_safe = preempt_lb;

                // ── Dual Smoothing (EMA) ──────────────────────────────
                // π_use = α·π_current + (1−α)·π_prev
                // Giảm oscillation, hội tụ mượt hơn trong những vòng đầu.
                const double SMOOTH_ALPHA = 0.75; // weight trên dual hiện tại
                std::vector<double> mu_sm(m, 0.0), pi_sm(n, 0.0);
                double sigma_sm = 0.0;
                bool smoothing_started = false;

                // ── Build RMP ─────────────────────────────────────────
                IloModel rmp(env);
                IloObjective rmp_obj = IloMinimize(env);
                rmp.add(rmp_obj);

                IloRangeArray mach_con(env);
                for (int i = 0; i < m; ++i)
                    mach_con.add(IloRange(env, 1.0, 1.0));
                rmp.add(mach_con);

                IloRangeArray job_con(env);
                for (int j = 0; j < n; ++j)
                    job_con.add(IloRange(env, 1.0, 1.0));
                rmp.add(job_con);

                IloRange energy_con(env, -IloInfinity, U_hat);
                rmp.add(energy_con);

                IloNumVarArray lambda(env);

                int initial_NC = (int)all_columns.size();
                std::vector<std::vector<bool>> initial_col_flags(initial_NC);
                for (int s = 0; s < initial_NC; ++s)
                    initial_col_flags[s] = buildJobFlags(all_columns[s]);

                for (int s = 0; s < initial_NC; ++s)
                {
                    IloNumColumn col_def = rmp_obj(all_columns[s].cost);
                    col_def += mach_con[all_columns[s].machine](1.0);
                    for (int j = 0; j < n; ++j)
                        if (initial_col_flags[s][j])
                            col_def += job_con[j](1.0);
                    col_def += energy_con(c[all_columns[s].machine] * all_columns[s].load);
                    lambda.add(IloNumVar(col_def, 0.0, IloInfinity, ILOFLOAT));
                    col_def.end();
                }

                // Dynamic Big-M dummy columns
                double max_p = *std::max_element(p.begin(), p.end());
                double max_c = *std::max_element(c.begin(), c.end());
                double BIG_M = n * max_p * max_c * 2.0;

                for (int j = 0; j < n; ++j)
                {
                    IloNumColumn col_def = rmp_obj(BIG_M);
                    col_def += job_con[j](1.0);
                    lambda.add(IloNumVar(col_def, 0.0, IloInfinity, ILOFLOAT));
                    col_def.end();
                }

                IloCplex cplex(rmp);
                cplex.setOut(env.getNullStream());
                cplex.setParam(IloCplex::Param::RootAlgorithm, IloCplex::Barrier);

                auto start_time = std::chrono::high_resolution_clock::now();
                int total_cols_added = 0;
                int total_cols_deduped = 0;

                // ── FIX 3: Hàm addColumnToRMP — hỗ trợ cột rỗng (jobs = []) ──
                auto addColumnToRMP = [&](int machine, const std::vector<int> &jobs,
                                          int &dup_cols, int &new_cols) -> bool
                {
                    std::vector<int> sj = jobs;
                    std::sort(sj.begin(), sj.end());
                    auto key = std::make_pair(machine, sj); // sj=[] cho cột rỗng — OK
                    if (seen_col_keys.count(key))
                    {
                        ++dup_cols;
                        ++total_cols_deduped;
                        return false;
                    }
                    seen_col_keys.insert(key);

                    Column col;
                    col.machine = machine;
                    col.jobs = jobs;                        // jobs có thể rỗng
                    col.cost = computeSPTCost(p, col.jobs); // = 0 nếu rỗng
                    col.load = 0;
                    for (int j : col.jobs)
                        col.load += p[j]; // = 0 nếu rỗng
                    all_columns.push_back(col);

                    IloNumColumn col_def = rmp_obj(col.cost); // cost=0 nếu rỗng
                    col_def += mach_con[machine](1.0);
                    for (int j : jobs)
                        col_def += job_con[j](1.0);               // không thêm gì nếu rỗng
                    col_def += energy_con(c[machine] * col.load); // energy=0 nếu rỗng
                    lambda.add(IloNumVar(col_def, 0.0, IloInfinity, ILOFLOAT));
                    col_def.end();

                    ++new_cols;
                    ++total_cols_added;
                    return true;
                };

                // ── Main CG loop ───────────────────────────────────────
                for (int cg_iter = 1; cg_iter <= CG_MAX_ITER; ++cg_iter)
                {
                    // Algorithm switch: barrier → primal simplex sau 50 vòng
                    if (cg_iter == 50)
                    {
                        cplex.setParam(IloCplex::Param::RootAlgorithm, IloCplex::Primal);
                        std::cout << "  [Algo Switch] Barrier → Primal Simplex." << std::endl;
                    }

                    if (!cplex.solve())
                    {
                        std::cerr << "RMP infeasible at iter " << cg_iter << std::endl;
                        break;
                    }

                    lp_optimal = cplex.getObjValue();

                    // ── Lấy duals thực ───────────────────────────────
                    std::vector<double> mu(m), pi(n);
                    for (int i = 0; i < m; ++i)
                        mu[i] = cplex.getDual(mach_con[i]);
                    for (int j = 0; j < n; ++j)
                        pi[j] = cplex.getDual(job_con[j]);
                    double sigma = cplex.getDual(energy_con);

                    // ── Dual Smoothing (EMA) ──────────────────────────
                    // Bắt đầu smooth sau vòng 10 để LP đã ổn định
                    if (cg_iter >= 10)
                    {
                        if (!smoothing_started)
                        {
                            // Khởi tạo smooth = dual hiện tại
                            mu_sm = mu;
                            pi_sm = pi;
                            sigma_sm = sigma;
                            smoothing_started = true;
                        }
                        else
                        {
                            for (int i = 0; i < m; ++i)
                                mu_sm[i] = SMOOTH_ALPHA * mu[i] + (1.0 - SMOOTH_ALPHA) * mu_sm[i];
                            for (int j = 0; j < n; ++j)
                                pi_sm[j] = SMOOTH_ALPHA * pi[j] + (1.0 - SMOOTH_ALPHA) * pi_sm[j];
                            sigma_sm = SMOOTH_ALPHA * sigma + (1.0 - SMOOTH_ALPHA) * sigma_sm;
                        }
                    }
                    else
                    {
                        mu_sm = mu;
                        pi_sm = pi;
                        sigma_sm = sigma;
                    }

                    // ── Adaptive heuristic threshold ──────────────────
                    // Siết dần khi LP đã hội tụ (gap với LB nhỏ)
                    double gap_ratio = (lp_optimal > EPS)
                                           ? (lp_optimal - best_lb_safe) / lp_optimal
                                           : 1.0;
                    double heur_thr = (gap_ratio > 0.05)   ? -1e-1
                                      : (gap_ratio > 0.01) ? -1e-2
                                                           : -1e-3;

                    bool force_exact = (cg_iter % 50 == 0);
                    bool col_found = false;
                    int new_cols = 0;
                    int dup_cols = 0;
                    bool is_exact_run = false;

                    // Lagrangian LB base = dual_obj (chuẩn, không phụ thuộc primal-dual gap)
                    // LB = Σμᵢ + Σπⱼ + σ·U_hat + Σᵢ min_RC_i
                    double dual_obj = sigma * (double)U_hat;
                    for (int i = 0; i < m; ++i) dual_obj += mu[i];
                    for (int j = 0; j < n; ++j) dual_obj += pi[j];
                    double current_exact_lb = dual_obj;

                    // ── BƯỚC 1: Heuristic pricing (duals đã smooth) ───
                    if (!force_exact)
                    {
                        for (int i = 0; i < m; ++i)
                        {
                            // Dùng smooth duals cho heuristic để giảm oscillation
                            auto prs = solvePricing(n, p, c[i], mu_sm[i],
                                                    pi_sm, sigma_sm,
                                                    /*exact=*/false, heur_thr);
                            for (auto &pr : prs)
                            {
                                if (pr.reduced_cost < -EPS)
                                    // FIX 2: Bỏ "!pr.jobs.empty()" — cột rỗng hợp lệ
                                    if (addColumnToRMP(i, pr.jobs, dup_cols, new_cols))
                                        col_found = true;
                            }
                        }
                    }

                    // ── BƯỚC 2: Exact pricing khi heuristic thất bại / bị ép ──
                    if (!col_found || force_exact)
                    {
                        is_exact_run = true;
                        col_found = false;

                        for (int i = 0; i < m; ++i)
                        {
                            // Exact pricing dùng duals thực (không smooth) để LB chính xác
                            auto prs = solvePricing(n, p, c[i], mu[i],
                                                    pi, sigma,
                                                    /*exact=*/true, -1e-6);

                            // LB: chỉ cộng RC âm nhất mỗi máy (prs đã sort âm nhất trước)
                            // LB hợp lệ vì R_max = n trong exact mode
                            if (!prs.empty() && prs[0].reduced_cost < 0.0)
                                current_exact_lb += prs[0].reduced_cost;

                            for (auto &pr : prs)
                            {
                                if (pr.reduced_cost < -EPS)
                                    // FIX 2: Bỏ filter !pr.jobs.empty()
                                    if (addColumnToRMP(i, pr.jobs, dup_cols, new_cols))
                                        col_found = true;
                            }
                        }
                    }

                    if (is_exact_run)
                        best_lb_safe = std::max(best_lb_safe, current_exact_lb);

                    auto now = std::chrono::high_resolution_clock::now();
                    double elapsed = std::chrono::duration<double>(now - start_time).count();

                    if (cg_iter % 10 == 0 || !col_found || cg_iter <= 5 || is_exact_run)
                    {
                        std::cout << "  iter " << cg_iter
                                  << std::fixed << std::setprecision(2)
                                  << " | LP=" << lp_optimal
                                  << " | LB=" << best_lb_safe
                                  << " | gap=" << (lp_optimal > 0 ? 100.0 * (lp_optimal - best_lb_safe) / lp_optimal : 0.0) << "%"
                                  << " | cols=" << all_columns.size()
                                  << " | +new=" << new_cols
                                  << " | +dup=" << dup_cols
                                  << " | t=" << elapsed << "s"
                                  << (is_exact_run ? " [Exact]" : " [Heur]")
                                  << std::endl;
                    }

                    if (!col_found)
                    {
                        // Re-solve RMP với primal simplex để loại bỏ barrier numerical noise
                        cplex.setParam(IloCplex::Param::RootAlgorithm, IloCplex::Primal);
                        cplex.solve();
                        double lp_clean = cplex.getObjValue();

                        std::cout << "\n  -> CG CONVERGED."
                                  << std::fixed << std::setprecision(2)
                                  << "  LP* = " << lp_clean
                                  << "  |  LB_safe = " << best_lb_safe
                                  << "  |  cols added = " << total_cols_added
                                  << "  |  deduped = " << total_cols_deduped
                                  << std::endl;
                        // Tại convergence: primal LP = LP_master = valid LB cho ILP
                        // Lấy max để không tụt so với Lagrangian bound đã tích lũy
                        best_lb_safe = std::max(best_lb_safe, lp_clean);
                        lp_optimal = lp_clean;
                        break;
                    }

                    // // ── Stall detection ───────────────────────────────
                    // if (cg_iter % 100 == 0)
                    // {
                    //     double improvement =
                    //         (prev_lp - lp_optimal) / std::max(1.0, std::abs(prev_lp));
                    //     if (improvement < 0.001 && cg_iter > 200)
                    //     {
                    //         ++stall_count;
                    //         if (stall_count >= 10)
                    //         {
                    //             std::cout << "\n  -> CG STALLED. LP = "
                    //                       << std::fixed << std::setprecision(2)
                    //                       << lp_optimal << std::endl;
                    //             best_lb_safe = std::max(best_lb_safe, lp_optimal);
                    //             break;
                    //         }
                    //     }
                    //     else
                    //     {
                    //         stall_count = 0;
                    //     }
                    //     prev_lp = lp_optimal;
                    // }

                    if (elapsed > 3600.0)
                    {
                        std::cout << "\n  -> TIME LIMIT. LB = " << best_lb_safe << std::endl;
                        lp_optimal = best_lb_safe;
                        break;
                    }
                }

                auto fin = std::chrono::high_resolution_clock::now();
                double runtime1 = std::chrono::duration<double>(fin - start_time).count();

                // ── Giải lại RMP lần cuối bằng primal để có giá trị chính xác ─
                cplex.setParam(IloCplex::Param::RootAlgorithm, IloCplex::Primal);
                cplex.solve();
                // lp_optimal = cplex.getObjValue();
                solution.lb = best_lb_safe;
                solution.runtime_seconds = runtime1;

                // ── In cột cuối cùng ─────────────────────────────────
                std::cout << "\n--- FINAL COLUMNS (lambda > 0) ---" << std::endl;
                IloNumArray lam_vals(env);
                cplex.getValues(lam_vals, lambda);
                for (int s = 0; s < (int)all_columns.size(); ++s)
                {
                    double val = lam_vals[s];
                    if (val > 1e-6)
                    {
                        const Column &col = all_columns[s];
                        std::cout << "  s=" << s
                                  << " | M=" << col.machine
                                  << " | lam=" << val
                                  << " | cost=" << col.cost
                                  << " | jobs=[";
                        for (int j : col.jobs)
                            std::cout << j << " ";
                        std::cout << "]" << std::endl;
                    }
                }
                lam_vals.end();

                lambda.end();
                mach_con.end();
                job_con.end();
                cplex.end();
                rmp_obj.end();
                rmp.end();
            }

            // // ══════════════════════════════════════════════════════════
            // // PHASE 2: EXACT STRUCTURAL HYBRID MILP
            // // ══════════════════════════════════════════════════════════
            // std::cout << "\n========================================" << std::endl;
            // std::cout << "  PHASE 2: EXACT STRUCTURAL HYBRID MILP " << std::endl;
            // std::cout << "========================================" << std::endl;

            // int NC = (int)all_columns.size();
            // IloModel hybrid_model(env);

            // IloArray<IloNumVarArray> x(env, m);
            // IloArray<IloNumVarArray> C_var(env, m);
            // for (IloInt i = 0; i < m; ++i)
            // {
            //     x[i]     = IloNumVarArray(env, n, 0, 1, ILOINT);
            //     C_var[i] = IloNumVarArray(env, n, 0.0, IloInfinity, ILOFLOAT);
            // }
            // IloNumVarArray theta(env, m, 0.0, IloInfinity, ILOFLOAT);
            // IloNumVarArray lambda(env, NC, 0.0, 1.0, ILOFLOAT);

            // IloExpr objHybrid(env);
            // for (IloInt i = 0; i < m; ++i) objHybrid += theta[i];
            // hybrid_model.add(IloMinimize(env, objHybrid));

            // for (IloInt j = 0; j < n; ++j)
            // {
            //     IloExpr assign(env);
            //     for (IloInt i = 0; i < m; ++i) assign += x[i][j];
            //     hybrid_model.add(assign == 1);
            //     assign.end();
            // }

            // IloExpr nrgHybrid(env);
            // for (IloInt i = 0; i < m; ++i)
            //     for (IloInt j = 0; j < n; ++j)
            //         nrgHybrid += c[i] * p[j] * x[i][j];
            // hybrid_model.add(nrgHybrid <= U_hat);
            // nrgHybrid.end();

            // for (IloInt i = 0; i < m; ++i)
            // {
            //     for (IloInt j = 0; j < n; ++j)
            //     {
            //         IloInt max_jobs = n - j;
            //         hybrid_model.add(C_var[i][j] <= max_jobs * x[i][j]);
            //         IloExpr sum_sub(env);
            //         for (IloInt k = j; k < n; ++k) sum_sub += x[i][k];
            //         hybrid_model.add(C_var[i][j] >= sum_sub - max_jobs * (1 - x[i][j]));
            //         sum_sub.end();
            //     }
            //     IloExpr compact_cost(env);
            //     for (IloInt j = 0; j < n; ++j) compact_cost += p[j] * C_var[i][j];
            //     hybrid_model.add(theta[i] >= compact_cost);
            //     compact_cost.end();
            // }

            // IloCplex hybrid_cplex(hybrid_model);
            // hybrid_cplex.setParam(IloCplex::Param::Emphasis::MIP, 2);
            // hybrid_cplex.setParam(IloCplex::Param::TimeLimit, time_limit_seconds);

            // std::cout << "  Starting CPLEX Branch & Cut..." << std::endl;
            // auto start_time = std::chrono::high_resolution_clock::now();

            // if (hybrid_cplex.solve())
            // {
            //     auto   end_time = std::chrono::high_resolution_clock::now();
            //     double runtime  = std::chrono::duration<double>(end_time - start_time).count();

            //     IloAlgorithm::Status status  = hybrid_cplex.getStatus();
            //     double               obj_val = hybrid_cplex.getObjValue();
            //     IloInt               num_rows = hybrid_cplex.getNrows();
            //     IloInt               num_cols = hybrid_cplex.getNcols();
            //     double               gap_pct  = hybrid_cplex.getMIPRelativeGap() * 100.0;

            //     std::cout << "\n========================================" << std::endl;
            //     std::cout << (status == IloAlgorithm::Optimal
            //                   ? ">>> OPTIMAL SOLUTION FOUND! <<<"
            //                   : ">>> FEASIBLE SOLUTION (TIME LIMIT) <<<") << std::endl;
            //     std::cout << "  Objective:  " << obj_val    << std::endl;
            //     std::cout << "  LP Bound:   " << lp_optimal << std::endl;
            //     std::cout << "  Runtime:    " << runtime    << "s" << std::endl;
            //     std::cout << "  Nodes:      " << hybrid_cplex.getNnodes() << std::endl;
            //     std::cout << "  Gap:        " << gap_pct    << "%" << std::endl;
            //     std::cout << "  numCon:     " << num_rows   << std::endl;
            //     std::cout << "  numVar:     " << num_cols   << std::endl;
            //     std::cout << "========================================" << std::endl;

            //     double total_energy = 0.0;
            //     std::vector<std::vector<int>> machine_jobs(m);
            //     for (IloInt i = 0; i < m; ++i)
            //     {
            //         double m_load = 0.0;
            //         std::cout << "  Machine " << i << " (c=" << c[i] << "): ";
            //         for (IloInt j = 0; j < n; ++j)
            //         {
            //             if (hybrid_cplex.getValue(x[i][j]) > 0.5)
            //             {
            //                 machine_jobs[i].push_back((int)j);
            //                 std::cout << j << "(p=" << p[j] << ") ";
            //                 m_load += p[j];
            //             }
            //         }
            //         std::cout << "| load=" << m_load << std::endl;
            //         total_energy += c[i] * m_load;
            //     }
            //     std::cout << "  Total Energy: " << total_energy << " / " << U_hat << std::endl;

            //     // ── CSV ───────────────────────────────────────────────
            //     const std::string csv_path =
            //         "/home/mtthanh/code_/JobScheduling/Experiments/results.csv";
            //     bool csv_exists = std::ifstream(csv_path).good();
            //     std::ofstream csv_file(csv_path, std::ios::app);
            //     if (!csv_exists)
            //         csv_file << "name,obj,lb,gap,runtime,numCon,numVar,mach,job\n";
            //     csv_file << std::fixed << std::setprecision(6)
            //              << instance_data_.ins_name << ","
            //              << obj_val    << "," << lp_optimal << ","
            //              << gap_pct    << "," << runtime    << ","
            //              << num_rows   << "," << num_cols   << ","
            //              << m          << "," << n          << "\n";
            //     csv_file.close();
            //     std::cout << "  [CSV] Appended to " << csv_path << std::endl;

            //     // ── Solution TXT ──────────────────────────────────────
            //     const std::string sol_path =
            //         "/home/mtthanh/code_/JobScheduling/Experiments/Solution/"
            //         + instance_data_.ins_name + "_sol.txt";
            //     std::ofstream sol_file(sol_path);
            //     sol_file << "========================================\n";
            //     sol_file << "  SOLUTION REPORT\n";
            //     sol_file << "========================================\n";
            //     sol_file << "Status:      "
            //              << (status == IloAlgorithm::Optimal
            //                  ? "OPTIMAL" : "FEASIBLE (TIME LIMIT)") << "\n";
            //     sol_file << std::fixed << std::setprecision(6);
            //     sol_file << "Objective:   " << obj_val    << "\n";
            //     sol_file << "LP Bound:    " << lp_optimal << "\n";
            //     sol_file << "Runtime(s):  " << runtime    << "\n";
            //     sol_file << "Gap(%):      " << gap_pct    << "\n";
            //     sol_file << "numCon:      " << num_rows   << "\n";
            //     sol_file << "numVar:      " << num_cols   << "\n";
            //     sol_file << "Nodes:       " << hybrid_cplex.getNnodes() << "\n";
            //     sol_file << "Energy:      " << total_energy << " / " << U_hat << "\n";
            //     sol_file << "----------------------------------------\n";
            //     sol_file << "  ASSIGNMENT DETAIL\n";
            //     sol_file << "----------------------------------------\n";
            //     for (IloInt i = 0; i < m; ++i)
            //     {
            //         sol_file << "Machine " << i << "  (cost_rate=" << c[i] << "):\n";
            //         if (machine_jobs[i].empty()) { sol_file << "  (no jobs)\n"; continue; }
            //         double m_load = 0.0, m_cost = 0.0;
            //         int pos = 1;
            //         for (int j : machine_jobs[i])
            //         {
            //             m_load += p[j];
            //             m_cost += p[j] * pos;
            //             sol_file << "  pos=" << pos << "  job=" << j << "  p=" << p[j] << "\n";
            //             ++pos;
            //         }
            //         sol_file << "  >> load=" << m_load
            //                  << "  energy=" << c[i]*m_load
            //                  << "  theta~=" << m_cost << "\n";
            //     }
            //     sol_file << "========================================\n";
            //     sol_file.close();
            //     std::cout << "  [TXT] Written to " << sol_path << std::endl;

            // ── Build Solution object ─────────────────────────────
            // solution.status          = (status == IloAlgorithm::Optimal)
            //                            ? "Optimal" : "Feasible";
            // solution.lb              = lp_optimal;
            // solution.runtime_seconds = runtime;

            // for (IloInt i = 0; i < m; ++i)
            // {
            //     double cum = 0.0;
            //     for (int j : machine_jobs[i])
            //     {
            //         JobScheduleInfo info;
            //         info.job_name              = "J" + std::to_string(j);
            //         info.job_id                = j;
            //         info.processing_time       = (int64_t)p[j];
            //         info.assigned_machine_name = "M" + std::to_string(i);
            //         info.assigned_machine_id   = (int)i;
            //         info.start_time            = cum;
            //         info.end_time              = cum + p[j];
            //         cum                       += p[j];
            //         solution.schedule.push_back(info);
            //     }
            // }
            // }
            // else
            // {
            //     std::cout << "CPLEX could not find a solution." << std::endl;
            //     solution.status = "Infeasible";
            // }
        }
        catch (IloException &e)
        {
            std::cerr << "CPLEX: " << e << std::endl;
            solution.status = "Error";
        }
        catch (std::exception &e)
        {
            std::cerr << "STD: " << e.what() << std::endl;
            solution.status = "Error";
        }

        env.end();
        return solution;
    }

} // namespace scheduling