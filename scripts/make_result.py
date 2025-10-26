# import os
# import re
# import glob
# import sys
# import csv

# # --- Configuration ---
# RESULTS_DIR = "../results2"
# OUTPUT_CSV_FILE = "results_summary_2.csv" # Name for the output CSV file

# # Keywords for CP Optimizer (Seems correct based on your first image)
# CPOPTIMIZER_KEYWORDS = {
#     "status": "Solver Status:",
#     "objective": "Objective (Sum Cj):",
#     "runtime": "Runtime (s):"
# }

# # --- !!! UPDATED OR-TOOLS KEYWORDS !!! ---
# # Based on the example file content you provided.
# ORTOOLS_KEYWORDS = {
#     "status": "Solver Status:",       # Matches the example
#     "objective": "Objective (Sum Cj):", # Matches the example
#     "runtime": "Runtime (s):"         # Matches the example
# }
# # --- End Configuration ---

# def parse_file(filepath, keywords_map):
#     """Parses file using regex, returns dict with status, objective, runtime."""
#     results = {"status": "N/A", "objective": "N/A", "runtime": "N/A"}
#     try:
#         with open(filepath, 'r') as f:
#             # Read line by line
#             for line in f:
#                 line = line.strip()
#                 for key_type, search_text in keywords_map.items():
#                     # Check if the line starts with the keyword (case-insensitive for status)
#                     # Use exact match for keywords now that we know them
#                     if line.startswith(search_text):
#                         try:
#                             # Split only on the first occurrence of ':'
#                             value = line.split(':', 1)[1].strip()
#                             # Handle potential extra info (like "(Limit: 89)" or units)
#                             # Take first part before space or (
#                             results[key_type] = value.split('(')[0].split()[0].strip()
#                             break # Found keyword for this line, move to next line
#                         except IndexError:
#                             # Keyword found, but no ':' or value after it
#                             print(f"Warning: Malformed line in {filepath}: {line}", file=sys.stderr)
#                             results[key_type] = "Parse Error" # Mark as error
#                             break
#     except FileNotFoundError:
#         print(f"Warning: File not found - {filepath}", file=sys.stderr)
#         results["status"] = "File Missing"
#     except Exception as e:
#         print(f"Warning: Error parsing {filepath}: {e}", file=sys.stderr)
#         results["status"] = "Parse Error"
#     return results

# # --- Main Execution ---
# if not os.path.isdir(RESULTS_DIR):
#     print(f"Error: Results directory '{RESULTS_DIR}' not found.", file=sys.stderr)
#     sys.exit(1)

# # Find all CP Optimizer files to identify instances
# cp_files1 = glob.glob(os.path.join(RESULTS_DIR, "T_*_cpoptimizer.txt"))
# cp_files2 = glob.glob(os.path.join(RESULTS_DIR, "T_*__cpoptimizer_precons.txt"))

# if not cp_files1 or not cp_files2:
#     print(f"No 'T_*_cpoptimizer.txt' files found in '{RESULTS_DIR}'.", file=sys.stderr)
#     sys.exit(1)

# # Extract instance names and sort them numerically
# instances = {}
# for cp_file in cp_files1:
#     # Regex to handle T_ followed by digits
#     match = re.search(r"^(T_\d+)_cpoptimizer\.txt$", os.path.basename(cp_file))
#     if match:
#         instance_name = match.group(1)
#         try:
#             # Extract number after 'T_' for sorting
#             instance_num = int(instance_name.split('_')[1])
#             instances[instance_num] = instance_name
#         except (IndexError, ValueError):
#             print(f"Warning: Could not parse instance number from '{instance_name}' in filename '{os.path.basename(cp_file)}'. Skipping.", file=sys.stderr)

# instances = {}
# for cp_file in cp_files2:
#     # Regex to handle T_ followed by digits
#     match = re.search(r"^(T_\d+)_ortools\.txt$", os.path.basename(cp_file))
#     if match:
#         instance_name = match.group(1)
#         try:
#             # Extract number after 'T_' for sorting
#             instance_num = int(instance_name.split('_')[1])
#             instances[instance_num] = instance_name
#         except (IndexError, ValueError):
#             print(f"Warning: Could not parse instance number from '{instance_name}' in filename '{os.path.basename(cp_file)}'. Skipping.", file=sys.stderr)


# # --- Write to CSV ---
# try:
#     with open(OUTPUT_CSV_FILE, 'w', newline='') as csvfile:
#         csv_writer = csv.writer(csvfile)

#         # Write Header Row
#         header = ["Instance", "Solver", "Status", "Objective", "Runtime (s)"]
#         csv_writer.writerow(header)

#         # Process sorted instances and write data rows
#         print(f"Processing {len(instances)} instances...")
#         for instance_num in sorted(instances.keys()):
#             instance_name = instances[instance_num]
#             cp_file1 = os.path.join(RESULTS_DIR, f"{instance_name}_cpoptimizer.txt")
#             cp_file2 = os.path.join(RESULTS_DIR, f"{instance_name}_cpoptimizer_precons.txt")
#             # or_file = os.path.join(RESULTS_DIR, f"{instance_name}_ortools_1.txt")

