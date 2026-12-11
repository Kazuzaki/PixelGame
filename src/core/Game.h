#pragma once

#include "entities/Player.h"
#include "world/Map.h"

#include <nlohmann/json.hpp>
#include <raylib.h>

#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace pixelgame
{
class Game
{
public:
    Game();
    ~Game();

    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    void Run();

private:
    struct Enemy
    {
        std::string name;
        Vector2 position{};
        Vector2 home{};
        int health = 1;
        int maxHealth = 1;
        int attack = 1;
        int defense = 0;
        int experienceReward = 1;
        int goldReward = 1;
        int phase = 0;
        int healthBars = 1;
        int attackPattern = 0;
        float speed = 65.0F;
        float attackCooldown = 0.0F;
        float attackWindup = 0.0F;
        float teleportCooldown = 0.0F;
        float summonCooldown = 0.0F;
        float hitFlash = 0.0F;
        float hurtTimer = 0.0F;
        float detectionTimer = 0.0F;
        float attackRange = 58.0F;
        float detectRange = 430.0F;
        float leashRange = 700.0F;
        Vector2 facing{1.0F, 0.0F};
        int packId = -1;
        int packMemberIndex = 0;
        std::uint64_t lastAttackToken = 0;
        std::string state = "Idle";
        bool alive = true;
        bool elite = false;
        bool boss = false;
        bool summoned = false;
        bool active = true;
        bool trainingDummy = false;
        std::vector<std::string> hitAttacks;
        std::vector<StatusEffect> effects;
        bool lowHealthAbilityTriggered = false;
        bool bossImmortal = false;
        int immortalityDamageNeeded = 0;
        int immortalityDamageTaken = 0;
    };

    struct EnemyPack
    {
        int memberCount = 0;
        int nextAttacker = 0;
        int volleyRemaining = 0;
        float attackTimer = 0.0F;
    };

    struct FloatingText
    {
        std::string text;
        Vector2 position{};
        Color color{};
        float remaining = 0.8F;
    };

    struct BossPillar
    {
        Vector2 position{};
        int health = 80;
        int maxHealth = 80;
        bool active = true;
    };

    struct PendingSummon
    {
        std::string name;
        Vector2 position{};
        bool elite = false;
        bool boss = false;
        bool summoned = true;
    };

    struct DownloadedGraphic
    {
        std::string path;
        Texture2D texture{};
    };

    enum class Screen
    {
        Title,
        Playing,
        GameOver,
        Victory
    };

    enum class TitleView
    {
        MainMenu,
        ClassSelect,
        Login,
        Register
    };

    enum class Panel
    {
        None,
        MapSelect,
        PortalSelect,
        Inventory,
        GemShop,
        Storage,
        Shop,
        Upgrade,
        StatUpgrade,
        Equipment,
        SkillTrainer,
        ClassChange,
        Reforge,
        Guide,
        LeaderboardSelect,
        Tower,
        CombatPower,
        Pause,
        Settings,
        Extensions,
        AdminBalance
    };

    void LoadBalanceData();
    void MigrateBalanceData(nlohmann::json& data) const;
    void ValidateBalanceData(const nlohmann::json& data) const;
    void LoadDownloadedExtensions();
    void DownloadGraphicsExtension();
    void RefreshBalanceFieldPaths();
    void SaveAdminBalance();
    void StartNewGame(PlayerClass playerClass);
    void ContinueGame();
    void SaveGame();
    void AuthenticateAccount(bool registerAccount);
    void ProcessRemoteSaveSync(float deltaTime);
    void ApplyEquipmentBonuses();
    void EnterMap(WorldId world);
    void TravelToSelectedExpedition();
    void TravelToSelectedPortal();
    [[nodiscard]] std::vector<WorldId> GetPortalDestinations() const;
    void PrepareCombatMap();
    void GenerateEnemy(const std::string& name, Vector2 spawn, bool elite = false,
                       bool boss = false, bool summoned = false);
    void ActivateElite();
    void ActivateBoss();
    void EnterTowerFloor();
    void LoadTowerLeaderboard();
    void LoadCombatPowerLeaderboard();
    void UpdateTowerLeaderboard();
    void UpdateCombatPowerLeaderboard();
    void ReturnFromBossRoom();
    void ResetBossPillars();
    void DamageBossPillar(BossPillar& pillar, int damage);
    [[nodiscard]] bool IsBossShielded() const;
    void Update(float deltaTime);
    void UpdatePlaying(float deltaTime);
    void UpdateEnemies(float deltaTime);
    void UpdateEnemy(Enemy& enemy, float deltaTime);
    void UpdateCamera(float deltaTime);
    void HandleInput();
    void HandleTitleInput();
    void HandleInteraction();
    void HandlePanelInput();
    void UsePotion(std::size_t index);
    void HandlePlayerAttack();
    void HandlePlayerSkill(std::size_t skillIndex);
    void HandleSpecialSkill();
    void ChangeClass(PlayerClass playerClass, bool useTicket);
    void LearnSkill(std::size_t skillIndex);
    void UpgradeSkill(std::size_t skillIndex);
    void HandleDefeat(Enemy& enemy);
    void HandleBossPhaseChange(Enemy& boss);
    void TriggerBossLowHealthAbility(Enemy& enemy);
    void DamageEnemy(Enemy& enemy, int rawDamage, const char* attackId,
                     bool critical = false);
    void DamagePlayer(Enemy& enemy);
    void ApplyEnemyEffect(Enemy& enemy, const std::string& id,
                          float duration, float value);
    void ResolveDeath();
    void AwardReward(Enemy& enemy);
    void GenerateLoot(const char* source);
    [[nodiscard]] nlohmann::json GenerateItem(const char* source);
    [[nodiscard]] StatBonus GetEquipmentBonuses() const;
    [[nodiscard]] int GetCombatPower() const;
    [[nodiscard]] int GetItemPower(const nlohmann::json& item) const;
    [[nodiscard]] int RandomInt(int minimum, int maximum);
    [[nodiscard]] float RandomFloat(float minimum, float maximum);
    [[nodiscard]] bool Near(Vector2 point, float distance) const;
    [[nodiscard]] int GetNormalEnemiesRemaining() const;
    [[nodiscard]] int GetOwnedPotionCount(const std::string& name) const;
    [[nodiscard]] std::string GetSavePath() const;
    [[nodiscard]] const nlohmann::json& GetCurrentMapData() const;
    [[nodiscard]] std::string GetCurrentMapId() const;
    void ApplyClimate(WorldId world);
    [[nodiscard]] int GetCurrentMapIndex() const;
    [[nodiscard]] bool IsCombatMap() const;
    [[nodiscard]] bool HasEquipmentSlot(const std::string& slot) const;
    [[nodiscard]] bool HasDefeatedEliteOnCurrentMap() const;

    void Draw() const;
    void DrawTitleScreen() const;
    void DrawWorld() const;
    void DrawTown() const;
    void DrawEnemies() const;
    void DrawPlayerHud() const;
    void DrawMinimap() const;
    void DrawTutorialGuide() const;
    void DrawPanel() const;
    void DrawFloatingText() const;
    void DrawHealthBar(Rectangle bounds, float fraction, Color color) const;
    void DrawTextCentered(const char* text, int centerX, int y,
                          int fontSize, Color color) const;
    void ShowMessage(std::string message, Color color = RAYWHITE);
    [[nodiscard]] Color GetEnemyColor(const Enemy& enemy) const;
    [[nodiscard]] Color GetRarityColor(const std::string& rarity) const;
    [[nodiscard]] const char* GetEnemyStateText(const Enemy& enemy) const;

    // Inventory helpers
    void AddToInventory(nlohmann::json item);

    nlohmann::json balance_;
    nlohmann::json save_;
    nlohmann::json towerLeaderboard_ = nlohmann::json::array();
    nlohmann::json combatPowerLeaderboard_ = nlohmann::json::array();
    Player player_;
    Map map_;
    std::vector<Enemy> enemies_;
    std::vector<EnemyPack> enemyPacks_;
    std::vector<BossPillar> bossPillars_;
    std::vector<PendingSummon> pendingSummons_;
    std::vector<nlohmann::json> inventory_;
    std::vector<nlohmann::json> storage_;
    std::vector<nlohmann::json> equipment_;
    std::array<std::string, 4> quickPotionSlots_{};
    std::vector<FloatingText> floatingTexts_;
    std::vector<DownloadedGraphic> downloadedGraphics_;
    std::array<bool, 3> mapUnlocked_{{false, false, false}};
    std::array<bool, 3> bossesCompleted_{{false, false, false}};
    std::array<bool, 3> elitesDefeatedProgress_{};
    std::array<std::array<bool, 5>, 3> chestClaimed_{};
    std::mt19937 random_;
    Camera2D camera_{};
    WorldId currentWorld_ = WorldId::Town;
    Screen screen_ = Screen::Title;
    TitleView titleView_ = TitleView::MainMenu;
    Panel panel_ = Panel::None;
    PlayerClass selectedClass_ = PlayerClass::Knight;
    Vector2 savedPlayerPosition_{};
    Vector2 bossRoomReturnPosition_{};
    std::string selectedNpc_;
    std::string message_;
    std::string chosenItemName_;
    std::string savePath_;
    std::string towerLeaderboardPath_;
    std::string combatPowerLeaderboardPath_;
    std::string accountUsername_;
    std::string accountPassword_;
    std::string accountPasswordConfirm_;
    std::string activeAccountLabel_;
    std::string authToken_;
    std::string extensionUrl_;
    std::string balanceEditorValue_;
    std::vector<std::string> balanceFieldPaths_;
    nlohmann::json balanceEditorOriginalValue_;
    Color messageColor_{RAYWHITE};
    float messageTimer_ = 0.0F;
    float remoteSaveSyncTimer_ = 0.0F;
    std::array<float, 4> skillCooldowns_{};
    float specialSkillCooldown_ = 0.0F;
    float enemyAttackTimer_ = 0.0F;
    float enemyDotTimer_ = 0.0F;
    float phaseTransitionTimer_ = 0.0F;
    int selectedMenuItem_ = 0;
    int gold_ = 0;
    int gemBalance_ = 0;
    int materials_ = 0;
    int totalQuestKills_ = 0;
    int normalEnemiesDefeated_ = 0;
    int upgradeLevel_ = 0;
    int permanentAttackBonus_ = 0;
    int potionSelection_ = 0;
    int storagePane_ = 0;
    int storageEquipmentSelection_ = 0;
    int selectedEquipmentSlot_ = 0;
    int totalBossesDefeated_ = 0;
    int highestTowerFloor_ = 0;
    int currentTowerFloor_ = 0;
    int skillPoints_ = 0;
    std::array<std::array<int, 4>, 3> skillLevels_{};
    int accountFieldFocus_ = 0;
    int selectedGraphicIndex_ = -1;
    int balanceFieldSelection_ = 0;
    int balanceFieldOffset_ = 0;
    int seasonIndex_ = 3;
    int weatherIndex_ = 0;
    float enemySpeedMultiplier_ = 1.0F;
    float enemyAttackMultiplier_ = 1.0F;
    float enemyDetectionMultiplier_ = 1.0F;
    std::uint64_t attackToken_ = 0;
    bool eliteAvailable_ = false;
    bool eliteDefeated_ = false;
    bool bossActive_ = false;
    bool bossDefeated_ = false;
    bool bossRoomActive_ = false;
    bool towerRoomActive_ = false;
    bool bossEntryPending_ = false;
    bool bossExitPending_ = false;
    bool resumeAvailable_ = false;
    bool classChosen_ = false;
    bool freeClassChangeUsed_ = false;
    bool leaderboardFromSelector_ = false;
    bool isHeavyAttack_ = false;
    bool saveFound_ = false;
    bool remoteSaveDirty_ = false;
    bool isAdministrator_ = false;
    bool balanceEditorEditing_ = false;
    bool balanceEditorDirty_ = false;
    bool showFps_ = false;
    bool storageEquipmentFocus_ = false;
    std::array<std::array<bool, 4>, 3> learnedSkills_{};
};
} // namespace pixelgame
