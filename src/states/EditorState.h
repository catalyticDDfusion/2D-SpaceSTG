#pragma once
#include "IGameState.h"
#include "../editor/EditorSession.h"
#include <functional>

// ============================================================
// EditorState — 舰船编辑器（IGameState 接口壳）
// ============================================================
// 全部实现下沉到 ../editor/EditorSession（文档 + 预览 + 两套子编辑器 + 文件 IO）。
// 本类只转发状态机接口；数据/UI 都在 editor/ 侧（EditorSession → {ArmorEditor,
// ModuleEditor, ModFields, ShipFileIO, EditorLayout}，组件不回头 include 本类）。
// ============================================================

class EditorState : public IGameState {
public:
    EditorState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    void setOnBack(std::function<void()> cb) { m_session.setOnBack(std::move(cb)); }
    void layoutForWindow(const sf::RenderWindow& window);

private:
    EditorSession m_session;
};
