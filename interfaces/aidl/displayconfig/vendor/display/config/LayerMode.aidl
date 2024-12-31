// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

/*
 * Frame layout mode for 3D output.
 */
@VintfStability
@Backing(type="int")
enum LayerMode {
    LAYER_2D_ORIGINAL = 0,
    LAYER_2D_LEFT = 1,
    LAYER_2D_TOP = 2,
    LAYER_3D_LEFT_RIGHT_HDMI = 3,
    LAYER_3D_TOP_BOTTOM_HDMI = 4,
    LAYER_2D_DUAL_STREAM = 5,
    LAYER_3D_DUAL_STREAM = 6,
    LAYER_3D_LEFT_RIGHT_ALL = 7,
    LAYER_3D_TOP_BOTTOM_ALL = 8,
}
