// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

/*
 * Display Port output type define.
 */
@VintfStability
@Backing(type="int")
enum DisplayPortType {
    DISPLAY_PORT_NONE = 0,
    DISPLAY_PORT_LCD = 1,
    DISPLAY_PORT_CVBS = 2,
    DISPLAY_PORT_HDMI = 4,
    DISPLAY_PORT_VGA = 8,
    DISPLAY_PORT_VDPO = 16,
    DISPLAY_PORT_EDP = 32,
    DISPLAY_PORT_RTWB = 64,
    DISPLAY_PORT_EINK = 64,
    DISPLAY_PORT_DP = 128,
}
