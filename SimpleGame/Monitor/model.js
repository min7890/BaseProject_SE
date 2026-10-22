(function(root) {
"use strict";
const kinds = [ "npc", "monster", "wildlife", "player" ];
const countKeys = [
    "npc_total",
    "npc_present",
    "monster_total",
    "monster_alive",
    "wildlife_total",
    "wildlife_alive"
];

function check(condition, message)
{
    if (!condition)
        throw new Error(message);
}

function string(value, max = 2048)
{
    return typeof value === "string" && value.length <= max;
}

function validate(data)
{
    check(data && data.schema_version === 1 && data.type === "world_snapshot",
          "지원하지 않는 JSON 형식입니다.");
    check(string(data.session, 128) && Number.isSafeInteger(data.sequence) && data.sequence >= 0,
          "세션 또는 순번이 올바르지 않습니다.");
    check(Number.isSafeInteger(data.generated_at_ms) && data.generated_at_ms >= 0,
          "시각 정보가 올바르지 않습니다.");
    check(string(data.active_scene, 128) && Array.isArray(data.scenes) && data.scenes.length <= 128,
          "씬 목록이 올바르지 않습니다.");
    const sceneIds = new Set();
    const entityIds = new Set();
    let total = 0;
    for (const scene of data.scenes)
    {
        check(scene && string(scene.id, 128) && !sceneIds.has(scene.id) &&
                  string(scene.name, 512) && string(scene.objective) &&
                  typeof scene.active === "boolean" && typeof scene.paused === "boolean",
              "씬 정보가 올바르지 않습니다.");
        sceneIds.add(scene.id);
        check(Array.isArray(scene.entities) && (total += scene.entities.length) <= 20000,
              "개체 목록이 너무 크거나 올바르지 않습니다.");
        check(scene.counts && countKeys.every(key => Number.isSafeInteger(scene.counts[key]) &&
                                                     scene.counts[key] >= 0),
              "개체 수 정보가 올바르지 않습니다.");
        for (const entity of scene.entities)
        {
            check(entity && string(entity.id, 128) && !entityIds.has(entity.id) &&
                      string(entity.name, 512) && kinds.includes(entity.kind) &&
                      string(entity.role, 512) && string(entity.state, 512) &&
                      string(entity.settlement_id, 128),
                  "개체 정보가 올바르지 않습니다.");
            entityIds.add(entity.id);
            for (const key of ["mana", "max_mana"])
                check(entity[key] === undefined || entity[key] === null ||
                          (typeof entity[key] === "number" && Number.isFinite(entity[key]) &&
                           entity[key] >= 0),
                      "마력 정보가 올바르지 않습니다.");
            check(entity.personality === undefined || string(entity.personality, 128),
                  "NPC 성향이 올바르지 않습니다.");
            for (const key of ["coins", "attack_power", "defense", "cargo"])
                check(entity[key] === undefined || entity[key] === null ||
                          (Number.isSafeInteger(entity[key]) && entity[key] >= 0),
                      "재화 또는 능력치가 올바르지 않습니다.");
            check(entity.destination === undefined || string(entity.destination, 512),
                  "목적지가 올바르지 않습니다.");
            check(entity.rumors === undefined ||
                      (Array.isArray(entity.rumors) && entity.rumors.length <= 64 &&
                       entity.rumors.every(value => string(value))),
                  "NPC 소문 목록이 올바르지 않습니다.");
            check([ "alive", "active", "present", "visible", "knocked_back" ].every(
                      key => typeof entity[key] === "boolean"),
                  "개체 상태 플래그가 올바르지 않습니다.");
            check([ "health", "max_health" ].every(
                      key => entity[key] === null ||
                             (Number.isSafeInteger(entity[key]) && entity[key] >= 0)),
                  "체력 정보가 올바르지 않습니다.");
            check(entity.position &&
                      [ "x", "y" ].every(key => entity.position[key] === null ||
                                                (typeof entity.position[key] === "number" &&
                                                 Number.isFinite(entity.position[key]))),
                  "위치 정보가 올바르지 않습니다.");
        }
        check(Array.isArray(scene.settlements) && scene.settlements.length <= 128,
              "마을 목록이 올바르지 않습니다.");
        const settlementIds = new Set();
        for (const village of scene.settlements)
        {
            check(village && string(village.id, 128) && !settlementIds.has(village.id) &&
                      string(village.name, 512) && string(village.kind, 128) &&
                      Number.isSafeInteger(village.population) && village.population >= 0 &&
                      string(village.population_source, 128) && string(village.mood, 512) &&
                      string(village.disposition, 512) && string(village.state_source, 128) &&
                      Array.isArray(village.rumors) && village.rumors.length <= 64 &&
                      village.rumors.every(value => string(value)),
                  "마을 상태가 올바르지 않습니다.");
            settlementIds.add(village.id);
            if (village.mood_statistics !== undefined)
            {
                const mood = village.mood_statistics;
                const states =
                    [ "calm", "working", "socializing", "traveling", "fearful", "unobserved" ];
                check(mood &&
                          [...states, "dead", "security", "prosperity" ].every(
                              key => Number.isSafeInteger(mood[key]) && mood[key] >= 0) &&
                          mood.security <= 100 && mood.prosperity <= 100 &&
                          states.reduce((sum, key) => sum + mood[key], 0) === village.population,
                      "마을 분위기 통계와 인구가 일치하지 않습니다.");
            }
            check(village.rumor_deliveries === undefined ||
                      (Number.isSafeInteger(village.rumor_deliveries) &&
                       village.rumor_deliveries >= 0),
                  "소문 운송 집계가 올바르지 않습니다.");
            for (const key of ["chaos",
                               "resident_deaths",
                               "resident_assaults",
                               "treasury",
                               "food",
                               "trades"])
            {
                check(village[key] === undefined ||
                          (Number.isSafeInteger(village[key]) && village[key] >= 0 &&
                           (key !== "chaos" || village[key] <= 100)),
                      "마을 혼란도 또는 피해 집계가 올바르지 않습니다.");
            }
        }
    }
    check(sceneIds.has(data.active_scene), "활성 씬이 목록에 없습니다.");
    return data;
}

function scenes(data, id = "all")
{
    return data.scenes.filter(scene => id === "all" || scene.id === id);
}

function entities(data, sceneId = "all", kind = "npc", query = "")
{
    const term = query.trim().toLocaleLowerCase();
    return scenes(data, sceneId)
        .flatMap(scene => scene.entities.map(entity => ({...entity, scene})))
        .filter(entity =>
                    (kind === "all" || entity.kind === kind) &&
                    (!term ||
                     [ entity.name, entity.id, entity.role, entity.state, entity.scene.name ].some(
                         value => value.toLocaleLowerCase().includes(term))));
}

function totals(data, sceneId = "all")
{
    return scenes(data, sceneId).reduce((sum, scene) => {
        for (const key of countKeys)
            sum[key] += scene.counts[key];
        sum.villages += scene.settlements.filter(village => village.kind === "village").length;
        return sum;
    }, Object.fromEntries([...countKeys, "villages" ].map(key => [key, 0])));
}

const api = Object.freeze({validate, scenes, entities, totals});
root.MonitorModel = api;
if (typeof module !== "undefined" && module.exports)
    module.exports = api;
})(globalThis);
