#pragma once
#include "WorldMap.h"
#include "RpgProgression.h"
#include "InventoryPanel.h"
#include "GuideIcons.h"
#include <functional>
#include <memory>
#include <queue>
#include <deque>
#ifdef FAR_ACTOR_SCENE
#include "SceneGraph.h"
#endif

// The Chapter 2 prototype's combat rules, now owned by the persistent wilderness.
class FieldCombat
{
public:
    enum class Kind
    {
        Enemy,
        Merchant,
        Resident,
        Loot,
        FallenBoss,
        Stone,
        Impact
    };
    enum class BossState
    {
        Hidden,
        Watching,
        Fighting,
        Defeated
    };
    static constexpr float FallDuration = 1.5f;
    static constexpr int EnemyHp = 45;
    static constexpr int BossHp = EnemyHp * 20;
    static constexpr float ArenaRadius = 10.0f;
    static constexpr float SlamRadius = 2.4f;
    static constexpr float SlamTime = 1.65f;
    static constexpr float RecoveryTime = 0.7f;
    const Vec2 arenaCenter{156, 120};
    BossState bossState = BossState::Hidden;
    bool hasFang = false;

    struct Unit
#ifdef FAR_ACTOR_SCENE
        : Actor
#endif
    {
#ifndef FAR_ACTOR_SCENE
        Vec2 p;

        Vec2& LocalPosition()
        {
            return p;
        }

        const Vec2& LocalPosition() const
        {
            return p;
        }
#endif
        Kind kind = Kind::Loot;
        Vec2 home, velocity;
        int hp = EnemyHp, damage = 0;
        float cooldown = 0, flash = 0, stagger = 0, phase = 0, upright = 1, life = 0;
        bool active = true, medicine = false;
        bool huntingLoot = false;
        int village = -1;
        int residentModel = 0;
        bool walking = false;
        bool questGiver = false;
        bool leo = false;
        int facing = 4;
        bool bear = false;
        bool bridgeBoss = false, guard = false;
        float bossIdleTime = 0;
        int bossAttack = 0;
        float windup = 0;
        Vec2 strikePoint{};

        float WindupTime() const
        {
            return bossAttack == 0 ? SlamTime : 0.38f;
        }
        Vec2 wanderTarget;
        float wanderTimer = 0;
        unsigned wanderStep = 0;
    };
    const Unit* tutorialEnemy = nullptr;
    Unit* bridgeGuardian = nullptr;
    std::vector<Unit*> units;
    RpgProgression stats;
    int ammo = 12, medicine = 2, scrap = 0;
    bool damageTaken = false;
    int creatureHide = 0;
    Vec2 aim{1, 0};
    float swing = 0, invulnerable = 0;
    float knockbackTime = 0;
    Vec2 knockbackVelocity;
    std::wstring notice;
    float noticeTime = 0;

#ifdef FAR_ACTOR_SCENE
    void Initialize(SceneGraph& scene, const std::function<void(const Unit&, Renderer&)>& draw)
    {
        m_Scene = &scene;
        m_Draw = draw;
        Populate();
    }
#else
    void Initialize()
    {
        Populate();
    }
#endif

    InventoryStatus Status() const
    {
        InventoryStatus result;
        result.level = stats.level;
        result.experience = stats.experience;
        result.maxHp = stats.maxHp;
        result.hp = stats.hp;
        result.effects = stats.hp <= 0 ? L"행동 불가" : L"없음";
        result.attack = stats.attack;
        result.defense = stats.defense;
        result.items = {{ammo,
                         medicine,
                         scrap,
                         0,
                         0,
                         creatureHide,
                         SharedWorldMap().timber,
                         SharedWorldMap().rope,
                         0,
                         hasFang ? 1 : 0}};
        result.mapPieces = Journey().mapPieces;
        result.showSampleEffect = false;
        result.skillCount = 1;
        result.skillsUnlocked[0] = Journey().dashUnlocked;
        return result;
    }

    static float CreatureScale(const Unit& unit)
    {
        return unit.bridgeBoss ? 0.8f : unit.bear ? 0.75f : 1.0f;
    }

    // Tiger torso, excluding the tail. Resource meshes use 28 pixels per world unit.
    static float BossRadius(const Unit& unit)
    {
        return 0.5f * 70 * CreatureScale(unit) / 28;
    }

    static float CharacterRadius(const Unit& unit)
    {
        // Ground-plane torso radius, calibrated to the rendered mesh (Bear at 75% scale).
        if (unit.kind == Kind::Resident && unit.residentModel >= 4)
        {
            return 0.185f;
        }
        return unit.kind == Kind::Enemy ? (unit.bridgeBoss ? BossRadius(unit)
                                           : unit.bear     ? 0.75f
                                                           : 0.52f)
                                        : 0.37f;
    }

    static bool InChapter1Refuge(Vec2 p, float radius = 0)
    {
        return WorldMap::Distance(p, SharedWorldMap().Chapter1Spawn()) < 5.0f + radius;
    }

    bool IsChasing(const Unit& unit, Vec2 player) const
    {
        if (unit.bridgeBoss)
            return bossState == BossState::Fighting;
        if (bossState == BossState::Fighting &&
            WorldMap::Distance(unit.LocalPosition(), arenaCenter) > ArenaRadius)
            return false;
        return unit.active && unit.kind == Kind::Enemy && !InChapter1Refuge(player) &&
               WorldMap::Distance(player, unit.LocalPosition()) < 9;
    }

