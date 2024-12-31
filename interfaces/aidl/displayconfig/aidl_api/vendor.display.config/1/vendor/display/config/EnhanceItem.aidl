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
enum EnhanceItem {
  ENHANCE_MODE = 0,
  ENHANCE_BRIGHT = 1,
  ENHANCE_CONTRAST = 2,
  ENHANCE_DENOISE = 3,
  ENHANCE_DETAIL = 4,
  ENHANCE_EDGE = 5,
  ENHANCE_SATURATION = 6,
  ENHANCE_COLOR_TEMPERATURE = 7,
  ENHANCE_SMART_BACKLIGHT = 8,
  ENHANCE_AISR = 9,
  ENHANCE_sRGB_White_Point = 10,
}
