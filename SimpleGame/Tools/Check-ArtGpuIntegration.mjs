// Read-only asset/schema checks. Does not compile, create GL contexts, or touch saves/assets.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../Art');
const animated = path.join(root, 'LowPoly_Erdia_Animated_v2');
const read = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const assert = (condition, message) => { if (!condition) throw new Error(message); };
const identity = () => [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
const multiply = (a, b) => Array.from({ length: 16 }, (_, i) => {
    const row = i % 4, column = Math.floor(i / 4);
    return [0, 1, 2, 3].reduce((sum, k) => sum + a[k * 4 + row] * b[column * 4 + k], 0);
});
function local(node) {
    if (node.matrix) return node.matrix;
    const [x, y, z, w] = node.rotation ?? [0, 0, 0, 1];
    const t = node.translation ?? [0, 0, 0], s = node.scale ?? [1, 1, 1];
    return [(1 - 2 * (y*y + z*z))*s[0], 2*(x*y + z*w)*s[0], 2*(x*z - y*w)*s[0], 0,
        2*(x*y - z*w)*s[1], (1 - 2*(x*x + z*z))*s[1], 2*(y*z + x*w)*s[1], 0,
        2*(x*z + y*w)*s[2], 2*(y*z - x*w)*s[2], (1 - 2*(x*x + y*y))*s[2], 0,
        ...t, 1];
}
function glb(file) {
    const bytes = fs.readFileSync(file);
    assert(bytes.readUInt32LE(0) === 0x46546c67 && bytes.readUInt32LE(4) === 2, file);
    return JSON.parse(bytes.toString('utf8', 20, 20 + bytes.readUInt32LE(12)));
}
function world(document) {
    const parent = new Map();
    document.nodes.forEach((node, i) => (node.children ?? []).forEach(child => parent.set(child, i)));
    const cache = new Map();
    const transform = (i) => {
        if (!cache.has(i)) cache.set(i, multiply(parent.has(i) ? transform(parent.get(i)) : identity(), local(document.nodes[i])));
        return cache.get(i);
    };
    return transform;
}
const driver = glb(path.join(animated, 'Exports/NPC_Presets/SK_ER_npc_rau.glb'));
const driverWorld = world(driver);
const common = new Map(driver.skins[0].joints.map(i => [driver.nodes[i].name, driverWorld(i)]));
assert(common.size === 33, 'NPC common rig must have 33 unique bones');
for (const clip of ['Idle', 'Walk', 'Run'])
    assert(driver.animations.some(a => a.name.endsWith('_' + clip)), 'Missing exact common clip ' + clip);
const parts = read(path.join(animated, 'Data/npc_part_catalog.json')).parts;
for (const part of parts) {
    const document = glb(path.join(animated, part.file));
    const partWorld = world(document);
    for (const skin of document.skins) for (const i of skin.joints) {
        const expected = common.get(document.nodes[i].name);
        assert(expected, 'Missing common bone in ' + part.mesh);
        assert(partWorld(i).every((v, k) => Math.abs(v - expected[k]) <= .002), 'Bind mismatch in ' + part.mesh);
    }
    for (const mesh of document.meshes) for (const primitive of mesh.primitives)
        assert(primitive.attributes.JOINTS_0 !== undefined && primitive.attributes.WEIGHTS_0 !== undefined,
            'Missing skin attributes in ' + part.mesh);
}
const species = read(path.join(animated, 'Data/creature_catalog.json')).species;
for (const entry of species) {
    const document = glb(path.join(animated, entry.file));
    assert(document.skins[0].joints.length === 27 && document.animations.length === 12, entry.mesh);
}
const catalog = read(path.join(root, 'LowPoly_Erdia_v1/Data/mesh_catalog.json')).assets;
for (const entry of catalog) assert(fs.existsSync(path.join(root, 'LowPoly_Erdia_v1', entry.file)), entry.file);
const palettes = read(path.join(root, 'LowPoly_Erdia_v1/Data/material_palettes.json'));
for (const preset of read(path.join(animated, 'Data/npc_presets.json')).presets)
    assert(palettes.npc_palettes.some(p => p.index === preset.palette_index), 'Unknown v2 palette');
console.log(`PASS static metadata: ${parts.length} NPC parts match one 33-bone rig; ${species.length} creatures have 27 bones/12 clips; ${catalog.length} static meshes resolve.`);
console.log('Not verified: C++ compilation, shader compilation, GPU output, animation appearance, gameplay or performance.');
