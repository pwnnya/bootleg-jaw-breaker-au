# Boot-Leg Jaw Breaker (JBK-1.0) — macOS Logic Pro Audio Unit

基于日本手工精品单块效果器 **Boot-Leg Jaw Breaker (JBK-1.0 / T-TONE-WORKS Ver1.1)** 原版电路原理图、PCB 接线布局图与实物外观深度复刻的吉他失真效果器插件，专为 **macOS Logic Pro** 打造。

---

## 核心特性

### 1. 物理/电路级数字建模（8x Oversampling Virtual Analog）
完整复刻原版 `TL074` 四运放单电源（`+9V` / `VB = +4.5V`）模拟电路拓扑，全链路运行于 **8 倍过采样（8x Oversampling）** 下以消除高频混叠失真：
1. **输入缓冲与双高通耦合级（`TL074-1`）**：
   - `1kΩ` 串联输入电阻 + `0.1μF` 耦合电容 + `470kΩ` 偏置网络（`3.38 Hz` 高通）驱动 JFET 单位增益缓冲器。
   - 级间 `0.039μF` + `10kΩ` 高通耦合网络（`408.1 Hz`），在进入非线性削波前收紧低频，赋予闷音紧凑有力的动态响应。
2. **非对称硅二极管削波级（`TL074-2`）**：
   - 反相端 `1μF` + `5.6kΩ` 对 `VB` 支路（`28.4 Hz`）。
   - 反馈回路包含 **`BREAK`（A1MΩ 对数电位器）** 与 **`1N4002/1N4001` 非对称二极管网络**（正向 2 颗串联、反向 1 颗并联，含 `22.5pF` 结电容），每采样点通过凸区间保护牛顿-拉夫逊（Newton-Raphson）迭代精确求解，产生丰富的偶次与奇次谐波。
3. **后级放大与高频滚降饱和级（`TL074-3`）**：
   - `10kΩ` 串联输入、`10kΩ` 接地配 `220kΩ ∥ 100pF` 反馈网络（`23x / +27.2 dB` 增益，`7.23 kHz` 滚降极点），并精确建模 `TL074` 运放输出级非对称电源轨软饱和与电容防积分饱和恢复特性。
4. **交互式音色轮廓与输出网络（`HEAVY` + `LEVEL`）**：
   - `2.2kΩ` + `10μF` 隔直耦合后接入 **`HEAVY`（B20kΩ 线性电位器）** + `0.01μF` 低通/轮廓网络与 **`LEVEL`（A50kΩ 对数电位器）** + `100Ω` 输出保护电阻，以零延迟拓扑保持变换（TPT）实时求解两级电位器阻抗交互。
5. **工程细节**：
   - 全参数 `juce::SmoothedValue` 逐采样平滑插值（彻底消除拉链噪音）。
   - 高精度 `5 Hz` 直流偏移消除器（DC Blocker）。
   - 延迟对齐的 3PDT 踩钉无爆音旁通切换，双向联动顶部红色 `ON` LED 与 Logic Pro 原生插件旁通按钮。

### 2. 高清矢量 Retina 界面
- 纯 JUCE 矢量绘制（完美支持 macOS Retina 高分屏）：金属质感皇家紫面板、压铸银色倒角外壳、两侧立体 6.35mm 金属插孔。
- 顶部红色发光 `ON` LED、三颗经典七槽黑胶旋钮（`LEVEL`、`HEAVY`、`BREAK`，支持上下拖拽、滚轮微调、`Shift` 精细调节、双击复位及悬浮微弱数值提示）、中下方立体六角螺母金属踩钉开关。
- 原版丝印还原（`OUT ←`、`IN ←`、`Boot-Leg.`、`HAND MADE IN TOKYO, OSAKA`、`Jaw Breaker`、`JBK-1.0`）及左下角嵌入式多色渐变 **Gemini 四芒星** 定制徽标。

### 3. Logic Pro 兼容性与一键安装
- **原生通用二进制（Universal Binary）**：同时原生支持 Apple Silicon（`arm64`）与 Intel（`x86_64`）。
- **声道支持**：完整支持 `Mono -> Mono`、`Mono -> Stereo`、`Stereo -> Stereo`。
- **真·一键 `.pkg` 安装包**：自动安装至 `/Library/Audio/Plug-Ins/Components/`，内置 `postinstall` 自动清除隔离属性并刷新 `AudioComponentRegistrar` 缓存，装完即用。

---

## 本地编译（macOS）

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --target JawBreaker_AU JawBreaker_Standalone --parallel
```
