#!/bin/zsh

if [ ! -d "$1" ]; then
    echo "Create directory $1"
    mkdir "$1"
fi
echo "Change into directory $1"
cd "$1"

result_name=$2
combined_name=$3

# merge the results
python3 ../merge_csv.py $result_name $combined_name

# create the plots
../create_plots_unbounded.sh