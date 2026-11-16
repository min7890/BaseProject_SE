"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const model = require("./model.js");

test("accepts five villages, 100 NPCs, wilderness respawn and mood distributions", () =>
{
    const data = fixture();
    const scene = data.scenes[0];
    const villageIds = ["greyhaven", "emberfield", "pinewatch", "silverbrook", "duskford"];
    scene.settlements = villageIds.map((id, index) => ({
        ...scene.settlements[0], id: "village_" + id, population: 20, rumor_deliveries: index,
        mood_statistics: {calm: 10, working: 4, socializing: 2, traveling: 2,
                          fearful: 1, unobserved: 1, dead: 0, security: 95, prosperity: 80}
    }));
    scene.entities = villageIds.flatMap((id, v) =>
        Array.from({length: 20}, (_, i) => ({
            ...entity("tutorial:npc:" + v + ":" + i),
            settlement_id: "village_" + id, health: 100, max_health: 100
        })));
    scene.entities.push(...Array.from({length: 100}, (_, i) => ({
        ...entity("tutorial:monster:" + i, "monster"),
        settlement_id: "", health: i === 0 ? 0 : 70, max_health: 70,
        alive: i !== 0, present: i !== 0,
        state: i === 0 ? "다른 위치 재생성 대기" : "배회"
    })));
    Object.assign(scene.counts, {npc_total: 100, npc_present: 100,
                                monster_total: 100, monster_alive: 99});
    assert.equal(model.validate(data), data);
    const totals = model.totals(data, "tutorial");
    assert.equal(totals.villages, 5);
    assert.equal(totals.npc_total, 100);
    assert.equal(totals.monster_total, 100);
    assert.equal(totals.monster_alive, 99);
    assert.equal(model.entities(data, "tutorial", "monster", "재생성").length, 1);
    const invalid = structuredClone(data);
    invalid.scenes[0].settlements[0].mood_statistics.working = 3;
    assert.throws(() => model.validate(invalid));
    for (const [key, value] of [["fearful", -1], ["security", 101],
                                ["prosperity", 0.5], ["dead", "1"]])
    {
        const malformed = structuredClone(data);
        malformed.scenes[0].settlements[0].mood_statistics[key] = value;
        assert.throws(() => model.validate(malformed));
    }
});

test("accepts shared RPG-scale health and fractional mana in player snapshots", () =>
{
    const data = fixture();
    Object.assign(data.scenes[0].entities[0], {
        kind: "player", health: 83, max_health: 115, mana: 88.5, max_mana: 100
    });
    assert.equal(model.validate(data), data);
    for (const value of [-1, Infinity, NaN, "88"])
    {
        const invalid = structuredClone(data);
        invalid.scenes[0].entities[0].mana = value;
        assert.throws(() => model.validate(invalid));
    }
});

test("accepts NPC personality and rejects malformed or oversized personality fields", () =>
{
    const data = fixture();
    data.scenes[0].entities[0].personality = "신중함";
    assert.equal(model.validate(data), data);
    for (const value of [42, null, {}, "가".repeat(129)])
    {
        const invalid = structuredClone(data);
        invalid.scenes[0].entities[0].personality = value;
        assert.throws(() => model.validate(invalid));
    }
});

test("accepts three autonomous villages and individual NPC economy and rumors", () =>
{
    const data = fixture();
    const scene = data.scenes[0];
    scene.settlements = ["village_greyhaven", "village_emberfield", "village_pinewatch"].map((id, i) => ({
        ...scene.settlements[0], id, name: ["회암 마을", "잿불 들녘", "솔바람 고개"][i],
        treasury: 400, food: 80, trades: 0, state_source: "autonomous_society"
    }));
    const npc = scene.entities[0];
    Object.assign(npc, {
        coins: 24, attack_power: 4, defense: 2, cargo: 4,
        health: 10, max_health: 10, destination: "잿불 들녘",
        rumors: ["회암 호수에서 목소리가 들린다"]
    });
    assert.equal(model.validate(data), data);
    assert.equal(model.totals(data).villages, 3);
    for (const [key, value] of [
        ["coins", -1], ["attack_power", 0.5], ["defense", "2"],
        ["cargo", -2], ["destination", 42], ["rumors", [null]]
    ])
    {
        const invalid = structuredClone(data);
        invalid.scenes[0].entities[0][key] = value;
        assert.throws(() => model.validate(invalid));
    }
    const invalid = structuredClone(data);
    invalid.scenes[0].settlements[1].treasury = -10;
    assert.throws(() => model.validate(invalid));
});

