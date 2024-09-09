#pragma once

#include <android-base/unique_fd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "drmMode.h"
#include "drmProp.h"

namespace sunxi {

class DrmAtomicRequest
{
public:
    static std::unique_ptr<DrmAtomicRequest> create(bool testonly = false);
    ~DrmAtomicRequest();

    bool set(uint32_t objectId, const DrmProp& prop, uint64_t value);
    bool commit(::android::base::borrowed_fd drmFd);

    void enableSyncMode() { mSync = true; }

private:
    DrmAtomicRequest(drmModeAtomicReqPtr request, bool testonly)
        : mRequest(request), mTestOnly(testonly)
    { }

    drmModeAtomicReqPtr mRequest;
    bool mSync{false};
    bool mTestOnly;
};

}  // namespace sunxi
