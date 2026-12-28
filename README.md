# SoftBank Air 5 · OPPO CKB01

IPQ8072A 专用 U-Boot，基于 QSDK 12.5 和 chenxin527 的 uBootKit。仅构建 CKB01，保留双 USB 控制器、PHY8/9 和原有网口初始化。恢复页使用 GPIO16 状态灯。

# 本版本U-Boot有重大问题，已经刷成砖了，务必不要使用！

**新版双口切换、内置盘冷启动和网页分段下载待上板复测。** 恢复页没有登录验证，请在隔离网络中直连电脑。设备只有一个 APPSBL，首次安装前需备份 SPI 并准备外部编程器。网页升级要求已经运行本版引导器，原厂 U-Boot 不提供本页。

## 启动和恢复

- 默认命令为 `bootipq_usb`。先尝试外置 USB 控制器 0x08a00000 的第一个 FAT 分区，优先读已有的 `hook_image`，默认文件名为 `uImage-initramfs.itb`。失败后尝试 0x08c00000 内置虚拟盘 LUN0 的整盘 FAT，两个入口都失败则进入网页。
- 上电时按住 Reset 约 3 秒或中断串口倒计时执行 `httpd`。电脑直连网口，访问 <http://192.168.1.1/>。有 `custom_network` 环境设置时以串口提示为准。网络默认值只在内存中设置，不自动保存环境。恢复中不要连接上级局域网，U-Boot 会提供 DHCP。
- 网页可上传独立 FIT 从 RAM 启动，也可手动读取外置盘或跳过外盘从 SDX55 的 LUN0 启动。上传区位于 0x4c000000，FIT 暂存于 0x44000000。检查默认配置、内嵌 ARM64 Linux 内核及设备树、摘要、加载地址和大小。支持 CKB01 gzip 和原厂 HK09 未压缩 FIT。启动时追加 `air5.boot_source=ram`、`external` 或 `internal`。旧 Linux 的 init 可能忽略标记并自动挂载已有根盘。临时救援请使用独立 initramfs，测试内置系统前拔掉外置盘。
- 只使用 USB 大容量存储，不包含 MHI、ADB、远程 shell、SDX55 分区操作或模式配置。网页仅注册下表相关接口、启动接口和静态资源。串口保留 U-Boot 命令行。

## 无串口排查

1. 无外置盘上电时，等待 GPIO6 的时间上限为 45 秒，内置枚举重试窗口从发出请求起算 75 秒。单次 USB 调用可能另耗时间。内置盘读取或 FIT 校验失败会再试一次。自动引导返回后进入恢复页。
2. 在恢复页打开“运行日志”，可查看最近约 32 KiB 的 U-Boot 输出，页面每 3 秒刷新且可下载。两口分别对应 LAN1 / PHY8 和 LAN2 / PHY9，服务运行中每 500 ms 复查链路。只接一根直连线，换口后等待协商完成。
3. 如上电后无法访问恢复页，按住 Reset 冷启动进入恢复页。在“启动系统”选择“仅检查内置启动盘”，走与启动相同的 USB、FAT 和 FIT 校验路径，保留网页服务。检查日志中的 GPIO6、GPIO44、控制器、LUN 和 FIT 结果，再选择“从内置虚拟盘启动”。检查不会挂载或验证 Linux 根文件系统。
4. 日志仅存在 RAM 中，重启后无法读取上次的记录。U-Boot 同步读写 USB 时页面刷新会暂停。Linux 接管后恢复页关闭，无法记录内核启动日志。

## 虚拟盘和升级

在“虚拟 U 盘”页手动检测。每次写入虚拟盘之前重新枚举，核对内侧控制器、`05c6:f000`、GET_MAX_LUN 和 SCSI 写保护。无法确认时不会发出写命令。

| 实际设备 | 备份 | 允许更新 |
| --- | --- | --- |
| 原厂 29 MiB 单盘 | IPQ FIT 或整个 FAT16 | 仅在单 LUN、无写保护且布局匹配时临时替换 FIT，读回后立即启动 |
| 改造版 LUN0 | IPQ FIT 或整个 FAT | 保持只读 |
| 改造版 LUN1 | 完整原始 IMG | 同尺寸、同内核构建的 AIR5ROOT 系统盘镜像，覆盖包括配置在内的全部内容 |
| IPQ SPI NOR | 当前 640 KiB APPSBL | 本仓库打包的 `air5-uboot.bin`，仅写偏移 0x200000 至 0x2a0000 之前 |

