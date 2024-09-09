
#include <errno.h>
#include <gtest/gtest.h>
#include <sys/mman.h>

#include "ColorMatrix.h"

#define GTEST_COUT std::cerr << "[ INFO     ] "

class ColorMatrixTest: public testing::Test {
public:
    virtual void SetUp() override {}
    virtual void TearDown() override {}
};

TEST_F(ColorMatrixTest, default)
{
    unsigned int rgb[3] = {230, 196, 200};
    sunxi::ColorMatrix matrix = sunxi::computeColorMatrixFromRGBColor(rgb);
    std::string str = sunxi::toString(matrix);

    GTEST_COUT << "\n" << str << std::endl;
}

TEST_F(ColorMatrixTest, white)
{
    unsigned int rgb[3] = {255, 255, 255};
    sunxi::ColorMatrix matrix = sunxi::computeColorMatrixFromRGBColor(rgb);
    std::string str = sunxi::toString(matrix);

    GTEST_COUT << "\n" << str << std::endl;
}