test("accepts violence metrics and rejects invalid chaos or casualty counts", () =>
{
    const data = fixture();
    const village = data.scenes[0].settlements[0];
    village.chaos = 49;
    village.resident_deaths = 1;
    village.resident_assaults = 3;
    assert.equal(model.validate(data), data);
    for (const [key, value] of [
        ["chaos", 101], ["chaos", -1], ["chaos", 0.5],
        ["resident_deaths", -1], ["resident_assaults", "3"]
    ])
    {
        const invalid = structuredClone(data);
        invalid.scenes[0].settlements[0][key] = value;
        assert.throws(() => model.validate(invalid));
    }
});

function entity(id, kind = "npc")
{
    return {
        id,
        name : "경비병 토마스",
        kind,
        role : "주민",
        state : "배회",
        settlement_id : "village_greyhaven",
        health : null,
        max_health : null,
        alive : true,
        active : true,
        present : true,
        visible : true,
        knocked_back : false,
        position : {x : -4.5, y : -3}
    };
}

function fixture()
{
    return {
        schema_version : 1,
        type : "world_snapshot",
        session : "test",
        sequence : 1,
        generated_at_ms : 1000,
        active_scene : "tutorial",
        scenes : [
            {
                id : "tutorial",
                name : "회암 마을",
                objective : "아렌 구출",
                active : true,
                paused : false,
                counts : {
                    npc_total : 1,
                    npc_present : 1,
                    monster_total : 1,
                    monster_alive : 0,
                    wildlife_total : 0,
                    wildlife_alive : 0
                },
                settlements : [ {
                    id : "village_greyhaven",
                    name : "회암 마을",
                    kind : "village",
                    population : 1,
                    population_source : "registered_actors",
                    mood : "긴장",
                    disposition : "미구현",
                    state_source : "derived_from_quest",
                    rumors : ["호수의 목소리"]
                } ],
                entities : [
                    entity("tutorial:1"),
                    {
                        ... entity("tutorial:2", "monster"),
                        name : "안개 생물",
                        alive : false,
                        present : false,
                        health : 0,
                        max_health : 2
                    }
                ]
            },
            {
                id : "level1",
                name : "안개 사냥터",
                objective : "사냥",
                active : false,
                paused : true,
                counts : {
                    npc_total : 0,
                    npc_present : 0,
                    monster_total : 1,
                    monster_alive : 1,
                    wildlife_total : 0,
                    wildlife_alive : 0
                },
                settlements : [],
                entities : [ {
                    ... entity("level1:1", "monster"),
                    name : "슬라임",
                    health : 32,
                    max_health : 32,
                    settlement_id : ""
                } ]
            }
        ]
    };
}

test(
    "accepts Unicode, unknown NPC health, and scene-scoped actor IDs", () => {
        const packet = fixture();
        assert.equal(model.validate(packet), packet);
        assert.equal(model.entities(packet)[0].health, null);
    });
test(
    "counts living monsters independently of registered dead actors", () => {
        const packet = fixture();
        assert.equal(model.totals(packet).monster_total, 2);
        assert.equal(model.totals(packet).monster_alive, 1);
        assert.equal(model.totals(packet, "tutorial").monster_alive, 0);
        assert.equal(model.totals(packet).villages, 1);
    });
test(
    "filters scene, kind and Korean state queries", () => {
        const packet = fixture();
        assert.equal(model.entities(packet, "tutorial", "npc", "배회").length, 1);
        assert.equal(model.entities(packet, "level1", "npc").length, 0);
        assert.equal(model.entities(packet, "all", "monster").length, 2);
    });
test(
    "rejects unsupported messages and malformed health, counts, positions", () => {
        assert.throws(() => model.validate({schema_version : 2}));
        for (const corrupt of[value => { value.scenes[0].entities[0].health = "4"; },
                           value => { value.scenes[0].entities[0].position.x = Infinity; },
                           value => { value.scenes[0].counts.npc_total = -1; },
                           value => { value.active_scene = "missing"; },
                           value => { value.scenes[0].entities[0].active = "true"; }])
        {
            const packet = fixture();
            corrupt(packet);
            assert.throws(() => model.validate(packet));
        }
    });
test(
    "rejects duplicate IDs and oversized entity messages", () => {
        const duplicate = fixture();
        duplicate.scenes[1].entities[0].id = "tutorial:1";
        assert.throws(() => model.validate(duplicate));
        const oversized = fixture();
        oversized.scenes[0].entities = new Array(20001).fill(entity("x"));
        assert.throws(() => model.validate(oversized));
    });
test(
    "empty scenes and rebuilt actor IDs do not retain old rows", () => {
        const packet = fixture();
        packet.scenes[0].entities = [];
        assert.equal(model.entities(model.validate(packet), "tutorial").length, 0);
        packet.scenes[0].entities = [entity("tutorial:99")];
        assert.equal(model.entities(model.validate(packet))[0].id, "tutorial:99");
    });