    bool BeginCombatLesson(Vec2 player)
    {
        // The refuge limits enemy AI, not the player's ability to notice a nearby creature.
        const Unit* nearest = nullptr;
        float best = 9.0f;
        for (const Unit* unit : units)
        {
            if (!unit->active || unit->kind != Kind::Enemy || unit->bridgeBoss)
                continue;
            float distance = WorldMap::Distance(player, unit->LocalPosition());
            if (distance <= best && (distance <= 4.5f || IsChasing(*unit, player)))
            {
                nearest = unit;
                best = distance;
            }
        }
        if (!nearest)
            return false;
        tutorialEnemy = nearest;
        return true;
    }

    bool Attack(Vec2 player, Vec2 target, bool ranged, Vec2 forward)
    {
        if (!Journey().attackUnlocked || stats.hp <= 0 || m_AttackTimer > 0)
            return false;
        if ((ranged && (!Journey().stoneEquipped || ammo <= 0)) ||
            (!ranged && !Journey().axeEquipped))
        {
            Notify(L"무기가 장착되어 있지 않습니다");
            return false;
        }
        aim = Direction(player, target);
        if (aim.x * forward.x + aim.y * forward.y < 0.5f)
            return false;
        if (ranged)
        {
            Unit* stone = Reuse(Kind::Stone);
            if (!stone)
                return false;
            if (--ammo == 0)
                Journey().stoneEquipped = false;
            stone->LocalPosition() = player;
            stone->velocity = {aim.x * 9, aim.y * 9};
            stone->life = 1.2f;
            stone->damage = stats.RangedDamage();
            m_AttackTimer = 0.6f;
        }
        else
        {
            swing = 0.25f;
            m_AttackTimer = 0.45f;
            for (Unit* enemy : units)
            {
                if (enemy->kind != Kind::Enemy || !enemy->active)
                    continue;
                Vec2 d = Direction(player, enemy->LocalPosition());
                if (WorldMap::Distance(player, enemy->LocalPosition()) <=
                        2.3f + CharacterRadius(*enemy) &&
                    d.x * aim.x + d.y * aim.y >= 0 && d.x * forward.x + d.y * forward.y >= 0.5f &&
                    SharedWorldMap().ClearLine(player, enemy->LocalPosition()))
                    Hit(*enemy, stats.MeleeDamage(), aim);
            }
        }
        return true;
    }

    Unit* NearbyMerchant(Vec2 player)
    {
        if (stats.hp <= 0)
        {
            return nullptr;
        }
        Unit* nearest = nullptr;
        float distance = 1.8f;
        for (Unit* npc : units)
        {
            float candidate = WorldMap::Distance(player, npc->LocalPosition());
            if (npc->kind == Kind::Merchant && npc->active && candidate < distance &&
                SharedWorldMap().ClearLine(player, npc->LocalPosition()))
            {
                nearest = npc;
                distance = candidate;
            }
        }
        return nearest;
    }

    bool Interact(Vec2 player)
    {
        if (stats.hp <= 0)
            return false;
        bool found = false;
        for (Unit* loot : units)
        {
            if (loot->kind != Kind::Loot || !loot->active)
                continue;
            if (WorldMap::Distance(player, loot->LocalPosition()) < 1.4f &&
                SharedWorldMap().ClearLine(player, loot->LocalPosition()))
            {
                loot->active = false;
                if (loot->huntingLoot)
                {
                    ++creatureHide;
                    ++scrap;
                    found = true;
                    continue;
                }
                ammo += 4;
                medicine += loot->medicine ? 1 : 0;
                ++scrap;
                Gain(15);
                found = true;
            }
        }
        return found;
    }

    bool CanCollectFang(Vec2 player) const
    {
        const auto& boss = *bridgeGuardian;
        return boss.kind == Kind::FallenBoss && boss.life <= 0 && !hasFang &&
               WorldMap::Distance(player, boss.LocalPosition()) < 1.4f &&
               SharedWorldMap().ClearLine(player, boss.LocalPosition());
    }

    bool CollectFang(Vec2 player)
    {
        if (!CanCollectFang(player))
            return false;
        hasFang = true;
        return true;
    }

    // Discovery is a camera event. Detection is a separate, shorter-range AI event.
    bool ObserveBridgeBoss(Vec2 player, bool inView, float spawnDistance)
    {
        const auto& map = SharedWorldMap();
        auto& boss = *bridgeGuardian;
        const float distance = WorldMap::Distance(player, arenaCenter);
        if (bossState == BossState::Hidden)
        {
            if (distance <= spawnDistance && map.bridgeQuest && map.timber >= 3 &&
                map.rope >= 2 && !map.bridgeBossDefeated)
                boss.active = true;
            if (!boss.active || !inView || distance > 15)
                return false;
            bossState = BossState::Watching;
            return true;
        }
        if (bossState == BossState::Watching && WorldMap::Distance(player, arenaCenter) <= 5 &&
            map.ClearLine(arenaCenter, player))
            bossState = BossState::Fighting;
        return false;
    }

