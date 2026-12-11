#include "core/Game.h"
#include "core/BackendClient.h"
#include "core/Text.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pixelgame
{
namespace
{
constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;
constexpr Color kBackgroundColor{18, 23, 34, 255};
constexpr Color kPanelColor{21, 27, 39, 245};
constexpr Color kGoldColor{255, 211, 119, 255};
constexpr int kInventoryLimit = 24;
constexpr float kPi = 3.14159265358979323846F;

const std::array<const char*, 3> kMapIds{"ruins", "fortress", "kingdom"};
const std::array<const char*, 3> kMapNames{"Ruins", "Fortress", "Kingdom"};
const std::array<const char*, 6> kEquipmentSlots{
    "Weapon", "Helmet", "Armor", "Gloves", "Boots", "Ring"};
const std::array<const char*, 11> kPotionNames{
    "Health Potion", "Stamina Potion", "Attack Potion", "Defense Potion",
    "Speed Potion", "Fire Damage Potion", "Burn Potion", "Poison Potion",
    "Slow Potion", "Weakness Potion", "Defense Break Potion"};

std::array<Rectangle, 6> GetEquipmentSlotBounds(int x, int y)
{
    return {{
        Rectangle{static_cast<float>(x + 35), static_cast<float>(y + 170), 105.0F, 54.0F},
        Rectangle{static_cast<float>(x + 145), static_cast<float>(y + 91), 105.0F, 54.0F},
        Rectangle{static_cast<float>(x + 255), static_cast<float>(y + 170), 105.0F, 54.0F},
        Rectangle{static_cast<float>(x + 35), static_cast<float>(y + 341), 105.0F, 54.0F},
        Rectangle{static_cast<float>(x + 145), static_cast<float>(y + 432), 105.0F, 54.0F},
        Rectangle{static_cast<float>(x + 255), static_cast<float>(y + 341), 105.0F, 54.0F}
    }};
}

Rectangle GetEquipmentPanelSlotBounds(int x, int y, std::size_t index)
{
    return Rectangle{static_cast<float>(x + 30),
                     static_cast<float>(y + 117 + static_cast<int>(index) * 55),
                     354.0F, 50.0F};
}

float Length(Vector2 vector)
{
    return std::sqrt(vector.x * vector.x + vector.y * vector.y);
}

Vector2 Normalize(Vector2 vector)
{
    const float length = Length(vector);
    return length <= 0.001F ? Vector2{0.0F, 0.0F}
                            : Vector2{vector.x / length, vector.y / length};
}

const char* GetClassId(PlayerClass playerClass)
{
    switch (playerClass)
    {
    case PlayerClass::Knight: return "knight";
    case PlayerClass::Lancer: return "lancer";
    case PlayerClass::Tanker: return "tanker";
    }
    return "knight";
}

std::size_t GetClassIndex(PlayerClass playerClass)
{
    switch (playerClass)
    {
    case PlayerClass::Knight: return 0;
    case PlayerClass::Lancer: return 1;
    case PlayerClass::Tanker: return 2;
    }
    return 0;
}

PlayerClass GetClassFromId(const std::string& id)
{
    if (id == "lancer")
    {
        return PlayerClass::Lancer;
    }
    if (id == "tanker")
    {
        return PlayerClass::Tanker;
    }
    return PlayerClass::Knight;
}

WorldId GetWorldFromId(const std::string& id)
{
    if (id == "ruins") return WorldId::Ruins;
    if (id == "fortress") return WorldId::Fortress;
    if (id == "kingdom") return WorldId::Kingdom;
    if (id == "tower") return WorldId::Tower;
    return WorldId::Town;
}

Vector2 Add(Vector2 left, Vector2 right)
{
    return Vector2{left.x + right.x, left.y + right.y};
}

Vector2 Subtract(Vector2 left, Vector2 right)
{
    return Vector2{left.x - right.x, left.y - right.y};
}

std::string Lowercase(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character)
                   { return static_cast<char>(std::tolower(character)); });
    return value;
}

int GetItemStackCount(const nlohmann::json& item)
{
    if (item.contains("count") && item["count"].is_number())
    {
        return std::max(item["count"].get<int>(), 1);
    }
    if (item.contains("amount") && item["amount"].is_number())
    {
        return std::max(item["amount"].get<int>(), 1);
    }
    return 1;
}

int CalculateItemPower(const nlohmann::json& item)
{
    const nlohmann::json stats =
        item.value("stats", nlohmann::json::object());
    const float power =
        stats.value("attack", 0.0F) * 10.0F +
        stats.value("defense", 0.0F) * 8.0F +
        stats.value("health", 0.0F) * 0.2F +
        stats.value("stamina", 0.0F) * 0.1F +
        stats.value("criticalChancePercent", 0.0F) * 12.0F +
        stats.value("fireDamage", 0.0F) * 1.5F +
        stats.value("attackSpeed", 0.0F) * 3.0F +
        stats.value("moveSpeed", 0.0F) * 1.5F;
    return std::max(static_cast<int>(std::round(power)), 0);
}

void DrawGemIcon(int centerX, int centerY)
{
    DrawPoly(Vector2{static_cast<float>(centerX), static_cast<float>(centerY)},
             4, 8.0F, 45.0F, Color{81, 211, 247, 255});
    DrawLine(centerX - 4, centerY - 4, centerX + 4, centerY + 4,
             Color{194, 246, 255, 255});
}

bool IsSupportedPng(const unsigned char* bytes, std::size_t size)
{
    constexpr std::array<unsigned char, 8> signature{
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
    if (bytes == nullptr || size < 24 ||
        !std::equal(signature.begin(), signature.end(), bytes))
    {
        return false;
    }

    const auto readDimension = [bytes](std::size_t offset)
    {
        return (static_cast<std::uint32_t>(bytes[offset]) << 24U) |
               (static_cast<std::uint32_t>(bytes[offset + 1]) << 16U) |
               (static_cast<std::uint32_t>(bytes[offset + 2]) << 8U) |
               static_cast<std::uint32_t>(bytes[offset + 3]);
    };
    const std::uint32_t width = readDimension(16);
    const std::uint32_t height = readDimension(20);
    return width > 0 && height > 0 && width <= 2048 && height <= 2048;
}
} // namespace

Game::Game()
    : random_(std::random_device{}())
{
    LoadBalanceData();
    ApplyClimate(WorldId::Town);
    savePath_ = GetSavePath();
    towerLeaderboardPath_ =
        (std::filesystem::current_path() / "tower_leaderboard.json").string();
    combatPowerLeaderboardPath_ =
        (std::filesystem::current_path() / "combat_power_leaderboard.json").string();
    LoadTowerLeaderboard();
    LoadCombatPowerLeaderboard();
    saveFound_ = std::filesystem::exists(savePath_);

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT |
                   FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI);
    InitWindow(kWindowWidth, kWindowHeight, "Kingdoms of Ember");
    LoadUiFont();
    LoadDownloadedExtensions();
    SetExitKey(KEY_NULL);
    SetTargetFPS(120);
    camera_.rotation = 0.0F;
    camera_.zoom = 1.0F;
    camera_.offset = Vector2{static_cast<float>(GetScreenWidth()) / 2.0F,
                             static_cast<float>(GetScreenHeight()) / 2.0F};
    camera_.target = Vector2{900.0F, 560.0F};
}

Game::~Game()
{
    if (classChosen_)
    {
        try
        {
            SaveGame();
        }
        catch (const std::exception& error)
        {
            std::cerr << "Unable to save game on exit: " << error.what() << '\n';
        }
    }
    if (!authToken_.empty() && remoteSaveDirty_)
    {
        try
        {
            backend::StoreSave(authToken_, save_);
            remoteSaveDirty_ = false;
        }
        catch (const std::exception& error)
        {
            std::cerr << "Unable to sync cloud save on exit: "
                      << error.what() << '\n';
        }
    }
    for (const DownloadedGraphic& graphic : downloadedGraphics_)
    {
        if (graphic.texture.id != 0)
        {
            UnloadTexture(graphic.texture);
        }
    }
    UnloadUiFont();
    CloseWindow();
}

void Game::LoadBalanceData()
{
    const std::filesystem::path relativePath =
        std::filesystem::current_path() / "data" / "game_balance.json";
    std::filesystem::path dataPath = relativePath;
    if (!std::filesystem::exists(dataPath))
    {
#ifdef PIXELGAME_DATA_DIR
        dataPath = std::filesystem::path(PIXELGAME_DATA_DIR) / "game_balance.json";
#endif
    }

    std::ifstream input(dataPath);
    if (!input)
    {
        throw std::runtime_error("Cannot open game balance data: " + dataPath.string());
    }
    input >> balance_;
    ValidateBalanceData(balance_);
}

void Game::MigrateBalanceData(nlohmann::json& data) const
{
    if (!data.is_object() || data.value("formatVersion", 1) >= 3)
    {
        return;
    }

    if (!data.contains("world") || !data["world"].is_object() ||
        !data.contains("combat") || !data["combat"].is_object())
    {
        return;
    }
    data["world"]["normalEnemiesPerCombatMap"] = 30;
    data["combat"]["normalEnemiesPerMap"] = 30;

    for (const char* key : {"enemyPackSizeMin", "enemyPackSizeMax"})
    {
        if (!data["world"].contains(key))
        {
            data["world"][key] = balance_["world"][key];
        }
    }
    for (const char* key : {
             "enemyAttackRanges", "enemyDetectionRanges",
             "enemyLeashDistance", "enemyScoutLeashDistance",
             "packFlankDistance", "packAttackDelaySeconds",
             "packVolleyCooldownSeconds", "packFlankDamageMultiplier"})
    {
        if (!data["combat"].contains(key))
        {
            data["combat"][key] = balance_["combat"][key];
        }
    }
    if (!data.contains("climate"))
    {
        data["climate"] = balance_["climate"];
    }
    data["formatVersion"] = 3;
}

void Game::ValidateBalanceData(const nlohmann::json& data) const
{
    if (!data.is_object() ||
        !data.contains("classes") || !data["classes"].is_object() ||
        !data.contains("world") || !data["world"].is_object() ||
        !data.contains("combat") || !data["combat"].is_object() ||
        !data.contains("loot") || !data["loot"].is_object() ||
        !data.contains("progression") || !data["progression"].is_object() ||
        !data.contains("gemStore") ||
        !data["gemStore"].is_object() ||
        !data["gemStore"].contains("mode") ||
        !data["gemStore"]["mode"].is_string() ||
        !data["gemStore"].contains("packages") ||
        !data["gemStore"]["packages"].is_array() ||
        data["gemStore"]["packages"].empty() ||
        !data["world"].contains("combatMaps") ||
        !data["world"]["combatMaps"].is_array() ||
        data["world"]["combatMaps"].size() != 3 ||
        !data["world"].contains("enemyPackSizeMin") ||
        !data["world"]["enemyPackSizeMin"].is_number_integer() ||
        data["world"]["enemyPackSizeMin"].get<int>() < 5 ||
        !data["world"].contains("enemyPackSizeMax") ||
        !data["world"]["enemyPackSizeMax"].is_number_integer() ||
        data["world"]["enemyPackSizeMax"].get<int>() > 8 ||
        data["world"]["enemyPackSizeMin"].get<int>() >
            data["world"]["enemyPackSizeMax"].get<int>() ||
        !data["world"].contains("tower") ||
        !data["world"]["tower"].is_object() ||
        data["world"]["tower"].value("floorCount", 0) != 25 ||
        !data["world"]["tower"].contains("bosses") ||
        !data["world"]["tower"]["bosses"].is_array() ||
        data["world"]["tower"]["bosses"].size() != 25 ||
        !data["classes"].contains("knight") ||
        !data["classes"].contains("lancer") ||
        !data["classes"].contains("tanker") ||
        !data.contains("climate") || !data["climate"].is_object() ||
        !data["climate"].contains("seasons") ||
        !data["climate"]["seasons"].is_array() ||
        data["climate"]["seasons"].size() != 4 ||
        !data["climate"].contains("weather") ||
        !data["climate"]["weather"].is_array() ||
        data["climate"]["weather"].size() != 3 ||
        !data["combat"].contains("enemyAttackRanges") ||
        !data["combat"]["enemyAttackRanges"].is_object() ||
        !data["combat"].contains("enemyDetectionRanges") ||
        !data["combat"]["enemyDetectionRanges"].is_object())
    {
        throw std::runtime_error("Game balance data is missing required game definitions.");
    }

    std::vector<std::string> towerBossNames;
    for (const nlohmann::json& boss : data["world"]["tower"]["bosses"])
    {
        if (!boss.is_string() || boss.get<std::string>().empty())
        {
            throw std::runtime_error("Tower boss names must be non-empty strings.");
        }
        const std::string name = boss.get<std::string>();
        if (std::find(towerBossNames.begin(), towerBossNames.end(), name) !=
            towerBossNames.end())
        {
            throw std::runtime_error("Tower boss names must be unique.");
        }
        towerBossNames.push_back(name);
    }
    for (const char* multiplier : {
             "healthMultiplierPerFloor", "attackMultiplierPerFloor",
             "defenseMultiplierPerFloor"})
    {
        if (!data["world"]["tower"].contains(multiplier) ||
            !data["world"]["tower"][multiplier].is_number() ||
            data["world"]["tower"][multiplier].get<float>() <= 1.0F)
        {
            throw std::runtime_error(
                "Tower floor multipliers must be numbers greater than 1.");
        }
    }
    if (!data["world"]["tower"].contains("rewardFloors") ||
        data["world"]["tower"]["rewardFloors"] !=
            nlohmann::json::array({5, 10, 15, 20, 25}))
    {
        throw std::runtime_error(
            "Tower reward floors must be 5, 10, 15, 20, and 25.");
    }

    std::vector<std::string> packageIds;
    for (const nlohmann::json& package : data["gemStore"]["packages"])
    {
        if (!package.is_object() ||
            !package.contains("id") || !package["id"].is_string() ||
            !package.contains("gems") || !package["gems"].is_number_integer() ||
            !package.contains("priceVnd") ||
            !package["priceVnd"].is_number_integer())
        {
            throw std::runtime_error("Gem store package is missing a valid id, gems, or priceVnd.");
        }
        const std::string id = package["id"].get<std::string>();
        if (id.empty() ||
            std::find(packageIds.begin(), packageIds.end(), id) != packageIds.end() ||
            package["gems"].get<int>() <= 0 ||
            package["priceVnd"].get<int>() <= 0)
        {
            throw std::runtime_error("Gem store package has a duplicate id or invalid amount.");
        }
        packageIds.push_back(id);
    }
}

void Game::LoadDownloadedExtensions()
{
    const std::filesystem::path directory =
        std::filesystem::current_path() / "extensions";
    if (!std::filesystem::exists(directory))
    {
        return;
    }

    std::vector<std::filesystem::path> paths;
    for (const auto& entry : std::filesystem::directory_iterator(directory))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".png")
        {
            paths.push_back(entry.path());
        }
    }
    std::sort(paths.begin(), paths.end());
    for (const std::filesystem::path& path : paths)
    {
        if (downloadedGraphics_.size() >= 32)
        {
            break;
        }
        const std::uintmax_t size = std::filesystem::file_size(path);
        if (size == 0 || size > 10U * 1024U * 1024U)
        {
            std::cerr << "Skipping oversized or empty graphics extension: "
                      << path.string() << '\n';
            continue;
        }
        std::ifstream input(path, std::ios::binary);
        if (!input)
        {
            std::cerr << "Cannot read graphics extension: " << path.string() << '\n';
            continue;
        }
        const std::string bytes((std::istreambuf_iterator<char>(input)),
                                std::istreambuf_iterator<char>());
        if (!IsSupportedPng(
                reinterpret_cast<const unsigned char*>(bytes.data()),
                bytes.size()))
        {
            std::cerr << "Skipping invalid or oversized graphics extension: "
                      << path.string() << '\n';
            continue;
        }
        Image image = LoadImageFromMemory(
            ".png", reinterpret_cast<const unsigned char*>(bytes.data()),
            static_cast<int>(bytes.size()));
        if (image.data == nullptr || image.width <= 0 || image.height <= 0 ||
            image.width > 2048 || image.height > 2048)
        {
            if (image.data != nullptr)
            {
                UnloadImage(image);
            }
            std::cerr << "Skipping invalid graphics extension: "
                      << path.string() << '\n';
            continue;
        }
        Texture2D texture = LoadTextureFromImage(image);
        UnloadImage(image);
        if (texture.id == 0)
        {
            std::cerr << "Could not load graphics extension: "
                      << path.string() << '\n';
            continue;
        }
        downloadedGraphics_.push_back({path.string(), texture});
    }
    if (!downloadedGraphics_.empty())
    {
        selectedGraphicIndex_ = 0;
        const std::filesystem::path selectionPath =
            directory / "active_graphic.txt";
        std::ifstream selection(selectionPath);
        int savedSelection = -1;
        if (selection >> savedSelection &&
            savedSelection >= 0 &&
            savedSelection < static_cast<int>(downloadedGraphics_.size()))
        {
            selectedGraphicIndex_ = savedSelection;
        }
    }
}

void Game::RefreshBalanceFieldPaths()
{
    balanceFieldPaths_.clear();
    const std::function<void(const nlohmann::json&, const std::string&)> visit =
        [this, &visit](const nlohmann::json& value, const std::string& path)
    {
        if (value.is_object())
        {
            for (auto item = value.begin(); item != value.end(); ++item)
            {
                std::string escaped;
                for (const char character : item.key())
                {
                    if (character == '~')
                    {
                        escaped += "~0";
                    }
                    else if (character == '/')
                    {
                        escaped += "~1";
                    }
                    else
                    {
                        escaped.push_back(character);
                    }
                }
                visit(item.value(), path + "/" + escaped);
            }
        }
        else if (value.is_array())
        {
            for (std::size_t index = 0; index < value.size(); ++index)
            {
                visit(value[index], path + "/" + std::to_string(index));
            }
        }
        else if (value.is_primitive() && !value.is_null())
        {
            balanceFieldPaths_.push_back(path);
        }
    };
    visit(balance_, "");
    balanceFieldSelection_ = std::clamp(
        balanceFieldSelection_, 0,
        std::max(static_cast<int>(balanceFieldPaths_.size()) - 1, 0));
    balanceFieldOffset_ = std::clamp(
        balanceFieldOffset_, 0,
        std::max(static_cast<int>(balanceFieldPaths_.size()) - 12, 0));
}

void Game::SaveAdminBalance()
{
    if (!isAdministrator_ || authToken_.empty())
    {
        throw std::runtime_error(
            "Administrator login is required to save game settings.");
    }
    ValidateBalanceData(balance_);
    backend::StoreGameBalance(authToken_, balance_);
    balanceEditorDirty_ = false;
    ShowMessage("Game balance saved for all accounts.",
                Color{151, 224, 176, 255});
}

void Game::DownloadGraphicsExtension()
{
    if (extensionUrl_.empty())
    {
        ShowMessage("Enter a direct HTTPS URL to a PNG image.",
                    Color{255, 184, 145, 255});
        return;
    }
    if (downloadedGraphics_.size() >= 32)
    {
        ShowMessage("The graphics extension limit is 32 images.",
                    Color{255, 184, 145, 255});
        return;
    }

    const std::vector<unsigned char> bytes = backend::DownloadPng(extensionUrl_);
    if (!IsSupportedPng(bytes.data(), bytes.size()))
    {
        throw std::runtime_error(
            "PNG dimensions must be between 1 and 2048 pixels.");
    }
    Image image = LoadImageFromMemory(
        ".png", bytes.data(), static_cast<int>(bytes.size()));
    if (image.data == nullptr || image.width <= 0 || image.height <= 0 ||
        image.width > 2048 || image.height > 2048)
    {
        if (image.data != nullptr)
        {
            UnloadImage(image);
        }
        throw std::runtime_error(
            "PNG dimensions must be between 1 and 2048 pixels.");
    }
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);
    if (texture.id == 0)
    {
        throw std::runtime_error("Raylib could not load the downloaded PNG.");
    }

    const std::filesystem::path directory =
        std::filesystem::current_path() / "extensions";
    std::filesystem::create_directories(directory);
    std::size_t fileIndex = 0;
    std::filesystem::path destination;
    do
    {
        destination = directory /
                      ("graphic_" + std::to_string(fileIndex++) + ".png");
    } while (std::filesystem::exists(destination));
    std::ofstream output(destination, std::ios::binary);
    if (!output)
    {
        UnloadTexture(texture);
        throw std::runtime_error("Cannot save the downloaded graphics extension.");
    }
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    if (!output)
    {
        output.close();
        std::filesystem::remove(destination);
        UnloadTexture(texture);
        throw std::runtime_error("Failed while saving the downloaded PNG.");
    }
    downloadedGraphics_.push_back({destination.string(), texture});
    selectedGraphicIndex_ = static_cast<int>(downloadedGraphics_.size()) - 1;
    std::ofstream selection(directory / "active_graphic.txt", std::ios::trunc);
    if (!selection)
    {
        throw std::runtime_error("Cannot save the active graphics extension.");
    }
    selection << selectedGraphicIndex_ << '\n';
    if (!selection)
    {
        throw std::runtime_error("Failed while saving the active graphics extension.");
    }
    extensionUrl_.clear();
    ShowMessage("PNG downloaded. Use LEFT/RIGHT to select a character graphic.",
                Color{151, 224, 176, 255});
}

void Game::LoadTowerLeaderboard()
{
    if (!std::filesystem::exists(towerLeaderboardPath_))
    {
        towerLeaderboard_ = nlohmann::json::array();
        return;
    }

    std::ifstream input(towerLeaderboardPath_);
    if (!input)
    {
        throw std::runtime_error(
            "Cannot open tower leaderboard: " + towerLeaderboardPath_);
    }
    input >> towerLeaderboard_;
    if (!towerLeaderboard_.is_array())
    {
        throw std::runtime_error(
            "Tower leaderboard must be a JSON array: " + towerLeaderboardPath_);
    }
    for (const nlohmann::json& record : towerLeaderboard_)
    {
        if (!record.is_object() ||
            !record.contains("username") || !record["username"].is_string() ||
            !record.contains("floor") || !record["floor"].is_number_integer())
        {
            throw std::runtime_error(
                "Tower leaderboard contains an invalid record: " +
                towerLeaderboardPath_);
        }
        const int floor = record["floor"].get<int>();
        if (record["username"].get<std::string>().empty() ||
            floor < 1 ||
            floor > balance_["world"]["tower"].at("floorCount").get<int>())
        {
            throw std::runtime_error(
                "Tower leaderboard contains an out-of-range record: " +
                towerLeaderboardPath_);
        }
    }
}

void Game::LoadCombatPowerLeaderboard()
{
    if (!std::filesystem::exists(combatPowerLeaderboardPath_))
    {
        combatPowerLeaderboard_ = nlohmann::json::array();
        return;
    }

    std::ifstream input(combatPowerLeaderboardPath_);
    if (!input)
    {
        throw std::runtime_error(
            "Cannot open combat power leaderboard: " +
            combatPowerLeaderboardPath_);
    }
    input >> combatPowerLeaderboard_;
    if (!combatPowerLeaderboard_.is_array())
    {
        throw std::runtime_error(
            "Combat power leaderboard must be a JSON array: " +
            combatPowerLeaderboardPath_);
    }
    for (const nlohmann::json& record : combatPowerLeaderboard_)
    {
        if (!record.is_object() ||
            !record.contains("username") || !record["username"].is_string() ||
            !record.contains("combatPower") ||
            !record["combatPower"].is_number_integer() ||
            record["username"].get<std::string>().empty() ||
            record["combatPower"].get<int>() < 0)
        {
            throw std::runtime_error(
                "Combat power leaderboard contains an invalid record: " +
                combatPowerLeaderboardPath_);
        }
    }
}

void Game::Run()
{
    while (!WindowShouldClose())
    {
        const float deltaTime = std::min(GetFrameTime(), 0.05F);
        Update(deltaTime);

        BeginDrawing();
        ClearBackground(kBackgroundColor);
        Draw();
        EndDrawing();
    }
}

void Game::StartNewGame(PlayerClass playerClass)
{
    if (!classChosen_ && saveFound_)
    {
        std::ifstream previousSave(savePath_);
        if (!previousSave)
        {
            throw std::runtime_error("Cannot open save file: " + savePath_);
        }
        nlohmann::json previousData;
        previousSave >> previousData;
        const nlohmann::json wallet =
            previousData.value("wallet", nlohmann::json::object());
        if (wallet.is_object())
        {
            gemBalance_ = std::max(wallet.value("gems", 0), 0);
        }
    }

    selectedClass_ = playerClass;
    const nlohmann::json& classData = balance_["classes"][GetClassId(playerClass)];
    player_.SetClass(playerClass, Vector2{860.0F, 610.0F},
                     classData.at("health").get<int>(),
                     classData.at("stamina").get<int>(),
                     classData.at("attack").get<int>(),
                     classData.at("defense").get<int>(),
                     classData.at("range").get<float>(),
                     classData.at("moveSpeed").get<float>(),
                     classData.at("criticalChancePercent").get<float>(),
                     classData.at("attackCooldown").get<float>(),
                     classData.at("skill").get<std::string>().c_str());
    classChosen_ = true;
    inventory_.clear();
    storage_.clear();
    equipment_.clear();
    quickPotionSlots_ = {};
    gold_ = 150;
    materials_ = 2;
    totalQuestKills_ = 0;
    totalBossesDefeated_ = 0;
    highestTowerFloor_ = 0;
    currentTowerFloor_ = 0;
    upgradeLevel_ = 0;
    permanentAttackBonus_ = 0;
    mapUnlocked_ = {true, false, false};
    bossesCompleted_ = {false, false, false};
    elitesDefeatedProgress_ = {false, false, false};
    for (auto& mapChests : chestClaimed_)
    {
        mapChests.fill(false);
    }
    bossActive_ = false;
    bossDefeated_ = false;
    bossRoomActive_ = false;
    towerRoomActive_ = false;
    bossEntryPending_ = false;
    bossExitPending_ = false;
    bossPillars_.clear();
    enemies_.clear();
    enemyPacks_.clear();
    pendingSummons_.clear();
    eliteAvailable_ = false;
    eliteDefeated_ = false;
    skillCooldowns_ = {};
    specialSkillCooldown_ = 0.0F;
    freeClassChangeUsed_ = false;
    skillPoints_ = 0;
    learnedSkills_ = {};
    skillLevels_ = {};
    learnedSkills_[0][0] = true;
    learnedSkills_[1][0] = true;
    learnedSkills_[2][0] = true;
    skillLevels_[0][0] = 1;
    skillLevels_[1][0] = 1;
    skillLevels_[2][0] = 1;
    currentWorld_ = WorldId::Town;
    map_.Load(currentWorld_);
    ApplyClimate(currentWorld_);
    player_.SetPosition(Vector2{860.0F, 610.0F});
    panel_ = Panel::None;
    screen_ = Screen::Playing;
    messageTimer_ = 0.0F;
    floatingTexts_.clear();
    ApplyEquipmentBonuses();
    SaveGame();
    ShowMessage("Welcome to Town. Ask the guide or visit the expedition board.",
                Color{239, 222, 172, 255});
}

void Game::ContinueGame()
{
    if (!std::filesystem::exists(savePath_))
    {
        saveFound_ = false;
        ShowMessage("No save file found. Choose a class to begin a new journey.",
                    Color{255, 184, 145, 255});
        return;
    }

    std::ifstream input(savePath_);
    if (!input)
    {
        throw std::runtime_error("Cannot open save file: " + savePath_);
    }
    input >> save_;
    if (!save_.is_object() || !save_.contains("class") ||
        !save_.contains("inventory") || !save_.contains("equipment"))
    {
        throw std::runtime_error("Save file is missing required player data: " + savePath_);
    }

    selectedClass_ = GetClassFromId(save_.value("class", std::string("knight")));
    const nlohmann::json& classData = balance_["classes"][GetClassId(selectedClass_)];
    player_.SetClass(selectedClass_, Vector2{860.0F, 610.0F},
                     classData.at("health").get<int>(),
                     classData.at("stamina").get<int>(),
                     classData.at("attack").get<int>(),
                     classData.at("defense").get<int>(),
                     classData.at("range").get<float>(),
                     classData.at("moveSpeed").get<float>(),
                     classData.at("criticalChancePercent").get<float>(),
                     classData.at("attackCooldown").get<float>(),
                     classData.at("skill").get<std::string>().c_str());

    gold_ = save_.value("gold", 0);
    const nlohmann::json wallet =
        save_.value("wallet", nlohmann::json::object());
    gemBalance_ = wallet.is_object()
                      ? std::max(wallet.value("gems", 0), 0)
                      : 0;
    materials_ = save_.value("materials", 0);
    const int maximumWeaponLevel =
        balance_["progression"].value("weaponMaxLevel", 25);
    upgradeLevel_ = std::clamp(save_.value("upgradeLevel", 0),
                               0, maximumWeaponLevel);
    permanentAttackBonus_ = std::clamp(
        save_.value("permanentAttackBonus", 0), 0, upgradeLevel_ * 4);
    totalQuestKills_ = save_.value("questKills", 0);
    totalBossesDefeated_ = save_.value("bossesDefeated", 0);
    highestTowerFloor_ = std::clamp(
        save_.value("highestTowerFloor", 0),
        0, balance_["world"]["tower"].at("floorCount").get<int>());
    inventory_ = save_.value("inventory", std::vector<nlohmann::json>{});
    storage_ = save_.value("storage", std::vector<nlohmann::json>{});
    equipment_ = save_.value("equipment", std::vector<nlohmann::json>{});
    skillPoints_ = std::max(save_.value("skillPoints", 0), 0);
    learnedSkills_ = {};
    skillLevels_ = {};
    const nlohmann::json savedSkills =
        save_.value("learnedSkills", nlohmann::json::object());
    const nlohmann::json savedSkillLevels =
        save_.value("skillLevels", nlohmann::json::object());
    const int maximumSkillLevel =
        balance_["combat"].value("skillMaxLevel", 5);
    const std::array<const char*, 3> skillClassIds{
        "knight", "lancer", "tanker"};
    for (std::size_t classIndex = 0; classIndex < skillClassIds.size(); ++classIndex)
    {
        learnedSkills_[classIndex][0] = true;
        if (savedSkills.contains(skillClassIds[classIndex]) &&
            savedSkills[skillClassIds[classIndex]].is_array())
        {
            for (std::size_t skillIndex = 0;
                 skillIndex < 4 &&
                 skillIndex < savedSkills[skillClassIds[classIndex]].size();
                 ++skillIndex)
            {
                if (savedSkills[skillClassIds[classIndex]][skillIndex].is_boolean())
                {
                    learnedSkills_[classIndex][skillIndex] =
                        savedSkills[skillClassIds[classIndex]][skillIndex].get<bool>();
                }
            }
        }

        const nlohmann::json* classSkillLevels = nullptr;
        if (savedSkillLevels.contains(skillClassIds[classIndex]) &&
            savedSkillLevels[skillClassIds[classIndex]].is_array())
        {
            classSkillLevels = &savedSkillLevels[skillClassIds[classIndex]];
        }
        for (std::size_t skillIndex = 0;
             skillIndex < 4;
             ++skillIndex)
        {
            if (!learnedSkills_[classIndex][skillIndex])
            {
                continue;
            }
            skillLevels_[classIndex][skillIndex] = 1;
            if (classSkillLevels != nullptr &&
                skillIndex < classSkillLevels->size() &&
                (*classSkillLevels)[skillIndex].is_number_integer())
            {
                skillLevels_[classIndex][skillIndex] =
                    std::clamp((*classSkillLevels)[skillIndex].get<int>(),
                               1, maximumSkillLevel);
            }
        }
    }
    quickPotionSlots_.fill(std::string{});
    const nlohmann::json savedPotionSlots =
        save_.value("quickPotionSlots", nlohmann::json::array());
    if (savedPotionSlots.is_array())
    {
        for (std::size_t slot = 0;
             slot < quickPotionSlots_.size() && slot < savedPotionSlots.size();
             ++slot)
        {
            if (savedPotionSlots[slot].is_string())
            {
                quickPotionSlots_[slot] = savedPotionSlots[slot].get<std::string>();
            }
        }
    }

    for (std::size_t index = 0; index < 3; ++index)
    {
        const std::string key = kMapIds[index];
        const nlohmann::json unlocked =
            save_.value("unlockedMaps", nlohmann::json::object());
        const nlohmann::json bosses =
            save_.value("bossProgress", nlohmann::json::object());
        const nlohmann::json eliteProgress =
            save_.value("eliteProgress", nlohmann::json::object());
        const nlohmann::json chests =
            save_.value("openedChests", nlohmann::json::object());
        mapUnlocked_[index] = unlocked.value(key, index == 0);
        bossesCompleted_[index] = bosses.value(key, false);
        elitesDefeatedProgress_[index] = eliteProgress.value(key, false);
        const auto savedChests = chests.find(key);
        if (savedChests != chests.end())
        {
            if (savedChests->is_array())
            {
                for (std::size_t chest = 0;
                     chest < chestClaimed_[index].size() &&
                     chest < savedChests->size();
                     ++chest)
                {
                    chestClaimed_[index][chest] =
                        (*savedChests)[chest].get<bool>();
                }
            }
            else if (savedChests->is_boolean())
            {
                chestClaimed_[index][0] = savedChests->get<bool>();
            }
            else
            {
                throw std::runtime_error(
                    "Invalid chest progress in save file: " + savePath_);
            }
        }
    }

    classChosen_ = true;
    ApplyEquipmentBonuses();
    const std::string savedMap = save_.value("currentMap", std::string("town"));
    seasonIndex_ = ((save_.value("seasonIndex", seasonIndex_) % 4) + 4) % 4;
    weatherIndex_ = ((save_.value("weatherIndex", weatherIndex_) % 3) + 3) % 3;
    currentWorld_ = GetWorldFromId(savedMap);
    map_.Load(currentWorld_);
    ApplyClimate(currentWorld_);

    const nlohmann::json position =
        save_.value("position", nlohmann::json{{"x", 860.0F}, {"y", 610.0F}});
    const int level = save_.value("level", 1);
    const int experience = save_.value("experience", 0);
    const int nextLevel = save_.value("experienceToNextLevel", 90);
    const int health = save_.value("health", player_.GetMaxHealth());
    const float stamina = save_.value("stamina", player_.GetMaxStamina());
    const nlohmann::json statProgress =
        save_.value("statProgress", nlohmann::json::object());
    const std::array<int, 4> statUpgrades{
        statProgress.value("attack", 0),
        statProgress.value("defense", 0),
        statProgress.value("health", 0),
        statProgress.value("stamina", 0)};
    player_.RestoreStatProgress(
        statProgress.value("availablePoints", std::max(level - 1, 0) * 5),
        statUpgrades);
    player_.RestoreProgress(
        level, experience, nextLevel, health, stamina,
        balance_["progression"].value("maxLevel", 50));
    freeClassChangeUsed_ = save_.value("freeClassChangeUsed", false);
    player_.SetPosition(Vector2{position.value("x", 860.0F),
                                position.value("y", 610.0F)});

    screen_ = Screen::Playing;
    panel_ = Panel::None;
    bossActive_ = false;
    bossRoomActive_ = false;
    towerRoomActive_ = false;
    bossEntryPending_ = false;
    bossExitPending_ = false;
    bossPillars_.clear();
    skillCooldowns_ = {};
    if (IsCombatMap())
    {
        PrepareCombatMap();
    }
    UpdateCamera(1.0F);
    UpdateCombatPowerLeaderboard();
    ShowMessage("Journey restored. Your progress is safe.",
                Color{148, 224, 184, 255});
}

void Game::AuthenticateAccount(bool registerAccount)
{
    if (registerAccount && accountPassword_ != accountPasswordConfirm_)
    {
        ShowMessage("Passwords do not match.", Color{255, 184, 145, 255});
        return;
    }

    try
    {
        const nlohmann::json response =
            registerAccount
                ? backend::Register(accountUsername_, accountPassword_)
                : backend::Login(accountUsername_, accountPassword_);
        if (!response.is_object() || !response.contains("token") ||
            !response["token"].is_string() ||
            !response.contains("user") || !response["user"].is_object() ||
            !response["user"].contains("username") ||
            !response["user"]["username"].is_string() ||
            !response["user"].contains("role") ||
            !response["user"]["role"].is_string())
        {
            throw std::runtime_error("Backend returned an incomplete account response.");
        }

        authToken_ = response["token"].get<std::string>();
        activeAccountLabel_ = response["user"]["username"].get<std::string>();
        isAdministrator_ =
            response["user"]["role"].get<std::string>() == "admin";
        if (authToken_.empty() || activeAccountLabel_.empty())
        {
            throw std::runtime_error("Backend returned an invalid account session.");
        }
        remoteSaveDirty_ = false;

        const nlohmann::json remoteBalance =
            backend::LoadGameBalance(authToken_);
        if (!remoteBalance.is_object() ||
            !remoteBalance.contains("gameBalance"))
        {
            throw std::runtime_error(
                "Backend returned an incomplete game balance response.");
        }
        nlohmann::json remoteGameBalance = remoteBalance["gameBalance"];
        MigrateBalanceData(remoteGameBalance);
        ValidateBalanceData(remoteGameBalance);
        balance_ = std::move(remoteGameBalance);
        RefreshBalanceFieldPaths();

        const nlohmann::json remote = backend::LoadSave(authToken_);
        if (!remote.is_object() || !remote.contains("exists") ||
            !remote["exists"].is_boolean() || !remote.contains("saveData"))
        {
            throw std::runtime_error("Backend returned an invalid cloud save response.");
        }

        const auto isUsableSave = [](const nlohmann::json& data)
        {
            return data.is_object() && data.contains("class") &&
                   data.contains("inventory") && data.contains("equipment");
        };
        if (remote["exists"].get<bool>())
        {
            const nlohmann::json remoteSave = remote["saveData"];
            if (!isUsableSave(remoteSave))
            {
                throw std::runtime_error(
                    "The cloud save is incomplete and cannot be loaded.");
            }

            const std::filesystem::path path(savePath_);
            if (!path.parent_path().empty())
            {
                std::filesystem::create_directories(path.parent_path());
            }
            std::ofstream output(path, std::ios::trunc);
            if (!output)
            {
                throw std::runtime_error("Cannot write the downloaded cloud save.");
            }
            output << std::setw(2) << remoteSave << '\n';
            if (!output)
            {
                throw std::runtime_error("Failed while writing the downloaded cloud save.");
            }
            saveFound_ = true;
            ContinueGame();
            titleView_ = TitleView::MainMenu;
        }
        else if (std::filesystem::exists(savePath_))
        {
            std::ifstream input(savePath_);
            if (!input)
            {
                throw std::runtime_error("Cannot open the local save for account sync.");
            }
            nlohmann::json localSave;
            input >> localSave;
            if (!isUsableSave(localSave))
            {
                throw std::runtime_error("The local save is incomplete and cannot be synced.");
            }
            backend::StoreSave(authToken_, localSave);
            saveFound_ = true;
            ContinueGame();
            titleView_ = TitleView::MainMenu;
        }
        else
        {
            saveFound_ = false;
            titleView_ = TitleView::ClassSelect;
            ShowMessage("Account ready. Choose a class to begin.",
                        Color{149, 234, 177, 255});
        }

        accountPassword_.clear();
        accountPasswordConfirm_.clear();
    }
    catch (const std::exception& error)
    {
        authToken_.clear();
        activeAccountLabel_.clear();
        isAdministrator_ = false;
        remoteSaveDirty_ = false;
        ShowMessage(error.what(), Color{255, 184, 145, 255});
    }
}

