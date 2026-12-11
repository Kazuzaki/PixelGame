#include "entities/Player.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace pixelgame
{
namespace
{
constexpr float kPlayerWidth = 25.0F;
constexpr float kPlayerHeight = 30.0F;
constexpr float kDodgeStaminaCost = 28.0F;
constexpr float kHeavyStaminaCost = 24.0F;
constexpr float kDashDuration = 0.17F;
constexpr float kDashSpeed = 520.0F;
constexpr float kInvulnerabilityAfterHit = 0.45F;
constexpr float kPi = 3.14159265358979323846F;

Vector2 Normalize(Vector2 direction)
{
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
    if (length <= 0.001F)
    {
        return Vector2{0.0F, 0.0F};
    }
    return Vector2{direction.x / length, direction.y / length};
}
} // namespace

StatBonus& StatBonus::operator+=(const StatBonus& other)
{
    attack += other.attack;
    defense += other.defense;
    health += other.health;
    stamina += other.stamina;
    criticalChance += other.criticalChance;
    fireDamage += other.fireDamage;
    attackSpeed += other.attackSpeed;
    moveSpeed += other.moveSpeed;
    return *this;
}

Player::Player() = default;

void Player::SetPosition(Vector2 position)
{
    position_ = position;
}

void Player::RestoreProgress(int level, int experience, int experienceToNextLevel,
                             int health, float stamina, int maxLevel)
{
    level_ = std::clamp(level, 1, std::max(maxLevel, 1));
    experience_ = level_ >= maxLevel ? 0 : std::max(experience, 0);
    experienceToNextLevel_ = std::max(experienceToNextLevel, 1);
    health_ = std::clamp(health, 1, GetMaxHealth());
    stamina_ = std::clamp(stamina, 0.0F, GetMaxStamina());
}

void Player::RestoreStatProgress(int availablePoints,
                                 const std::array<int, 4>& upgrades)
{
    availableStatPoints_ = std::max(availablePoints, 0);
    statUpgrades_ = upgrades;
    for (int& upgrade : statUpgrades_)
    {
        upgrade = std::max(upgrade, 0);
    }

    baseStats_.attack += static_cast<float>(statUpgrades_[0]);
    baseStats_.defense += static_cast<float>(statUpgrades_[1]);
    baseStats_.health += static_cast<float>(statUpgrades_[2] * 10);
    baseStats_.stamina += static_cast<float>(statUpgrades_[3] * 10);
}

void Player::SetClass(PlayerClass playerClass, Vector2 spawn,
                      int health, int stamina, int attack, int defense,
                      float range, float moveSpeed, float criticalChance,
                      float attackCooldown, const char* skillName)
{
    playerClass_ = playerClass;
    position_ = spawn;
    facing_ = Vector2{1.0F, 0.0F};
    dashDirection_ = facing_;
    knockback_ = Vector2{0.0F, 0.0F};
    baseStats_ = StatBonus{static_cast<float>(attack), static_cast<float>(defense),
                           static_cast<float>(health), static_cast<float>(stamina),
                           criticalChance, 0.0F, 0.0F, 0.0F};
    equipmentBonuses_ = {};
    effects_.clear();
    skillName_ = skillName;
    health_ = health;
    level_ = 1;
    experience_ = 0;
    experienceToNextLevel_ = 90;
    availableStatPoints_ = 0;
    statUpgrades_ = {};
    attackRange_ = range;
    moveSpeed_ = moveSpeed;
    baseCriticalChance_ = criticalChance;
    baseAttackCooldown_ = attackCooldown;
    stamina_ = static_cast<float>(stamina);
    attackCooldown_ = 0.0F;
    attackAnimation_ = 0.0F;
    dashDuration_ = 0.0F;
    invulnerability_ = 0.0F;
    attackSpeedBoostRemaining_ = 0.0F;
    classAttackSpeedMultiplier_ = 1.0F;
    damageTickAccumulator_ = 0.0F;
    attackStarted_ = false;
    heavyAttack_ = false;
}

void Player::SetEquipmentBonuses(StatBonus bonuses)
{
    const int oldMaximum = GetMaxHealth();
    equipmentBonuses_ = bonuses;
    const int newMaximum = GetMaxHealth();
    if (newMaximum > oldMaximum)
    {
        health_ = std::min(health_ + newMaximum - oldMaximum, newMaximum);
    }
    else
    {
        health_ = std::min(health_, newMaximum);
    }
    stamina_ = std::min(stamina_, GetMaxStamina());
}

void Player::SetClimateMultipliers(float moveSpeed, float staminaRegeneration,
                                   float attackDamage)
{
    climateMoveSpeedMultiplier_ = std::clamp(moveSpeed, 0.5F, 1.5F);
    climateStaminaMultiplier_ = std::clamp(staminaRegeneration, 0.5F, 1.5F);
    climateAttackMultiplier_ = std::clamp(attackDamage, 0.5F, 1.5F);
}

void Player::Update(float deltaTime, const Map& map, Vector2 mouseWorldPosition,
                    bool allowActions)
{
    attackStarted_ = false;
    heavyAttack_ = false;
    attackSpeedBoostRemaining_ =
        std::max(attackSpeedBoostRemaining_ - deltaTime, 0.0F);
    const float classAttackSpeedMultiplier =
        attackSpeedBoostRemaining_ > 0.0F ? classAttackSpeedMultiplier_ : 1.0F;
    const float attackSlowMultiplier =
        1.0F + std::clamp(GetEffectValue("attack_slow"), 0.0F, 1.0F);
    attackCooldown_ = std::max(
        attackCooldown_ - deltaTime * classAttackSpeedMultiplier /
                              attackSlowMultiplier,
        0.0F);
    attackAnimation_ = std::max(attackAnimation_ - deltaTime, 0.0F);
    dashDuration_ = std::max(dashDuration_ - deltaTime, 0.0F);
    invulnerability_ = std::max(invulnerability_ - deltaTime, 0.0F);
    UpdateEffects(deltaTime);

    Vector2 input{
        static_cast<float>(IsKeyDown(KEY_D)) - static_cast<float>(IsKeyDown(KEY_A)),
        static_cast<float>(IsKeyDown(KEY_S)) - static_cast<float>(IsKeyDown(KEY_W))};
    input = Normalize(input);

    if (input.x != 0.0F || input.y != 0.0F)
    {
        facing_ = input;
    }

    const bool sprinting = allowActions && IsKeyDown(KEY_LEFT_SHIFT) &&
                           (input.x != 0.0F || input.y != 0.0F) &&
                           stamina_ > 0.0F && dashDuration_ <= 0.0F;
    if (sprinting)
    {
        stamina_ = std::max(stamina_ - 22.0F * deltaTime, 0.0F);
    }
    else if (dashDuration_ <= 0.0F)
    {
        stamina_ = std::min(stamina_ + 19.0F * climateStaminaMultiplier_ *
                                            deltaTime,
                            GetMaxStamina());
    }

    if (allowActions && IsKeyPressed(KEY_SPACE) && stamina_ >= kDodgeStaminaCost &&
        dashDuration_ <= 0.0F)
    {
        dashDirection_ = (input.x != 0.0F || input.y != 0.0F) ? input : facing_;
        stamina_ -= kDodgeStaminaCost;
        dashDuration_ = kDashDuration;
        invulnerability_ = std::max(invulnerability_, kDashDuration);
    }

    if (dashDuration_ > 0.0F)
    {
        Move(Vector2{dashDirection_.x * kDashSpeed * deltaTime,
                     dashDirection_.y * kDashSpeed * deltaTime},
             map);
    }
    else
    {
        float speed = GetMoveSpeed() * climateMoveSpeedMultiplier_;
        if (HasEffect("speed_up"))
        {
            speed *= 1.0F + GetEffectValue("speed_up");
        }
        if (HasEffect("slow"))
        {
            speed *= 1.0F - GetEffectValue("slow");
        }
        if (sprinting)
        {
            speed *= 1.44F;
        }

        Move(Vector2{input.x * speed * deltaTime + knockback_.x * deltaTime,
                     input.y * speed * deltaTime + knockback_.y * deltaTime},
             map);
        const float knockbackDecay = std::exp(-8.0F * deltaTime);
        knockback_.x *= knockbackDecay;
        knockback_.y *= knockbackDecay;
    }

    if (!allowActions || attackCooldown_ > 0.0F)
    {
        return;
    }

    const bool heavyPressed = IsKeyPressed(KEY_K);
    const bool lightPressed = IsKeyPressed(KEY_J) ||
                              IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (!heavyPressed && !lightPressed)
    {
        return;
    }
    if (heavyPressed && stamina_ < kHeavyStaminaCost)
    {
        return;
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        const Vector2 aim = Normalize(Vector2{mouseWorldPosition.x - position_.x,
                                              mouseWorldPosition.y - position_.y});
        if (aim.x != 0.0F || aim.y != 0.0F)
        {
            facing_ = aim;
        }
    }

    heavyAttack_ = heavyPressed;
    if (heavyAttack_)
    {
        stamina_ -= kHeavyStaminaCost;
    }

    const float attackSpeedMultiplier = std::clamp(
        1.0F + equipmentBonuses_.attackSpeed / 100.0F, 0.55F, 2.0F);
    attackCooldown_ = baseAttackCooldown_ / attackSpeedMultiplier;
    attackAnimation_ = heavyAttack_ ? 0.24F : 0.14F;
    attackStarted_ = true;
}

void Player::Move(Vector2 displacement, const Map& map)
{
    Vector2 nextPosition{position_.x + displacement.x, position_.y};
    if (!map.Collides(Rectangle{nextPosition.x - kPlayerWidth / 2.0F,
                                nextPosition.y - kPlayerHeight / 2.0F,
                                kPlayerWidth, kPlayerHeight}))
    {
        position_.x = nextPosition.x;
    }

    nextPosition = Vector2{position_.x, position_.y + displacement.y};
    if (!map.Collides(Rectangle{nextPosition.x - kPlayerWidth / 2.0F,
                                nextPosition.y - kPlayerHeight / 2.0F,
                                kPlayerWidth, kPlayerHeight}))
    {
        position_.y = nextPosition.y;
    }
}

void Player::UpdateEffects(float deltaTime)
{
    for (StatusEffect& effect : effects_)
    {
        effect.remaining -= deltaTime;
        if (effect.damageOverTime)
        {
            effect.nextTick -= deltaTime;
            while (effect.nextTick <= 0.0F && effect.remaining > 0.0F)
            {
                health_ = std::max(health_ - static_cast<int>(effect.value), 0);
                effect.nextTick += effect.tickInterval;
            }
        }
    }

    effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                  [](const StatusEffect& effect)
                                  { return effect.remaining <= 0.0F; }),
                   effects_.end());
}

