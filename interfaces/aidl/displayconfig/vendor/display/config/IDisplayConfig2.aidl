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

package vendor.display.config;

import android.hardware.common.NativeHandle;
import vendor.display.config.AspectRatio;
import vendor.display.config.Dataspace;
import vendor.display.config.DisplayPortType;
import vendor.display.config.DrmConnectorInfo;
import vendor.display.config.DrmModeInfo;
import vendor.display.config.EnhanceItem;
import vendor.display.config.HdcpAuthorizedStatus;
import vendor.display.config.HdcpLevel;
import vendor.display.config.LayerMode;
import vendor.display.config.PixelFormat;
import vendor.display.config.SNRInfo;
import vendor.display.config.ScreenMargin;
import vendor.display.config.DrmPriorityInfo;

@VintfStability
interface IDisplayConfig2 {
    // Adding return type to method instead of out param String name since there is only one return value.
    /**
     * query display backend
     *   - "DISP2"   legacy sunxi disp2 backend
     *   - "DRM/KMS" sunxi drm/kms display backend
     */
    String backend();

    // Adding return type to method instead of out param int value since there is only one return value.
    /**
     * Hdcp config api
     */
    int configHdcp(in boolean enable);

    // Adding return type to method instead of out param String debugInfo since there is only one return value.
    /**
     * Retrieves implementation-defined debug information
     *
     * @return is a string of debug information.
     */
    String dumpDebugInfo();

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * eink force refresh
     */
    int forceEinkRefresh(in boolean rightNow);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * force external display plug-out and plug-in again
     */
    int forceRepluginExternalDisplay();

    // Adding return type to method instead of out param LayerMode mode since there is only one return value.
    /**
     * Get the 3D layer mode for the display.
     */
    LayerMode get3DLayerMode(in int display);

    /**
     * Returns the active mode that is current set for the display.
     *
     * @param display mode id or -1
     */
    int getActiveMode(in int display);

    // Adding return type to method instead of out param AspectRatio ratio since there is only one return value.
    AspectRatio getAspectRatio(in int display);

    // Adding return type to method instead of out param HdcpAuthorizedStatus status since there is only one return value.
    HdcpAuthorizedStatus getAuthorizedStatus();

    // Adding return type to method instead of out param HdcpLevel level since there is only one return value.
    HdcpLevel getConnectedHdcpLevel();

    /**
     * @param display Index of display to be query
     *          0 for primary display
     *          1 for external display
     * @param DrmConnectorInfo
     */
    DrmConnectorInfo getConnectorInfo(in int display);

    // Adding return type to method instead of out param Dataspace dataspace since there is only one return value.
    /**
     * Return the actual output dataspace for the display.
     */
    Dataspace getCurrentDataspace(in int display);

    // Adding return type to method instead of out param Dataspace mode since there is only one return value.
    /**
     * Return the HDR output strategy mode for the display.
     */
    Dataspace getDataspaceMode(in int display);

    // Adding return type to method instead of out param DisplayPortType type since there is only one return value.
    /**
     * Querry and set current display port type.
     */
    DisplayPortType getDisplayPortType(in int display);

    // Adding return type to method instead of out param int value since there is only one return value.
    /**
     * Color Enhance api for homlet platform.
     */
    int getEnhanceComponent(in int display, in EnhanceItem item);

    // Adding return type to method instead of out param int vic since there is only one return value.
    /**
     * @name       :getHDMINativeMode
     * @brief      :get best resolution from edid
     * @param[IN]  :display:index of display device
     * @param[OUT] :NONE
     * @param out     :- resolution mode id(dispmode)
     *              - -2 if current display is not hdmi
     */
    int getHDMINativeMode(in int display);

    // Adding return type to method instead of out param int hdmi_mode since there is only one return value.
    /**
     * @name       :getHdmiUserSetting
     * @brief      :get best resolution from edid
     * @param[IN]  :display:index of display device
     * @param[OUT] :NONE
     * @param out     :- 255:hdmi auto mode
     *              - dispmode defined in sunxi_display2.h
     *              - -2:if not hdmi device
     */
    int getHdmiUserSetting(in int display);

    // Adding return type to method instead of out param int maxLuminance since there is only one return value.
    /**
     * Return maxLuminance for the display.
     */
    int getMaxLuminance(in int display);

