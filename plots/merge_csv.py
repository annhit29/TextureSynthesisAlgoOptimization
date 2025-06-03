import sys
import pandas as pd
from pathlib import Path

PROJECT_DIR = Path("..")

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
csv_name_timing = f'{csv_name}.csv'
csv_name_opcount = f'{csv_name}_opCount.csv'

combined_csv_name = sys.argv[2]
csv_name_timing = f'{combined_csv_name}.csv'
csv_name_opcount = f'{combined_csv_name}_opCount.csv'


filenames_timing = [(PROJECT_DIR / opt / MEAS_DIR / csv_name_timing) for opt in OPTS]
filenames_opcount = [(PROJECT_DIR / opt / MEAS_DIR / csv_name_opcount) for opt in OPTS]

# print("filenames_timing\n", filenames_timing)
# print("filenames_opcount\n", filenames_opcount)

combined_timing_csv = pd.concat( [ pd.read_csv(f) for f in filenames_timing ] )
combined_opcount_csv = pd.concat( [ pd.read_csv(f) for f in filenames_opcount ] )

combined_timing_csv.to_csv(MEAS_DIR / csv_name_timing, index=False)
combined_opcount_csv.to_csv(DIR / csv_name_opcount, index=False)