void Player::Draw(Texture2D skin) const
{
    const Color bodyColor = invulnerability_ > 0.0F &&
                                    static_cast<int>(invulnerability_ * 18.0F) % 2 == 0
                                ? Color{241, 243, 255, 255}
                                : playerClass_ == PlayerClass::Knight
                                      ? Color{78, 145, 219, 255}
                                      : playerClass_ == PlayerClass::Lancer
                                            ? Color{102, 211, 181, 255}
                                            : Color{224, 154, 96, 255};
    const Color auraColor = Color{bodyColor.r, bodyColor.g, bodyColor.b, 90};
    const Color glowColor = Color{bodyColor.r, bodyColor.g, bodyColor.b, 170};

    DrawCircleV(Vector2{position_.x, position_.y + 10.0F}, 30.0F, auraColor);
    DrawCircleV(Vector2{position_.x, position_.y + 10.0F}, 18.0F, glowColor);
    DrawEllipse(static_cast<int>(position_.x), static_cast<int>(position_.y + 14.0F),
                17.0F, 7.0F, Color{0, 0, 0, 78});
    if (skin.id != 0)
    {
        const float width = static_cast<float>(skin.width);
        const float height = static_cast<float>(skin.height);
        const float scale = std::min(52.0F / width, 58.0F / height);
        const Rectangle destination{
            position_.x - width * scale / 2.0F,
            position_.y - height * scale / 2.0F,
            width * scale,
            height * scale};
        DrawTexturePro(skin,
                       Rectangle{0.0F, 0.0F, width, height},
                       destination, Vector2{0.0F, 0.0F}, 0.0F, WHITE);
    }
    else
    {
        DrawRectangleRounded(Rectangle{position_.x - kPlayerWidth / 2.0F,
                                       position_.y - kPlayerHeight / 2.0F,
                                       kPlayerWidth, kPlayerHeight},
                             0.22F, 5, Color{34, 48, 68, 255});
        DrawRectangleRounded(Rectangle{position_.x - 11.0F, position_.y - 12.0F,
                                       22.0F, 24.0F},
                             0.22F, 5, bodyColor);
        DrawRectangleRounded(Rectangle{position_.x - 7.0F, position_.y - 19.0F,
                                       14.0F, 8.0F},
                             0.18F, 4, Color{255, 252, 240, 180});
        DrawCircleV(Vector2{position_.x + 8.0F, position_.y - 11.0F}, 4.5F,
                    Color{255, 218, 173, 255});
        DrawCircleV(Vector2{position_.x + facing_.x * 6.0F,
                            position_.y - 5.0F + facing_.y * 5.0F},
                    2.0F, Color{25, 32, 46, 255});
    }

    if (attackAnimation_ > 0.0F)
    {
        const Vector2 center{position_.x + facing_.x * (attackRange_ * 0.58F),
                             position_.y + facing_.y * (attackRange_ * 0.58F)};
        const float rotation = std::atan2(facing_.y, facing_.x) * 180.0F / kPi + 45.0F;
        const float weaponLength = heavyAttack_ ? 48.0F : 35.0F;
        const float glow = heavyAttack_ ? 12.0F : 8.0F;
        DrawRectanglePro(Rectangle{center.x, center.y, weaponLength + glow * 2.0F,
                                   heavyAttack_ ? 8.0F : 6.5F},
                         Vector2{0.0F, (heavyAttack_ ? 8.0F : 5.0F)}, rotation,
                         heavyAttack_ ? Color{255, 122, 78, 128}
                                      : Color{255, 234, 170, 120});
        DrawRectanglePro(Rectangle{center.x, center.y, weaponLength, 6.0F},
                         Vector2{0.0F, 3.0F}, rotation,
                         heavyAttack_ ? Color{255, 168, 109, 245}
                                      : Color{255, 239, 189, 245});
        DrawRectanglePro(Rectangle{center.x, center.y, weaponLength * 0.72F, 3.2F},
                         Vector2{0.0F, 1.6F}, rotation,
                         Color{255, 255, 255, 170});
    }
}

