# CLAUDE.md

本文件只保留 Claude Code 的入口和 Claude Code 侧的资料索引。**项目通用规则不在本文件重复**
（重复内容会随代码演进再次过期），开始任何任务前先阅读 [AGENTS.md](AGENTS.md)。

## 工作入口

1. 先读 [AGENTS.md](AGENTS.md)，按其中的先读顺序、项目边界、架构底线、构建和文档维护规则
   工作。
2. 需要设计接口或调整模块结构时，读 [MODULE_DESIGN.md](MODULE_DESIGN.md)。
3. 需要新增或修改代码时，读 [CODING_STYLE.md](CODING_STYLE.md)。
4. 当前模块清单、平台 port 和构建入口见 [README.md](README.md)；接入 demo 时读对应
   `demo/*/README.md`。

如果本文件、`docs/agents/` 下的说明与 `AGENTS.md` 冲突，以 `AGENTS.md` 为准，并同步修正
说明。

## Claude Code 侧 agent 资料

- Issue tracker：使用 GitHub Issues，通过 `gh` CLI 操作，见
  [docs/agents/issue-tracker.md](docs/agents/issue-tracker.md)。
- Triage 标签：五个角色使用默认标签名，见
  [docs/agents/triage-labels.md](docs/agents/triage-labels.md)。
- Domain docs：单上下文布局，根目录 `CONTEXT.md` + `docs/adr/`，见
  [docs/agents/domain.md](docs/agents/domain.md)。这些文件不存在时按该说明静默继续，不要
  在当前任务中主动创建。

## 不变的范围

- 工作语言是中文：对话、文档、代码注释均使用中文；代码标识符保持英文 `snake_case`
  （历史 API 保持原样）。
- 不修改 `reference/`、`build/` 和第三方来源的文件，除非用户明确要求。
- 不擅自提交、推送或改写 Git 历史。
