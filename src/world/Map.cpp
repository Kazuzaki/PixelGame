#include "world/Map.h"
#include "core/Text.h"

#include <algorithm>
#include <cmath>

namespace pixelgame
{
const std::array<TownNpc, 10> Map::townNpcs_{
    TownNpc{TownService::Blacksmith, "Blacksmith", Vector2{1270.0F, 475.0F}, Color{239, 146, 95, 255}},
    TownNpc{TownService::Merchant, "Merchant", Vector2{1430.0F, 475.0F}, Color{234, 191, 95, 255}},
    TownNpc{TownService::Reforge, "Reforge Keeper", Vector2{1270.0F, 630.0F}, Color{183, 130, 234, 255}},
    TownNpc{TownService::Potion, "Potion Brewer", Vector2{1430.0F, 630.0F}, Color{118, 216, 170, 255}},
    TownNpc{TownService::Equipment, "Equipment Guide", Vector2{1270.0F, 730.0F}, Color{109, 177, 236, 255}},
    TownNpc{TownService::Guide, "Town Guide", Vector2{635.0F, 490.0F}, Color{240, 223, 154, 255}},
    TownNpc{TownService::MapBoard, "Expedition Board", Vector2{810.0F, 490.0F}, Color{220, 224, 210, 255}},
    TownNpc{TownService::StatTrainer, "Stat Trainer", Vector2{1430.0F, 730.0F}, Color{237, 190, 112, 255}},
    TownNpc{TownService::SkillTrainer, "Skill Trainer", Vector2{1515.0F, 555.0F}, Color{151, 191, 246, 255}},
    TownNpc{TownService::ClassChange, "Class Shifter", Vector2{1045.0F, 575.0F}, Color{226, 151, 235, 255}}};

Map::Map()
{
    Load(WorldId::Town);
}

void Map::Load(WorldId world)
{
    world_ = world;
    bossRoom_ = false;
    towerFloorRoom_ = false;
    towerFloor_ = 0;
    switch (world_)
    {
    case WorldId::Town:
        name_ = "Town";
        description_ = "A peaceful hub. Talk to the guide or choose an expedition.";
        groundColor_ = Color{81, 133, 95, 255};
        pathColor_ = Color{192, 167, 122, 255};
        detailColor_ = Color{102, 157, 106, 255};
        break;
    case WorldId::Tutorial:
        name_ = "Training Grounds";
        description_ = "A safe place to learn movement, attacks, dodging, and skills.";
        groundColor_ = Color{82, 125, 99, 255};
        pathColor_ = Color{193, 169, 124, 255};
        detailColor_ = Color{122, 158, 130, 255};
        break;
    case WorldId::Ruins:
        name_ = "Ruins";
        description_ = "Blue and Red Slimes haunt these crumbling halls.";
        groundColor_ = Color{87, 105, 107, 255};
        pathColor_ = Color{156, 142, 112, 255};
        detailColor_ = Color{119, 138, 134, 255};
        break;
    case WorldId::Fortress:
        name_ = "Fortress";
        description_ = "The guard and its wolves hold the northern bridge.";
        groundColor_ = Color{112, 101, 90, 255};
        pathColor_ = Color{176, 148, 111, 255};
        detailColor_ = Color{139, 123, 102, 255};
        break;
    case WorldId::Kingdom:
        name_ = "Kingdom";
        description_ = "Break the royal guard and face the Dark Sovereign.";
        groundColor_ = Color{78, 75, 98, 255};
        pathColor_ = Color{150, 129, 153, 255};
        detailColor_ = Color{101, 98, 127, 255};
        break;
    case WorldId::Tower:
        name_ = "Tower of Trials";
        description_ = "Challenge twenty-five powerful bosses and climb the tower.";
        groundColor_ = Color{77, 73, 94, 255};
        pathColor_ = Color{148, 127, 157, 255};
        detailColor_ = Color{116, 99, 143, 255};
        break;
    }
    BuildObstacles();
}

void Map::LoadBossRoom(WorldId world)
{
    world_ = world;
    bossRoom_ = true;
    towerFloorRoom_ = false;
    towerFloor_ = 0;
    name_ = "Boss Sanctum";
    description_ = "A sealed arena beyond the expedition.";
    groundColor_ = world == WorldId::Ruins
                       ? Color{61, 70, 79, 255}
                   : world == WorldId::Fortress
                       ? Color{76, 65, 56, 255}
                       : Color{56, 49, 73, 255};
    pathColor_ = Color{114, 83, 83, 255};
    detailColor_ = Color{137, 104, 119, 255};
    BuildObstacles();
}

void Map::LoadTowerFloor(int floor)
{
    world_ = WorldId::Tower;
    bossRoom_ = true;
    towerFloorRoom_ = true;
    towerFloor_ = floor;
    name_ = "Tower Floor";
    description_ = "Defeat the floor guardian to continue your ascent.";
    groundColor_ = Color{54, 47, 69, 255};
    pathColor_ = Color{117, 83, 112, 255};
    detailColor_ = Color{165, 111, 169, 255};
    BuildObstacles();
}

void Map::SetClimate(int season, int weather)
{
    season_ = ((season % 4) + 4) % 4;
    weather_ = ((weather % 3) + 3) % 3;
}

void Map::BuildObstacles()
{
    obstacles_.clear();
    if (world_ == WorldId::Tower && !bossRoom_)
    {
        return;
    }
    if (world_ == WorldId::Tutorial && !bossRoom_)
    {
        return;
    }
    if (bossRoom_)
    {
        const float width = GetWidth();
        const float height = GetHeight();
        obstacles_.push_back(Rectangle{0.0F, 0.0F, width, 32.0F});
        obstacles_.push_back(Rectangle{0.0F, 32.0F, 32.0F, height - 64.0F});
        obstacles_.push_back(
            Rectangle{width - 32.0F, 32.0F, 32.0F, height - 64.0F});
        const float exitWidth = 180.0F;
        obstacles_.push_back(
            Rectangle{32.0F, height - 32.0F, (width - exitWidth) / 2.0F - 32.0F, 32.0F});
        obstacles_.push_back(Rectangle{
            (width + exitWidth) / 2.0F, height - 32.0F,
            (width - exitWidth) / 2.0F - 32.0F, 32.0F});
        return;
    }

    if (world_ == WorldId::Ruins)
    {
        obstacles_ = {
            Rectangle{430.0F, 360.0F, 68.0F, 76.0F},
            Rectangle{780.0F, 500.0F, 112.0F, 34.0F},
            Rectangle{1080.0F, 285.0F, 76.0F, 70.0F},
            Rectangle{1480.0F, 420.0F, 76.0F, 70.0F},
            Rectangle{1900.0F, 325.0F, 108.0F, 34.0F},
            Rectangle{575.0F, 1030.0F, 112.0F, 34.0F},
            Rectangle{1010.0F, 1170.0F, 76.0F, 70.0F},
            Rectangle{1370.0F, 930.0F, 108.0F, 34.0F},
            Rectangle{1750.0F, 1090.0F, 68.0F, 76.0F},
            Rectangle{2040.0F, 790.0F, 112.0F, 34.0F}};
        return;
    }
    if (world_ == WorldId::Fortress)
    {
        obstacles_ = {
            Rectangle{410.0F, 365.0F, 132.0F, 42.0F},
            Rectangle{770.0F, 600.0F, 58.0F, 58.0F},
            Rectangle{1110.0F, 350.0F, 132.0F, 42.0F},
            Rectangle{1510.0F, 555.0F, 58.0F, 58.0F},
            Rectangle{1880.0F, 365.0F, 132.0F, 42.0F},
            Rectangle{590.0F, 1090.0F, 58.0F, 58.0F},
            Rectangle{980.0F, 960.0F, 132.0F, 42.0F},
            Rectangle{1400.0F, 1200.0F, 58.0F, 58.0F},
            Rectangle{1760.0F, 960.0F, 132.0F, 42.0F},
            Rectangle{2050.0F, 760.0F, 58.0F, 58.0F}};
        return;
    }
    if (world_ == WorldId::Kingdom)
    {
        obstacles_ = {
            Rectangle{445.0F, 345.0F, 68.0F, 108.0F},
            Rectangle{830.0F, 570.0F, 88.0F, 78.0F},
            Rectangle{1210.0F, 315.0F, 68.0F, 108.0F},
            Rectangle{1600.0F, 540.0F, 88.0F, 78.0F},
            Rectangle{1980.0F, 345.0F, 68.0F, 108.0F},
            Rectangle{555.0F, 1080.0F, 88.0F, 78.0F},
            Rectangle{1000.0F, 950.0F, 68.0F, 108.0F},
            Rectangle{1445.0F, 1190.0F, 88.0F, 78.0F},
            Rectangle{1810.0F, 970.0F, 68.0F, 108.0F}};
        return;
    }

    const int obstacleColumns = world_ == WorldId::Town ? 8 : 12;
    for (int column = 0; column < obstacleColumns; ++column)
    {
        const float x = world_ == WorldId::Town
                            ? 245.0F + static_cast<float>(column) * 171.0F
                            : 280.0F + static_cast<float>(column) *
                                           (GetWidth() - 650.0F) /
                                           static_cast<float>(obstacleColumns - 1);
        if (world_ == WorldId::Town && x > 1000.0F)
        {
            continue;
        }
        obstacles_.push_back(Rectangle{x, 230.0F, 54.0F, 60.0F});
        obstacles_.push_back(Rectangle{
            x + 45.0F,
            world_ == WorldId::Town ? 820.0F : GetHeight() - 190.0F,
            54.0F, 60.0F});
    }

    obstacles_.push_back(Rectangle{500.0F, 490.0F, 90.0F, 58.0F});
    obstacles_.push_back(Rectangle{900.0F, 360.0F, 74.0F, 115.0F});
    if (world_ != WorldId::Town)
    {
        obstacles_.push_back(Rectangle{1470.0F, 700.0F, 100.0F, 74.0F});
    }

    if (world_ == WorldId::Town)
    {
        obstacles_.push_back(Rectangle{1170.0F, 330.0F, 22.0F, 470.0F});
        obstacles_.push_back(Rectangle{1598.0F, 330.0F, 22.0F, 470.0F});
        obstacles_.push_back(Rectangle{1170.0F, 330.0F, 450.0F, 22.0F});
        obstacles_.push_back(Rectangle{1170.0F, 778.0F, 140.0F, 22.0F});
        obstacles_.push_back(Rectangle{1500.0F, 778.0F, 120.0F, 22.0F});
        obstacles_.push_back(Rectangle{490.0F, 340.0F, 400.0F, 100.0F});
    }
}

void Map::Draw(int playerLevel) const
{
    const int columns = bossRoom_ ? 48
                                  : world_ == WorldId::Town ? kTownColumns
                                                           : kCombatColumns;
    const int rows = bossRoom_ ? 30
                               : world_ == WorldId::Town ? kTownRows
                                                        : kCombatRows;
    const int width = static_cast<int>(GetWidth());
    const int height = static_cast<int>(GetHeight());
    const Color topGround = Color{
        static_cast<unsigned char>(std::min(255, groundColor_.r + 24)),
        static_cast<unsigned char>(std::min(255, groundColor_.g + 24)),
        static_cast<unsigned char>(std::min(255, groundColor_.b + 18)),
        255};
    const Color bottomGround = Color{
        static_cast<unsigned char>(std::max(0, groundColor_.r - 18)),
        static_cast<unsigned char>(std::max(0, groundColor_.g - 18)),
        static_cast<unsigned char>(std::max(0, groundColor_.b - 18)),
        255};
    DrawRectangleGradientV(0, 0, width, height, topGround, bottomGround);

    if (bossRoom_)
    {
        DrawClimateOverlay(width, height);
        const Vector2 center{GetWidth() / 2.0F, GetHeight() * 0.46F};
        if (towerFloorRoom_)
        {
            DrawCircleV(center, 300.0F, Color{161, 78, 155, 34});
            DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y),
                            300.0F, Color{225, 135, 222, 155});
            DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y),
                            205.0F, Color{194, 143, 209, 115});
            for (const Rectangle& obstacle : obstacles_)
            {
                DrawRectangleRounded(obstacle, 0.08F, 5, Color{34, 30, 44, 255});
                DrawRectangleRoundedLinesEx(obstacle, 0.08F, 5, 2.0F,
                                            Color{138, 92, 147, 255});
            }
            DrawUiText(TextFormat("TOWER FLOOR %02i", towerFloor_),
                       static_cast<int>(center.x - 119.0F),
                       static_cast<int>(center.y - 325.0F), 22,
                       Color{245, 194, 242, 255});
            const Vector2 exit = GetBossRoomExitPosition();
            DrawCircleV(exit, 48.0F, Color{109, 77, 145, 135});
            DrawCircleLines(static_cast<int>(exit.x), static_cast<int>(exit.y),
                            50.0F, Color{205, 164, 246, 255});
            return;
        }
        DrawCircleV(center, 280.0F, Color{145, 83, 91, 35});
        DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y),
                        280.0F, Color{193, 120, 125, 130});
        DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y),
                        195.0F, Color{174, 132, 116, 100});
        for (const Rectangle& obstacle : obstacles_)
        {
            DrawRectangleRounded(obstacle, 0.08F, 5, Color{34, 32, 41, 255});
            DrawRectangleRoundedLinesEx(obstacle, 0.08F, 5, 2.0F,
                                        Color{130, 91, 99, 255});
        }
        DrawUiText("BOSS SANCTUM", static_cast<int>(center.x - 101.0F),
                 static_cast<int>(center.y - 325.0F), 22,
                 Color{246, 192, 177, 255});
        const Vector2 exit = GetBossRoomExitPosition();
        DrawCircleV(exit, 48.0F, Color{109, 77, 145, 135});
        DrawCircleLines(static_cast<int>(exit.x), static_cast<int>(exit.y),
                        50.0F, Color{205, 164, 246, 255});
        return;
    }

    for (int row = 0; row < rows; ++row)
    {
        for (int column = 0; column < columns; ++column)
        {
            const int x = column * kTileSize;
            const int y = row * kTileSize;
            const bool horizontalRoad = row >= 15 && row <= 18;
            const bool verticalRoad = column >= 24 && column <= 27;

            if (horizontalRoad || verticalRoad)
            {
                const Color variation = (row + column) % 4 == 0
                                            ? Color{pathColor_.r, pathColor_.g, pathColor_.b, 255}
                                            : pathColor_;
                DrawRectangle(x, y, kTileSize, kTileSize, variation);
            }
            else if ((row * 7 + column * 11) % 9 == 0)
            {
                const float offsetX = static_cast<float>(7 + (column % 4) * 5);
                const float offsetY = static_cast<float>(8 + (row % 4) * 5);
                if (world_ == WorldId::Ruins)
                {
                    DrawRectangle(x + static_cast<int>(offsetX), y + static_cast<int>(offsetY),
                                  5, 3, detailColor_);
                }
                else if (world_ != WorldId::Tutorial)
                {
                    DrawCircle(x + static_cast<int>(offsetX), y + static_cast<int>(offsetY),
                               2.0F, detailColor_);
                }
            }

            if (row == 0 || column == 0 || row == rows - 1 || column == columns - 1)
            {
                DrawRectangle(x, y, kTileSize, kTileSize,
                              Color{static_cast<unsigned char>(groundColor_.r / 2),
                                    static_cast<unsigned char>(groundColor_.g / 2),
                                    static_cast<unsigned char>(groundColor_.b / 2),
                                    255});
            }
        }
    }

    DrawClimateOverlay(width, height);

    if (world_ == WorldId::Town)
    {
        DrawRectangleRounded(Rectangle{1140.0F, 295.0F, 490.0F, 570.0F}, 0.06F, 8,
                             Color{107, 90, 76, 255});
        DrawRectangleRoundedLinesEx(Rectangle{1140.0F, 295.0F, 490.0F, 570.0F},
                                    0.06F, 8, 7.0F, Color{211, 176, 125, 255});
        DrawUiText("TOWN MARKET", 1270, 316, 25, Color{253, 227, 169, 255});
        DrawUiText("ENTRANCE", 1360, 803, 12, Color{253, 227, 169, 255});
        DrawRectangleRounded(Rectangle{476.0F, 315.0F, 425.0F, 120.0F}, 0.1F, 8,
                             Color{109, 99, 75, 255});
        DrawRectangleRoundedLinesEx(Rectangle{476.0F, 315.0F, 425.0F, 120.0F},
                                    0.1F, 8, 5.0F, Color{217, 193, 143, 255});
        DrawUiText("TOWN HALL", 621, 353, 24, RAYWHITE);
    }
    else if (world_ == WorldId::Tutorial)
    {
        const Rectangle yard{330.0F, GetHeight() / 2.0F - 185.0F,
                             780.0F, 370.0F};
        DrawRectangleRounded(yard, 0.04F, 7, Color{118, 105, 77, 100});
        DrawRectangleRoundedLinesEx(yard, 0.04F, 7, 5.0F,
                                    Color{229, 203, 145, 220});
        DrawUiText("TRAINING YARD", 588, static_cast<int>(yard.y + 21.0F),
                 22, Color{255, 229, 175, 255});
    }
    else if (world_ == WorldId::Tower)
    {
        const Vector2 entrance = GetTowerEntrancePosition();
        const Vector2 board = GetTowerLeaderboardPosition();
        DrawRectangleRounded(
            Rectangle{entrance.x - 175.0F, entrance.y - 215.0F, 350.0F, 430.0F},
            0.06F, 8, Color{47, 39, 58, 255});
        DrawRectangleRoundedLinesEx(
            Rectangle{entrance.x - 175.0F, entrance.y - 215.0F, 350.0F, 430.0F},
            0.06F, 8, 7.0F, Color{197, 142, 207, 255});
        DrawTriangle(Vector2{entrance.x - 175.0F, entrance.y - 170.0F},
                     Vector2{entrance.x, entrance.y - 300.0F},
                     Vector2{entrance.x + 175.0F, entrance.y - 170.0F},
                     Color{68, 52, 80, 255});
        DrawRectangleRounded(
            Rectangle{entrance.x - 54.0F, entrance.y - 38.0F, 108.0F, 253.0F},
            0.16F, 6, Color{27, 24, 36, 255});
        DrawRectangleRoundedLinesEx(
            Rectangle{entrance.x - 54.0F, entrance.y - 38.0F, 108.0F, 253.0F},
            0.16F, 6, 4.0F, Color{213, 163, 222, 255});
        DrawUiText("TOWER OF TRIALS", static_cast<int>(entrance.x - 105.0F),
                   static_cast<int>(entrance.y - 135.0F), 19,
                   Color{245, 216, 247, 255});
        DrawRectangleRounded(
            Rectangle{board.x - 135.0F, board.y - 85.0F, 270.0F, 185.0F},
            0.08F, 6, Color{75, 56, 42, 255});
        DrawRectangleRoundedLinesEx(
            Rectangle{board.x - 135.0F, board.y - 85.0F, 270.0F, 185.0F},
            0.08F, 6, 4.0F, Color{230, 196, 131, 255});
        DrawUiText("HALL OF CLIMBERS", static_cast<int>(board.x - 91.0F),
                   static_cast<int>(board.y - 75.0F), 15,
                   Color{255, 224, 166, 255});
    }
    else
    {
        const Vector2 elite = GetEliteRoomPosition();
        const Vector2 boss = GetBossRoomPosition();
        DrawRectangleRounded(Rectangle{elite.x - 60.0F, elite.y - 45.0F, 120.0F, 90.0F},
                             0.1F, 5, Color{53, 47, 52, 255});
        DrawRectangleRoundedLinesEx(Rectangle{elite.x - 60.0F, elite.y - 45.0F, 120.0F, 90.0F},
                                    0.1F, 5, 4.0F, Color{218, 142, 87, 255});
        DrawUiText("ELITE", static_cast<int>(elite.x - 22.0F),
                 static_cast<int>(elite.y - 8.0F), 16, Color{250, 196, 136, 255});
        DrawRectangleRounded(Rectangle{boss.x - 68.0F, boss.y - 52.0F, 136.0F, 104.0F},
                             0.1F, 5, Color{49, 42, 58, 255});
        DrawRectangleRoundedLinesEx(Rectangle{boss.x - 68.0F, boss.y - 52.0F, 136.0F, 104.0F},
                                    0.1F, 5, 4.0F, Color{188, 103, 112, 255});
        DrawUiText("BOSS", static_cast<int>(boss.x - 22.0F),
                 static_cast<int>(boss.y - 8.0F), 16, Color{243, 150, 157, 255});
    }

    for (const Rectangle& obstacle : obstacles_)
    {
        if (world_ == WorldId::Town &&
            obstacle.x > 1100.0F && obstacle.x < 1700.0F)
        {
            continue;
        }
        DrawEllipse(static_cast<int>(obstacle.x + obstacle.width / 2.0F),
                    static_cast<int>(obstacle.y + obstacle.height - 2.0F),
                    obstacle.width * 0.6F, 9.0F, Color{0, 0, 0, 60});
        if (world_ == WorldId::Ruins)
        {
            DrawRectangleRounded(
                Rectangle{obstacle.x, obstacle.y, obstacle.width,
                          obstacle.height},
                0.08F, 4, Color{78, 82, 79, 255});
            DrawRectangleRoundedLinesEx(
                Rectangle{obstacle.x + 3.0F, obstacle.y + 3.0F,
                          obstacle.width - 6.0F, obstacle.height - 6.0F},
                0.08F, 4, 2.0F, Color{132, 139, 128, 255});
            DrawLine(static_cast<int>(obstacle.x + obstacle.width * 0.38F),
                     static_cast<int>(obstacle.y + 7.0F),
                     static_cast<int>(obstacle.x + obstacle.width * 0.56F),
                     static_cast<int>(obstacle.y + obstacle.height * 0.48F),
                     Color{48, 53, 53, 255});
            DrawLine(static_cast<int>(obstacle.x + obstacle.width * 0.56F),
                     static_cast<int>(obstacle.y + obstacle.height * 0.48F),
                     static_cast<int>(obstacle.x + obstacle.width * 0.46F),
                     static_cast<int>(obstacle.y + obstacle.height - 5.0F),
                     Color{48, 53, 53, 255});
        }
        else if (world_ == WorldId::Fortress)
        {
            const bool barricade = obstacle.width > obstacle.height;
            DrawRectangleRounded(
                Rectangle{obstacle.x, obstacle.y, obstacle.width,
                          obstacle.height},
                0.04F, 3,
                barricade ? Color{104, 78, 56, 255}
                          : Color{112, 103, 91, 255});
            DrawRectangleRoundedLinesEx(
                Rectangle{obstacle.x + 2.0F, obstacle.y + 2.0F,
                          obstacle.width - 4.0F, obstacle.height - 4.0F},
                0.04F, 3, 2.0F,
                barricade ? Color{174, 135, 89, 255}
                          : Color{157, 145, 127, 255});
            if (barricade)
            {
                DrawLine(static_cast<int>(obstacle.x + 8.0F),
                         static_cast<int>(obstacle.y + obstacle.height * 0.35F),
                         static_cast<int>(obstacle.x + obstacle.width - 8.0F),
                         static_cast<int>(obstacle.y + obstacle.height * 0.35F),
                         Color{63, 49, 39, 255});
                DrawLine(static_cast<int>(obstacle.x + 8.0F),
                         static_cast<int>(obstacle.y + obstacle.height * 0.72F),
                         static_cast<int>(obstacle.x + obstacle.width - 8.0F),
                         static_cast<int>(obstacle.y + obstacle.height * 0.72F),
                         Color{63, 49, 39, 255});
            }
            else
            {
                DrawLine(static_cast<int>(obstacle.x + 7.0F),
                         static_cast<int>(obstacle.y + 7.0F),
                         static_cast<int>(obstacle.x + obstacle.width - 7.0F),
                         static_cast<int>(obstacle.y + obstacle.height - 7.0F),
                         Color{76, 67, 57, 255});
            }
        }
        else if (world_ == WorldId::Kingdom)
        {
            const Vector2 center{obstacle.x + obstacle.width / 2.0F,
                                 obstacle.y + obstacle.height / 2.0F};
            const float radius = std::min(obstacle.width, obstacle.height) * 0.58F;
            DrawPoly(center, 6, radius, 30.0F, Color{72, 66, 91, 255});
            DrawPolyLinesEx(center, 6, radius, 30.0F, 3.0F,
                            Color{157, 137, 184, 255});
            DrawLine(static_cast<int>(center.x),
                     static_cast<int>(obstacle.y + 8.0F),
                     static_cast<int>(center.x),
                     static_cast<int>(obstacle.y + obstacle.height - 8.0F),
                     Color{204, 184, 230, 160});
        }
        else
        {
            DrawRectangleRounded(Rectangle{obstacle.x, obstacle.y,
                                           obstacle.width, obstacle.height},
                                 0.12F, 5, Color{103, 82, 63, 255});
            DrawCircleV(Vector2{obstacle.x + obstacle.width * 0.52F,
                                obstacle.y + obstacle.height * 0.24F},
                        obstacle.width * 0.48F, Color{69, 115, 74, 255});
        }
    }

    if (world_ == WorldId::Town)
    {
        for (const TownNpc& npc : townNpcs_)
        {
            if (npc.service == TownService::ClassChange && playerLevel < 50)
            {
                continue;
            }
            DrawEllipse(static_cast<int>(npc.position.x),
                        static_cast<int>(npc.position.y + 16.0F),
                        16.0F, 6.0F, Color{0, 0, 0, 60});
            DrawCircleV(Vector2{npc.position.x, npc.position.y}, 13.0F, npc.color);
            DrawCircleV(Vector2{npc.position.x, npc.position.y - 8.0F}, 7.0F,
                        Color{244, 210, 166, 255});
            const int textWidth = MeasureUiText(npc.name, 13);
            DrawUiText(npc.name, static_cast<int>(npc.position.x) - textWidth / 2,
                     static_cast<int>(npc.position.y + 19.0F), 13, RAYWHITE);
        }

        const Rectangle portal{725.0F, 100.0F, 160.0F, 74.0F};
        DrawRectangleRounded(portal, 0.28F, 8, Color{69, 87, 137, 255});
        DrawRectangleRoundedLinesEx(portal, 0.28F, 8, 4.0F, Color{151, 183, 231, 255});
        DrawUiText("EXPEDITION", 746, 127, 19, RAYWHITE);
    }
    else
    {
        const auto portals = GetPortalPositions();
        for (std::size_t index = 0; index < portals.size(); ++index)
        {
            const Vector2 position = portals[index];
            const Color glow = index == 0
                                   ? Color{91, 167, 224, 125}
                                   : Color{172, 114, 225, 135};
            const Color stone = index == 0
                                    ? Color{104, 137, 162, 255}
                                    : Color{119, 102, 151, 255};
            DrawCircleV(position, 54.0F, glow);
            DrawCircleLines(static_cast<int>(position.x),
                            static_cast<int>(position.y), 55.0F,
                            Color{211, 221, 245, 245});
            DrawRectangleRounded(
                Rectangle{position.x - 31.0F, position.y - 52.0F,
                          16.0F, 104.0F},
                0.24F, 5, stone);
            DrawRectangleRounded(
                Rectangle{position.x + 15.0F, position.y - 52.0F,
                          16.0F, 104.0F},
                0.24F, 5, stone);
            DrawRectangleRounded(
                Rectangle{position.x - 39.0F, position.y - 61.0F,
                          78.0F, 15.0F},
                0.28F, 5, Color{180, 161, 203, 255});
            DrawUiText(index == 0 ? "TOWN GATE" : "WARP GATE",
                       static_cast<int>(position.x - 39.0F),
                       static_cast<int>(position.y + 67.0F), 12,
                       Color{239, 231, 255, 255});
        }
    }
}