void Player::TakeDamage(int damage, Vector2 knockback)
{
    if (invulnerability_ > 0.0F || health_ <= 0)
    {
        return;
    }
    health_ = std::max(health_ - std::max(damage, 1), 0);
    knockback_ = knockback;
    invulnerability_ = kInvulnerabilityAfterHit;
}

void Player::Heal(int amount)
{
    health_ = std::min(health_ + std::max(amount, 0), GetMaxHealth());
}

void Player::RestoreStamina(float amount)
{
    stamina_ = std::clamp(stamina_ + amount, 0.0F, GetMaxStamina());
}

void Player::ActivateAttackSpeedBoost(float duration, float multiplier)
{
    attackSpeedBoostRemaining_ = std::max(attackSpeedBoostRemaining_, duration);
    classAttackSpeedMultiplier_ = std::max(multiplier, 1.0F);
}

void Player::AddExperience(int experience, int baseExperience, int experienceIncrease,
                           int maxLevel)
{
    if (level_ >= maxLevel)
    {
        experience_ = 0;
        return;
    }
    experience_ += std::max(experience, 0);
    while (level_ < maxLevel && experience_ >= experienceToNextLevel_)
    {
        experience_ -= experienceToNextLevel_;
        ++level_;
        availableStatPoints_ += 5;
        experienceToNextLevel_ += experienceIncrease;
        health_ = GetMaxHealth();
        stamina_ = GetMaxStamina();
    }

    experienceToNextLevel_ =
        baseExperience + std::max(level_ - 1, 0) * experienceIncrease;
    if (level_ >= maxLevel)
    {
        experience_ = 0;
    }
}

