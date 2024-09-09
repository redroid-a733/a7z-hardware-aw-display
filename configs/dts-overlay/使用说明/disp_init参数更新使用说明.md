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

   > 后续配置文件更新至这个路径：platform/tidy/platform/hardware/aw/display/config/dts-overlay

2. 更新失败

   ![image-20230630210316291](./figures/image-20230630210316291.png)

   出现这两行log表示文件拷贝成功，若拷贝失败，请检查文件名是否正确，U盘分区格式是否正确