void Game::SaveGame()
{
    if (!classChosen_)
    {
        return;
    }

    nlohmann::json unlocked;
    nlohmann::json bossProgress;
    nlohmann::json eliteProgress;
    nlohmann::json openedChests;
    for (std::size_t index = 0; index < 3; ++index)
    {
        unlocked[kMapIds[index]] = mapUnlocked_[index];
        bossProgress[kMapIds[index]] = bossesCompleted_[index];
        eliteProgress[kMapIds[index]] = elitesDefeatedProgress_[index];
        openedChests[kMapIds[index]] = chestClaimed_[index];
    }

    const Vector2 position =
        bossRoomActive_
            ? bossRoomReturnPosition_
        : currentWorld_ == WorldId::Tutorial
            ? Vector2{860.0F, 610.0F}
            : player_.GetPosition();
    const nlohmann::json data{
        {"formatVersion", 8},
        {"class", GetClassId(selectedClass_)},
        {"level", player_.GetLevel()},
        {"freeClassChangeUsed", freeClassChangeUsed_},
        {"experience", player_.GetExperience()},
        {"experienceToNextLevel", player_.GetExperienceToNextLevel()},
        {"statProgress",
         {{"availablePoints", player_.GetAvailableStatPoints()},
          {"attack", player_.GetStatUpgrades()[0]},
          {"defense", player_.GetStatUpgrades()[1]},
          {"health", player_.GetStatUpgrades()[2]},
          {"stamina", player_.GetStatUpgrades()[3]}}},
        {"health", player_.GetHealth()},
        {"stamina", player_.GetStamina()},
        {"gold", gold_},
        {"wallet", {{"schemaVersion", 1}, {"gems", gemBalance_}}},
        {"materials", materials_},
        {"upgradeLevel", upgradeLevel_},
        {"permanentAttackBonus", permanentAttackBonus_},
        {"questKills", totalQuestKills_},
        {"bossesDefeated", totalBossesDefeated_},
        {"highestTowerFloor", highestTowerFloor_},
        {"skillPoints", skillPoints_},
        {"learnedSkills",
         {{"knight", learnedSkills_[0]},
          {"lancer", learnedSkills_[1]},
          {"tanker", learnedSkills_[2]}}},
        {"skillLevels",
         {{"knight", skillLevels_[0]},
          {"lancer", skillLevels_[1]},
          {"tanker", skillLevels_[2]}}},
        {"currentMap", GetCurrentMapId()},
        {"seasonIndex", seasonIndex_},
        {"weatherIndex", weatherIndex_},
        {"position", {{"x", position.x}, {"y", position.y}}},
        {"inventory", inventory_},
        {"storage", storage_},
        {"equipment", equipment_},
        {"quickPotionSlots", quickPotionSlots_},
        {"unlockedMaps", unlocked},
        {"bossProgress", bossProgress},
        {"eliteProgress", eliteProgress},
        {"openedChests", openedChests}};

    const std::filesystem::path path(savePath_);
    if (!path.parent_path().empty())
    {
        std::filesystem::create_directories(path.parent_path());
    }
    std::ofstream output(path, std::ios::trunc);
    if (!output)
    {
        throw std::runtime_error("Cannot create save file: " + savePath_);
    }
    output << std::setw(2) << data << '\n';
    if (!output)
    {
        throw std::runtime_error("Failed while writing save file: " + savePath_);
    }
    save_ = data;
    saveFound_ = true;
    UpdateCombatPowerLeaderboard();
    if (!authToken_.empty() && !remoteSaveDirty_)
    {
        remoteSaveDirty_ = true;
        remoteSaveSyncTimer_ = 1.5F;
    }
}

std::string Game::GetSavePath() const
{
    return (std::filesystem::current_path() / "save.json").string();
}

void Game::ApplyEquipmentBonuses()
{
    player_.SetEquipmentBonuses(GetEquipmentBonuses());
}

void Game::EnterMap(WorldId world)
{
    currentWorld_ = world;
    map_.Load(world);
    if (world != WorldId::Town)
    {
        seasonIndex_ = (seasonIndex_ + 1) % 4;
        weatherIndex_ = RandomInt(0, 2);
    }
    ApplyClimate(world);
    bossRoomActive_ = false;
    towerRoomActive_ = false;
    bossEntryPending_ = false;
    bossExitPending_ = false;
    bossPillars_.clear();
    enemies_.clear();
    enemyPacks_.clear();
    pendingSummons_.clear();
    normalEnemiesDefeated_ = 0;
    eliteAvailable_ = false;
    eliteDefeated_ = false;
    bossActive_ = false;
    bossDefeated_ = false;
    skillCooldowns_ = {};
    panel_ = Panel::None;
    player_.RemoveEffect("slow");
    player_.RemoveEffect("weakness");
    player_.RemoveEffect("defense_break");
    player_.RemoveEffect("attack_slow");
    player_.RemoveEffect("vulnerability");
    player_.RemoveEffect("burn");
    player_.RemoveEffect("poison");
    player_.RemoveEffect("iron_guard");

    if (world == WorldId::Town)
    {
        player_.SetPosition(Vector2{860.0F, 610.0F});
    }
    else if (world == WorldId::Tutorial)
    {
        player_.SetPosition(map_.GetPlayerSpawn());
        const float trainingY = map_.GetHeight() / 2.0F;
        for (const float x : {480.0F, 720.0F, 960.0F})
        {
            Enemy dummy;
            dummy.name = "Training Dummy";
            dummy.position = Vector2{x, trainingY};
            dummy.home = dummy.position;
            dummy.health = 120;
            dummy.maxHealth = 120;
            dummy.speed = 0.0F;
            dummy.trainingDummy = true;
            dummy.state = "Ready";
            enemies_.push_back(std::move(dummy));
        }
    }
    else if (world == WorldId::Tower)
    {
        player_.SetPosition(map_.GetPlayerSpawn());
    }
    else
    {
        player_.SetPosition(map_.GetPlayerSpawn());
        PrepareCombatMap();
    }

    UpdateCamera(1.0F);
    SaveGame();
    ShowMessage(world == WorldId::Town
                    ? "Welcome home. The Town is a safe zone."
                : world == WorldId::Tutorial
                    ? "Training grounds ready. Practice safely, then leave through the gate."
                : world == WorldId::Tower
                    ? "Tower of Trials unlocked. Check the Hall of Climbers, then challenge the next floor."
                    : TextFormat("Entering %s | %s, %s. Defeat %i enemies to summon the Elite.",
                                 map_.GetName(),
                                 balance_["climate"]["seasons"]
                                     [static_cast<std::size_t>(seasonIndex_)]
                                         .at("name").get<std::string>().c_str(),
                                 balance_["climate"]["weather"]
                                     [static_cast<std::size_t>(weatherIndex_)]
                                         .at("name").get<std::string>().c_str(),
                                 balance_["world"]["eliteUnlockEnemies"].get<int>()),
                Color{240, 224, 177, 255});
}

void Game::ApplyClimate(WorldId world)
{
    map_.SetClimate(seasonIndex_, weatherIndex_);
    const nlohmann::json& season =
        balance_["climate"]["seasons"][static_cast<std::size_t>(seasonIndex_)];
    const nlohmann::json& weather =
        balance_["climate"]["weather"][static_cast<std::size_t>(weatherIndex_)];
    const bool climateAffectsCombat =
        world != WorldId::Town && world != WorldId::Tutorial;
    player_.SetClimateMultipliers(
        climateAffectsCombat
            ? season.at("playerSpeedMultiplier").get<float>() *
                  weather.at("playerSpeedMultiplier").get<float>()
            : 1.0F,
        climateAffectsCombat
            ? season.at("playerStaminaMultiplier").get<float>() *
                  weather.at("playerStaminaMultiplier").get<float>()
            : 1.0F,
        climateAffectsCombat
            ? season.at("playerAttackMultiplier").get<float>() *
                  weather.at("playerAttackMultiplier").get<float>()
            : 1.0F);
    enemySpeedMultiplier_ =
        season.at("enemySpeedMultiplier").get<float>() *
        weather.at("enemySpeedMultiplier").get<float>();
    enemyAttackMultiplier_ =
        season.at("enemyAttackMultiplier").get<float>() *
        weather.at("enemyAttackMultiplier").get<float>();
    enemyDetectionMultiplier_ =
        weather.at("enemyDetectionMultiplier").get<float>();
}

void Game::PrepareCombatMap()
{
    enemies_.clear();
    enemyPacks_.clear();
    bossActive_ = false;
    const int mapIndex = GetCurrentMapIndex();
    if (mapIndex < 0)
    {
        return;
    }

    normalEnemiesDefeated_ = 0;
    eliteDefeated_ = elitesDefeatedProgress_[static_cast<std::size_t>(mapIndex)];
    eliteAvailable_ = false;
    bossDefeated_ = bossesCompleted_[static_cast<std::size_t>(mapIndex)];
    if (bossDefeated_)
    {
        normalEnemiesDefeated_ =
            balance_["world"]["normalEnemiesPerCombatMap"].get<int>();
        eliteDefeated_ = true;
        return;
    }

    const nlohmann::json& mapData = GetCurrentMapData();
    const auto& enemyPool = mapData.at("enemyPool");
    const nlohmann::json& world = balance_["world"];
    const int enemyCount = world.at("normalEnemiesPerCombatMap").get<int>();
    const int minimumPackSize = world.at("enemyPackSizeMin").get<int>();
    const int maximumPackSize = world.at("enemyPackSizeMax").get<int>();
    const int packCount = (enemyCount + maximumPackSize - 1) / maximumPackSize;
    if (packCount <= 0 || enemyCount < packCount * minimumPackSize)
    {
        throw std::runtime_error(
            "Enemy count cannot be distributed into the configured pack sizes.");
    }

    int enemiesRemaining = enemyCount;
    std::vector<Vector2> packCenters;
    for (int packIndex = 0; packIndex < packCount; ++packIndex)
    {
        const int remainingPacks = packCount - packIndex - 1;
        const int minimumSize = std::max(
            minimumPackSize,
            enemiesRemaining - maximumPackSize * remainingPacks);
        const int maximumSize = std::min(
            maximumPackSize,
            enemiesRemaining - minimumPackSize * remainingPacks);
        const int packSize = RandomInt(minimumSize, maximumSize);
        enemiesRemaining -= packSize;

        Vector2 center{};
        bool foundClearCenter = false;
        for (int attempt = 0; attempt < 48; ++attempt)
        {
            center = Vector2{RandomFloat(180.0F, map_.GetWidth() - 180.0F),
                             RandomFloat(190.0F, map_.GetHeight() - 190.0F)};
            const bool overlapsPack = std::any_of(
                packCenters.begin(), packCenters.end(),
                [&](Vector2 other) { return Length(Subtract(center, other)) < 300.0F; });
            if (!overlapsPack &&
                !map_.Collides(Rectangle{center.x - 58.0F,
                                         center.y - 58.0F, 116.0F, 116.0F}))
            {
                foundClearCenter = true;
                break;
            }
        }
        if (!foundClearCenter)
        {
            for (float y = 160.0F; y < map_.GetHeight() - 160.0F && !foundClearCenter;
                 y += 112.0F)
            {
                for (float x = 170.0F; x < map_.GetWidth() - 170.0F; x += 112.0F)
                {
                    const Vector2 candidate{x, y};
                    const bool overlapsPack = std::any_of(
                        packCenters.begin(), packCenters.end(),
                        [&](Vector2 other)
                        { return Length(Subtract(candidate, other)) < 300.0F; });
                    if (!overlapsPack &&
                        !map_.Collides(Rectangle{x - 58.0F, y - 58.0F,
                                                 116.0F, 116.0F}))
                    {
                        center = candidate;
                        foundClearCenter = true;
                        break;
                    }
                }
            }
        }
        if (!foundClearCenter)
        {
            throw std::runtime_error(
                "Could not find a clear area for an enemy pack.");
        }
        packCenters.push_back(center);

        EnemyPack pack;
        pack.memberCount = packSize;
        const int packId = static_cast<int>(enemyPacks_.size());
        enemyPacks_.push_back(pack);
        std::vector<Vector2> packPositions;
        const std::array<Vector2, 8> fallbackFormation{
            Vector2{-36.0F, -36.0F}, Vector2{0.0F, -36.0F},
            Vector2{36.0F, -36.0F}, Vector2{-36.0F, 0.0F},
            Vector2{36.0F, 0.0F}, Vector2{-36.0F, 36.0F},
            Vector2{0.0F, 36.0F}, Vector2{36.0F, 36.0F}};
        for (int member = 0; member < packSize; ++member)
        {
            Vector2 spawn = center;
            bool foundPosition = false;
            for (int attempt = 0; attempt < 40; ++attempt)
            {
                const float angle = RandomFloat(0.0F, 2.0F * kPi);
                const float radius = RandomFloat(22.0F, 112.0F);
                spawn = Vector2{center.x + std::cos(angle) * radius,
                                center.y + std::sin(angle) * radius};
                const Rectangle bounds{spawn.x - 19.0F, spawn.y - 19.0F,
                                       38.0F, 38.0F};
                const bool overlapsPack = std::any_of(
                    packPositions.begin(), packPositions.end(),
                    [&](Vector2 other)
                    { return Length(Subtract(spawn, other)) < 43.0F; });
                if (!map_.Collides(bounds) && !overlapsPack)
                {
                    foundPosition = true;
                    break;
                }
            }
            if (!foundPosition)
            {
                const Vector2 offset =
                    fallbackFormation[static_cast<std::size_t>(member)];
                spawn = Vector2{center.x + offset.x, center.y + offset.y};
            }
            packPositions.push_back(spawn);
            const std::string& type =
                enemyPool[static_cast<std::size_t>(
                    RandomInt(0, static_cast<int>(enemyPool.size()) - 1))]
                    .get_ref<const std::string&>();
            GenerateEnemy(type, spawn);
            Enemy& enemy = enemies_.back();
            enemy.packId = packId;
            enemy.packMemberIndex = member;
            enemy.leashRange =
                member % 3 == 0
                    ? balance_["combat"].at("enemyScoutLeashDistance").get<float>()
                    : balance_["combat"].at("enemyLeashDistance").get<float>();
        }
    }
}

void Game::GenerateEnemy(const std::string& name, Vector2 spawn, bool elite,
                         bool boss, bool summoned)
{
    const nlohmann::json& mapData = GetCurrentMapData();
    const nlohmann::json& combat = balance_["combat"];
    const float powerMultiplier =
        combat.at("enemyPowerMultiplier").get<float>();
    Enemy enemy{};
    enemy.name = name;
    enemy.position = spawn;
    enemy.home = spawn;
    enemy.elite = elite;
    enemy.boss = boss;
    enemy.summoned = summoned;
    enemy.speed = mapData.at("speed").get<float>();
    enemy.attack = mapData.at("attack").get<int>();
    enemy.defense = mapData.at("defense").get<int>();
    enemy.experienceReward = mapData.at("experience").get<int>();
    enemy.goldReward = mapData.at("gold").get<int>();
    if (!boss)
    {
        enemy.attackRange =
            elite
                ? 104.0F
                : combat["enemyAttackRanges"].value(name, 58.0F);
        enemy.detectRange =
            elite
                ? 720.0F
                : combat["enemyDetectionRanges"].value(name, 430.0F) *
                      enemyDetectionMultiplier_;
        enemy.leashRange =
            combat.value("enemyLeashDistance", 700.0F);
    }

    float healthMultiplier = 1.0F;
    float attackMultiplier = 1.0F;
    float speedMultiplier = 1.0F;
    if (name == "Blue Slime")
    {
        healthMultiplier = 0.9F;
        attackMultiplier = 0.85F;
        speedMultiplier = 0.9F;
    }
    else if (name == "Red Slime")
    {
        healthMultiplier = 1.12F;
        attackMultiplier = 1.13F;
        speedMultiplier = 1.0F;
    }
    else if (name == "Knight")
    {
        healthMultiplier = 1.45F;
        attackMultiplier = 1.18F;
        speedMultiplier = 0.8F;
        enemy.defense += 5;
    }
    else if (name == "Wolf")
    {
        healthMultiplier = 0.86F;
        attackMultiplier = 1.2F;
        speedMultiplier = 1.46F;
        enemy.defense = std::max(enemy.defense - 1, 0);
    }
    else if (name == "Dark Knight")
    {
        healthMultiplier = 1.52F;
        attackMultiplier = 1.38F;
        speedMultiplier = 0.95F;
        enemy.defense += 7;
    }

    if (elite)
    {
        healthMultiplier *= combat.at("eliteHealthMultiplier").get<float>();
        attackMultiplier *= combat.at("eliteAttackMultiplier").get<float>();
        enemy.experienceReward *= 5;
        enemy.goldReward *= 5;
    }
    if (boss)
    {
        healthMultiplier = 1.0F;
        attackMultiplier *= combat.at("bossAttackMultiplier").get<float>();
        speedMultiplier *= combat.at("bossSpeedMultiplier").get<float>();
        enemy.healthBars = balance_["world"]["bossHealthBars"].get<int>();
        enemy.phase = 0;
        enemy.attackPattern = 0;
        enemy.teleportCooldown =
            combat.at("bossTeleportIntervalSeconds").get<float>() * 0.8F;
        enemy.summonCooldown =
            combat.at("bossSummonIntervalSeconds").get<float>() * 0.85F;
        enemy.experienceReward *= 18;
        enemy.goldReward *= 12;
    }

    enemy.maxHealth = boss
                          ? static_cast<int>(
                                static_cast<float>(
                                    combat.at("bossHealthPerBar").get<int>()) *
                                powerMultiplier)
                          : std::max(static_cast<int>(
                                         static_cast<float>(mapData.at("hp").get<int>()) *
                                         healthMultiplier * powerMultiplier),
                                     1);
    enemy.health = enemy.maxHealth;
    enemy.attack = std::max(static_cast<int>(
                                static_cast<float>(enemy.attack) * attackMultiplier),
                            1);
    enemy.attack = std::max(
        static_cast<int>(static_cast<float>(enemy.attack) * powerMultiplier *
                         enemyAttackMultiplier_),
        1);
    enemy.defense = std::max(
        static_cast<int>(static_cast<float>(enemy.defense) * powerMultiplier), 0);
    enemy.speed *= speedMultiplier * enemySpeedMultiplier_;
    enemy.attackCooldown = RandomFloat(0.45F, 1.15F);
    enemies_.push_back(std::move(enemy));
}

bool Game::IsCombatMap() const
{
    return currentWorld_ == WorldId::Ruins ||
           currentWorld_ == WorldId::Fortress ||
           currentWorld_ == WorldId::Kingdom;
}

bool Game::HasDefeatedEliteOnCurrentMap() const
{
    const int index = GetCurrentMapIndex();
    return eliteDefeated_ && index >= 0 &&
           elitesDefeatedProgress_[static_cast<std::size_t>(index)];
}

int Game::GetCurrentMapIndex() const
{
    switch (currentWorld_)
    {
    case WorldId::Ruins: return 0;
    case WorldId::Fortress: return 1;
    case WorldId::Kingdom: return 2;
    case WorldId::Tutorial:
    case WorldId::Town:
    case WorldId::Tower: return -1;
    }
    return -1;
}

const nlohmann::json& Game::GetCurrentMapData() const
{
    if (!IsCombatMap())
    {
        return balance_["world"]["combatMaps"][0];
    }
    return balance_["world"]["combatMaps"][static_cast<std::size_t>(GetCurrentMapIndex())];
}

std::string Game::GetCurrentMapId() const
{
    if (currentWorld_ == WorldId::Tower)
    {
        return "tower";
    }
    if (!IsCombatMap())
    {
        return "town";
    }
    return GetCurrentMapData().at("id").get<std::string>();
}

void Game::Update(float deltaTime)
{
    messageTimer_ = std::max(messageTimer_ - deltaTime, 0.0F);
    for (float& cooldown : skillCooldowns_)
    {
        cooldown = std::max(cooldown - deltaTime, 0.0F);
    }
    specialSkillCooldown_ = std::max(specialSkillCooldown_ - deltaTime, 0.0F);
    phaseTransitionTimer_ = std::max(phaseTransitionTimer_ - deltaTime, 0.0F);
    for (FloatingText& floatingText : floatingTexts_)
    {
        floatingText.position.y -= 27.0F * deltaTime;
        floatingText.remaining -= deltaTime;
    }
    floatingTexts_.erase(
        std::remove_if(floatingTexts_.begin(), floatingTexts_.end(),
                       [](const FloatingText& text) { return text.remaining <= 0.0F; }),
        floatingTexts_.end());
    ProcessRemoteSaveSync(deltaTime);

    if (screen_ == Screen::Title)
    {
        HandleTitleInput();
        return;
    }
    if (screen_ == Screen::GameOver)
    {
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_R))
        {
            screen_ = Screen::Playing;
            EnterMap(WorldId::Town);
            player_.Heal(player_.GetMaxHealth());
            SaveGame();
        }
        return;
    }
    if (screen_ == Screen::Victory)
    {
        if (IsKeyPressed(KEY_ENTER))
        {
            screen_ = Screen::Playing;
            EnterMap(WorldId::Town);
        }
        if (IsKeyPressed(KEY_ESCAPE))
        {
            screen_ = Screen::Title;
        }
        return;
    }

    HandleInput();
    if (panel_ != Panel::None)
    {
        HandlePanelInput();
        return;
    }
    UpdatePlaying(deltaTime);
}

void Game::ProcessRemoteSaveSync(float deltaTime)
{
    if (authToken_.empty() || !remoteSaveDirty_)
    {
        return;
    }

    remoteSaveSyncTimer_ = std::max(remoteSaveSyncTimer_ - deltaTime, 0.0F);
    if (remoteSaveSyncTimer_ > 0.0F)
    {
        return;
    }

    try
    {
        backend::StoreSave(authToken_, save_);
        remoteSaveDirty_ = false;
    }
    catch (const std::exception& error)
    {
        remoteSaveSyncTimer_ = 30.0F;
        ShowMessage(std::string("Cloud save failed: ") + error.what(),
                    Color{255, 184, 145, 255});
    }
}

void Game::HandleTitleInput()
{
    if (titleView_ == TitleView::ClassSelect)
    {
        if (IsKeyPressed(KEY_ESCAPE))
        {
            accountPassword_.clear();
            accountPasswordConfirm_.clear();
            titleView_ = TitleView::MainMenu;
            return;
        }
        if (IsKeyPressed(KEY_ONE))
        {
            StartNewGame(PlayerClass::Knight);
        }
        else if (IsKeyPressed(KEY_TWO))
        {
            StartNewGame(PlayerClass::Lancer);
        }
        else if (IsKeyPressed(KEY_THREE))
        {
            StartNewGame(PlayerClass::Tanker);
        }
        return;
    }

    if (titleView_ == TitleView::Login || titleView_ == TitleView::Register)
    {
        if (IsKeyPressed(KEY_ESCAPE))
        {
            accountPassword_.clear();
            accountPasswordConfirm_.clear();
            titleView_ = TitleView::MainMenu;
            return;
        }

        const int fieldCount = titleView_ == TitleView::Register ? 3 : 2;
        const auto submitForm = [this]()
        {
            if (accountUsername_.empty())
            {
                ShowMessage("Enter a username to continue.",
                            Color{240, 176, 146, 255});
                return;
            }
            AuthenticateAccount(titleView_ == TitleView::Register);
        };
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int formX = GetScreenWidth() / 2 - 235;
            const int formY = 195;
            for (int field = 0; field < fieldCount; ++field)
            {
                const Rectangle fieldBounds{
                    static_cast<float>(formX + 16),
                    static_cast<float>(formY + 99 + field * 62),
                    438.0F, 43.0F};
                if (CheckCollisionPointRec(GetMousePosition(), fieldBounds))
                {
                    accountFieldFocus_ = field;
                    return;
                }
            }
            const int buttonY = formY + (fieldCount == 3 ? 315 : 253);
            const Rectangle submitButton{
                static_cast<float>(formX + 16), static_cast<float>(buttonY),
                210.0F, 46.0F};
            const Rectangle backButton{
                static_cast<float>(formX + 244), static_cast<float>(buttonY),
                210.0F, 46.0F};
            if (CheckCollisionPointRec(GetMousePosition(), submitButton))
            {
                submitForm();
                return;
            }
            if (CheckCollisionPointRec(GetMousePosition(), backButton))
            {
                accountPassword_.clear();
                accountPasswordConfirm_.clear();
                titleView_ = TitleView::MainMenu;
                return;
            }
        }
        if (IsKeyPressed(KEY_ENTER))
        {
            submitForm();
            return;
        }
        while (true)
        {
            const int character = GetCharPressed();
            if (character == 0)
            {
                break;
            }
            if (character < 32 || character > 126)
            {
                continue;
            }
            std::string* field = accountFieldFocus_ == 0
                                     ? &accountUsername_
                                 : accountFieldFocus_ == 1
                                     ? &accountPassword_
                                     : &accountPasswordConfirm_;
            const std::size_t maximumLength =
                accountFieldFocus_ == 0 ? 24U : 128U;
            if (field->size() < maximumLength)
            {
                field->push_back(static_cast<char>(character));
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE))
        {
            std::string* field = accountFieldFocus_ == 0
                                     ? &accountUsername_
                                 : accountFieldFocus_ == 1
                                     ? &accountPassword_
                                     : &accountPasswordConfirm_;
            if (!field->empty())
            {
                field->pop_back();
            }
        }
        if (IsKeyPressed(KEY_TAB))
        {
            accountFieldFocus_ = (accountFieldFocus_ + 1) % fieldCount;
        }
        return;
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        const int menuX = GetScreenWidth() / 2 - 210;
        const int menuY = 280;
        const Vector2 mouse = GetMousePosition();
        if (CheckCollisionPointRec(
                mouse, Rectangle{static_cast<float>(menuX),
                                 static_cast<float>(menuY), 420.0F, 54.0F}))
        {
            titleView_ = TitleView::ClassSelect;
            return;
        }
        if (CheckCollisionPointRec(
                mouse, Rectangle{static_cast<float>(menuX),
                                 static_cast<float>(menuY + 66), 420.0F, 54.0F}))
        {
            if (saveFound_)
            {
                ContinueGame();
            }
            else
            {
                ShowMessage("No saved journey yet. Choose New Game to begin.",
                            Color{240, 213, 161, 255});
            }
            return;
        }
        if (CheckCollisionPointRec(
                mouse, Rectangle{static_cast<float>(menuX),
                                 static_cast<float>(menuY + 132), 205.0F, 48.0F}))
        {
            titleView_ = TitleView::Login;
            accountPassword_.clear();
            accountPasswordConfirm_.clear();
            accountFieldFocus_ = 0;
            return;
        }
        if (CheckCollisionPointRec(
                mouse, Rectangle{static_cast<float>(menuX + 215),
                                 static_cast<float>(menuY + 132), 205.0F, 48.0F}))
        {
            titleView_ = TitleView::Register;
            accountPassword_.clear();
            accountPasswordConfirm_.clear();
            accountFieldFocus_ = 0;
            return;
        }
    }

    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_N))
    {
        titleView_ = TitleView::ClassSelect;
    }
    else if (IsKeyPressed(KEY_C) && saveFound_)
    {
        ContinueGame();
    }
}

void Game::HandleInput()
{
    if (IsKeyPressed(KEY_TAB))
    {
        if (panel_ == Panel::Equipment)
        {
            panel_ = Panel::None;
        }
        else if (panel_ == Panel::None)
        {
            panel_ = Panel::Equipment;
            selectedEquipmentSlot_ = 0;
        }
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE))
    {
        if ((panel_ == Panel::Tower || panel_ == Panel::CombatPower) &&
            leaderboardFromSelector_)
        {
            panel_ = Panel::LeaderboardSelect;
        }
        else
        {
            panel_ = panel_ == Panel::None ? Panel::Pause : Panel::None;
            if (panel_ == Panel::None)
            {
                leaderboardFromSelector_ = false;
            }
        }
        selectedMenuItem_ = 0;
        return;
    }
    if (IsKeyPressed(KEY_F5) || (IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_S)))
    {
        SaveGame();
        ShowMessage("Game saved.", Color{151, 224, 176, 255});
        return;
    }
    if (IsKeyPressed(KEY_F10))
    {
        ToggleFullscreen();
    }
    if (IsKeyPressed(KEY_F11))
    {
        showFps_ = !showFps_;
    }
    const bool clickedLeaderboard =
        panel_ == Panel::None &&
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(
            GetMousePosition(),
            Rectangle{static_cast<float>(GetScreenWidth() - 68), 15.0F,
                      52.0F, 48.0F});
    if (IsKeyPressed(KEY_L) || clickedLeaderboard)
    {
        panel_ = Panel::LeaderboardSelect;
        selectedMenuItem_ = 0;
        leaderboardFromSelector_ = false;
        return;
    }
    if (IsKeyPressed(KEY_O))
    {
        panel_ = Panel::Settings;
        selectedMenuItem_ = 0;
        return;
    }
    if (IsKeyPressed(KEY_I))
    {
        panel_ = Panel::Inventory;
        selectedMenuItem_ = 0;
        return;
    }
    const bool clickedGemHud =
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(
            GetMousePosition(), Rectangle{286.0F, 145.0F, 92.0F, 27.0F});
    if (IsKeyPressed(KEY_G) || clickedGemHud)
    {
        panel_ = Panel::GemShop;
        selectedMenuItem_ = 0;
        return;
    }
    if (IsKeyPressed(KEY_B))
    {
        if (panel_ == Panel::None)
        {
            panel_ = Panel::Storage;
            storagePane_ = 0;
            selectedMenuItem_ = 0;
            storageEquipmentFocus_ = false;
        }
        else if (panel_ == Panel::Storage)
        {
            panel_ = Panel::None;
        }
        return;
    }
    if (IsKeyPressed(KEY_M) && currentWorld_ == WorldId::Town)
    {
        panel_ = Panel::MapSelect;
        selectedMenuItem_ = 0;
        return;
    }
    if (IsKeyPressed(KEY_E) && panel_ == Panel::None)
    {
        HandleInteraction();
        if (panel_ != Panel::None)
        {
            return;
        }
    }

    const std::array<int, 4> allPotionKeys{
        KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR};
    for (std::size_t slot = 0; slot < allPotionKeys.size(); ++slot)
    {
        if (panel_ != Panel::None || !IsKeyPressed(allPotionKeys[slot]))
        {
            continue;
        }
        const std::string& potion = quickPotionSlots_[slot];
        if (potion.empty())
        {
            ShowMessage(TextFormat("Potion slot %i is empty. Assign one in Storage.",
                                   static_cast<int>(slot + 1)),
                        Color{240, 176, 146, 255});
            break;
        }
        const auto item = std::find_if(
            inventory_.begin(), inventory_.end(),
            [&](const nlohmann::json& candidate)
            {
                return candidate.value("type", std::string{}) == "Potion" &&
                       candidate.value("name", std::string{}) == potion;
            });
        if (item == inventory_.end())
        {
            ShowMessage(TextFormat("No %s remains in your inventory.",
                                   potion.c_str()),
                        Color{240, 176, 146, 255});
            break;
        }
        UsePotion(static_cast<std::size_t>(
            std::distance(inventory_.begin(), item)));
        break;
    }

    if ((IsCombatMap() || currentWorld_ == WorldId::Tutorial ||
         (currentWorld_ == WorldId::Tower && towerRoomActive_)) &&
        panel_ == Panel::None)
    {
        const std::array<int, 4> skillKeys{
            KEY_F1, KEY_F2, KEY_F3, KEY_F4};
        for (std::size_t skillIndex = 0;
             skillIndex < skillKeys.size(); ++skillIndex)
        {
            if (IsKeyPressed(skillKeys[skillIndex]))
            {
                HandlePlayerSkill(skillIndex);
                break;
            }
        }
        if (IsKeyPressed(KEY_F6))
        {
            HandleSpecialSkill();
        }
    }
}

void Game::UpdatePlaying(float deltaTime)
{
    const Vector2 mouseWorldPosition = GetScreenToWorld2D(GetMousePosition(), camera_);
    const bool inSafeZone = currentWorld_ == WorldId::Town;
    player_.Update(deltaTime, map_, mouseWorldPosition, panel_ == Panel::None);

    if (!inSafeZone)
    {
        HandlePlayerAttack();
        UpdateEnemies(deltaTime);
        if (!player_.IsAlive())
        {
            ResolveDeath();
            return;
        }
        if (bossEntryPending_ && HasDefeatedEliteOnCurrentMap())
        {
            ActivateBoss();
        }
        else if (bossEntryPending_)
        {
            bossEntryPending_ = false;
        }
        if (bossExitPending_)
        {
            ReturnFromBossRoom();
        }
    }

    UpdateCamera(deltaTime);
}

void Game::HandlePlayerAttack()
{
    if (!player_.DidStartAttack())
    {
        return;
    }

    ++attackToken_;
    isHeavyAttack_ = player_.IsHeavyAttack();
    const nlohmann::json& passive =
        balance_["classes"][GetClassId(player_.GetClass())]["passive"];
    if (player_.GetClass() == PlayerClass::Lancer &&
        RandomFloat(0.0F, 100.0F) < passive.at("chancePercent").get<float>())
    {
        player_.ActivateAttackSpeedBoost(
            passive.at("durationSeconds").get<float>(),
            passive.at("attackSpeedMultiplier").get<float>());
        const Vector2 position = player_.GetPosition();
        floatingTexts_.push_back(FloatingText{
            "2x SPEED!", Vector2{position.x, position.y - 40.0F},
            Color{105, 230, 194, 255}, 1.0F});
    }
    const float rangeBonus = player_.GetClass() == PlayerClass::Lancer ? 12.0F : 0.0F;
    const float widthBonus = player_.GetClass() == PlayerClass::Tanker ? 9.0F : 0.0F;
    const Rectangle hitbox = player_.GetAttackHitbox(rangeBonus, widthBonus);
    const Vector2 attackDirection = player_.GetFacing();
    Enemy* firstTarget = nullptr;
    float firstTargetDistance = std::numeric_limits<float>::max();
    for (Enemy& enemy : enemies_)
    {
        if (!enemy.alive || !enemy.active)
        {
            continue;
        }
        const float size =
            enemy.boss ? 84.0F : enemy.elite ? 55.0F : 38.0F;
        const Rectangle hurtbox{enemy.position.x - size / 2.0F,
                                enemy.position.y - size / 2.0F,
                                size, size};
        if (!CheckCollisionRecs(hitbox, hurtbox))
        {
            continue;
        }
        const Vector2 toEnemy =
            Subtract(enemy.position, player_.GetPosition());
        const float forwardDistance =
            toEnemy.x * attackDirection.x + toEnemy.y * attackDirection.y;
        if (forwardDistance <= 0.0F)
        {
            continue;
        }
        if (forwardDistance < firstTargetDistance)
        {
            firstTargetDistance = forwardDistance;
            firstTarget = &enemy;
        }
    }
    int enemiesHit = 0;

    if (bossRoomActive_)
    {
        const float heavyMultiplier = isHeavyAttack_
                                          ? balance_["combat"]["heavyAttackMultiplier"]
                                                .get<float>()
                                          : 1.0F;
        const int pillarDamage = static_cast<int>(
            static_cast<float>(player_.GetAttack() + permanentAttackBonus_) *
            heavyMultiplier);
        for (BossPillar& pillar : bossPillars_)
        {
            if (pillar.active &&
                CheckCollisionRecs(
                    hitbox, Rectangle{pillar.position.x - 26.0F,
                                      pillar.position.y - 38.0F, 52.0F, 76.0F}))
            {
                DamageBossPillar(pillar, pillarDamage);
                ++enemiesHit;
            }
        }
    }

    for (Enemy& enemy : enemies_)
    {
        if (!enemy.alive || !enemy.active || &enemy != firstTarget ||
            enemy.lastAttackToken == attackToken_)
        {
            continue;
        }

        enemy.lastAttackToken = attackToken_;
        const float heavyMultiplier = isHeavyAttack_
                                          ? balance_["combat"]["heavyAttackMultiplier"]
                                                .get<float>()
                                          : 1.0F;
        int damage = static_cast<int>(
            static_cast<float>(player_.GetAttack() + permanentAttackBonus_) *
            heavyMultiplier);
        const bool classPassiveTriggered =
            player_.GetClass() == PlayerClass::Knight &&
            RandomFloat(0.0F, 100.0F) <
                passive.at("chancePercent").get<float>();
        if (classPassiveTriggered)
        {
            damage = static_cast<int>(
                static_cast<float>(damage) *
                passive.at("damageMultiplier").get<float>());
        }
        if (RandomFloat(0.0F, 100.0F) < player_.GetCriticalChance())
        {
            damage = static_cast<int>(
                static_cast<float>(damage) *
                balance_["combat"]["criticalDamageMultiplier"].get<float>());
            DamageEnemy(enemy, damage, "player_attack", true);
        }
        else
        {
            DamageEnemy(enemy, damage, "player_attack");
        }
        if (classPassiveTriggered)
        {
            floatingTexts_.push_back(FloatingText{
                "DOUBLE STRIKE!", Vector2{enemy.position.x, enemy.position.y - 48.0F},
                Color{255, 218, 117, 255}, 0.8F});
        }
        if (!(enemy.boss && IsBossShielded()) &&
            player_.GetFireDamageBonus() > 0.0F &&
            RandomFloat(0.0F, 100.0F) <
                std::min(player_.GetFireDamageBonus() * 2.0F, 75.0F))
        {
            ApplyEnemyEffect(
                enemy, "burn", 4.0F,
                std::max(player_.GetFireDamageBonus() * 0.2F, 2.0F));
        }

        const Vector2 away = Normalize(Subtract(enemy.position, player_.GetPosition()));
        enemy.position = Add(enemy.position,
                             Vector2{away.x * (isHeavyAttack_ ? 30.0F : 13.0F),
                                     away.y * (isHeavyAttack_ ? 30.0F : 13.0F)});
        ++enemiesHit;
    }

    if (enemiesHit == 0)
    {
        ShowMessage(isHeavyAttack_ ? "Heavy swing missed." : "Attack missed.",
                    Color{198, 207, 224, 255});
    }
}