void Map::DrawClimateOverlay(int width, int height) const
{
    const std::array<Color, 4> seasonTints{
        Color{108, 214, 139, 20},
        Color{255, 195, 91, 24},
        Color{201, 143, 80, 23},
        Color{133, 186, 239, 28}};
    DrawRectangle(0, 0, width, height,
                  seasonTints[static_cast<std::size_t>(season_)]);
    if (weather_ == 1)
    {
        const float time = static_cast<float>(GetTime());
        for (int index = 0; index < 150; ++index)
        {
            const int x = static_cast<int>(
                std::fmod(static_cast<float>(index * 193) + time * 155.0F,
                          static_cast<float>(width)));
            const int y = static_cast<int>(
                std::fmod(static_cast<float>(index * 109) + time * 265.0F,
                          static_cast<float>(height)));
            DrawLine(x, y, x - 10, y + 24, Color{170, 203, 231, 82});
        }
    }
    else if (weather_ == 2)
    {
        const float time = static_cast<float>(GetTime());
        for (int index = 0; index < 100; ++index)
        {
            const int x = static_cast<int>(
                std::fmod(static_cast<float>(index * 239) + time * 18.0F,
                          static_cast<float>(width)));
            const int y = static_cast<int>(
                std::fmod(static_cast<float>(index * 127) + time * 38.0F,
                          static_cast<float>(height)));
            DrawCircle(x, y, 2.0F, Color{230, 240, 255, 175});
        }
    }
}

