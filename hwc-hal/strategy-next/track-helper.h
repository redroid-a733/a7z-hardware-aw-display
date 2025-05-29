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

#ifndef SUNXI_HWC_TRACK_H_
#define SUNXI_HWC_TRACK_H_

#include <layer.pb.h>
#include "planner.h"

namespace sunxi {

static inline void trackRecordInternal(PlaneIdx plane, float xscale, float yscale, uint32_t split,
        const std::shared_ptr<Layer>& layer, HWC2::Composition composition, FallbackErrorCode code,
        FrameLayerTrack* out)
{
    auto p = out->add_layer();

    p->set_id(layer->id());
    p->set_handle((uint64_t)layer->bufferHandle());
    p->set_composition((uint32_t)composition);
    p->set_zpos(layer->zOrder());
    p->set_blending(static_cast<uint32_t>(layer->blending()));
    p->set_transform(static_cast<uint32_t>(layer->transform()));
    p->set_dataspace(layer->dataspace());
    p->set_pixelformat(getLayerPixelFormat(layer));
    p->set_compress(layer->featureMask().mask & COMPRESS_MASK);
    p->set_planeid(plane);
    p->set_errorcode(code);
    p->set_alpha(layer->alpha());
    p->set_xscale(xscale);
    p->set_yscale(yscale);
    p->set_features(layer->featureMask().mask);
    p->set_split(split);

    hwc_rect_t f = layer->displayFrame();
    auto dispFrame = p->mutable_displayframe();
    dispFrame->set_left(f.left);
    dispFrame->set_top(f.top);
    dispFrame->set_right(f.right);
    dispFrame->set_bottom(f.bottom);

    hwc_rect_t c = layer->sourceCrop();
    auto crop = p->mutable_crop();
    crop->set_left(c.left);
    crop->set_top(c.top);
    crop->set_right(c.right);
    crop->set_bottom(c.bottom);

    if (isSoildLayer(layer)) {
        hwc_color_t hc = layer->solidColor();
        uint32_t color = (hc.a << 24) | (hc.r << 16) | (hc.g << 8) | hc.b;
        p->set_color(color);
    }
}

} // namespace sunxi

#endif
