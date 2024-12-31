// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

/*
 * Eink support refresh mode
 */
@VintfStability
@Backing(type="int")
enum Hwc2_eink_refresh_mode_t {
    HWC2_EINK_INIT_MODE = 0x01,
    HWC2_EINK_DU_MODE = 0x02,
    HWC2_EINK_GC16_MODE = 0x04,
    HWC2_EINK_GC4_MODE = 0x08,
    HWC2_EINK_A2_MODE = 0x10,
    HWC2_EINK_GL16_MODE = 0x20,
    HWC2_EINK_GLR16_MODE = 0x40,
    HWC2_EINK_GLD16_MODE = 0x80,
    HWC2_EINK_GU16_MODE = 0x84,
    HWC2_EINK_CLEAR_MODE = 0x88,
    HWC2_EINK_GC4L_MODE = 0x8c,
    HWC2_EINK_GCC16_MODE = 0xa0,
    /*
     * use self upd win not de
     */
    HWC2_EINK_RECT_MODE = 0x400,
    HWC_EINK_DISABLE = 0xffffffff,
    HWC_EINK_MASK = 0xffff0000,
    HWC_EINK_SURFACEVIEW = 0x10000,
    HWC_EINK_FORCE_REFRESH = 0x20000,
    HWC_EINK_HANDWRITTEN = 0x40000,
    HWC_EINK_RELATIVE_COORDINATES = 0x80000,
    HWC_EINK_HANDWRITTEN_BG = 0x100000,
}
