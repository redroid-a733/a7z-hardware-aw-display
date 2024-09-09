
#include "DramDfsService.h"

#include <gtest/gtest.h>

class DramdfsTest : public ::testing::Test {
protected:
    virtual void SetUp() {}
    virtual void TearDown() {}
};

TEST_F(DramdfsTest, dramdfs_service_available)
{
    ASSERT_EQ(DramDfsService::getInstance().isAvailable(), true);
}

TEST_F(DramdfsTest, dramdfs_available_bandwidth)
{
    ASSERT_EQ(DramDfsService::getInstance().isAvailable(), true);
    int available = DramDfsService::getInstance().getDeAvailableBandwidth(true);
    EXPECT_GE(available, 500 * 1024 * 1024);
}

TEST_F(DramdfsTest, dramdfs_update_success)
{
    ASSERT_EQ(DramDfsService::getInstance().isAvailable(), true);
    int ret = DramDfsService::getInstance().updateRequirement(300000, true);
    EXPECT_GE(ret, 0);
}
