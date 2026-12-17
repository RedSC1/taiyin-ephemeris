# Taiyin Ephemeris（太阴星历）

[English README](README.md) · [文档](doc_cn/index.md) · [更新记录](CHANGELOG.md) · [路线图](ROADMAP.md)

太阴是一个 C++ 星历库，提供稳定的 C99 接口。可以用它算今晚月亮在哪个方向、
下一次日食什么时候发生，也能做农历转换和占星排盘。C++ 仓库自带从 DE442 压缩
得到的星历，不用另下 JPL 文件就能上手，也支持直接读取自己的 JPL BSP/SPK 文件。

语言绑定：[Python](https://github.com/RedSC1/py-ephemeris) ·
[Dart](https://github.com/RedSC1/dart-ephemeris) ·
[JavaScript / WebAssembly](https://github.com/RedSC1/js-ephemeris)。
原创代码许可证：[Apache-2.0](LICENSE)。

## 快速开始

**2024 年 1 月 1 日 12:00 UTC，从北京看，月亮在哪？**
在仓库根目录构建并运行[观测示例](examples/observed_utc_eop_bare_chart.cpp)：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target example_observed_utc_eop_bare_chart
./build/example_observed_utc_eop_bare_chart data
```

Windows 上运行对应的 `.exe`；Visual Studio 等多配置生成器会把它放在
`build/Release/` 下。

程序会输出太阳、月球和行星的位置。下面是月球这一行：

```text
Body           RA(deg)    Dec(deg)     Az(deg)    Alt(deg)   RefrAlt(deg)    Dist(AU)
Moon         165.09890     9.39892    56.44370   -21.20311      -21.20311    0.002722
```

高度角约为 **−21.2°**，所以当时月亮在地平线下。示例使用仓库的 `data/` 目录，
以及内置的闰秒和地球定向数据。

要接入自己的项目，可以从 [C99 构建与安装指南](doc_cn/c_api.md#构建与安装)
和[最小 C 调用示例](docs/c_api.md#minimal-example)开始。

## 可以做什么

- **天文观测：** 算视位置、站心坐标、恒星位置、地方太阳时、日出日落、
  晨昏和月相。[太阳可见性](doc_cn/solar_visibility.md) · [事件搜索](doc_cn/event_search.md)
- **日月食和掩星：** 搜索全球或地方日月食，求接触时刻、日食路径与月掩星。
  [日月食](doc_cn/eclipse_search.md) · [掩星](doc_cn/occultation_search.md)
- **中国历法：** 农历与公历互转、查节气和干支，支持部分历史历法规则。
  [农历指南](doc_cn/chinese_calendar.md)
- **占星排盘：** 14 种宫制可算回归黄道与传统恒星黄道的
  [宫头](doc_cn/astrology_houses.md#支持计算宫头的宫制)，其中 8 种支持
  [几何落宫](doc_cn/astrology_houses.md#几何落宫)。也支持
  [ayanamsha](doc_cn/astrology_sidereal.md)、月球交点和远地点。

[示例目录](examples/README.md)还有日月食搜索、汉代农历等可运行程序。
想排个星盘，把上面的目标换成 `example_astrology_house_chart` 即可：它会对比
回归黄道 Placidus 和 Lahiri 恒星黄道整宫制，也会演示为什么只看黄经和按几何
定义算出来的小数宫位不一定相同。

## 数据来源

| 数据源 | 覆盖和用途 |
| --- | --- |
| DE442 来源 OPM2 | C++ 仓库自带，约 **1550–2650 年**；和随附的 DE441 产品重叠时，AUTO 默认优先用它。 |
| DE441 来源 OPM2 | 仓库自带 **1800–2400 年**的数据；[全量数据包](doc_cn/ephemeris_data_packages.md#全量-de441-下载)另行下载，覆盖约 **30,370 年**（ZIP 约 85.3 MiB）。 |
| JPL BSP/SPK | 自行加载，支持的天体和时段取决于文件。 |
| 内置半解析星历 | 不用额外文件。主要天体约覆盖天文年份 **−6000 至 +10000**，精度不及数值星历；卫星模型有各自更窄的覆盖区间。 |

随附的 DE442 主天体文件合计约 **4.09 MB**。对比原始 DE442，采样得到的地心
几何方向最大误差为 **0.368 毫角秒**，视方向最大误差为 **0.364 毫角秒**，均小于
0.0004 角秒。这是压缩误差，不是最终位置的绝对精度。详见
[DE442 分天体验证结果](doc_cn/ephemeris_data_packages.md#随附-de442-精度验证)；无文件时的精度见
[半解析星历说明](doc_cn/semi_analytic_ephemeris.md)。

## 构建结构与可选扩展

- 源码构建需要 C++11 编译器和 CMake 3.16 或更新版本；使用
  [CMake presets](CMakePresets.json) 则需要 3.21 或更新版本。Windows x64 推荐
  MinGW-w64 GCC，ARM64 推荐 llvm-mingw Clang；MSVC 尽力支持。
- 基础 C 库包含天文、占星、中国历法和干支。直接在源码树中使用 C++ 时，天文计算
  链接 `taiyin_ephemeris`，调用恒星黄道、宫位或月球点还要链接
  `taiyin_astrology_extension`。应用和 FFI 建议用版本化 C 接口：
  [C ABI 11](doc_cn/c_api.md#兼容性策略)是兼容边界，C++ 二进制 ABI 不承诺稳定。
- [八字](doc_cn/bazi.md)和[紫微](ziwei_astrology/docs/api.md)是独立的可选模块，
  默认不构建，启用方法见[模块构建说明](doc_cn/c_api.md#构建与安装)。
- 要跑默认测试，构建时去掉 `--target`，再进入构建目录运行
  `ctest -C Release --output-on-failure`。

## 使用限制

站心位置、地平坐标和折射只支持地球观测者；固定星计算也要求观测者在地球。
内置卫星模型适合在无外部数据时兜底，不是高精度卫星星历。时间尺度计算也不复现
DE431 年代的潮汐加速度补偿约定。其他限制见
[覆盖范围与使用限制](doc_cn/current_limitations.md)。

农历和紫微使用固定 UTC 偏移或地方平太阳时经线，不内置命名时区数据库。
朔或节气若靠近夏令时切换，归属的当地民用日期可能与当地法定时间不一致，
但计算出的天文时刻不变。

## 许可证

Copyright 2026 RedSC1.

除另有注明外，太阴原创代码和文档使用 [Apache License 2.0](LICENSE)。
此前发布的版本仍按当时随附的许可证分发。第三方代码、改编材料和随仓库分发的数据
保留各自的条款，详见 [NOTICE](NOTICE)、相邻的来源文件及[第三方说明](doc_cn/third_party.md)。

内置月球半解析备用模型的 [ELP/MPP02 派生系数表](docs/ephemeris_provenance.md)
与实现代码分开存放。对此备用模型，太阴的 Apache-2.0 授权仅涵盖自有实现，
不涵盖系数表，包括用 DE441 校准后的派生表。系数表保留上游署名和适用的版权声明；
再分发条款尚未确认，计划替换这套级数。JPL 来源的 OPM2 月球文件是另一套数据。
