// FIXME: license file, or use the -l option to generate the files with the header.

package vendor.display.config;

@VintfStability
@Backing(type="int")
enum HdcpLevel {
    HDCP_UNKNOWN,
    HDCP_NONE,
    HDCP_V1,
    HDCP_V2,
    HDCP_V2_1,
    HDCP_V2_2,
    HDCP_NO_OUTPUT,
}
