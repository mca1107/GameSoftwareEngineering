#pragma once
#include <string>
#include <vector>
#include <sstream>
#include <cstdint>
#include <array>

struct MonitoringPlayer
{
    bool available = false;
    int level = 1, experience = 0, nextLevelExperience = 100;
    int hp = 100, maxHp = 100, attack = 0, defense = 0;
    std::array<bool, 4> skills{};
    std::array<int, 10> items{};
    std::string effects;
    bool sampleEffect = false;
};

struct MonitoringProgress
{
    bool started = false;
    unsigned visited = 0, completed = 0, mapPieces = 0;
    std::string ending;
    std::string objective;
    std::vector<std::string> completedQuests, activeQuests, availableQuests;
};

struct MonitoringNpc
{
    std::string id;
    std::string name;
    std::string status;
};

struct MonitoringStage
{
    int id = 0;
    std::string name;
    bool loaded = false;
    std::string status = "미방문";
    std::string atmosphere;
    int buildings = 0;
    std::vector<MonitoringNpc> npcs;
    int monsters = 0;
};

inline std::string MonitoringQuote(const std::string& text)
{
    std::string result = "\"";
    const char* hex = "0123456789abcdef";
    for (unsigned char c : text)
    {
        if (c == '"' || c == '\\')
        {
            result += '\\';
            result += char(c);
        }
        else if (c < 32)
        {
            result += "\\u00";
            result += hex[c >> 4];
            result += hex[c & 15];
        }
        else
        {
            result += char(c);
        }
    }
    return result + "\"";
}

inline std::string MonitoringJson(const std::vector<MonitoringStage>& stages,
                                  std::uint64_t sequence,
                                  std::int64_t timestamp,
                                  const std::string& screen,
                                  int activeStage,
                                  bool simulationRunning,
                                  const MonitoringPlayer& player,
                                  const MonitoringProgress& progress)
{
    int npcCount = 0, monsterCount = 0;
    std::ostringstream out;
    out << "{\"schemaVersion\":1,\"sequence\":" << sequence << ",\"timestampMs\":" << timestamp
        << ",\"screen\":" << MonitoringQuote(screen) << ",\"activeStage\":" << activeStage
        << ",\"simulationRunning\":" << (simulationRunning ? "true" : "false") << ",\"stages\":[";
    for (size_t i = 0; i < stages.size(); ++i)
    {
        const auto& stage = stages[i];
        if (i)
        {
            out << ',';
        }
        out << "{\"id\":" << stage.id << ",\"name\":" << MonitoringQuote(stage.name)
            << ",\"status\":" << MonitoringQuote(stage.status)
            << ",\"atmosphere\":" << MonitoringQuote(stage.atmosphere)
            << ",\"buildingCount\":" << stage.buildings
            << ",\"loaded\":" << (stage.loaded ? "true" : "false")
            << ",\"npcCount\":" << stage.npcs.size() << ",\"monsterCount\":" << stage.monsters
            << ",\"npcs\":[";
        for (size_t j = 0; j < stage.npcs.size(); ++j)
        {
            if (j)
            {
                out << ',';
            }
            const auto& npc = stage.npcs[j];
            out << "{\"id\":" << MonitoringQuote(npc.id)
                << ",\"name\":" << MonitoringQuote(npc.name)
                << ",\"status\":" << MonitoringQuote(npc.status) << '}';
        }
        out << "]}";
        npcCount += int(stage.npcs.size());
        monsterCount += stage.monsters;
    }
    out << "],\"npcCount\":" << npcCount << ",\"monsterCount\":" << monsterCount;
    out << ",\"player\":{\"available\":" << (player.available ? "true" : "false")
        << ",\"level\":" << player.level << ",\"experience\":" << player.experience
        << ",\"nextLevelExperience\":" << player.nextLevelExperience << ",\"hp\":" << player.hp
        << ",\"maxHp\":" << player.maxHp << ",\"attack\":" << player.attack
        << ",\"defense\":" << player.defense << ",\"effects\":" << MonitoringQuote(player.effects)
        << ",\"sampleEffect\":" << (player.sampleEffect ? "true" : "false") << ",\"skills\":[";
    for (size_t i = 0; i < player.skills.size(); ++i)
    {
        if (i)
        {
            out << ',';
        }
        out << (player.skills[i] ? "true" : "false");
    }
    out << "],\"items\":[";
    for (size_t i = 0; i < player.items.size(); ++i)
    {
        if (i)
        {
            out << ',';
        }
        out << player.items[i];
    }
    out << "]},\"progress\":{\"started\":" << (progress.started ? "true" : "false")
        << ",\"visited\":" << (progress.visited & 255u)
        << ",\"completed\":" << (progress.completed & 255u)
        << ",\"mapPieces\":" << (progress.mapPieces & 255u)
        << ",\"ending\":" << MonitoringQuote(progress.ending)
        << ",\"objective\":" << MonitoringQuote(progress.objective);
    auto quests = [&](const char* key, const std::vector<std::string>& names)
    {
        out << ",\"" << key << "\":[";
        for (size_t i = 0; i < names.size(); ++i)
        {
            if (i)
                out << ',';
            out << MonitoringQuote(names[i]);
        }
        out << ']';
    };
    quests("completedQuests", progress.completedQuests);
    quests("activeQuests", progress.activeQuests);
    quests("availableQuests", progress.availableQuests);
    out << "}}";
    return out.str();
}
