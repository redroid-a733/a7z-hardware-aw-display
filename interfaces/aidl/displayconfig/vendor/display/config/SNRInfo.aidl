// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

import vendor.display.config.SNRFeatureMode;

@VintfStability
parcelable SNRInfo {
    SNRFeatureMode mode;
    int y;
    int u;
    int v;
}
