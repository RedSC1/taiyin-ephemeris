# 占星宫位基础

文档状态：当前说明
主要头文件：`include/taiyin/astrology/houses.h`

这个扩展计算地方角点，以及回归黄道和传统恒星黄道的宫位。完整流程见
[从 UTC 排盘的示例](../examples/astrology_house_chart.cpp)。

## 输入与参考面约定

```cpp
calc_houses_ut(&context, jd_ut, system_id, &result)
calc_houses_tt(&context, jd_tt, system_id, &result)
calc_houses_from_armc(armc_rad, latitude_rad, true_obliquity_rad, system_id, &result)
```

`NativeCalcContext` 必须通过 `native_context_set_observer_location()` 或某个
topocentric observer setter 安装有效的观测者位置。经度东正。海拔、大气设置和
topocentric 位置改正不参与宫位几何。

`calc_houses_from_armc()` 是不依赖时间模型的纯几何入口。参数均为弧度，也不读取
`NativeCalcContext`；适合已经持有地方 ARMC 和目标历元真黄赤交角的调用方。

`calc_houses_ut()` 和 `calc_houses_tt()` 使用 context 当前选择的岁差、章动模型；
`calc_houses_from_armc()` 则直接使用调用方传入的 ARMC 和真黄赤交角：

- `armc_rad` 是地方视恒星时。
- `ascendant_rad`、`midheaven_rad`、`vertex_rad`、`east_point_rad` 和所有宫头
  都是当日真黄道上的热带黄经。
- `calc_houses_ut()` 的输入按 UT1 解释。`calc_houses_tt()` 会先用 context
  选择的 Delta-T 模型反推出 UT1，再计算恒星时。

两个按时间计算的入口还会返回 ARMC、ASC、MC、Vertex、East Point 和十二宫头的
中心差分角速度，单位是“弧度/对应输入时间尺度日”。`calc_houses_from_armc()`
没有时间轴，因此速度字段保持 `NAN`。若前后相邻样本解析成不同 fallback 宫制，
位置结果仍有效，速度保持 `NAN`，并设置
`TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE`。

## 支持计算宫头的宫制

