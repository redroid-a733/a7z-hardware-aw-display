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

#include <dlfcn.h>
#include <sys/stat.h>
#include <android/choreographer.h>
#include <binder/IPCThreadState.h>
#include <ui/Fence.h>
#include <ui/FenceTime.h>
#include <utils/Looper.h>
#include <cstdio>
#include <functional>
#include "NativeSurface.h"
#include "SkRender.h"
#include "utils/Timers.h"

using namespace android;

static int parse_options(int argc, char** argv);
static void testTerminate();

static int LockTest = 0;
static int verbose = 0;
static int Timeout = 10;
const int ColorBarWidth = 64;
const int BufferCount = 3;
const int defaultTimeoutMs = 100;
const int defaultPeriodMs = 16;

struct NativeSurfaceSetting {
    int index;
    int zorder;
    const char* surfaceName;
    SkColor color;
    bool alpha;
};

static NativeSurfaceSetting SurfaceSetting = {
    0, INT_MAX - 4, "Refresh.Test", 0x0078FAE0, true,
};

static float Alpha = 0.8;
static android::sp<android::NativeSurface> FlingerSurfaces = { };

typedef struct FontInfo {
    std::string fontName;
    float size;
    SkFont font;
} FontInfo_t;
static FontInfo defaultFont;

#ifdef LIB_SKIA_V120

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

typedef std::function<void(SkRender&, ANativeWindow_Buffer&, const NativeSurfaceSetting&)>
        RenderFuncType_t;

static void renderSurface(
        SkRender& render,
        ANativeWindow_Buffer& buffer,
        const NativeSurfaceSetting& config, RenderFuncType_t func = nullptr)
{
    int alpha = floor((config.alpha ? Alpha : 0.0f) * 0xff);
    SkColor blackgroundColor = (alpha << 24) | 0x00F484FA;
    SkColor barColor = 0xff000000 | config.color;

    SkRect rect = SkRect::MakeLTRB(
            ColorBarWidth * config.index, 0,
            ColorBarWidth * (config.index + 1), buffer.height);

    render.begin(buffer);
    render.clear(blackgroundColor);
    render.fillRect(rect, barColor);

    if (!(func == nullptr))
        func(render, buffer, config);

    render.end();
}

static void renderSurfaceInit(
        SkRender& r,
        const android::sp<android::NativeSurface>& surface,
        const NativeSurfaceSetting& cfg,
        int64_t runtime)
{
    auto renderFunction = [&](SkRender& render, ANativeWindow_Buffer& buffer,
            const NativeSurfaceSetting& config)
    {
        int sx = ColorBarWidth * 4;
        int sy = buffer.height / 2;

        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kFill_Style);
        paint.setBlendMode(SkBlendMode::kSrc);
        paint.setColor(SK_ColorBLACK);

        // draw runtime info
        sy += defaultFont.size * 1.5f;
        char message[256] = {0};
        sprintf(message, "> Refresh Testing < ");
        render.drawString(message, sx, sy, defaultFont.font, paint);
    };

    ANativeWindowBuffer *buffer;
    int fenceFd;
    int ret = surface->dequeueBuffer(&buffer, &fenceFd);

    if (ret == android::OK) {
        sp<GraphicBuffer> gbuf = GraphicBuffer::from(buffer);
        void* vaddr;
        Region dirtyRegion;
        const Rect bounds(gbuf->width, gbuf->height);
        dirtyRegion.set(bounds);

        status_t res = gbuf->lockAsync(
            GRALLOC_USAGE_SW_READ_OFTEN | GRALLOC_USAGE_SW_WRITE_OFTEN,
            dirtyRegion.bounds(), &vaddr, fenceFd);

        if (res != android::OK) {
            surface->queueBuffer(buffer, -1);
            printf("lockAsync failed !\n");
            return;
        }

        ANativeWindow_Buffer anativebuf;
        anativebuf.width  = gbuf->width;
        anativebuf.height = gbuf->height;
        anativebuf.stride = gbuf->stride;
        anativebuf.format = gbuf->format;
        anativebuf.bits   = vaddr;

        // redraw the surface to colorbar
        renderSurface(r, anativebuf, cfg, renderFunction);

        int rfence = -1;
        gbuf->unlockAsync(&rfence);
        surface->queueBuffer(buffer, rfence);

    } else if (ret == android::TIMED_OUT) {
        printf("dequeue timeout!!!\n");
    }
}

struct RefreshTestInfo {
    int timeout;
    int testcount;
    int failure;
    nsecs_t min_signal_time;
    nsecs_t max_signal_time;
};

static RefreshTestInfo mTestInfo = {0, 0, 0, defaultPeriodMs, defaultPeriodMs};
static std::shared_ptr<FenceTime> mReleaseFences[2];

