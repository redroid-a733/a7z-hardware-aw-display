/*
 * Copyright (C) 2023  Allwinnertech
 * Author: xiaozhineng <xiaozhineng@allwinnertech.com>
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

#ifndef _lcd_param_update_h_
#define _lcd_param_update_h_

#define LCD_REG_COUNT 27

typedef struct _lcd_screen_param_t{
    int id; //27
    unsigned int lcd_node;
    unsigned int value[LCD_REG_COUNT];
} lcd_screen_param_t;

int set_lcd_timing(const char* data, int size);
int get_lcd_timing(char* data, int size);

#endif
