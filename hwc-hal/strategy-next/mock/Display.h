
#ifndef MOCK_DISPLAY_H_
#define MOCK_DISPLAY_H_

#include <memory>
#include <set>

#include "Layer.h"
#include "Rect.h"
#include "uniquefd.h"

namespace sunxi {

class SortLayersByZ {
public:
    bool operator()(const std::shared_ptr<Layer>& lhs, const std::shared_ptr<Layer>& rhs) const
    {
        return lhs->zOrder() < rhs->zOrder();
    }
};

struct CompositionContext {
    std::set<std::shared_ptr<Layer>, SortLayersByZ> InputLayers;
    std::shared_ptr<Layer> FramebufferTarget;
    Rect Viewport;
    uniquefd RetireFence;
};

} // namespace sunxi

#endif