bool Player::SpendStatPoint(StatUpgrade stat)
{
    if (availableStatPoints_ <= 0)
    {
        return false;
    }

    switch (stat)
    {
    case StatUpgrade::Attack:
        ++statUpgrades_[0];
        baseStats_.attack += 1.0F;
        break;
    case StatUpgrade::Defense:
        ++statUpgrades_[1];
        baseStats_.defense += 1.0F;
        break;
    case StatUpgrade::Health:
        ++statUpgrades_[2];
        baseStats_.health += 10.0F;
        health_ = std::min(health_ + 10, GetMaxHealth());
        break;
    case StatUpgrade::Stamina:
        ++statUpgrades_[3];
        baseStats_.stamina += 10.0F;
        stamina_ = std::min(stamina_ + 10.0F, GetMaxStamina());
        break;
    }

    --availableStatPoints_;
    return true;
}

void Player::ApplyEffect(StatusEffect effect)
{
    const auto existing = std::find_if(effects_.begin(), effects_.end(),
                                       [&](const StatusEffect& current)
                                       { return current.id == effect.id; });
    if (existing != effects_.end() && effect.beneficial)
    {
        existing->remaining = effect.remaining;
        existing->value = effect.value;
        return;
    }
    if (existing != effects_.end() && !effect.damageOverTime)
    {
        existing->remaining = std::max(existing->remaining, effect.remaining);
        existing->value = effect.value;
        return;
    }
    effects_.push_back(std::move(effect));
}

