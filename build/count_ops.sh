#!/bin/zsh

compiler=$1 
# output_img=$2
# result_name=$3

# Output compiler ver.
make compiler_ver CC=$compiler
echo "------------------------------------------------------------------------------------------------------------------"


# Compile & run opcounts
for opt in {baseline,opt_{0,1,2,3,4,5,6a,7,8,9,11}}; do
    echo "------------------------------------------------------------------------------------------------------------------"
	echo "make run_opcount OPT=$opt CC=$compiler"
    make run_opcount OPT=$opt CC=$compiler
	# echo "make run_opcount OPT=$opt CC=$compiler OUTPUT_IMG=$output_img RESULT_NAME=$result_name"
    # make run_opcount OPT=$opt CC=$compiler OUTPUT_IMG=$output_img RESULT_NAME=$result_name
done


