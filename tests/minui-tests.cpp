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

#include <gtest/gtest.h>
#include <unistd.h>
#include "minui/minui.h"

class MinuiTest : public testing::Test {
public:
    virtual void SetUp() override {}
    virtual void TearDown() override {}
};

TEST_F(MinuiTest, initBackend)
{
    EXPECT_EQ(gr_init(), 0);
    gr_exit();
}

#define DEFAULT_DELAY() usleep(1000 * 1000 * 3)

TEST_F(MinuiTest, fillColor)
{
    EXPECT_EQ(gr_init(), 0);

    // turn on screen
    gr_fb_blank(false);
    gr_color(0x00, 0x00, 0x00, 0xff);
    gr_flip();
    gr_color(0x00, 0x00, 0x00, 0xff);
    gr_flip();
    gr_color(0x00, 0x00, 0x00, 0xff);
    gr_flip();

    for (int i = 0; i < 2; ++i) {
        // Red
        gr_color(0xff, 0x00, 0x00, 0xff);
        gr_clear();
        gr_flip();
        printf("show color Red\n");
        DEFAULT_DELAY();

        // Green
        gr_color(0x00, 0xff, 0x00, 0xff);
        gr_clear();
        gr_flip();
        printf("show color Green\n");
        DEFAULT_DELAY();

        // blue
        gr_color(0x00, 0x00, 0xff, 0xff);
        gr_clear();
        gr_flip();
        printf("show color Blue\n");
        DEFAULT_DELAY();
    }

    gr_exit();
}