#             # print(f" - Processing {instance_name}...") # Optional detailed progress

#             cp_res1 = parse_file(cp_file1, CPOPTIMIZER_KEYWORDS)
#             cp_res2 = parse_file(cp_file2, CPOPTIMIZER_KEYWORDS)
#             # or_res = parse_file(or_file, ORTOOLS_KEYWORDS) # NOW uses the correct keywords

#             # Write CP Optimizer row
#             cp_row1 = [instance_name, "CP Optimizer", cp_res1['status'], cp_res1['objective'], cp_res1['runtime']]
#             cp_row2 = [instance_name, "CP Optimizer PreCons", cp_res2['status'], cp_res2['objective'], cp_res2['runtime']]
#             csv_writer.writerow(cp_row1)
#             csv_writer.writerow(cp_row2)

#             # Write OR-Tools row
#             # or_row = [instance_name, "OR-Tools", or_res['status'], or_res['objective'], or_res['runtime']]
#             # csv_writer.writerow(or_row)

#     print(f"Successfully wrote results to {OUTPUT_CSV_FILE}")

# except IOError as e:
#     print(f"Error writing to CSV file {OUTPUT_CSV_FILE}: {e}", file=sys.stderr)
#     sys.exit(1)
# except Exception as e:
#     print(f"An unexpected error occurred during CSV writing: {e}", file=sys.stderr)
#     sys.exit(1)


import os
import re
import glob
import sys
import csv

# --- Configuration ---
RESULTS_DIR = "./results2"
OUTPUT_CSV_FILE = "results_summary_2.csv"

CPOPTIMIZER_KEYWORDS = {
    "status": "Solver Status:",
    "objective": "Objective (Sum Cj):",
    "runtime": "Runtime (s):"
}

ORTOOLS_KEYWORDS = {
    "status": "Solver Status:",
    "objective": "Objective (Sum Cj):",
    "runtime": "Runtime (s):"
}
# --- End Configuration ---

def parse_file(filepath, keywords_map):
    results = {"status": "N/A", "objective": "N/A", "runtime": "N/A"}
    try:
        with open(filepath, 'r') as f:
            for line in f:
                line = line.strip()
                for key_type, search_text in keywords_map.items():
                    if line.startswith(search_text):
                        try:
                            value = line.split(':', 1)[1].strip()
                            results[key_type] = value.split('(')[0].split()[0].strip()
                            break
                        except IndexError:
                            print(f"Warning: Malformed line in {filepath}: {line}", file=sys.stderr)
                            results[key_type] = "Parse Error"
                            break
    except FileNotFoundError:
        results["status"] = "File Missing"
    except Exception as e:
        print(f"Warning: Error parsing {filepath}: {e}", file=sys.stderr)
        results["status"] = "Parse Error"
    return results

# --- Main Execution ---
if not os.path.isdir(RESULTS_DIR):
    print(f"Error: Results directory '{RESULTS_DIR}' not found.", file=sys.stderr)
    sys.exit(1)

# Find all result files
all_files = glob.glob(os.path.join(RESULTS_DIR, "T_*.txt"))

# Collect instances
instances = set()
for filepath in all_files:
    match = re.match(r"^(T_\d+)_", os.path.basename(filepath))
    if match:
        instances.add(match.group(1))

# Sort numerically
def extract_number(instance_name):
    try:
        return int(instance_name.split('_')[1])
    except:
        return float('inf')

instances = sorted(list(instances), key=extract_number)

# --- Write to CSV ---
try:
    with open(OUTPUT_CSV_FILE, 'w', newline='') as csvfile:
        csv_writer = csv.writer(csvfile)
        header = ["Instance", "Solver", "Status", "Objective", "Runtime (s)"]
        csv_writer.writerow(header)

        for instance_name in instances:
            filenames = {
                "CP Optimizer": f"{instance_name}_cpoptimizer.txt",
                "CP Optimizer PreCons": f"{instance_name}_cpoptimizer_precons.txt",
                "OR-Tools": f"{instance_name}_ortools.txt",
                "OR-Tools PreCons": f"{instance_name}_ortools_precons.txt"
            }

            for solver, filename in filenames.items():
                full_path = os.path.join(RESULTS_DIR, filename)
                keywords = CPOPTIMIZER_KEYWORDS if "CP Optimizer" in solver else ORTOOLS_KEYWORDS
                res = parse_file(full_path, keywords)
                row = [instance_name, solver, res['status'], res['objective'], res['runtime']]
                csv_writer.writerow(row)

    print(f"✅ Successfully wrote results to {OUTPUT_CSV_FILE}")

except IOError as e:
    print(f"Error writing to CSV file {OUTPUT_CSV_FILE}: {e}", file=sys.stderr)
    sys.exit(1)
except Exception as e:
    print(f"An unexpected error occurred during CSV writing: {e}", file=sys.stderr)
    sys.exit(1)
