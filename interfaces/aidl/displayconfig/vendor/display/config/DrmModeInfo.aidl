// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

/*
 * drm mode info
 */
@VintfStability
parcelable DrmModeInfo {
    int clock;
    int hdisplay;
    int hsync_start;
    int hsync_end;
    int htotal;
    int hskew;
    int vdisplay;
    int vsync_start;
    int vsync_end;
    int vtotal;
    int vscan;
    int vrefresh;
    int flags;
    int type;
    String name;
    int id;
}
