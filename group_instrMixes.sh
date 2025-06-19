#!/usr/bin/env bash
set -euo pipefail

# 1) Find any sample CSV to grab the header from (baseline preferred):
sample_csv=$(find . -type f \
    \( -path "./baseline/measurements/result_clang_instrMix.csv" \
    -o -path "./opt_*/measurements/result_clang_instrMix.csv" \) \
  | head -n1)

if [[ -z "$sample_csv" ]]; then
  echo "No result_clang_instrMix.csv found in baseline/ or any opt_*/measurements." >&2
  exit 1
fi

# 2) Build our new header (prepend "opt,"):
orig_header=$(head -n1 "$sample_csv")
new_header="opt,$orig_header"

# 3) Pull out the list of sizes from that sample (column 1), sorted & unique:
mapfile -t sizes < <(
  tail -n +2 "$sample_csv" \
    | cut -d, -f1 \
    | sort -n \
    | uniq
)

# 4) Only include baseline, opt_1, opt_3, opt_4, opt_7, opt_9, opt_11 (in that order)
declare -a wanted=(baseline opt_1 opt_3 opt_4 opt_7 opt_9 opt_11)
csv_files=()
for d in "${wanted[@]}"; do
  f="./${d}/measurements/result_clang_instrMix.csv"
  if [[ -f "$f" ]]; then
    csv_files+=("$f")
  fi
done

# 5) For each size, emit a result_size_<size>.csv
for size in "${sizes[@]}"; do
  out_file="result_size_${size}.csv"
  echo "$new_header" > "$out_file"

  for csv in "${csv_files[@]}"; do
    opt_dir=$(basename "$(dirname "$(dirname "$csv")")")
    row=$(awk -F, -v s="$size" 'NR>1 && $1==s {print}' "$csv")
    if [[ -n "$row" ]]; then
      echo "${opt_dir},${row}" >> "$out_file"
    fi
  done
done

echo "Done. Produced ${#sizes[@]} files: $(printf "result_size_%s.csv " "${sizes[@]}")"