void Game::HandlePlayerSkill(std::size_t skillIndex)
{
    if (skillIndex >= 4)
    {
        return;
    }
    const std::size_t classIndex = GetClassIndex(player_.GetClass());
    const nlohmann::json& skills =
        balance_["classes"][GetClassId(player_.GetClass())].at("skills");
    if (skillIndex >= skills.size())
    {
        throw std::runtime_error("Class skill data is incomplete.");
    }
    if (!learnedSkills_[classIndex][skillIndex])
    {
        ShowMessage("Skill not learned. Visit the Skill Trainer in Town.",
                    Color{238, 204, 142, 255});
        return;
    }
    if (skillCooldowns_[skillIndex] > 0.0F)
    {
        ShowMessage(TextFormat("Skill recharging: %.1f seconds.",
                               skillCooldowns_[skillIndex]),
                    Color{238, 204, 142, 255});
        return;
    }

    const nlohmann::json& skill = skills[skillIndex];
    const int skillLevel = skillLevels_[classIndex][skillIndex];
    const float skillScale =
        1.0F + static_cast<float>(skillLevel - 1) *
                  balance_["combat"].value("skillPowerPerLevel", 0.12F);
    const int cost = skill.at("staminaCost").get<int>();
    if (player_.GetStamina() < static_cast<float>(cost))
    {
        ShowMessage("Not enough stamina to use this skill.",
                    Color{245, 160, 153, 255});
        return;
    }
    player_.RestoreStamina(-static_cast<float>(cost));
    skillCooldowns_[skillIndex] =
        skill.at("cooldownSeconds").get<float>() / skillScale;

    const std::string id = skill.at("id").get<std::string>();
    const float duration = skill.value("durationSeconds", 5.0F) * skillScale;
    if (id == "battle_cry" || id == "wind_step")
    {
        const float attackBonus =
            skill.value("attackBonus", 0.25F) * skillScale;
        const float speedBonus =
            skill.value("speedBonus", 0.25F) * skillScale;
        player_.ApplyEffect(StatusEffect{
            "attack_up", "ATK UP", duration,
            attackBonus, 1.0F, 1.0F, false, true});
        player_.ApplyEffect(StatusEffect{
            "speed_up", "SPEED UP", duration,
            speedBonus, 1.0F, 1.0F, false, true});
        player_.ActivateAttackSpeedBoost(
            duration, 1.0F + attackBonus);
        ShowMessage(TextFormat("%s!", skill.at("name").get<std::string>().c_str()),
                    Color{168, 226, 185, 255});
        return;
    }
    if (id == "iron_guard" || id == "fortress")
    {
        player_.ApplyEffect(StatusEffect{
            "defense_up", "DEF UP", duration,
            skill.value("defenseBonus", 0.65F) * skillScale,
            1.0F, 1.0F, false, true});
        if (id == "iron_guard")
        {
            player_.ApplyEffect(StatusEffect{
                "iron_guard", "THORNS", duration,
                skill.value("reflectMultiplier", 1.25F) * skillScale,
                1.0F, 1.0F, false, true});
        }
    }

    const bool selfBuff = id == "iron_guard" || id == "fortress";
    const bool roar = id == "challengers_roar";
    const bool attackSkill = !selfBuff && !roar;
    const float range = skill.value("range", 150.0F) * skillScale;
    const float multiplier = skill.value("multiplier", 0.0F) * skillScale;
    const Vector2 facing = player_.GetFacing();
    int hitCount = 0;
    ++attackToken_;
    const bool previousHeavyAttack = isHeavyAttack_;
    isHeavyAttack_ = true;

    if (attackSkill && bossRoomActive_)
    {
        for (BossPillar& pillar : bossPillars_)
        {
            if (!pillar.active)
            {
                continue;
            }
            const Vector2 offset = Subtract(pillar.position, player_.GetPosition());
            const float distance = Length(offset);
            const Vector2 direction = Normalize(offset);
            const bool directional = id == "piercing_thrust" ||
                                     id == "pinning_shot" ||
                                     id == "venom_lance" ||
                                     id == "shield_bash";
            const bool inRange = distance <= range &&
                                 (!directional ||
                                  direction.x * facing.x +
                                          direction.y * facing.y >
                                      0.62F);
            if (inRange)
            {
                DamageBossPillar(
                    pillar, static_cast<int>(
                                static_cast<float>(player_.GetAttack() +
                                                   permanentAttackBonus_) *
                                std::max(multiplier, 1.0F)));
                ++hitCount;
            }
        }
    }

    for (Enemy& enemy : enemies_)
    {
        if (!enemy.alive || !enemy.active)
        {
            continue;
        }
        const Vector2 offset = Subtract(enemy.position, player_.GetPosition());
        const float distance = Length(offset);
        const Vector2 direction = Normalize(offset);
        const bool directional = id == "piercing_thrust" ||
                                 id == "pinning_shot" ||
                                 id == "venom_lance" ||
                                 id == "shield_bash";
        if (distance > range ||
            (directional &&
             direction.x * facing.x + direction.y * facing.y <= 0.62F))
        {
            continue;
        }
        if (enemy.boss && IsBossShielded())
        {
            continue;
        }
        ++hitCount;
        if (attackSkill)
        {
            const int damage = static_cast<int>(
                static_cast<float>(player_.GetAttack() + permanentAttackBonus_) *
                multiplier);
            DamageEnemy(enemy, damage, "class_skill");
        }
        if (id == "whirlwind" || id == "ground_slam" ||
            id == "shield_bash" || id == "pinning_shot")
        {
            ApplyEnemyEffect(enemy, "slow",
                             (id == "pinning_shot" ? 4.0F : 3.0F) * skillScale,
                             (id == "pinning_shot" ? 0.60F : 0.35F) *
                                 skillScale);
        }
        if (id == "whirlwind" || id == "challengers_roar" ||
            id == "venom_lance")
        {
            ApplyEnemyEffect(enemy, "weakness", duration,
                             (id == "venom_lance" ? 0.25F : 0.20F) *
                                 skillScale);
        }
        if (id == "flame_arc" || id == "piercing_thrust")
        {
            ApplyEnemyEffect(enemy, "burn", 5.0F * skillScale,
                             skill.value("burnDamage", 4.0F) * skillScale +
                                 player_.GetFireDamageBonus() * 0.12F);
        }
        if (id == "piercing_thrust")
        {
            ApplyEnemyEffect(enemy, "defense_break", 4.0F * skillScale,
                             0.35F * skillScale);
        }
        if (id == "venom_lance")
        {
            ApplyEnemyEffect(enemy, "poison", 6.0F * skillScale,
                             skill.value("poisonDamage", 4.0F) * skillScale);
        }
    }
    isHeavyAttack_ = previousHeavyAttack;

    if (id == "iron_guard")
    {
        for (Enemy& enemy : enemies_)
        {
            if (enemy.alive && enemy.active &&
                Length(Subtract(enemy.position, player_.GetPosition())) <=
                    115.0F * skillScale)
            {
                ApplyEnemyEffect(enemy, "slow", 2.5F * skillScale,
                                 0.30F * skillScale);
            }
        }
    }

    ShowMessage(hitCount == 0 && attackSkill
                    ? TextFormat("%s! No target in range.",
                                 skill.at("name").get<std::string>().c_str())
                    : TextFormat("%s!", skill.at("name").get<std::string>().c_str()),
                Color{178, 203, 255, 255});
}

void Game::HandleSpecialSkill()
{
    if (player_.GetLevel() < balance_["progression"].value("maxLevel", 50))
    {
        ShowMessage("Reach level 50 to unlock your class's special skill.",
                    Color{240, 176, 146, 255});
        return;
    }
    if (specialSkillCooldown_ > 0.0F)
    {
        ShowMessage(TextFormat("Special skill recharging: %.1f seconds.",
                               specialSkillCooldown_),
                    Color{238, 204, 142, 255});
        return;
    }

    const nlohmann::json& skill =
        balance_["classes"][GetClassId(player_.GetClass())]["specialSkill"];
    const int staminaCost = skill.at("staminaCost").get<int>();
    if (player_.GetStamina() < static_cast<float>(staminaCost))
    {
        ShowMessage("Not enough stamina for your special skill.",
                    Color{245, 160, 153, 255});
        return;
    }

    player_.RestoreStamina(-static_cast<float>(staminaCost));
    specialSkillCooldown_ = skill.at("cooldownSeconds").get<float>();
    const std::string effect = skill.value("effect", std::string{});
    const float effectDuration =
        skill.value("effectDurationSeconds", 0.0F);
    if (player_.GetClass() == PlayerClass::Tanker)
    {
        player_.ApplyEffect(StatusEffect{
            "defense_up", "DEF UP", effectDuration,
            skill.value("defenseBonus", 0.0F),
            1.0F, 1.0F, false, true});
        player_.ApplyEffect(StatusEffect{
            "iron_guard", "THORNS", effectDuration,
            skill.value("reflectMultiplier", 1.0F),
            1.0F, 1.0F, false, true});
    }

    const float range = skill.at("range").get<float>();
    const float multiplier = skill.at("multiplier").get<float>();
    const bool directional = skill.value("directional", false);
    const Vector2 facing = player_.GetFacing();
    int hitCount = 0;
    ++attackToken_;
    const bool previousHeavyAttack = isHeavyAttack_;
    isHeavyAttack_ = true;

    if (bossRoomActive_)
    {
        for (BossPillar& pillar : bossPillars_)
        {
            const Vector2 offset = Subtract(pillar.position, player_.GetPosition());
            const float distance = Length(offset);
            const Vector2 direction = Normalize(offset);
            if (pillar.active && distance <= range &&
                (!directional ||
                 direction.x * facing.x + direction.y * facing.y > 0.62F))
            {
                DamageBossPillar(
                    pillar, static_cast<int>(
                                static_cast<float>(player_.GetAttack() +
                                                   permanentAttackBonus_) *
                                multiplier));
                ++hitCount;
            }
        }
    }

    for (Enemy& enemy : enemies_)
    {
        if (!enemy.alive || !enemy.active)
        {
            continue;
        }
        const Vector2 offset = Subtract(enemy.position, player_.GetPosition());
        const float distance = Length(offset);
        const Vector2 direction = Normalize(offset);
        if (distance > range ||
            (directional &&
             direction.x * facing.x + direction.y * facing.y <= 0.62F) ||
            (enemy.boss && IsBossShielded()))
        {
            continue;
        }

        DamageEnemy(
            enemy, static_cast<int>(
                       static_cast<float>(player_.GetAttack() +
                                          permanentAttackBonus_) *
                       multiplier),
            "class_special");
        if (!effect.empty() && effectDuration > 0.0F)
        {
            ApplyEnemyEffect(enemy, effect, effectDuration,
                             skill.value("effectValue", 0.0F));
        }
        ++hitCount;
    }
    isHeavyAttack_ = previousHeavyAttack;
    const Vector2 position = player_.GetPosition();
    floatingTexts_.push_back(FloatingText{
        skill.at("name").get<std::string>() + "!",
        Vector2{position.x, position.y - 54.0F},
        Color{255, 218, 132, 255}, 1.0F});
    ShowMessage(hitCount == 0
                    ? TextFormat("%s! No target in range.",
                                 skill.at("name").get<std::string>().c_str())
                    : TextFormat("%s unleashed!",
                                 skill.at("name").get<std::string>().c_str()),
                Color{255, 218, 132, 255});
}

void Game::ChangeClass(PlayerClass playerClass, bool useTicket)
{
    if (player_.GetLevel() < balance_["progression"].value("maxLevel", 50))
    {
        ShowMessage("Class change is available at level 50.",
                    Color{240, 176, 146, 255});
        return;
    }
    if (playerClass == selectedClass_)
    {
        ShowMessage("Choose a different class.",
                    Color{238, 204, 142, 255});
        return;
    }

    auto ticket = std::find_if(
        inventory_.begin(), inventory_.end(),
        [](const nlohmann::json& item)
        {
            return item.value("type", std::string{}) == "Service Ticket" &&
                   item.value("name", std::string{}) == "Class Change Ticket";
        });
    if (freeClassChangeUsed_ &&
        (!useTicket || ticket == inventory_.end()))
    {
        ShowMessage("Your free class change is used. Purchase a ticket from the Merchant.",
                    Color{240, 176, 146, 255});
        return;
    }

    const int level = player_.GetLevel();
    const int experience = player_.GetExperience();
    const int experienceToNextLevel = player_.GetExperienceToNextLevel();
    const float healthRatio =
        static_cast<float>(player_.GetHealth()) /
        static_cast<float>(player_.GetMaxHealth());
    const float staminaRatio = player_.GetStamina() / player_.GetMaxStamina();
    const int availableStatPoints = player_.GetAvailableStatPoints();
    const std::array<int, 4> statUpgrades = player_.GetStatUpgrades();
    const Vector2 position = player_.GetPosition();
    const nlohmann::json& classData =
        balance_["classes"][GetClassId(playerClass)];

    player_.SetClass(
        playerClass, position, classData.at("health").get<int>(),
        classData.at("stamina").get<int>(), classData.at("attack").get<int>(),
        classData.at("defense").get<int>(), classData.at("range").get<float>(),
        classData.at("moveSpeed").get<float>(),
        classData.at("criticalChancePercent").get<float>(),
        classData.at("attackCooldown").get<float>(),
        classData.at("skill").get<std::string>().c_str());
    player_.RestoreStatProgress(availableStatPoints, statUpgrades);
    selectedClass_ = playerClass;
    ApplyEquipmentBonuses();
    player_.RestoreProgress(
        level, experience, experienceToNextLevel,
        static_cast<int>(std::round(
            static_cast<float>(player_.GetMaxHealth()) * healthRatio)),
        player_.GetMaxStamina() * staminaRatio,
        balance_["progression"].value("maxLevel", 50));
    if (useTicket)
    {
        const int remaining = GetItemStackCount(*ticket) - 1;
        if (remaining > 0)
        {
            (*ticket)["count"] = remaining;
        }
        else
        {
            inventory_.erase(ticket);
        }
    }
    else
    {
        freeClassChangeUsed_ = true;
    }
    skillCooldowns_ = {};
    specialSkillCooldown_ = 0.0F;
    SaveGame();
    ShowMessage(TextFormat("Class changed to %s. Your level, gear, and progress are preserved.",
                           player_.GetClassName()),
                Color{187, 207, 255, 255});
}

void Game::LearnSkill(std::size_t skillIndex)
{
    if (skillIndex >= 4)
    {
        return;
    }
    const std::size_t classIndex = GetClassIndex(player_.GetClass());
    const nlohmann::json& skills =
        balance_["classes"][GetClassId(player_.GetClass())].at("skills");
    if (skillIndex >= skills.size())
    {
        throw std::runtime_error("Class skill data is incomplete.");
    }
    if (learnedSkills_[classIndex][skillIndex])
    {
        ShowMessage("This skill is already learned.",
                    Color{238, 204, 142, 255});
        return;
    }
    const int cost = skills[skillIndex].at("pointCost").get<int>();
    if (skillPoints_ < cost)
    {
        ShowMessage(TextFormat("You need %i skill point(s) to learn this skill.",
                               cost),
                    Color{245, 160, 153, 255});
        return;
    }
    skillPoints_ -= cost;
    learnedSkills_[classIndex][skillIndex] = true;
    skillLevels_[classIndex][skillIndex] = 1;
    SaveGame();
    ShowMessage(TextFormat("%s learned!",
                           skills[skillIndex].at("name").get<std::string>().c_str()),
                Color{165, 229, 177, 255});
}

void Game::UpgradeSkill(std::size_t skillIndex)
{
    if (skillIndex >= 4)
    {
        return;
    }
    const std::size_t classIndex = GetClassIndex(player_.GetClass());
    const nlohmann::json& skills =
        balance_["classes"][GetClassId(player_.GetClass())].at("skills");
    if (skillIndex >= skills.size())
    {
        throw std::runtime_error("Class skill data is incomplete.");
    }
    if (!learnedSkills_[classIndex][skillIndex])
    {
        LearnSkill(skillIndex);
        return;
    }

    const int maximumSkillLevel =
        balance_["combat"].value("skillMaxLevel", 5);
    const int currentLevel = skillLevels_[classIndex][skillIndex];
    if (currentLevel >= maximumSkillLevel)
    {
        ShowMessage("This skill is already at maximum level.",
                    Color{238, 204, 142, 255});
        return;
    }
    const int cost = currentLevel;
    if (skillPoints_ < cost)
    {
        ShowMessage(TextFormat("You need %i skill point(s) to upgrade this skill.",
                               cost),
                    Color{245, 160, 153, 255});
        return;
    }
    skillPoints_ -= cost;
    ++skillLevels_[classIndex][skillIndex];
    SaveGame();
    ShowMessage(TextFormat("%s upgraded to level %i!",
                           skills[skillIndex].at("name").get<std::string>().c_str(),
                           skillLevels_[classIndex][skillIndex]),
                Color{165, 229, 177, 255});
}

void Game::DamageEnemy(Enemy& enemy, int rawDamage, const char* attackId, bool critical)
{
    if (!enemy.alive || !enemy.active)
    {
        return;
    }
    if (enemy.boss && IsBossShielded())
    {
        return;
    }
    const std::string source(attackId);
    const bool directPlayerAttack =
        source == "player_attack" || source == "class_skill" ||
        source == "class_special";
    if (directPlayerAttack &&
        upgradeLevel_ >= balance_["progression"].value("weaponMaxLevel", 25) &&
        RandomFloat(0.0F, 100.0F) <
            balance_["combat"].value("weaponPassiveChancePercent", 20.0F))
    {
        rawDamage = static_cast<int>(std::round(
            static_cast<float>(rawDamage) *
            balance_["combat"].value("weaponPassiveDamageMultiplier", 1.5F)));
        floatingTexts_.push_back(FloatingText{
            "EMBER ECHO!", Vector2{enemy.position.x, enemy.position.y - 72.0F},
            Color{255, 164, 83, 255}, 0.8F});
    }
    if (enemy.boss && enemy.bossImmortal)
    {
        const int shieldImpact = std::max(rawDamage, 1);
        enemy.immortalityDamageTaken += shieldImpact;
        floatingTexts_.push_back(FloatingText{
            TextFormat("SHIELD %i", shieldImpact),
            Vector2{enemy.position.x + RandomFloat(-8.0F, 8.0F),
                    enemy.position.y - 52.0F},
            Color{155, 214, 255, 255}, 0.65F});
        if (enemy.immortalityDamageTaken >= enemy.immortalityDamageNeeded)
        {
            enemy.bossImmortal = false;
            enemy.state = "Unshielded";
            ShowMessage(TextFormat("%s loses Iron Body!", enemy.name.c_str()),
                        Color{255, 214, 146, 255});
        }
        return;
    }
    const auto defenseDebuff = std::find_if(
        enemy.effects.begin(), enemy.effects.end(),
        [](const StatusEffect& effect) { return effect.id == "defense_break"; });
    const float defenseBreak = defenseDebuff == enemy.effects.end()
                                   ? 1.0F
                                   : 1.0F - std::clamp(defenseDebuff->value, 0.0F, 0.8F);
    const float defenseMultiplier = enemy.elite ? 0.35F : 0.55F;
    const int damage = std::max(
        static_cast<int>(static_cast<float>(rawDamage) -
                         static_cast<float>(enemy.defense) * defenseMultiplier *
                             defenseBreak),
        1);
    enemy.health = std::max(enemy.health - damage, 0);
    enemy.hitFlash = 0.12F;
    enemy.hurtTimer = 0.12F;
    enemy.state = "Hurt";
    const char* suffix = critical ? " CRIT!"
                         : source == "tanker_reflect" ? " REFLECT"
                                                      : "";
    floatingTexts_.push_back(FloatingText{
        TextFormat("%i%s", damage, suffix),
        Vector2{enemy.position.x + RandomFloat(-10.0F, 10.0F),
                enemy.position.y - (enemy.boss ? 58.0F : 34.0F)},
        critical || source == "tanker_reflect"
            ? Color{255, 221, 121, 255}
            : RAYWHITE,
        0.75F});

    if (enemy.health <= 0)
    {
        if (enemy.trainingDummy)
        {
            enemy.health = enemy.maxHealth;
            enemy.state = "Ready";
            enemy.hurtTimer = 0.0F;
            ShowMessage("Target reset. Keep practicing your attacks and skills.",
                        Color{161, 228, 177, 255});
            return;
        }
        HandleDefeat(enemy);
        return;
    }

    if (enemy.boss && enemy.health <= enemy.maxHealth * 0.10F &&
        !enemy.lowHealthAbilityTriggered)
    {
        TriggerBossLowHealthAbility(enemy);
    }

    if (enemy.boss && enemy.health < enemy.maxHealth / 4 && enemy.phase == 1)
    {
        ApplyEnemyEffect(enemy, "burn", 2.0F, 4.0F);
    }
}

void Game::HandleDefeat(Enemy& enemy)
{
    enemy.alive = false;
    enemy.state = "Dead";
    if (enemy.boss)
    {
        if (enemy.healthBars > 1)
        {
            HandleBossPhaseChange(enemy);
            return;
        }
        enemy.healthBars = 0;
        bossDefeated_ = true;
        bossActive_ = false;
        if (towerRoomActive_)
        {
            highestTowerFloor_ =
                std::max(highestTowerFloor_, currentTowerFloor_);
            ++totalBossesDefeated_;
            AwardReward(enemy);
            const auto& rewardFloors =
                balance_["world"]["tower"]["rewardFloors"];
            const bool guaranteedReward =
                std::find(rewardFloors.begin(), rewardFloors.end(),
                          currentTowerFloor_) != rewardFloors.end();
            if (guaranteedReward)
            {
                GenerateLoot("tower");
            }
            UpdateTowerLeaderboard();
            bossExitPending_ = true;
            ShowMessage(
                guaranteedReward
                    ? TextFormat("Floor %i cleared! A guaranteed Epic tower item has dropped.",
                                 currentTowerFloor_)
                    : TextFormat("Floor %i cleared! The next floor is now open.",
                                 currentTowerFloor_),
                kGoldColor);
            SaveGame();
            return;
        }

        const int index = GetCurrentMapIndex();
        if (index >= 0)
        {
            bossesCompleted_[static_cast<std::size_t>(index)] = true;
            ++totalBossesDefeated_;
            if (index < 2)
            {
                mapUnlocked_[static_cast<std::size_t>(index + 1)] = true;
            }
        }
        AwardReward(enemy);
        GenerateLoot("boss");
        ShowMessage(TextFormat("%s has fallen. The boss dropped a guaranteed Legend!",
                               enemy.name.c_str()),
                    kGoldColor);
        SaveGame();
        if (bossRoomActive_)
        {
            bossExitPending_ = true;
        }
        return;
    }

    if (enemy.summoned)
    {
        return;
    }

    AwardReward(enemy);
    if (enemy.elite)
    {
        eliteDefeated_ = true;
        const int index = GetCurrentMapIndex();
        if (index >= 0)
        {
            elitesDefeatedProgress_[static_cast<std::size_t>(index)] = true;
        }
        bossEntryPending_ = true;
        ShowMessage("Elite defeated! The boss portal pulls you into the sanctum.",
                    kGoldColor);
        SaveGame();
        return;
    }

    ++normalEnemiesDefeated_;
    ++totalQuestKills_;
    if (normalEnemiesDefeated_ ==
        balance_["world"]["eliteUnlockEnemies"].get<int>())
    {
        eliteAvailable_ = true;
        ActivateElite();
    }
}

void Game::HandleBossPhaseChange(Enemy& boss)
{
    --boss.healthBars;
    ++boss.phase;
    boss.health = boss.maxHealth;
    boss.alive = true;
    boss.speed *= 1.18F;
    boss.attack = static_cast<int>(static_cast<float>(boss.attack) * 1.24F);
    boss.attackCooldown = 0.45F;
    boss.state = "Phase";
    boss.teleportCooldown = 5.0F;
    boss.summonCooldown = 6.0F;
    boss.lowHealthAbilityTriggered = false;
    ResetBossPillars();
    phaseTransitionTimer_ = 2.2F;
    ShowMessage(TextFormat("%s enters PHASE %i. The boss grows faster and stronger!",
                           boss.name.c_str(), boss.phase + 1),
                Color{252, 135, 148, 255});
}

void Game::TriggerBossLowHealthAbility(Enemy& enemy)
{
    enemy.lowHealthAbilityTriggered = true;
    enemy.state = "Finale";
    if (enemy.name == "Ruin Warden")
    {
        for (int index = 0; index < 10; ++index)
        {
            const float angle = 2.0F * kPi * static_cast<float>(index) / 10.0F;
            pendingSummons_.push_back(PendingSummon{
                "Blue Slime",
                Vector2{enemy.position.x + std::cos(angle) * 80.0F,
                        enemy.position.y + std::sin(angle) * 80.0F}});
        }
        ShowMessage("Ruin Warden splits into ten fragments!", Color{160, 223, 190, 255});
        return;
    }
    if (enemy.name == "Iron Regent")
    {
        enemy.bossImmortal = true;
        enemy.immortalityDamageNeeded = std::max(1200, enemy.maxHealth / 2);
        enemy.immortalityDamageTaken = 0;
        ShowMessage("Iron Regent enters Iron Body. Break the shield with sustained damage.",
                    Color{188, 206, 255, 255});
        return;
    }
    if (enemy.name == "Dark Sovereign")
    {
        enemy.speed *= 1.5F;
        enemy.attack = static_cast<int>(static_cast<float>(enemy.attack) * 1.4F);
        ShowMessage("Dark Sovereign grows feral: blazing speed and fiery aura.",
                    Color{216, 160, 255, 255});
    }
}

void Game::AwardReward(Enemy& enemy)
{
    gold_ += enemy.goldReward;
    const int previousLevel = player_.GetLevel();
    player_.AddExperience(enemy.experienceReward,
                          balance_["progression"]["baseExperienceToNextLevel"].get<int>(),
                          balance_["progression"]["experienceIncreasePerLevel"].get<int>(),
                          balance_["progression"].value("maxLevel", 50));
    const int levelsGained = player_.GetLevel() - previousLevel;
    skillPoints_ += levelsGained *
                    balance_["combat"]["skillPointsPerLevel"].get<int>();
    if (levelsGained > 0 &&
        player_.GetLevel() >= balance_["progression"].value("maxLevel", 50))
    {
        ShowMessage("Level 50 reached! Your special skill and Class Shifter are unlocked.",
                    Color{255, 218, 132, 255});
    }
    else if (levelsGained > 0)
    {
        ShowMessage(TextFormat("Level up! +%i skill point(s). Visit the Skill Trainer.",
                               levelsGained *
                                   balance_["combat"]["skillPointsPerLevel"].get<int>()),
                    Color{168, 226, 185, 255});
    }
    floatingTexts_.push_back(FloatingText{
        TextFormat("+%i gold  +%i EXP", enemy.goldReward,
                   enemy.experienceReward),
        Vector2{enemy.position.x, enemy.position.y - 42.0F},
        kGoldColor, 1.2F});

    if (RandomFloat(0.0F, 1.0F) < (enemy.elite ? 1.0F : 0.12F))
    {
        GenerateLoot(enemy.elite ? "elite" : "enemy");
    }
    const bool hasMaterialStack = std::any_of(
        inventory_.begin(), inventory_.end(),
        [](const nlohmann::json& item)
        {
            return item.value("type", std::string{}) == "Material" &&
                   item.value("name", std::string{}) == "Crafting Material";
        });
    if (RandomFloat(0.0F, 1.0F) < 0.22F &&
        (static_cast<int>(inventory_.size()) < kInventoryLimit ||
         hasMaterialStack))
    {
        AddToInventory(nlohmann::json{
            {"name", "Crafting Material"}, {"type", "Material"},
            {"rarity", "Rare"}, {"count", 1}});
        ++materials_;
    }
    SaveGame();
}

void Game::ActivateElite()
{
    if (!eliteAvailable_ || eliteDefeated_)
    {
        return;
    }
    pendingSummons_.push_back(PendingSummon{
        "Elite " + GetCurrentMapData().at("enemyPool")[0].get<std::string>(),
        map_.GetEliteRoomPosition(), true, false, false});
    eliteAvailable_ = false;
    ShowMessage(
        TextFormat("%i enemies defeated! The Elite has appeared in the Elite Room.",
                   balance_["world"]["eliteUnlockEnemies"].get<int>()),
        Color{252, 166, 103, 255});
}

void Game::ActivateBoss()
{
    if (!HasDefeatedEliteOnCurrentMap() || bossDefeated_ || bossActive_ ||
        bossRoomActive_)
    {
        bossEntryPending_ = false;
        return;
    }
    bossRoomReturnPosition_ = player_.GetPosition();
    map_.LoadBossRoom(currentWorld_);
    bossRoomActive_ = true;
    bossEntryPending_ = false;
    enemies_.clear();
    pendingSummons_.clear();
    player_.SetPosition(map_.GetPlayerSpawn());
    GenerateEnemy(GetCurrentMapData().at("boss").get<std::string>(),
                  map_.GetBossRoomPosition(), false, true);
    ResetBossPillars();
    bossActive_ = true;
    UpdateCamera(1.0F);
    SaveGame();
    ShowMessage(TextFormat("Boss encounter: %s. Survive all 3 phases!",
                           GetCurrentMapData().at("boss").get<std::string>().c_str()),
                Color{253, 143, 148, 255});
}

void Game::EnterTowerFloor()
{
    const int floorCount =
        balance_["world"]["tower"].at("floorCount").get<int>();
    if (!bossesCompleted_[2])
    {
        ShowMessage("Defeat the Dark Sovereign to unlock the Tower of Trials.",
                    Color{246, 166, 132, 255});
        return;
    }
    if (highestTowerFloor_ >= floorCount)
    {
        ShowMessage("The Tower of Trials is complete. You conquered all 25 floors!",
                    kGoldColor);
        return;
    }

    currentTowerFloor_ = highestTowerFloor_ + 1;
    const std::size_t floorIndex =
        static_cast<std::size_t>(currentTowerFloor_ - 1);
    const std::string bossName =
        balance_["world"]["tower"]["bosses"][floorIndex].get<std::string>();
    bossRoomReturnPosition_ = player_.GetPosition();
    map_.LoadTowerFloor(currentTowerFloor_);
    bossRoomActive_ = true;
    towerRoomActive_ = true;
    bossExitPending_ = false;
    bossDefeated_ = false;
    bossActive_ = true;
    enemies_.clear();
    pendingSummons_.clear();
    bossPillars_.clear();
    player_.SetPosition(map_.GetPlayerSpawn());
    GenerateEnemy(bossName, map_.GetBossRoomPosition(), false, true);

    Enemy& boss = enemies_.back();
    const nlohmann::json& kingdom = balance_["world"]["combatMaps"][2];
    const nlohmann::json& combat = balance_["combat"];
    const float powerMultiplier =
        combat.at("enemyPowerMultiplier").get<float>();
    const float floorOffset = static_cast<float>(currentTowerFloor_ - 1);
    const float healthScale = std::pow(
        balance_["world"]["tower"]["healthMultiplierPerFloor"].get<float>(),
        floorOffset);
    const float attackScale = std::pow(
        balance_["world"]["tower"]["attackMultiplierPerFloor"].get<float>(),
        floorOffset);
    const float defenseScale = std::pow(
        balance_["world"]["tower"]["defenseMultiplierPerFloor"].get<float>(),
        floorOffset);
    boss.maxHealth = std::max(
        static_cast<int>(std::round(
            static_cast<float>(combat.at("bossHealthPerBar").get<int>()) *
            powerMultiplier * healthScale)),
        1);
    boss.health = boss.maxHealth;
    boss.healthBars = balance_["world"]["bossHealthBars"].get<int>();
    boss.attack = std::max(
        static_cast<int>(std::round(
            static_cast<float>(kingdom.at("attack").get<int>()) *
            combat.at("bossAttackMultiplier").get<float>() *
            powerMultiplier * attackScale)),
        1);
    boss.defense = std::max(
        static_cast<int>(std::round(
            static_cast<float>(kingdom.at("defense").get<int>()) *
            powerMultiplier * defenseScale)),
        0);
    boss.speed = kingdom.at("speed").get<float>() *
                 combat.at("bossSpeedMultiplier").get<float>() *
                 (1.0F + floorOffset * 0.015F);
    boss.experienceReward = kingdom.at("experience").get<int>() *
                            18 * currentTowerFloor_;
    boss.goldReward = kingdom.at("gold").get<int>() *
                      12 * currentTowerFloor_;
    ResetBossPillars();
    UpdateCamera(1.0F);
    SaveGame();
    ShowMessage(TextFormat("Tower floor %i: %s. Defeat the guardian!",
                           currentTowerFloor_, bossName.c_str()),
                Color{245, 194, 242, 255});
}

void Game::UpdateTowerLeaderboard()
{
    const std::string username =
        activeAccountLabel_.empty() ? "Local Adventurer" : activeAccountLabel_;
    std::vector<nlohmann::json> entries;
    entries.reserve(towerLeaderboard_.size() + 1);
    bool found = false;
    for (const nlohmann::json& record : towerLeaderboard_)
    {
        if (record.value("username", std::string{}) == username)
        {
            entries.push_back(nlohmann::json{
                {"username", username},
                {"floor", std::max(record.value("floor", 0), highestTowerFloor_)},
                {"combatPower", GetCombatPower()}});
            found = true;
        }
        else
        {
            entries.push_back(record);
        }
    }
    if (!found)
    {
        entries.push_back(nlohmann::json{
            {"username", username},
            {"floor", highestTowerFloor_},
            {"combatPower", GetCombatPower()}});
    }
    std::stable_sort(
        entries.begin(), entries.end(),
        [](const nlohmann::json& left, const nlohmann::json& right)
        {
            const int leftFloor = left.value("floor", 0);
            const int rightFloor = right.value("floor", 0);
            if (leftFloor != rightFloor)
            {
                return leftFloor > rightFloor;
            }
            const int leftPower = left.value("combatPower", 0);
            const int rightPower = right.value("combatPower", 0);
            if (leftPower != rightPower)
            {
                return leftPower > rightPower;
            }
            return left.value("username", std::string{}) <
                   right.value("username", std::string{});
        });
    if (entries.size() > 10)
    {
        entries.resize(10);
    }
    towerLeaderboard_ = entries;

    const std::filesystem::path path(towerLeaderboardPath_);
    if (!path.parent_path().empty())
    {
        std::filesystem::create_directories(path.parent_path());
    }
    std::ofstream output(path, std::ios::trunc);
    if (!output)
    {
        throw std::runtime_error(
            "Cannot create tower leaderboard: " + towerLeaderboardPath_);
    }
    output << std::setw(2) << towerLeaderboard_ << '\n';
    if (!output)
    {
        throw std::runtime_error(
            "Failed while writing tower leaderboard: " + towerLeaderboardPath_);
    }
}

void Game::UpdateCombatPowerLeaderboard()
{
    const std::string username =
        activeAccountLabel_.empty() ? "Local Adventurer" : activeAccountLabel_;
    const int combatPower = GetCombatPower();
    std::vector<nlohmann::json> entries;
    entries.reserve(combatPowerLeaderboard_.size() + 1);
    bool found = false;
    for (const nlohmann::json& record : combatPowerLeaderboard_)
    {
        if (record.value("username", std::string{}) == username)
        {
            entries.push_back(
                nlohmann::json{{"username", username},
                               {"combatPower", combatPower}});
            found = true;
        }
        else
        {
            entries.push_back(record);
        }
    }
    if (!found)
    {
        entries.push_back(
            nlohmann::json{{"username", username},
                           {"combatPower", combatPower}});
    }
    std::stable_sort(
        entries.begin(), entries.end(),
        [](const nlohmann::json& left, const nlohmann::json& right)
        {
            const int leftPower = left.value("combatPower", 0);
            const int rightPower = right.value("combatPower", 0);
            return leftPower != rightPower
                       ? leftPower > rightPower
                       : left.value("username", std::string{}) <
                             right.value("username", std::string{});
        });
    if (entries.size() > 10)
    {
        entries.resize(10);
    }
    combatPowerLeaderboard_ = entries;

    const std::filesystem::path path(combatPowerLeaderboardPath_);
    if (!path.parent_path().empty())
    {
        std::filesystem::create_directories(path.parent_path());
    }
    std::ofstream output(path, std::ios::trunc);
    if (!output)
    {
        throw std::runtime_error(
            "Cannot create combat power leaderboard: " +
            combatPowerLeaderboardPath_);
    }
    output << std::setw(2) << combatPowerLeaderboard_ << '\n';
    if (!output)
    {
        throw std::runtime_error(
            "Failed while writing combat power leaderboard: " +
            combatPowerLeaderboardPath_);
    }
}

void Game::ReturnFromBossRoom()
{
    if (!bossRoomActive_ || !bossDefeated_)
    {
        return;
    }
    const bool returningFromTower = towerRoomActive_;
    map_.Load(currentWorld_);
    bossRoomActive_ = false;
    towerRoomActive_ = false;
    bossExitPending_ = false;
    bossActive_ = false;
    bossPillars_.clear();
    pendingSummons_.clear();
    enemies_.clear();
    player_.SetPosition(bossRoomReturnPosition_);
    UpdateCamera(1.0F);
    SaveGame();
    ShowMessage(returningFromTower
                    ? "Floor cleared. The next guardian awaits at the tower entrance."
                    : "The boss is defeated. You have returned to the expedition.",
                Color{255, 211, 119, 255});
}

void Game::ResetBossPillars()
{
    bossPillars_.clear();
    const Vector2 center = map_.GetBossRoomPosition();
    const auto boss = std::find_if(
        enemies_.begin(), enemies_.end(),
        [](const Enemy& enemy) { return enemy.boss; });
    const int phase = boss == enemies_.end() ? 0 : boss->phase;
    const nlohmann::json& combat = balance_["combat"];
    const int pillarHealth =
        combat.at("bossWardPillarHealth").get<int>() +
        phase * combat.at("bossWardPillarHealthPerPhase").get<int>();
    const std::array<Vector2, 4> offsets{{
        Vector2{-190.0F, 0.0F}, Vector2{190.0F, 0.0F},
        Vector2{0.0F, -190.0F}, Vector2{0.0F, 190.0F}}};
    for (const Vector2 offset : offsets)
    {
        bossPillars_.push_back(BossPillar{
            Vector2{center.x + offset.x, center.y + offset.y},
            pillarHealth, pillarHealth, true});
    }
}

void Game::DamageBossPillar(BossPillar& pillar, int damage)
{
    if (!pillar.active)
    {
        return;
    }
    pillar.health = std::max(pillar.health - std::max(damage, 1), 0);
    floatingTexts_.push_back(FloatingText{
        TextFormat("-%i", std::max(damage, 1)),
        Vector2{pillar.position.x, pillar.position.y - 48.0F},
        Color{150, 224, 255, 255}, 0.75F});
    if (pillar.health <= 0)
    {
        pillar.active = false;
        const bool shieldBroken = !IsBossShielded();
        ShowMessage(shieldBroken
                        ? "All ward pillars are destroyed! The boss is vulnerable."
                        : "Ward pillar destroyed.",
                    shieldBroken ? Color{153, 226, 255, 255}
                                 : Color{208, 221, 230, 255});
    }
}

bool Game::IsBossShielded() const
{
    return bossRoomActive_ &&
           std::any_of(bossPillars_.begin(), bossPillars_.end(),
                       [](const BossPillar& pillar) { return pillar.active; });
}