void Player::RemoveEffect(const std::string& id)
{
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                  [&](const StatusEffect& effect)
                                  { return effect.id == id; }),
                   effects_.end());
}

bool Player::HasEffect(const char* id) const
{
    return std::any_of(effects_.begin(), effects_.end(),
                       [&](const StatusEffect& effect) { return effect.id == id; });
}

float Player::GetEffectValue(const char* id) const
{
    const auto effect = std::find_if(effects_.begin(), effects_.end(),
                                     [&](const StatusEffect& current)
                                     { return current.id == id; });
    return effect == effects_.end() ? 0.0F : effect->value;
}

bool Player::IsAlive() const { return health_ > 0; }
bool Player::DidStartAttack() const { return attackStarted_; }
bool Player::IsHeavyAttack() const { return heavyAttack_; }

Rectangle Player::GetBounds() const
{
    return Rectangle{position_.x - kPlayerWidth / 2.0F,
                     position_.y - kPlayerHeight / 2.0F,
                     kPlayerWidth, kPlayerHeight};
}

Rectangle Player::GetAttackHitbox(float rangeBonus, float widthBonus) const
{
    const float reach = attackRange_ + rangeBonus +
                        (heavyAttack_ ? 15.0F : 0.0F);
    const float halfWidth = (heavyAttack_ ? 27.0F : 20.0F) + widthBonus;
    const float centerDistance = reach * 0.65F;
    if (std::abs(facing_.x) > std::abs(facing_.y))
    {
        const float centerX = position_.x + facing_.x * centerDistance;
        return Rectangle{centerX - centerDistance - halfWidth,
                         position_.y - halfWidth,
                         centerDistance * 2.0F + halfWidth * 2.0F,
                         halfWidth * 2.0F};
    }

    const float centerY = position_.y + facing_.y * centerDistance;
    return Rectangle{position_.x - halfWidth,
                     centerY - centerDistance - halfWidth,
                     halfWidth * 2.0F,
                     centerDistance * 2.0F + halfWidth * 2.0F};
}