    void Heal(bool tutorial = false)
    {
        if (stats.hp <= 0)
            return;
        if (!Journey().medicineEquipped || medicine <= 0)
        {
            Notify(L"회복약이 장착되어 있지 않습니다");
            return;
        }
        if (!tutorial && stats.hp == stats.maxHp)
            return;
        if (--medicine == 0)
            Journey().medicineEquipped = false;
        stats.hp = (std::min)(stats.maxHp, stats.hp + PotionRecovery);
    }

    void ContinueStory()
    {
        // Keep the frozen encounter, position, quest flags and inventory intact.
        stats.hp = stats.maxHp;
        invulnerable = 3;
        knockbackTime = 0;
        knockbackVelocity = {};
    }

    void MoveCharacter(Vec2& position, Vec2 delta, Unit* self = nullptr, Vec2 player = {})
    {
        const float radius = self ? CharacterRadius(*self) : 0.28f;
        const int steps = (std::max)(1, int(std::ceil(WorldMap::Distance({}, delta) / 0.08f)));
        for (int step = 0; step < steps; ++step)
        {
            for (int axis = 0; axis < 2; ++axis)
            {
                Vec2 candidate = position;
                SharedWorldMap().Move(candidate,
                                      axis == 0 ? Vec2{delta.x / steps, 0}
                                                : Vec2{0, delta.y / steps},
                                      radius);
                if (bossState == BossState::Fighting && (!self || self->bridgeBoss) &&
                    WorldMap::Distance(candidate, arenaCenter) > ArenaRadius - radius)
                    continue;
                auto overlaps = [&](Vec2 other, float otherRadius)
                {
                    float next = WorldMap::Distance(candidate, other);
                    // Permit escape from a pre-existing overlap, but never deepen it.
                    return next < radius + otherRadius &&
                           next < WorldMap::Distance(position, other) + 0.000001f;
                };
                bool blocked =
                    self && (overlaps(player, 0.28f) ||
                             (self->kind == Kind::Enemy && InChapter1Refuge(candidate, radius)));
                for (const Unit* other : units)
                {
                    if (blocked)
                    {
                        break;
                    }
                    if (other == self || !other->active ||
                        (other->kind != Kind::Enemy && other->kind != Kind::Merchant &&
                         other->kind != Kind::Resident))
                    {
                        continue;
                    }
                    blocked = overlaps(other->LocalPosition(), CharacterRadius(*other));
                }
                if (!blocked)
                {
                    position = candidate;
                }
            }
        }
    }