void Game::UpdateEnemies(float deltaTime)
{
    for (std::size_t packIndex = 0; packIndex < enemyPacks_.size(); ++packIndex)
    {
        EnemyPack& pack = enemyPacks_[packIndex];
        if (pack.memberCount <= 0)
        {
            continue;
        }
        const int packId = static_cast<int>(packIndex);
        pack.attackTimer = std::max(pack.attackTimer - deltaTime, 0.0F);
        bool attackerAlive = false;
        for (const Enemy& enemy : enemies_)
        {
            if (enemy.packId == packId &&
                enemy.packMemberIndex == pack.nextAttacker &&
                enemy.alive && enemy.active)
            {
                attackerAlive = true;
                break;
            }
        }
        if (!attackerAlive)
        {
            for (int step = 1; step <= pack.memberCount; ++step)
            {
                const int candidate =
                    (pack.nextAttacker + step) % pack.memberCount;
                const auto enemy = std::find_if(
                    enemies_.begin(), enemies_.end(),
                    [&](const Enemy& value)
                    {
                        return value.packId ==
                                   packId &&
                               value.packMemberIndex == candidate &&
                               value.alive && value.active;
                    });
                if (enemy != enemies_.end())
                {
                    pack.nextAttacker = candidate;
                    break;
                }
            }
        }
    }

    for (Enemy& enemy : enemies_)
    {
        if (enemy.alive && enemy.active)
        {
            UpdateEnemy(enemy, deltaTime);
        }
    }
    const std::vector<PendingSummon> summons = std::move(pendingSummons_);
    pendingSummons_.clear();
    for (const PendingSummon& summon : summons)
    {
        GenerateEnemy(summon.name, summon.position, summon.elite,
                      summon.boss, summon.summoned);
    }
}

void Game::UpdateEnemy(Enemy& enemy, float deltaTime)
{
    if (enemy.trainingDummy)
    {
        enemy.hitFlash = std::max(enemy.hitFlash - deltaTime, 0.0F);
        enemy.hurtTimer = std::max(enemy.hurtTimer - deltaTime, 0.0F);
        if (enemy.hurtTimer <= 0.0F)
        {
            enemy.state = "Ready";
        }
        return;
    }

    enemy.attackCooldown = std::max(enemy.attackCooldown - deltaTime, 0.0F);
    enemy.hitFlash = std::max(enemy.hitFlash - deltaTime, 0.0F);
    enemy.hurtTimer = std::max(enemy.hurtTimer - deltaTime, 0.0F);

    for (StatusEffect& effect : enemy.effects)
    {
        effect.remaining -= deltaTime;
        if (effect.damageOverTime && !(enemy.boss && IsBossShielded()))
        {
            effect.nextTick -= deltaTime;
            while (effect.nextTick <= 0.0F && effect.remaining > 0.0F)
            {
                enemy.health = std::max(enemy.health - static_cast<int>(effect.value), 0);
                effect.nextTick += effect.tickInterval;
                floatingTexts_.push_back(FloatingText{
                    TextFormat("-%i", static_cast<int>(effect.value)),
                    Vector2{enemy.position.x, enemy.position.y - 25.0F},
                    Color{255, 142, 86, 255}, 0.65F});
            }
        }
    }
    enemy.effects.erase(
        std::remove_if(enemy.effects.begin(), enemy.effects.end(),
                       [](const StatusEffect& effect) { return effect.remaining <= 0.0F; }),
        enemy.effects.end());
    if (enemy.health <= 0)
    {
        HandleDefeat(enemy);
        return;
    }

    if (enemy.boss && bossRoomActive_)
    {
        enemy.teleportCooldown -= deltaTime;
        enemy.summonCooldown -= deltaTime;
        if (enemy.boss && !enemy.lowHealthAbilityTriggered &&
            enemy.health <= static_cast<int>(static_cast<float>(enemy.maxHealth) * 0.10F))
        {
            TriggerBossLowHealthAbility(enemy);
        }
        if (enemy.boss && enemy.name == "Dark Sovereign" &&
            enemy.lowHealthAbilityTriggered)
        {
            const float auraRadius = 118.0F;
            if (Length(Subtract(player_.GetPosition(), enemy.position)) <= auraRadius)
            {
                const int auraDamage = std::max(enemy.attack / 4, 10);
                player_.TakeDamage(auraDamage,
                                   Vector2{(player_.GetPosition().x - enemy.position.x) * 0.7F,
                                           (player_.GetPosition().y - enemy.position.y) * 0.7F});
                player_.ApplyEffect(StatusEffect{"burn", "BURN", 3.2F, 3.2F,
                                               1.0F, 1.0F, true, false});
                floatingTexts_.push_back(FloatingText{
                    "FIRE AURA", Vector2{enemy.position.x, enemy.position.y - 68.0F},
                    Color{255, 153, 99, 255}, 0.6F});
            }
        }
        if (enemy.teleportCooldown <= 0.0F)
        {
            Vector2 destination{};
            const Vector2 oldPosition = enemy.position;
            const float minDistance =
                balance_["combat"]["bossTeleportMinDistance"].get<float>();
            for (int attempt = 0; attempt < 5; ++attempt)
            {
                destination = Vector2{
                    RandomFloat(245.0F, map_.GetWidth() - 245.0F),
                    RandomFloat(220.0F, map_.GetHeight() - 270.0F)};
                if (Length(Subtract(destination, player_.GetPosition())) > minDistance)
                {
                    break;
                }
            }
            enemy.position = destination;
            enemy.home = destination;
            enemy.attackWindup = 0.0F;
            const nlohmann::json& combat = balance_["combat"];
            enemy.teleportCooldown = std::max(
                combat["bossTeleportIntervalSeconds"].get<float>() -
                    static_cast<float>(enemy.phase) *
                        combat["bossTeleportPhaseReductionSeconds"].get<float>(),
                6.0F);
            floatingTexts_.push_back(FloatingText{
                "PHASE SHIFT", Vector2{oldPosition.x, oldPosition.y - 62.0F},
                Color{211, 158, 255, 255}, 1.0F});
        }
        if (enemy.summonCooldown <= 0.0F)
        {
            const int livingMinions = static_cast<int>(std::count_if(
                enemies_.begin(), enemies_.end(),
                [](const Enemy& candidate)
                { return candidate.alive && !candidate.boss; }));
            const nlohmann::json& combat = balance_["combat"];
            const int maximumMinions =
                combat["bossSummonMaxMinions"].get<int>();
            if (livingMinions < maximumMinions)
            {
                const auto& pool = GetCurrentMapData().at("enemyPool");
                const int summonCount = std::min(
                    combat["bossSummonCount"].get<int>(),
                    maximumMinions - livingMinions);
                for (int index = 0; index < summonCount; ++index)
                {
                    const std::string& name =
                        pool[static_cast<std::size_t>(
                                 RandomInt(0, static_cast<int>(pool.size()) - 1))]
                            .get_ref<const std::string&>();
                    pendingSummons_.push_back(PendingSummon{
                        name,
                        Vector2{enemy.position.x + RandomFloat(-95.0F, 95.0F),
                                enemy.position.y + RandomFloat(-95.0F, 95.0F)}});
                }
                floatingTexts_.push_back(FloatingText{
                    "SUMMONING", Vector2{enemy.position.x, enemy.position.y - 62.0F},
                    Color{255, 189, 121, 255}, 0.9F});
                enemy.summonCooldown = std::max(
                    combat["bossSummonIntervalSeconds"].get<float>() -
                        static_cast<float>(enemy.phase) *
                            combat["bossSummonPhaseReductionSeconds"].get<float>(),
                    7.0F);
            }
            else
            {
                enemy.summonCooldown = 3.0F;
            }
        }
    }

    const Vector2 playerPosition = player_.GetPosition();
    const Vector2 offset = Subtract(playerPosition, enemy.position);
    const float distance = Length(offset);
    const float detectRange = enemy.boss ? 900.0F : enemy.detectRange;
    const float attackRange = enemy.boss
                                  ? balance_["combat"]["bossAttackRanges"]
                                        [static_cast<std::size_t>(enemy.phase)]
                                            .get<float>()
                              : enemy.attackRange;
    const auto slowEffect = std::find_if(
        enemy.effects.begin(), enemy.effects.end(),
        [](const StatusEffect& effect) { return effect.id == "slow"; });
    const float slowMultiplier =
        slowEffect == enemy.effects.end()
            ? 1.0F
            : 1.0F - std::clamp(slowEffect->value, 0.0F, 0.8F);
    const float collisionSize =
        enemy.boss ? 48.0F : enemy.elite ? 26.0F : 19.0F;
    const auto moveToward = [&](Vector2 target, float speedMultiplier)
    {
        const Vector2 direction = Normalize(Subtract(target, enemy.position));
        enemy.facing = direction;
        const Vector2 movement{
            direction.x * enemy.speed * slowMultiplier * speedMultiplier *
                deltaTime,
            direction.y * enemy.speed * slowMultiplier * speedMultiplier *
                deltaTime};

        Vector2 nextPosition{enemy.position.x + movement.x, enemy.position.y};
        if (!map_.Collides(Rectangle{nextPosition.x - collisionSize,
                                     nextPosition.y - collisionSize,
                                     collisionSize * 2.0F,
                                     collisionSize * 2.0F}))
        {
            enemy.position.x = nextPosition.x;
        }

        nextPosition = Vector2{enemy.position.x,
                               enemy.position.y + movement.y};
        if (!map_.Collides(Rectangle{nextPosition.x - collisionSize,
                                     nextPosition.y - collisionSize,
                                     collisionSize * 2.0F,
                                     collisionSize * 2.0F}))
        {
            enemy.position.y = nextPosition.y;
        }
    };

    if (enemy.hurtTimer > 0.0F)
    {
        enemy.attackWindup = 0.0F;
        enemy.state = "Hurt";
        return;
    }
    if (!enemy.boss && enemy.packId >= 0 &&
        distance > enemy.leashRange)
    {
        enemy.detectionTimer = 0.0F;
        enemy.attackWindup = 0.0F;
        const float homeDistance =
            Length(Subtract(enemy.home, enemy.position));
        if (homeDistance > 20.0F)
        {
            enemy.state = "Return";
            moveToward(enemy.home, 1.12F);
        }
        else
        {
            enemy.state = "Idle";
        }
        return;
    }
    if (enemy.boss && enemy.attackWindup > 0.0F && distance <= attackRange)
    {
        enemy.attackWindup -= deltaTime;
        if (enemy.attackWindup <= 0.0F)
        {
            enemy.attackWindup = 0.0F;
            enemy.state = "Attack";
            DamagePlayer(enemy);
            enemy.attackPattern++;
            const float cooldownReduction =
                1.25F - std::min(static_cast<float>(enemy.phase) * 0.18F, 0.45F);
            enemy.attackCooldown = cooldownReduction;
        }
        else
        {
            enemy.state = "Windup";
        }
        return;
    }
    if (enemy.boss && enemy.attackWindup > 0.0F)
    {
        enemy.attackWindup = 0.0F;
    }
    if (distance < detectRange)
    {
        enemy.facing = Normalize(offset);
    }
    const bool packMember = !enemy.boss && enemy.packId >= 0 &&
                            enemy.packId <
                                static_cast<int>(enemyPacks_.size());
    const bool packAttacker =
        packMember &&
        enemyPacks_[static_cast<std::size_t>(enemy.packId)].nextAttacker ==
            enemy.packMemberIndex;
    if (packMember && !packAttacker && distance <= detectRange)
    {
        const Vector2 playerFacing = player_.GetFacing();
        const Vector2 perpendicular{-playerFacing.y, playerFacing.x};
        const float flankDistance =
            balance_["combat"].at("packFlankDistance").get<float>();
        const float side =
            (enemy.packMemberIndex % 2 == 0 ? -1.0F : 1.0F) *
            (flankDistance * 0.65F +
             static_cast<float>(enemy.packMemberIndex / 2) * 14.0F);
        const Vector2 flankTarget{
            playerPosition.x - playerFacing.x * flankDistance +
                perpendicular.x * side,
            playerPosition.y - playerFacing.y * flankDistance +
                perpendicular.y * side};
        enemy.state = "Flank";
        moveToward(flankTarget, 0.92F);
        return;
    }
    if (distance > detectRange)
    {
        enemy.detectionTimer = 0.0F;
    }
    else if (distance > attackRange && enemy.state != "Chase")
    {
        enemy.state = "Detect";
        enemy.detectionTimer += deltaTime;
        if (enemy.detectionTimer < 0.24F)
        {
            return;
        }
    }
    if (distance < detectRange && distance > attackRange)
    {
        enemy.state = "Chase";
        moveToward(playerPosition, 1.0F);
    }
    else if (distance <= attackRange && enemy.attackCooldown <= 0.0F &&
             (!packMember ||
              enemyPacks_[static_cast<std::size_t>(enemy.packId)]
                      .attackTimer <= 0.0F))
    {
        if (enemy.boss)
        {
            enemy.attackWindup = enemy.phase >= 1 ? 0.72F : 0.42F;
            enemy.state = "Windup";
            return;
        }
        enemy.state = "Attack";
        DamagePlayer(enemy);
        enemy.attackCooldown = enemy.elite ? 1.6F : 2.0F;
        if (packMember)
        {
            EnemyPack& pack =
                enemyPacks_[static_cast<std::size_t>(enemy.packId)];
            if (pack.volleyRemaining <= 0)
            {
                const int livingMembers = static_cast<int>(std::count_if(
                    enemies_.begin(), enemies_.end(),
                    [&](const Enemy& member)
                    {
                        return member.packId == enemy.packId &&
                               member.alive && member.active;
                    }));
                pack.volleyRemaining = std::min(livingMembers, 3);
            }
            --pack.volleyRemaining;
            pack.nextAttacker =
                (enemy.packMemberIndex + 1) % pack.memberCount;
            pack.attackTimer =
                pack.volleyRemaining > 0
                    ? balance_["combat"].at("packAttackDelaySeconds").get<float>()
                    : balance_["combat"].at("packVolleyCooldownSeconds")
                          .get<float>();
        }
    }
    else if (distance > detectRange)
    {
        enemy.state = "Patrol";
        const float patrol = std::sin(static_cast<float>(GetTime()) *
                                      (enemy.elite ? 0.5F : 0.8F)) *
                            (enemy.boss ? 0.0F : 13.0F);
        enemy.position.x = enemy.home.x + patrol;
    }
    else if (packMember && packAttacker &&
             enemyPacks_[static_cast<std::size_t>(enemy.packId)]
                     .attackTimer > 0.0F)
    {
        enemy.state = "Wait";
    }
    else if (enemy.attackCooldown > 0.0F)
    {
        enemy.state = "Idle";
    }
}

void Game::DamagePlayer(Enemy& enemy)
{
    const Vector2 playerPosition = player_.GetPosition();
    const Vector2 direction = Normalize(Subtract(playerPosition, enemy.position));
    const bool guarding = player_.GetClass() == PlayerClass::Tanker &&
                          player_.GetDefenseUpMultiplier() > 0.0F;
    const auto weaknessEffect = std::find_if(
        enemy.effects.begin(), enemy.effects.end(),
        [](const StatusEffect& effect) { return effect.id == "weakness"; });
    const float weakness =
        weaknessEffect == enemy.effects.end()
            ? 1.0F
            : 1.0F - std::clamp(weaknessEffect->value, 0.0F, 0.8F);
    const float defenseBreak = 1.0F -
                               std::min(player_.GetDefenseUpMultiplier(), 0.65F);
    const float guardMultiplier = guarding ? 0.65F : 1.0F;
    const Vector2 enemyDirection =
        Normalize(Subtract(enemy.position, playerPosition));
    const Vector2 playerFacing = player_.GetFacing();
    const bool flanking =
        enemy.packId >= 0 &&
        enemyDirection.x * playerFacing.x +
                enemyDirection.y * playerFacing.y <
            -0.35F;
    const float flankMultiplier =
        flanking
            ? balance_["combat"].at("packFlankDamageMultiplier").get<float>()
            : 1.0F;
    const int damage = std::max(
        static_cast<int>(static_cast<float>(enemy.attack) * weakness *
                         guardMultiplier * flankMultiplier -
                         static_cast<float>(player_.GetDefense()) * 0.48F *
                             defenseBreak),
        1);
    const float vulnerability =
        1.0F + std::clamp(player_.GetEffectValue("vulnerability"), 0.0F, 1.0F);
    const int finalDamage = std::max(
        static_cast<int>(static_cast<float>(damage) * vulnerability), 1);
    const int healthBeforeHit = player_.GetHealth();
    player_.TakeDamage(finalDamage,
                       Vector2{direction.x * (enemy.boss ? 235.0F : 155.0F),
                               direction.y * (enemy.boss ? 235.0F : 155.0F)});
    if (player_.GetHealth() == healthBeforeHit)
    {
        return;
    }

    if (player_.GetEffectValue("iron_guard") > 0.0F)
    {
        const int reflectedDamage = static_cast<int>(
            static_cast<float>(finalDamage) * player_.GetEffectValue("iron_guard"));
        DamageEnemy(enemy, reflectedDamage, "tanker_reflect");
        player_.RemoveEffect("iron_guard");
    }
    if (player_.GetHealth() < healthBeforeHit &&
        player_.GetClass() == PlayerClass::Tanker)
    {
        const nlohmann::json& passive =
            balance_["classes"]["tanker"]["passive"];
        if (RandomFloat(0.0F, 100.0F) <
            passive.at("chancePercent").get<float>())
        {
            const int reflectedDamage = static_cast<int>(
                static_cast<float>(finalDamage) *
                passive.at("reflectDamageMultiplier").get<float>());
            DamageEnemy(enemy, reflectedDamage, "tanker_reflect");
        }
    }
    floatingTexts_.push_back(FloatingText{
        TextFormat("-%i", finalDamage),
        Vector2{playerPosition.x, playerPosition.y - 32.0F},
        Color{255, 117, 126, 255}, 0.7F});
    if (flanking)
    {
        floatingTexts_.push_back(FloatingText{
            "FLANKED", Vector2{playerPosition.x, playerPosition.y - 54.0F},
            Color{255, 166, 105, 255}, 0.8F});
    }

    if (enemy.name == "Red Slime")
    {
        player_.ApplyEffect(StatusEffect{"burn", "BURN", 4.0F, 4.0F,
                                         1.0F, 1.0F, true, false});
    }
    else if (enemy.boss && enemy.phase >= 1)
    {
        if (enemy.attackPattern % 2 == 0)
        {
            player_.ApplyEffect(StatusEffect{"burn", "BURN", 4.0F, 4.0F,
                                             1.0F, 1.0F, true, false});
        }
        else
        {
            player_.ApplyEffect(StatusEffect{"slow", "SLOW", 2.8F, 0.22F,
                                             1.0F, 1.0F, false, false});
            player_.ApplyEffect(StatusEffect{"attack_slow", "SAPPED", 4.0F,
                                             0.25F, 1.0F, 1.0F, false, false});
        }
    }
    else if (enemy.name == "Wolf")
    {
        player_.ApplyEffect(StatusEffect{"slow", "SLOW", 2.8F, 0.22F,
                                         1.0F, 1.0F, false, false});
        player_.ApplyEffect(StatusEffect{"attack_slow", "SAPPED", 3.0F,
                                         0.18F, 1.0F, 1.0F, false, false});
    }
    else if (enemy.name == "Dark Knight" || enemy.elite)
    {
        player_.ApplyEffect(StatusEffect{"weakness", "WEAKNESS", 3.5F, 0.16F,
                                         1.0F, 1.0F, false, false});
        player_.ApplyEffect(StatusEffect{"defense_break", "DEF BREAK", 4.0F,
                                         0.25F, 1.0F, 1.0F, false, false});
        if (enemy.elite)
        {
            player_.ApplyEffect(StatusEffect{"vulnerability", "EXPOSED", 4.0F,
                                             0.20F, 1.0F, 1.0F, false, false});
        }
    }
}

void Game::ApplyEnemyEffect(Enemy& enemy, const std::string& id,
                            float duration, float value)
{
    if (enemy.boss)
    {
        return;
    }
    const bool damageOverTime = id == "burn" || id == "poison";
    const bool stacking = id == "burn" || id == "poison";
    const auto current = std::find_if(enemy.effects.begin(), enemy.effects.end(),
                                      [&](const StatusEffect& effect)
                                      { return effect.id == id; });
    if (current != enemy.effects.end() && !stacking)
    {
        current->remaining = duration;
        current->value = value;
        return;
    }

    const std::string label = id == "burn"        ? "BURN"
                              : id == "poison"     ? "POISON"
                              : id == "slow"       ? "SLOW"
                              : id == "weakness"   ? "WEAKNESS"
                              : id == "defense_break" ? "DEF BREAK"
                                                      : "DEF BREAK";
    enemy.effects.push_back(StatusEffect{id, label, duration, value,
                                         1.0F, 1.0F, damageOverTime, false});
}

void Game::ResolveDeath()
{
    const int goldLoss = static_cast<int>(
        static_cast<float>(gold_) *
        balance_["combat"]["deathGoldLossPercent"].get<float>() / 100.0F);
    gold_ = std::max(gold_ - goldLoss, 0);
    player_.Heal(player_.GetMaxHealth());
    player_.RestoreStamina(player_.GetMaxStamina());
    player_.SetPosition(Vector2{860.0F, 610.0F});
    player_.RemoveEffect("burn");
    player_.RemoveEffect("poison");
    player_.RemoveEffect("slow");
    player_.RemoveEffect("weakness");
    player_.RemoveEffect("defense_break");
    player_.RemoveEffect("attack_slow");
    player_.RemoveEffect("vulnerability");
    player_.RemoveEffect("iron_guard");
    EnterMap(WorldId::Town);
    ShowMessage(TextFormat("You were rescued! Lost %i gold. Your journey continues.",
                           goldLoss),
                Color{251, 172, 140, 255});
}

int Game::GetNormalEnemiesRemaining() const
{
    int remaining = 0;
    for (const Enemy& enemy : enemies_)
    {
        if (enemy.alive && enemy.active && !enemy.elite && !enemy.boss)
        {
            ++remaining;
        }
    }
    return remaining;
}

void Game::UpdateCamera(float deltaTime)
{
    camera_.offset = Vector2{static_cast<float>(GetScreenWidth()) / 2.0F,
                             static_cast<float>(GetScreenHeight()) / 2.0F};
    const float smoothing = std::clamp(deltaTime * 8.0F, 0.0F, 1.0F);
    const Vector2 playerPosition = player_.GetPosition();
    camera_.target.x += (playerPosition.x - camera_.target.x) * smoothing;
    camera_.target.y += (playerPosition.y - camera_.target.y) * smoothing;

    const float halfWidth = camera_.offset.x / camera_.zoom;
    const float halfHeight = camera_.offset.y / camera_.zoom;
    camera_.target.x = map_.GetWidth() < halfWidth * 2.0F
                           ? map_.GetWidth() / 2.0F
                           : std::clamp(camera_.target.x, halfWidth,
                                        map_.GetWidth() - halfWidth);
    camera_.target.y = map_.GetHeight() < halfHeight * 2.0F
                           ? map_.GetHeight() / 2.0F
                           : std::clamp(camera_.target.y, halfHeight,
                                        map_.GetHeight() - halfHeight);
}

void Game::GenerateLoot(const char* source)
{
    if (inventory_.size() >= static_cast<std::size_t>(
                                 balance_["progression"]["inventoryLimit"].get<int>()) &&
        std::string(source) != "boss" && std::string(source) != "tower")
    {
        ShowMessage("Inventory full. Visit the Merchant to sell items.", kGoldColor);
        return;
    }

    nlohmann::json item = GenerateItem(source);
    const std::string itemName = item.value("name", std::string("Unknown item"));
    const std::string rarity = item.value("rarity", std::string("Rare"));
    AddToInventory(item);
    ShowMessage(TextFormat("Loot: %s %s", rarity.c_str(), itemName.c_str()),
                GetRarityColor(rarity));
    SaveGame();
}

nlohmann::json Game::GenerateItem(const char* source)
{
    const std::string sourceName = source;
    float legendaryChance = 0.0F;
    if (sourceName == "chest")
    {
        legendaryChance =
            balance_["loot"]["chestLegendaryChancePercent"].get<float>();
    }
    else if (sourceName == "elite")
    {
        legendaryChance =
            balance_["loot"]["eliteLegendaryChancePercent"].get<float>();
    }
    else if (sourceName == "boss")
    {
        legendaryChance =
            balance_["loot"]["bossLegendaryChancePercent"].get<float>();
    }

    std::string rarity = "Rare";
    const bool forceLegend = sourceName == "reforge-legend";
    const bool forceEpic =
        sourceName == "reforge-epic" || sourceName == "tower";
    if (forceLegend)
    {
        rarity = "Legend";
    }
    else if (forceEpic)
    {
        rarity = "Epic";
    }
    else
    {
        const float rarityRoll = RandomFloat(0.0F, 100.0F);
        if (rarityRoll < legendaryChance)
        {
            rarity = "Legend";
        }
        else if (rarityRoll < legendaryChance + 24.0F)
        {
            rarity = "Epic";
        }
    }

    const std::string slot = kEquipmentSlots[
        static_cast<std::size_t>(RandomInt(0, static_cast<int>(kEquipmentSlots.size()) - 1))];
    const std::string prefix = rarity == "Legend" ? "Legendary"
                               : rarity == "Epic"  ? "Runed"
                                                   : "Wayfarer's";
    const std::string itemName = prefix + " " + slot;
    const float rarityMultiplier = rarity == "Legend" ? 2.5F : rarity == "Epic" ? 1.65F : 1.0F;
    const int statCount = rarity == "Legend" ? 4 : rarity == "Epic" ? 3 : 2;
    std::vector<std::string> possibleStats{
        "attack", "defense", "health", "stamina",
        "criticalChancePercent", "fireDamage", "attackSpeed", "moveSpeed"};
    nlohmann::json stats = nlohmann::json::object();
    for (int index = 0; index < statCount && !possibleStats.empty(); ++index)
    {
        const int chosenIndex = RandomInt(0, static_cast<int>(possibleStats.size()) - 1);
        const std::string stat = possibleStats[static_cast<std::size_t>(chosenIndex)];
        possibleStats.erase(possibleStats.begin() + chosenIndex);

        float minimum = 2.0F;
        float maximum = 5.0F;
        if (stat == "defense") { minimum = 2.0F; maximum = 5.0F; }
        else if (stat == "health") { minimum = 10.0F; maximum = 22.0F; }
        else if (stat == "stamina") { minimum = 8.0F; maximum = 18.0F; }
        else if (stat == "criticalChancePercent") { minimum = 1.0F; maximum = 3.0F; }
        else if (stat == "fireDamage") { minimum = 3.0F; maximum = 8.0F; }
        else if (stat == "attackSpeed") { minimum = 2.0F; maximum = 7.0F; }
        else if (stat == "moveSpeed") { minimum = 2.0F; maximum = 7.0F; }

        const float value =
            std::round(RandomFloat(minimum, maximum) * rarityMultiplier * 10.0F) / 10.0F;
        stats[stat] = value;
    }

    return nlohmann::json{
        {"name", itemName},
        {"type", "Equipment"},
        {"slot", slot},
        {"rarity", rarity},
        {"stats", stats},
        {"combatPower", CalculateItemPower(nlohmann::json{{"stats", stats}})},
        {"source", sourceName},
        {"price", static_cast<int>(balance_["loot"]["equipmentBasePrice"].get<int>() *
                                    (rarity == "Legend" ? 4 : rarity == "Epic" ? 2 : 1))}};
}

int Game::RandomInt(int minimum, int maximum)
{
    return std::uniform_int_distribution<int>(minimum, maximum)(random_);
}

float Game::RandomFloat(float minimum, float maximum)
{
    return std::uniform_real_distribution<float>(minimum, maximum)(random_);
}

bool Game::Near(Vector2 point, float distance) const
{
    return Length(Subtract(player_.GetPosition(), point)) <= distance;
}

int Game::GetOwnedPotionCount(const std::string& name) const
{
    int total = 0;
    for (const auto& item : inventory_)
    {
        if (item.value("name", std::string{}) == name &&
            item.value("type", std::string{}) == "Potion")
        {
            total += GetItemStackCount(item);
        }
    }
    return total;
}

bool Game::HasEquipmentSlot(const std::string& slot) const
{
    return std::any_of(equipment_.begin(), equipment_.end(),
                       [&](const nlohmann::json& item)
                       { return item.value("slot", std::string{}) == slot; });
}

StatBonus Game::GetEquipmentBonuses() const
{
    StatBonus bonuses{};
    for (const nlohmann::json& item : equipment_)
    {
        if (!item.is_object() || !item.contains("stats") || !item["stats"].is_object())
        {
            continue;
        }
        const nlohmann::json& stats = item["stats"];
        bonuses.attack += stats.value("attack", 0.0F);
        bonuses.defense += stats.value("defense", 0.0F);
        bonuses.health += stats.value("health", 0.0F);
        bonuses.stamina += stats.value("stamina", 0.0F);
        bonuses.criticalChance += stats.value("criticalChancePercent", 0.0F);
        bonuses.fireDamage += stats.value("fireDamage", 0.0F);
        bonuses.attackSpeed += stats.value("attackSpeed", 0.0F);
        bonuses.moveSpeed += stats.value("moveSpeed", 0.0F);
    }
    return bonuses;
}

int Game::GetCombatPower() const
{
    const StatBonus equipmentBonuses = GetEquipmentBonuses();
    const float power =
        static_cast<float>(player_.GetAttack() + permanentAttackBonus_) * 10.0F +
        static_cast<float>(player_.GetDefense()) * 8.0F +
        static_cast<float>(player_.GetMaxHealth()) * 0.2F +
        player_.GetMaxStamina() * 0.1F +
        player_.GetCriticalChance() * 12.0F +
        equipmentBonuses.fireDamage * 1.5F +
        equipmentBonuses.attackSpeed * 3.0F +
        equipmentBonuses.moveSpeed * 1.5F;
    return std::max(static_cast<int>(std::round(power)), 0);
}

int Game::GetItemPower(const nlohmann::json& item) const
{
    if (item.contains("combatPower") &&
        item["combatPower"].is_number_integer())
    {
        return std::max(item["combatPower"].get<int>(), 0);
    }
    return CalculateItemPower(item);
}

void Game::AddToInventory(nlohmann::json item)
{
    // Normalize amount/count key names
    int addCount = 1;
    if (item.contains("count") && item["count"].is_number())
    {
        addCount = item["count"].get<int>();
    }
    else if (item.contains("amount") && item["amount"].is_number())
    {
        addCount = item["amount"].get<int>();
    }

    const std::string type = item.value("type", std::string{});
    const std::string name = item.value("name", std::string{});

    // Merge potions and materials by name
    if ((type == "Potion" || type == "Material" ||
         (type == "Service Ticket" && name == "Class Change Ticket")) &&
        !name.empty())
    {
        for (auto& existing : inventory_)
        {
            if (existing.value("type", std::string{}) == type &&
                existing.value("name", std::string{}) == name)
            {
                existing["count"] = GetItemStackCount(existing) + addCount;
                return;
            }
        }
        // Not found: ensure count stored
        item["count"] = addCount;
        inventory_.push_back(std::move(item));
        return;
    }

    // Default: add item as-is
    inventory_.push_back(std::move(item));
}

void Game::HandleInteraction()
{
    if (bossRoomActive_)
    {
        if (bossDefeated_ && Near(map_.GetBossRoomExitPosition(), 90.0F))
        {
            ReturnFromBossRoom();
        }
        else if (!bossDefeated_)
        {
            ShowMessage("The sanctum is sealed until the boss is defeated.",
                        Color{245, 174, 174, 255});
        }
        return;
    }

    if (currentWorld_ == WorldId::Kingdom && bossesCompleted_[2] &&
        Near(map_.GetBossRoomPosition(), 112.0F))
    {
        EnterMap(WorldId::Tower);
        return;
    }

    if (currentWorld_ == WorldId::Tower)
    {
        if (Near(map_.GetTowerLeaderboardPosition(), 105.0F))
        {
            panel_ = Panel::Tower;
            selectedMenuItem_ = 0;
            leaderboardFromSelector_ = false;
        }
        else if (Near(map_.GetTowerEntrancePosition(), 145.0F))
        {
            EnterTowerFloor();
        }
        else
        {
            ShowMessage("Visit the Hall of Climbers or approach the tower entrance.",
                        Color{232, 209, 157, 255});
        }
        return;
    }

    if (currentWorld_ != WorldId::Town)
    {
        const auto portals = map_.GetPortalPositions();
        if (Near(portals[0], 92.0F) || Near(portals[1], 92.0F))
        {
            panel_ = Panel::PortalSelect;
            selectedMenuItem_ = 0;
            return;
        }
    }

    if (currentWorld_ == WorldId::Town)
    {
        float closestDistance = 86.0F;
        const TownNpc* closestNpc = nullptr;
        for (const TownNpc& npc : map_.GetTownNpcs())
        {
            const float distance = Length(Subtract(player_.GetPosition(), npc.position));
            if (npc.service == TownService::ClassChange &&
                player_.GetLevel() < 50)
            {
                continue;
            }
            if (distance < closestDistance)
            {
                closestDistance = distance;
                closestNpc = &npc;
            }
        }
        if (closestNpc == nullptr)
        {
            ShowMessage("Move closer to a Town character or the expedition board.",
                        Color{232, 209, 157, 255});
            return;
        }

        selectedNpc_ = closestNpc->name;
        selectedMenuItem_ = 0;
        switch (closestNpc->service)
        {
        case TownService::MapBoard:
            panel_ = Panel::MapSelect;
            break;
        case TownService::Blacksmith:
            panel_ = Panel::Upgrade;
            break;
        case TownService::Merchant:
        case TownService::Potion:
            panel_ = Panel::Shop;
            break;
        case TownService::Reforge:
            panel_ = Panel::Reforge;
            break;
        case TownService::Equipment:
            panel_ = Panel::Equipment;
            break;
        case TownService::StatTrainer:
            panel_ = Panel::StatUpgrade;
            break;
        case TownService::SkillTrainer:
            panel_ = Panel::SkillTrainer;
            break;
        case TownService::ClassChange:
            panel_ = Panel::ClassChange;
            break;
        case TownService::Guide:
            panel_ = Panel::Guide;
            break;
        }
        return;
    }

    if (currentWorld_ == WorldId::Tutorial)
    {
        ShowMessage("Practice on a target with J, K, or a click. E at either gate opens travel.",
                    Color{232, 209, 157, 255});
        return;
    }

    const int index = GetCurrentMapIndex();
    const auto chestPositions = map_.GetChestPositions();
    std::size_t closestChest = chestPositions.size();
    float closestChestDistance = 76.0F;
    for (std::size_t chest = 0; chest < chestPositions.size(); ++chest)
    {
        if (index < 0 || chestClaimed_[static_cast<std::size_t>(index)][chest])
        {
            continue;
        }
        const float distance =
            Length(Subtract(player_.GetPosition(), chestPositions[chest]));
        if (distance < closestChestDistance)
        {
            closestChestDistance = distance;
            closestChest = chest;
        }
    }
    if (closestChest < chestPositions.size())
    {
        const std::size_t mapIndex = static_cast<std::size_t>(index);
        if (inventory_.size() >= static_cast<std::size_t>(
                                     balance_["progression"]["inventoryLimit"].get<int>()))
        {
            ShowMessage("Inventory full. Make space before opening the chest.",
                        Color{254, 161, 128, 255});
            return;
        }

        chestClaimed_[mapIndex][closestChest] = true;
        gold_ += 30 + static_cast<int>(mapIndex) * 15;
        GenerateLoot("chest");
        SaveGame();
        return;
    }

    if (eliteAvailable_ && Near(map_.GetEliteRoomPosition(), 105.0F))
    {
        ActivateElite();
        return;
    }

    if (HasDefeatedEliteOnCurrentMap() &&
        Near(map_.GetBossRoomPosition(), 122.0F))
    {
        ActivateBoss();
        return;
    }

    ShowMessage(
        TextFormat("Defeat %i enemies to summon the Elite. Defeat it before entering the Boss Room.",
                   balance_["world"]["eliteUnlockEnemies"].get<int>()),
        Color{232, 182, 157, 255});
}