static void refreshRateVerify(const android::sp<android::NativeSurface>& surface)
{
    static int skipCount = 0;
    ANativeWindowBuffer *buffer;
    int fenceFd;
    int ret = surface->dequeueBuffer(&buffer, &fenceFd);

    if (ret == android::OK) {

        if (mReleaseFences[1] && mReleaseFences[0] && skipCount++ > 4) {
            nsecs_t a = mReleaseFences[0]->getSignalTime();
            nsecs_t b = mReleaseFences[1]->getSignalTime();
            nsecs_t interval = nanoseconds_to_milliseconds(a - b);

            if (verbose)
                printf("signal time: %" PRId64 "ms, %" PRId64 " %" PRId64 "\n", interval, a, b);

            if (interval >= (defaultPeriodMs + 2) || interval <= (defaultPeriodMs - 2)) {
                mTestInfo.failure++;
            }
            mTestInfo.min_signal_time = std::min(mTestInfo.min_signal_time, interval);
            mTestInfo.max_signal_time = std::max(mTestInfo.max_signal_time, interval);
        }

        std::shared_ptr<FenceTime> fenceTime = nullptr;
        if (fenceFd >= 0) {
            sp<Fence> acquireFence = new Fence(fenceFd);
            fenceTime = std::make_shared<FenceTime>(acquireFence);

            if (fenceTime->wait(defaultTimeoutMs) != android::NO_ERROR) {
                printf("wait fence timeout!\n");
                mTestInfo.timeout = 1;
                testTerminate();
            }
        }
        mReleaseFences[1] = mReleaseFences[0];
        mReleaseFences[0] = fenceTime;

        surface->queueBuffer(buffer, -1);
        mTestInfo.testcount++;

    } else if (ret == android::TIMED_OUT) {
        printf("dequeue timeout!!!\n");
        mTestInfo.timeout = 1;
        testTerminate();
    }
}

enum {
    REQUEST_REFRESH = 1,
    REQUEST_EXIT = 2,
};

class Handler;
static AChoreographer *mChoreographer;
static sp<Handler> mHandler;
static sp<Looper> mLooper;
static bool mTerminated = false;

static void choreographerCallback(int64_t timestemp, void *) {
    mLooper->sendMessage(mHandler.get(), Message(REQUEST_REFRESH));
}

static void testTerminate() {
    mLooper->sendMessage(mHandler.get(), Message(REQUEST_EXIT));
}

class Handler : public MessageHandler {
public:
    Handler() = default;
    virtual void handleMessage(const Message& message) {
        switch (message.what) {
            case REQUEST_REFRESH:
                refreshRateVerify(FlingerSurfaces);
                break;
            case REQUEST_EXIT:
                mTerminated = true;
                break;
        }
    }
};

static void lock_unlock_test()
{
    int i = 0;
    ANativeWindow_Buffer buffer;

    while (i++ < 10000) {
        int ret = FlingerSurfaces->lock(&buffer);
        usleep(1000 * 100);
        FlingerSurfaces->unlockAndPost();
        printf("window lock ret=%d\n", ret);
    }
}

int main(int argc, char** argv)
{
    dlopen("libfdtrack.so", RTLD_GLOBAL);
    parse_options(argc, argv);

    initDefaultFont();

    SkRender render;
    android::SurfaceClient client;

    auto& config = SurfaceSetting;
    FlingerSurfaces = client.createSurface(config.surfaceName);
    FlingerSurfaces->setBufferCount(BufferCount);
    FlingerSurfaces->setDequeueTimeout(milliseconds_to_nanoseconds(defaultTimeoutMs));
    FlingerSurfaces->show(config.zorder);

    for (int i = 0; i < BufferCount;  i++) {
        config.index = i;
        renderSurfaceInit(render, FlingerSurfaces, config, 0);
    }

    if (LockTest)
        lock_unlock_test();

    usleep(1000 * 100);

    nsecs_t startTime = systemTime(SYSTEM_TIME_MONOTONIC);
    auto exitTime = startTime + seconds_to_nanoseconds(Timeout);

    mLooper = Looper::prepare(Looper::PREPARE_ALLOW_NON_CALLBACKS);
    mChoreographer = AChoreographer_getInstance();
    mHandler = new Handler();

    AChoreographer_postFrameCallback64(mChoreographer, choreographerCallback, 0);

    do {
        IPCThreadState::self()->flushCommands();
        mLooper->pollOnce(-1);

        if (systemTime(SYSTEM_TIME_MONOTONIC) > exitTime || mTerminated)
            break;
        AChoreographer_postFrameCallback64(mChoreographer, choreographerCallback, 0);

    } while (true);

    usleep(1000 * 100);
    NativeSurface* p = FlingerSurfaces.get();
    FlingerSurfaces = nullptr;

    printf("result: %d %d %d %" PRId64 " %" PRId64 "\n", mTestInfo.timeout, mTestInfo.testcount, mTestInfo.failure,
           mTestInfo.max_signal_time, mTestInfo.min_signal_time);

    return 0;
}

#include <getopt.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

static struct option opts[] = {
    {"alpha",  required_argument, 0, 'a'},
    {"time",   required_argument, 0, 't'},
    {"lock",   no_argument,       0, 'l'},
    {"verbose",no_argument,       0, 'v'},
    {"help",   no_argument,       0, 'h'},
};

static void usage(const char* cmd)
{
    printf("Usage: %s [-a alpha] [-t time] [-h]\n"
            "       -a|--alpha alpha  specify alpha(0.0f ~ 1.0f) of each surface\n"
            "       -t|--time seconds specify total test time in seconds\n"
            "       -l|--lock         Surface lock/unlock test\n"
            "       -v|--verbose      verbose log\n"
            "       -h|--help\n",
            cmd);
    exit(1);
}

static int parse_options(int argc, char** argv)
{
    int c;
    const char* comm = argv[0];

    while (1) {
        c = getopt_long(argc, argv, "a:t:lhv", opts, NULL);
        if (c == -1)
            break;

        switch (c) {
            case 'a': Alpha = strtof(optarg, nullptr); break;
            case 't': Timeout = strtof(optarg, nullptr); break;
            case 'v': verbose = 1; break;
            case 'l': LockTest = 1; break;
            case 'h':
            default: usage(comm); exit(1);
        }
    }

    return 0;
}

