/*
 * Copyright (C) 2022  Allwinnertech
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

#ifndef _pq_de35x_h_
#define _pq_de35x_h_

int de35x_set_deband(const char* data, int size);
int de35x_get_deband(char* data, int size);

int de35x_set_sharp(const char* data, int size);
int de35x_get_sharp(char* data, int size);

int de35x_set_dci(const char *data, int size);
int de35x_get_dci(char *data, int size);

int de35x_set_dlc(const char *data, int size);
int de35x_get_dlc(char *data, int size);

int de35x_set_gtm(const char *data, int size);
int de35x_get_gtm(char *data, int size);

int de35x_set_snr(const char *data, int size);
int de35x_get_snr(char *data, int size);

int de35x_set_tnr(const char *data, int size);
int de35x_get_tnr(char *data, int size);

int de35x_set_gamma_lut(const char *data, int size);
int de35x_get_gamma_lut(char *data, int size);

int de35x_set_asu(const char *data, int size);
int de35x_get_asu(char* data, int size);
#endif

