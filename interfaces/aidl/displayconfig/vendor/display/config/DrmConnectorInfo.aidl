// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

import vendor.display.config.DrmModeInfo;

@VintfStability
parcelable DrmConnectorInfo {
    int type;
    int connected;
    int currentModeId;
    DrmModeInfo[] supportedModes;
}
