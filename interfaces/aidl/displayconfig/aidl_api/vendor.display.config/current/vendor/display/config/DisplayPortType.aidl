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
