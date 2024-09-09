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

#include "SkRender.h"

#include <ui/PixelFormat.h>
#include <SkColorSpace.h>
#include <SkImage.h>

using namespace android;

SkRender::SkRender()
    : mBitmap(nullptr), mPostedBuffer(nullptr), mCanvas(nullptr)
{

}

static inline SkColorType convertPixelFormat(PixelFormat format)
{
    switch (format) {
        case PIXEL_FORMAT_RGBX_8888:
            return kN32_SkColorType;
        case PIXEL_FORMAT_RGBA_8888:
            return kN32_SkColorType;
        default:
            return kUnknown_SkColorType;
    }
}

int SkRender::begin(ANativeWindow_Buffer& outBuffer)
{
    if (mCanvas || mBitmap) {
        return -1;
    }

    SkImageInfo info =
        SkImageInfo::Make(outBuffer.width, outBuffer.height, convertPixelFormat(outBuffer.format),
                outBuffer.format == PIXEL_FORMAT_RGBX_8888 ? kOpaque_SkAlphaType : kPremul_SkAlphaType,
                SkColorSpace::MakeSRGB());

    /* ssize_t bpr = outBuffer.stride * bytesPerPixel(outBuffer.format); */
    mBitmap = std::make_unique<SkBitmap>();
    mBitmap->setInfo(info, 0 /*rowBytes*/);

    if (outBuffer.width > 0 && outBuffer.height > 0)
        mBitmap->setPixels(outBuffer.bits);
    else
        mBitmap->setPixels(NULL);

    mCanvas = std::make_unique<SkCanvas>(*(mBitmap.get()));

    if (mPostedBuffer) {
        SkPaint paint;
        paint.setBlendMode(SkBlendMode::kSrc);

#ifdef SKIA_LEGACY_VERSION
        mCanvas->drawBitmap(*(mPostedBuffer.get()), 0, 0, &paint);
#else
#ifdef LIB_SKIA_V120
        sk_sp<SkImage> skimg = SkImages::RasterFromBitmap(*(mPostedBuffer.get()));
#else
        sk_sp<SkImage> skimg = SkImage::MakeFromBitmap(*(mPostedBuffer.get()));
#endif
        mCanvas->drawImage(skimg.get(), 0, 0, SkSamplingOptions(), &paint);
#endif
        mPostedBuffer = nullptr;
    }

    return 0;
}

int SkRender::clear(SkColor color)
{
    SkColor darkGray = color;
    mCanvas->clear(darkGray);
    return 0;
}

void SkRender::reset()
{
    mCanvas = nullptr;
    mPostedBuffer = std::move(mBitmap);
}

int SkRender::end()
{
    reset();
    return 0;
}

int SkRender::fillRect(const SkRect& rect, SkColor color)
{
    SkPaint paint;

    paint.setColor(color);
    paint.setBlendMode(SkBlendMode::kSrc);
    mCanvas->drawRect(rect, paint);

    return 0;
}

int SkRender::drawLine(SkPoint start, SkPoint end, SkColor color)
{
    SkPaint paint;
    paint.setColor(color);
    paint.setBlendMode(SkBlendMode::kSrc);
    mCanvas->drawLine(start, end, paint);

    return 0;
}

int SkRender::drawPoint(SkPoint p, const SkPaint& paint)
{
    mCanvas->drawPoint(p, paint);
    return 0;
}

int SkRender::drawString(
        const char str[],
        SkScalar x, SkScalar y, const SkFont& font, const SkPaint& paint)
{
    mCanvas->drawString(str, x, y, font, paint);
    return 0;
}

int SkRender::setClip(const SkRect& clip)
{
    mCanvas->clipRect(clip);
    return 0;
}

int SkRender::blit(const SkRect& src, const SkRect& dst)
{
    SkPaint paint;
    paint.setBlendMode(SkBlendMode::kSrc);

#ifdef SKIA_LEGACY_VERSION
    mCanvas->drawBitmapRect(*(mBitmap.get()), src, dst, &paint);
#else
#ifdef LIB_SKIA_V120
    sk_sp<SkImage> skimg = SkImages::RasterFromBitmap(*(mPostedBuffer.get()));
#else
    sk_sp<SkImage> skimg = SkImage::MakeFromBitmap(*(mBitmap.get()));
#endif
    mCanvas->drawImageRect(skimg.get(), src, dst, SkSamplingOptions(), &paint, SkCanvas::SrcRectConstraint::kFast_SrcRectConstraint);
#endif

    return 0;
}

SkColor SkRender::getColor(int x, int y) const
{
    if (mBitmap) {
        const SkPixmap& pixmap = mBitmap->pixmap();
        return pixmap.getColor(x, y);
    }
    return 0;
}

int SkRender::fillRectWithDstColorKey(const android::Rect& rect, SkColor color, SkColor colorkey)
{
    const SkPixmap& pixmap = mBitmap->pixmap();
    SkPaint paint;
    paint.setColor(color);
    paint.setBlendMode(SkBlendMode::kSrc);

    for (int y = rect.top; y < rect.bottom; y++) {
        for (int x = rect.left; x < rect.right; x++) {
            if (pixmap.getColor(x, y) == colorkey) {
                mCanvas->drawPoint(SkPoint::Make(x, y), paint);
            }
        }
    }
    return 0;
}