原厂单盘来自 `/oatptmp/ipqimage.bin`，实际位于 `/run` 的 tmpfs。历史实机日志报告 59,392 个 512 字节扇区，写保护关闭。**单盘写入随模块断电消失。** 页面只识别实测的 FAT16 几何、两份一致的 FAT、固定长短文件名和从簇 2 开始的连续单文件。不会格式化未知磁盘。原厂 FAT16 最大 ITB 为 30,328,832 字节。

改造脚本在双盘模式把 LUN0 设为只读、LUN1 设为可写。系统盘位于 `/data/air5-openwrt/air5-rw.img`，MBR 分区 1 占位，分区 2 自 LBA 4096 起为 ext4 AIR5ROOT。系统盘更新只替换 LUN1，不会更新 LUN0 内核。请自行核对系统与现有启动 FIT 的 BUILD_ID 和内核版本，U-Boot 只检查磁盘布局和摘要。110 MiB 和 140 MiB 不能混刷。不要上传整盘外置 USB 安装镜像、压缩包或单独的 squashfs。

先下载备份，在电脑上确认保存并用 `sha256sum` 核对页面回执。虚拟盘写入需提供**新文件**的 SHA-256。写入后同步缓存并逐块读回比对。系统盘备份在 U-Boot 端分段读取，每段 2 MiB，按顺序计算全盘 SHA-256。浏览器可重试最近一段，最终拼接为单个完整 IMG。备份期间不要在其他标签页操作虚拟盘。系统盘还原仍需完整暂存，最大 160 MiB，内存不足将拒绝。写入没有断电回滚。若 SPI 更新中断，保持供电并查看串口，可能需要编程器恢复。校验标签和摘要用于防止错包或损坏，不能证明发布者身份。

## 构建

GitHub Actions 在推送 main 或手动运行时执行单一 CKB01 任务。使用仓库自带 ARMv7 GCC 和 `ipq807x_oppo_ckb01_defconfig`。Linux x86_64 下按 [.github/workflows/air5.yml](.github/workflows/air5.yml) 安装依赖，验证需要 Node.js。

```sh
./build.sh
./tests/verify.sh
```

产物目录为 `bin`。`air5-uboot.mbn` 是 Qualcomm ELF，`air5-uboot.bin` 在不改动 ELF 的前提下补齐到 640 KiB，最后 48 字节为板型标签和 SHA-256。网页只接受这个专用 BIN。原始 U-Boot 二进制和旧分区备份不能作为网页更新包。Actions 额外保留构建日志、链接映射和可用中间文件。验证失败会标记 UNVERIFIED 并继续上传。

本地可用私有备份做额外测试。后两条需要 dosfstools 和 mtools，只操作临时副本。第三条还需 qemu-arm-static，会在 ARM 用户态运行 HTTP 分段接收、LUN1 分段备份和 FIT 读盘测试，故意修改镜像来验证拒绝路径。

```sh
./tests/verify.sh /path/to/air5-rw.img
./tests/stock.sh /path/to/ipqimage.bin.original /path/to/uImage-initramfs.itb
AIR5_LUN1=/path/to/air5-rw.img ./tests/qemu.sh /path/to/ipqimage.bin.original /path/to/air5-ckb01-usb.img
```

## 上板验收

先通过受控测试启动确认串口、双网口、恢复页和两个控制器对应关系。分别验证外盘优先、无外盘回退和找不到有效 FIT 进入网页。对照串口和原始备份检查下载摘要，实测单盘临时写入、双盘读写及冷启动持久性。最后才测试 SPI 更新。GPIO6 等待与 GPIO12、GPIO5 时序参考原厂 APPSBL，IPQ 至 SDX55 的具体连线尚未实测确认。

## 致谢

- [QSDK U-Boot 2016](https://git.codelinaro.org/clo/qsdk/oss/boot/u-boot-2016/-/tree/NHSS.QSDK.12.5)
- [uBootKit](https://github.com/chenxin527/uboot-qsdk12.5-build)
- [Yuzhii0718 的 DHCP 实现](https://github.com/Yuzhii0718/bl-mt798x-dhcpd)
- [1980490718 的 U-Boot 分支](https://github.com/1980490718/u-boot-2016)
