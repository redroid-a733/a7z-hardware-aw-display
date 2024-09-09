/*
 * Copyright (C) 2024  Allwinnertech
 * Author: SWC-GTD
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

#include <ColorMatrix.h>
#include <android-base/stringprintf.h>
#include <assert.h>
#include <stddef.h>

using android::base::StringPrintf;

namespace sunxi {

std::string toString(const ColorMatrix& matrix)
{
    return ::sunxi::toString(matrix.Matrix);
}

std::string toString(const float (&matrix)[16])
{
    std::string out;
    out += StringPrintf(
            "\t  |%7.4f %7.4f %7.4f %7.4f |\n"
            "\t  |%7.4f %7.4f %7.4f %7.4f |\n"
            "\t  |%7.4f %7.4f %7.4f %7.4f |\n"
            "\t  |%7.4f %7.4f %7.4f %7.4f |\n",
            matrix[0],  matrix[1],  matrix[2],  matrix[3],
            matrix[4],  matrix[5],  matrix[6],  matrix[7],
            matrix[8],  matrix[9],  matrix[10], matrix[11],
            matrix[12], matrix[13], matrix[14], matrix[15]);

    return out;
}

/**
 * @brief compute the white point Y in new color gamut
 *
 * @param gaumt sRGB Color gamut in the XYZ color space
 * @param whitepoint_coor white point coord in XYZ
 * @param white point Y in new color gamut
 */
static void get_matrix(float gaumt[3][3], float whitepoint_coor[3], float* Y)
{
    int i, j, m, n = 3, r = 3, t;
    float a[3][4] = {
        { gaumt[0][0] / gaumt[0][1], gaumt[1][0] / gaumt[1][1], gaumt[2][0] / gaumt[2][1], whitepoint_coor[0] / whitepoint_coor[1] },
        { 1, 1, 1, 1},
        { gaumt[0][2] / gaumt[0][1], gaumt[1][2] / gaumt[1][1], gaumt[2][2] / gaumt[2][1], whitepoint_coor[2] / whitepoint_coor[1] },
    }; // coeff

    assert(r == n);
    for (t = 0; t < n - 1; t++)
        for (m = 0; m < n; m++)
            for (j = 0; j < n; j++)
                if (j != m) {
                    float b = a[j][m] / a[m][m];
                    for (i = 0; i < n + 1; i++) a[j][i] -= a[m][i] * b;
                }
    for (j = 0; j < n; j++) {
        a[j][n] /= a[j][j];
        a[j][j] /= a[j][j];
    }

    for (j = 0; j < r; j++) Y[j] = a[j][n];
}

ColorMatrix computeColorMatrixFromRGBColor(unsigned int color[3])
{
    constexpr size_t N = 3;

    long long r = color[0];
    long long g = color[1];
    long long b = color[2];

    // rgb.dataset.rec_709.REC_709_TO_XYZ_MATRIX
    float M1[N][N] = {
        { 0.41239080, 0.35758434, 0.18048079 },
        { 0.21263901, 0.71516868, 0.07219232 },
        { 0.01933082, 0.11919478, 0.95053215 },
    };

    float M1_inv[N][N] = {
        { 3.2410, -1.5374, -0.4986 },
        {-0.9692,  1.8760,  0.0416 },
        { 0.0556, -0.2040,  1.0570 },
    };

    float testW_XY[3];
    float testW_coor[3];
    float Y[3];
    // float gaumt[N][N] = { { 0.63, 0.34,0.03 },{ 0.31, 0.595,0.095 },{ 0.155, 0.145, 0.700 } };
    // sRGB Color gamut in the XYZ color space
    float gaumt[N][N] = {{0.64, 0.33, 0.03}, {0.3, 0.6, 0.1}, {0.15, 0.06, 0.79}};
    float final_matrix[N][N] = {{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}};
    testW_XY[0] = M1[0][0] * r + M1[0][1] * g + M1[0][2] * b;
    testW_XY[1] = M1[1][0] * r + M1[1][1] * g + M1[1][2] * b;
    testW_XY[2] = M1[2][0] * r + M1[2][1] * g + M1[2][2] * b;
    testW_coor[0] = testW_XY[0] / (testW_XY[0] + testW_XY[1] + testW_XY[2]);
    testW_coor[1] = testW_XY[1] / (testW_XY[0] + testW_XY[1] + testW_XY[2]);
    testW_coor[2] = testW_XY[2] / (testW_XY[0] + testW_XY[1] + testW_XY[2]);

    get_matrix(gaumt, testW_coor, &Y[0]);

    float convert_matrix[N][N] = {
        { gaumt[0][0] / gaumt[0][1] * Y[0], gaumt[1][0] / gaumt[1][1] * Y[1], gaumt[2][0] / gaumt[2][1] * Y[2]},
        { Y[0], Y[1], Y[2]},
        { gaumt[0][2] / gaumt[0][1] * Y[0], gaumt[1][2] / gaumt[1][1] * Y[1], gaumt[2][2] / gaumt[2][1] * Y[2]}
    };

    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            for (int k = 0; k < N; k++) {
                final_matrix[i][j] += M1_inv[i][k] * convert_matrix[k][j];
            }
        }
    }

    /*
     *
     * The matrix provided is an affine color transformation of the following
     * form:
     *
     * |r.r r.g r.b 0|
     * |g.r g.g g.b 0|
     * |b.r b.g b.b 0|
     * |Tr  Tg  Tb  1|
     *
     * This matrix must be provided in row-major form:
     *
     * {r.r, r.g, r.b, 0, g.r, ...}.
     *
     * Given a matrix of this form and an input color [R_in, G_in, B_in], the
     * output color [R_out, G_out, B_out] will be:
     *
     * R_out = R_in * r.r + G_in * g.r + B_in * b.r + Tr
     * G_out = R_in * r.g + G_in * g.g + B_in * b.g + Tg
     * B_out = R_in * r.b + G_in * g.b + B_in * b.b + Tb
     *
     */

    ColorMatrix matrix;
    matrix.Matrix[ 3] = matrix.Matrix[ 7] = matrix.Matrix[11] = 0.0f;
    matrix.Matrix[12] = matrix.Matrix[13] = matrix.Matrix[14] = 0.0f;
    matrix.Matrix[15] = 1.0f;

    matrix.Matrix[0] = final_matrix[0][0];
    matrix.Matrix[4] = final_matrix[0][1];
    matrix.Matrix[8] = final_matrix[0][2];

    matrix.Matrix[1] = final_matrix[1][0];
    matrix.Matrix[5] = final_matrix[1][1];
    matrix.Matrix[9] = final_matrix[1][2];

    matrix.Matrix[2]  = final_matrix[2][0];
    matrix.Matrix[6]  = final_matrix[2][1];
    matrix.Matrix[10] = final_matrix[2][2];

    return matrix;
}

ColorMatrix operator*(const ColorMatrix& a, const ColorMatrix& b)
{
    ColorMatrix matrix;

    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            matrix.Matrix[i + j * 4] =
                a.Matrix[i +  0] * b.Matrix[j * 4 + 0] +
                a.Matrix[i +  4] * b.Matrix[j * 4 + 1] +
                a.Matrix[i +  8] * b.Matrix[j * 4 + 2] +
                a.Matrix[i + 12] * b.Matrix[j * 4 + 3];
        }
    }
    return matrix;
}

} // namespace sunxi
