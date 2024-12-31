// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

@VintfStability
@Backing(type="int")
enum Dataspace {
    DATASPACE_MODE_AUTO = 0,
    DATASPACE_MODE_HDR = 1,
    DATASPACE_MODE_WCG = 2,
    DATASPACE_MODE_SDR = 3,
    DATASPACE_MODE_OTHER = 4,
    DATASPACE_MODE_NUM,
}
