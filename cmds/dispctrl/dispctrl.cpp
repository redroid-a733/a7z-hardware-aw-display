/*
 * Copyright (C) 2024  Allwinnertech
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

#include <gui/ISurfaceComposer.h>
#include <gui/LayerState.h>
#include <gui/Surface.h>
#include <gui/SurfaceComposerClient.h>
#include <stdlib.h>

using namespace android;

int main(int argc, char** argv)
{
    sp<SurfaceComposerClient> client = new SurfaceComposerClient;
    sp<IBinder> display(SurfaceComposerClient::getInternalDisplayToken());

    if (argc == 2 && strcmp(argv[1], "off") == 0) {
        client->setDisplayPowerMode(display, 0);
        printf("OFF\n");
    } else {
        client->setDisplayPowerMode(display, 2);
        printf("ON\n");
    }

    return 0;
}