    void Update(float dt, Vec2& player, float time)
    {
#ifdef FAR_ACTOR_SCENE
        ProfileScope profile(ProfileMetric::Chapter2AI);
#endif
        if (stats.hp <= 0)
            return;
        m_AttackTimer = (std::max)(0.0f, m_AttackTimer - dt);
        swing = (std::max)(0.0f, swing - dt);
        invulnerable = (std::max)(0.0f, invulnerable - dt);
        noticeTime = (std::max)(0.0f, noticeTime - dt);
        if (knockbackTime > 0)
        {
            float step = (std::min)(dt, knockbackTime);
            MoveCharacter(player, {knockbackVelocity.x * step, knockbackVelocity.y * step});
            knockbackTime = (std::max)(0.0f, knockbackTime - dt);
            float decay = std::exp(-7.0f * step);
            knockbackVelocity.x *= decay;
            knockbackVelocity.y *= decay;
        }
        const auto& map = SharedWorldMap();
        m_PathTimer -= dt;
        // Only build the shared navigation field when direct movement is obstructed.
        auto detour = [&](Vec2 from)
        {
            if (m_PathTimer <= 0)
            {
                BuildPaths(player);
                m_PathTimer = 0.4f;
            }
            return PathGoal(from);
        };
        for (Unit* u : units)
        {
            if (!u->active)
                continue;
            if (u->kind == Kind::Resident)
            {
                u->walking = false;
                if (u->leo)
                {
                    if (SharedWorldMap().rescueQuest == 2)
                    {
                        Vec2 before = u->LocalPosition();
                        // Follow the route the fox actually took around narrow corners.
                        // Keep clearance for axis-separated movement on the last step around a corner.
                        const float radius = CharacterRadius(*u) + 0.07f;
                        Vec2 goal = player;
                        if (map.ClearLine(before, player, radius))
                            m_LeoTrail.clear();
                        else
                        {
                            while (!m_LeoTrail.empty() &&
                                   WorldMap::Distance(before, m_LeoTrail.front()) < 0.12f)
                                m_LeoTrail.pop_front();
                            while (m_LeoTrail.size() > 1 &&
                                   map.ClearLine(before, m_LeoTrail[1], radius))
                                m_LeoTrail.pop_front();
                            goal = !m_LeoTrail.empty() &&
                                           map.ClearLine(before, m_LeoTrail.front(), CharacterRadius(*u))
                                       ? m_LeoTrail.front()
                                       : detour(before);
                        }
                        if (m_LeoTrail.empty() || WorldMap::Distance(m_LeoTrail.back(), player) > 0.15f)
                            m_LeoTrail.push_back(player);
                        if (m_LeoTrail.size() > 256)
                            m_LeoTrail.pop_front();
                        Vec2 d = Direction(before, goal);
                        float distance = WorldMap::Distance(before, player);
                        // Leave room to catch up after detours, even while the fox is sprinting.
                        const float speed = 4.1f + (std::min)(1.5f, (std::max)(0.0f, distance - 2));
                        float step = (std::min)({(std::max)(0.0f, distance - 1.1f),
                                                 dt * speed, WorldMap::Distance(before, goal)});
                        MoveCharacter(u->LocalPosition(), {d.x * step, d.y * step}, u, player);
                        Vec2 moved{u->LocalPosition().x - before.x,
                                   u->LocalPosition().y - before.y};
                        u->walking = WorldMap::Distance({}, moved) > 0.001f;
                        u->facing = CreatureFacingFromMovement(moved, u->facing);
                        u->phase += WorldMap::Distance({}, moved) * 12;
                    }
                    continue;
                }
                if (!u->questGiver && WorldMap::Distance(player, u->home) < 45)
                {
                    Vec2 before = u->LocalPosition();
                    float angle = std::floor(time / 5.0f) * 2.399963f + u->home.x;
                    Vec2 target{u->home.x + std::cos(angle), u->home.y + std::sin(angle)};
                    Vec2 d = Direction(before, target);
                    float distance = WorldMap::Distance(before, target);
                    float speed = u->residentModel == 2 || u->residentModel == 3 ? 0.23f : 0.35f;
                    float travel = distance > 0.10f ? (std::min)(distance, speed * dt) : 0;
                    MoveCharacter(u->LocalPosition(), {d.x * travel, d.y * travel}, u, player);
                    Vec2 moved{u->LocalPosition().x - before.x, u->LocalPosition().y - before.y};
                    float length = WorldMap::Distance({}, moved);
                    u->walking = length > 0.0001f;
                    u->facing = CreatureFacingFromMovement(moved, u->facing);
                    u->phase += u->walking ? length * (u->residentModel >= 4 ? 12 : 7) : dt;
                }
            }
            else if (u->kind == Kind::Enemy)
            {
                if (bossState == BossState::Fighting && !u->bridgeBoss &&
                    WorldMap::Distance(u->LocalPosition(), arenaCenter) > ArenaRadius)
                    continue;
                float distance = WorldMap::Distance(player, u->LocalPosition());
                if (distance > 24)
                    continue;
                u->cooldown = (std::max)(0.0f, u->cooldown - dt);
                u->flash = (std::max)(0.0f, u->flash - dt);
                bool aggressive = IsChasing(*u, player);
                if (u->bridgeBoss)
                {
                    u->bossIdleTime += dt;
                    u->walking = false;
                    if (!aggressive || UpdateBossAttack(*u, player, dt))
                    {
                        if (!stats.hp)
                            break;
                        continue;
                    }
                }
                if (u->guard && !aggressive)
                {
                    u->stagger = 0;
                    continue;
                }
                u->guard = false;
                u->upright = aggressive ? (std::max)(0.0f, u->upright - dt * 4)
                                        : (std::min)(1.0f, u->upright + dt * 2);
                Vec2 before = u->LocalPosition();
                if (u->stagger > 0)
                {
                    MoveCharacter(
                        u->LocalPosition(), {u->velocity.x * dt, u->velocity.y * dt}, u, player);
                    u->velocity.x *= std::exp(-10 * dt);
                    u->velocity.y *= std::exp(-10 * dt);
                    u->stagger -= dt;
                }
                else if (distance > 0.28f + CharacterRadius(*u))
                {
                    if (!aggressive)
                    {
                        u->wanderTimer -= dt;
                        if (u->wanderTimer <= 0)
                        {
                            // Keep a destination for several seconds, including an arrival pause.
                            float angle =
                                u->home.x * 0.73f + u->home.y + (++u->wanderStep) * 2.399963f;
                            Vec2 candidate{u->home.x + std::cos(angle) * 2.0f,
                                           u->home.y + std::sin(angle) * 2.0f};
                            u->wanderTarget = map.Walkable(candidate, CharacterRadius(*u)) &&
                                                      map.ClearLine(u->LocalPosition(),
                                                                    candidate,
                                                                    CharacterRadius(*u))
                                                  ? candidate
                                                  : u->LocalPosition();
                            u->wanderTimer = 4.0f + (u->wanderStep % 3) * 0.5f;
                        }
                    }
                    else
                    {
                        u->wanderTimer = 0;
                    }
                    Vec2 goal = aggressive ? player : u->wanderTarget;
                    if (aggressive &&
                        !map.ClearLine(u->LocalPosition(), player, CharacterRadius(*u)))
                        goal = detour(u->LocalPosition());
                    Vec2 d = Direction(u->LocalPosition(), goal);
                    float speed = u->bridgeBoss ? 2.1f
                                  : aggressive  ? (1.0f * 36 / 28)
                                                : (0.55f * 36 / 28);
                    float remaining = WorldMap::Distance(u->LocalPosition(), goal);
                    float travel = remaining > 0.10f ? (std::min)(speed * dt, remaining) : 0.0f;
                    MoveCharacter(u->LocalPosition(), {d.x * travel, d.y * travel}, u, player);
                }
                if (u->stagger <= 0)
                {
                    Vec2 direction{u->LocalPosition().x - before.x,
                                   u->LocalPosition().y - before.y};
                    if (aggressive && WorldMap::Distance({}, direction) < 0.0001f)
                    {
                        direction = {player.x - before.x, player.y - before.y};
                    }
                    u->facing = CreatureFacingFromMovement(direction, u->facing);
                }
                const float distanceMoved = WorldMap::Distance(before, u->LocalPosition());
                u->phase += distanceMoved * 7;
                if (u->bridgeBoss)
                {
                    u->walking = distanceMoved > 0.0001f;
                    continue;
                }
                if (aggressive &&
                    WorldMap::Distance(player, u->LocalPosition()) < 0.50f + CharacterRadius(*u) &&
                    u->cooldown <= 0 && invulnerable <= 0 &&
                    map.ClearLine(u->LocalPosition(), player))
                {
                    u->cooldown = 1.2f;
                    DamagePlayer(u->LocalPosition(), player, 12);
                    if (!stats.hp)
                        break;
                }
            }
            else if (u->kind == Kind::Stone)
            {
                float duration = (std::min)(dt, u->life);
                int steps = (std::max)(1, int(std::ceil(9 * duration / 0.08f)));
                for (int i = 0; i < steps && u->active; ++i)
                {
                    Vec2 next{u->LocalPosition().x + u->velocity.x * duration / steps,
                              u->LocalPosition().y + u->velocity.y * duration / steps};
                    if (!map.ClearLine(u->LocalPosition(), next, 0.08f))
                    {
                        u->active = false;
                        break;
                    }
                    u->LocalPosition() = next;
                    for (Unit* enemy : units)
                        if (enemy->kind == Kind::Enemy && enemy->active &&
                            WorldMap::Distance(next, enemy->LocalPosition()) <
                                CharacterRadius(*enemy) + 0.08f)
                        {
                            Hit(*enemy, u->damage, Direction({}, u->velocity));
                            u->active = false;
                            break;
                        }
                }
                u->life -= duration;
                if (u->life <= 0)
                    u->active = false;
            }
            else if (u->kind == Kind::FallenBoss)
            {
                u->life = (std::max)(0.0f, u->life - dt);
            }
            else if (u->kind == Kind::Impact)
            {
                u->life -= dt;
                if (u->life <= 0)
                    u->active = false;
            }
        }
    }

