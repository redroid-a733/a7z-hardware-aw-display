/*
 * Copyright (C) 2024  Allwinnertech
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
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
@VintfStability
interface IDisplayConfig2 {
  String backend();
  int configHdcp(in boolean enable);
  String dumpDebugInfo();
  int forceEinkRefresh(in boolean rightNow);
  int forceRepluginExternalDisplay();
  vendor.display.config.LayerMode get3DLayerMode(in int display);
  int getActiveMode(in int display);
  vendor.display.config.AspectRatio getAspectRatio(in int display);
  vendor.display.config.HdcpAuthorizedStatus getAuthorizedStatus();
  vendor.display.config.HdcpLevel getConnectedHdcpLevel();
  vendor.display.config.DrmConnectorInfo getConnectorInfo(in int display);
  vendor.display.config.Dataspace getCurrentDataspace(in int display);
  vendor.display.config.Dataspace getDataspaceMode(in int display);
  vendor.display.config.DisplayPortType getDisplayPortType(in int display);
  int getEnhanceComponent(in int display, in vendor.display.config.EnhanceItem item);
  int getHDMINativeMode(in int display);
  int getHdmiUserSetting(in int display);
  int getMaxLuminance(in int display);
  vendor.display.config.PixelFormat getPixelFormat(in int display);
  vendor.display.config.SNRInfo getSNRInfo(in int display);
  vendor.display.config.ScreenMargin getScreenMargin(in int display);
  int[] getSupportedModes(in int display);
  vendor.display.config.PixelFormat[] getSupportedPixelFormats(in int display);
  int set3DLayerMode(in int display, in vendor.display.config.LayerMode mode);
  int setActiveMode(in int display, in int mode);
  int setAspectRatio(in int display, in vendor.display.config.AspectRatio ratio);
  int setDataspaceMode(in int display, in vendor.display.config.Dataspace mode);
  int setDisplayArgs(in int display, in int cmd1, in int cmd2, in int data);
  int setDisplayPortType(in int display, in vendor.display.config.DisplayPortType type);
  int setEinkBufferFd(in android.hardware.common.NativeHandle fd);
  int setEinkMode(in int mode);
  int setEinkUpdateArea(in int left, in int top, in int right, in int bottom);
  int setEnhanceComponent(in int display, in vendor.display.config.EnhanceItem item, in int value);
  int setMaxLuminance(in int display, in int maxLuminance);
  int setMode(in int display, in vendor.display.config.DrmModeInfo mode);
  int setPixelFormat(in int display, in vendor.display.config.PixelFormat fmt);
  int setSNRInfo(in int display, in vendor.display.config.SNRInfo snr);
  int setScreenMargin(in int display, in vendor.display.config.ScreenMargin margin);
  boolean supported3D(in int display);
  boolean supportedSNRSetting(in int display);
  int updateEinkRegion(in int left, in int top, in int right, in int bottom);
  int writeback(in int display, in int port, in android.hardware.common.NativeHandle buffer);
  vendor.display.config.DrmPriorityInfo[] getConnectorPriority();
  int setConnectorPriority(in vendor.display.config.DrmPriorityInfo[] info);
  String getDynamicLogoName(in int display);
  int setDynamicLogoName(in int display, in String logo);
}
