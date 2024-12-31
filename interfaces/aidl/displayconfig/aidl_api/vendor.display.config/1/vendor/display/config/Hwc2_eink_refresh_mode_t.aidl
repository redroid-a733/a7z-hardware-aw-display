// FIXME: license file, or use the -l option to generate the files with the header.
///////////////////////////////////////////////////////////////////////////////
// THIS FILE IS IMMUTABLE. DO NOT EDIT IN ANY CASE.                          //
///////////////////////////////////////////////////////////////////////////////

// This file is a snapshot of an AIDL file. Do not edit it manually. There are
// two cases:
// 1). this is a frozen version file - do not edit this in any case.
// 2). this is a 'current' file. If you make a backwards compatible change to
//     the interface (from the latest frozen version), the build system will
//     prompt you to update this file with `m <name>-update-api`.
//
// You must not make a backward incompatible change to any AIDL file built
// with the aidl_interface module type with versions property set. The module
// type is used to build AIDL files in a way that they can be used across
// independently updatable components of the system. If a device is shipped
// with such a backward incompatible change, it has a high risk of breaking
// later when a module using the interface is updated, e.g., Mainline modules.

package vendor.display.config;
@Backing(type="int") @VintfStability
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
  HWC2_EINK_RECT_MODE = 0x400,
  HWC_EINK_DISABLE = 0xffffffff,
  HWC_EINK_MASK = 0xffff0000,
  HWC_EINK_SURFACEVIEW = 0x10000,
  HWC_EINK_FORCE_REFRESH = 0x20000,
  HWC_EINK_HANDWRITTEN = 0x40000,
  HWC_EINK_RELATIVE_COORDINATES = 0x80000,
  HWC_EINK_HANDWRITTEN_BG = 0x100000,
}