    void DrawUnit(Renderer& r, const Unit& u, Vec2 screen, float scale, Vec2 player) const
    {
        if (!u.active)
            return;
        if (u.kind == Kind::Enemy)
        {
            const float healthBarScale = scale;
            scale *= CreatureScale(u);
            bool alert = IsChasing(u, player);
            const float shadow = u.bridgeBoss ? BossRadius(u) * 39.6f * healthBarScale : 16 * scale;
            r.Ellipse(screen, shadow, shadow * (u.bridgeBoss ? 0.5f : 0.4375f),
                      {0.02f, 0.03f, 0.02f, 0.3f});
            float top = screen.y;
            bool drawn = false;
            if (u.bridgeBoss)
            {
                const char* clip = u.walking ? (alert ? "Run" : "Walk") : "Idle";
                int frame = static_cast<int>(u.walking ? u.phase * 1.2732395f : u.bossIdleTime * 4) % 8;
                if (u.windup > 0 || u.cooldown > 0)
                {
                    const char* attacks[] = {
                        "Attack_Rear_Slam", "Attack_Slash_L", "Attack_Slash_R"};
                    clip = attacks[u.bossAttack];
                    const int contact = u.bossAttack == 0 ? 5 : 4;
                    frame = u.windup > 0
                                ? int(contact * (1 - u.windup / u.WindupTime()))
                                : contact + int((8 - contact) * (1 - u.cooldown / RecoveryTime));
                }
                else if (u.stagger > 0)
                {
                    clip = "Hit";
                    frame = static_cast<int>((0.2f - u.stagger) * 40);
                }
                const float size = 70 * scale;
                drawn = r.ResourceMesh(std::string("Tiger/") + clip + "/" + std::to_string((std::min)(7, frame)),
                                       screen, size, size, size, u.facing, 0, Color(), &top);
            }
            if (!drawn)
                r.AggressiveCreature(
                    screen, scale, u.upright, u.phase, u.facing == 1, alert, u.facing, u.bear, &top);
            if (u.flash > 0)
                r.Ellipse({screen.x, screen.y - 15 * scale},
                          18 * scale,
                          12 * scale,
                          {1, 0.65f, 0.3f, u.flash * 2});
            if (u.bridgeBoss || u.hp < EnemyHp)
            {
                r.Rect(screen.x - 18 * healthBarScale,
                       top - 10 * healthBarScale,
                       36 * healthBarScale,
                       4 * healthBarScale,
                       {0.1f, 0.08f, 0.06f});
                r.Rect(screen.x - 18 * healthBarScale,
                       top - 10 * healthBarScale,
                       36 * healthBarScale * u.hp / (u.bridgeBoss ? BossHp : EnemyHp),
                       4 * healthBarScale,
                       {0.8f, 0.2f, 0.1f});
            }
        }
        else if (u.kind == Kind::Resident)
        {
            std::string name = "Resident";
            name += static_cast<char>('A' + u.residentModel);
            name += u.walking ? "/Walk/" : "/Idle/";
            name += std::to_string(static_cast<int>(u.phase * 1.2732395f) % 8);
            float size = 81 * scale * 0.76f;
            float top = screen.y;
            if (!r.ResourceMesh(name, screen, size, size, size, u.facing, 0, Color(), &top))
            {
                r.DrawModel(Renderer::Model::Rose,
                            screen,
                            scale * 0.76f * (u.residentModel >= 4 ? 0.5f : 1.0f));
                top = screen.y - size;
            }
        }
        else if (u.kind == Kind::Merchant)
        {
            r.DrawModel(Renderer::Model::Merchant, screen, scale * 0.76f);
            r.DrawModel(Renderer::Model::Crate, {screen.x + 20 * scale, screen.y}, scale * 0.5f);
            r.Text(
                screen.x, screen.y - 82 * scale, L"떠돌이 상인", {0.95f, 0.83f, 0.5f}, 0.65f, true);
            if (WorldMap::Distance(player, u.LocalPosition()) < 1.8f &&
                SharedWorldMap().ClearLine(player, u.LocalPosition()))
            {
                DrawKeyIcon(r, {screen.x, screen.y - 110 * scale}, L"F");
            }
        }
        else if (u.kind == Kind::FallenBoss)
        {
            float size = 70 * scale * CreatureScale(u);
            r.Ellipse(screen, 42 * scale, 21 * scale, {0.08f, 0.06f, 0.05f, 0.5f});
            const int frame = (std::min)(7, int((1 - u.life / FallDuration) * 8));
            const std::string pose =
                u.life > 0 ? "Tiger/Death/" + std::to_string(frame) : "Tiger/Fallen";
            r.ResourceMesh(pose, screen, size, size, size, u.facing);
            if (CanCollectFang(player))
                DrawKeyIcon(r, {screen.x, screen.y - 48 * scale}, L"F");
        }
        else if (u.kind == Kind::Loot)
        {
            if (u.huntingLoot)
            {
                r.Ellipse(screen, 12 * scale, 7 * scale, {0.43f, 0.30f, 0.19f});
                r.Ellipse({screen.x + 4 * scale, screen.y - 3 * scale},
                          5 * scale,
                          3 * scale,
                          {0.57f, 0.59f, 0.54f});
            }
            else
            {
                r.DrawModel(Renderer::Model::Crate, screen, scale * 0.65f);
            }
            if (WorldMap::Distance(player, u.LocalPosition()) < 1.4f &&
                SharedWorldMap().ClearLine(player, u.LocalPosition()))
            {
                DrawKeyIcon(r, {screen.x, screen.y - 36 * scale}, L"F");
            }
        }
        else if (u.kind == Kind::Stone)
            r.Ellipse(
                {screen.x, screen.y - 12 * scale}, 4 * scale, 3 * scale, {0.68f, 0.67f, 0.56f});
        else
        {
            float extent = (1 - u.life / 0.22f) * 22 * scale;
            for (int i = 0; i < 6; ++i)
            {
                float a = i * 1.0472f;
                r.Line(
                    {screen.x + std::cos(a) * extent, screen.y - 12 * scale + std::sin(a) * extent},
                    {screen.x + std::cos(a) * (extent + 7 * scale),
                     screen.y - 12 * scale + std::sin(a) * (extent + 7 * scale)},
                    2 * scale,
                    {1, 0.78f, 0.35f, u.life / 0.22f});
            }
        }
    }

