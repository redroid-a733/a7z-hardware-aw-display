/*
 * Copyright (C) 2024  Allwinnertech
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

#ifndef SUNXI_HWC_COLOR_MATRIX_H
#define SUNXI_HWC_COLOR_MATRIX_H

#include <sunxi_hwc_types.h>
#include <string>

namespace sunxi {

std::string toString(const ColorMatrix& matrix);
std::string toString(const float (&matrix)[16]);
ColorMatrix computeColorMatrixFromRGBColor(unsigned int color[3]);
ColorMatrix operator*(const ColorMatrix& a, const ColorMatrix& b);

}; // namespace sunxi

#endif
