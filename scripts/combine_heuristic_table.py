import pandas as pd
import numpy as np
import os

# --- Configuration ---
# Input file path for GA results
input_file_path = '/home/orlab/code_/JobScheduling/merged_SSO_results.csv'

# Output file path for summarized GA results
output_file_path = '/home/orlab/code_/JobScheduling/merged_SSO_results_summarize.csv'

# Grouping size
chunk_size = 20

# --- Separator Configuration ---
# Using whitespace based on the successful read in your previous output
input_separator = '\s+'
# input_separator = ',' # Keep this commented unless you know it's comma-separated

# Separator for the OUTPUT CSV file
output_separator = ','

# --- Main Script ---

# Check if the input file exists
if not os.path.exists(input_file_path):
    print(f"Error: Input file not found at path: {input_file_path}")
else:
    try:
        # 1. Read the input CSV file
        print(f"Reading input file: {input_file_path} using separator: '{input_separator}'...")
        # Added engine='python' as it often handles '\s+' more robustly
        df = pd.read_csv(input_file_path, sep=input_separator, engine='python')

        # Print the actual columns found in the file (for confirmation)
        print(f"Actual columns found: {df.columns.tolist()}")

        # Check if the DataFrame is empty after reading
        if df.empty:
            print(f"Error: The input file '{input_file_path}' was read but appears to be empty or incorrectly formatted.")
        else:
            print("Input file read successfully.")

            # 2. Create a grouping key based on row index
            group_key = np.arange(len(df)) // chunk_size

            # 3. Perform groupby and aggregation using ACTUAL column names from your file
            #    Corrected 'bj' to 'obj' based on the file header sample.
            print(f"Grouping data into chunks of {chunk_size} rows and aggregating...")
            summary_df = df.groupby(group_key).agg(
                # Use the names EXACTLY as found in your file:
                # obj iter mach job runtime ctrl_factor lower_cost upper_csot

                obj=('obj', 'first'),               # CORRECTED from 'bj'
                mach=('mach', 'first'),
                job=('job', 'first'),
                avg_iter=('iter', 'mean'),
                avg_runtime=('runtime', 'mean'),
                ctrl_factor=('ctrl_factor', 'first'),
                min_lower_cost=('lower_cost', 'min'),
                upper_csot=('upper_csot', 'first')
            )

            # 4. Assign the order number (starting from 1)
            summary_df.index = summary_df.index + 1
            summary_df.index.name = 'Order' # Name the index column

            # 5. Save the summary DataFrame to a new CSV file
            print(f"Saving summary to CSV file: {output_file_path}...")
            summary_df.to_csv(
                output_file_path,
                sep=output_separator,
                index=True,  # Keep the 'Order' column
                float_format='%.3f' # Format floating point numbers
            )
            print(f"Summary successfully saved to: {output_file_path}")

            # Optional: Print the summary to the console as well
            print("\n--- Summary Preview ---")
            print(summary_df.head().to_markdown(numalign="center", stralign="center", floatfmt=".3f"))


    except FileNotFoundError:
         print(f"Error: Input file not found at path: {input_file_path}")
    except pd.errors.EmptyDataError:
        print(f"Error: The input file '{input_file_path}' is empty.")
    except PermissionError:
        print(f"Error: Permission denied when trying to write to '{output_file_path}'. Check file/folder permissions.")
    except KeyError as e:
        # This specific error ('bj') should be fixed now, but good to keep the handler
        print(f"\n--- KEY ERROR ---")
        print(f"An error occurred because a column name used in the script was not found in the file:")
        print(f"Error message: {e}")
        print(f"\n---> Please check the 'Actual columns found:' list printed above.")
        print(f"---> Compare it carefully with the names used inside the .agg() function in the script.")
    except Exception as e:
        print(f"\n--- UNEXPECTED ERROR ---")
        print(f"An unexpected error occurred during processing:")
        print(e)
        print("\nPlease ensure the input file path is correct, the file exists,")
        print(f"the input separator ('{input_separator}') matches the file's format,")
        print("and you have write permissions for the output location.")