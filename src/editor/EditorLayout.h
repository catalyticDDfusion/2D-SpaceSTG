#pragma once

// ============================================================
// EditorLayout — 编辑器共享布局常量（单一来源，避免跨组件重复魔数）
// ============================================================
// 跨组件共享的常量集中在这里（inline constexpr → 多 TU 无 ODR 问题）。
// 护甲专属（kL*/kS* 层/段列位）与模块专属（kMod* 导航/行高）留在各自 .cpp
// 匿名命名空间，只把真正被多个组件引用的量上浮到这里。
// ============================================================

inline constexpr const char* kShipDir = "data/ships";   // 舰船配置目录（运行 cwd = build/）
inline constexpr const char* kModuleDir = "data/modules";  // 模块定义目录（与 ModuleDefIO::pathFor 一致）
inline constexpr float kRowH        = 34.f;             // 文件列表行高
inline constexpr float kPreviewLeft = 430.f;            // 预览区左边界（左侧留给左面板）

inline constexpr float kPanelX    = 50.f;
inline constexpr float kPanelW    = kPreviewLeft - kPanelX;   // 左面板宽度（命中/高亮矩形用）
inline constexpr float kEditorTop = 136.f;    // 护甲内容起始 y（标题下方 + 提示行）
inline constexpr float kBoxH      = 30.f;     // 输入框/按钮高度（护甲行 + 模块导航按钮）
inline constexpr float kRowGap    = 5.f;      // 行间距（护甲）
inline constexpr float kWeightH   = 26.f;     // 重量标签行高（护甲）
inline constexpr float kModeTop   = 96.f;     // 模式切换按钮 y（会话布局）
inline constexpr float kCanvasTop = 120.f;    // 预览区可交互上边界（让开顶栏与预览标签）