    // Adding return type to method instead of out param PixelFormat fmt since there is only one return value.
    /**
     * Get current active pixel format for the display.
     */
    PixelFormat getPixelFormat(in int display);

    // Move it to return, or add it to a Parcelable.
    SNRInfo getSNRInfo(in int display);

    // Adding return type to method instead of out param ScreenMargin margin since there is only one return value.
    ScreenMargin getScreenMargin(in int display);

    // Adding return type to method instead of out param int[] modes since there is only one return value.
    /**
     * Get supported modes for the display.
     *
     * @return vector of supported modes.
     */
    int[] getSupportedModes(in int display);

    // Adding return type to method instead of out param PixelFormat[] fmts since there is only one return value.
    /**
     * Get supported pixel formats for the display.
     */
    PixelFormat[] getSupportedPixelFormats(in int display);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * Set a new 3D layer mode for the display.
     *
     * @return is 0 upon success.
     */
    int set3DLayerMode(in int display, in LayerMode mode);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * Set a new mode for the display.
     *
     * @return is 0 upon success.
     */
    int setActiveMode(in int display, in int mode);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * Aspect ratio and screen margin api for homlet platform.
     */
    int setAspectRatio(in int display, in AspectRatio ratio);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * Set a HDR output strategy mode for the display.
     */
    int setDataspaceMode(in int display, in Dataspace mode);

    // Adding return type to method instead of out param int ret since there is only one return value.
    /**
     * @param display Index of display to be querry
     *        0 for primary display
     *        1 for external display
     * @return is 0 upon success.
     */
    int setDisplayArgs(in int display, in int cmd1, in int cmd2, in int data);

    // Adding return type to method instead of out param int error since there is only one return value.
    int setDisplayPortType(in int display, in DisplayPortType type);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * set eink handwriting buffer fd
     */
    int setEinkBufferFd(in android.hardware.common.NativeHandle fd);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * set eink refresh mode
     */
    int setEinkMode(in int mode);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * set eink update area
     */
    int setEinkUpdateArea(in int left, in int top, in int right, in int bottom);

    // Adding return type to method instead of out param int error since there is only one return value.
    int setEnhanceComponent(in int display, in EnhanceItem item, in int value);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * Set maxLuminance for the display.
     */
    int setMaxLuminance(in int display, in int maxLuminance);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * @param display Index of display to be mode set
     *          0 for primary display
     *          1 for external display
     *        mode drm mode info to be set
     * @param out 0 upon success.
     */
    int setMode(in int display, in DrmModeInfo mode);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * Set a new pixel format for the display.
     *
     * @return is 0 upon success.
     */
    int setPixelFormat(in int display, in PixelFormat fmt);

    // Adding return type to method instead of out param int error since there is only one return value.
    int setSNRInfo(in int display, in SNRInfo snr);

    // Adding return type to method instead of out param int error since there is only one return value.
    int setScreenMargin(in int display, in ScreenMargin margin);

    // Adding return type to method instead of out param boolean supported since there is only one return value.
    /**
     * Returns the 3D capability for the display.
     *
     * @return true when 3D output is capable.
     */
    boolean supported3D(in int display);

    // Adding return type to method instead of out param boolean supported since there is only one return value.
    /**
     * snr setting for yuv layer
     */
    boolean supportedSNRSetting(in int display);

    // Adding return type to method instead of out param int error since there is only one return value.
    /**
     * update eink handwriting update region
     */
    int updateEinkRegion(in int left, in int top, in int right, in int bottom);

    // Adding return type to method instead of out param int ret since there is only one return value.
    /**
     * @param display Index of display to be writeback
     *          0 for primary display
     *          1 for external display
     *        port display engine writeback port
     * @return is 0 upon success.
     */
    int writeback(in int display, in int port, in android.hardware.common.NativeHandle buffer);

    /**
     * get connector priority list
     */
    DrmPriorityInfo[] getConnectorPriority();

    /**
     * update connector priority list
     */
    int setConnectorPriority(in DrmPriorityInfo[] info);

    /**
     * get dynamic logo file name
     * @param display Index of display
     * @return logo name
     */
    String getDynamicLogoName(in int display);

    /**
     * get dynamic logo file name
     * @param display Index of display
     * @param logo Name of logo
     * @return is 0 upon success.
     */
    int setDynamicLogoName(in int display, in String logo);
}
