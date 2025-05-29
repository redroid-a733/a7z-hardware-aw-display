# 使用方法

1. 配置文件重命名为`disp_config.ini`，拷贝到U盘根目录
2. 使用转接口，将U盘接入板子typec-c接口
3. 按住音量+键，直到启动kernel

# 常见问题

1. 目前支持接口如下图所示

   ![image-20230630210017982](./figures/image-20230630210017982.png)

   DE0-TYPE0_DE1-TYPE1：

   - 主显，使用DE0，连接到TYPE0
   - 副显，使用DE1，连接到TYPE1

   DE1-TYPE0_DE0-TYPE1:

   - 主显，使用DE1，连接到TYPE0
   - 副显，使用DE0，连接到TYPE1

   如`DE1-LVDS720p_DE0-EDP.ini`即`LVDS`作为`主显`，使用`DE1`。`EDP`作为`副显`，使用`DE0`。

   如`DE0-HDMI_DE1-LVDS720p.ini`即`HDMI`作为`主显`，使用`DE0`。`LVDS`作为`副显`，使用`DE1`。

   > 后续配置文件更新至这个路径：platform/tidy/platform/hardware/aw/display/config/dts-overlay

---

2. 更新失败

   ![image-20230630210316291](./figures/image-20230630210316291.png)

   出现这两行log表示文件拷贝成功，若拷贝失败，请检查文件名是否正确，U盘分区格式是否正确

---
3. 使用ini后uboot正常但kernel不正常
   * 在`uboot`阶段使用`fdt`打印`uboot设备树信息`与`kernel的设备树信息`，主要关注`/soc/disp`、`/soc/lcdX(lcd0/lcd1/lcd2)`以及`/soc/edpX(edp0)`等。
   * 通过set_working_fdt去切换两者设备树。两个设备树的地址可以通过log得知：
   ![alt text](./figures/image-20250428230326486.png)
