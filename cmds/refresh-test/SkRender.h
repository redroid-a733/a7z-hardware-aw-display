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

#ifndef __SK_RENDERER_H__
#define __SK_RENDERER_H__

#include <SkBitmap.h>
#include <SkBlendMode.h>
#include <SkCanvas.h>
#include <SkFont.h>
#include <SkImageInfo.h>
#include <SkPath.h>
#include <SkRect.h>
#include <ui/Region.h>
#include <memory>

#include <android/native_window.h>

using android::Rect;

class SkRender {
public:
    SkRender();

    /*
     * Reset to initialize state, and ready for next draw cycle.
     */
    void reset();

    int begin(ANativeWindow_Buffer& buffer);
    int end();

    /*
     * rendering api.
     */
    int clear(SkColor color = 0x00000000);
    int fillRect(const SkRect& rect, SkColor color);
    int drawLine(SkPoint start, SkPoint end, SkColor color);
    int drawPoint(SkPoint p, const SkPaint& paint);
    int drawString(const char str[], SkScalar x, SkScalar y, const SkFont& font, const SkPaint& paint);
    int setClip(const SkRect& clip);
    int blit(const SkRect& src, const SkRect& dst);
    SkColor getColor(int x, int y) const;
    int fillRectWithDstColorKey(const android::Rect& rect, SkColor color, SkColor colorkey);
    SkCanvas* canvas() { return mCanvas.get(); }

private:
    std::unique_ptr<SkBitmap> mBitmap;
    std::unique_ptr<SkBitmap> mPostedBuffer;
    std::unique_ptr<SkCanvas> mCanvas;
};

#endif