    void DrawWeapon(Renderer& r, Vec2 p, float scale) const
    {
        if (swing <= 0)
            return;
        float base = std::atan2((aim.x + aim.y) * 0.5f, aim.x - aim.y);
        float angle = base + (0.5f - swing / 0.25f) * 3.14159265f;
        for (int trail = 3; trail >= 0; --trail)
            r.DrawModel(Renderer::Model::Axe,
                        {p.x, p.y - 24 * scale},
                        scale,
                        angle - trail * 0.16f,
                        trail ? 0.11f : 1.0f);
    }

    template <class Visible> void EnsureForestTargets(Visible visible)
    {
        const auto& map = SharedWorldMap();
        int alive = 0;
        for (auto* u : units)
            if (u->active && u->kind == Kind::Enemy &&
                WorldMap::Distance(u->LocalPosition(), map.villages[0].center) <= 45)
                ++alive;
        for (int y = 26; y < 99 && alive < 10; y += 3)
            for (int x = 32; x < 109 && alive < 10; x += 3)
            {
                Vec2 p{float(x), float(y)};
                float d = WorldMap::Distance(p, map.villages[0].center);
                bool clear = d > 21 && d < 44 && !visible(p) && map.Walkable(p, 0.8f);
                for (auto* u : units)
                    if (u->active && WorldMap::Distance(p, u->LocalPosition()) < 2)
                        clear = false;
                if (clear)
                {
                    Add(Kind::Enemy, p).bear = (++alive % 2) != 0;
                }
            }
    }

private:
#ifdef FAR_ACTOR_SCENE
    SceneGraph* m_Scene = nullptr;
    std::function<void(const Unit&, Renderer&)> m_Draw;
#else
    std::vector<std::unique_ptr<Unit>> m_Owned;
#endif
    std::deque<Vec2> m_LeoTrail;
    float m_AttackTimer = 0, m_PathTimer = 0;
    static constexpr int PathSize = 41;
    std::array<int, PathSize * PathSize> m_Distances{};
    int m_PathX = 0, m_PathY = 0;

