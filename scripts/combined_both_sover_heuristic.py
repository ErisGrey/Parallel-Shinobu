import pandas as pd
import numpy as np
import os
import re
from functools import reduce # For merging multiple dataframes efficiently

# --- Configuration ---

# File Paths
ga_summary_path = '/home/orlab/code_/JobScheduling/merged_GA_results_summarize.csv'
isa_summary_path = '/home/orlab/code_/JobScheduling/merged_ISA_results_summarize.csv' # Assumed path
sso_summary_path = '/home/orlab/code_/JobScheduling/merged_SSO_results_summarize.csv' # Assumed path
exact_file_path = '/home/orlab/code_/JobScheduling/combined_common_solver_results.csv'

# Key Columns
heuristic_key_col = 'Order'
exact_instance_col = 'Instance'

# Separators (Assume heuristic summaries are comma-separated)
heuristic_separator = ','
exact_separator = ','

# Output file path
output_file_path = '/home/orlab/code_/JobScheduling/combined_AllHeuristics_Exact_results.csv'
output_separator = ','

# Columns to keep from each heuristic summary (adjust as needed)
# Keep 'Order' and heuristic-specific results. Maybe 'obj'/'upper_csot' if names differ?
ga_cols_to_keep = ['Order', 'obj', 'avg_iter', 'avg_runtime', 'min_lower_cost', 'upper_csot']
isa_cols_to_keep = ['Order', 'obj', 'avg_iter', 'avg_runtime', 'min_lower_cost', 'upper_csot'] # Adjust if ISA has different columns
sso_cols_to_keep = ['Order', 'obj', 'avg_iter', 'avg_runtime', 'min_lower_cost', 'upper_csot'] # Adjust if SSO has different columns

# --- Helper Function for Cleaning Multi-level Headers ---
# (Using the refined version from the previous response)
def clean_multi_header(df):
    """Combines MultiIndex columns into single strings."""
    new_cols = []
    for col in df.columns:
        if isinstance(col, tuple):
            level0 = str(col[0]).replace('Unnamed: 0_level_0', '').strip()
            level1 = str(col[1]).replace('Unnamed: 0_level_1', 'Instance').strip()
            if level0 and not level0.startswith('Unnamed:'):
                new_col_name = f"{level0}_{level1}"
            else:
                new_col_name = level1
            new_col_name = new_col_name.replace('(s)', 's').replace('_Objective', '_Obj').replace('_Runtime_s','_Runtime_s').replace('_Runtime','_Runtime_s')
            new_cols.append(new_col_name.strip('_'))
        else:
            new_cols.append(str(col))
    df.columns = new_cols
    if 'Instance' in df.columns and df.index.name is None:
        pass
    elif df.index.name is not None:
       df = df.rename_axis(exact_instance_col, axis=0)
    else:
       df = df.rename_axis(exact_instance_col, axis=0)
    return df

# --- Main Script ---

heuristic_files = {
    'GA': {'path': ga_summary_path, 'cols': ga_cols_to_keep},
    'ISA': {'path': isa_summary_path, 'cols': isa_cols_to_keep},
    'SSO': {'path': sso_summary_path, 'cols': sso_cols_to_keep}
}
dfs_heuristics = []
valid_files_found = True

# 1. Read Heuristic Summary Files
print("--- Reading Heuristic Summary Files ---")
for name, info in heuristic_files.items():
    if not os.path.exists(info['path']):
        print(f"Warning: File not found for {name}: {info['path']}. Skipping this heuristic.")
        continue # Skip to the next heuristic if file not found
    try:
        print(f"Reading {name} results file: {info['path']}...")
        df = pd.read_csv(info['path'], sep=heuristic_separator)
        print(f"  Columns found: {df.columns.tolist()}")

        # Verify key column
        if heuristic_key_col not in df.columns:
            print(f"  Error: Key column '{heuristic_key_col}' not found in {info['path']}. Skipping {name}.")
            continue

        # Select and rename columns
        cols_to_use = [col for col in info['cols'] if col in df.columns]
        if heuristic_key_col not in cols_to_use: # Ensure key is always included
             cols_to_use.insert(0, heuristic_key_col)

        df_selected = df[cols_to_use].copy() # Use .copy() to avoid SettingWithCopyWarning

        # Rename columns (except the key) with heuristic prefix
        rename_dict = {col: f"{name}_{col}" for col in df_selected.columns if col != heuristic_key_col}
        df_selected.rename(columns=rename_dict, inplace=True)

        # Ensure key column is numeric
        df_selected[heuristic_key_col] = pd.to_numeric(df_selected[heuristic_key_col], errors='coerce')
        df_selected.dropna(subset=[heuristic_key_col], inplace=True)
        df_selected[heuristic_key_col] = df_selected[heuristic_key_col].astype(int)

        dfs_heuristics.append(df_selected)
        print(f"  Successfully processed {name} data.")

    except Exception as e:
        print(f"  Error reading or processing file {info['path']}: {e}")
        # Decide if you want to stop or continue if one heuristic file fails
        # valid_files_found = False; break # Option to stop if any file fails


if not dfs_heuristics:
    print("\nError: No valid heuristic summary files could be processed. Exiting.")
    exit()

