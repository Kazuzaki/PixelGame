#pragma once

#include "raylib.h"

#include <array>
#include <string>
#include <vector>

namespace pixelgame
{
enum class WorldId
{
    Town,
    Tutorial,
    Ruins,
    Fortress,
    Kingdom,
    Tower
};

enum class TownService
{
    Blacksmith,
    Merchant,
    Reforge,
    Potion,
    Equipment,
    StatTrainer,
    SkillTrainer,
    ClassChange,
    Guide,
    MapBoard
};

struct TownNpc
{
    TownService service;
    const char* name;
    Vector2 position;
    Color color;
};

class Map
{
public:
    Map();

    void Load(WorldId world);
    void LoadBossRoom(WorldId world);
    void LoadTowerFloor(int floor);
    void SetClimate(int season, int weather);
    void Draw(int playerLevel = 1) const;
    [[nodiscard]] bool Collides(Rectangle bounds) const;
    [[nodiscard]] float GetWidth() const;
    [[nodiscard]] float GetHeight() const;
    [[nodiscard]] WorldId GetWorld() const;
    [[nodiscard]] const char* GetName() const;
    [[nodiscard]] const char* GetDescription() const;
    [[nodiscard]] Vector2 GetPlayerSpawn() const;
    [[nodiscard]] std::array<Vector2, 2> GetPortalPositions() const;
    [[nodiscard]] Vector2 GetEliteRoomPosition() const;
    [[nodiscard]] Vector2 GetBossRoomPosition() const;
    [[nodiscard]] Vector2 GetBossRoomExitPosition() const;
    [[nodiscard]] Vector2 GetTowerEntrancePosition() const;
    [[nodiscard]] Vector2 GetTowerLeaderboardPosition() const;
    [[nodiscard]] std::array<Vector2, 5> GetChestPositions() const;
    [[nodiscard]] const std::array<TownNpc, 10>& GetTownNpcs() const;

private:
    void BuildObstacles();
    void DrawClimateOverlay(int width, int height) const;

    static constexpr int kTileSize = 32;
    static constexpr int kTownColumns = 56;
    static constexpr int kTownRows = 36;
    static constexpr int kCombatColumns = 80;
    static constexpr int kCombatRows = 52;

    WorldId world_ = WorldId::Town;
    bool bossRoom_ = false;
    bool towerFloorRoom_ = false;
    int towerFloor_ = 0;
    int season_ = 0;
    int weather_ = 0;
    std::vector<Rectangle> obstacles_;
    Color groundColor_{};
    Color pathColor_{};
    Color detailColor_{};
    const char* name_ = "Town";
    const char* description_ = "A peaceful hub. Talk to the guide or choose an expedition.";

    static const std::array<TownNpc, 10> townNpcs_;
};
} // namespace pixelgame
