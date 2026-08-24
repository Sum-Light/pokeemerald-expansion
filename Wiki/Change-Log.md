# Change Log

## 2026-08-24

- 创建桌面宿主项目 Wiki、侧边栏和项目专属 Codex Skill。
- 将默认项目范围明确为 SDL2/Windows 宿主，不再把 GBA 构建作为日常检查或验收项。
- 记录 Windows PowerShell/WSL 增量编译、MinGW i686 产物回传和缓存失效规则。
- 固化当前架构、操作键、验证快照、已实现能力和明确限制。
- 迁移并重命名 3D 地图建筑 renderer，增加 GBA 基础层/3D/BG0+OBJ 覆盖层合成。
- 迁移白金模型同步、校验、场景编译和 `generate_platinum_maps.ps1`。
- 移除按材质拆分树木、植物和地表覆盖的派生模型步骤；模型目录现在只登记
  manifest 已有的 176 个 terrain 和 222 个 building 源 GLB。
- 新增 `generate_platinum_data.ps1`；默认只生成模型和已有场景 runtime，
  `-ExportMaps` 才导出 468 张白金地图。
- 修正 3D 场景地表投影与纵向相机跟随：默认俯仰角下模型落点与 GBA 地图
  保持相同的每格 16 像素坐标和滚动速度，俯仰角不再压缩地表坐标。
- 修正 Windows 直接启动 `build/windows/pokeemerald.exe` 时 3D runtime 资源路径解析失败的问题，并为资源及 GLB 加载失败增加明确诊断。
- 允许 WSL 增量镜像在上一轮 dirty 生成目录已删除时处理 `rsync` code 24，避免 Windows 宿主构建在编译前中断。
