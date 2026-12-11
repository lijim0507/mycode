---
name: c-header-gen
description: 根据项目规范生成 C 语言头文件。当用户需要创建新的 C 头文件、参考现有头文件格式生成代码、或需要遵循项目特定风格生成头文件时使用此 skill。
---

# C Header Generator

根据项目规范生成符合格式要求的 C 语言头文件。

## 格式规范

参考模板文件 [assets/header_template.h](assets/header_template.h)，生成的头文件应遵循以下规范：

### 1. 头文件保护宏
- 格式：`#ifndef __{MODULE_NAME}_H`
- 模块名使用大写，单词间用下划线分隔

### 2. 包含顺序
1. 标准库头文件（如 `<stdbool.h>`, `<stdint.h>`）
2. 项目内头文件（如 `"drv_xxx.h"`）

### 3. C++ 兼容保护
```c
#ifdef __cplusplus
extern "C"
{
#endif

// ... 代码内容 ...

#ifdef __cplusplus
}
#endif
```

### 4. 代码风格
- 宏定义：全大写，单词间下划线分隔，可选值字符串用双引号
- 函数声明：返回类型 `int32_t`，成功返回 0，失败返回负数错误码
- 缩进：函数声明缩进 4 个空格
- 布尔类型：使用 `<stdbool.h>` 的 `bool`

### 5. 文件结尾
- 以 `#endif /* __{MODULE_NAME}_H */` 结束

## 使用步骤

1. 读取模板文件 `assets/header_template.h` 了解完整格式
2. 根据用户需求确定：
   - 模块名称（用于生成保护宏和文件名）
   - 需要包含的头文件
   - 需要声明的函数和宏
3. 生成符合规范的头文件内容
4. 使用 WriteFile 工具写入文件
