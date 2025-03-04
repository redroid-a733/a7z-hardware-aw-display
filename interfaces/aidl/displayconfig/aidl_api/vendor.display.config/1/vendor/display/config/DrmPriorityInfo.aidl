// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

/*
 * drm priority info
 */
@VintfStability
parcelable DrmPriorityInfo {
    int connectorType;
    int connectorId;
    int priority;
}
