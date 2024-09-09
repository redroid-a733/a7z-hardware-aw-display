
#include <errno.h>
#include <gtest/gtest.h>
#include <sys/mman.h>

namespace sunxi {

#include "Formats.h"

} // namespace sunxi

using namespace sunxi;

#define ALIGN(x, a) (((x) + (a)-1L) & ~((a)-1L))
#define GTEST_COUT std::cerr << "[ INFO     ] "

class FormatTest : public testing::Test {
public:
    virtual void SetUp() override {}
    virtual void TearDown() override {}
};

TEST_F(FormatTest, RGBA_stride_test)
{
    int align[3] = {16, 16, 16};
    int format = HAL_PIXEL_FORMAT_RGBA_8888;
    int w = 73;
    int h = 73;

    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 0), ALIGN(w * 4, 16));
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 1), 0);
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 2), 0);
}

TEST_F(FormatTest, YV12_stride_test)
{
    int align[3] = {16, 16, 16};
    int format = HAL_PIXEL_FORMAT_YV12;
    int w = 74;
    int h = 74;

    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 0), ALIGN(w, 16));
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 1), ALIGN(w / 2, 16));
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 2), ALIGN(w / 2, 16));

    int ysize = ALIGN(w, 16) * h;
    int vsize = ALIGN(w / 2, 16) * h / 2;
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 0), 0);
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 1), ysize);
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 2), ysize + vsize);
}

TEST_F(FormatTest, YV12_stride_test2)
{
    int align[3] = {32, 16, 16};
    int format = HAL_PIXEL_FORMAT_YV12;
    int w = 1200;
    int h = 2000;

    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 0), 1216);
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 1), 608);
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 2), 608);

    int ysize = 2432000;
    int vsize =  608000;
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 0), 0);
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 1), ysize);
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 2), ysize + vsize);
}

TEST_F(FormatTest, NV21_stride_test)
{
    int align[3] = {16, 16, 16};
    int format = HAL_PIXEL_FORMAT_YCrCb_420_SP;
    int w = 74;
    int h = 74;

    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 0), ALIGN(w, 16));
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 1), ALIGN(w, 16));
    EXPECT_EQ(hal_format_plane_pitches(format, w, h, &align, 2), 0);

    int ysize = ALIGN(w, 16) * h;
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 0), 0);
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 1), ysize);
    EXPECT_EQ(hal_format_plane_offsets(format, w, h, &align, 2), 0);
}

int main(int argc, char* argv[])
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

