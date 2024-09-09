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

#include <cstdio>
#include <functional>
#include "SkRender.h"
#include "TestSurface.h"

static int parse_options(int argc, char** argv);

const int MaxSurfacesCount =  4;
const int ColorBarWidth    = 64;

struct TestSurfaceSetting {
    int index;
    int zorder;
    const char* surfaceName;
    SkColor color;
    bool alpha;
};

static TestSurfaceSetting SurfaceSettings[MaxSurfacesCount] = {
    {0, INT_MAX-4, "DEBenchmark.0", 0x0078FAE0, true },
    {1, INT_MAX-5, "DEBenchmark.1", 0x00F484FA, false},
    {2, INT_MAX-6, "DEBenchmark.2", 0x006BFA8C, false},
    {3, INT_MAX-7, "DEBenchmark.3", 0x00FA7F52, false},
};

static float Alpha = 0.8;
static int SurfaceCount = MaxSurfacesCount;
static android::sp<android::TestSurface> FlingerSurfaces[MaxSurfacesCount] = { };

typedef struct FontInfo {
    std::string fontName;
    float size;
    SkFont font;
} FontInfo_t;
static FontInfo defaultFont;

#ifdef LIB_SKIA_V120
#include <sys/stat.h>
#include <SkFontMgr.h>
#include <SkStream.h>
#include <SkTypeface.h>
#include "include/ports/SkFontMgr_empty.h"

static void initDefaultFont(void)
{
    const char* kRobotoFont = "/system/fonts/Roboto-Regular.ttf";
    int fd = open(kRobotoFont, O_RDONLY);
    struct stat st = {};
    LOG_ALWAYS_FATAL_IF(fstat(fd, &st) == -1, "Failed to stat file %s", kRobotoFont);
    void* data = mmap(nullptr, st.st_size, PROT_READ, MAP_SHARED, fd, 0);
    std::unique_ptr<SkStreamAsset> fontData(new SkMemoryStream(data, st.st_size));

    static sk_sp<SkFontMgr> mgr;
    mgr = SkFontMgr_New_Custom_Empty();
    sk_sp<SkTypeface> typeface = mgr->makeFromStream(std::move(fontData));

    defaultFont.fontName = std::string("DroidSans");
    defaultFont.size = 40;
    defaultFont.font.setTypeface(std::move(typeface));
    defaultFont.font.setSubpixel(true);
    defaultFont.font.setSize(defaultFont.size);
    defaultFont.font.setEmbolden(true);
}
#else
static void initDefaultFont(void)
{
    defaultFont.fontName = std::string("DroidSans");
    defaultFont.size = 40;
    defaultFont.font.setTypeface(SkTypeface::MakeFromFile("/system/fonts/DroidSans.ttf"));
    defaultFont.font.setSubpixel(true);
    defaultFont.font.setSize(defaultFont.size);
    defaultFont.font.setEmbolden(true);
}
#endif

typedef std::function<void(SkRender&, const android::sp<android::TestSurface>&, const TestSurfaceSetting&)>
        RenderFuncType_t;

static void renderSurface(
        SkRender& render,
        const android::sp<android::TestSurface>& surface,
        const TestSurfaceSetting& config, RenderFuncType_t func = nullptr)
{
    surface->show(config.zorder);

    ANativeWindow_Buffer buffer;
    surface->lock(&buffer);

    int alpha = floor((config.alpha ? Alpha : 0.0f) * 0xff);
    SkColor blackgroundColor = (alpha << 24) | 0x00ffffff;
    SkColor barColor = 0xff000000 | config.color;

    SkRect rect = SkRect::MakeLTRB(
            ColorBarWidth * config.index, 0,
            ColorBarWidth * (config.index + 1), surface->height());

    render.begin(buffer);
    render.clear(blackgroundColor);
    render.fillRect(rect, barColor);

    if (!(func == nullptr))
        func(render, surface, config);

    render.end();

    surface->unlockAndPost();
}

static void refresh(
        SkRender& r,
        const android::sp<android::TestSurface>& s,
        const TestSurfaceSetting& cfg,
        int64_t runtime)
{
    auto renderFunction = [&](SkRender& render, const android::sp<android::TestSurface>& surface,
            const TestSurfaceSetting& config)
    {
        int sx = ColorBarWidth * (MaxSurfacesCount + 1);
        int sy = surface->height() / 2;

        char message[256] = {0};
        sprintf(message, "> Test Surface count  : [%d]", SurfaceCount);

        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kFill_Style);
        paint.setBlendMode(SkBlendMode::kSrc);
        paint.setColor(SK_ColorBLACK);

        // 2. draw test surface count message
        render.drawString(message, sx, sy, defaultFont.font, paint);

        // 3. draw runtime info
        sy += defaultFont.size * 1.5f;
        float elapsedSeconds = runtime / 1000.0f;
        sprintf(message, "> Test elapsed time  : %012.3f", elapsedSeconds);
        render.drawString(message, sx, sy, defaultFont.font, paint);
    };

    // 1. redraw the surface to colorbar
    renderSurface(r, s, cfg, renderFunction);
}

int main(int argc, char** argv)
{
    parse_options(argc, argv);

    initDefaultFont();

    SkRender render;
    android::SurfaceClient client;

    for (int i = 0; i < SurfaceCount; i++) {
        auto& config = SurfaceSettings[i];
        FlingerSurfaces[i] = client.createSurface(config.surfaceName);
        renderSurface(render, FlingerSurfaces[i], config);
    }

    std::mutex mutex;
    std::condition_variable condition;
    std::unique_lock<std::mutex> lock(mutex);

    nsecs_t startTime = systemTime(SYSTEM_TIME_MONOTONIC);
    const auto timeout = std::chrono::milliseconds(100);

    while (true) {
        if (condition.wait_for(lock, timeout) != std::cv_status::timeout) {
            continue;
        }
        int64_t runtime = nanoseconds_to_milliseconds(
                systemTime(SYSTEM_TIME_MONOTONIC) - startTime);

        refresh(render, FlingerSurfaces[0], SurfaceSettings[0], runtime);
    }
    return 0;
}

#include <getopt.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

static struct option opts[] = {
    {"alpha",  required_argument, 0, 'a'},
    {"count",  required_argument, 0, 'c'},
    {"help",   no_argument,       0, 'h'},
};

static void usage(const char* cmd)
{
    printf("Usage: %s [-a alpha] [-c count] [-h]\n"
            "       -a|--alpha alpha  specify alpha(0.0f ~ 1.0f) of each surface\n"
            "       -c|--count count  specify total test scurface count\n"
            "       -h|--help\n",
            cmd);
    exit(1);
}

static int parse_options(int argc, char** argv)
{
    int c;
    const char* comm = argv[0];

    while (1) {
        c = getopt_long(argc, argv, "a:c:h", opts, NULL);
        if (c == -1)
            break;

        switch (c) {
            case 'a': Alpha = strtof(optarg, nullptr); break;
            case 'c': SurfaceCount = strtoul(optarg, nullptr, 0); break;
            case 'h':
            default: usage(comm); exit(1);
        }
    }

    if (SurfaceCount > MaxSurfacesCount) {
        printf("Currently only supports up to [%d] surface layers !!!\n", MaxSurfacesCount);
        SurfaceCount = MaxSurfacesCount;
    }
    return 0;
}

