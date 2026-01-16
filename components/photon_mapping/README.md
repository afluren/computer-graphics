# PhotonMapping 组件说明

实现思路（两阶段光子映射，尽量沿用 simple_path_tracing 框架）：
- **几何/采样复用**：直接引用 `simple_path_tracing` 中的 `Ray/Camera/Onb`、采样器、KDTree、交点求解和顶点变换逻辑，减少重复代码。
- **光子发射阶段**：遍历面积光源，均匀采样光源平面上的点和半球方向（基于光源法线），按光源面积与辐射亮度分配功率；使用 KDTree/线性求交找到命中，存入光子图（位置、入射方向、功率），基于漫反射的俄罗斯轮盘决定继续散射。
- **相机阶段**：从相机发射视线，若命中物体则在命中点以固定半径做光子密度估计：`radiance = sum(power * (albedo/π) * cosθ) / (π r^2)`；命中光源直接返回辐射度；未命中返回环境光。结果做 Gamma 校正，多线程分行渲染。
- **加速结构**：三角形通过 KDTree，球/平面走线性；顶点在渲染前统一转换到世界坐标。

架构与文件：
- `CMakeLists.txt`：组件名 `PhotonMapping`，链接 `NRServer`，并将 `../simple_path_tracing/include` 加入头文件搜索路径。
- `src/Adapter.cpp`：渲染器主体（光子发射、KDTree 求交、密度估计、渲染任务）及插件注册入口。

参数/可调项（现为经验值，可按场景调整）：
- `photonsPerLight = max(64, samplesPerPixel * 200)`；半径 `gatherRadius` 依据光源尺寸粗略估计，默认 0.5 起步。
- 最大弹射次数沿用 `renderOption.depth`。

后续可扩展点：
- 为光子图增加专用 KDTree / 哈希网格（当前查询为线性扫描）。
- 支持更多光源类型、体积/镜面材质、双向调度及 MIS。
- 暴露半径、光子数、RR 等参数到 UI。