bool Map::Collides(Rectangle bounds) const
{
    const float width = GetWidth();
    const float height = GetHeight();
    if (bounds.x < 32.0F || bounds.y < 32.0F ||
        bounds.x + bounds.width > width - 32.0F ||
        bounds.y + bounds.height > height - 32.0F)
    {
        return true;
    }

    for (const Rectangle& obstacle : obstacles_)
    {
        if (CheckCollisionRecs(bounds, obstacle))
        {
            return true;
        }
    }
    return false;
}

float Map::GetWidth() const
{
    return static_cast<float>(
        (bossRoom_ ? 48
                   : world_ == WorldId::Town ? kTownColumns : kCombatColumns) *
        kTileSize);
}
float Map::GetHeight() const
{
    return static_cast<float>(
        (bossRoom_ ? 30
                   : world_ == WorldId::Town ? kTownRows : kCombatRows) *
        kTileSize);
}
WorldId Map::GetWorld() const { return world_; }
const char* Map::GetName() const { return name_; }
const char* Map::GetDescription() const { return description_; }
Vector2 Map::GetPlayerSpawn() const
{
    return bossRoom_
               ? Vector2{GetWidth() / 2.0F, GetHeight() - 170.0F}
               : Vector2{145.0F, GetHeight() / 2.0F};
}
std::array<Vector2, 2> Map::GetPortalPositions() const
{
    const float y = GetHeight() / 2.0F;
    return {{
        Vector2{100.0F, y},
        Vector2{GetWidth() - 100.0F, y}
    }};
}
Vector2 Map::GetTowerEntrancePosition() const
{
    return Vector2{GetWidth() - 390.0F, GetHeight() * 0.49F};
}
Vector2 Map::GetTowerLeaderboardPosition() const
{
    const Vector2 entrance = GetTowerEntrancePosition();
    return Vector2{entrance.x - 260.0F, entrance.y + 210.0F};
}
Vector2 Map::GetEliteRoomPosition() const
{
    return Vector2{GetWidth() - 460.0F, GetHeight() * 0.72F};
}
Vector2 Map::GetBossRoomPosition() const
{
    if (bossRoom_)
    {
        return Vector2{GetWidth() / 2.0F, GetHeight() * 0.46F};
    }
    return Vector2{GetWidth() - 260.0F, GetHeight() * 0.42F};
}
Vector2 Map::GetBossRoomExitPosition() const
{
    return Vector2{GetWidth() / 2.0F, GetHeight() - 105.0F};
}
std::array<Vector2, 5> Map::GetChestPositions() const
{
    const float width = GetWidth();
    const float height = GetHeight();
    return {{
        Vector2{720.0F, 278.0F},
        Vector2{width * 0.50F, height * 0.20F},
        Vector2{width * 0.78F, height * 0.28F},
        Vector2{width * 0.28F, height * 0.76F},
        Vector2{width * 0.68F, height * 0.78F}
    }};
}
const std::array<TownNpc, 10>& Map::GetTownNpcs() const { return townNpcs_; }
} // namespace pixelgame
