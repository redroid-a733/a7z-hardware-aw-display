#!/bin/bash

function parseGtop()
{
    input=$1
    output=$2

    echo "GTOP:" >> ${output}
    while IFS= read -r line
    do
        usage=`echo $line | awk '{print $4}' | sed -e 's/show://g;s/%;//g'`
        echo $usage >> ${output}
    done < "${input}"
}

function parseMtop()
{
    input=$1
    output=$2

    skipfirstline=1

    echo "MTOP:" >> ${output}
    while IFS= read -r line
    do
        if [ $skipfirstline -eq 1 ]
        then
            skipfirstline=0
        else
            usage=`echo $line | awk '{print $4}'`
            echo $usage >> ${output}
        fi
    done < "${input}"
}

testcases=(
"1376x768-NV12-8bit"
"1920x1088-YUV420P010"
"1920x1088-8bit-afbc"
"1920x1088-10bit-afbc"
"3840x2160-8bit-afbc"
"3840x2160-10bit-afbc"
)

outputs=(
"out0"
"out1"
"out2"
)

# $1: testmode
function prepareMtopAndGtopData()
{
    for element in ${testcases[@]}
    do
        for ot in ${outputs[@]}
        do
            DIR="glscale-benchmark/$1/$element/$ot"
            rm -rf $DIR/out.txt

            parseGtop $DIR/gtop.txt $DIR/out.txt
            parseMtop $DIR/mtop.txt $DIR/out.txt
        done
    done
}


modes=(
"average"
"fixedRate"
)


for mode in ${modes[@]}
do
    OUTPU="$1/$mode"
    mkdir -p $OUTPU

    prepareMtopAndGtopData $mode
    python3 plot.py $mode

    mv *.jpg $OUTPU
done

#prepareMtopAndGtopData "average"
#python3 plot.py average


