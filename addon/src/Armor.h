#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <algorithm>
#include <string>
#include <cstdint>

/// @brief 模块定义 —— 一组甲片的逻辑集合，共享销毁状态
struct ModuleDef
{
    std::string name;
    sf::Color   color     = sf::Color::White;
    bool        destroyed = false;
};

/// @brief 单个装甲块 —— 由一个本地坐标线段定义
struct ArmorPlate
{
    sf::Vector2f localA;        // 线段端点 A（本地坐标）
    sf::Vector2f localB;        // 线段端点 B（本地坐标）
    float        hp         = 100.0f;
    float        maxHp      = 100.0f;
    int          armorLevel = 1;      // 护甲等级（越高越难穿透）
    int          moduleId   = -1;     // -1=外壳甲片, >=0=模块 ID

    bool IsDestroyed() const { return hp <= 0.0f; }

    void ApplyDamage(float amount)
    {
        hp = std::max(0.0f, hp - amount);
    }
};

/// @brief 由多块 ArmorPlate 组成的装甲系统（外壳 + 内部模块）
class Armor
{
public:
    // ============================================================
    //  甲片操作
    // ============================================================

    /// 添加外壳甲片
    void AddPlate(const sf::Vector2f& a, const sf::Vector2f& b, int armorLevel = 1)
    {
        ArmorPlate p{a, b};
        p.armorLevel = armorLevel;
        p.moduleId   = -1;
        m_plates.push_back(p);
    }

    /// 从闭合多边形顶点批量添加外壳甲片
    void AddPlates(const std::vector<sf::Vector2f>& vertices, int armorLevel = 1)
    {
        if (vertices.size() < 2) return;
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            size_t j = (i + 1) % vertices.size();
            AddPlate(vertices[i], vertices[j], armorLevel);
        }
    }

    void ClearPlates()
    {
        m_plates.clear();
        m_modules.clear();
    }

    // ============================================================
    //  模块操作
    // ============================================================

    /// 注册一个模块，返回模块 ID
    int AddModule(const std::string& name, sf::Color color)
    {
        m_modules.push_back({name, color, false});
        return static_cast<int>(m_modules.size()) - 1;
    }

    /// 为指定模块添加甲片
    void AddPlateToModule(int moduleId, const sf::Vector2f& a, const sf::Vector2f& b, int armorLevel = 1)
    {
        ArmorPlate p{a, b};
        p.armorLevel = armorLevel;
        p.moduleId   = moduleId;
        m_plates.push_back(p);
    }

    /// 从闭合多边形顶点批量添加模块甲片
    void AddPlatesToModule(int moduleId, const std::vector<sf::Vector2f>& vertices, int armorLevel = 1)
    {
        if (vertices.size() < 2) return;
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            size_t j = (i + 1) % vertices.size();
            AddPlateToModule(moduleId, vertices[i], vertices[j], armorLevel);
        }
    }

    /// 销毁整个模块（其所有甲片 HP 置零）
    void DestroyModule(int moduleId)
    {
        if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size()))
            return;
        m_modules[moduleId].destroyed = true;
        for (auto& p : m_plates)
        {
            if (p.moduleId == moduleId)
                p.hp = 0.0f;
        }
    }

    bool IsModuleDestroyed(int moduleId) const
    {
        if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size()))
            return true;
        return m_modules[moduleId].destroyed;
    }

    const ModuleDef* GetModuleDef(int moduleId) const
    {
        if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size()))
            return nullptr;
        return &m_modules[moduleId];
    }

    int GetModuleCount() const { return static_cast<int>(m_modules.size()); }

    // ============================================================
    //  世界变换
    // ============================================================

    void SetPosition(const sf::Vector2f& pos) { m_position = pos; }
    void SetRotation(float deg)               { m_rotation = deg; }
    void Move(const sf::Vector2f& delta)      { m_position += delta; }

    sf::Vector2f GetPosition() const { return m_position; }
    float        GetRotation() const { return m_rotation; }

    /// 世界 → 本地
    sf::Vector2f WorldToLocal(const sf::Vector2f& world) const
    {
        return getInverseTransform().transformPoint(world);
    }

    /// 本地 → 世界
    sf::Vector2f LocalToWorld(const sf::Vector2f& local) const
    {
        return getTransform().transformPoint(local);
    }

    /// 世界空间 AABB
    sf::FloatRect GetAABB() const;

    // ============================================================
    //  访问器
    // ============================================================

    std::vector<ArmorPlate>&       GetPlates()       { return m_plates; }
    const std::vector<ArmorPlate>& GetPlates() const { return m_plates; }

    /// 重置所有甲片 HP（含模块恢复）
    void ResetHP()
    {
        for (auto& p : m_plates)
            p.hp = p.maxHp;
        for (auto& m : m_modules)
            m.destroyed = false;
    }

    /// 绘制
    void Draw(sf::RenderWindow& window) const;

    /// 根据甲片所属模块返回对应颜色
    sf::Color GetPlateColor(const ArmorPlate& plate) const;

private:
    sf::Transform getTransform() const
    {
        sf::Transform t;
        t.translate(m_position);
        t.rotate(sf::degrees(m_rotation));
        return t;
    }

    sf::Transform getInverseTransform() const
    {
        return getTransform().getInverse();
    }

    std::vector<ArmorPlate> m_plates;
    std::vector<ModuleDef>  m_modules;
    sf::Vector2f            m_position;
    float                   m_rotation = 0.0f;
};
