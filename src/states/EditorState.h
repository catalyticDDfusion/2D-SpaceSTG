#pragma once
#include "IGameState.h"
#include "../editor/EditorSession.h"
#include <functional>

// ============================================================
// EditorState — 编辑器（IGameState 接口壳；舰船 / 模块由 setKind 决定）
// ============================================================
// 全部实现下沉到 ../editor/EditorSession（文档 + 预览 + 两套子编辑器 + 文件 IO）。
// 本类只转发状态机接口；数据/UI 都在 editor/ 侧（EditorSession → {ArmorEditor,
// ModuleEditor, ModFields, ShipFileIO, ModuleDefIO, EditorLayout}，组件不回头 include 本类）。
// ============================================================

class EditorState : public IGameState {
public:
    EditorState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 编辑器种类：Ship = 装甲 + 挂载；Module = 模块定义（由入口页调用）
    void setKind(EditorKind kind) { m_session.setKind(kind); }

    void setOnBack(std::function<void()> cb) { m_session.setOnBack(std::move(cb)); }
    void layoutForWindow(const sf::RenderWindow& window);

private:
    EditorSession m_session;
};