void Game::HandlePanelInput()
{
    if (panel_ == Panel::Extensions)
    {
        if (IsKeyPressed(KEY_ESCAPE))
        {
            panel_ = Panel::None;
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int x = GetScreenWidth() / 2 - 365;
            const int y = GetScreenHeight() / 2 - 285;
            if (CheckCollisionPointRec(
                    GetMousePosition(),
                    Rectangle{static_cast<float>(x + 25),
                              static_cast<float>(y + 90), 680.0F, 42.0F}))
            {
                selectedMenuItem_ = 0;
            }
        }
        if (selectedMenuItem_ == 0)
        {
            while (true)
            {
                const int character = GetCharPressed();
                if (character == 0)
                {
                    break;
                }
                if (character >= 32 && character <= 126 &&
                    extensionUrl_.size() < 2048)
                {
                    extensionUrl_.push_back(static_cast<char>(character));
                }
            }
            if (IsKeyPressed(KEY_BACKSPACE) && !extensionUrl_.empty())
            {
                extensionUrl_.pop_back();
            }
            if (IsKeyPressed(KEY_ENTER) && !extensionUrl_.empty())
            {
                try
                {
                    DownloadGraphicsExtension();
                }
                catch (const std::exception& error)
                {
                    ShowMessage(error.what(), Color{255, 184, 145, 255});
                }
                return;
            }
        }
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT))
        {
            if (downloadedGraphics_.empty())
            {
                ShowMessage("Download a PNG graphic extension first.",
                            Color{255, 184, 145, 255});
                return;
            }
            const int step = IsKeyPressed(KEY_RIGHT) ? 1 : -1;
            const int count = static_cast<int>(downloadedGraphics_.size());
            selectedGraphicIndex_ =
                (selectedGraphicIndex_ + step + count) % count;
            std::ofstream selection(
                std::filesystem::current_path() / "extensions" /
                    "active_graphic.txt",
                std::ios::trunc);
            if (!selection)
            {
                ShowMessage("Cannot save the active graphics extension.",
                            Color{255, 184, 145, 255});
                return;
            }
            selection << selectedGraphicIndex_ << '\n';
        }
        return;
    }
    if (panel_ == Panel::AdminBalance)
    {
        if (balanceEditorEditing_)
        {
            if (IsKeyPressed(KEY_ESCAPE))
            {
                balanceEditorEditing_ = false;
                balanceEditorValue_.clear();
                return;
            }
            while (true)
            {
                const int character = GetCharPressed();
                if (character == 0)
                {
                    break;
                }
                if (character >= 32 && character <= 126 &&
                    balanceEditorValue_.size() < 128)
                {
                    balanceEditorValue_.push_back(
                        static_cast<char>(character));
                }
            }
            if (IsKeyPressed(KEY_BACKSPACE) &&
                !balanceEditorValue_.empty())
            {
                balanceEditorValue_.pop_back();
            }
            if (IsKeyPressed(KEY_ENTER) &&
                !balanceFieldPaths_.empty())
            {
                try
                {
                    const nlohmann::json updated =
                        nlohmann::json::parse(balanceEditorValue_);
                    auto pointer = nlohmann::json::json_pointer(
                        balanceFieldPaths_[static_cast<std::size_t>(
                            balanceFieldSelection_)]);
                    nlohmann::json& current = balance_.at(pointer);
                    if ((current.is_string() && !updated.is_string()) ||
                        (current.is_boolean() && !updated.is_boolean()) ||
                        (current.is_number_integer() &&
                         !updated.is_number_integer()) ||
                        (current.is_number_float() &&
                         !updated.is_number()))
                    {
                        ShowMessage("Keep the original value type.",
                                    Color{255, 184, 145, 255});
                        return;
                    }
                    current = updated;
                    balanceEditorDirty_ = true;
                    balanceEditorEditing_ = false;
                    balanceEditorValue_.clear();
                    RefreshBalanceFieldPaths();
                }
                catch (const nlohmann::json::exception&)
                {
                    ShowMessage("Enter a valid JSON string, number, or boolean.",
                                Color{255, 184, 145, 255});
                }
            }
            return;
        }
        if (IsKeyPressed(KEY_ESCAPE))
        {
            panel_ = Panel::None;
            return;
        }
        const int maximum =
            std::max(static_cast<int>(balanceFieldPaths_.size()) - 1, 0);
        if (IsKeyPressed(KEY_UP))
        {
            balanceFieldSelection_ =
                std::max(balanceFieldSelection_ - 1, 0);
        }
        if (IsKeyPressed(KEY_DOWN))
        {
            balanceFieldSelection_ =
                std::min(balanceFieldSelection_ + 1, maximum);
        }
        balanceFieldOffset_ = std::clamp(
            balanceFieldOffset_, 0,
            std::max(static_cast<int>(balanceFieldPaths_.size()) - 12, 0));
        if (balanceFieldSelection_ < balanceFieldOffset_)
        {
            balanceFieldOffset_ = balanceFieldSelection_;
        }
        if (balanceFieldSelection_ >= balanceFieldOffset_ + 12)
        {
            balanceFieldOffset_ = balanceFieldSelection_ - 11;
        }
        if (IsKeyPressed(KEY_ENTER) && !balanceFieldPaths_.empty())
        {
            const auto pointer = nlohmann::json::json_pointer(
                balanceFieldPaths_[static_cast<std::size_t>(
                    balanceFieldSelection_)]);
            balanceEditorOriginalValue_ = balance_.at(pointer);
            balanceEditorValue_ = balanceEditorOriginalValue_.dump();
            balanceEditorEditing_ = true;
        }
        if (IsKeyPressed(KEY_S))
        {
            try
            {
                SaveAdminBalance();
            }
            catch (const std::exception& error)
            {
                ShowMessage(error.what(), Color{255, 184, 145, 255});
            }
        }
        return;
    }
    if (panel_ == Panel::Pause)
    {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER))
        {
            panel_ = Panel::None;
            return;
        }
        if (IsKeyPressed(KEY_S))
        {
            SaveGame();
            ShowMessage("Game saved.", Color{151, 224, 176, 255});
            panel_ = Panel::None;
            return;
        }
        if (IsKeyPressed(KEY_Q))
        {
            SaveGame();
            screen_ = Screen::Title;
            panel_ = Panel::None;
            return;
        }
    }
    else if (panel_ == Panel::Settings)
    {
        if (IsKeyPressed(KEY_ESCAPE))
        {
            panel_ = Panel::None;
            return;
        }
        selectedMenuItem_ = std::clamp(
            selectedMenuItem_, 0, isAdministrator_ ? 4 : 3);
        if (IsKeyPressed(KEY_UP))
        {
            selectedMenuItem_ = std::max(selectedMenuItem_ - 1, 0);
        }
        if (IsKeyPressed(KEY_DOWN))
        {
            selectedMenuItem_ =
                std::min(selectedMenuItem_ + 1, isAdministrator_ ? 4 : 3);
        }
        if (IsKeyPressed(KEY_ENTER))
        {
            if (selectedMenuItem_ == 0)
            {
                ToggleFullscreen();
            }
            else if (selectedMenuItem_ == 1)
            {
                showFps_ = !showFps_;
            }
            else if (selectedMenuItem_ == 2)
            {
                panel_ = Panel::Extensions;
                selectedMenuItem_ = 0;
            }
            else if (selectedMenuItem_ == 3 && isAdministrator_)
            {
                RefreshBalanceFieldPaths();
                panel_ = Panel::AdminBalance;
                selectedMenuItem_ = 0;
            }
            else
            {
                panel_ = Panel::None;
            }
        }
        return;
    }
    else if (IsKeyPressed(KEY_ESCAPE))
    {
        panel_ = panel_ == Panel::GemShop ? Panel::Inventory : Panel::None;
        return;
    }

    if ((panel_ != Panel::Storage || !storageEquipmentFocus_) &&
        panel_ != Panel::Equipment)
    {
        if (IsKeyPressed(KEY_UP))
        {
            selectedMenuItem_ = std::max(selectedMenuItem_ - 1, 0);
        }
        if (IsKeyPressed(KEY_DOWN))
        {
            ++selectedMenuItem_;
        }
    }

    if (panel_ == Panel::PortalSelect)
    {
        const std::vector<WorldId> destinations = GetPortalDestinations();
        if (destinations.empty())
        {
            throw std::logic_error("No valid destinations are available at this portal.");
        }
        selectedMenuItem_ = std::clamp(
            selectedMenuItem_, 0, static_cast<int>(destinations.size()) - 1);

        constexpr int panelWidth = 760;
        constexpr int panelHeight = 660;
        constexpr int rowHeight = 100;
        constexpr int rowGap = 9;
        const int x = GetScreenWidth() / 2 - panelWidth / 2;
        const int y = GetScreenHeight() / 2 - panelHeight / 2;
        const int firstRowY = y + 86;

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const Vector2 mouse = GetMousePosition();
            for (std::size_t row = 0; row < destinations.size(); ++row)
            {
                const Rectangle card{
                    static_cast<float>(x + 28),
                    static_cast<float>(firstRowY +
                                       static_cast<int>(row) * (rowHeight + rowGap)),
                    static_cast<float>(panelWidth - 56),
                    static_cast<float>(rowHeight)};
                if (CheckCollisionPointRec(mouse, card))
                {
                    selectedMenuItem_ = static_cast<int>(row);
                    TravelToSelectedPortal();
                    return;
                }
            }
        }
        if (IsKeyPressed(KEY_ENTER))
        {
            TravelToSelectedPortal();
        }
        return;
    }

    if (panel_ == Panel::LeaderboardSelect)
    {
        selectedMenuItem_ = std::clamp(selectedMenuItem_, 0, 1);
        const int panelX = GetScreenWidth() / 2 - 760 / 2;
        const int panelY = GetScreenHeight() / 2 - 390 / 2;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const Vector2 mouse = GetMousePosition();
            for (int index = 0; index < 2; ++index)
            {
                const Rectangle card{
                    static_cast<float>(panelX + 34 + index * 356),
                    static_cast<float>(panelY + 105), 330.0F, 205.0F};
                if (CheckCollisionPointRec(mouse, card))
                {
                    selectedMenuItem_ = index;
                    panel_ = index == 0 ? Panel::CombatPower : Panel::Tower;
                    leaderboardFromSelector_ = true;
                    return;
                }
            }
        }
        if (IsKeyPressed(KEY_ENTER))
        {
            panel_ = selectedMenuItem_ == 0
                         ? Panel::CombatPower
                         : Panel::Tower;
            leaderboardFromSelector_ = true;
        }
        return;
    }

    if (panel_ == Panel::Tower || panel_ == Panel::CombatPower)
    {
        return;
    }

    if (panel_ == Panel::ClassChange)
    {
        selectedMenuItem_ = std::clamp(selectedMenuItem_, 0, 2);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int panelX = GetScreenWidth() / 2 - 730 / 2;
            const int panelY = GetScreenHeight() / 2 - 570 / 2;
            const Vector2 mouse = GetMousePosition();
            for (int row = 0; row < 3; ++row)
            {
                const Rectangle bounds{
                    static_cast<float>(panelX + 34),
                    static_cast<float>(panelY + 112 + row * 100),
                    662.0F, 82.0F};
                if (CheckCollisionPointRec(mouse, bounds))
                {
                    selectedMenuItem_ = row;
                    break;
                }
            }
        }
        if (IsKeyPressed(KEY_ENTER) ||
            (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
             CheckCollisionPointRec(
                 GetMousePosition(),
                 Rectangle{static_cast<float>(GetScreenWidth() / 2 - 730 / 2 + 34),
                           static_cast<float>(GetScreenHeight() / 2 - 570 / 2 + 112 +
                                              selectedMenuItem_ * 100),
                           662.0F, 82.0F})))
        {
            const std::array<PlayerClass, 3> classes{
                PlayerClass::Knight, PlayerClass::Lancer, PlayerClass::Tanker};
            const PlayerClass previousClass = selectedClass_;
            ChangeClass(classes[static_cast<std::size_t>(selectedMenuItem_)],
                        freeClassChangeUsed_);
            if (selectedClass_ != previousClass)
            {
                panel_ = Panel::None;
            }
        }
        return;
    }

    if (panel_ == Panel::MapSelect)
    {
        constexpr int panelWidth = 760;
        constexpr int panelHeight = 660;
        const int x = GetScreenWidth() / 2 - panelWidth / 2;
        const int y = GetScreenHeight() / 2 - panelHeight / 2;
        constexpr int rowHeight = 112;
        constexpr int rowGap = 14;
        const int firstRowY = y + 86;
        selectedMenuItem_ = std::clamp(selectedMenuItem_, 0, 3);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const Vector2 mouse = GetMousePosition();
            for (int row = 0; row < 4; ++row)
            {
                const Rectangle card{
                    static_cast<float>(x + 28),
                    static_cast<float>(firstRowY + row * (rowHeight + rowGap)),
                    static_cast<float>(panelWidth - 56),
                    static_cast<float>(rowHeight)};
                if (CheckCollisionPointRec(mouse, card))
                {
                    selectedMenuItem_ = row;
                    TravelToSelectedExpedition();
                    return;
                }
            }
        }
        if (IsKeyPressed(KEY_ENTER))
        {
            TravelToSelectedExpedition();
        }
        return;
    }

    if (panel_ == Panel::Storage)
    {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int panelX = GetScreenWidth() / 2 - 730 / 2;
            const int panelY = GetScreenHeight() / 2 - 570 / 2;
            const Vector2 mouse = GetMousePosition();
            const auto slots = GetEquipmentSlotBounds(panelX, panelY);
            for (std::size_t slot = 0; slot < slots.size(); ++slot)
            {
                if (CheckCollisionPointRec(mouse, slots[slot]))
                {
                    storageEquipmentSelection_ = static_cast<int>(slot);
                    storageEquipmentFocus_ = true;
                    return;
                }
            }
            const int listX = panelX + 380;
            if (CheckCollisionPointRec(
                    mouse, Rectangle{static_cast<float>(listX),
                                     static_cast<float>(panelY + 78),
                                     320.0F, 425.0F}))
            {
                const int row = static_cast<int>(
                    (mouse.y - static_cast<float>(panelY + 132)) / 29.0F);
                const int itemCount = storagePane_ == 0
                                          ? static_cast<int>(inventory_.size())
                                          : static_cast<int>(storage_.size());
                if (row >= 0 && row < 10)
                {
                    const int firstItem =
                        std::max(selectedMenuItem_ - 9, 0);
                    const int itemIndex = firstItem + row;
                    if (itemIndex < itemCount)
                    {
                        selectedMenuItem_ = itemIndex;
                        storageEquipmentFocus_ = false;
                        return;
                    }
                }
            }
        }

        if (IsKeyPressed(KEY_Q))
        {
            storageEquipmentFocus_ = !storageEquipmentFocus_;
            if (storageEquipmentFocus_)
            {
                storageEquipmentSelection_ = 0;
            }
            return;
        }

        if (storageEquipmentFocus_)
        {
            storageEquipmentSelection_ =
                std::clamp(storageEquipmentSelection_, 0,
                           static_cast<int>(kEquipmentSlots.size()) - 1);
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT))
            {
                storageEquipmentFocus_ = false;
                storagePane_ = IsKeyPressed(KEY_RIGHT) ? 1 : 0;
                selectedMenuItem_ = 0;
                return;
            }
            if (IsKeyPressed(KEY_UP))
            {
                storageEquipmentSelection_ =
                    std::max(storageEquipmentSelection_ - 1, 0);
            }
            if (IsKeyPressed(KEY_DOWN))
            {
                storageEquipmentSelection_ = std::min(
                    storageEquipmentSelection_ + 1,
                    static_cast<int>(kEquipmentSlots.size()) - 1);
            }
            if (IsKeyPressed(KEY_ENTER))
            {
                const std::string& slot = kEquipmentSlots[
                    static_cast<std::size_t>(storageEquipmentSelection_)];
                auto item = std::find_if(
                    equipment_.begin(), equipment_.end(),
                    [&](const nlohmann::json& equipped)
                    { return equipped.value("slot", std::string{}) == slot; });
                if (item == equipment_.end())
                {
                    ShowMessage(TextFormat("%s slot is empty.", slot.c_str()),
                                Color{240, 176, 146, 255});
                    return;
                }
                if (inventory_.size() >= static_cast<std::size_t>(
                                             balance_["progression"]["inventoryLimit"]
                                                 .get<int>()))
                {
                    ShowMessage("Inventory is full. Make room before unequipping.",
                                Color{240, 176, 146, 255});
                    return;
                }
                AddToInventory(*item);
                equipment_.erase(item);
                ApplyEquipmentBonuses();
                SaveGame();
                ShowMessage("Equipment moved to Inventory.",
                            Color{149, 234, 177, 255});
            }
            return;
        }

        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT))
        {
            storagePane_ = std::clamp(
                storagePane_ + (IsKeyPressed(KEY_RIGHT) ? 1 : -1), 0, 1);
            selectedMenuItem_ = 0;
        }

        const auto getPaneSize = [&]()
        {
            if (storagePane_ == 0)
            {
                return inventory_.size();
            }
            return storage_.size();
        };
        const int lastIndex = static_cast<int>(getPaneSize()) - 1;
        selectedMenuItem_ =
            std::clamp(selectedMenuItem_, 0, std::max(lastIndex, 0));

        if (storagePane_ == 0 && !inventory_.empty())
        {
            const std::size_t index =
                static_cast<std::size_t>(selectedMenuItem_);
            const std::array<int, 4> potionKeys{
                KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR};
            for (std::size_t slot = 0; slot < potionKeys.size(); ++slot)
            {
                if (IsKeyPressed(potionKeys[slot]))
                {
                    if (inventory_[index].value("type", std::string{}) != "Potion")
                    {
                        ShowMessage("Only potions can be assigned to quick slots.",
                                    Color{240, 176, 146, 255});
                    }
                    else
                    {
                        quickPotionSlots_[slot] =
                            inventory_[index].value("name", std::string{});
                        SaveGame();
                        ShowMessage(TextFormat("Potion assigned to slot %i.",
                                               static_cast<int>(slot + 1)),
                                    Color{149, 234, 177, 255});
                    }
                    return;
                }
            }

            if (IsKeyPressed(KEY_ENTER))
            {
                storage_.push_back(inventory_[index]);
                inventory_.erase(inventory_.begin() +
                                 static_cast<std::ptrdiff_t>(index));
                selectedMenuItem_ =
                    std::min(selectedMenuItem_,
                             std::max(static_cast<int>(inventory_.size()) - 1, 0));
                SaveGame();
                ShowMessage("Item moved to Storage.", Color{149, 234, 177, 255});
                return;
            }

            if (IsKeyPressed(KEY_E))
            {
                nlohmann::json item = inventory_[index];
                if (item.value("type", std::string{}) != "Equipment")
                {
                    ShowMessage("Select equipment to equip it.",
                                Color{240, 176, 146, 255});
                    return;
                }
                const std::string slot = item.value("slot", std::string{});
                auto oldEquipment = std::find_if(
                    equipment_.begin(), equipment_.end(),
                    [&](const nlohmann::json& equipped)
                    { return equipped.value("slot", std::string{}) == slot; });
                if (oldEquipment != equipment_.end())
                {
                    inventory_[index] = *oldEquipment;
                    equipment_.erase(oldEquipment);
                }
                else
                {
                    inventory_.erase(inventory_.begin() +
                                     static_cast<std::ptrdiff_t>(index));
                    selectedMenuItem_ =
                        std::min(selectedMenuItem_,
                                 std::max(static_cast<int>(inventory_.size()) - 1, 0));
                }
                equipment_.push_back(std::move(item));
                ApplyEquipmentBonuses();
                SaveGame();
                ShowMessage("Equipment updated.", Color{149, 234, 177, 255});
                return;
            }

            if (IsKeyPressed(KEY_U))
            {
                if (inventory_[index].value("type", std::string{}) == "Potion")
                {
                    UsePotion(index);
                    selectedMenuItem_ =
                        std::min(selectedMenuItem_,
                                 std::max(static_cast<int>(inventory_.size()) - 1, 0));
                }
                else
                {
                    ShowMessage("Select a potion to use it.",
                                Color{240, 176, 146, 255});
                }
                return;
            }

            if (IsKeyPressed(KEY_PAGE_UP) && index > 0)
            {
                std::swap(inventory_[index], inventory_[index - 1]);
                --selectedMenuItem_;
                SaveGame();
                return;
            }
            if (IsKeyPressed(KEY_PAGE_DOWN) && index + 1 < inventory_.size())
            {
                std::swap(inventory_[index], inventory_[index + 1]);
                ++selectedMenuItem_;
                SaveGame();
                return;
            }
        }
        else if (storagePane_ == 1 && !storage_.empty() &&
                 IsKeyPressed(KEY_ENTER))
        {
            if (inventory_.size() >= static_cast<std::size_t>(
                                         balance_["progression"]["inventoryLimit"]
                                             .get<int>()))
            {
                ShowMessage("Inventory is full. Make room before withdrawing items.",
                            Color{240, 176, 146, 255});
                return;
            }
            const std::size_t index =
                static_cast<std::size_t>(selectedMenuItem_);
            AddToInventory(storage_[index]);
            storage_.erase(storage_.begin() +
                           static_cast<std::ptrdiff_t>(index));
            selectedMenuItem_ =
                std::min(selectedMenuItem_,
                         std::max(static_cast<int>(storage_.size()) - 1, 0));
            SaveGame();
            ShowMessage("Item moved to Inventory.", Color{149, 234, 177, 255});
            return;
        }
        return;
    }

    if (panel_ == Panel::GemShop)
    {
        const auto& packages = balance_["gemStore"]["packages"];
        selectedMenuItem_ = std::clamp(
            selectedMenuItem_, 0, static_cast<int>(packages.size()) - 1);
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE))
        {
            panel_ = Panel::Inventory;
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int panelWidth = 730;
            const int panelHeight = 570;
            const int x = GetScreenWidth() / 2 - panelWidth / 2;
            const int y = GetScreenHeight() / 2 - panelHeight / 2;
            const Vector2 mouse = GetMousePosition();
            for (std::size_t index = 0; index < packages.size(); ++index)
            {
                const Rectangle card{
                    static_cast<float>(x + 34),
                    static_cast<float>(y + 112 + static_cast<int>(index) * 94),
                    662.0F, 78.0F};
                if (CheckCollisionPointRec(mouse, card))
                {
                    selectedMenuItem_ = static_cast<int>(index);
                    break;
                }
            }
        }

        if (IsKeyPressed(KEY_ENTER))
        {
            if (balance_["gemStore"].value("mode", std::string{}) !=
                "offline_demo")
            {
                ShowMessage("Gem checkout is unavailable until the backend is connected.",
                            Color{240, 176, 146, 255});
                return;
            }
            const nlohmann::json& package =
                packages[static_cast<std::size_t>(selectedMenuItem_)];
            const int gems = package.at("gems").get<int>();
            if (gems > std::numeric_limits<int>::max() - gemBalance_)
            {
                ShowMessage("Gem balance limit reached.", Color{240, 176, 146, 255});
                return;
            }
            gemBalance_ += gems;
            SaveGame();
            ShowMessage(TextFormat(
                            "Demo top-up: +%i gems. No real payment was processed.",
                            gems),
                        Color{149, 224, 242, 255});
        }
        return;
    }

    if (panel_ == Panel::Inventory)
    {
        if (IsKeyPressed(KEY_G))
        {
            panel_ = Panel::GemShop;
            selectedMenuItem_ = 0;
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int panelWidth = 730;
            const int panelHeight = 570;
            const int x = GetScreenWidth() / 2 - panelWidth / 2;
            const int y = GetScreenHeight() / 2 - panelHeight / 2;
            const Rectangle topUpButton{
                static_cast<float>(x + 603), static_cast<float>(y + 22),
                95.0F, 34.0F};
            if (CheckCollisionPointRec(GetMousePosition(), topUpButton))
            {
                panel_ = Panel::GemShop;
                selectedMenuItem_ = 0;
                return;
            }
        }
        selectedMenuItem_ =
            std::clamp(selectedMenuItem_, 0,
                       std::max(static_cast<int>(inventory_.size()) - 1, 0));
        if (!inventory_.empty())
        {
            const std::array<int, 4> potionKeys{
                KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR};
            for (std::size_t slot = 0; slot < potionKeys.size(); ++slot)
            {
                if (!IsKeyPressed(potionKeys[slot]))
                {
                    continue;
                }
                const nlohmann::json& item =
                    inventory_[static_cast<std::size_t>(selectedMenuItem_)];
                if (item.value("type", std::string{}) != "Potion")
                {
                    ShowMessage("Only potions can be assigned to quick slots.",
                                Color{240, 176, 146, 255});
                }
                else
                {
                    quickPotionSlots_[slot] =
                        item.value("name", std::string{});
                    SaveGame();
                    ShowMessage(TextFormat("Potion assigned to slot %i.",
                                           static_cast<int>(slot + 1)),
                                Color{149, 234, 177, 255});
                }
                return;
            }
        }
        if (IsKeyPressed(KEY_ENTER) && !inventory_.empty())
        {
            const std::size_t index = static_cast<std::size_t>(selectedMenuItem_);
            nlohmann::json item = inventory_[index];
            const std::string type = item.value("type", std::string{});
            if (type == "Equipment")
            {
                const std::string slot = item.value("slot", std::string{});
                auto oldEquipment = std::find_if(
                    equipment_.begin(), equipment_.end(),
                    [&](const nlohmann::json& equipped)
                    { return equipped.value("slot", std::string{}) == slot; });
                if (oldEquipment != equipment_.end())
                {
                    AddToInventory(*oldEquipment);
                    equipment_.erase(oldEquipment);
                }
                equipment_.push_back(item);
                inventory_.erase(inventory_.begin() +
                                 static_cast<std::ptrdiff_t>(index));
                ApplyEquipmentBonuses();
                selectedMenuItem_ = 0;
                ShowMessage(TextFormat("Equipped %s.", item["name"].get<std::string>().c_str()),
                            GetRarityColor(item.value("rarity", std::string("Rare"))));
                SaveGame();
            }
            else if (type == "Potion")
            {
                UsePotion(index);
            }
            else if (type == "Material")
            {
                ShowMessage("Crafting materials are used for Reforge.", kGoldColor);
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE) && !inventory_.empty())
        {
            const std::size_t index = static_cast<std::size_t>(selectedMenuItem_);
            const std::string type = inventory_[index].value("type", std::string{});
            if (type != "Material")
            {
                gold_ += std::max(inventory_[index].value("price", 5) / 3, 1);
                if (GetItemStackCount(inventory_[index]) > 1)
                {
                    inventory_[index]["count"] =
                        GetItemStackCount(inventory_[index]) - 1;
                    inventory_[index].erase("amount");
                }
                else
                {
                    inventory_.erase(inventory_.begin() +
                                     static_cast<std::ptrdiff_t>(index));
                    selectedMenuItem_ = std::max(selectedMenuItem_ - 1, 0);
                }
                SaveGame();
                ShowMessage("One item sold to the Merchant.", kGoldColor);
            }
        }
        return;
    }

    if (panel_ == Panel::Shop)
    {
        const bool hasClassTicketOffer = selectedNpc_ == "Merchant";
        const int shopItemCount =
            static_cast<int>(kPotionNames.size()) + (hasClassTicketOffer ? 1 : 0);
        selectedMenuItem_ =
            std::clamp(selectedMenuItem_, 0, shopItemCount - 1);
        if (IsKeyPressed(KEY_ENTER))
        {
            if (hasClassTicketOffer &&
                selectedMenuItem_ == static_cast<int>(kPotionNames.size()))
            {
                const int price =
                    balance_["combat"].value("classChangeTicketGold", 250000);
                const bool ownsTicket = std::any_of(
                    inventory_.begin(), inventory_.end(),
                    [](const nlohmann::json& item)
                    {
                        return item.value("type", std::string{}) == "Service Ticket" &&
                               item.value("name", std::string{}) == "Class Change Ticket";
                    });
                if (player_.GetLevel() < balance_["progression"].value("maxLevel", 50))
                {
                    ShowMessage("Reach level 50 before buying a class-change ticket.",
                                Color{240, 176, 146, 255});
                }
                else if (!ownsTicket &&
                         inventory_.size() >= static_cast<std::size_t>(
                             balance_["progression"]["inventoryLimit"].get<int>()))
                {
                    ShowMessage("Inventory full. Sell or store items first.",
                                Color{247, 164, 128, 255});
                }
                else if (gold_ < price)
                {
                    ShowMessage("Not enough gold for a class-change ticket.",
                                Color{247, 164, 128, 255});
                }
                else
                {
                    gold_ -= price;
                    AddToInventory(nlohmann::json{
                        {"name", "Class Change Ticket"},
                        {"type", "Service Ticket"},
                        {"rarity", "Legend"},
                        {"count", 1},
                        {"price", price}});
                    ShowMessage("Class-change ticket purchased.",
                                Color{187, 207, 255, 255});
                    SaveGame();
                }
                return;
            }
            const std::string name =
                kPotionNames[static_cast<std::size_t>(selectedMenuItem_)];
            const int price =
                balance_["loot"]["potionPrices"].value(name, 35);
            const bool alreadyOwned = std::any_of(
                inventory_.begin(), inventory_.end(),
                [&](const nlohmann::json& item)
                {
                    return item.value("type", std::string{}) == "Potion" &&
                           item.value("name", std::string{}) == name;
                });
            if (!alreadyOwned &&
                inventory_.size() >= static_cast<std::size_t>(
                                         balance_["progression"]["inventoryLimit"].get<int>()))
            {
                ShowMessage("Inventory full. Sell or discard items first.",
                            Color{247, 164, 128, 255});
            }
            else if (gold_ < price)
            {
                ShowMessage("Not enough gold for this potion.", Color{247, 164, 128, 255});
            }
            else
            {
                gold_ -= price;
                AddToInventory(nlohmann::json{
                    {"name", name}, {"type", "Potion"}, {"rarity", "Rare"},
                    {"price", price}, {"count", 1}});
                ShowMessage(TextFormat("Purchased %s.", name.c_str()),
                            Color{155, 226, 173, 255});
                SaveGame();
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE) && !inventory_.empty())
        {
            panel_ = Panel::Inventory;
            selectedMenuItem_ = 0;
        }
        return;
    }

    if (panel_ == Panel::Upgrade)
    {
        if (IsKeyPressed(KEY_ENTER))
        {
            const int maxWeaponLevel =
                balance_["progression"].value("weaponMaxLevel", 25);
            if (upgradeLevel_ >= maxWeaponLevel)
            {
                ShowMessage("Weapon is max level. Ember Echo is active.",
                            Color{255, 190, 118, 255});
                return;
            }
            const int cost = balance_["loot"]["upgradeBasePrice"].get<int>() +
                             upgradeLevel_ * 55;
            if (gold_ < cost || materials_ < 1)
            {
                ShowMessage("Upgrade requires more gold and one crafting material.",
                            Color{250, 165, 129, 255});
            }
            else
            {
                gold_ -= cost;
                --materials_;
                ++upgradeLevel_;
                permanentAttackBonus_ += 4;
                SaveGame();
                if (upgradeLevel_ >= maxWeaponLevel)
                {
                    ShowMessage(
                        "Weapon reached level 25! Ember Echo passive unlocked.",
                        Color{255, 190, 118, 255});
                }
                else
                {
                    ShowMessage(TextFormat("Weapon upgraded to level %i (+%i ATK).",
                                           upgradeLevel_, permanentAttackBonus_),
                                Color{165, 229, 177, 255});
                }
            }
        }
        return;
    }

    if (panel_ == Panel::StatUpgrade)
    {
        selectedMenuItem_ = std::clamp(selectedMenuItem_, 0, 3);
        if (IsKeyPressed(KEY_ENTER))
        {
            static constexpr std::array<StatUpgrade, 4> upgrades{
                StatUpgrade::Attack, StatUpgrade::Defense,
                StatUpgrade::Health, StatUpgrade::Stamina};
            if (player_.SpendStatPoint(
                    upgrades[static_cast<std::size_t>(selectedMenuItem_)]))
            {
                SaveGame();
                ShowMessage(TextFormat("Stat upgraded. %i point(s) remaining.",
                                       player_.GetAvailableStatPoints()),
                            Color{165, 229, 177, 255});
            }
            else
            {
                ShowMessage("Earn stat points by leveling up.",
                            Color{240, 176, 146, 255});
            }
        }
        return;
    }

    if (panel_ == Panel::SkillTrainer)
    {
        selectedMenuItem_ = std::clamp(selectedMenuItem_, 0, 3);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int panelX = GetScreenWidth() / 2 - 730 / 2;
            const int panelY = GetScreenHeight() / 2 - 570 / 2;
            const Vector2 mouse = GetMousePosition();
            for (int index = 0; index < 4; ++index)
            {
                const Rectangle row{
                    static_cast<float>(panelX + 30),
                    static_cast<float>(panelY + 121 + index * 78),
                    665.0F, 66.0F};
                if (CheckCollisionPointRec(mouse, row))
                {
                    selectedMenuItem_ = index;
                    UpgradeSkill(static_cast<std::size_t>(index));
                    return;
                }
            }
        }
        if (IsKeyPressed(KEY_ENTER))
        {
            UpgradeSkill(static_cast<std::size_t>(selectedMenuItem_));
        }
        return;
    }

    if (panel_ == Panel::Equipment)
    {
        selectedEquipmentSlot_ =
            std::clamp(selectedEquipmentSlot_, 0,
                       std::max(static_cast<int>(kEquipmentSlots.size()) - 1, 0));
        if (IsKeyPressed(KEY_UP))
        {
            selectedEquipmentSlot_ = std::max(selectedEquipmentSlot_ - 1, 0);
        }
        if (IsKeyPressed(KEY_DOWN))
        {
            selectedEquipmentSlot_ = std::min(
                selectedEquipmentSlot_ + 1,
                static_cast<int>(kEquipmentSlots.size()) - 1);
        }
        const auto unequipSelected = [&]()
        {
            const std::string& slot =
                kEquipmentSlots[static_cast<std::size_t>(selectedEquipmentSlot_)];
            auto item = std::find_if(
                equipment_.begin(), equipment_.end(),
                [&](const nlohmann::json& equipped)
                { return equipped.value("slot", std::string{}) == slot; });
            if (item == equipment_.end())
            {
                ShowMessage(TextFormat("No %s equipped.", slot.c_str()),
                            Color{240, 176, 146, 255});
                return;
            }
            if (inventory_.size() >= static_cast<std::size_t>(
                                         balance_["progression"]["inventoryLimit"]
                                             .get<int>()))
            {
                ShowMessage("Inventory is full. Make room before unequipping.",
                            Color{240, 176, 146, 255});
                return;
            }
            AddToInventory(*item);
            equipment_.erase(item);
            ApplyEquipmentBonuses();
            SaveGame();
            ShowMessage(TextFormat("%s moved to Inventory.", slot.c_str()),
                        Color{149, 234, 177, 255});
        };

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int panelX = GetScreenWidth() / 2 - 730 / 2;
            const int panelY = GetScreenHeight() / 2 - 570 / 2;
            const Vector2 mouse = GetMousePosition();
            const Rectangle unequipButton{
                static_cast<float>(panelX + 414),
                static_cast<float>(panelY + 455), 282.0F, 42.0F};
            if (CheckCollisionPointRec(mouse, unequipButton))
            {
                unequipSelected();
                return;
            }

            for (std::size_t slot = 0; slot < kEquipmentSlots.size(); ++slot)
            {
                const Rectangle rowBounds =
                    GetEquipmentPanelSlotBounds(panelX, panelY, slot);
                if (CheckCollisionPointRec(mouse, rowBounds))
                {
                    selectedEquipmentSlot_ = static_cast<int>(slot);
                    return;
                }
            }
        }

        if (IsKeyPressed(KEY_ENTER))
        {
            const std::string slot =
                kEquipmentSlots[static_cast<std::size_t>(selectedEquipmentSlot_)];
            const auto item = std::find_if(
                equipment_.begin(), equipment_.end(),
                [&](const nlohmann::json& equipped)
                { return equipped.value("slot", std::string{}) == slot; });
            if (item == equipment_.end())
            {
                ShowMessage(TextFormat("No %s equipped. Open Inventory to equip gear.",
                                       slot.c_str()),
                            Color{228, 206, 161, 255});
            }
            else
            {
                ShowMessage(TextFormat("%s: %s", slot.c_str(),
                                       item->value("name", std::string{}).c_str()),
                            GetRarityColor(item->value("rarity", std::string("Rare"))));
            }
        }
        if (IsKeyPressed(KEY_E) || IsKeyPressed(KEY_BACKSPACE))
        {
            unequipSelected();
        }
        if (IsKeyPressed(KEY_I))
        {
            panel_ = Panel::Inventory;
            selectedMenuItem_ = 0;
        }
        return;
    }

    if (panel_ == Panel::Reforge)
    {
        selectedMenuItem_ =
            std::clamp(selectedMenuItem_, 0,
                       std::max(static_cast<int>(inventory_.size()) - 1, 0));
        if (IsKeyPressed(KEY_ENTER) && !inventory_.empty())
        {
            const std::size_t index = static_cast<std::size_t>(selectedMenuItem_);
            const nlohmann::json oldItem = inventory_[index];
            if (oldItem.value("type", std::string{}) != "Equipment")
            {
                ShowMessage("Only equipment can be reforged.", Color{237, 172, 148, 255});
                return;
            }
            const int cost = balance_["loot"]["reforgeBasePrice"].get<int>() +
                             oldItem.value("price", 0) / 10;
            if (gold_ < cost || materials_ < 1)
            {
                ShowMessage("Reforge requires gold and one crafting material.",
                            Color{237, 172, 148, 255});
                return;
            }
            gold_ -= cost;
            --materials_;
            const std::string oldRarity =
                oldItem.value("rarity", std::string("Rare"));
            const std::string reforgeSource =
                "reforge-" + Lowercase(oldRarity);
            nlohmann::json reforged = GenerateItem(reforgeSource.c_str());
            reforged["rarity"] = oldRarity;
            reforged["slot"] = oldItem.value("slot", std::string("Weapon"));
            reforged["name"] =
                reforged["rarity"].get<std::string>() + " Reforged " +
                reforged["slot"].get<std::string>();
            reforged["price"] = oldItem.value("price", 40);
            inventory_[index] = std::move(reforged);
            SaveGame();
            ShowMessage("Reforge complete. Stat rolls changed; rarity preserved.",
                        Color{201, 176, 248, 255});
        }
        return;
    }

    if (panel_ == Panel::Guide && IsKeyPressed(KEY_ENTER))
    {
        panel_ = Panel::MapSelect;
        selectedMenuItem_ = 0;
    }
}

void Game::TravelToSelectedExpedition()
{
    if (selectedMenuItem_ == 0)
    {
        EnterMap(WorldId::Tutorial);
        return;
    }

    const std::size_t mapIndex =
        static_cast<std::size_t>(selectedMenuItem_ - 1);
    if (!mapUnlocked_[mapIndex])
    {
        ShowMessage("Defeat the previous map's boss to unlock this expedition.",
                    Color{246, 166, 132, 255});
        return;
    }
    EnterMap(GetWorldFromId(kMapIds[mapIndex]));
}

std::vector<WorldId> Game::GetPortalDestinations() const
{
    std::vector<WorldId> destinations{WorldId::Town};
    if (currentWorld_ != WorldId::Tutorial)
    {
        destinations.push_back(WorldId::Tutorial);
    }
    for (std::size_t index = 0; index < mapUnlocked_.size(); ++index)
    {
        const WorldId destination = GetWorldFromId(kMapIds[index]);
        if (mapUnlocked_[index] && destination != currentWorld_)
        {
            destinations.push_back(destination);
        }
    }
    if (bossesCompleted_[2] && currentWorld_ != WorldId::Tower)
    {
        destinations.push_back(WorldId::Tower);
    }
    return destinations;
}

void Game::TravelToSelectedPortal()
{
    const std::vector<WorldId> destinations = GetPortalDestinations();
    if (selectedMenuItem_ < 0 ||
        static_cast<std::size_t>(selectedMenuItem_) >= destinations.size())
    {
        throw std::logic_error("Selected portal destination is no longer available.");
    }

    const WorldId destination =
        destinations[static_cast<std::size_t>(selectedMenuItem_)];
    if (destination == WorldId::Fortress && !mapUnlocked_[1])
    {
        ShowMessage("Defeat the Ruins boss to unlock the Fortress.",
                    Color{246, 166, 132, 255});
        return;
    }
    if (destination == WorldId::Kingdom && !mapUnlocked_[2])
    {
        ShowMessage("Defeat the Fortress boss to unlock the Kingdom.",
                    Color{246, 166, 132, 255});
        return;
    }
    EnterMap(destination);
}

void Game::UsePotion(std::size_t index)
{
    if (index >= inventory_.size())
    {
        return;
    }
    const std::string potion = inventory_[index].value("name", std::string{});
    if (potion == "Health Potion")
    {
        if (player_.GetHealth() >= player_.GetMaxHealth())
        {
            ShowMessage("Your health is already full.", Color{237, 205, 153, 255});
            return;
        }
        player_.Heal(65);
    }
    else if (potion == "Stamina Potion")
    {
        if (player_.GetStamina() >= player_.GetMaxStamina())
        {
            ShowMessage("Your stamina is already full.", Color{237, 205, 153, 255});
            return;
        }
        player_.RestoreStamina(60.0F);
    }
    else
    {
        const bool attackBuff = potion == "Attack Potion";
        const bool defenseBuff = potion == "Defense Potion";
        const bool speedBuff = potion == "Speed Potion";
        const bool fireBuff = potion == "Fire Damage Potion";
        const std::string effectId =
            potion == "Attack Potion"       ? "attack_up"
            : potion == "Defense Potion"    ? "defense_up"
            : potion == "Speed Potion"      ? "speed_up"
            : potion == "Fire Damage Potion" ? "fire_damage_up"
            : potion == "Burn Potion"       ? "burn"
            : potion == "Poison Potion"     ? "poison"
            : potion == "Slow Potion"       ? "slow"
            : potion == "Weakness Potion"   ? "weakness"
                                            : "defense_break";
        if (attackBuff || defenseBuff || speedBuff || fireBuff)
        {
            const auto definition = std::find_if(
                balance_["statusEffects"].begin(), balance_["statusEffects"].end(),
                [&](const nlohmann::json& effect)
                { return effect.value("id", std::string{}) == effectId; });
            if (definition == balance_["statusEffects"].end())
            {
                throw std::runtime_error("Potion refers to an undefined status effect: " +
                                         effectId);
            }
            player_.ApplyEffect(StatusEffect{
                effectId, definition->at("name").get<std::string>(),
                definition->at("durationSeconds").get<float>(),
                definition->at("value").get<float>(),
                1.0F, 1.0F, false, true});
        }
        else
        {
            Enemy* target = nullptr;
            float nearestDistance = 285.0F;
            for (Enemy& enemy : enemies_)
            {
                if (!enemy.alive || !enemy.active)
                {
                    continue;
                }
                const float distance = Length(Subtract(enemy.position, player_.GetPosition()));
                if (distance < nearestDistance)
                {
                    nearestDistance = distance;
                    target = &enemy;
                }
            }
            if (target == nullptr)
            {
                ShowMessage("No enemy is close enough for this potion.",
                            Color{240, 178, 153, 255});
                return;
            }
            const auto definition = std::find_if(
                balance_["statusEffects"].begin(), balance_["statusEffects"].end(),
                [&](const nlohmann::json& effect)
                { return effect.value("id", std::string{}) == effectId; });
            if (definition == balance_["statusEffects"].end())
            {
                throw std::runtime_error("Potion refers to an undefined status effect: " +
                                         effectId);
            }
            ApplyEnemyEffect(*target, effectId,
                             definition->at("durationSeconds").get<float>(),
                             definition->at("value").get<float>());
        }
    }

    const int stackCount = GetItemStackCount(inventory_[index]);
    if (stackCount > 1)
    {
        inventory_[index]["count"] = stackCount - 1;
        inventory_[index].erase("amount");
    }
    else
    {
        inventory_.erase(inventory_.begin() + static_cast<std::ptrdiff_t>(index));
    }
    ShowMessage(TextFormat("%s used.", potion.c_str()),
                Color{161, 228, 177, 255});
    SaveGame();
}

