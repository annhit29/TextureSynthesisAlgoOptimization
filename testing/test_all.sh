#!/bin/zsh

# Run in build dir

output_name=$1

cd .. # go to team66

for opt in {baseline,opt_{0,1,2,3,4,5,6a,7,8,9,11}}; do
    echo "------------------------------------------------------------------------------------------------------------------"
    
    cd $opt/outputs #diff images will be in this directory
    echo "in $(pwd) run python3 ../testing/compare.py ../baseline/outputs/out_img $output_name"
    python3 ../../testing/compare.py ../../baseline/outputs/out_img $output_name
    cd ../.. # go to team66
done