Vector2 Player::GetPosition() const { return position_; }
Vector2 Player::GetFacing() const { return facing_; }
PlayerClass Player::GetClass() const { return playerClass_; }
const char* Player::GetClassName() const
{
    switch (playerClass_)
    {
    case PlayerClass::Knight: return "Knight";
    case PlayerClass::Lancer: return "Lancer";
    case PlayerClass::Tanker: return "Tanker";
    }
    return "Knight";
}
const char* Player::GetSkillName() const { return skillName_.c_str(); }
int Player::GetHealth() const { return health_; }
int Player::GetMaxHealth() const
{
    return static_cast<int>(baseStats_.health + equipmentBonuses_.health +
                            static_cast<float>((level_ - 1) * 12));
}
int Player::GetLevel() const { return level_; }
int Player::GetAvailableStatPoints() const { return availableStatPoints_; }
const std::array<int, 4>& Player::GetStatUpgrades() const { return statUpgrades_; }
int Player::GetExperience() const { return experience_; }
int Player::GetExperienceToNextLevel() const { return experienceToNextLevel_; }
int Player::GetAttack() const
{
    const float baseAttack = baseStats_.attack +
                             static_cast<float>((level_ - 1) * 3) +
                             equipmentBonuses_.attack;
    const float multiplier = HasEffect("attack_up")
                                 ? 1.0F + GetEffectValue("attack_up")
                                 : 1.0F;
    const float weakness = HasEffect("weakness")
                               ? 1.0F - GetEffectValue("weakness")
                               : 1.0F;
    return std::max(static_cast<int>(baseAttack * multiplier * weakness *
                                     climateAttackMultiplier_),
                    1);
}
int Player::GetDefense() const
{
    const float multiplier = HasEffect("defense_up")
                                 ? 1.0F + GetEffectValue("defense_up")
                                 : 1.0F;
    const float defenseBreak = HasEffect("defense_break")
                                   ? 1.0F - GetEffectValue("defense_break")
                                   : 1.0F;
    return std::max(static_cast<int>((baseStats_.defense +
                                      equipmentBonuses_.defense) *
                                     multiplier * defenseBreak),
                    0);
}
float Player::GetAttackRange() const { return attackRange_; }
float Player::GetCriticalChance() const
{
    return std::clamp(baseCriticalChance_ + equipmentBonuses_.criticalChance, 0.0F, 75.0F);
}
float Player::GetMoveSpeed() const
{
    return moveSpeed_ * (1.0F + equipmentBonuses_.moveSpeed / 100.0F);
}
float Player::GetStamina() const { return stamina_; }
float Player::GetMaxStamina() const
{
    return baseStats_.stamina + equipmentBonuses_.stamina;
}
const std::vector<StatusEffect>& Player::GetEffects() const { return effects_; }
float Player::GetAttackUpMultiplier() const
{
    return HasEffect("attack_up") ? GetEffectValue("attack_up") : 0.0F;
}
float Player::GetDefenseUpMultiplier() const
{
    return HasEffect("defense_up") ? GetEffectValue("defense_up") : 0.0F;
}
float Player::GetFireDamageBonus() const
{
    return equipmentBonuses_.fireDamage +
           (HasEffect("fire_damage_up") ? GetEffectValue("fire_damage_up") * 100.0F : 0.0F);
}
} // namespace pixelgame
