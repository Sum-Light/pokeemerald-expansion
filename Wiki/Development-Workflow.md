# Development Workflow

## 开始任务

1. 读取 `.codex/skills/pokeemerald-expansion-multiplatform/SKILL.md`。
2. 只读取与任务相关的 Wiki 页面。
3. 检查 `git status` 和目标文件 diff，保留已有修改。
4. 确认行为归属：游戏核心、host platform、renderer、audio、build graph 或 wrapper。

## 修改原则

- 优先在 `src/platform/` 实现桌面行为。
- 只有调用点确实依赖宿主语义时，才给现有游戏源码增加小范围 `PORTABLE` 分支。
- 不整体复制旧 native 项目的 Makefile、源码或过期数据结构。
- 不用静默 no-op 隐藏硬件依赖；不支持的 transport 应明确返回 unavailable。
- 保持 32 位 ABI、脚本指针标记、目标数据布局和对象原子发布规则。
- 修改 header、生成输入或构建规则时主动清理宿主缓存。

## 完成循环

1. 完成最小且一致的代码修改。
2. 运行能覆盖该修改的最窄 native/Windows 检查。
3. 行为、架构、命令、操作键、限制或验证基线变化时更新 Wiki。
4. 只有可复用工作流或约束变化时更新 Skill/`AGENTS.md`。
5. 检查 `git diff --check` 和本次变更清单。
6. 仅在用户明确要求时 stage、commit 和 push。

## 文档纪律

Wiki 记录长期有效的项目知识，不记录一次性命令输出。以下情况需要更新：

- 新增、删除或迁移宿主模块
- Windows/WSL 命令、依赖或产物变化
- 输入、帧同步、音频、存档或渲染语义变化
- 支持范围或明确限制变化
- 测试入口、对象数量快照或验收条件变化

临时调试日志、机器私有路径之外的瞬时状态和生成文件清单不进入 Wiki。

## Generated inputs

宿主对象依赖部分由现有资源工具生成的 headers、maps、graphics、cries 和
DirectSound bins。Windows 包装器负责检查并补齐这些输入。把该步骤视为 host
dependency preparation；不要额外构建或验收 GBA ROM。

## 提交前检查

- staged set 只包含当前授权范围。
- `git diff --cached --check` 通过。
- Skill 中没有模板占位符，`quick_validate.py` 通过。
- Wiki 内部链接存在。
- 相关宿主测试已经完成，未留下运行中的测试进程。
- 推送分支和远端与用户请求一致。
