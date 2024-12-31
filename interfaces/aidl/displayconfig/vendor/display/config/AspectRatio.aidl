// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

@VintfStability
@Backing(type="int")
enum AspectRatio {
    ASPECT_RATIO_AUTO = 0,
    ASPECT_RATIO_FULL = 1,
    ASPECT_RATIO_4_3 = 2,
    ASPECT_RATIO_16_9 = 3,
    ASPECT_RATIO_MATCH_WIDTH = 4,
    ASPECT_RATIO_MATCH_HEIGHT = 5,
    ASPECT_RATIO_FULL_ONCE = 7,
    ASPECT_RATIO_RATIO_LOAD = 8,
}
