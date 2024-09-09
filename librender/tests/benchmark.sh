#!/bin/sh

BENCHMARK=glscale
GTOP=./gtop.sh
LOGDIR=/data/glscale-benchmark

function createGtopScript()
{
    output=$1/gtop.txt
    rm -rf ${output}

    echo "#!/bin/sh" > ${GTOP}
    echo "while true then; do cat /sys/kernel/debug/sunxi_gpu/dump | grep Utilisation >> ${output}; sleep 0.5; done" >> ${GTOP}
    chmod u+x ${GTOP}
}

# $1: testcase name
# $2: test mode
# $3: output-mode
# $4: trace output dir
function gpuBenchmark()
{
    tracedir=${LOGDIR}/$4
    mkdir -p ${tracedir}

    createGtopScript ${tracedir}

    mtop -m -o ${tracedir}/mtop.txt 2>&1 > /dev/null &
    pid_mtop=$!

    ${GTOP} &
    pid_gtop=$!

    glscale -c /data/glscale-test-data/default.json -t $1 -m $2 -o $3 -p 10 --profile ${tracedir}/profile.txt

    kill -9 ${pid_mtop}
    kill -9 ${pid_gtop}

    mv /data/dst_*.yuv ${tracedir}
    mv /data/src_*.yuv ${tracedir}
}

testcases=(
"1376x768-NV12-8bit"
"1920x1088-YUV420P010"
"1920x1088-8bit-afbc"
"1920x1088-10bit-afbc"
"3840x2160-8bit-afbc"
"3840x2160-10bit-afbc"
)

testmode=("average" "fixedRate" "verify")
outputnn=("out0" "out1" "out2")

# $1: mode
# $2: output-size-mode
function benchmarkAll()
{
    prefix=${testmode[$1]}

    for element in ${testcases[@]}
    do
        gpuBenchmark ${element} $1 0 ${prefix}/${element}/${outputnn[0]}
        gpuBenchmark ${element} $1 1 ${prefix}/${element}/${outputnn[1]}
        gpuBenchmark ${element} $1 2 ${prefix}/${element}/${outputnn[2]}
    done
}

case $1 in
    "help")
        echo "Run benchmark:"
        echo " ./benchmark.sh [average|fixedrate|verify]"
        echo "    eg: ./benchmark.sh fixedrate"
        echo ""
        echo " OR run single test with:"
        echo "  ./benchmark.sh <testcasename> <output-type>"
        echo "    eg: ./benchmark.sh 1920x1088-YUV420P010 1"
        echo ""
        echo "    available testcase:"
        for element in ${testcases[@]}
        do
            echo "      ${element}"
        done
        echo ""
        echo "    available output-type:"
        echo "      0 - 1280x720"
        echo "      1 - 95% of input buffer size"
        echo "      2 - 360x180"
        ;;
    "average")
        benchmarkAll 0
        ;;
    "fixedrate")
        benchmarkAll 1
        ;;
    "verify")
        benchmarkAll 2
        ;;
    *)
        gpuBenchmark $1 2 $2 "output"
        ;;
esac

