#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include <stdexcept>
#include <memory>
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <filesystem>

#include "../header/instance.h"
#include "../header/solver.h"
#include "../header/solution.h"
#include "../header/CPOSolver.h"
#include "../header/OrtoolSolver.h"
#include "../header/MILPSolver.h"
#include "../header/HybridMILPSolver.h"
#include "../header/CountMILPSolver.h"
#include "../header/column_generation.h"

// Main function directly handles parsing and execution
int main(int argc, char *argv[])
{
    std::string instance_name = "T_1716";
    std::string solver_choice = "milp"; // Default
    std::string output_directory = ".";    // Default
    double solve_time_limit = 3600.0;

    // --- Argument Parsing ---
    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];
        if (arg == "-instanceName" && i + 1 < argc)
        {
            instance_name = argv[++i];
        }
        else if (arg == "-solver" && i + 1 < argc)
        {
            solver_choice = argv[++i];
            std::transform(solver_choice.begin(), solver_choice.end(), solver_choice.begin(), ::tolower);
        }
        else if (arg == "--output" && i + 1 < argc)
        {
            output_directory = argv[++i];
        }
        else if ((arg == "-timeLimit" || arg == "--time-limit") && i + 1 < argc)
        {
            solve_time_limit = std::stod(argv[++i]);
        }
    }

    // --- Validate Arguments ---
    if (instance_name.empty())
    {
        std::cerr << "Error: -instanceName required." << std::endl;
        std::cerr << "Usage: " << argv[0] << " -instanceName <name> [--output <dir>] [-solver <cpoptimizer|ortools|milp|hybrid|cg>] [-timeLimit <seconds>]" << std::endl;
        return EXIT_FAILURE;
    }
    if (solver_choice != "cpoptimizer" && solver_choice != "ortools" && solver_choice != "milp" && solver_choice != "hybrid" && solver_choice != "countmilp" && solver_choice != "cg")
    {
        std::cerr << "Error: Invalid solver '" << solver_choice << "'. Use 'cpoptimizer', 'ortools', 'milp', 'hybrid', 'countmilp', or 'cg'." << std::endl;
        return EXIT_FAILURE;
    }

    // --- Construct Paths ---
    std::string instance_file_basename = instance_name;
    if (instance_file_basename.rfind(".txt") == std::string::npos)
    {
        instance_file_basename += ".txt"; // Assume instance files end with .txt
    }
    std::string instance_folder = "/home/mtthanh/code_/JobScheduling/Paper_data/Instances-and-experimental_results/_data/"; // Adjust path
    std::string instance_filepath = instance_folder + instance_file_basename;

    std::string solver_output_dir = output_directory + "/" + solver_choice;
    std::string detailed_output_filepath = solver_output_dir + "/" + instance_name + ".txt";

    // tạo folder nếu chưa có
    std::filesystem::create_directories(solver_output_dir);
    // --- Instance Reading ---
    std::cout << "Reading instance: " << instance_filepath << std::endl;
    scheduling::InstanceData current_instance;
    if (!scheduling::ReadInstanceFromFile(instance_filepath, current_instance))
    {
        std::cerr << "Failed to read instance." << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "Instance Read (Jobs: " << current_instance.num_jobs
              << ", Machines: " << current_instance.num_machines << ")" << std::endl;

    // --- Solver Creation & Execution ---
    std::unique_ptr<scheduling::Solver> solver;
    scheduling::Solution solution;

    try
    {
        std::cout << "\nCreating Solver: " << solver_choice << std::endl;
        if (solver_choice == "cpoptimizer")
        {
            solver = std::make_unique<scheduling::CPOptimizerSolver>(current_instance);
        }
        else if (solver_choice == "ortools")
        { // ortools
            solver = std::make_unique<scheduling::OrToolsSolver>(current_instance);
        }
        else if (solver_choice == "milp")
        {
            solver = std::make_unique<scheduling::MILPSolver>(current_instance);
        }
        else if (solver_choice == "hybrid")
        {
            solver = std::make_unique<scheduling::HybridMILPSolver>(current_instance);
        }
        else if (solver_choice == "countmilp")
        {
            solver = std::make_unique<scheduling::CountMILPSolver>(current_instance);
        }
        else if (solver_choice == "cg")
        {
            solver = std::make_unique<scheduling::ColumnGenerationSolver>(current_instance);
        }

        std::cout << "Solving (Time Limit: " << solve_time_limit << "s)..." << std::endl;
        solution = solver->solve(solve_time_limit);

        std::string csv_filepath = output_directory + "/results.csv";

        // Check nếu file chưa tồn tại → ghi header
        bool file_exists = std::ifstream(csv_filepath).good();

        std::ofstream csv_file(csv_filepath, std::ios::app);
        if (!csv_file.is_open())
        {
            std::cerr << "Error: Cannot open CSV file!" << std::endl;
        }
        else
        {
            
            if (solver_choice != "cg") {
                if (!file_exists) { csv_file << "Instance,Model,Objective,Gap,Runtime,Status\n";}
                double obj = solution.getObjectiveValue();
                double lb = solution.lb; // giả sử solution có trường này, nếu không thì để -1

                std::cout << "Objective: " << obj << std::endl;
                std::cout << "Lower Bound: " << lb << std::endl;
                std::cout << "Energy Limit (U_hat): " << current_instance.CalculateEnergyLimitHat() << std::endl;
                double gap = -1.0; // default nếu không có
                // if (solution.status == "Optimal")
                // {
                //     gap = 0.0;
                // }

                gap = (solution.lb > 0) ? ((obj - solution.lb) / obj) * 100.0 : -1.0;
                // nếu sau này ông có best bound → update chỗ này

                csv_file << instance_name << ","
                        << solver_choice << ","
                        << std::fixed << std::setprecision(2) << obj << ","
                        << gap << ","
                        << solution.runtime_seconds << ","
                        << solution.status << "\n";

                csv_file.close();
                std::cout << "Saved CSV result to: " << csv_filepath << std::endl;
            }

            else {
                if (!file_exists) { csv_file << "Instance,Model,Lb,Runtime\n";}
                csv_file << instance_name << ","
                        << solver_choice << ","
                        << std::fixed << std::setprecision(2) << solution.lb << ","
                        << solution.runtime_seconds << "\n";
            }
        }

        std::cout << "Writing solution details to: " << detailed_output_filepath << std::endl;
        std::ofstream detailed_out_file(detailed_output_filepath);
        if (!detailed_out_file.is_open())
        {
            std::cerr << "Error: Could not open output file '" << detailed_output_filepath << "'!" << std::endl;
            // Continue execution, but report the error
        }
        else
        {
            solution.print(current_instance, detailed_out_file, true);
            detailed_out_file.close();
            std::cout << "Successfully wrote solution details." << std::endl;
        }

        std::cout << "\nSolver Status: " << solution.status << std::endl;
        std::cout << "Objective Value: " << std::fixed << std::setprecision(2) << solution.getObjectiveValue() << std::endl;
    }
    catch (const std::exception &e)
    {
        std::cerr << "\nAn error occurred during solver execution: " << e.what() << std::endl;
        return EXIT_FAILURE;
    }

    std::cout << "\nExecution finished." << std::endl;
    std::cout << detailed_output_filepath << std::endl;
    return EXIT_SUCCESS;
}
