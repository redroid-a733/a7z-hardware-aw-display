
#include "drmAtomicRequest.h"
#include "Debug.h"

namespace sunxi {

std::unique_ptr<DrmAtomicRequest> DrmAtomicRequest::create(bool testonly)
{
    drmModeAtomicReqPtr request = drmModeAtomicAlloc();
    if (!request) {
        return nullptr;
    }

    return std::unique_ptr<DrmAtomicRequest>(new DrmAtomicRequest(request, testonly));
}

DrmAtomicRequest::~DrmAtomicRequest()
{
    if (mRequest) {
        drmModeAtomicFree(mRequest);
    }
}

bool DrmAtomicRequest::set(uint32_t objectId, const DrmProp& prop, uint64_t value)
{
    int ret = drmModeAtomicAddProperty(mRequest, objectId, prop.getId(), value);
    if (ret < 0) {
        DLOGE("failed to set atomic request property %s to %" PRIu64 ": %s", prop.getName().c_str(),
              value, strerror(errno));
        return false;
    }
    return true;
}

bool DrmAtomicRequest::commit(::android::base::borrowed_fd drmFd)
{
    DTRACE_NAME("DrmAtomicRequest::commit");

    constexpr const uint32_t kCommitFlags =
            DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_ATOMIC_NONBLOCK;
    uint32_t flags = mSync ? (kCommitFlags & ~DRM_MODE_ATOMIC_NONBLOCK) : kCommitFlags;

    if (mTestOnly)
        flags |= DRM_MODE_ATOMIC_TEST_ONLY;

retry:
    int timeout = 3;
    int ret = drmModeAtomicCommit(drmFd.get(), mRequest, flags, 0);
    if (ret) {
        if (errno == EBUSY && timeout--) {
            /*
             * drmModeAtomicCommit will return busy if we do commit
             * before the previous crtc fake_commit flip done,
             * The fake_commit flip done will complete after fence signal(refer to
             * drm_atomic_helper_wait_for_flip_done), So we will retry 3 times before reture failure
             * to user.
             */
            usleep(500);
            goto retry;
        }
        DLOGE("atomic commit failed: error=%s flags=0x%08x\n", strerror(errno), flags);
        return false;
    }

    return true;
}

} // namespace sunxi
