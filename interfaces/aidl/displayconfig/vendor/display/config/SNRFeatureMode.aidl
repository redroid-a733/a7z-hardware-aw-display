// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

/*
 * snr setting for yuv layer
 */
@VintfStability
@Backing(type="int")
enum SNRFeatureMode {
    SNR_DISABLE,
    SNR_LEVEL1,
    SNR_LEVEL2,
    SNR_LEVEL3,
    SNR_CUSTOM,
    SNR_DEMO,
}
