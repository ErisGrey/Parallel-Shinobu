import pandas as pd
import io
import os

# --- Configuration ---
csv_file_path = './results_summary_2.csv' # Using the path from your output
output_csv_path = './restructured_results_2.csv' # Optional: Path to save the new table

# --- Check if the input file exists ---
if not os.path.exists(csv_file_path):
    print(f"Error: The file '{csv_file_path}' was not found.")
    print("Please update the 'csv_file_path' variable with the correct path.")
    exit()

print(f"Reading data from: {csv_file_path}")

try:
    # --- Read the data from the specified CSV file ---
    df = pd.read_csv(csv_file_path)

    # --- Data Cleaning and Preparation ---
    df.columns = df.columns.str.strip()
    if 'Solver' in df.columns:
        df['Solver'] = df['Solver'].str.strip()
    else:
        print("Error: 'Solver' column not found in the CSV.")
        exit()

    # Check for required columns before proceeding
    required_cols = ['Instance', 'Solver', 'Status', 'Objective', 'Runtime (s)']
    missing_cols = [col for col in required_cols if col not in df.columns]
    if missing_cols:
        print(f"Error: Missing required columns in the CSV: {', '.join(missing_cols)}")
        exit()

    # Convert relevant columns to appropriate types, coercing errors
    df['Objective'] = pd.to_numeric(df['Objective'], errors='coerce')
    df['Runtime (s)'] = pd.to_numeric(df['Runtime (s)'], errors='coerce')
    # Status remains object/string, which is fine

    # Optional: Check for duplicate Instance/Solver pairs before pivoting
    duplicates = df[df.duplicated(subset=['Instance', 'Solver'], keep=False)]
    if not duplicates.empty:
        print("\nWarning: Duplicate Instance/Solver pairs found. Using the first encountered value.")
        # print("Duplicate rows:")
        # print(duplicates.sort_values(by=['Instance', 'Solver']))
        # You might want to investigate these duplicates in your source data.

    # --- Pivot the table ---
    value_columns = ['Status', 'Objective', 'Runtime (s)'] # All required columns exist now

    print("Pivoting the table...")
    df_pivot = df.pivot_table(
        index='Instance',
        columns='Solver',
        values=value_columns,
        aggfunc='first'  # <--- FIX: Specify the aggregation function
    )

    # --- Restructure Columns ---
    df_pivot.columns = df_pivot.columns.swaplevel(0, 1)
    df_pivot = df_pivot.sort_index(axis=1, level=0)

    metric_order = ['Status', 'Objective', 'Runtime (s)']
    existing_solvers = df_pivot.columns.levels[0]
    df_pivot = df_pivot.reindex(columns=pd.MultiIndex.from_product(
        [existing_solvers, metric_order],
        names=['Solver', 'Metric']
    ))

    # --- Display and Save ---
    print("\nRestructured Table:")
    try:
        from IPython.display import display
        display(df_pivot)
    except ImportError:
        pd.set_option('display.max_rows', None)
        pd.set_option('display.max_columns', None)
        pd.set_option('display.width', 200)
        print(df_pivot)

    if output_csv_path:
        try:
            df_pivot.to_csv(output_csv_path)
            print(f"\nSuccessfully saved restructured data to: {output_csv_path}")
        except Exception as e:
            print(f"\nError saving file to {output_csv_path}: {e}")

except FileNotFoundError:
    print(f"Error: The file '{csv_file_path}' was not found.")
except pd.errors.EmptyDataError:
     print(f"Error: The file '{csv_file_path}' is empty.")
except KeyError as e:
    print(f"Error: A required column is missing from the CSV: {e}")
except Exception as e:
    print(f"An unexpected error occurred: {e}")
    # Add more detailed error info for debugging pivot issues
    if "agg function failed" in str(e):
        print("\n--- Debug Info ---")
        print("Data types before pivoting:")
        print(df.info())
        print("\nValue columns used for pivoting:", value_columns)
        print("Consider checking these columns for non-numeric data (excluding 'Status').")
        print("Duplicate check results printed above if any were found.")
    raise # Re-raise the exception for a full traceback if needed