# 2. Read Exact Solvers File
print("\n--- Reading Exact Solvers File ---")
if not os.path.exists(exact_file_path):
    print(f"Error: Exact solvers file not found: {exact_file_path}. Exiting.")
    valid_files_found = False
else:
    try:
        df_exact = pd.read_csv(exact_file_path, sep=exact_separator, header=[0, 1], index_col=0)
        df_exact = clean_multi_header(df_exact)
        df_exact = df_exact.reset_index()

        if exact_instance_col not in df_exact.columns:
             potential_col = [col for col in df_exact.columns if 'instance' in col.lower()]
             if potential_col:
                 exact_instance_col = potential_col[0]
                 print(f"Warning: Exact instance column potentially renamed. Using '{exact_instance_col}'.")
             else:
                 raise KeyError(f"Could not identify instance column '{exact_instance_col}' after cleaning.")

        print(f"Exact columns found (after cleaning): {df_exact.columns.tolist()}")

        # 3. Create Numeric Key for Exact Data
        print(f"Creating numeric key from '{exact_instance_col}' column...")
        df_exact['Order_exact_key'] = df_exact[exact_instance_col].str.split('_').str[-1].astype(int)
        print("Numeric key 'Order_exact_key' created.")

        # Ensure key column is numeric
        df_exact['Order_exact_key'] = pd.to_numeric(df_exact['Order_exact_key'], errors='coerce')
        df_exact.dropna(subset=['Order_exact_key'], inplace=True)
        df_exact['Order_exact_key'] = df_exact['Order_exact_key'].astype(int)

    except Exception as e:
        print(f"Error reading or processing exact solvers file {exact_file_path}: {e}")
        valid_files_found = False

# Proceed only if all necessary files were processed
if valid_files_found and dfs_heuristics:
    try:
        # 4. Merge Heuristic DataFrames
        print("\n--- Merging Heuristic DataFrames ---")
        # Use reduce to iteratively merge all heuristic dataframes on 'Order'
        # Start with the first dataframe, then merge others into it
        df_heuristics_merged = reduce(lambda left, right: pd.merge(left, right, on=heuristic_key_col, how='outer'), dfs_heuristics)
        print(f"Heuristics merged. Shape: {df_heuristics_merged.shape}")

        # 5. Merge Combined Heuristics with Exact Data
        print("\n--- Merging Heuristics with Exact Data ---")
        df_final_merged = pd.merge(
            df_heuristics_merged,
            df_exact,
            left_on=heuristic_key_col,
            right_on='Order_exact_key',
            how='inner' # Keep only instances present in exact file AND at least one heuristic summary
        )

        # 6. Cleanup and Save
        if df_final_merged.empty:
            print("\n--- WARNING: Final merge resulted in an empty DataFrame ---")
            print("No common instances found between the processed heuristic summaries and the exact solvers file based on the numeric 'Order' key.")
            print("Please check instance numbering consistency and file contents.")
        else:
            print(f"Final merge successful. Shape: {df_final_merged.shape}")
            # Drop the temporary exact key and potentially the original Instance name column
            cols_to_drop = ['Order_exact_key']
            if exact_instance_col in df_final_merged.columns and exact_instance_col != heuristic_key_col:
                cols_to_drop.append(exact_instance_col)
            df_final_merged = df_final_merged.drop(columns=cols_to_drop, errors='ignore')

            # Reorder columns (optional) - put 'Order' first, then maybe exact results, then heuristics
            # This part needs specific column names after merging and cleaning
            # Example (adjust based on actual final columns):
            try:
                 cols_order = [heuristic_key_col] \
                           + sorted([c for c in df_exact.columns if c not in ['Order_exact_key', exact_instance_col]]) \
                           + sorted([c for c in df_final_merged.columns if c.startswith('GA_')]) \
                           + sorted([c for c in df_final_merged.columns if c.startswith('ISA_')]) \
                           + sorted([c for c in df_final_merged.columns if c.startswith('SSO_')])
                 # Filter out any columns not actually in the final df (in case one heuristic was skipped)
                 cols_order = [c for c in cols_order if c in df_final_merged.columns]
                 # Add any remaining columns not captured by the sorting logic
                 remaining_cols = [c for c in df_final_merged.columns if c not in cols_order]
                 df_final_merged = df_final_merged[cols_order + remaining_cols]
            except Exception as e:
                 print(f"Warning: Could not reorder columns automatically: {e}")


            print(f"\nSaving final combined results to CSV file: {output_file_path}...")
            df_final_merged.to_csv(
                output_file_path,
                sep=output_separator,
                index=False,
                float_format='%.3f'
            )
            print(f"Final combined results successfully saved to: {output_file_path}")

            # Optional: Print a preview
            print("\n--- Final Combined Data Preview ---")
            print(df_final_merged.head().to_markdown(index=False, numalign="center", stralign="center", floatfmt=".3f"))

    except Exception as e:
        print(f"\n--- UNEXPECTED ERROR During Merging/Saving ---")
        print(f"An unexpected error occurred:")
        print(f"Error message: {type(e).__name__}: {e}")
        import traceback
        traceback.print_exc()