void Game::ShowMessage(std::string message, Color color)
{
    message_ = std::move(message);
    messageColor_ = color;
    messageTimer_ = 3.5F;
}

void Game::Draw() const
{
    if (screen_ == Screen::Title)
    {
        DrawTitleScreen();
        return;
    }
    if (screen_ == Screen::Victory)
    {
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(),
                               Color{28, 34, 56, 255}, Color{15, 19, 29, 255});
        DrawTextCentered("THE KINGDOM IS FREE", GetScreenWidth() / 2, 236,
                         40, kGoldColor);
        DrawTextCentered("The three great bosses have fallen.", GetScreenWidth() / 2,
                         306, 22, RAYWHITE);
        DrawTextCentered(TextFormat("Level %i  |  %i bosses defeated  |  %i gold",
                                    player_.GetLevel(), totalBossesDefeated_, gold_),
                         GetScreenWidth() / 2, 356, 20, Color{195, 207, 224, 255});
        DrawTextCentered("ENTER  Return to Town          ESC  Main menu",
                         GetScreenWidth() / 2, 454, 19, Color{211, 204, 178, 255});
        return;
    }

    BeginMode2D(camera_);
    DrawWorld();
    DrawFloatingText();
    EndMode2D();

    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(),
                           Color{0, 0, 0, 30}, Color{0, 0, 0, 90});

    DrawPlayerHud();
    DrawMinimap();
    if (currentWorld_ == WorldId::Tutorial)
    {
        DrawTutorialGuide();
    }

    if (messageTimer_ > 0.0F && panel_ == Panel::None)
    {
        const int width = std::min(850, MeasureUiText(message_.c_str(), 18) + 56);
        const int x = GetScreenWidth() / 2 - width / 2;
        const int y = GetScreenHeight() - 105;
        DrawRectangleRounded(Rectangle{static_cast<float>(x), static_cast<float>(y),
                                       static_cast<float>(width), 42.0F},
                             0.22F, 8, Color{18, 23, 33, 230});
        DrawRectangleRoundedLinesEx(
            Rectangle{static_cast<float>(x), static_cast<float>(y),
                      static_cast<float>(width), 42.0F},
            0.22F, 8, 1.5F, Color{messageColor_.r, messageColor_.g,
                                  messageColor_.b, 170});
        DrawTextCentered(message_.c_str(), GetScreenWidth() / 2, y + 12, 18,
                         messageColor_);
    }

    if (phaseTransitionTimer_ > 0.0F)
    {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                      Color{70, 21, 38,
                            static_cast<unsigned char>(std::clamp(
                                static_cast<int>(phaseTransitionTimer_ * 46.0F),
                                0, 100))});
        DrawTextCentered("PHASE TRANSITION", GetScreenWidth() / 2,
                         GetScreenHeight() / 2 - 15, 34,
                         Color{255, 176, 161, 245});
    }

    if (panel_ != Panel::None)
    {
        DrawPanel();
    }
}

void Game::DrawTitleScreen() const
{
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(),
                           Color{33, 48, 66, 255}, Color{18, 22, 33, 255});
    for (int index = 0; index < 7; ++index)
    {
        const int x = (index * 197 + 68) % GetScreenWidth();
        const int y = 425 + (index % 3) * 34;
        DrawCircle(x, y, static_cast<float>(23 + index % 4 * 9),
                   Color{60, 83, 92, 76});
    }

    DrawTextCentered("PIXEL GAME", GetScreenWidth() / 2, 44,
                     20, Color{171, 205, 219, 255});
    DrawTextCentered("KINGDOMS OF EMBER", GetScreenWidth() / 2, 90,
                     43, Color{250, 226, 174, 255});
    DrawTextCentered(
        titleView_ == TitleView::ClassSelect
            ? "Choose a class. Fight through three kingdoms. Break the crown."
            : "Create an account or log in to sync your journey.",
        GetScreenWidth() / 2, 151, 17, Color{197, 207, 217, 255});

    const auto drawButton = [this](Rectangle bounds, const char* label, Color color)
    {
        DrawRectangleRounded(bounds, 0.16F, 7, Color{34, 45, 61, 245});
        DrawRectangleRoundedLinesEx(bounds, 0.16F, 7, 1.5F, color);
        DrawTextCentered(label, static_cast<int>(bounds.x + bounds.width / 2.0F),
                         static_cast<int>(bounds.y + bounds.height / 2.0F - 8.0F),
                         17, color);
    };

    if (titleView_ == TitleView::MainMenu)
    {
        const int menuX = GetScreenWidth() / 2 - 210;
        const int menuY = 280;
        drawButton(Rectangle{static_cast<float>(menuX), static_cast<float>(menuY),
                             420.0F, 54.0F},
                   "NEW GAME", Color{244, 214, 153, 255});
        drawButton(Rectangle{static_cast<float>(menuX), static_cast<float>(menuY + 66),
                             420.0F, 54.0F},
                   saveFound_ ? "CONTINUE" : "CONTINUE  -  NO SAVE",
                   saveFound_ ? Color{164, 226, 180, 255}
                              : Color{132, 142, 155, 255});
        drawButton(Rectangle{static_cast<float>(menuX), static_cast<float>(menuY + 132),
                             205.0F, 48.0F},
                   "LOGIN", Color{170, 209, 244, 255});
        drawButton(Rectangle{static_cast<float>(menuX + 215),
                             static_cast<float>(menuY + 132), 205.0F, 48.0F},
                   "REGISTER", Color{194, 171, 242, 255});
        DrawTextCentered("New Game and Continue are available offline.",
                         GetScreenWidth() / 2, 505, 14,
                         Color{184, 197, 211, 255});
        if (messageTimer_ > 0.0F)
        {
            DrawTextCentered(message_.c_str(), GetScreenWidth() / 2, 565,
                             15, messageColor_);
        }
        return;
    }

    if (titleView_ == TitleView::Login || titleView_ == TitleView::Register)
    {
        const int formX = GetScreenWidth() / 2 - 235;
        const int formY = 195;
        const int fieldCount = titleView_ == TitleView::Register ? 3 : 2;
        const Rectangle formBounds{static_cast<float>(formX),
                                   static_cast<float>(formY), 470.0F,
                                   fieldCount == 3 ? 390.0F : 330.0F};
        DrawRectangleRounded(formBounds, 0.07F, 8, Color{22, 30, 44, 247});
        DrawRectangleRoundedLinesEx(formBounds, 0.07F, 8, 2.0F,
                                    Color{115, 143, 172, 255});
        DrawTextCentered(titleView_ == TitleView::Register
                             ? "CREATE ACCOUNT"
                             : "LOGIN",
                         GetScreenWidth() / 2, formY + 24, 22,
                         Color{246, 222, 177, 255});
        const std::array<const char*, 3> labels{
            "Username", "Password", "Confirm password"};
        const std::array<const std::string*, 3> values{
            &accountUsername_, &accountPassword_, &accountPasswordConfirm_};
        for (int field = 0; field < fieldCount; ++field)
        {
            const int fieldY = formY + 99 + field * 62;
            DrawUiText(labels[static_cast<std::size_t>(field)],
                     formX + 18, fieldY - 18, 12,
                     Color{184, 198, 212, 255});
            const Rectangle fieldBounds{static_cast<float>(formX + 16),
                                        static_cast<float>(fieldY),
                                        438.0F, 43.0F};
            DrawRectangleRounded(fieldBounds, 0.12F, 5,
                                 Color{15, 21, 32, 255});
            DrawRectangleRoundedLinesEx(
                fieldBounds, 0.12F, 5, 1.5F,
                accountFieldFocus_ == field
                    ? Color{235, 196, 124, 255}
                    : Color{79, 96, 116, 255});
            std::string shown = *values[static_cast<std::size_t>(field)];
            if (field > 0)
            {
                shown.assign(shown.size(), '*');
            }
            if (shown.empty())
            {
                shown = "Click to type...";
            }
            DrawUiText(shown.c_str(), formX + 29, fieldY + 13, 14,
                     values[static_cast<std::size_t>(field)]->empty()
                         ? Color{118, 132, 150, 255}
                         : RAYWHITE);
        }
        const int buttonY = formY + (fieldCount == 3 ? 315 : 253);
        drawButton(Rectangle{static_cast<float>(formX + 16),
                             static_cast<float>(buttonY), 210.0F, 46.0F},
                   titleView_ == TitleView::Register
                       ? "CREATE ACCOUNT"
                       : "LOG IN",
                   Color{164, 226, 180, 255});
        drawButton(Rectangle{static_cast<float>(formX + 244),
                             static_cast<float>(buttonY), 210.0F, 46.0F},
                   "BACK", Color{198, 207, 217, 255});
        DrawTextCentered(
                         titleView_ == TitleView::Register
                             ? "Password must be 6-128 characters."
                             : "Your save is synced to your account.",
                         GetScreenWidth() / 2, formY + (fieldCount == 3 ? 372 : 312),
                         11, Color{181, 193, 207, 255});
        return;
    }

    const int cardWidth = std::min((GetScreenWidth() - 100) / 3, 300);
    const int gap = 18;
    const int totalWidth = cardWidth * 3 + gap * 2;
    const int startX = GetScreenWidth() / 2 - totalWidth / 2;
    const std::array<PlayerClass, 3> classes{
        PlayerClass::Knight, PlayerClass::Lancer, PlayerClass::Tanker};
    const std::array<const char*, 3> keys{"1", "2", "3"};
    const std::array<Color, 3> classColors{
        Color{91, 161, 227, 255},
        Color{105, 213, 177, 255},
        Color{232, 159, 96, 255}};

    for (std::size_t index = 0; index < classes.size(); ++index)
    {
        const nlohmann::json& classData =
            balance_["classes"][GetClassId(classes[index])];
        const int x = startX + static_cast<int>(index) * (cardWidth + gap);
        constexpr int cardY = 218;
        constexpr int cardHeight = 293;
        const Rectangle card{static_cast<float>(x), cardY,
                             static_cast<float>(cardWidth),
                             static_cast<float>(cardHeight)};
        DrawRectangleRounded(card, 0.09F, 10, Color{23, 31, 44, 242});
        DrawRectangleRoundedLinesEx(card, 0.09F, 10, 2.0F, classColors[index]);
        DrawCircle(x + cardWidth / 2, cardY + 60, 28.0F,
                   Color{classColors[index].r, classColors[index].g,
                         classColors[index].b, 45});
        DrawCircle(x + cardWidth / 2, cardY + 54, 15.0F,
                   Color{255, 223, 180, 255});
        DrawRectangleRounded(
            Rectangle{static_cast<float>(x + cardWidth / 2 - 16), cardY + 68.0F,
                      32.0F, 39.0F},
            0.25F, 6, classColors[index]);

        DrawTextCentered(keys[index], x + cardWidth / 2, cardY + 118,
                         15, classColors[index]);
        DrawTextCentered(classData.at("name").get<std::string>().c_str(),
                         x + cardWidth / 2, cardY + 143, 22, RAYWHITE);
        DrawTextCentered(classData.at("skill").get<std::string>().c_str(),
                         x + cardWidth / 2, cardY + 177, 14,
                         Color{230, 202, 147, 255});
        DrawTextCentered(TextFormat("HP %i     ATK %i",
                                    classData.at("health").get<int>(),
                                    classData.at("attack").get<int>()),
                         x + cardWidth / 2, cardY + 207, 15, RAYWHITE);
        DrawTextCentered(TextFormat("DEF %i     RANGE %i",
                                    classData.at("defense").get<int>(),
                                    classData.at("range").get<int>()),
                         x + cardWidth / 2, cardY + 234, 15,
                         Color{200, 209, 221, 255});
        const nlohmann::json& passive = classData.at("passive");
        DrawTextCentered(TextFormat("PASSIVE: %s",
                                    passive.at("name").get<std::string>().c_str()),
                         x + cardWidth / 2, cardY + 258, 11,
                         Color{247, 219, 160, 255});
        DrawTextCentered(passive.at("description").get<std::string>().c_str(),
                         x + cardWidth / 2, cardY + 277, 10,
                         Color{172, 187, 200, 255});
    }

    DrawTextCentered("Press 1, 2, or 3 to start   |   ESC Back",
                     GetScreenWidth() / 2, 563, 17,
                     Color{215, 220, 218, 255});
    if (messageTimer_ > 0.0F)
    {
        DrawTextCentered(message_.c_str(), GetScreenWidth() / 2, 603,
                         15, messageColor_);
    }
}

void Game::DrawWorld() const
{
    map_.Draw(player_.GetLevel());

    if (currentWorld_ == WorldId::Town)
    {
        const Vector2 playerPosition = player_.GetPosition();
        for (const TownNpc& npc : map_.GetTownNpcs())
        {
            if (npc.service == TownService::ClassChange &&
                player_.GetLevel() < 50)
            {
                continue;
            }
            if (Length(Subtract(playerPosition, npc.position)) < 112.0F)
            {
                DrawUiText("E", static_cast<int>(npc.position.x + 13.0F),
                         static_cast<int>(npc.position.y - 38.0F), 17, RAYWHITE);
            }
        }
    }
    else if (bossRoomActive_)
    {
        if (bossDefeated_)
        {
            const Vector2 exit = map_.GetBossRoomExitPosition();
            if (Near(exit, 125.0F))
            {
                DrawUiText(towerRoomActive_
                             ? "E  Return to the tower lobby"
                             : "E  Return to the expedition",
                         static_cast<int>(exit.x - 105.0F),
                         static_cast<int>(exit.y - 72.0F), 15,
                         Color{222, 194, 255, 255});
            }
        }

        for (const BossPillar& pillar : bossPillars_)
        {
            if (!pillar.active)
            {
                continue;
            }
            DrawEllipse(static_cast<int>(pillar.position.x),
                        static_cast<int>(pillar.position.y + 26.0F),
                        29.0F, 10.0F, Color{0, 0, 0, 105});
            DrawRectangleRounded(
                Rectangle{pillar.position.x - 18.0F,
                          pillar.position.y - 34.0F, 36.0F, 62.0F},
                0.16F, 5, Color{72, 122, 151, 255});
            DrawRectangleRounded(
                Rectangle{pillar.position.x - 11.0F,
                          pillar.position.y - 46.0F, 22.0F, 18.0F},
                0.22F, 5, Color{133, 207, 238, 255});
            DrawCircleV(pillar.position, 7.0F,
                        Color{180, 235, 255, 230});
            DrawHealthBar(
                Rectangle{pillar.position.x - 28.0F,
                          pillar.position.y - 58.0F, 56.0F, 6.0F},
                static_cast<float>(pillar.health) /
                    static_cast<float>(pillar.maxHealth),
                Color{110, 201, 246, 255});
            DrawUiText("WARD", static_cast<int>(pillar.position.x - 17.0F),
                     static_cast<int>(pillar.position.y + 31.0F), 9,
                     Color{184, 223, 239, 255});
        }
    }
    else if (currentWorld_ == WorldId::Tower)
    {
        const Vector2 entrance = map_.GetTowerEntrancePosition();
        const Vector2 board = map_.GetTowerLeaderboardPosition();
        DrawCircleV(entrance, 63.0F, Color{203, 112, 224, 55});
        DrawCircleLines(static_cast<int>(entrance.x),
                        static_cast<int>(entrance.y), 63.0F,
                        Color{230, 163, 245, 225});
        DrawCircleV(board, 13.0F, Color{255, 219, 151, 255});
        if (Near(entrance, 162.0F))
        {
            if (highestTowerFloor_ < 25)
            {
                DrawUiText(
                    TextFormat("E  Challenge floor %i", highestTowerFloor_ + 1),
                    static_cast<int>(entrance.x - 90.0F),
                    static_cast<int>(entrance.y + 82.0F), 15,
                    Color{242, 196, 245, 255});
            }
            else
            {
                DrawUiText("TOWER CONQUERED",
                           static_cast<int>(entrance.x - 77.0F),
                           static_cast<int>(entrance.y + 82.0F), 15, kGoldColor);
            }
        }
        if (Near(board, 125.0F))
        {
            DrawUiText("E  View the rankings",
                       static_cast<int>(board.x - 75.0F),
                       static_cast<int>(board.y + 88.0F), 14, RAYWHITE);
        }
        const std::size_t visibleEntries =
            std::min<std::size_t>(towerLeaderboard_.size(), 3);
        for (std::size_t index = 0; index < visibleEntries; ++index)
        {
            const nlohmann::json& record = towerLeaderboard_[index];
            DrawUiText(
                TextFormat("%i. %s  -  Floor %i",
                           static_cast<int>(index + 1),
                           record.value("username", std::string("Adventurer")).c_str(),
                           record.value("floor", 0)),
                static_cast<int>(board.x - 112.0F),
                static_cast<int>(board.y - 42.0F +
                                 static_cast<float>(index) * 23.0F),
                11, Color{255, 232, 191, 255});
        }
    }
    else
    {
        const Vector2 playerPosition = player_.GetPosition();
        const int mapIndex = GetCurrentMapIndex();
        const auto chestPositions = map_.GetChestPositions();
        std::size_t nearestChest = chestPositions.size();
        float nearestDistance = 92.0F;
        for (std::size_t chest = 0; chest < chestPositions.size(); ++chest)
        {
            const Vector2 position = chestPositions[chest];
            const bool claimed =
                mapIndex >= 0 &&
                chestClaimed_[static_cast<std::size_t>(mapIndex)][chest];
            if (claimed)
            {
                continue;
            }
            DrawRectangleRounded(Rectangle{position.x - 20.0F,
                                           position.y - 15.0F,
                                           40.0F, 32.0F},
                                 0.12F, 5, Color{158, 96, 48, 255});
            DrawRectangle(static_cast<int>(position.x - 19.0F),
                          static_cast<int>(position.y - 15.0F), 38, 7,
                          Color{233, 187, 87, 255});
            DrawRectangleLines(static_cast<int>(position.x - 20.0F),
                               static_cast<int>(position.y - 15.0F),
                               40, 32, Color{255, 222, 141, 255});

            const float distance =
                Length(Subtract(playerPosition, position));
            if (distance < nearestDistance)
            {
                nearestDistance = distance;
                nearestChest = chest;
            }
        }
        if (nearestChest < chestPositions.size())
        {
            const Vector2 position = chestPositions[nearestChest];
            DrawUiText("E  Open chest", static_cast<int>(position.x - 53.0F),
                     static_cast<int>(position.y - 36.0F), 14, RAYWHITE);
        }

        if (eliteAvailable_)
        {
            const Vector2 room = map_.GetEliteRoomPosition();
            DrawCircleV(room, 42.0F, Color{255, 168, 93, 44});
            DrawCircleLines(static_cast<int>(room.x), static_cast<int>(room.y),
                            45.0F, Color{255, 180, 104, 210});
            if (Near(room, 134.0F))
            {
                DrawUiText("E  Challenge the Elite", static_cast<int>(room.x - 78.0F),
                         static_cast<int>(room.y - 70.0F), 15,
                         Color{255, 206, 152, 255});
            }
        }

        if (HasDefeatedEliteOnCurrentMap() && !bossDefeated_)
        {
            const Vector2 room = map_.GetBossRoomPosition();
            DrawCircleV(room, 44.0F, Color{215, 116, 135, 47});
            DrawCircleLines(static_cast<int>(room.x), static_cast<int>(room.y),
                            48.0F, Color{245, 158, 164, 220});
            if (!bossActive_ && Near(room, 149.0F))
            {
                DrawUiText("E  Enter the Boss Room", static_cast<int>(room.x - 85.0F),
                         static_cast<int>(room.y - 70.0F), 15,
                         Color{255, 197, 191, 255});
            }
        }

    }

    DrawEnemies();
    const Texture2D playerSkin =
        selectedGraphicIndex_ >= 0 &&
                selectedGraphicIndex_ <
                    static_cast<int>(downloadedGraphics_.size())
            ? downloadedGraphics_[static_cast<std::size_t>(
                  selectedGraphicIndex_)]
                  .texture
            : Texture2D{};
    player_.Draw(playerSkin);

    if (currentWorld_ == WorldId::Kingdom && bossesCompleted_[2] &&
        !bossRoomActive_)
    {
        const Vector2 towerGate = map_.GetBossRoomPosition();
        DrawCircleV(towerGate, 55.0F, Color{191, 89, 220, 75});
        DrawCircleLines(static_cast<int>(towerGate.x),
                        static_cast<int>(towerGate.y), 58.0F,
                        Color{234, 161, 246, 255});
        if (Near(towerGate, 145.0F))
        {
            DrawUiText("E  Enter the Tower of Trials",
                       static_cast<int>(towerGate.x - 105.0F),
                       static_cast<int>(towerGate.y - 77.0F), 15,
                       Color{239, 189, 248, 255});
        }
    }

    if (currentWorld_ != WorldId::Town && !bossRoomActive_)
    {
        const auto portals = map_.GetPortalPositions();
        for (std::size_t index = 0; index < portals.size(); ++index)
        {
            if (Near(portals[index], 128.0F))
            {
                DrawUiText("E  Choose destination",
                           static_cast<int>(portals[index].x - 79.0F),
                           static_cast<int>(portals[index].y - 88.0F), 14,
                           Color{245, 230, 190, 255});
            }
        }
    }
    else if (currentWorld_ == WorldId::Town &&
             Near(map_.GetTownNpcs()[6].position, 100.0F))
    {
        DrawUiText("E  Choose Expedition", 741, 446, 15, RAYWHITE);
    }
}

void Game::DrawTown() const
{
    map_.Draw(player_.GetLevel());
}

void Game::DrawEnemies() const
{
    for (const Enemy& enemy : enemies_)
    {
        if (!enemy.alive || !enemy.active)
        {
            continue;
        }

        const Color base = GetEnemyColor(enemy);
        const Color body =
            enemy.hitFlash > 0.0F ? Color{250, 248, 232, 255} : base;
        const float radius = enemy.boss ? 37.0F + static_cast<float>(enemy.phase) * 3.0F
                                        : enemy.elite ? 25.0F : 17.0F;
        const Vector2 lookOffset{enemy.facing.x * radius * 0.12F,
                                 enemy.facing.y * radius * 0.12F};
        DrawEllipse(static_cast<int>(enemy.position.x),
                    static_cast<int>(enemy.position.y + radius * 0.72F),
                    radius * 1.16F, radius * 0.42F, Color{0, 0, 0, 77});
        if (enemy.boss && IsBossShielded())
        {
            DrawCircleV(enemy.position, radius + 17.0F,
                        Color{91, 198, 245, 37});
            DrawCircleLines(static_cast<int>(enemy.position.x),
                            static_cast<int>(enemy.position.y), radius + 17.0F,
                            Color{136, 220, 255, 225});
            DrawUiText("INVULNERABLE - DESTROY WARDS",
                     static_cast<int>(enemy.position.x - 115.0F),
                     static_cast<int>(enemy.position.y - radius - 51.0F), 11,
                     Color{170, 230, 255, 255});
        }
        if (enemy.boss && enemy.attackWindup > 0.0F)
        {
            const float attackRadius =
                balance_["combat"]["bossAttackRanges"]
                    [static_cast<std::size_t>(enemy.phase)]
                        .get<float>();
            DrawCircleV(enemy.position, attackRadius, Color{224, 79, 85, 32});
            DrawCircleLines(static_cast<int>(enemy.position.x),
                            static_cast<int>(enemy.position.y), attackRadius,
                            Color{247, 122, 116, 205});
            DrawUiText("WINDUP", static_cast<int>(enemy.position.x - 22.0F),
                     static_cast<int>(enemy.position.y - radius - 74.0F), 11,
                     Color{255, 204, 154, 255});
        }
        else if (enemy.boss && enemy.lowHealthAbilityTriggered &&
                 enemy.name == "Dark Sovereign")
        {
            DrawCircleV(enemy.position, 118.0F, Color{255, 154, 83, 52});
            DrawCircleLines(static_cast<int>(enemy.position.x),
                            static_cast<int>(enemy.position.y), 118.0F,
                            Color{255, 182, 104, 210});
        }

        if (enemy.trainingDummy)
        {
            DrawRectangleRounded(
                Rectangle{enemy.position.x - 15.0F,
                          enemy.position.y - 25.0F, 30.0F, 45.0F},
                0.15F, 5, Color{93, 61, 43, 255});
            DrawCircleV(enemy.position, radius + 2.0F,
                        Color{177, 119, 72, 255});
            DrawCircleV(enemy.position, radius - 4.0F,
                        Color{227, 193, 142, 255});
            DrawCircleLines(static_cast<int>(enemy.position.x),
                            static_cast<int>(enemy.position.y), radius - 9.0F,
                            Color{157, 75, 67, 255});
            DrawCircleLines(static_cast<int>(enemy.position.x),
                            static_cast<int>(enemy.position.y), radius - 2.0F,
                            Color{157, 75, 67, 255});
        }
        else if (enemy.name.find("Slime") != std::string::npos)
        {
            DrawEllipse(static_cast<int>(enemy.position.x),
                        static_cast<int>(enemy.position.y + 4.0F),
                        radius, radius * 0.75F, Color{32, 65, 83, 255});
            DrawEllipse(static_cast<int>(enemy.position.x),
                        static_cast<int>(enemy.position.y),
                        radius * 0.91F, radius * 0.72F, body);
            DrawCircleV(Vector2{enemy.position.x - radius * 0.34F +
                                    lookOffset.x,
                                enemy.position.y - radius * 0.06F +
                                    lookOffset.y},
                        radius * 0.14F, RAYWHITE);
            DrawCircleV(Vector2{enemy.position.x + radius * 0.31F +
                                    lookOffset.x,
                                enemy.position.y - radius * 0.06F +
                                    lookOffset.y},
                        radius * 0.14F, RAYWHITE);
            DrawCircleV(Vector2{enemy.position.x - radius * 0.33F +
                                    lookOffset.x * 1.5F,
                                enemy.position.y - radius * 0.02F +
                                    lookOffset.y * 1.5F},
                        radius * 0.07F, Color{23, 39, 55, 255});
            DrawCircleV(Vector2{enemy.position.x + radius * 0.32F +
                                    lookOffset.x * 1.5F,
                                enemy.position.y - radius * 0.02F +
                                    lookOffset.y * 1.5F},
                        radius * 0.07F, Color{23, 39, 55, 255});
        }
        else if (enemy.boss)
        {
            DrawCircleV(enemy.position, radius, Color{45, 39, 57, 255});
            DrawCircleV(enemy.position, radius * 0.8F, body);
            DrawTriangle(
                Vector2{enemy.position.x - 21.0F, enemy.position.y - 24.0F},
                Vector2{enemy.position.x - 33.0F, enemy.position.y - 51.0F},
                Vector2{enemy.position.x - 9.0F, enemy.position.y - 39.0F},
                Color{231, 207, 161, 255});
            DrawTriangle(
                Vector2{enemy.position.x + 20.0F, enemy.position.y - 24.0F},
                Vector2{enemy.position.x + 34.0F, enemy.position.y - 48.0F},
                Vector2{enemy.position.x + 8.0F, enemy.position.y - 37.0F},
                Color{231, 207, 161, 255});
            DrawCircle(static_cast<int>(enemy.position.x - 10.0F),
                       static_cast<int>(enemy.position.y - 6.0F), 4.0F,
                       Color{255, 208, 156, 255});
            DrawCircle(static_cast<int>(enemy.position.x + 10.0F),
                       static_cast<int>(enemy.position.y - 6.0F), 4.0F,
                       Color{255, 208, 156, 255});
        }
        else
        {
            DrawRectangleRounded(Rectangle{enemy.position.x - radius * 0.7F,
                                           enemy.position.y - radius * 0.7F,
                                           radius * 1.4F, radius * 1.55F},
                                 0.2F, 5, Color{45, 48, 55, 255});
            DrawRectangleRounded(Rectangle{enemy.position.x - radius * 0.56F,
                                           enemy.position.y - radius * 0.78F,
                                           radius * 1.12F, radius * 1.28F},
                                 0.2F, 5, body);
            DrawCircle(static_cast<int>(enemy.position.x - radius * 0.2F +
                                        lookOffset.x),
                       static_cast<int>(enemy.position.y - radius * 0.17F +
                                        lookOffset.y),
                       enemy.elite ? 4.0F : 3.0F, RAYWHITE);
            DrawCircle(static_cast<int>(enemy.position.x + radius * 0.2F +
                                        lookOffset.x),
                       static_cast<int>(enemy.position.y - radius * 0.17F +
                                        lookOffset.y),
                       enemy.elite ? 4.0F : 3.0F, RAYWHITE);
            DrawRectanglePro(
                Rectangle{enemy.position.x, enemy.position.y + radius * 0.1F,
                          radius * 1.6F, enemy.elite ? 6.0F : 4.0F},
                Vector2{0.0F, enemy.elite ? 3.0F : 2.0F},
                static_cast<float>(std::sin(static_cast<float>(GetTime())) * 10.0F),
                Color{196, 203, 214, 255});
        }

        DrawHealthBar(
            Rectangle{enemy.position.x - radius - 5.0F,
                      enemy.position.y - radius - 16.0F,
                      radius * 2.0F + 10.0F, enemy.boss ? 8.0F : 5.0F},
            static_cast<float>(enemy.health) / static_cast<float>(enemy.maxHealth),
            enemy.elite || enemy.boss ? Color{224, 110, 124, 255}
                                      : Color{232, 94, 100, 255});

        const std::string name = enemy.elite ? "ELITE " + enemy.name : enemy.name;
        const int nameWidth = MeasureUiText(name.c_str(), enemy.boss ? 17 : 13);
        DrawUiText(name.c_str(), static_cast<int>(enemy.position.x) - nameWidth / 2,
                 static_cast<int>(enemy.position.y - radius - 34.0F),
                 enemy.boss ? 17 : 13,
                 enemy.boss ? Color{255, 217, 177, 255}
                            : enemy.elite ? Color{255, 191, 127, 255}
                                          : Color{240, 241, 232, 255});
        if (Length(Subtract(player_.GetPosition(), enemy.position)) < 180.0F)
        {
            const int textX = static_cast<int>(enemy.position.x) -
                              (MeasureUiText(GetEnemyStateText(enemy), 10) / 2);
            DrawUiText(GetEnemyStateText(enemy), textX,
                     static_cast<int>(enemy.position.y + radius + 18.0F),
                     10, Color{197, 207, 215, 255});
        }

        if (!enemy.effects.empty())
        {
            const StatusEffect& effect = enemy.effects.front();
            const std::string icon = effect.id == "burn" ? "BRN"
                                     : effect.id == "poison" ? "PSN"
                                     : effect.id == "slow" ? "SLW"
                                                           : "DEB";
            DrawUiText(icon.c_str(), static_cast<int>(enemy.position.x - 13.0F),
                     static_cast<int>(enemy.position.y + radius + 5.0F), 11,
                     Color{255, 217, 130, 255});
        }
    }
}

void Game::DrawHealthBar(Rectangle bounds, float fraction, Color color) const
{
    const float safeFraction = std::clamp(fraction, 0.0F, 1.0F);
    DrawRectangleRounded(bounds, 0.5F, 4, Color{24, 27, 36, 228});
    Rectangle fill = bounds;
    fill.width *= safeFraction;
    if (fill.width > 0.0F)
    {
        DrawRectangleRounded(fill, 0.5F, 4, color);
    }
}

Color Game::GetEnemyColor(const Enemy& enemy) const
{
    if (enemy.boss)
    {
        if (towerRoomActive_)
        {
            constexpr std::array<Color, 25> towerColors{{
                Color{208, 113, 91, 255}, Color{101, 185, 197, 255},
                Color{143, 147, 161, 255}, Color{127, 174, 224, 255},
                Color{220, 178, 83, 255}, Color{160, 114, 208, 255},
                Color{113, 157, 109, 255}, Color{184, 185, 198, 255},
                Color{213, 98, 105, 255}, Color{84, 142, 172, 255},
                Color{171, 135, 202, 255}, Color{225, 117, 75, 255},
                Color{118, 120, 151, 255}, Color{202, 162, 111, 255},
                Color{244, 211, 249, 255}, Color{171, 166, 197, 255},
                Color{232, 105, 67, 255}, Color{100, 177, 115, 255},
                Color{186, 196, 205, 255}, Color{118, 190, 219, 255},
                Color{121, 85, 148, 255}, Color{226, 189, 102, 255},
                Color{249, 205, 121, 255}, Color{96, 78, 123, 255},
                Color{253, 232, 251, 255}}};
            const std::size_t floorIndex = static_cast<std::size_t>(
                std::clamp(currentTowerFloor_ - 1, 0, 24));
            return towerColors[floorIndex];
        }
        return currentWorld_ == WorldId::Ruins
                   ? Color{135, 151, 163, 255}
               : currentWorld_ == WorldId::Fortress
                   ? Color{197, 160, 109, 255}
                   : Color{143, 111, 179, 255};
    }
    if (enemy.elite)
    {
        return Color{228, 143, 89, 255};
    }
    if (enemy.name.find("Red") != std::string::npos)
    {
        return Color{225, 97, 93, 255};
    }
    if (enemy.name.find("Blue") != std::string::npos)
    {
        return Color{75, 180, 227, 255};
    }
    if (enemy.name.find("Wolf") != std::string::npos)
    {
        return Color{160, 153, 134, 255};
    }
    if (enemy.name.find("Dark") != std::string::npos)
    {
        return Color{147, 111, 182, 255};
    }
    return Color{186, 179, 153, 255};
}

const char* Game::GetEnemyStateText(const Enemy& enemy) const
{
    return enemy.state.c_str();
}

