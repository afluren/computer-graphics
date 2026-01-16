# My Ray Cast 简化方案（复用框架）

## 总体思路
- 继续使用现有的 `SceneBuilder → RayCastRenderer → Shader` 这条渲染管线，不改动主流程。
- 新增一个“OBJ→SCN 转换”工具，将 `.obj` 模型预处理成 `.scn` 文件，再交给原有框架渲染。
- 在 `.scn` 中复用已有的材质/模型描述方式，因此渲染阶段无需引入新的数据结构。
- 通过配置文件或命令行参数选择不同的光照模型（Phong / Cook-Torrance）与着色模式（Gouraud / Phong）。
- 保持与 `resource/` 目录下提供的示例场景一致的文件格式，便于直接套用体验。

## 工作拆解
1. **OBJ → SCN 转换器**
   - 放在 `components/my_ray_cast/tools/ObjToScnConverter`（或同级目录）内，复用 `tiny_obj_loader`。
   - 读取 `resource/*.obj`，按对象/材质分组，输出对应的 `.scn` 文件：
     - `Begin Material ... End`：映射 OBJ 的 `material`，补充实验所需的物理参数（锡/铜/碳/铁）。
     - `Begin Model ... End`：将网格拆成多个 `Triangle` 或 `Mesh` 节点，保持与现在的 `Scene` 结构一致。
     - 生成 `Begin Light ... End` 段，可直接使用实验所需的点光源/环境光设置。
   - 支持批量转换：例如 `converter.exe --input resource/dinosaur.obj --output resource/dinosaur.scn --preset copper`。

2. **材质参数预设**
   - 建立一个简单映射（硬编码或 JSON），包含锡、铜、碳、铁的 diffuse / specular / 物理参数。
   - 转换器在写入 `Material` 部分时，根据 `--preset` 选择对应参数；也可允许配置文件提供自定义值。

3. **光照模型与着色模式配置**
   - 在 `components/my_ray_cast/config.json` 中增加：
     ```json
     {
       "scene": "resource/dinosaur.scn",
       "lightingModel": "Phong",   // or "CookTorrance"
       "shadingMode": "Gouraud"    // or "Phong"
     }
     ```
   - `Adapter::render` 读取配置后，仍旧构造 `RayCastRenderer`，只是把选项传进去；现有 shader 创建逻辑中扩展到新模式。

4. **Gouraud / Phong 着色复用**
   - Gouraud：在顶点阶段调用已有的 `Shader::shade`，把结果附着到三角顶点上；在扫描像素时做线性插值。
   - Phong：仍保持逐像素计算，由 `Shader::shade` 接受插值得到的 normal / view / light。
   - 两者的共用代码放在 `RayCastRenderer` 内部，不再另建全新的渲染器。

5. **Cook-Torrance Shader**
   - 基于现有 `Shader` 基类添加 `CookTorrance` 派生类，读取材质中的 `ior` / `absorption` / `roughness` / `albedo`。
   - 只在 `.scn` 中设置这些字段即可，不改动其他模块。

6. **结果对比**
   - 利用现有渲染管线重复运行三次（Gouraud-Phong、Phong-Phong、CookTorrance-Phong），分别输出到不同的 `.scn` / 配置组合。
   - 通过简单脚本把三张结果拼接，或在报告中手动对比即可；若后续需要自动拼接，可在工具阶段完成。

## 转换流程示例
```
# 1. 选择资源目录中的 OBJ
resource/dinosaur.obj

# 2. 执行转换
ObjToScnConverter --input resource/dinosaur.obj --output resource/dinosaur.scn --preset copper

# 3. 更新组件配置
{
  "scene": "resource/dinosaur.scn",
  "lightingModel": "CookTorrance",
  "shadingMode": "Phong"
}

# 4. 启动渲染组件，直接复用原有的 RayCastRenderer。
```

## 测试清单
- 转换后的 `.scn` 能被现有程序正常加载并渲染。
- 四种材质预设分别渲染一次，确认外观变化明显。
- Gouraud 与 Phong 两种模式渲染同一模型时，高光/插值差异符合预期。
- Phong 与 Cook-Torrance 渲染的结果在镜面强度、粗糙度表现上具有对比性。

## 开放问题
- 是否需要支持 `.obj` 中的纹理坐标与贴图？（若实验未要求，可暂忽略）
- 大型 `.obj` 转换后生成 `.scn` 文件体积较大，是否需要拆分多个模型？
- 是否需要在 UI 中添加“一键转换 OBJ”入口，还是命令行/手工即可满足实验？
