/*
 * Copyright (C) 2023  Allwinnertech
 * Author: yajianz <yajianz@allwinnertech.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <iostream>

#include "hdmi-logger.h"
#include "logger.h"
#include "util.h"

static const char* debugMaskPath = "/sys/class/hdmi/hdmi/attr/debug";

namespace android {

HdmiLogger::HdmiLogger(const std::string& dir)
    : mOutputDirectory(dir), mEnabled(true)
{

}

void HdmiLogger::logging(const char* prefix)
{
    std::string logdir = mOutputDirectory + "/hdmi";

    if (make_dir(logdir, 0755) != true) {
        std::cerr << "Failed to mkdir: " << logdir << " (" << strerror(errno) << ")" << std::endl;
        return;
    }

    // dump driver log
    static const char* driverLogPath = "/sys/kernel/debug/hdmi/hdmi_log";
    auto contents = ReadFile(driverLogPath);
    if (!contents.ok()) {
        std::cerr << "Could not read input file: " << driverLogPath << ", " << contents.error() << std::endl;
    } else {
        std::string regfile = logdir + "/" + prefix + "hdmi.log";
        if (auto result = WriteFile(regfile, *contents); !result.ok()) {
            std::cerr << "Could not write to output file: " << regfile << ", " << result.error() << std::endl;
        }
    }

    // dump driver info
    static const char* driverInfoPaths[] = {
            "/sys/class/hdmi/hdmi/attr/hdmi_source",	/* TX Device Information */
            "/sys/class/hdmi/hdmi/attr/hdmi_sink",	/* RX Device Information */
            "/sys/class/hdmi/hdmi/attr/hdmi_info",	/* UNUSED: OPT to hdmi_source */
            "/sys/class/hdmi/hdmi/attr/audio_dump",	/* Audio Information */
            "/sys/class/hdmi/hdmi/attr/hdcp_dump",	/* HDCP  Information */
            "/sys/class/hdmi/hdmi/attr/cec_dump",	/* CEC   Information */
    };

    std::string output;
    for (size_t i = 0; i < _countof(driverInfoPaths); i++) {
        const char* source = driverInfoPaths[i];
        if (FileExists(source) == false)
            continue;
        auto contents = ReadFile(source);
        if (!contents.ok()) {
            std::cerr << "Could not read input file: " << source << ", " << contents.error() << std::endl;
            continue;
        }

        output += std::string("\n<<<< ") + source + std::string(" >>>>\n");
        output += *contents;
    }

    std::string outfile = logdir + "/" + prefix + "hdmi-infos.txt";
    if (auto result = WriteFile(outfile, output); !result.ok()) {
        std::cerr << "Could not write to output file: " << outfile << ", " << result.error() << std::endl;
    }

    // dump hdmi reg
    const int regDumpBegin =  1;
    const int regDumpEnd   = 18;
    const char* regDumpPath = "/sys/class/hdmi/hdmi/attr/reg_dump";

    std::string regdump;
    for (int i = regDumpBegin; i <= regDumpEnd; i++) {
        WriteFile(regDumpPath, std::to_string(i));

        auto contents = ReadFile(regDumpPath);
        if (!contents.ok()) {
            std::cerr << "Could not read input file: " << regDumpPath << ", " << contents.error() << std::endl;
            continue;
        }

        regdump += std::string("\n<<<< REG_DUMP: ") + std::to_string(i) + std::string(" >>>>\n");
        regdump += *contents;
    }

    std::string regfile = logdir + "/" + prefix + "hdmi-regs.txt";
    if (auto result = WriteFile(regfile, regdump); !result.ok()) {
        std::cerr << "Could not write to output file: " << regfile << ", " << result.error() << std::endl;
    }

    // dump edid binary
    uint8_t edid[1024];
    memset(edid, 0, sizeof(edid));
    int count = ReadBinaryFile("/sys/class/hdmi/hdmi/attr/edid", edid, 1024);
    if (count > 0) {
        std::string edidfile = logdir + "/" + prefix + "edid.bin";
        WriteBinaryFile(edidfile, edid, count);
    }
}

void HdmiLogger::begin()
{
    if (FileExists(debugMaskPath) == false) {
        mEnabled = false;
        return;
    }

    // enable hdmi kernel log
    WriteFile(debugMaskPath, "8");

    logging("0-");
}

void HdmiLogger::end()
{
    if (mEnabled == false)
        return;

    logging("1-");

    WriteFile(debugMaskPath, "0");
}

} // namespace android