下列 14 种内置宫制都能算十二宫头。只要宫头有效，就能用
[宫头弧入口](#连续宫头弧位置)按黄经查落宫；这和
[几何落宫](#几何落宫)是两套入口，并非每种宫制都支持后者。

| 标识 | 含义 |
| --- | --- |
| `TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN` | 第一宫头是 ASC 所在 30 度星座的起点。 |
| `TAIYIN_HOUSE_SYSTEM_EQUAL` | 第一宫头就是 ASC，后续宫头每隔 30 度。 |
| `TAIYIN_HOUSE_SYSTEM_PORPHYRY` | MC 到 ASC、ASC 到 IC 的黄道弧各三等分。 |
| `TAIYIN_HOUSE_SYSTEM_PLACIDUS` | 按半日弧、半夜弧的标准迭代构造，将各象限作时间三等分。 |
| `TAIYIN_HOUSE_SYSTEM_KOCH` | 按时间三等分 MC 的半昼弧，以相应时刻的地平线与黄道交点确定中间宫头。 |
| `TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS` | 等分天赤道，再通过宫圈投影到黄道。 |
| `TAIYIN_HOUSE_SYSTEM_CAMPANUS` | 等分卯酉圈，再通过宫圈投影到黄道。 |
| `TAIYIN_HOUSE_SYSTEM_ALCABITIUS` | 三等分 ASC 的半日弧和半夜弧。 |
| `TAIYIN_HOUSE_SYSTEM_POLICH_PAGE` | Polich/Page 的 topocentric 宫圈构造。 |
| `TAIYIN_HOUSE_SYSTEM_MORINUS` | 将天赤道上每隔 30 度的点转换到黄道。 |
| `TAIYIN_HOUSE_SYSTEM_EQUAL_MC`（Swiss `D`） | 第十宫头是 MC，各宫头按黄经间隔 30°。 |
| `TAIYIN_HOUSE_SYSTEM_VEHLOW`（`V`） | 等宫，ASC 在第一宫正中。 |
| `TAIYIN_HOUSE_SYSTEM_SRIPATI`（`S`） | 每个宫头取前一个与当前 Porphyry 宫头之间的黄道弧中点。 |
| `TAIYIN_HOUSE_SYSTEM_MERIDIAN`（`X`） | 第十宫头的赤经是 ARMC，其余宫头在黄道上按赤经间隔 30°；投影方式不同于 Morinus。 |

`HouseResult::cusp_longitude_rad[0]` 是第一宫头。结果同时返回请求和实际采用的
system id。若 Placidus 在极圈内无解，或迭代未收敛，会回退到 Porphyry；
Koch 在极圈内也采用相同回退。`requested_system_id` 保持原始请求，
`resolved_system_id` 记录最终采用的系统，并设置
`TAIYIN_HOUSE_RESULT_USED_FALLBACK`。若最终采用 Porphyry，还会额外设置
`TAIYIN_HOUSE_RESULT_FALLBACK_PORPHYRY`。

## 恒星黄道宫头

```cpp
calc_sidereal_houses_ut(&context, jd_ut, TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
    TAIYIN_SIDEREAL_AYANAMSHA_LAHIRI, 0, &houses)
```

`calc_sidereal_houses_ut()` 和 `calc_sidereal_houses_tt()` 先算当日真黄道的宫位几何，
再把黄道角点转到指定的恒星黄道。ARMC 是赤道角度，不减 ayanamsha。整宫的第一宫头
取**恒星黄道上升点所在星座的 0°**，不是平移回归黄道的第一宫头。速度采样跨越换座边界时，
会标记宫头速度不可用，不会把整宫跳变当成正常速度。

`flags` 传 `0` 用默认口径，也可以传一个已有的 ayanamsha 岁差策略标志；不接受固定历元
参考面或星体位置 flags。查宫头弧时，用相同 ayanamsha 和岁差策略取得恒星黄道星体黄经。
若要算考虑黄纬的几何落宫，仍传**回归黄道**坐标。C ABI 对应
`taiyin_calc_sidereal_houses_ut()` 和 `taiyin_calc_sidereal_houses_tt()`，结果结构不变。

使用 `calc_sidereal_houses_tt_ex()` / `calc_sidereal_houses_ut_ex()` 可以选择
[其他参考面](astrology_sidereal.md#恒星黄道参考面)。`ECL_T0`、`SSY_PLANE` 需要提供
参考历元；`ECL_DATE`、J2000 和传统模式在 C++ 中传无效 split-JD `(0, NAN)`，C ABI
传 `NULL`。新入口算不了指定宫制就报错，不回退；旧入口行为不变。

固定平面用目标黄道和当日真赤道的有向交线求辅助 ARMC 与黄赤交角，再用原分宫公式。
结果的 `armc_rad` 是辅助 ARMC。与 Rust、Swiss 一样，固定平面的整宫先在辅助坐标中
对齐星座，再平移零点，因此输出宫头不一定是 30° 的整数倍。

## 连续宫头弧位置

```cpp
calc_house_position_from_longitude(&houses, longitude_rad, &position)
```

这个辅助函数把黄经放入已有 `HouseResult` 的宫头分区；黄经须和宫头属于同一种黄道。
它返回 1 起算的宫号、
从本宫头走向下一宫头的比例，以及 `house_number + fraction`。恰好落在宫头上的点
归入后一个宫。

它只算黄经在宫头弧上的位置，不代表按该宫制几何定义算出的落宫。

## 几何落宫

- **用目标的黄经和黄纬：** Placidus、Koch、Regiomontanus、Campanus、
  Alcabitius、Polich/Page、Meridian。
- **走几何入口，但不使用目标黄纬：** Morinus 将目标黄经映射到该宫制的赤道刻度。
- **用已有宫头按黄经查落宫：** Whole Sign（整宫）、Equal（等宫）、Porphyry、
  Equal MC、Vehlow、Sripati。这六种宫制和自定义宫制调用几何入口时返回
  `TAIYIN_ERROR_UNSUPPORTED`。

`calc_house_position_geometric_ut()` 和 `calc_house_position_geometric_tt()`
沿用 context 的观察地点、岁差和章动模型。调用者传入同一历元下目标在**当日真回归黄道**
上的黄经与黄纬，单位是弧度。函数本身不查星历，也不先算一遍宫头。已经有地方 ARMC 和
真黄赤交角时，可以直接用纯几何入口：

```cpp
taiyin::astrology::HousePositionResult position;
const double deg = taiyin::TAIYIN_DEG_TO_RAD;  // <taiyin/angle.h>
const auto status = taiyin::astrology::calc_house_position_from_ecliptic(
    50.0 * deg, 35.0 * deg, 23.4 * deg,
    taiyin::astrology::TAIYIN_HOUSE_SYSTEM_PLACIDUS,
    147.019089355885 * deg, 5.0 * deg, 0, &position);
// 成功时在第 12 宫，连续宫位约 12.956；仅按黄经查宫头弧则在第 1 宫。
```

Placidus 按目标的半昼弧与半夜弧分宫；Koch 以 MC 的半昼弧为时间尺度，按目标
的升落时角计算，东西两套解都可用时按目标在子午线的哪一侧取值；Campanus 等分卯酉圈，
Regiomontanus 等分天赤道后沿地平南北轴投影。Alcabitius 用**上升点**的半昼弧、半夜弧
分区，再放入目标的赤经；Polich/Page 求目标所在的宫圈，宫圈的极高随象限内位置变化。
Meridian 直接用目标的赤经；Morinus 则把目标**黄经**映射回分宫时用的赤道刻度，再算
宫内比例。这个刻度不是目标的实际赤经，黄纬不参与。比如 ARMC `0°`、黄赤交角 `23.44°`、
目标黄经 `15°` 时，按赤道刻度为 `10.542681`，按黄经宫头弧为 `10.537434`。
即使黄纬为零，几何宫位的小数部分也不一定等于黄经弧上的比例。几何边界归入从该边界
开始的宫，包括第 12 宫到第 1 宫的接缝。

没有升落半弧、Koch 的东西半区均无解，或目标恰落在投影的奇点时，
默认返回 `TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED`。
几何入口不沿用**宫头**的 Porphyry 回退，也不按极区宫头的显示约定重新编号。几何定义见
[Swiss Ephemeris 手册 §6.2、§6.5](https://www.astro.com/swisseph/swisseph.htm)。

### Koch 近似开关

`options=0` 时只返回严格解。传 `TAIYIN_HOUSE_POSITION_ALLOW_KOCH_APPROX`（C 中加
`TAIYIN_C_` 前缀）后，目标或 MC 缺少正常升落交点时，Koch 可采用临界半弧，按 Swiss
带警告的拱极口径尝试落宫。MC 半弧为零、赤经无定义或目标仍落不进 Koch 有效半区时，
仍然返回无解。这个选项不会换成 Porphyry，也不影响其他宫制。

只有实际采用近似并成功，C++ 的 `out_result_flags` 才会有 `kResultFlagKochApprox`；
C ABI 则用 `taiyin_call_result_flags()` 读 `TAIYIN_RESULT_FLAG_KOCH_APPROX`。
开了开关但仍有严格解时，结果不变，也不会带警告。

C ABI 提供对应的 `taiyin_` 前缀入口，结果结构仍用
`taiyin_house_position_result_init()` 初始化。

## 自定义宫制

公开计算路径通过 extension 自己的 registry 选择宫制，不再依赖硬编码 switch。
自定义宫制可按下面的形状注册：

```cpp
bool my_houses(
    const HouseSystemDispatchData* data,
    double cusps_rad[12]
);

add_house_system_model(HouseSystemModelEntry(
    TAIYIN_HOUSE_SYSTEM_CUSTOM_START,
    &my_houses,
    TAIYIN_HOUSE_SYSTEM_PORPHYRY));
```

自定义 id 必须不小于 `TAIYIN_HOUSE_SYSTEM_CUSTOM_START`，不能覆盖内置或已有 id。
fallback 必须已经注册，因此按注册顺序天然不会形成环。callback 会收到归一化 ARMC、
大地纬度、真黄赤交角、ASC 和 MC；只有在填满 12 个有限的热带黄道宫头弧度值后，
才应返回 `true`。
同一 callback 可能被多个线程并发调用，且已注册模型不能注销；其代码必须在进程
剩余生命周期内保持已加载并可安全并发执行。

## 高纬行为

高纬地区的原始地平圈/黄道交点可能落在 ASC 的西侧分支。已支持系统会先采用标准的
对宫分支修正，再生成宫头，行为与常见的 Swiss-compatible Equal、Whole Sign、
Porphyry 一致。这不是 Porphyry fallback。

当 `abs(latitude) >= 90 度 - 当日真黄赤交角` 时，Placidus 和 Koch 无解，
按上面的约定回退 Porphyry。