    Unit& Add(Kind kind, Vec2 p)
    {
#ifdef FAR_ACTOR_SCENE
        Unit& unit = m_Scene->Root().CreateChild<Unit>();
        unit.SetDraw(ActorLayer::World,
                     [this](const Actor& a, Renderer& r)
                     {
                         m_Draw(static_cast<const Unit&>(a), r);
                     });
#else
        m_Owned.emplace_back(new Unit());
        Unit& unit = *m_Owned.back();
#endif
        unit.kind = kind;
        unit.LocalPosition() = p;
        unit.home = p;
        units.push_back(&unit);
        return unit;
    }

    Unit* Reuse(Kind kind)
    {
        for (Unit* u : units)
            if (u->kind == kind && !u->active)
            {
                u->active = true;
                return u;
            }
        return nullptr;
    }

    void Populate()
    {
        const auto& map = SharedWorldMap();
        std::mt19937 random(map.seed ^ 0x71ab);
        for (int i = 0; i < int(map.villages.size()); ++i)
        {
            const auto& village = map.villages[i];
            for (int n = 0; n < village.residents; ++n)
            {
                Vec2 p{village.center.x - 4 + n * 2.0f, village.center.y};
                Unit& npc = Add(Kind::Resident, p);
                // Preserve each village age mix; keep the five residents in the central square.
                npc.residentModel = i == 0 ? (n < 2    ? n
                                              : n == 2 ? 2
                                                       : n + 1)
                                           : (n == 0  ? 0
                                              : n < 4 ? 2 + n % 2
                                                      : 4);
                npc.questGiver = n == (i == 0 ? 0 : 1);
                if (i == 1 && n == 4)
                {
                    npc.leo = true;
                    npc.LocalPosition() = {map.ruinReward.x - 4, map.ruinReward.y};
                    npc.home = npc.LocalPosition();
                }
                npc.village = i;
            }
        }
        Unit& boss = Add(Kind::Enemy, arenaCenter);
        bridgeGuardian = &boss;
        boss.bridgeBoss = true;
        boss.hp = BossHp;
        boss.active = false;
        Vec2 sentry = map.Chapter1Spawn();
        sentry.x += 6.3f;
        Add(Kind::Enemy, sentry).guard = true;
        int questEnemies = 0;
        for (int y = 26; y < 99 && questEnemies < 14; y += 5)
            for (int x = 32; x < 109 && questEnemies < 14; x += 5)
            {
                Vec2 p{float(x), float(y)};
                float d = WorldMap::Distance(p, map.villages[0].center);
                if (d > 21 && d < 40 && map.Walkable(p, 0.8f) && !InChapter1Refuge(p, 1))
                {
                    Unit& enemy = Add(Kind::Enemy, p);
                    enemy.bear = (++questEnemies % 2) != 0;
                }
            }
        for (int region : {0, 2, 5})
        {
            Vec2 p = map.regions[region];
            p.y += 7;
            if (map.Walkable(p, 0.4f))
            {
                Add(Kind::Merchant, p);
            }
        }
        for (Vec2 p : {Vec2{86, 55}, Vec2{105, 121}, Vec2{104, 255}})
            Add(Kind::Merchant, p);
        for (Vec2 p : map.lootSites)
            if (map.Walkable(p, 0.28f))
                Add(Kind::Loot, p).medicine = random() % 3 == 0;
        int enemyCount = 0;
        for (int y = 10; y < WorldMap::Height - 10; y += 15)
            for (int x = 10; x < WorldMap::Width - 10; x += 15)
            {
                Vec2 p{x + 0.5f + random() % 6, y + 0.5f + random() % 6};
                bool near = map.VillageAt(p) >= 0 || InChapter1Refuge(p, 0.75f);
                for (Vec2 entrance : map.regions)
                    if (WorldMap::Distance(p, entrance) < 14)
                        near = true;
                if (!near && map.Walkable(p, enemyCount % 2 != 0 ? 0.75f : 0.52f))
                {
                    Unit& enemy = Add(Kind::Enemy, p);
                    enemy.bear = (enemyCount++ % 2) != 0;
                }
            }
        // Recycle transient actors without mutating the graph during updates/draws.
        for (int i = 0; i < 32; ++i)
        {
            Add(Kind::Stone, {}).active = false;
            Add(Kind::Impact, {}).active = false;
            Add(Kind::Loot, {}).active = false;
        }
    }

    static Vec2 Direction(Vec2 from, Vec2 to)
    {
        float d = WorldMap::Distance(from, to);
        return d > 0.0001f ? Vec2{(to.x - from.x) / d, (to.y - from.y) / d} : Vec2{1, 0};
    }

    void Notify(const std::wstring& text)
    {
        notice = text;
        noticeTime = 3;
    }

    void Gain(int amount)
    {
        stats.Gain(amount);
    }

