#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include <stdexcept>
#include <memory>
#include <fstream>
#include <iomanip>
#include <algorithm>

#include "../header/instance.h"
#include "../header/solver.h"
#include "../header/solution.h"
#include "../header/CPOSolver.h"
#include "../header/OrtoolSolver.h"

// Main function directly handles parsing and execution
int main(int argc, char *argv[])
{
    std::string instance_name = "";
    std::string solver_choice = "cpoptimizer"; // Default
    std::string output_directory = ".";        // Default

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
    }

    // --- Validate Arguments ---
    if (instance_name.empty())
    {
        std::cerr << "Error: -instanceName required." << std::endl;
        std::cerr << "Usage: " << argv[0] << " -instanceName <name> [--output <dir>] [-solver <cpoptimizer|ortools>]" << std::endl;
        return EXIT_FAILURE;
    }
    if (solver_choice != "cpoptimizer" && solver_choice != "ortools")
    {
        std::cerr << "Error: Invalid solver '" << solver_choice << "'. Use 'cpoptimizer' or 'ortools'." << std::endl;
        return EXIT_FAILURE;
    }

    // --- Construct Paths ---
    std::string instance_file_basename = instance_name;
    if (instance_file_basename.rfind(".txt") == std::string::npos)
    {
        instance_file_basename += ".txt"; // Assume instance files end with .txt
    }
    std::string instance_folder = "/home/orlab/backup_server_1/code_/JobScheduling/Paper_data/Instances-and-experimental_results/_data/"; // Adjust path
    std::string instance_filepath = instance_folder + instance_file_basename;
    std::string detailed_output_filepath = output_directory + "/" + instance_name + "_" + solver_choice + ".txt";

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
        else
        { // ortools
            solver = std::make_unique<scheduling::OrToolsSolver>(current_instance);
        }

        double solve_time_limit = 600.0;
        std::cout << "Solving (Time Limit: " << solve_time_limit << "s)..." << std::endl;
        solution = solver->solve(solve_time_limit);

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