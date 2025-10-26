
import pandas as pd
import numpy as np # Needed for np.where
import os
# --- Configuration ---
# IMPORTANT: Replace with the actual path to YOUR CSV file
csv_file_path = '/home/orlab/code_/JobScheduling/merged_CPLEX_results.csv'
output_csv_path = '/home/orlab/code_/JobScheduling/cplex_formatted_results.csv' # Optional: Path to save the new table

# --- Check if the input file exists ---
if not os.path.exists(csv_file_path):
    print(f"Error: The file '{csv_file_path}' was not found.")
    print("Please update the 'csv_file_path' variable with the correct path.")
    exit()

print(f"Reading data from: {csv_file_path}")

try:
    # --- Read the data from the specified CSV file ---
    # Use separator='\s+' for whitespace separation if needed, or keep default ','
    # You might need to adjust the separator based on your actual file format
    try:
        # Try comma first (standard CSV)
        df_original = pd.read_csv(csv_file_path)
        if df_original.shape[1] < 2: # Check if columns were read properly
             raise ValueError("Few columns read, trying whitespace delimiter.")
    except (ValueError, pd.errors.ParserError):
        print("Comma delimiter failed or resulted in few columns, trying whitespace...")
        # If comma fails or reads only one column, try whitespace
        df_original = pd.read_csv(csv_file_path, sep=r'\s+', engine='python')


    # --- Data Cleaning and Validation ---
    # Strip potential leading/trailing whitespace from column names
    df_original.columns = df_original.columns.str.strip()

    # Check if required columns exist
    required_cols = ['obj', 'runtime']
    missing_cols = [col for col in required_cols if col not in df_original.columns]
    if missing_cols:
        print(f"Error: Missing required columns in the CSV: {', '.join(missing_cols)}")
        print(f"Columns found: {list(df_original.columns)}")
        exit()

    # Ensure 'runtime' is numeric. Handle potential errors.
    df_original['runtime'] = pd.to_numeric(df_original['runtime'], errors='coerce')
    # Check if any conversion failed (resulting in NaN)
    if df_original['runtime'].isnull().any():
        print("Warning: Some 'runtime' values could not be converted to numbers and became NaN.")
        print("Status for these rows will be 'Feasible' (as NaN is not < 600).")
        # Optionally, fill NaN runtime with a default value if needed, e.g., a large number
        # df_original['runtime'].fillna(float('inf'), inplace=True)


    # --- Create the new CPLEX structured DataFrame ---
    print("Creating CPLEX structured columns...")

    # Create a new DataFrame to hold the results in the desired structure
    df_cplex = pd.DataFrame()

    # 1. Create 'Objective' column under 'CPLEX'
    df_cplex[('CPLEX', 'Objective')] = df_original['obj']

    # 2. Create 'Status' column under 'CPLEX' based on runtime
    #    np.where(condition, value_if_true, value_if_false)
    df_cplex[('CPLEX', 'Status')] = np.where(df_original['runtime'] < 600, 'Optimal', 'Feasible')

    # 3. Create 'Runtime' column under 'CPLEX'
    df_cplex[('CPLEX', 'Runtime')] = df_original['runtime']

    # Ensure the columns have the correct MultiIndex structure & names
    df_cplex.columns = pd.MultiIndex.from_tuples(df_cplex.columns, names=['Solver', 'Metric'])


    # --- Optional: Combine with other original columns ---
    # Decide if you want only the new CPLEX columns or want to add them
    # to the other original columns.

    # Option A: Keep only the new CPLEX columns (as created above)
    df_final = df_cplex

    # Option B: Keep original non-processed columns alongside the new CPLEX ones
    # original_cols_to_keep = [col for col in df_original.columns if col not in ['obj', 'runtime']]
    # df_final = pd.concat([df_original[original_cols_to_keep], df_cplex], axis=1)

    # Let's proceed with Option A based on the phrasing "create new big column named CPLEX"
    # If you want Option B, uncomment the two lines above and comment out "df_final = df_cplex"


    # --- Display and Save ---
    print("\nCPLEX Formatted Table:")
    try:
        from IPython.display import display
        display(df_final)
    except ImportError:
        pd.set_option('display.max_rows', None)
        pd.set_option('display.max_columns', None)
        pd.set_option('display.width', 200)
        print(df_final)

    if output_csv_path:
        try:
            # When saving MultiIndex columns to CSV, pandas writes two header rows
            df_final.to_csv(output_csv_path, index=False) # Usually don't need the original index
            print(f"\nSuccessfully saved CPLEX formatted data to: {output_csv_path}")
        except Exception as e:
            print(f"\nError saving file to {output_csv_path}: {e}")


except FileNotFoundError:
    print(f"Error: The file '{csv_file_path}' was not found.")
except pd.errors.EmptyDataError:
     print(f"Error: The file '{csv_file_path}' is empty.")
except Exception as e:
    print(f"An unexpected error occurred: {e}")
    raise # Re-raise exception for full traceback