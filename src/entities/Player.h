#pragma once

#include "raylib.h"
#include "world/Map.h"

#include <array>
#include <string>
#include <vector>

namespace pixelgame
{
enum class PlayerClass
{
    Knight,
    Lancer,
    Tanker
};

enum class StatUpgrade
{
    Attack,
    Defense,
    Health,
    Stamina
};

struct StatBonus
{
    float attack = 0.0F;
    float defense = 0.0F;
    float health = 0.0F;
    float stamina = 0.0F;
    float criticalChance = 0.0F;
    float fireDamage = 0.0F;
    float attackSpeed = 0.0F;
    float moveSpeed = 0.0F;

    StatBonus& operator+=(const StatBonus& other);
};

struct StatusEffect
{
    std::string id;
    std::string name;
    float remaining = 0.0F;
    float value = 0.0F;
    float tickInterval = 1.0F;
    float nextTick = 1.0F;
    bool damageOverTime = false;
    bool beneficial = true;
};

class Player
{
public:
    Player();

    void SetClass(PlayerClass playerClass, Vector2 spawn,
                  int health, int stamina, int attack, int defense,
                  float range, float moveSpeed, float criticalChance,
                  float attackCooldown, const char* skillName);
    void SetPosition(Vector2 position);
    void RestoreProgress(int level, int experience, int experienceToNextLevel,
                         int health, float stamina, int maxLevel);
    void RestoreStatProgress(int availablePoints,
                             const std::array<int, 4>& upgrades);
    void SetEquipmentBonuses(StatBonus bonuses);
    void SetClimateMultipliers(float moveSpeed, float staminaRegeneration,
                               float attackDamage);
    void Update(float deltaTime, const Map& map, Vector2 mouseWorldPosition,
                bool allowActions = true);
    void Draw(Texture2D skin = {}) const;
    void TakeDamage(int damage, Vector2 knockback);
    void Heal(int amount);
    void RestoreStamina(float amount);
    void ActivateAttackSpeedBoost(float duration, float multiplier);
    void AddExperience(int experience, int baseExperience, int experienceIncrease,
                       int maxLevel);
    [[nodiscard]] bool SpendStatPoint(StatUpgrade stat);
    void ApplyEffect(StatusEffect effect);
    void RemoveEffect(const std::string& id);

    [[nodiscard]] bool IsAlive() const;
    [[nodiscard]] bool DidStartAttack() const;
    [[nodiscard]] bool IsHeavyAttack() const;
    [[nodiscard]] Rectangle GetBounds() const;
    [[nodiscard]] Rectangle GetAttackHitbox(float rangeBonus = 0.0F,
                                            float widthBonus = 0.0F) const;
    [[nodiscard]] Vector2 GetPosition() const;
    [[nodiscard]] Vector2 GetFacing() const;
    [[nodiscard]] PlayerClass GetClass() const;
    [[nodiscard]] const char* GetClassName() const;
    [[nodiscard]] const char* GetSkillName() const;
    [[nodiscard]] int GetHealth() const;
    [[nodiscard]] int GetMaxHealth() const;
    [[nodiscard]] int GetLevel() const;
    [[nodiscard]] int GetAvailableStatPoints() const;
    [[nodiscard]] const std::array<int, 4>& GetStatUpgrades() const;
    [[nodiscard]] int GetExperience() const;
    [[nodiscard]] int GetExperienceToNextLevel() const;
    [[nodiscard]] int GetAttack() const;
    [[nodiscard]] int GetDefense() const;
    [[nodiscard]] float GetAttackRange() const;
    [[nodiscard]] float GetCriticalChance() const;
    [[nodiscard]] float GetMoveSpeed() const;
    [[nodiscard]] float GetStamina() const;
    [[nodiscard]] float GetMaxStamina() const;
    [[nodiscard]] const std::vector<StatusEffect>& GetEffects() const;
    [[nodiscard]] float GetAttackUpMultiplier() const;
    [[nodiscard]] float GetDefenseUpMultiplier() const;
    [[nodiscard]] float GetFireDamageBonus() const;
    [[nodiscard]] float GetEffectValue(const char* id) const;

private:
    void Move(Vector2 displacement, const Map& map);
    void UpdateEffects(float deltaTime);
    [[nodiscard]] bool HasEffect(const char* id) const;

    PlayerClass playerClass_ = PlayerClass::Knight;
    Vector2 position_{};
    Vector2 facing_{1.0F, 0.0F};
    Vector2 dashDirection_{1.0F, 0.0F};
    Vector2 knockback_{};
    StatBonus baseStats_{};
    StatBonus equipmentBonuses_{};
    std::vector<StatusEffect> effects_;
    std::string skillName_ = "Whirlwind";
    int health_ = 100;
    int level_ = 1;
    int experience_ = 0;
    int experienceToNextLevel_ = 90;
    int availableStatPoints_ = 0;
    std::array<int, 4> statUpgrades_{};
    float attackRange_ = 54.0F;
    float moveSpeed_ = 170.0F;
    float baseCriticalChance_ = 5.0F;
    float baseAttackCooldown_ = 0.36F;
    float stamina_ = 100.0F;
    float attackCooldown_ = 0.0F;
    float attackAnimation_ = 0.0F;
    float dashDuration_ = 0.0F;
    float invulnerability_ = 0.0F;
    float attackSpeedBoostRemaining_ = 0.0F;
    float classAttackSpeedMultiplier_ = 1.0F;
    float climateMoveSpeedMultiplier_ = 1.0F;
    float climateStaminaMultiplier_ = 1.0F;
    float climateAttackMultiplier_ = 1.0F;
    float damageTickAccumulator_ = 0.0F;
    bool attackStarted_ = false;
    bool heavyAttack_ = false;
};
} // namespace pixelgame
