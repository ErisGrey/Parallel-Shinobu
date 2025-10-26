import pandas as pd
import os

# --- Configuration ---
path_restructured = '/home/orlab/code_/JobScheduling/scripts/restructured_results.csv'
path_cplex = '/home/orlab/code_/JobScheduling/cplex_formatted_results.csv'
path_combined = '/home/orlab/code_/JobScheduling/combined_common_solver_results.csv' # Changed output name

# --- Check if input files exist ---
if not os.path.exists(path_restructured):
    print(f"Error: The file '{path_restructured}' was not found.")
    exit()

if not os.path.exists(path_cplex):
    print(f"Error: The file '{path_cplex}' was not found.")
    exit()

print(f"Loading data from: {path_restructured}")
print(f"Loading data from: {path_cplex}")

try:
    # --- Load the first dataset (CP Optimizer / OR-Tools) ---
    df_restructured = pd.read_csv(path_restructured, header=[0, 1], index_col=0)
    df_restructured.index.name = 'Instance'
    # Optional but safer: Strip potential whitespace from instance names read from file
    df_restructured.index = df_restructured.index.str.strip()
    print(f"Loaded {len(df_restructured)} rows from {path_restructured}. Unique instances: {df_restructured.index.nunique()}")


    # --- Load the second dataset (CPLEX) ---
    df_cplex = pd.read_csv(path_cplex, header=[0, 1])
    print(f"Loaded {len(df_cplex)} rows from {path_cplex}.")


    # --- Generate and assign 'Instance' index to CPLEX data ---
    if not df_cplex.empty:
        num_cplex_rows = len(df_cplex)
        instance_names = [f'T_{i+1}' for i in range(num_cplex_rows)]
        df_cplex.index = instance_names
        df_cplex.index.name = 'Instance'
        print(f"Assigned 'Instance' index (T_1 to T_{num_cplex_rows}) to CPLEX data. Unique instances: {df_cplex.index.nunique()}")
    else:
        print("CPLEX data file is empty.")
        df_cplex.index = pd.Index([], name='Instance') # Ensure it has an empty index


    # --- Concatenate the DataFrames using an INNER JOIN ---
    print("\nCombining tables using an INNER join (only common instances)...")
    # axis=1: Concatenate columns side-by-side
    # join='inner': Keep only rows where the index ('Instance') exists in BOTH DataFrames
    df_combined = pd.concat([df_restructured, df_cplex], axis=1, join='inner')


    # --- Sort Columns (Optional but good for consistency) ---
    if not df_combined.empty:
        df_combined = df_combined.sort_index(axis=1, level=0)


    # --- Display and Save ---
    print(f"\nCombined table contains {len(df_combined)} common instances.")
    print("Combined Table Preview (Common Instances):")
    if not df_combined.empty:
        try:
            from IPython.display import display
            display(df_combined.head())
        except ImportError:
            pd.set_option('display.max_rows', 20)
            pd.set_option('display.max_columns', None)
            pd.set_option('display.width', 200)
            print(df_combined.head())
    else:
        print("[Combined table is empty - no common instances found]")


    # --- Save the result ---
    if path_combined:
        try:
            df_combined.to_csv(path_combined, index=True) # index=True saves the 'Instance' index
            print(f"\nSuccessfully saved combined data (common instances) to: {path_combined}")
        except Exception as e:
            print(f"\nError saving combined file to {path_combined}: {e}")

except FileNotFoundError as e:
    print(f"Error: A required input file was not found: {e}")
except pd.errors.EmptyDataError as e:
     print(f"Error: One of the input files is empty: {e}")
except ValueError as e:
     print(f"Error during data processing (check index/headers): {e}")
except Exception as e:
    print(f"An unexpected error occurred: {e}")
    raise