#!/usr/bin/python3

import sys
import matplotlib.pyplot as plt
import numpy as np

def parse_memory_profile_data(input):
    file   = open(input, 'r')
    values = file.read().split()
    result = {}
    key=""
    for v in values:
        if (v.startswith("GTOP")):
            key = "gtop"
            result[key] = []
            continue
        if (v.startswith("MTOP")):
            key = "mtop"
            result[key] = []
            continue
        result[key].append(float(v))
    return result

#
#  RendertotalTime = 10003.277000 msc
#              fps = 197.035431 Hz
#           period = 5.075229 msc
#  totalFrameCount = 1971
#
def parse_glscale_profile_data(input):
    result = {}
    with open(input, 'r', encoding='utf8') as file:
        for line in file:
            v=line.split()
            if (v[0].startswith("RendertotalTime")):
                result["RenderTime"] = float(v[2])
                continue
            if (v[0].startswith("fps")):
                result["fps"] = float(v[2])
                continue
            if (v[0].startswith("RealTimePerFrame")):
                result["RealTimePerFrame"] = float(v[2])
                continue
            if (v[0].startswith("totalFrameCount")):
                result["totalFrameCount"] = float(v[2])
                continue
    return result

def calculate_average_value(input):
    values= []
    size = len(input)
    if (size < 4): values = input;
    else: values = input[2:(size-2)]

    total = 0;
    count = 0
    for v in values:
        total += v
        count += 1
    return (total / count)

def prepare_utilization_data(path):
    testcases = [
        "1376x768-NV12-8bit",
        "1920x1088-YUV420P010",
        "1920x1088-8bit-afbc",
        "1920x1088-10bit-afbc",
        "3840x2160-8bit-afbc",
        "3840x2160-10bit-afbc"
    ]

    outputs = ["out0", "out1", "out2"]

    result = {}
    for name in testcases:
        data = {}

        for ot in outputs:
            vals = {}
            basedir = path + "/" + name + "/" + ot + "/"
            vals["utilization"] = parse_memory_profile_data (basedir+"out.txt")
            vals["profile"]     = parse_glscale_profile_data(basedir+"profile.txt")
            data[ot] = vals

        result[name] = data

    # calculate average value
    for key in result:
        for ot in outputs:
            result[key][ot]['utilization']['gtop'] = calculate_average_value(result[key][ot]['utilization']['gtop'])
            result[key][ot]['utilization']['mtop'] = calculate_average_value(result[key][ot]['utilization']['mtop'])

    return result

def draw_barh(name, values, icolor, vline, title, fname):
    #name = []
    #frame_time = []
    #for key in result:
    #    name.append(key)
    #    frame_time.append(result[key]['profile']['period'])

    # Figure Size
    fig, ax = plt.subplots(figsize=(16, 4))

    # Horizontal Bar Plot
    ax.barh(name, values, 0.8, color=icolor)

    if (vline):
        ax.axvline(16.6, ls='--', color='r')

    # Remove axes splines
    for s in ['top', 'bottom', 'left', 'right']:
        ax.spines[s].set_visible(False)

    # Remove x, y Ticks
    ax.xaxis.set_ticks_position('none')
    ax.yaxis.set_ticks_position('none')

    # Add padding between axes and labels
    ax.xaxis.set_tick_params(pad=5)
    ax.yaxis.set_tick_params(pad=10)

    # Add x, y gridlines
    ax.grid(b=True, color='grey',
            linestyle='-.', linewidth=0.5,
            alpha=0.2)

    # Show top values
    ax.invert_yaxis()

    # Add annotation to bars
    for i in ax.patches:
        plt.text(i.get_width()+0.2, i.get_y()+0.5,
                 str(round((i.get_width()), 2)),
                 fontsize=10, fontweight='bold',
                 color='grey')

    # Add Plot Title
    ax.set_title(title, loc='left', )

    # Add Text watermark
    fig.text(0.9, 0.15, 'yajianz@allwinnertech.com', fontsize=12,
             color='grey', ha='right', va='bottom',
             alpha=0.7)

    # Show Plot
    plt.savefig(fname)

def draw_barh2(name, values, icolor, vline, title, fname):

    # Figure Size
    fig, ax = plt.subplots(figsize=(16, 5))

    ypos = np.arange(len(name))
    height = 0.3

    rects1 = ax.barh(ypos - height, values["1280x720"],     height, label='1280x720',     color='darkcyan'    )
    rects2 = ax.barh(ypos,          values["95% of input"], height, label='95% of input', color='darkorange'  )
    rects3 = ax.barh(ypos + height, values["360x180"],      height, label='360x180',      color='darkseagreen')

    if (vline):
        ax.axvline(16.6, ls='--', color='r')

    # Remove axes splines
    for s in ['top', 'bottom', 'left', 'right']:
        ax.spines[s].set_visible(False)

    # Remove x, y Ticks
    ax.xaxis.set_ticks_position('none')
    ax.yaxis.set_ticks_position('none')

    # Add padding between axes and labels
    ax.xaxis.set_tick_params(pad=5)
    ax.yaxis.set_tick_params(pad=10)

    ax.tick_params(axis='y', colors='b')
    ax.tick_params(axis='x', colors='b')
    ax.set_yticks(ypos)
    ax.set_yticklabels(labels=tuple(name))

    # Add x, y gridlines
    ax.grid(b=True, color='grey',
            linestyle='-.', linewidth=0.5,
            alpha=0.2)

    # Show top values
    ax.invert_yaxis()
    ax.legend()

    # Add annotation to bars
    for i in ax.patches:
        plt.text(i.get_width()+0.2, i.get_y()+0.22,
                 str(round((i.get_width()), 2)),
                 fontsize=10, fontweight='bold',
                 color='grey')

    # Add Plot Title
    ax.set_title(title, loc='left', )

    # Add Text watermark
    fig.text(0.9, 0.40, 'yajianz@allwinnertech.com', fontsize=12,
             color='grey', ha='right', va='bottom',
             alpha=0.7)

    # Show Plot
    plt.savefig(fname)



args = sys.argv;

if (len(args) != 2):
    print("Usage: plot.py <name>")
    sys.exit(0)

result = prepare_utilization_data("glscale-benchmark/" + args[1])

outputs = ["out0", "out1", "out2"]
branchs = ["1280x720", "95% of input", "360x180"]

name = []
for key in result:
    name.append(key)

time = {}
mtop = {}
gtop = {}

i = 0
for it in branchs:
    index = outputs[i]
    tdata = []
    mdata = []
    gdata = []
    for key in result:
        tdata.append(result[key][index]['profile']['RealTimePerFrame'])
        mdata.append(result[key][index]['utilization']['mtop'])
        gdata.append(result[key][index]['utilization']['gtop'])
    time[it] = tdata
    mtop[it] = mdata
    gtop[it] = gdata
    i += 1

draw_barh2(name, time, 'deepskyblue',  1, 'render time per frame (ms)',   'render-time.jpg')
draw_barh2(name, mtop, 'skyblue',      0, 'bandwidth utilization (Mb/s)', 'mtop.jpg')
draw_barh2(name, gtop, 'lightskyblue', 0, 'GPU utilization (percent)',    'gtop.jpg')

