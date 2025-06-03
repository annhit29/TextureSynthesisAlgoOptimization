import sys
import pandas as pd
from pathlib import Path

PROJECT_DIR = Path("../..")

OPTS = ['baseline', 
        'opt_0', 
        'opt_1', 
        'opt_2', 
        'opt_3', 
        'opt_4', 
        'opt_5', 
        'opt_6a', 
        'opt_7', 
        'opt_8'#, 
        # 'opt_9', 
        # 'opt_11'
        ]

MEAS_DIR = Path("measurements")
DIR = Path(".")

csv_name = sys.argv[1]
combined_csv_name = sys.argv[2]

def combine_timings(): 
    csv_name_timing = f'{csv_name}.csv'
    combined_csv_name_timing = f'{combined_csv_name}.csv'
    filenames_timing = [(PROJECT_DIR / opt / MEAS_DIR / csv_name_timing) for opt in OPTS]
    # print("filenames_timing\n", filenames_timing)
    combined_timing_csv = pd.concat( [ pd.read_csv(f) for f in filenames_timing ] )
    combined_timing_csv.to_csv(MEAS_DIR / combined_csv_name_timing, index=False)


def combine_opcounts(): 
    csv_name_opcount = f'{csv_name}_opCount.csv'
    combined_csv_name_opcount = f'{combined_csv_name}_opCount.csv'
    filenames_opcount = [(PROJECT_DIR / opt / MEAS_DIR / csv_name_opcount) for opt in OPTS]
    # print("filenames_opcount\n", filenames_opcount)
    combined_opcount_csv = pd.concat( [ pd.read_csv(f) for f in filenames_opcount ] )
    combined_opcount_csv.to_csv(DIR / combined_csv_name_opcount, index=False)

# combine_timings()
combine_opcounts()

