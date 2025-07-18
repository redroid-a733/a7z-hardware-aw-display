# 前言

ini配置文件需要根据显示框架做区分，可以根据下表查询当前使用方案应该使用哪个文件夹的ini文件。

| 芯片型号  |   ini文件夹    | 显示框架 |
| :-------: | :------------: | :------: |
|   T527    |   T527-Demo    |  disp2   |
| T736/A733 | T736_A733_Demo |   drm    |
|   A537    |   A537-Demo    |   drm    |



# 使用方法

## U盘导入法

1. 配置文件重命名为`disp_config.ini`，拷贝到U盘根目录。
2. 使用转接口，将U盘接入板子能识别U盘的USB口。（如果没有USB口，尝试用转接线接到Type-C口上。）
3. 按住音量+键，直到启动kernel。



## 命令推入法

1. 执行以下命令将文件推入boot-loader分区。

```shell
adb root
adb shell mkdir -p /data/temp_file
adb shell mount /dev/block/mmcblk0p1 /data/temp_file
adb push <file_name> /data/temp_file/disp_config.ini
```

2. 重启后就可以看到配置生效。



# 常见问题

## 文件命名规则解析

DE0-TYPE0_DE1-TYPE1：

- 主显，使用DE0，连接到TYPE0
- 副显，使用DE1，连接到TYPE1

DE1-TYPE0_DE0-TYPE1:

- 主显，使用DE1，连接到TYPE0
- 副显，使用DE0，连接到TYPE1

如`DE1-LVDS720p_DE0-EDP.ini`即`LVDS`作为`主显`，使用`DE1`。`EDP`作为`副显`，使用`DE0`。

如`DE0-HDMI_DE1-LVDS720p.ini`即`HDMI`作为`主显`，使用`DE0`。`LVDS`作为`副显`，使用`DE1`。



## 如何判断文件更新是否成功

disp2框架：

![disp2文件更新成功标志](figures/disp2文件更新成功标志.png)

出现这两行log表示文件拷贝成功，若拷贝失败，请检查文件名是否正确，U盘分区格式是否正确。



drm框架：

![drm文件更新成功标志](figures/drm文件更新成功标志.png)

uboot阶段显示驱动会解析对应ini文件，并且把对应的显示通路使能起来。



## 使用ini后uboot正常但kernel不正常

1、启动时按住键盘`s`可以停在uboot命令行，然后查看log打印中 uboot 和 kernel 的地址。

![fdt地址打印](figures/fdt地址打印.png)

2、可以用以下命令，自行选择切换到哪个fdt地址。

```
fdt addr <地址>
```

3、检查对应节点的配置

```
fdt print /soc/disp
```


