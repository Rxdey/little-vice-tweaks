# Little Vice Tweaks

[English](../README.md) · **简体中文**

Little Vice Tweaks 是一组 GTA VI 单人模式的小改动，优化游戏体验。

## 功能一览

| 功能             | 能做什么                                                         |
| ---------------- | ---------------------------------------------------------------- |
| 车灯补光（实验） | 夜间照亮更远的路面和两侧路肩，支持 10 档调节，默认关闭。         |
| 快速冥想         | 长按 **E** 一秒完成冥想，保留结束动画和奖励。                    |
| 地图快速打车     | 在地图上设置目的地后，长按 **T** 一秒直接叫车。                  |
| 家庭镜子扩展     | 在家照镜子就能选用全城 18 家沙龙的服务，也可以只显示去过的门店。 |
| 据点联动标记     | 用望远镜标记据点敌人时，会同时标记或取消同一据点的其他敌人。     |

## 安装

已在 Windows x64、GTA VI Xbox Series 1.0.2.1、[Vodka](https://github.com/skuza-oss/vodka) 以及 [ViceHook](https://github.com/0x000NULL/vicehook) / [VISE](https://github.com/letilav0/VISE) 环境下测试。

1. 使用 [ViceHook](https://github.com/0x000NULL/vicehook/blob/main/docs/INSTALL.md) 或 [VISE](https://github.com/letilav0/VISE) 启用原生模组加载；VISE 请在 `vise.ini` 中启用 overlay。
2. 从本仓库的 Releases 下载压缩包，将其中的 `LittleViceTweaks.asi` 解压到 ViceHook 的 `mods` 目录或 VISE 的 `plugins` 目录。
3. 启动游戏，按 **Ctrl + 8** 打开设置菜单。

## 功能详情

<details>
<summary><strong>车灯补光（实验）</strong></summary>

在「车辆灯光 → 车前补光（实验）」中选择 **1–10 档**。档位越高，照得越亮、越远。调回 **0 档** 即可关闭。

补光在游戏时间 **19:00 至次日 06:00** 生效。坐在驾驶位时，打开近光灯或远光灯即可触发补光。关灯或离开驾驶位后，补光自动停止。

![夜间开启补光后，车前路面和两侧路肩的照明效果](screen/light.png)

如果补光闪烁，可以打开再关闭电台轮盘，无需切换电台。如果仍然闪烁，请关闭补光。

</details>

<details>
<summary><strong>快速冥想</strong></summary>

进入冥想点，等右下角出现「快速完成」后，长按对应按键 **1 秒**。也可以按 **Ctrl + 0** 立即完成。

| 键盘  | Xbox  | PlayStation |
| ----- | ----- | ----------- |
| **E** | **X** | **□**       |

游戏会照常播放结束动画并发放奖励。

</details>

<details>
<summary><strong>地图快速打车</strong></summary>

在地图上设置目的地，长按对应按键 **1 秒**。游戏会自动退出地图，通过「坐我行」呼叫普通车型，无需打开手机。

| 键盘  | Xbox  | PlayStation |
| ----- | ----- | ----------- |
| **T** | **Y** | **△**       |

如果已有车辆正在接驾，再次叫车会先取消原订单，再按当前目的地重新叫车。

地图打车默认开启，可在「坐我行 → 启用地图叫车」中关闭。

</details>

<details>
<summary><strong>家庭镜子扩展</strong></summary>

用露西娅或杰森在家照镜子，在原有造型选项下方选择店名，即可浏览该店商品。购买时按游戏显示的价格扣款。返回镜子主页时，会自动选中刚才浏览的门店。

<img src="screen/mirror.png" width="360" alt="露西娅的家庭镜子菜单，发型和妆容下方列出沙龙门店">

在「通用设置 → 沙龙解锁方式」中选择哪些门店会出现在镜子里。

| 模式             | 显示规则                                                                     |
| ---------------- | ---------------------------------------------------------------------------- |
| 全部解锁（默认） | 按名称列出全部 18 家门店。在此模式下，到店不会新增或清除访问记录。           |
| 访问后解锁       | 按首次访问顺序列出在此模式下去过的门店。首次到店前，镜子只显示家庭原有选项。 |

选择「访问后解锁」后，到实体店打开服务菜单即可解锁，无需消费。看到解锁提示后，下次照镜子就能找到这家店。

两个角色和所有存档共享访问记录。开启前去过的门店不会自动补录。切换模式会保留已有记录。

解锁门店后，可选商品和分类仍会随角色、门店和游戏进度变化。

</details>

<details>
<summary><strong>据点联动标记</strong></summary>

在据点用望远镜标记一名敌人，约 150 米范围内属于同一据点的其他敌人也会被标记。再次标记该敌人取消标记时，同一据点的其他敌人也会一起取消。

游戏只会处理当前瞄准的敌人，本功能把同样的标记或取消操作应用到该据点的其他成员。只对与目标归属相同、处于同一任务、同一脚本和同一关系组的据点敌人生效，附近的野外敌人、已死亡敌人、玩家和其他归属的 NPC 不会受影响。

据点联动标记默认开启，可在「据点联动标记 → 启用据点联动标记」中关闭。

</details>

快速冥想和地图快速打车的手柄提示统一使用 Xbox 图标。使用 PlayStation 手柄时，**X** 对应 **□**，**Y** 对应 **△**。

<details>
<summary><strong>构建与致谢</strong></summary>

安装 Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载，在项目根目录运行以下命令。

```powershell
pwsh -NoProfile -File ./build.ps1 -Test -Package
```

生成的压缩包为 `dist/LittleViceTweaks-v1.2.0.zip`。

- [ViceHook](https://github.com/0x000NULL/vicehook) 提供插件加载、输入和绘制接口。
- 车辆和灯光接口编号来自 [ViceHook SDK](https://github.com/0x000NULL/vicehook/blob/v0.20.0/sdk/inc/natives.h) 引用的 [ScriptHook VI NativeDB](https://github.com/modpapi/scripthook-vi)（[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)），本项目改用 C ABI 调用。
- [SixNG](https://github.com/holdmysocks/SixNG) 用于开发时核对游戏脚本。

</details>
