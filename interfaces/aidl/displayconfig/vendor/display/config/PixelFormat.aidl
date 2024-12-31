// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

@VintfStability
@Backing(type="int")
enum PixelFormat {
    PIXEL_FORMAT_AUTO = 0,
    PIXEL_FORMAT_YUV422_12bit = 1,
    PIXEL_FORMAT_YUV420_10bit = 2,
    PIXEL_FORMAT_YUV444_8bit = 3,
    PIXEL_FORMAT_RGB888_8bit = 4,
    PIXEL_FORMAT_NUM,
}
