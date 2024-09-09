#!/bin/bash
#
# Copyright (C) 2022  Allwinnertech
# Author: yajianz <yajianz@allwinnertech.com>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
#

# mali-valhall gralloc debug script
# Usage: ./update-gralloc.sh [all]

# adb remount flag
mounted_=0

CPWD=`pwd`
echo $CPWD

if [ ! $OUT ]; then
    echo "Android SDK not launch yet!"
    exit 1
fi

function pushtodevice() {
    SRC=$1
    DST="/$SRC"

    if [ ! -f "$SRC" ]; then
        echo "can't find the source file: $src!"
        exit 0
    fi

    if [ $mounted_ -eq 0 ]; then
        echo "remount device..."
        adb wait-for-device
        adb root
        adb remount
        mounted_=1
    fi

    echo "push: $SRC --> $DST"

    adb push $SRC $DST
    adb shell sync
}

function push() {
    adb wait-for-device
    adb root
    adb remount

    adb push cases /data/

    #switch to the product output directory
    cd $OUT
    adb push data/nativetest64/vendor/layerPlanner-test/layerPlanner-test /data/
}

function test() {
    adb root
    cd $CPWD
    adb shell logcat -c
    adb shell /date/layerPlanner-test
    #pid=`adb shell ps -e | grep allocator-V1 | awk '{print $2}'`
    #adb shell "logcat -d | grep ${pid}" > testlog.txt
}

case $1 in
    "test")
        push
        test
        ;;
    *)
        push
        ;;
esac
