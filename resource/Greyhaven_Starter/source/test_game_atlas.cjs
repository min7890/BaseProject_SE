const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const root = path.join(__dirname, '..', 'runtime');
const bytes = fs.readFileSync(path.join(root, 'world.rgba'));
const lines = fs.readFileSync(path.join(root, 'world.atlas'), 'ascii').trim().split(/\r?\n/);
const header = lines.shift().split(' ');
const records = lines.map(line => line.split(' '));

test('atlas has a complete, bounded RGBA payload and unique frame records', () => {
    assert.deepEqual(header.slice(0, 2), ['GREYHAVEN_ATLAS', '1']);
    assert.equal(+header[2], records.length);
    assert.equal(bytes.readUInt32LE(0), 1);
    assert.equal(bytes.readUInt32LE(4), 3072);
    assert.equal(bytes.readUInt32LE(8), 3072);
    assert.equal(bytes.length, 12 + 3072 * 3072 * 4);
    const keys = new Set();
    for (const [name, direction, frame, left, bottom, ax, ay, meters] of records) {
        const key = `${name}:${direction}:${frame}`;
        assert(!keys.has(key), key);
        keys.add(key);
        assert(+left >= 0 && +left + 192 <= 3072);
        assert(+bottom >= 0 && +bottom + 192 <= 3072);
        assert(Number.isFinite(+ax) && Number.isFinite(+ay) && +meters > 0);
        let visible = 0;
        for (let y = +bottom; y < +bottom + 192; ++y)
            for (let x = +left; x < +left + 192; ++x)
                visible += bytes[12 + (y * 3072 + x) * 4 + 3] > 0;
        assert(visible > 10, `empty sprite: ${key}`);
        assert(visible < 192 * 192, `missing transparency: ${key}`);
    }
});

test('all four creatures have four directions and distinct walking frames', () => {
    for (const name of ['Human_7H', 'Wolf', 'Tiger', 'Deer']) {
        const group = records.filter(row => row[0] === name);
        assert.equal(group.length, 16);
        for (let direction = 0; direction < 4; ++direction) {
            const hashes = new Set();
            for (const row of group.filter(row => +row[1] === direction)) {
                const hash = require('node:crypto').createHash('sha256');
                for (let y = +row[4]; y < +row[4] + 192; ++y) {
                    const start = 12 + (y * 3072 + +row[3]) * 4;
                    hash.update(bytes.subarray(start, start + 192 * 4));
                }
                hashes.add(hash.digest('hex'));
            }
            assert(hashes.size > 1, `frozen animation: ${name}, ${direction}`);
        }
    }
});

test('all scene resource names are present in the runtime cache', () => {
    const names = new Set(records.map(row => row[0]));
    for (const name of ['Human_7H', 'Wolf', 'Tiger', 'Deer', 'Tree_Oak', 'Tree_Pine',
        'Rock_Limestone', 'Crate', 'Barrel_Hooped', 'Lantern_Warm', 'Bed_Straw',
        'Weapon_Sword', 'Reeds_Black', 'Black_Crystal_Cluster', 'Boot_Clue',
        'Terrain_Moss_PBR_Tile', 'Terrain_Gravel_PBR_Tile',
        'Terrain_DampEarth_PBR_Tile', 'Village_House']) {
        assert(names.has(name), `missing required model: ${name}`);
    }
});
