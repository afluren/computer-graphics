# My Ray Cast 工具使用说明

本组件在原有 `RayCastRenderer` 框架基础上新增了一�?OBJ �?SCN 的小工具，便于先�?`.obj` 模型转换成与现有渲染管线兼容�?`.scn` 文件，再交由程序渲染。本说明文档记录了工具的编译方式以及指令参数�?
## 编译

```bash
# 进入构建目录（示例）
cmake -S . -B build
cmake --build build --target ObjToScnConverter
```

生成的可执行文件位于 `build/components/ObjToScnConverter(.exe)`�?
## 指令参数

```bash
ObjToScnConverter --input <path/to/model.obj> --output <path/to/output.scn> [options]
```

可选参数：

- `--preset <name>`：给所有材质套用预设的参数。支�?`tin` / `copper` / `carbon` / `iron`，不指定时沿�?OBJ 自带的漫反射等数据（若无则使用默认灰色）�?- `--split-output <prefix>`：除主输出文件外，再按照 OBJ 中的 shape 逐一生成独立�?`.scn`（命名为 `<prefix>_<shape>.scn`）。主输出始终保留，作为兜底版本�?- `--no-light`：不在生成的 `.scn` 中写入默认点光源（默认会生成一个位�?`(0, 500, 500)` 的白色点光）�?
示例�?
```bash
# �?resource/dinosaur.obj 转换为新的场景文件，并套用铜材质预设
ObjToScnConverter --input ../../resource/dinosaur.obj \
                  --output ../../resource/dinosaur.scn \
                  --preset copper

# 同时导出拆分后的多个 SCN，文件名前缀�?dinosaur_split
ObjToScnConverter --input ../../resource/dinosaur.obj \
                  --output ../../resource/dinosaur.scn \
                  --split-output ../../resource/dinosaur_split
```

生成�?`.scn` 已经包含材质、模型和点光源（若未使用 `--no-light`），可直接在程序中加载�?- Iron (type=2): albedo 0.56 0.57 0.58, roughness 0.55, ior 2.5, absorption 3.10 2.70 2.30
- Carbon (type=2): albedo 0.15 0.15 0.15, roughness 0.60, ior 2.7, absorption 0.0 0.0 0.0