void Game::DrawPlayerHud() const
{
    constexpr Rectangle panel{16.0F, 15.0F, 365.0F, 184.0F};
    DrawRectangleRounded(panel, 0.12F, 8, Color{18, 23, 34, 226});
    DrawRectangleRoundedLinesEx(panel, 0.12F, 8, 1.8F,
                                Color{110, 135, 161, 225});

    DrawUiText(TextFormat("%s   Lv.%i", player_.GetClassName(), player_.GetLevel()),
             30, 27, 19, RAYWHITE);
    DrawUiText(TextFormat("%i g", gold_), 246, 29, 16, kGoldColor);

    DrawUiText("HP", 30, 57, 13, Color{235, 215, 220, 255});
    DrawHealthBar(Rectangle{67.0F, 59.0F, 223.0F, 12.0F},
                  static_cast<float>(player_.GetHealth()) /
                      static_cast<float>(player_.GetMaxHealth()),
                  Color{223, 82, 94, 255});
    DrawUiText(TextFormat("%i / %i", player_.GetHealth(), player_.GetMaxHealth()),
             225, 75, 12, RAYWHITE);

    DrawUiText("ST", 30, 92, 13, Color{191, 228, 216, 255});
    DrawHealthBar(Rectangle{67.0F, 93.0F, 223.0F, 10.0F},
                  player_.GetStamina() / player_.GetMaxStamina(),
                  Color{71, 194, 153, 255});

    const bool maxLevel =
        player_.GetLevel() >= balance_["progression"].value("maxLevel", 50);
    DrawHealthBar(Rectangle{30.0F, 121.0F, 260.0F, 8.0F},
                  maxLevel
                      ? 1.0F
                      : static_cast<float>(player_.GetExperience()) /
                            static_cast<float>(player_.GetExperienceToNextLevel()),
                  Color{112, 165, 239, 255});
    DrawUiText(maxLevel
                   ? "EXP  MAX LEVEL"
                   : TextFormat("EXP  %i / %i", player_.GetExperience(),
                                player_.GetExperienceToNextLevel()),
               30, 134, 12, Color{203, 215, 234, 255});
    DrawUiText(TextFormat("ATK %i   DEF %i   CRIT %.0f%%",
                        player_.GetAttack() + permanentAttackBonus_,
                        player_.GetDefense(), player_.GetCriticalChance()),
             30, 153, 13, Color{222, 218, 195, 255});
    DrawUiText(TextFormat("TOTAL COMBAT POWER  %i", GetCombatPower()),
               30, 172, 13, Color{247, 215, 146, 255});
    DrawGemIcon(301, 159);
    DrawUiText(TextFormat("%i", gemBalance_), 314, 153, 13,
             Color{149, 224, 242, 255});

    const int leaderboardX = GetScreenWidth() - 68;
    constexpr int leaderboardY = 15;
    const Rectangle leaderboardButton{
        static_cast<float>(leaderboardX), static_cast<float>(leaderboardY),
        52.0F, 48.0F};
    DrawRectangleRounded(leaderboardButton, 0.2F, 6,
                         Color{35, 44, 60, 245});
    DrawRectangleRoundedLinesEx(leaderboardButton, 0.2F, 6, 1.4F,
                                Color{226, 190, 121, 255});
    DrawRectangle(leaderboardX + 11, 40, 5, 11, Color{185, 143, 78, 255});
    DrawRectangle(leaderboardX + 21, 33, 5, 18, Color{220, 178, 98, 255});
    DrawRectangle(leaderboardX + 31, 25, 5, 26, Color{255, 215, 126, 255});
    DrawUiText("RANK", leaderboardX + 7, 18, 9,
               Color{255, 226, 166, 255});

    const int effectStartX = 18;
    int effectIndex = 0;
    for (const StatusEffect& effect : player_.GetEffects())
    {
        const int x = effectStartX + effectIndex * 85;
        const Color effectColor = effect.beneficial
                                      ? Color{66, 122, 94, 232}
                                      : Color{147, 57, 70, 232};
        DrawRectangleRounded(Rectangle{static_cast<float>(x), 205.0F, 81.0F, 28.0F},
                             0.3F, 5, effectColor);
        DrawUiText(effect.name.c_str(), x + 5, 208, 10, RAYWHITE);
        DrawUiText(TextFormat("%.0fs", effect.remaining), x + 5, 221, 10,
                 Color{220, 228, 226, 255});
        ++effectIndex;
    }

    if (IsCombatMap())
    {
        const int enemyCount =
            balance_["world"]["normalEnemiesPerCombatMap"].get<int>();
        const int index = GetCurrentMapIndex();
        const bool eliteAlive = std::any_of(
            enemies_.begin(), enemies_.end(),
            [](const Enemy& enemy)
            { return enemy.elite && enemy.alive && enemy.active; });
        const char* progress = bossDefeated_
                                   ? "BOSS DEFEATED"
                               : bossActive_
                                   ? "BOSS ENCOUNTER"
                               : HasDefeatedEliteOnCurrentMap()
                                   ? "BOSS ROOM OPEN"
                               : eliteAlive
                                   ? "ELITE ACTIVE"
                               : eliteAvailable_
                                   ? "ELITE ROOM OPEN"
                                   : "CLEAR THE ENEMIES";
        const int count = GetNormalEnemiesRemaining();
        DrawUiText(TextFormat("%s  %s", map_.GetName(), progress),
                 348, 23, 16, kGoldColor);
        if (!bossActive_ && !bossDefeated_)
        {
            DrawUiText(TextFormat("NORMAL ENEMIES  %i / %i",
                                 enemyCount - count, enemyCount),
                     348, 49, 14, Color{226, 218, 204, 255});
        }
        if (index >= 0)
        {
            const int opened = static_cast<int>(std::count(
                chestClaimed_[static_cast<std::size_t>(index)].begin(),
                chestClaimed_[static_cast<std::size_t>(index)].end(), true));
            DrawUiText(TextFormat("CHESTS  %i / 5", opened), 348, 70, 12,
                     Color{198, 189, 172, 255});
        }
        DrawUiText(
            TextFormat("%s  |  %s",
                            balance_["climate"]["seasons"]
                                [static_cast<std::size_t>(seasonIndex_)]
                                    .at("name").get<std::string>().c_str(),
                            balance_["climate"]["weather"]
                                [static_cast<std::size_t>(weatherIndex_)]
                                    .at("name").get<std::string>().c_str()),
            348, 92, 12, Color{189, 211, 227, 255});
    }
    else
    {
        DrawUiText(
            TextFormat("%s  |  %s",
                            balance_["climate"]["seasons"]
                                [static_cast<std::size_t>(seasonIndex_)]
                                    .at("name").get<std::string>().c_str(),
                            balance_["climate"]["weather"]
                                [static_cast<std::size_t>(weatherIndex_)]
                                    .at("name").get<std::string>().c_str()),
            GetScreenWidth() - 230, 76, 12,
            Color{189, 211, 227, 255});
        if (currentWorld_ == WorldId::Tutorial)
        {
            DrawUiText("TUTORIAL  |  SAFE TRAINING", 348, 23, 16,
                     Color{170, 224, 182, 255});
            DrawUiText("Practice targets reset and cannot hurt you.",
                     348, 49, 14, Color{219, 203, 159, 255});
        }
        else
        {
            DrawUiText("TOWN  |  SAFE ZONE", 348, 23, 16,
                     Color{170, 224, 182, 255});
            DrawUiText(TextFormat("%i crafting materials", materials_),
                     348, 49, 14, Color{219, 203, 159, 255});
        }
    }

    if (bossActive_)
    {
        const auto boss = std::find_if(
            enemies_.begin(), enemies_.end(),
            [](const Enemy& enemy) { return enemy.boss && enemy.alive; });
        if (boss != enemies_.end())
        {
            const int barWidth = std::min(GetScreenWidth() - 475, 520);
            const int barX = GetScreenWidth() / 2 - barWidth / 2;
            DrawRectangleRounded(
                Rectangle{static_cast<float>(barX - 15), 17.0F,
                          static_cast<float>(barWidth + 30), 77.0F},
                0.14F, 8, Color{20, 21, 32, 235});
            DrawTextCentered(boss->name.c_str(), GetScreenWidth() / 2,
                             24, 17, Color{255, 221, 188, 255});
            DrawHealthBar(Rectangle{static_cast<float>(barX), 52.0F,
                                    static_cast<float>(barWidth), 14.0F},
                          static_cast<float>(boss->health) /
                              static_cast<float>(boss->maxHealth),
                          Color{200, 75, 97, 255});
            const int remainingBars = boss->healthBars;
            const int barCount = balance_["world"]["bossHealthBars"].get<int>();
            for (int bar = 0; bar < barCount; ++bar)
            {
                DrawRectangleRounded(
                    Rectangle{static_cast<float>(barX + bar * 19), 75.0F, 14.0F, 5.0F},
                    0.5F, 3,
                    bar < remainingBars ? Color{242, 132, 139, 255}
                                        : Color{74, 58, 69, 255});
            }
            DrawUiText(TextFormat("PHASE %i", boss->phase + 1),
                     barX + barWidth - 77, 73, 11, RAYWHITE);
        }
    }

    const int hotbarY = GetScreenHeight() - 88;
    for (std::size_t slot = 0; slot < quickPotionSlots_.size(); ++slot)
    {
        const int slotX = 18 + static_cast<int>(slot) * 121;
        const Rectangle slotBounds{static_cast<float>(slotX),
                                   static_cast<float>(hotbarY), 112.0F, 45.0F};
        DrawRectangleRounded(slotBounds, 0.16F, 5,
                             Color{18, 23, 34, 230});
        DrawRectangleRoundedLinesEx(
            slotBounds, 0.16F, 5, 1.2F,
            quickPotionSlots_[slot].empty()
                ? Color{83, 98, 115, 255}
                : Color{128, 163, 185, 255});
        DrawUiText(TextFormat("%i", static_cast<int>(slot + 1)),
                 slotX + 7, hotbarY + 5, 12, kGoldColor);
        if (quickPotionSlots_[slot].empty())
        {
            DrawUiText("EMPTY", slotX + 30, hotbarY + 15, 12,
                     Color{143, 154, 168, 255});
        }
        else
        {
            std::string potionName = quickPotionSlots_[slot];
            if (potionName.size() > 14)
            {
                potionName = potionName.substr(0, 11) + "...";
            }
            DrawUiText(potionName.c_str(), slotX + 27, hotbarY + 7, 10,
                     Color{220, 230, 233, 255});
            DrawUiText(TextFormat("x%i", GetOwnedPotionCount(quickPotionSlots_[slot])),
                     slotX + 28, hotbarY + 24, 12,
                     Color{161, 224, 180, 255});
        }
    }

    const nlohmann::json& skills =
        balance_["classes"][GetClassId(player_.GetClass())].at("skills");
    const std::size_t classIndex = GetClassIndex(player_.GetClass());
    const int skillBarY = hotbarY + 49;
    for (std::size_t skillIndex = 0; skillIndex < 4 && skillIndex < skills.size();
         ++skillIndex)
    {
        const int slotX = 18 + static_cast<int>(skillIndex) * 121;
        const Rectangle slotBounds{static_cast<float>(slotX),
                                   static_cast<float>(skillBarY), 112.0F, 32.0F};
        const bool learned = learnedSkills_[classIndex][skillIndex];
        const bool coolingDown = skillCooldowns_[skillIndex] > 0.0F;
        const int skillLevel = skillLevels_[classIndex][skillIndex];
        DrawRectangleRounded(
            slotBounds, 0.14F, 5,
            learned ? Color{22, 31, 45, 238} : Color{24, 26, 33, 225});
        DrawRectangleRoundedLinesEx(
            slotBounds, 0.14F, 5, 1.0F,
            learned ? Color{100, 155, 202, 245}
                    : Color{76, 82, 94, 230});
        const char* skillKey = TextFormat("F%i", static_cast<int>(skillIndex + 1));
        DrawUiText(skillKey, slotX + 5, skillBarY + 4, 10, kGoldColor);
        std::string skillName =
            skills[skillIndex].at("name").get<std::string>();
        if (skillName.size() > 15)
        {
            skillName = skillName.substr(0, 14) + ".";
        }
        DrawUiText(skillName.c_str(), slotX + 22, skillBarY + 5, 9,
                 learned ? Color{223, 232, 239, 255}
                         : Color{127, 137, 150, 255});
        const char* status = !learned
                                 ? "LOCKED"
                             : coolingDown
                                 ? TextFormat("LV%i  %.1fs", skillLevel,
                                              skillCooldowns_[skillIndex])
                                 : TextFormat("LV%i  READY", skillLevel);
        DrawUiText(status, slotX + 22, skillBarY + 18, 9,
                 !learned ? Color{141, 149, 159, 255}
                          : coolingDown ? Color{242, 173, 129, 255}
                                        : Color{155, 224, 173, 255});
    }
    const int specialX = 18 + 4 * 121;
    const Rectangle specialBounds{
        static_cast<float>(specialX), static_cast<float>(skillBarY),
        112.0F, 32.0F};
    const bool specialUnlocked =
        player_.GetLevel() >= balance_["progression"].value("maxLevel", 50);
    DrawRectangleRounded(
        specialBounds, 0.14F, 5,
        specialUnlocked ? Color{47, 37, 29, 245} : Color{24, 26, 33, 225});
    DrawRectangleRoundedLinesEx(
        specialBounds, 0.14F, 5, 1.0F,
        specialUnlocked ? Color{228, 172, 87, 255}
                        : Color{76, 82, 94, 230});
    DrawUiText("F6", specialX + 5, skillBarY + 4, 10, kGoldColor);
    const std::string specialName =
        balance_["classes"][GetClassId(player_.GetClass())]["specialSkill"]
            .at("name").get<std::string>();
    DrawUiText(specialName.size() > 15
                   ? (specialName.substr(0, 14) + ".").c_str()
                   : specialName.c_str(),
               specialX + 22, skillBarY + 5, 9,
               specialUnlocked ? Color{255, 224, 166, 255}
                               : Color{127, 137, 150, 255});
    DrawUiText(
        !specialUnlocked
            ? "LV50 LOCKED"
            : specialSkillCooldown_ > 0.0F
                ? TextFormat("%.1fs", specialSkillCooldown_)
                : "READY",
        specialX + 22, skillBarY + 18, 9,
        !specialUnlocked ? Color{141, 149, 159, 255}
                         : specialSkillCooldown_ > 0.0F
                               ? Color{242, 173, 129, 255}
                               : Color{155, 224, 173, 255});

    std::string sessionLabel = activeAccountLabel_.empty()
                                   ? "GUEST"
                                   : "ACCOUNT | " + activeAccountLabel_;
    if (sessionLabel.size() > 24)
    {
        sessionLabel = sessionLabel.substr(0, 21) + "...";
    }
    const int sessionLabelWidth = MeasureUiText(sessionLabel.c_str(), 12);
    const int sessionLabelX =
        std::max(GetScreenWidth() - sessionLabelWidth - 92, 10);
    DrawRectangleRounded(
        Rectangle{static_cast<float>(sessionLabelX - 8), 15.0F,
                  static_cast<float>(sessionLabelWidth + 16), 25.0F},
        0.22F, 5, Color{18, 23, 34, 215});
    DrawUiText(sessionLabel.c_str(), sessionLabelX, 21, 12,
             Color{194, 216, 235, 255});

    const char* controls =
        "WASD MOVE   SHIFT RUN   SPACE DODGE   J/K ATTACK   F1-F4 SKILLS   F6 SPECIAL LV50   E INTERACT";
    const int controlsWidth = MeasureUiText(controls, 13);
    const int controlsX = std::max(GetScreenWidth() - controlsWidth - 24, 10);
    DrawRectangleRounded(
        Rectangle{static_cast<float>(controlsX - 9),
                  static_cast<float>(GetScreenHeight() - 39),
                  static_cast<float>(controlsWidth + 18), 27.0F},
        0.24F, 6, Color{18, 23, 33, 215});
    DrawUiText(controls, controlsX, GetScreenHeight() - 32, 13,
             Color{219, 224, 224, 255});
    const char* menuControls = "1-4 POTIONS   TAB EQUIPMENT   I INVENTORY";
    const int menuControlsWidth = MeasureUiText(menuControls, 12);
    const int menuControlsX =
        std::max(GetScreenWidth() - menuControlsWidth - 24, 10);
    DrawUiText(menuControls, menuControlsX, GetScreenHeight() - 59, 12,
             Color{190, 205, 214, 255});
    if (showFps_)
    {
        DrawFPS(GetScreenWidth() - 70, 15);
    }
}

void Game::DrawMinimap() const
{
    constexpr int width = 140;
    constexpr int height = 90;
    const int x = GetScreenWidth() - width - 18;
    constexpr int y = 86;
    DrawRectangleRounded(Rectangle{static_cast<float>(x - 4), y - 4.0F,
                                   width + 8.0F, height + 8.0F},
                         0.08F, 6, Color{18, 23, 32, 220});
    DrawRectangle(x, y, width, height,
                  currentWorld_ == WorldId::Town
                      ? Color{67, 108, 80, 255}
                      : Color{87, 91, 99, 255});
    DrawRectangle(x, y + height / 2 - 3, width, 6,
                  Color{167, 146, 117, 255});
    DrawRectangle(x + width / 2 - 3, y, 6, height,
                  Color{167, 146, 117, 255});

    if (IsCombatMap())
    {
        for (const Enemy& enemy : enemies_)
        {
            if (!enemy.alive)
            {
                continue;
            }
            const int px = x + static_cast<int>(
                                   enemy.position.x / map_.GetWidth() * width);
            const int py = y + static_cast<int>(
                                   enemy.position.y / map_.GetHeight() * height);
            DrawCircle(px, py, enemy.boss ? 4.0F : enemy.elite ? 3.0F : 2.0F,
                       GetEnemyColor(enemy));
        }
    }
    const Vector2 position = player_.GetPosition();
    DrawCircle(x + static_cast<int>(position.x / map_.GetWidth() * width),
               y + static_cast<int>(position.y / map_.GetHeight() * height),
               3.5F, Color{255, 244, 174, 255});
    DrawRectangleLines(x, y, width, height, Color{185, 200, 210, 255});
    DrawUiText(map_.GetName(), x + 4, y + height + 6, 12,
             Color{222, 227, 223, 255});
}

void Game::DrawTutorialGuide() const
{
    const int x = GetScreenWidth() - 332;
    const int y = std::max(GetScreenHeight() / 2 - 190, 184);
    const Rectangle panel{static_cast<float>(x), static_cast<float>(y),
                          314.0F, 402.0F};
    DrawRectangleRounded(panel, 0.07F, 8, Color{18, 24, 35, 238});
    DrawRectangleRoundedLinesEx(panel, 0.07F, 8, 1.5F,
                                Color{115, 153, 172, 245});
    DrawUiText("TRAINING GUIDE", x + 17, y + 15, 20, kGoldColor);
    DrawUiText("Practice on the targets; they reset safely.",
             x + 17, y + 43, 12, Color{189, 205, 218, 255});

    const std::array<std::pair<const char*, const char*>, 6> steps{{
        {"MOVE", "W A S D"},
        {"AIM", "Move your mouse to face a target"},
        {"ATTACK", "J / Left Click: attack   K: heavy"},
        {"DEFEND", "Shift: run   Space: dodge"},
        {"SKILLS", "F1-F4 class skills; F6 special at level 50"},
        {"PROGRESS", "15 foes -> Elite -> Boss Room"},
    }};
    for (std::size_t index = 0; index < steps.size(); ++index)
    {
        const int rowY = y + 75 + static_cast<int>(index) * 44;
        DrawUiText(steps[index].first, x + 17, rowY, 13,
                 Color{159, 211, 181, 255});
        DrawUiText(steps[index].second, x + 17, rowY + 17, 12,
                 Color{222, 228, 234, 255});
    }
    DrawLine(x + 17, y + 349, x + 297, y + 349,
             Color{76, 99, 117, 230});
    DrawUiText("E at either gate opens travel.",
             x + 17, y + 360, 12, Color{247, 208, 151, 255});
}

void Game::DrawFloatingText() const
{
    for (const FloatingText& floatingText : floatingTexts_)
    {
        const unsigned char alpha = static_cast<unsigned char>(
            std::clamp(static_cast<int>(255.0F * floatingText.remaining / 1.2F),
                       0, 255));
        Color color = floatingText.color;
        color.a = alpha;

        const int fontSize = MeasureUiText(floatingText.text.c_str(), 16) > 90 ? 15 : 16;
        const int textWidth = MeasureUiText(floatingText.text.c_str(), fontSize);
        const int x = static_cast<int>(floatingText.position.x) - textWidth / 2;
        const int y = static_cast<int>(floatingText.position.y);
        const Color shadowColor = Color{10, 12, 18, alpha};

        DrawRectangleRounded(
            Rectangle{static_cast<float>(x - 7), static_cast<float>(y - 4),
                      static_cast<float>(textWidth + 14), static_cast<float>(fontSize + 10)},
            0.2F, 4, Color{18, 24, 34, static_cast<unsigned char>(alpha * 0.3F)});

        DrawUiText(floatingText.text.c_str(), x + 2, y + 2, fontSize, shadowColor);
        DrawUiText(floatingText.text.c_str(), x, y, fontSize, color);
    }
}

void Game::DrawTextCentered(const char* text, int centerX, int y,
                            int fontSize, Color color) const
{
    DrawUiText(text, centerX - MeasureUiText(text, fontSize) / 2, y, fontSize, color);
}

Color Game::GetRarityColor(const std::string& rarity) const
{
    if (rarity == "Legend")
    {
        return Color{255, 209, 105, 255};
    }
    if (rarity == "Epic")
    {
        return Color{185, 139, 247, 255};
    }
    return Color{127, 190, 225, 255};
}

