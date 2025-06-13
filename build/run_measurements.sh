#!/bin/zsh

# Choose compiler: 
if [[ $# -ne 0 ]]; then
    compiler=$1
else 
    compiler=gcc # !on Mac, this will be clang!
fi

echo "Chosen compiler: $compiler"

echo "make clean"
make clean

echo "------------------------------------------------------------------------------------------------------------------"
echo "Run ./count_ops.sh"
./count_ops.sh $compiler #$2 $3

echo "------------------------------------------------------------------------------------------------------------------"
echo "Run ./measure.sh"
./measure.sh $compiler #$2 $3