    void DamagePlayer(Vec2 origin, Vec2 player, int damage)
    {
        if (invulnerable > 0)
            return;
        damageTaken = true;
        stats.hp = (std::max)(0, stats.hp - (std::max)(1, damage - stats.defense));
        invulnerable = 1.2f;
        knockbackTime = 0.24f;
        Vec2 away = Direction(origin, player);
        if (WorldMap::Distance({}, away) < 0.001f)
            away = {0, 1};
        knockbackVelocity = {away.x * 6, away.y * 6};
    }

    // Return true while committed to a strike or recovering. Never retarget a windup.
    bool UpdateBossAttack(Unit& boss, Vec2 player, float dt)
    {
        if (boss.cooldown > 0)
            return true;
        const Vec2 origin = boss.LocalPosition();
        if (boss.windup > 0)
        {
            boss.windup = (std::max)(0.0f, boss.windup - dt);
            if (boss.windup == 0)
            {
                bool slam = boss.bossAttack == 0;
                Vec2 facing = Direction(origin, boss.strikePoint);
                Vec2 target = Direction(origin, player);
                bool hit = slam ? WorldMap::Distance(player, boss.strikePoint) <= SlamRadius
                                : WorldMap::Distance(player, origin) <= 2.1f &&
                                      facing.x * target.x + facing.y * target.y > 0.25f;
                if (hit && SharedWorldMap().ClearLine(origin, player))
                    DamagePlayer(origin, player, slam ? 42 : 22);
                boss.cooldown = RecoveryTime;
            }
            return true;
        }
        const int next = (boss.bossAttack + 1) % 3;
        if (WorldMap::Distance(origin, player) > (next == 0 ? 3.0f : 1.7f) ||
            !SharedWorldMap().ClearLine(origin, player))
            return false;
        boss.bossAttack = next;
        boss.strikePoint = player;
        boss.facing = CreatureFacingFromMovement(Direction(origin, player), boss.facing);
        boss.windup = boss.WindupTime();
        return true;
    }

    void Hit(Unit& u, int damage, Vec2 direction)
    {
        if (u.bridgeBoss && bossState != BossState::Fighting)
            return;
        u.hp = (std::max)(0, u.hp - damage);
        u.flash = 0.18f;
        u.stagger = u.bridgeBoss ? 0 : 0.2f;
        u.velocity = {direction.x * 4.5f, direction.y * 4.5f};
        if (Unit* effect = Reuse(Kind::Impact))
        {
            effect->LocalPosition() = u.LocalPosition();
            effect->life = 0.22f;
        }
        if (!u.hp)
        {
            auto& map = SharedWorldMap();
            if (u.bridgeBoss)
            {
                bossState = BossState::Defeated;
                map.bridgeBossDefeated = true;
                u.windup = 0;
            }
            if (map.forestQuest == 1 && map.forestKills < 10 &&
                WorldMap::Distance(u.LocalPosition(), map.villages[0].center) <= 45)
                ++map.forestKills;
            Gain(40);
            // Leave the guardian's actor in the scene even after its fang is taken.
            u.kind = u.bridgeBoss ? Kind::FallenBoss : Kind::Loot;
            if (u.bridgeBoss)
                u.life = FallDuration;
            u.huntingLoot = !u.bridgeBoss;
            u.medicine = false;
        }
    }

    void BuildPaths(Vec2 player)
    {
        m_PathX = int(player.x) - PathSize / 2;
        m_PathY = int(player.y) - PathSize / 2;
        m_Distances.fill(-1);
        const int center = (PathSize / 2) * PathSize + PathSize / 2;
        std::queue<int> pending;
        pending.push(center);
        m_Distances[center] = 0;
        const auto& map = SharedWorldMap();
        while (!pending.empty())
        {
            int cell = pending.front();
            pending.pop();
            int x = cell % PathSize, y = cell / PathSize;
            for (Vec2 offset : {Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, 1}, Vec2{0, -1}})
            {
                int nx = x + int(offset.x), ny = y + int(offset.y);
                if (nx < 0 || ny < 0 || nx >= PathSize || ny >= PathSize)
                    continue;
                int next = ny * PathSize + nx;
                if (m_Distances[next] >= 0 ||
                    !map.ClearLine({m_PathX + x + 0.5f, m_PathY + y + 0.5f},
                                   {m_PathX + nx + 0.5f, m_PathY + ny + 0.5f},
                                   0.28f))
                    continue;
                m_Distances[next] = m_Distances[cell] + 1;
                pending.push(next);
            }
        }
    }

    Vec2 PathGoal(Vec2 p) const
    {
        int x = int(p.x) - m_PathX, y = int(p.y) - m_PathY;
        if (x < 1 || y < 1 || x >= PathSize - 1 || y >= PathSize - 1)
            return p;
        int cell = y * PathSize + x, best = cell;
        for (int next : {cell - 1, cell + 1, cell - PathSize, cell + PathSize})
            if (m_Distances[next] >= 0 &&
                (m_Distances[best] < 0 || m_Distances[next] < m_Distances[best]))
                best = next;
        Vec2 goal{m_PathX + best % PathSize + 0.5f, m_PathY + best / PathSize + 0.5f};
        return SharedWorldMap().ClearLine(p, goal, 0.28f)
                   ? goal
                   : Vec2{m_PathX + x + 0.5f, m_PathY + y + 0.5f};
    }
};