void Game::DrawPanel() const
{
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  Color{7, 10, 18, 162});
    const bool leaderboardMenu = panel_ == Panel::LeaderboardSelect;
    const bool expeditionPanel =
        panel_ == Panel::MapSelect || panel_ == Panel::PortalSelect ||
        panel_ == Panel::Tower || panel_ == Panel::CombatPower;
    const int panelWidth = leaderboardMenu || expeditionPanel ? 760 : 730;
    const int panelHeight = leaderboardMenu ? 390
                            : expeditionPanel ? 660
                                              : 570;
    const int x = GetScreenWidth() / 2 - panelWidth / 2;
    const int y = GetScreenHeight() / 2 - panelHeight / 2;
    const Rectangle bounds{static_cast<float>(x), static_cast<float>(y),
                           static_cast<float>(panelWidth),
                           static_cast<float>(panelHeight)};
    DrawRectangleRounded(bounds, 0.055F, 9, kPanelColor);
    DrawRectangleRoundedLinesEx(bounds, 0.055F, 9, 2.0F,
                                Color{119, 143, 166, 245});

    const char* title = "JOURNAL";
    switch (panel_)
    {
    case Panel::MapSelect: title = "EXPEDITION BOARD"; break;
    case Panel::PortalSelect: title = "TELEPORT GATE"; break;
    case Panel::Tower: title = "HALL OF CLIMBERS"; break;
    case Panel::Inventory: title = "INVENTORY"; break;
    case Panel::GemShop: title = "GEM STORE"; break;
    case Panel::Storage: title = "STORAGE"; break;
    case Panel::Shop: title = selectedNpc_ == "Potion Brewer" ? "POTION BREWER"
                                                                : "MERCHANT"; break;
    case Panel::Upgrade: title = "BLACKSMITH"; break;
    case Panel::StatUpgrade: title = "STAT TRAINER"; break;
    case Panel::Equipment: title = "EQUIPMENT"; break;
    case Panel::SkillTrainer: title = "SKILL TRAINER"; break;
    case Panel::ClassChange: title = "CLASS SHIFTER"; break;
    case Panel::Reforge: title = "REFORGE"; break;
    case Panel::Guide: title = "TOWN GUIDE"; break;
    case Panel::LeaderboardSelect: title = "LEADERBOARDS"; break;
    case Panel::CombatPower: title = "COMBAT POWER RANKING"; break;
    case Panel::Pause: title = "PAUSED"; break;
    case Panel::Settings: title = "SETTINGS"; break;
    case Panel::Extensions: title = "GRAPHICS EXTENSIONS"; break;
    case Panel::AdminBalance: title = "ADMIN GAME BALANCE"; break;
    case Panel::None: break;
    }

    DrawUiText(title, x + 30, y + 24, 26, Color{246, 222, 177, 255});
    if (panel_ == Panel::Inventory || panel_ == Panel::GemShop)
    {
        DrawUiText(TextFormat("%i GOLD", gold_), x + 427, y + 32, 13, kGoldColor);
        DrawGemIcon(x + 531, y + 39);
        DrawUiText(TextFormat("%i", gemBalance_), x + 545, y + 32, 13,
                 Color{149, 224, 242, 255});
        if (panel_ == Panel::Inventory)
        {
            const Rectangle topUpButton{
                static_cast<float>(x + 603), static_cast<float>(y + 22),
                95.0F, 34.0F};
            DrawRectangleRounded(topUpButton, 0.2F, 5, Color{43, 103, 124, 255});
            DrawRectangleRoundedLinesEx(topUpButton, 0.2F, 5, 1.2F,
                                        Color{104, 206, 230, 255});
            DrawTextCentered("TOP UP", x + 650, y + 31, 12, RAYWHITE);
        }
    }
    else
    {
        DrawUiText(TextFormat("%i GOLD  |  %i MATERIALS", gold_, materials_),
                 x + 435, y + 32, 14, kGoldColor);
    }
    DrawLine(x + 28, y + 67, x + panelWidth - 28, y + 67,
             Color{87, 105, 126, 235});

    const auto drawFooter = [&]()
    {
        DrawLine(x + 28, y + panelHeight - 56,
                 x + panelWidth - 28, y + panelHeight - 56,
                 Color{79, 96, 115, 220});
        const char* footer =
            panel_ == Panel::Storage
                ? "LEFT / RIGHT Bags   UP / DOWN Select   Q Gear Slots   ENTER Store / Take / Unequip   B Close"
            : panel_ == Panel::Inventory
                ? "UP / DOWN Select   ENTER Use or Equip   1-4 Potion   BACKSPACE Sell   G Top Up"
            : panel_ == Panel::GemShop
                ? "UP / DOWN Select   ENTER Add demo gems   ESC / BACKSPACE Back"
            : panel_ == Panel::MapSelect
                ? "CLICK / ENTER Travel   UP / DOWN Select   ESC Close"
            : panel_ == Panel::PortalSelect
                ? "CLICK / ENTER Teleport   UP / DOWN Select   ESC Close"
            : panel_ == Panel::Tower
                ? (leaderboardFromSelector_
                       ? "ESC Back to leaderboards"
                       : "The board records each player's highest cleared floor   ESC Close")
            : panel_ == Panel::CombatPower
                ? "Ranked by total combat power   ESC Back"
            : panel_ == Panel::LeaderboardSelect
                ? "CLICK / ENTER Choose a leaderboard   ESC Close"
            : panel_ == Panel::StatUpgrade
                ? "UP / DOWN Choose Stat   ENTER Spend 1 Point   ESC Close"
            : panel_ == Panel::SkillTrainer
                ? "UP / DOWN or CLICK Select   ENTER Learn / Upgrade   ESC Close"
            : panel_ == Panel::ClassChange
                ? "UP / DOWN or CLICK Choose Class   ENTER Confirm   ESC Close"
            : panel_ == Panel::Shop
                ? "UP / DOWN Select   ENTER Buy   BACKSPACE Inventory   ESC Close"
            : panel_ == Panel::Reforge
                ? "UP / DOWN Select   ENTER Reforge   ESC Close"
            : panel_ == Panel::Equipment
                ? "UP / DOWN or CLICK Select   E / BACKSPACE Unequip   I Inventory   TAB Close"
            : panel_ == Panel::Pause
                ? "ENTER / ESC Resume   S Save   Q Main Menu"
            : panel_ == Panel::Settings
                ? "UP / DOWN Select   ENTER Apply   ESC Close"
            : panel_ == Panel::Extensions
                ? "TYPE HTTPS PNG URL   ENTER Download   LEFT / RIGHT Select Graphic   ESC Close"
            : panel_ == Panel::AdminBalance
                ? (balanceEditorEditing_
                       ? "TYPE JSON VALUE   ENTER Apply   ESC Cancel"
                       : "UP / DOWN Select   ENTER Edit   S Save for all players   ESC Close")
                : "ENTER Continue   ESC Close";
        DrawTextCentered(footer, GetScreenWidth() / 2,
                         y + panelHeight - 37, 13,
                         Color{189, 202, 214, 255});
    };

    if (panel_ == Panel::PortalSelect)
    {
        const std::vector<WorldId> destinations = GetPortalDestinations();
        DrawUiText("Only Town, unlocked maps, and discovered gates are available.",
                   x + 30, y + 51, 13, Color{190, 205, 218, 255});
        for (std::size_t index = 0; index < destinations.size(); ++index)
        {
            const int rowY = y + 86 + static_cast<int>(index) * 109;
            const WorldId destination = destinations[index];
            const bool isTown = destination == WorldId::Town;
            const bool isTutorial = destination == WorldId::Tutorial;
            const std::string name =
                isTown ? "Town"
                : isTutorial ? "Tutorial - Training Grounds"
                : destination == WorldId::Tower ? "Tower of Trials"
                             : balance_["world"]["combatMaps"]
                                   [static_cast<std::size_t>(
                                       destination == WorldId::Ruins ? 0
                                       : destination == WorldId::Fortress ? 1
                                                                         : 2)]
                                       .at("name").get<std::string>();
            const std::string description =
                isTown ? "Return to the safe hub and visit its services."
                : isTutorial ? "Practice safely and review the controls."
                : destination == WorldId::Tower
                    ? "Challenge 25 unique bosses. Guaranteed Epic gear every 5 floors."
                             : balance_["world"]["combatMaps"]
                                   [static_cast<std::size_t>(
                                       destination == WorldId::Ruins ? 0
                                       : destination == WorldId::Fortress ? 1
                                                                         : 2)]
                                       .at("description").get<std::string>();
            const Rectangle row{static_cast<float>(x + 28),
                                static_cast<float>(rowY),
                                static_cast<float>(panelWidth - 56), 100.0F};
            DrawRectangleRounded(
                row, 0.09F, 7,
                selectedMenuItem_ == static_cast<int>(index)
                    ? Color{46, 58, 74, 255}
                    : Color{29, 36, 50, 255});
            DrawRectangleRoundedLinesEx(
                row, 0.09F, 7, 1.4F,
                isTown ? Color{110, 150, 183, 255}
                       : isTutorial ? Color{132, 178, 145, 255}
                                    : Color{110, 150, 183, 255});
            DrawUiText(name.c_str(), x + 49, rowY + 17, 22, RAYWHITE);
            DrawUiText(description.c_str(), x + 49, rowY + 48, 14,
                       Color{193, 203, 213, 255});
            DrawUiText(isTown ? "SAFE ZONE" : "UNLOCKED DESTINATION",
                       x + 49, rowY + 77, 13,
                       isTutorial ? Color{174, 220, 181, 255}
                       : destination == WorldId::Tower
                           ? Color{225, 176, 235, 255}
                                  : Color{222, 188, 142, 255});
        }
    }
    else if (panel_ == Panel::LeaderboardSelect)
    {
        DrawUiText("Choose which record board to view.",
                   x + 36, y + 78, 14, Color{190, 204, 218, 255});
        const Rectangle combatCard{
            static_cast<float>(x + 34), static_cast<float>(y + 105),
            330.0F, 205.0F};
        const Rectangle towerCard{
            static_cast<float>(x + 390), static_cast<float>(y + 105),
            330.0F, 205.0F};
        const std::array<Rectangle, 2> cards{combatCard, towerCard};
        const std::array<const char*, 2> titles{
            "COMBAT POWER", "TOWER CLIMB"};
        const std::array<const char*, 2> descriptions{
            "Rank by your total equipped and weapon power.",
            "Rank by the highest tower floor cleared."};
        for (std::size_t index = 0; index < cards.size(); ++index)
        {
            DrawRectangleRounded(
                cards[index], 0.1F, 7,
                selectedMenuItem_ == static_cast<int>(index)
                    ? Color{47, 58, 76, 255}
                    : Color{29, 37, 51, 255});
            DrawRectangleRoundedLinesEx(
                cards[index], 0.1F, 7, 1.5F,
                index == 0 ? Color{230, 181, 94, 255}
                           : Color{187, 142, 223, 255});
            DrawTextCentered(titles[index],
                             static_cast<int>(cards[index].x +
                                              cards[index].width / 2.0F),
                             static_cast<int>(cards[index].y + 54.0F),
                             20, index == 0 ? Color{255, 218, 139, 255}
                                            : Color{221, 190, 246, 255});
            DrawTextCentered(descriptions[index],
                             static_cast<int>(cards[index].x +
                                              cards[index].width / 2.0F),
                             static_cast<int>(cards[index].y + 96.0F),
                             13, Color{194, 206, 219, 255});
            const std::size_t recordCount =
                index == 0 ? combatPowerLeaderboard_.size()
                           : towerLeaderboard_.size();
            DrawTextCentered(
                TextFormat("TOP %i RECORDS", static_cast<int>(recordCount)),
                static_cast<int>(cards[index].x +
                                 cards[index].width / 2.0F),
                static_cast<int>(cards[index].y + 151.0F), 13,
                Color{162, 222, 179, 255});
            DrawTextCentered("CLICK OR ENTER",
                             static_cast<int>(cards[index].x +
                                              cards[index].width / 2.0F),
                             static_cast<int>(cards[index].y + 178.0F),
                             11, Color{174, 188, 204, 255});
        }
    }
    else if (panel_ == Panel::Tower)
    {
        DrawUiText("TOP CLIMBERS", x + 39, y + 86, 15,
                   Color{243, 209, 150, 255});
        DrawUiText(
            TextFormat("Your record: floor %i / 25  |  POWER %i",
                       highestTowerFloor_, GetCombatPower()),
            x + 418, y + 86, 14, Color{201, 213, 226, 255});
        if (towerLeaderboard_.empty())
        {
            DrawTextCentered("No climbers have cleared a tower floor yet.",
                             GetScreenWidth() / 2, y + 185, 18,
                             Color{177, 192, 207, 255});
        }
        else
        {
            for (std::size_t index = 0; index < towerLeaderboard_.size(); ++index)
            {
                const int rowY = y + 122 + static_cast<int>(index) * 39;
                const nlohmann::json& record = towerLeaderboard_[index];
                const std::string username =
                    record.value("username", std::string("Adventurer"));
                const int floor = record.value("floor", 0);
                const int combatPower = record.value("combatPower", 0);
                const Rectangle row{
                    static_cast<float>(x + 30), static_cast<float>(rowY),
                    static_cast<float>(panelWidth - 60), 34.0F};
                DrawRectangleRounded(
                    row, 0.12F, 5,
                    index % 2 == 0 ? Color{31, 39, 53, 255}
                                   : Color{25, 32, 45, 255});
                DrawUiText(TextFormat("%02i", static_cast<int>(index + 1)),
                           x + 48, rowY + 8, 13,
                           index < 3 ? Color{255, 211, 119, 255}
                                     : Color{170, 187, 205, 255});
                DrawUiText(username.c_str(), x + 100, rowY + 8, 14, RAYWHITE);
                DrawUiText(TextFormat("PWR %i", combatPower),
                           x + panelWidth - 275, rowY + 8, 12,
                           Color{247, 215, 146, 255});
                DrawUiText(TextFormat("FLOOR %02i", floor),
                           x + panelWidth - 150, rowY + 8, 13,
                           Color{220, 187, 231, 255});
            }
        }
    }
    else if (panel_ == Panel::CombatPower)
        {
            DrawUiText("TOP POWER", x + 39, y + 86, 15,
                       Color{243, 209, 150, 255});
            DrawUiText(TextFormat("Your power: %i", GetCombatPower()),
                       x + 530, y + 86, 14, Color{201, 213, 226, 255});
            if (combatPowerLeaderboard_.empty())
            {
                DrawTextCentered("No combat-power records yet.",
                                 GetScreenWidth() / 2, y + 185, 18,
                                 Color{177, 192, 207, 255});
            }
            else
            {
                for (std::size_t index = 0;
                     index < combatPowerLeaderboard_.size(); ++index)
                {
                    const int rowY = y + 122 + static_cast<int>(index) * 39;
                    const nlohmann::json& record =
                        combatPowerLeaderboard_[index];
                    const std::string username =
                        record.value("username", std::string("Adventurer"));
                    const Rectangle row{
                        static_cast<float>(x + 30), static_cast<float>(rowY),
                        static_cast<float>(panelWidth - 60), 34.0F};
                    DrawRectangleRounded(
                        row, 0.12F, 5,
                        index % 2 == 0 ? Color{31, 39, 53, 255}
                                       : Color{25, 32, 45, 255});
                    DrawUiText(TextFormat("%02i", static_cast<int>(index + 1)),
                               x + 48, rowY + 8, 13,
                               index < 3 ? Color{255, 211, 119, 255}
                                         : Color{170, 187, 205, 255});
                    DrawUiText(username.c_str(), x + 100, rowY + 8, 14, RAYWHITE);
                    DrawUiText(
                        TextFormat("POWER %i",
                                   record.value("combatPower", 0)),
                        x + panelWidth - 190, rowY + 8, 13,
                        Color{247, 215, 146, 255});
                }
            }
        }
    else if (panel_ == Panel::ClassChange)
    {
        const auto ticket = std::find_if(
            inventory_.begin(), inventory_.end(),
            [](const nlohmann::json& item)
            {
                return item.value("type", std::string{}) == "Service Ticket" &&
                       item.value("name", std::string{}) == "Class Change Ticket";
            });
        const int ticketCount =
            ticket == inventory_.end() ? 0 : GetItemStackCount(*ticket);
        DrawUiText(
            freeClassChangeUsed_
                ? TextFormat("LEVEL 50  |  FREE CHANGE USED  |  TICKETS: %i",
                             ticketCount)
                : "LEVEL 50  |  ONE FREE CLASS CHANGE AVAILABLE",
            x + 36, y + 82, 14, Color{247, 215, 146, 255});
        const std::array<PlayerClass, 3> classes{
            PlayerClass::Knight, PlayerClass::Lancer, PlayerClass::Tanker};
        for (std::size_t index = 0; index < classes.size(); ++index)
        {
            const int rowY = y + 112 + static_cast<int>(index) * 100;
            const Rectangle row{
                static_cast<float>(x + 34), static_cast<float>(rowY),
                662.0F, 82.0F};
            const PlayerClass targetClass = classes[index];
            const nlohmann::json& classData =
                balance_["classes"][GetClassId(targetClass)];
            const std::string status =
                targetClass == selectedClass_ ? "CURRENT CLASS"
                : !freeClassChangeUsed_ ? "FREE CHANGE"
                : ticketCount > 0 ? "USE 1 TICKET"
                                  : "NEED TICKET";
            DrawRectangleRounded(
                row, 0.1F, 6,
                selectedMenuItem_ == static_cast<int>(index)
                    ? Color{47, 56, 76, 255}
                    : Color{29, 36, 50, 255});
            DrawRectangleRoundedLinesEx(
                row, 0.1F, 6, 1.2F,
                selectedMenuItem_ == static_cast<int>(index)
                    ? Color{228, 172, 87, 255}
                    : Color{86, 103, 124, 255});
            DrawUiText(classData.at("name").get<std::string>().c_str(),
                       x + 52, rowY + 13, 19, RAYWHITE);
            DrawUiText(classData.at("description").get<std::string>().c_str(),
                       x + 52, rowY + 43, 12,
                       Color{188, 201, 216, 255});
            const int statusWidth = MeasureUiText(status.c_str(), 11);
            DrawUiText(status.c_str(), x + panelWidth - statusWidth - 48,
                       rowY + 15, 11,
                       status == "NEED TICKET"
                           ? Color{239, 157, 145, 255}
                           : Color{247, 215, 146, 255});
        }
        DrawUiText("Class change preserves level, equipment, stats, and unlocked skills.",
                   x + 36, y + 422, 13, Color{190, 204, 218, 255});
    }
    else if (panel_ == Panel::MapSelect)
    {
        const nlohmann::json& maps = balance_["world"]["combatMaps"];
        for (int index = 0; index < 4; ++index)
        {
            const int rowY = y + 86 + index * 126;
            const bool isTutorial = index == 0;
            const std::size_t mapIndex =
                static_cast<std::size_t>(std::max(index - 1, 0));
            const bool unlocked = isTutorial || mapUnlocked_[mapIndex];
            const Rectangle row{static_cast<float>(x + 28),
                                static_cast<float>(rowY),
                                static_cast<float>(panelWidth - 56), 112.0F};
            DrawRectangleRounded(row, 0.09F, 7,
                                selectedMenuItem_ == static_cast<int>(index)
                                    ? Color{46, 58, 74, 255}
                                    : Color{29, 36, 50, 255});
            DrawRectangleRoundedLinesEx(
                row, 0.09F, 7, 1.4F,
                unlocked ? (isTutorial ? Color{132, 178, 145, 255}
                                       : Color{110, 150, 183, 255})
                         : Color{77, 82, 91, 255});
            const std::string mapName =
                isTutorial ? "Tutorial - Training Grounds"
                           : maps[mapIndex].at("name").get<std::string>();
            const std::string description =
                isTutorial
                    ? "Learn controls step by step and practice safely against resettable targets."
                    : maps[mapIndex].at("description").get<std::string>();
            const char* status =
                isTutorial ? "ALWAYS AVAILABLE"
                : unlocked ? (bossesCompleted_[mapIndex] ? "CLEARED" : "UNLOCKED")
                           : "LOCKED - DEFEAT PREVIOUS BOSS";
            DrawUiText(mapName.c_str(),
                     x + 49, rowY + 17, 22,
                     unlocked ? RAYWHITE : Color{144, 151, 160, 255});
            DrawUiText(description.c_str(),
                     x + 49, rowY + 48, 14,
                     Color{193, 203, 213, 255});
            const char* detail =
                isTutorial
                    ? "WASD MOVE   J / LEFT CLICK ATTACK   K HEAVY   SPACE DODGE"
                    : TextFormat("15 ENEMIES     ELITE ROOM     %s ROOM",
                                 maps[mapIndex].at("boss")
                                     .get<std::string>().c_str());
            DrawUiText(detail,
                     x + 49, rowY + 77, 13,
                     isTutorial ? Color{174, 220, 181, 255}
                                : Color{222, 188, 142, 255});
            const int statusWidth = MeasureUiText(status, 12);
            DrawUiText(status, x + panelWidth - 50 - statusWidth,
                     rowY + 21, 12,
                     unlocked ? (isTutorial ? Color{174, 220, 181, 255}
                                            : Color{153, 221, 173, 255})
                              : Color{180, 150, 145, 255});
        }
    }
    else if (panel_ == Panel::Storage)
    {
        DrawUiText("CHARACTER", x + 38, y + 82, 14,
                 Color{187, 202, 216, 255});
        DrawUiText(TextFormat("%s  Lv.%i", player_.GetClassName(), player_.GetLevel()),
                 x + 192, y + 82, 13, kGoldColor);

        const int figureX = x + 195;
        const int figureY = y + 292;
        DrawEllipse(figureX, figureY + 49, 33.0F, 11.0F,
                    Color{0, 0, 0, 95});
        DrawRectangleRounded(
            Rectangle{static_cast<float>(figureX - 21),
                      static_cast<float>(figureY + 2), 17.0F, 49.0F},
            0.3F, 5, Color{62, 76, 99, 255});
        DrawRectangleRounded(
            Rectangle{static_cast<float>(figureX + 4),
                      static_cast<float>(figureY + 2), 17.0F, 49.0F},
            0.3F, 5, Color{62, 76, 99, 255});
        const Color classColor =
            selectedClass_ == PlayerClass::Knight
                ? Color{91, 161, 227, 255}
            : selectedClass_ == PlayerClass::Lancer
                ? Color{105, 213, 177, 255}
                : Color{232, 159, 96, 255};
        DrawRectangleRounded(
            Rectangle{static_cast<float>(figureX - 31),
                      static_cast<float>(figureY - 39), 62.0F, 55.0F},
            0.22F, 7, Color{45, 54, 72, 255});
        DrawRectangleRounded(
            Rectangle{static_cast<float>(figureX - 26),
                      static_cast<float>(figureY - 45), 52.0F, 51.0F},
            0.22F, 7, classColor);
        DrawCircle(figureX, figureY - 61, 20.0F,
                   Color{252, 216, 174, 255});
        DrawCircle(figureX, figureY - 68, 21.0F,
                   Color{103, 80, 72, 255});
        DrawCircle(figureX, figureY - 60, 17.0F,
                   Color{252, 216, 174, 255});

        const auto slotBounds = GetEquipmentSlotBounds(x, y);
        for (std::size_t slot = 0; slot < kEquipmentSlots.size(); ++slot)
        {
            const Rectangle gearBounds = slotBounds[slot];
            const bool selected =
                storageEquipmentFocus_ &&
                storageEquipmentSelection_ == static_cast<int>(slot);
            DrawRectangleRounded(
                gearBounds, 0.12F, 5,
                selected ? Color{55, 75, 94, 255}
                         : Color{27, 35, 49, 245});
            DrawRectangleRoundedLinesEx(
                gearBounds, 0.12F, 5, selected ? 2.2F : 1.1F,
                selected ? Color{237, 194, 123, 255}
                         : Color{91, 111, 132, 255});
            const auto equipped = std::find_if(
                equipment_.begin(), equipment_.end(),
                [&](const nlohmann::json& item)
                {
                    return item.value("slot", std::string{}) ==
                           kEquipmentSlots[slot];
                });
            DrawUiText(kEquipmentSlots[slot], static_cast<int>(gearBounds.x) + 7,
                     static_cast<int>(gearBounds.y) + 5, 10,
                     Color{161, 178, 196, 255});
            std::string gearName =
                equipped == equipment_.end()
                    ? "EMPTY"
                    : equipped->value("name", std::string{});
            if (gearName.size() > 15)
            {
                gearName = gearName.substr(0, 12) + "...";
            }
            DrawUiText(gearName.c_str(), static_cast<int>(gearBounds.x) + 7,
                     static_cast<int>(gearBounds.y) + 24, 11,
                     equipped == equipment_.end()
                         ? Color{119, 133, 151, 255}
                         : GetRarityColor(
                               equipped->value("rarity", std::string("Rare"))));
        }

        const int listX = x + 380;
        const Rectangle itemPanel{static_cast<float>(listX),
                                  static_cast<float>(y + 78), 320.0F, 425.0F};
        DrawRectangleRounded(itemPanel, 0.055F, 6,
                             Color{26, 33, 46, 255});
        DrawRectangleRoundedLinesEx(
            itemPanel, 0.055F, 6, 1.0F,
            Color{89, 106, 125, 255});
        const int itemCount = storagePane_ == 0
                                  ? static_cast<int>(inventory_.size())
                                  : static_cast<int>(storage_.size());
        const int itemLimit =
            storagePane_ == 0
                ? balance_["progression"]["inventoryLimit"].get<int>()
                : static_cast<int>(storage_.size());
        DrawUiText(TextFormat("%s  %i / %i",
                            storagePane_ == 0 ? "BACKPACK" : "STORAGE",
                            itemCount, itemLimit),
                 listX + 14, y + 89, 14,
                 storagePane_ == 0 ? kGoldColor
                                   : Color{190, 204, 218, 255});
        DrawUiText("LEFT / RIGHT to switch", listX + 14, y + 108, 10,
                 Color{141, 158, 176, 255});

        const auto& visibleItems = storagePane_ == 0 ? inventory_ : storage_;
        const int visibleRows = 10;
        const int firstItem =
            std::max(selectedMenuItem_ - visibleRows + 1, 0);
        for (int row = 0; row < visibleRows; ++row)
        {
            const int itemIndex = firstItem + row;
            if (itemIndex >= itemCount)
            {
                break;
            }
            const int rowY = y + 135 + row * 29;
            if (!storageEquipmentFocus_ && itemIndex == selectedMenuItem_)
            {
                DrawRectangleRounded(
                    Rectangle{static_cast<float>(listX + 8),
                              static_cast<float>(rowY - 3), 304.0F, 26.0F},
                    0.15F, 4, Color{53, 67, 84, 255});
            }
            const nlohmann::json& item =
                visibleItems[static_cast<std::size_t>(itemIndex)];
            std::string name = item.value("name", std::string("Unknown item"));
            if (name.size() > 27)
            {
                name = name.substr(0, 24) + "...";
            }
            DrawUiText(name.c_str(), listX + 17, rowY + 3, 12,
                     GetRarityColor(item.value("rarity", std::string("Rare"))));
            const std::string type = item.value("type", std::string{});
            if (type == "Potion" || type == "Material")
            {
                DrawUiText(TextFormat("x%i", GetItemStackCount(item)),
                         listX + 220, rowY + 5, 10,
                         Color{211, 220, 230, 255});
            }
            else if (type == "Equipment")
            {
                DrawUiText(TextFormat("PWR %i", GetItemPower(item)),
                           listX + 220, rowY + 5, 9,
                           Color{247, 215, 146, 255});
            }
            const int typeWidth = MeasureUiText(type.c_str(), 9);
            DrawUiText(type.c_str(), listX + 300 - typeWidth, rowY + 5, 9,
                     Color{157, 174, 191, 255});
        }

        const nlohmann::json* inspectedItem = nullptr;
        if (storageEquipmentFocus_)
        {
            const std::string& slot = kEquipmentSlots[
                static_cast<std::size_t>(storageEquipmentSelection_)];
            const auto equipped = std::find_if(
                equipment_.begin(), equipment_.end(),
                [&](const nlohmann::json& item)
                { return item.value("slot", std::string{}) == slot; });
            if (equipped != equipment_.end())
            {
                inspectedItem = &*equipped;
            }
        }
        else if (selectedMenuItem_ < itemCount)
        {
            inspectedItem =
                &visibleItems[static_cast<std::size_t>(selectedMenuItem_)];
        }

        DrawRectangleRounded(
            Rectangle{static_cast<float>(listX + 9),
                      static_cast<float>(y + 434), 302.0F, 59.0F},
            0.06F, 5, Color{20, 27, 39, 255});
        if (inspectedItem != nullptr)
        {
            DrawUiText(inspectedItem->value("name", std::string{}).c_str(),
                     listX + 18, y + 442, 13,
                     GetRarityColor(
                         inspectedItem->value("rarity", std::string("Rare"))));
            std::string detail =
                inspectedItem->value("slot",
                                     inspectedItem->value("type", std::string{}));
            const std::string itemType =
                inspectedItem->value("type", std::string{});
            if (itemType == "Potion" || itemType == "Material")
            {
                detail += TextFormat("  x%i", GetItemStackCount(*inspectedItem));
            }
            else if (itemType == "Equipment")
            {
                detail += TextFormat("  POWER %i", GetItemPower(*inspectedItem));
            }
            if (inspectedItem->contains("stats"))
            {
                for (auto it = (*inspectedItem)["stats"].begin();
                     it != (*inspectedItem)["stats"].end(); ++it)
                {
                    detail += TextFormat("  %s +%.0f", it.key().c_str(),
                                         it.value().get<float>());
                }
            }
            if (detail.size() > 43)
            {
                detail.resize(40);
                detail += "...";
            }
            DrawUiText(detail.c_str(), listX + 18, y + 464, 10,
                     Color{188, 202, 214, 255});
        }
        else
        {
            DrawUiText("Choose an item or gear slot to inspect.",
                     listX + 18, y + 452, 11,
                     Color{162, 176, 192, 255});
        }
        DrawUiText("E Equip | U Use | 1-4 Quick Potion | PgUp/PgDn Sort",
                 listX + 12, y + 482, 9, Color{187, 198, 208, 255});
        DrawUiText("Click a gear slot or press Q, then arrows + ENTER to unequip.",
                 x + 38, y + 500, 10, Color{187, 198, 208, 255});
    }
    else if (panel_ == Panel::GemShop)
    {
        const auto& packages = balance_["gemStore"]["packages"];
        DrawUiText("Offline demo only - no payment is taken; live checkout is not connected.",
                   x + 34, y + 82, 14, Color{240, 194, 145, 255});
        for (std::size_t index = 0; index < packages.size(); ++index)
        {
            const nlohmann::json& package = packages[index];
            const int cardY = y + 112 + static_cast<int>(index) * 94;
            const Rectangle card{static_cast<float>(x + 34),
                                 static_cast<float>(cardY), 662.0F, 78.0F};
            DrawRectangleRounded(
                card, 0.12F, 6,
                selectedMenuItem_ == static_cast<int>(index)
                    ? Color{47, 69, 84, 255}
                    : Color{29, 38, 51, 255});
            DrawRectangleRoundedLinesEx(
                card, 0.12F, 6, 1.0F,
                selectedMenuItem_ == static_cast<int>(index)
                    ? Color{104, 206, 230, 255}
                    : Color{74, 91, 110, 255});
            DrawGemIcon(x + 67, cardY + 39);
            DrawUiText(TextFormat("%i GEMS", package.at("gems").get<int>()),
                       x + 91, cardY + 17, 18, Color{149, 224, 242, 255});
            DrawUiText(TextFormat("%i %s  (demo price)",
                                  package.at("priceVnd").get<int>(),
                                  balance_["gemStore"]["currency"]
                                      .get<std::string>().c_str()),
                       x + 450, cardY + 20, 15, Color{226, 211, 174, 255});
            DrawUiText(TextFormat("Package: %s", package.at("id").get<std::string>().c_str()),
                       x + 91, cardY + 45, 12, Color{177, 194, 209, 255});
        }
        DrawUiText(TextFormat("Current gem balance: %i", gemBalance_),
                   x + 36, y + 416, 15, Color{149, 224, 242, 255});
        DrawUiText("A real purchase must be verified and credited by the backend.",
                   x + 36, y + 446, 13, Color{184, 198, 210, 255});
    }
    else if (panel_ == Panel::Inventory)
    {
        DrawUiText(TextFormat("ITEMS  %i / %i",
                            static_cast<int>(inventory_.size()),
                            balance_["progression"]["inventoryLimit"].get<int>()),
                 x + 34, y + 83, 14, Color{184, 197, 211, 255});
        const int visibleItems = 12;
        const int firstItem =
            std::max(selectedMenuItem_ - visibleItems + 1, 0);
        for (int row = 0; row < visibleItems; ++row)
        {
            const int itemIndex = firstItem + row;
            if (itemIndex >= static_cast<int>(inventory_.size()))
            {
                break;
            }
            const nlohmann::json& item =
                inventory_[static_cast<std::size_t>(itemIndex)];
            const int rowY = y + 109 + row * 31;
            if (itemIndex == selectedMenuItem_)
            {
                DrawRectangleRounded(Rectangle{static_cast<float>(x + 30),
                                               static_cast<float>(rowY - 3),
                                               390.0F, 27.0F},
                                     0.18F, 5, Color{46, 57, 72, 255});
            }
            const std::string itemName =
                item.value("name", std::string("Unknown item"));
            const std::string rarity =
                item.value("rarity", std::string("Rare"));
            std::string displayName = itemName;
            if (item.value("type", std::string{}) == "Potion" ||
                item.value("type", std::string{}) == "Material")
            {
                DrawUiText(TextFormat("x%i", GetItemStackCount(item)),
                         x + 282, rowY + 5, 12,
                         Color{211, 220, 230, 255});
                if (displayName.size() > 25)
                {
                    displayName = displayName.substr(0, 22) + "...";
                }
            }
            DrawUiText(displayName.c_str(), x + 43, rowY + 3, 15,
                     GetRarityColor(rarity));
            DrawUiText(item.value("type", std::string{}).c_str(),
                     x + 330, rowY + 4, 12,
                     Color{175, 191, 206, 255});
            if (item.value("type", std::string{}) == "Equipment")
            {
                DrawUiText(TextFormat("PWR %i", GetItemPower(item)),
                           x + 265, rowY + 6, 9,
                           Color{247, 215, 146, 255});
            }
        }

        if (!inventory_.empty() && selectedMenuItem_ < static_cast<int>(inventory_.size()))
        {
            const nlohmann::json& item =
                inventory_[static_cast<std::size_t>(selectedMenuItem_)];
            const int detailsX = x + 443;
            const int detailsY = y + 105;
            DrawRectangleRounded(
                Rectangle{static_cast<float>(detailsX - 12),
                          static_cast<float>(detailsY - 13), 245.0F, 331.0F},
                0.08F, 6, Color{28, 35, 48, 255});
            DrawUiText(item.value("name", std::string{}).c_str(),
                     detailsX, detailsY, 16,
                     GetRarityColor(item.value("rarity", std::string("Rare"))));
            DrawUiText(item.value("slot", item.value("type", std::string{})).c_str(),
                     detailsX, detailsY + 28, 13,
                     Color{181, 196, 211, 255});
            const std::string itemType = item.value("type", std::string{});
            if (itemType == "Equipment")
            {
                DrawUiText(TextFormat("COMBAT POWER  %i", GetItemPower(item)),
                           detailsX, detailsY + 51, 14,
                           Color{247, 215, 146, 255});
            }
            if (itemType == "Potion" || itemType == "Material")
            {
                DrawUiText(TextFormat("Quantity: x%i", GetItemStackCount(item)),
                         detailsX, detailsY + 51, 13,
                         Color{211, 220, 230, 255});
            }
            if (item.contains("stats"))
            {
                int statY = detailsY + (itemType == "Equipment" ? 84 : 64);
                for (auto it = item["stats"].begin(); it != item["stats"].end(); ++it)
                {
                    DrawUiText(TextFormat("%s  +%.1f", it.key().c_str(),
                                        it.value().get<float>()),
                             detailsX, statY, 13,
                             Color{176, 222, 189, 255});
                    statY += 26;
                }
            }
            if (item.value("type", std::string{}) == "Potion")
            {
                DrawUiText("ENTER to use. Debuff potions", detailsX, detailsY + 155,
                         12, Color{186, 201, 214, 255});
                DrawUiText("require an enemy in range.", detailsX, detailsY + 175,
                         12, Color{186, 201, 214, 255});
            }
        }
    }
    else if (panel_ == Panel::Shop)
    {
        DrawUiText(selectedNpc_ == "Merchant"
                       ? "Potions and a level-50 class-change ticket."
                       : "Select a potion. Debuffs target the nearest nearby enemy.",
                 x + 34, y + 85, 14, Color{184, 198, 210, 255});
        const std::size_t shopCount =
            kPotionNames.size() + (selectedNpc_ == "Merchant" ? 1U : 0U);
        for (std::size_t index = 0; index < shopCount; ++index)
        {
            const int rowY = y + 116 + static_cast<int>(index) * 33;
            if (selectedMenuItem_ == static_cast<int>(index))
            {
                DrawRectangleRounded(Rectangle{static_cast<float>(x + 30),
                                               static_cast<float>(rowY - 4),
                                               660.0F, 29.0F},
                                     0.18F, 5, Color{47, 58, 74, 255});
            }
            if (index == kPotionNames.size())
            {
                DrawUiText("Class Change Ticket", x + 49, rowY + 2, 15,
                           Color{239, 190, 255, 255});
                DrawUiText("Unlocks another class change at level 50.",
                           x + 267, rowY + 4, 12,
                           Color{181, 194, 207, 255});
                DrawUiText(TextFormat("%i g",
                                      balance_["combat"].value(
                                          "classChangeTicketGold", 250000)),
                           x + panelWidth - 100, rowY + 2, 15, kGoldColor);
                continue;
            }
            DrawUiText(kPotionNames[index], x + 49, rowY + 2, 15, RAYWHITE);
            const std::string id = Lowercase(kPotionNames[index]);
            const char* description =
                id.find("health") != std::string::npos ? "Restore health"
                : id.find("stamina") != std::string::npos ? "Restore stamina"
                : id.find("attack") != std::string::npos ? "ATK up for 20 sec"
                : id.find("defense") != std::string::npos &&
                          id.find("break") == std::string::npos
                    ? "DEF up for 20 sec"
                : id.find("speed") != std::string::npos ? "Move speed up for 15 sec"
                : id.find("burn") != std::string::npos ? "Inflict burn damage"
                : id.find("poison") != std::string::npos ? "Inflict poison damage"
                : id.find("slow") != std::string::npos ? "Slow enemy movement"
                : id.find("weakness") != std::string::npos ? "Weaken enemy attack"
                                                            : "Reduce enemy defense";
            DrawUiText(description, x + 267, rowY + 4, 12,
                     Color{181, 194, 207, 255});
            DrawUiText(TextFormat("%i g",
                                balance_["loot"]["potionPrices"].value(
                                    std::string(kPotionNames[index]), 35)),
                     x + panelWidth - 80, rowY + 2, 15, kGoldColor);
        }
    }
    else if (panel_ == Panel::Upgrade)
    {
        const int maxWeaponLevel =
            balance_["progression"].value("weaponMaxLevel", 25);
        const bool weaponMaxed = upgradeLevel_ >= maxWeaponLevel;
        DrawUiText("Upgrade your weapon up to level 25 to unlock its passive.",
                   x + 39, y + 91, 15, Color{196, 207, 216, 255});
        DrawRectangleRounded(
            Rectangle{static_cast<float>(x + 36), static_cast<float>(y + 132),
                      658.0F, 150.0F},
            0.08F, 7, Color{31, 39, 53, 255});
        DrawUiText(TextFormat("WEAPON  LEVEL %i / %i  |  +%i ATK",
                              upgradeLevel_, maxWeaponLevel,
                              permanentAttackBonus_),
                   x + 59, y + 151, 21, Color{248, 220, 162, 255});
        DrawUiText(
            weaponMaxed
                ? TextFormat("%s passive: %i%% chance for %.1fx damage.",
                             balance_["combat"].value(
                                 "weaponPassiveName",
                                 std::string("Ember Echo")).c_str(),
                             balance_["combat"].value(
                                 "weaponPassiveChancePercent", 20),
                             balance_["combat"].value(
                                 "weaponPassiveDamageMultiplier", 1.5F))
                : TextFormat("Next level  %i  ->  %i",
                             upgradeLevel_, upgradeLevel_ + 1),
            x + 59, y + 191, 15,
            weaponMaxed ? Color{255, 190, 118, 255} : RAYWHITE);
        DrawUiText(
            weaponMaxed
                ? "MAX LEVEL - weapon passive unlocked"
                : TextFormat("Cost  %i gold  +  1 crafting material",
                             balance_["loot"]["upgradeBasePrice"].get<int>() +
                                 upgradeLevel_ * 55),
            x + 59, y + 227, 15,
            weaponMaxed ? Color{255, 190, 118, 255}
                        : Color{193, 200, 210, 255});
        DrawUiText(weaponMaxed ? "PASSIVE ACTIVE"
                               : "ENTER  Upgrade weapon",
                   x + 39, y + 308, 17,
                   weaponMaxed ? Color{255, 190, 118, 255}
                               : Color{157, 226, 175, 255});
    }
    else if (panel_ == Panel::StatUpgrade)
    {
        DrawUiText(TextFormat("LEVEL %i  |  AVAILABLE STAT POINTS: %i",
                            player_.GetLevel(), player_.GetAvailableStatPoints()),
                 x + 39, y + 91, 16, Color{248, 220, 162, 255});
        const std::array<const char*, 4> names{
            "Attack", "Defense", "Max Health", "Max Stamina"};
        const std::array<int, 4> values{
            player_.GetAttack() + permanentAttackBonus_,
            player_.GetDefense(), player_.GetMaxHealth(),
            static_cast<int>(player_.GetMaxStamina())};
        const std::array<const char*, 4> increments{
            "+1 ATK per point", "+1 DEF per point",
            "+10 Max HP per point", "+10 Max Stamina per point"};
        for (std::size_t index = 0; index < names.size(); ++index)
        {
            const int rowY = y + 135 + static_cast<int>(index) * 72;
            const bool selected = selectedMenuItem_ == static_cast<int>(index);
            const Rectangle row{static_cast<float>(x + 34),
                                static_cast<float>(rowY), 662.0F, 59.0F};
            DrawRectangleRounded(row, 0.12F, 6,
                                 selected ? Color{49, 62, 78, 255}
                                          : Color{29, 37, 51, 255});
            DrawRectangleRoundedLinesEx(
                row, 0.12F, 6, selected ? 2.0F : 1.0F,
                selected ? Color{237, 194, 123, 255}
                         : Color{82, 100, 120, 255});
            DrawUiText(names[index], x + 54, rowY + 8, 17, RAYWHITE);
            DrawUiText(increments[index], x + 54, rowY + 32, 12,
                     Color{175, 195, 209, 255});
            DrawUiText(TextFormat("Current: %i  |  Spent: %i",
                                values[index],
                                player_.GetStatUpgrades()[index]),
                     x + 375, rowY + 19, 14, Color{185, 224, 188, 255});
        }
        DrawUiText("Earn 5 stat points each time you level up.",
                 x + 39, y + 441, 14, Color{193, 204, 215, 255});
    }
    else if (panel_ == Panel::SkillTrainer)
    {
        const nlohmann::json& classData =
            balance_["classes"][GetClassId(player_.GetClass())];
        const nlohmann::json& skills = classData.at("skills");
        const int maximumSkillLevel =
            balance_["combat"].value("skillMaxLevel", 5);
        DrawUiText(TextFormat("%s  |  SKILL POINTS: %i",
                            classData.at("name").get<std::string>().c_str(),
                            skillPoints_),
                 x + 38, y + 86, 15, Color{248, 220, 162, 255});
        const std::size_t classIndex = GetClassIndex(player_.GetClass());
        for (std::size_t index = 0; index < skills.size() && index < 4; ++index)
        {
            const int rowY = y + 121 + static_cast<int>(index) * 78;
            const Rectangle row{static_cast<float>(x + 30),
                                static_cast<float>(rowY), 665.0F, 66.0F};
            const bool selected = selectedMenuItem_ == static_cast<int>(index);
            const bool learned = learnedSkills_[classIndex][index];
            const int skillLevel = skillLevels_[classIndex][index];
            DrawRectangleRounded(row, 0.12F, 6,
                                 selected ? Color{49, 62, 78, 255}
                                          : Color{29, 37, 51, 255});
            DrawRectangleRoundedLinesEx(
                row, 0.12F, 6, selected ? 2.0F : 1.0F,
                selected ? Color{237, 194, 123, 255}
                         : Color{82, 100, 120, 255});
            DrawUiText(skills[index].at("name").get<std::string>().c_str(),
                     x + 48, rowY + 8, 16,
                     learned ? Color{182, 225, 190, 255}
                             : Color{226, 216, 190, 255});
            DrawUiText(skills[index].at("description").get<std::string>().c_str(),
                     x + 48, rowY + 34, 11,
                     Color{180, 195, 209, 255});
            const std::string status = !learned
                                           ? TextFormat("LEARN  %i",
                                                        skills[index].at("pointCost")
                                                            .get<int>())
                                       : skillLevel >= maximumSkillLevel
                                           ? TextFormat("LV %i  MAX", skillLevel)
                                           : TextFormat("LV %i  UP %i",
                                                        skillLevel, skillLevel);
            const int statusWidth = MeasureUiText(status.c_str(), 12);
            DrawUiText(status.c_str(), x + 675 - statusWidth, rowY + 12, 12,
                     learned ? Color{157, 226, 175, 255}
                             : Color{248, 220, 162, 255});
        }
        DrawUiText("Upgrade learned skills; each next rank costs points equal to current rank.",
                 x + 39, y + 453, 12, Color{193, 204, 215, 255});
    }
    else if (panel_ == Panel::Equipment)
    {
        DrawUiText(TextFormat("TOTAL COMBAT POWER  %i", GetCombatPower()),
                   x + 38, y + 85, 15, Color{247, 215, 146, 255});
        DrawUiText("Select an equipped item to inspect its power and stats.",
                   x + 38, y + 104, 12, Color{192, 204, 214, 255});
        const int detailsX = x + 412;
        const int detailsY = y + 111;
        DrawRectangleRounded(
            Rectangle{static_cast<float>(detailsX),
                      static_cast<float>(detailsY), 286.0F, 348.0F},
            0.08F, 6, Color{28, 35, 48, 255});
        for (std::size_t index = 0; index < kEquipmentSlots.size(); ++index)
        {
            const int rowY = y + 122 + static_cast<int>(index) * 55;
            if (selectedEquipmentSlot_ == static_cast<int>(index))
            {
                DrawRectangleRounded(
                    GetEquipmentPanelSlotBounds(x, y, index),
                    0.18F, 5, Color{43, 54, 68, 255});
            }
            const auto item = std::find_if(
                equipment_.begin(), equipment_.end(),
                [&](const nlohmann::json& equipped)
                { return equipped.value("slot", std::string{}) == kEquipmentSlots[index]; });
            DrawUiText(kEquipmentSlots[index], x + 49, rowY, 16,
                     Color{209, 215, 222, 255});
            if (item != equipment_.end())
            {
                DrawUiText(item->value("name", std::string{}).c_str(),
                         x + 49, rowY + 20, 13,
                         GetRarityColor(item->value("rarity", std::string("Rare"))));
                DrawUiText(TextFormat("PWR %i", GetItemPower(*item)),
                           x + 265, rowY + 21, 10,
                           Color{247, 215, 146, 255});
            }
            else
            {
                DrawUiText("EMPTY", x + 49, rowY + 20, 12,
                         Color{116, 130, 147, 255});
            }
        }
        const std::string& selectedSlot =
            kEquipmentSlots[static_cast<std::size_t>(selectedEquipmentSlot_)];
        const auto selectedItem = std::find_if(
            equipment_.begin(), equipment_.end(),
            [&](const nlohmann::json& equipped)
            { return equipped.value("slot", std::string{}) == selectedSlot; });
        if (selectedItem != equipment_.end())
        {
            DrawUiText(selectedItem->value("name", std::string{}).c_str(),
                     detailsX + 15, detailsY + 15, 16,
                     GetRarityColor(
                         selectedItem->value("rarity", std::string("Rare"))));
            DrawUiText(selectedSlot.c_str(), detailsX + 15, detailsY + 42, 13,
                     Color{181, 196, 211, 255});
            DrawUiText(selectedItem->value("rarity", std::string("Rare")).c_str(),
                     detailsX + 15, detailsY + 63, 12,
                     GetRarityColor(
                         selectedItem->value("rarity", std::string("Rare"))));
            DrawUiText(TextFormat("COMBAT POWER  %i",
                                  GetItemPower(*selectedItem)),
                       detailsX + 15, detailsY + 84, 13,
                       Color{247, 215, 146, 255});
            DrawLine(detailsX + 15, detailsY + 108, detailsX + 270,
                     detailsY + 108, Color{77, 92, 110, 255});

            if (selectedItem->contains("stats") &&
                (*selectedItem)["stats"].is_object())
            {
                int statY = detailsY + 122;
                for (auto stat = (*selectedItem)["stats"].begin();
                     stat != (*selectedItem)["stats"].end(); ++stat)
                {
                    const std::string label =
                        stat.key() == "attack" ? "Attack"
                        : stat.key() == "defense" ? "Defense"
                        : stat.key() == "health" ? "Max Health"
                        : stat.key() == "stamina" ? "Max Stamina"
                        : stat.key() == "criticalChancePercent" ? "Crit Chance"
                        : stat.key() == "fireDamage" ? "Fire Damage"
                        : stat.key() == "attackSpeed" ? "Attack Speed"
                        : stat.key() == "moveSpeed" ? "Move Speed"
                                                     : stat.key();
                    DrawUiText(label.c_str(), detailsX + 15, statY, 12,
                             Color{186, 200, 214, 255});
                    DrawUiText(TextFormat("+%.1f%s", stat.value().get<float>(),
                                        stat.key() == "criticalChancePercent" ||
                                                stat.key() == "attackSpeed" ||
                                                stat.key() == "moveSpeed"
                                            ? "%"
                                            : ""),
                             detailsX + 195, statY, 12,
                             Color{176, 222, 189, 255});
                    statY += 27;
                }
            }
        }
        else
        {
            DrawUiText(selectedSlot.c_str(), detailsX + 15, detailsY + 20, 17,
                     Color{209, 215, 222, 255});
            DrawUiText("Nothing equipped in this slot.",
                     detailsX + 15, detailsY + 54, 12,
                     Color{162, 176, 192, 255});
            DrawUiText("Equip an item from Inventory",
                     detailsX + 15, detailsY + 76, 11,
                     Color{162, 176, 192, 255});
        }

        const Rectangle unequipButton{
            static_cast<float>(x + 414), static_cast<float>(y + 455),
            282.0F, 42.0F};
        const bool canUnequip = selectedItem != equipment_.end() &&
                                inventory_.size() < static_cast<std::size_t>(
                                    balance_["progression"]["inventoryLimit"]
                                        .get<int>());
        DrawRectangleRounded(unequipButton, 0.15F, 6,
                             canUnequip ? Color{104, 57, 63, 255}
                                        : Color{55, 57, 64, 255});
        DrawRectangleRoundedLinesEx(
            unequipButton, 0.15F, 6, 1.2F,
            canUnequip ? Color{200, 112, 119, 255}
                       : Color{91, 97, 106, 255});
        DrawTextCentered(
            selectedItem == equipment_.end()
                ? "EMPTY SLOT"
                : inventory_.size() >= static_cast<std::size_t>(
                      balance_["progression"]["inventoryLimit"].get<int>())
                    ? "INVENTORY FULL"
                    : "UNEQUIP ITEM",
            x + 555, y + 468, 14,
            canUnequip ? Color{255, 220, 218, 255}
                       : Color{160, 166, 174, 255});
    }
    else if (panel_ == Panel::Reforge)
    {
        DrawUiText("Reforge rerolls stats while preserving item slot and rarity.",
                 x + 37, y + 89, 14, Color{190, 203, 216, 255});
        const int reforgeCost =
            selectedMenuItem_ < static_cast<int>(inventory_.size())
                ? balance_["loot"]["reforgeBasePrice"].get<int>() +
                      inventory_[static_cast<std::size_t>(selectedMenuItem_)]
                              .value("price", 0) /
                          10
                : balance_["loot"]["reforgeBasePrice"].get<int>();
        DrawUiText(TextFormat("Cost: %i gold + 1 crafting material",
                            reforgeCost),
                 x + 37, y + 115, 14, Color{223, 194, 243, 255});
        if (inventory_.empty())
        {
            DrawUiText("Your inventory is empty.", x + 42, y + 164, 16,
                     Color{178, 191, 204, 255});
        }
        else
        {
            const int visibleItems = 10;
            const int firstItem =
                std::max(selectedMenuItem_ - visibleItems + 1, 0);
            for (int row = 0; row < visibleItems; ++row)
            {
                const int itemIndex = firstItem + row;
                if (itemIndex >= static_cast<int>(inventory_.size()))
                {
                    break;
                }
                const nlohmann::json& item =
                    inventory_[static_cast<std::size_t>(itemIndex)];
                const int rowY = y + 154 + row * 35;
                if (selectedMenuItem_ == itemIndex)
                {
                    DrawRectangleRounded(
                        Rectangle{static_cast<float>(x + 30),
                                  static_cast<float>(rowY - 4), 662.0F, 29.0F},
                        0.18F, 5, Color{45, 54, 70, 255});
                }
                DrawUiText(item.value("name", std::string{}).c_str(),
                         x + 47, rowY + 1, 15,
                         GetRarityColor(item.value("rarity", std::string("Rare"))));
                DrawUiText(item.value("type", std::string{}).c_str(),
                         x + 565, rowY + 3, 12,
                         Color{177, 191, 203, 255});
            }
        }
    }
    else if (panel_ == Panel::Guide)
    {
        const std::array<const char*, 8> lines{
            "Welcome, adventurer. Town is a safe zone: enemies cannot enter.",
            "The expedition board offers Ruins, Fortress, and Kingdom.",
            "Defeat 15 normal enemies. The Elite appears in its room automatically.",
            "Defeat the Elite before entering the Boss Room.",
            "Bosses have three health bars. Each phase increases the pressure.",
            "Boss victories guarantee a Legend and unlock the next region.",
            "Find the chest, equip gear in Inventory, and use buff potions.",
            "Spend crafting materials at the Blacksmith or Reforge Keeper."};
        int lineY = y + 105;
        for (const char* line : lines)
        {
            DrawCircle(x + 43, lineY + 8, 3.0F, kGoldColor);
            DrawUiText(line, x + 58, lineY, 15,
                     Color{208, 216, 223, 255});
            lineY += 42;
        }
        DrawUiText("J / LMB attack   K heavy attack   U class skill",
                 x + 40, y + 464, 15, Color{179, 204, 242, 255});
    }
    else if (panel_ == Panel::Pause)
    {
        DrawUiText("Your journey is automatically saved on important milestones.",
                 x + 38, y + 105, 16, Color{197, 207, 218, 255});
        DrawUiText("ENTER / ESC     Resume your adventure",
                 x + 52, y + 175, 18, RAYWHITE);
        DrawUiText("S               Save now",
                 x + 52, y + 223, 18, Color{171, 220, 182, 255});
        DrawUiText("Q               Return to the title screen",
                 x + 52, y + 271, 18, Color{241, 195, 155, 255});
        DrawUiText("F5               Quick save at any time",
                 x + 52, y + 319, 18, Color{193, 204, 216, 255});
        DrawUiText(TextFormat("%s  |  Level %i  |  %i gold",
                            player_.GetClassName(), player_.GetLevel(), gold_),
                 x + 50, y + 397, 16, kGoldColor);
    }
    else if (panel_ == Panel::Extensions)
    {
        const Rectangle urlBounds{
            static_cast<float>(x + 25), static_cast<float>(y + 90),
            680.0F, 42.0F};
        DrawUiText("Direct PNG URL (HTTPS only, maximum 10 MB):",
                   x + 28, y + 73, 14,
                   Color{190, 205, 218, 255});
        DrawRectangleRounded(urlBounds, 0.1F, 5,
                             Color{15, 21, 32, 255});
        DrawRectangleRoundedLinesEx(
            urlBounds, 0.1F, 5, 1.5F,
            selectedMenuItem_ == 0 ? Color{235, 196, 124, 255}
                                   : Color{79, 96, 116, 255});
        const std::string shownUrl =
            extensionUrl_.empty() ? "Paste or type a direct image URL..."
                                  : extensionUrl_;
        DrawUiText(shownUrl.c_str(), x + 39, y + 103, 13,
                   extensionUrl_.empty()
                       ? Color{118, 132, 150, 255}
                       : RAYWHITE);
        DrawUiText("Downloaded images are PNG only; scripts and plugins are never executed.",
                   x + 28, y + 157, 13, Color{190, 205, 218, 255});
        if (downloadedGraphics_.empty())
        {
            DrawUiText("No graphics extensions downloaded.",
                       x + 28, y + 207, 16,
                       Color{190, 205, 218, 255});
        }
        else
        {
            const int index = std::clamp(
                selectedGraphicIndex_, 0,
                static_cast<int>(downloadedGraphics_.size()) - 1);
            DrawUiText(
                TextFormat("Character graphic %i / %i",
                           index + 1,
                           static_cast<int>(downloadedGraphics_.size())),
                x + 28, y + 207, 16,
                Color{246, 222, 177, 255});
            DrawUiText(
                downloadedGraphics_[static_cast<std::size_t>(index)].path.c_str(),
                x + 28, y + 242, 12,
                Color{190, 205, 218, 255});
            const Texture2D texture =
                downloadedGraphics_[static_cast<std::size_t>(index)].texture;
            const float scale = std::min(
                110.0F / static_cast<float>(texture.width),
                110.0F / static_cast<float>(texture.height));
            DrawTextureEx(
                texture,
                Vector2{static_cast<float>(x + panelWidth / 2) -
                            static_cast<float>(texture.width) * scale / 2.0F,
                        static_cast<float>(y + 300)},
                0.0F, scale, WHITE);
        }
    }
    else if (panel_ == Panel::AdminBalance)
    {
        const auto pointer = balanceFieldPaths_.empty()
                                 ? nlohmann::json::json_pointer("/")
                                 : nlohmann::json::json_pointer(
                                       balanceFieldPaths_[static_cast<std::size_t>(
                                           balanceFieldSelection_)]);
        const int rowCount = std::min(
            12, static_cast<int>(balanceFieldPaths_.size()) -
                    balanceFieldOffset_);
        for (int row = 0; row < rowCount; ++row)
        {
            const int index = balanceFieldOffset_ + row;
            const int rowY = y + 82 + row * 28;
            const bool selected = index == balanceFieldSelection_;
            if (selected)
            {
                DrawRectangleRounded(
                    Rectangle{static_cast<float>(x + 20),
                              static_cast<float>(rowY - 4),
                              static_cast<float>(panelWidth - 40), 25.0F},
                    0.12F, 4, Color{46, 58, 74, 255});
            }
            const std::string& path =
                balanceFieldPaths_[static_cast<std::size_t>(index)];
            const nlohmann::json value =
                balance_.at(nlohmann::json::json_pointer(path));
            const std::string entry =
                path.substr(1) + " = " + value.dump();
            DrawUiText(entry.c_str(), x + 32, rowY, 12,
                       selected ? Color{255, 230, 177, 255} : RAYWHITE);
        }
        if (!balanceFieldPaths_.empty())
        {
            const nlohmann::json value = balance_.at(pointer);
            const std::string label =
                balanceEditorEditing_
                    ? "New JSON value: " + balanceEditorValue_
                    : "Selected value: " + value.dump();
            DrawUiText(label.c_str(), x + 28, y + 433, 14,
                       balanceEditorEditing_
                           ? Color{255, 230, 177, 255}
                           : Color{190, 205, 218, 255});
        }
        DrawUiText(
            balanceEditorDirty_
                ? "Unsaved changes - validate and save to apply globally."
                : "Edits affect future game calculations after saving.",
            x + 28, y + 464, 13,
            balanceEditorDirty_ ? Color{255, 184, 145, 255}
                                : Color{190, 205, 218, 255});
    }
    else if (panel_ == Panel::Settings)
    {
        const std::array<const char*, 5> options{
            IsWindowFullscreen() ? "Window mode: Fullscreen" : "Window mode: Windowed",
            showFps_ ? "FPS counter: On" : "FPS counter: Off",
            "Graphics extensions",
            isAdministrator_ ? "Administrator: edit game balance"
                             : "Return to game",
            "Return to game"};
        const std::size_t optionCount = isAdministrator_ ? 5U : 4U;
        for (std::size_t index = 0; index < optionCount; ++index)
        {
            const int rowY = y + 136 + static_cast<int>(index) * 63;
            if (selectedMenuItem_ == static_cast<int>(index))
            {
                DrawRectangleRounded(
                    Rectangle{static_cast<float>(x + 34),
                              static_cast<float>(rowY - 9), 660.0F, 46.0F},
                    0.18F, 6, Color{46, 58, 74, 255});
            }
            DrawUiText(options[index], x + 57, rowY, 17, RAYWHITE);
        }
        DrawUiText("F10 Toggle fullscreen   F11 Toggle FPS counter",
                 x + 43, y + 395, 15, Color{185, 200, 215, 255});
    }

    drawFooter();
}
} // namespace pixelgame
