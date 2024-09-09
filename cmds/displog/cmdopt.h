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

#pragma once

#include <optional>
#include <string>

namespace android {

class Cmdopt {
public:
    Cmdopt() = default;
    static int runCmd(const std::string& cmd, std::string& out);
    static int runCmdToFile(const std::string& cmd, const std::string& file);
    static std::optional<uint32_t> getPid(const char* process);
};

} // namespace android
