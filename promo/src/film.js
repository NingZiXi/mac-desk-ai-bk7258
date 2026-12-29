import * as THREE from 'three';
import {STLLoader} from '../vendor/STLLoader.js';
import {RoomEnvironment} from '../vendor/RoomEnvironment.js';
import {RoundedBoxGeometry} from '../vendor/RoundedBoxGeometry.js';
import {GLTFLoader} from '../vendor/GLTFLoader.js';
import {mergeVertices, toCreasedNormals} from '../vendor/BufferGeometryUtils.js';

const Q = new URLSearchParams(location.search), W = +Q.get('w') || 1920, H = +Q.get('h') || 1080, PX = 5;                       // PX：一个“像素块”是几个真实像素
const INK = '#f3ecdb', RED = '#ff6b5e', BLACK = '#0b0a09';

const renderer = new THREE.WebGLRenderer({antialias: true, preserveDrawingBuffer: true});
renderer.setSize(W, H); renderer.shadowMap.enabled = true; renderer.shadowMap.type = THREE.PCFShadowMap;
renderer.toneMapping = THREE.NoToneMapping; renderer.autoClear = false; document.body.append(renderer.domElement);
const scene = new THREE.Scene(), camera = new THREE.PerspectiveCamera(24, W / H, 1, 2000);
scene.environment = new THREE.PMREMGenerator(renderer).fromScene(new RoomEnvironment(), .04).texture; scene.environmentIntensity = .4;
const sun = new THREE.DirectionalLight('#fff4e2', 2.05); sun.position.set(-95, 150, 95); sun.castShadow = true; sun.shadow.mapSize.set(4096, 4096);
Object.assign(sun.shadow.camera, {left: -110, right: 110, top: 110, bottom: -110, far: 500}); sun.shadow.bias = -.0004; sun.shadow.normalBias = .12; sun.shadow.radius = 3;
scene.add(sun);

// ---- 机身：外壳 STL（毫米，z 向上，正面朝 -y）→ three（y 向上，正面朝 +z）
const mac = new THREE.Group(), body = new THREE.Group(); mac.add(body); scene.add(mac);
body.rotation.x = -Math.PI / 2; body.position.z = 26;
const plastic = new THREE.MeshPhysicalMaterial({color: '#e4d9c0', roughness: .62, clearcoat: .12, clearcoatRoughness: .6});
const part = n => { const g = new THREE.Group(); g.name = n; body.add(g); return g; };
const P = Object.fromEntries(['base', 'hood', 'bezel', 'cap', 'screen', 'board', 'usb', 'bat'].map(n => [n, part(n)]));
const load = async name => {
  const g = toCreasedNormals(mergeVertices((await new STLLoader().loadAsync(`../../enclosure/stl/mac_${name}.stl`)).deleteAttribute('normal'), .002), .5);
  const m = new THREE.Mesh(g, plastic); m.castShadow = m.receiveShadow = true; P[name].add(m);
};
const leaning = g => { const l = new THREE.Group(); l.position.set(0, 5.4, 13.5); l.rotation.x = -3 * Math.PI / 180; g.add(l); return l; };   // 前面板向后倾 3°
const lean = leaning(P.screen), leanCap = leaning(P.cap);
// 屏幕：36 mm 见方，460×460，界面是 230 格
const cells = document.createElement('canvas'); cells.width = cells.height = 230; const cc = cells.getContext('2d'), img = cc.createImageData(230, 230);
const big = document.createElement('canvas'); big.width = big.height = 1840; const bc = big.getContext('2d'); bc.imageSmoothingEnabled = false;
const tex = new THREE.CanvasTexture(big); tex.colorSpace = THREE.SRGBColorSpace; tex.anisotropy = 16;
const SY = 44.3 - 13.5;
const glass = new THREE.Mesh(new THREE.PlaneGeometry(39.4, 39.8), new THREE.MeshPhysicalMaterial({color: '#050505', roughness: .12, clearcoat: 1, side: THREE.DoubleSide}));
const panel = new THREE.Mesh(new THREE.PlaneGeometry(35.88, 35.88), new THREE.MeshBasicMaterial({map: tex, toneMapped: false}));
for (const [m, y] of [[glass, -2.55], [panel, -2.6]]) { m.rotation.x = Math.PI / 2; m.position.set(0, y, SY); lean.add(m); }
const glow = new THREE.PointLight(INK, 0, 90, 1.6); glow.position.set(0, -14, SY); lean.add(glow);
// 按键：外壳的原件，按键正面刻着标志。cap 是它的中心点，按下时整体往里走
const cap = new THREE.Object3D(); cap.position.set(-13, -4.7, 4.4); leanCap.add(cap);
const floor = new THREE.Mesh(new THREE.PlaneGeometry(900, 900), new THREE.ShadowMaterial({opacity: 1})); floor.rotation.x = -Math.PI / 2; floor.receiveShadow = true;
const floorScene = new THREE.Scene();

// ---- 影子：低分辨率渲染，再用 Bayer 网点变成 1-bit 像素块
const low = new THREE.WebGLRenderTarget(W / PX, H / PX), quadCam = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1), quadScene = new THREE.Scene();
const dither = new THREE.ShaderMaterial({transparent: true, depthTest: false, depthWrite: false, uniforms: {t: {value: low.texture}, ink: {value: new THREE.Color(BLACK)}, size: {value: new THREE.Vector2(W / PX, H / PX)}, k: {value: .62}},
  vertexShader: 'varying vec2 u;void main(){u=uv;gl_Position=vec4(position.xy,0.,1.);}',
  fragmentShader: `varying vec2 u;uniform sampler2D t;uniform vec3 ink;uniform vec2 size;uniform float k;
  float b2(vec2 a){a=floor(a);return fract(a.x/2.+a.y*a.y*.75);} float b4(vec2 a){return b2(.5*a)*.25+b2(a);} float b8(vec2 a){return b4(.5*a)*.25+b2(a);}
  void main(){vec2 c=floor(u*size);float s=texture2D(t,(c+.5)/size).a*k; if(s<=b8(c)+.02) discard; gl_FragColor=vec4(ink,1.);\n#include <colorspace_fragment>\n}`});
quadScene.add(new THREE.Mesh(new THREE.PlaneGeometry(2, 2), dither));


// ---- 电路板（硬件工程里的 3D 模型）和电池
async function board(name, group, place) {
  const g = (await new GLTFLoader().loadAsync(`../assets/${name}.glb`)).scene; g.scale.setScalar(1000);
  g.traverse(o => { if (o.isMesh) { o.castShadow = o.receiveShadow = true; o.material.metalness = Math.min(o.material.metalness, .3); o.material.roughness = .55; } });
  const h = new THREE.Group(); h.add(g); place(h); h.updateMatrixWorld(true); const box = new THREE.Box3().setFromObject(h), c = box.getCenter(new THREE.Vector3()), d = box.getSize(new THREE.Vector3());
  const o = new THREE.Group(); h.position.sub(c); o.add(h); group.add(o); console.log(name, d.toArray().map(v => v.toFixed(1)).join(' ')); return o;
}
const bat = new THREE.Mesh(new RoundedBoxGeometry(34, 18, 50, 4, 2), new THREE.MeshStandardMaterial({color: '#8d8778', roughness: .7})); bat.castShadow = bat.receiveShadow = true; bat.position.set(0, 32, 30); P.bat.add(bat);
const wrap = new THREE.Mesh(new RoundedBoxGeometry(34.3, 18.3, 9, 4, 1.5), new THREE.MeshStandardMaterial({color: RED, roughness: .6})); wrap.position.set(0, 0, 14); bat.add(wrap);

// ---- 平面层
const canvasLayer = (w, h) => { const c = document.createElement('canvas'); c.width = w; c.height = h; const x = c.getContext('2d'); x.imageSmoothingEnabled = false; const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.minFilter = t.magFilter = THREE.NearestFilter; t.generateMipmaps = false;
  const s = new THREE.Scene(); s.add(new THREE.Mesh(new THREE.PlaneGeometry(2, 2), new THREE.MeshBasicMaterial({map: t, transparent: true, depthTest: false, depthWrite: false, toneMapped: false}))); return {x, t, s, c}; };
const back = canvasLayer(W, H), front = canvasLayer(W, H), lw = W / PX, lh = H / PX, lo = canvasLayer(lw, lh);   // lo：低分辨率像素层（海、转场）
const BAYER = (() => { const m = n => n === 1 ? [[0]] : (p => { const h = n / 2, r = []; for (let y = 0; y < n; y++) { r[y] = []; for (let x = 0; x < n; x++) r[y][x] = 4 * p[y % h][x % h] + [[0, 2], [3, 1]][y / h | 0][x / h | 0]; } return r; })(m(n / 2)); return m(8).map(r => r.map(v => (v + .5) / 64)); })();
const rgb = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16));

// ---- 像素字：思源黑体先画成 n 像素高的 1-bit 点阵，再放大 k 倍；一个字一个字弹出来
const memo = {}, mc = document.createElement('canvas').getContext('2d', {willReadFrequently: true});
function glyph(ch, n, weight, color) {
  const key = [ch, n, weight, color].join(); if (memo[key]) return memo[key];
  const f = `${weight} ${n}px "Noto Sans SC"`; mc.font = f; const adv = mc.measureText(ch).width, c = document.createElement('canvas'), x = c.getContext('2d', {willReadFrequently: true});
  c.width = Math.ceil(adv) + 4; c.height = Math.ceil(n * 1.35); x.font = f; x.fillStyle = color; x.fillText(ch, 2, Math.round(n * 1.02));
  const d = x.getImageData(0, 0, c.width, c.height); for (let i = 3; i < d.data.length; i += 4) d.data[i] = d.data[i] > 118 ? 255 : 0; x.putImageData(d, 0, 0); return memo[key] = {c, adv};
}
function text(l, str, px, py, n, k, {t = 9, gap = .055, weight = 800, color = INK, align = 0, jig = 0} = {}) {
  if (t < 0) return; const g = [...str].map(c => glyph(c, n, weight, color)), w = g.reduce((s, q) => s + q.adv, 0) * k; let x = px - w * align;
  g.forEach((q, i) => { const p = clamp((t - i * gap) / .2); if (p > 0) { const dy = Math.round((1 - outBack(p)) * n * .45) * k, j = jig ? Math.round(Math.sin(t * 47 + i * 2.1) * jig) * k : 0; l.x.drawImage(q.c, Math.round(x) - 2 * k + j, Math.round(py + dy), q.c.width * k, q.c.height * k); } x += q.adv * k; });
}
// ---- 像素手
const HAND = ['.....XX.........', '....XooX........', '....XooX........', '....XooX........', '....XooXXX......', '....XooXooXXX...', '....XooXooXooXX.', '.XX.XooXooXooXoX', 'XooXXooooooooXoX', 'XoooXooooooooooX', '.XooXooooooooooX', '..XooooooooooooX', '..XooooooooooooX', '...XoooooooooooX', '...XooooooooooX.', '....XoooooooooX.', '.....XooooooooX.', '.....XooooooooX.', '.....XXXXXXXXXX.'];
function hand(x, y, k = 14, down = false) { (down ? [...HAND].reverse() : HAND).forEach((r, j) => [...r].forEach((c, i) => { if (c !== '.') { front.x.fillStyle = c === 'X' ? BLACK : INK; front.x.fillRect(Math.round(x + (i - 6) * k), Math.round(y + (down ? j - HAND.length : j) * k), k, k); } })); }

// ---- 数学
const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v)), mix = (a, b, p) => a + (b - a) * p, outBack = p => 1 + 2.7 * (p - 1) ** 3 + 1.7 * (p - 1) ** 2, outCubic = p => 1 - (1 - p) ** 3, inCubic = p => p ** 3, inOut = p => p < .5 ? 4 * p ** 3 : 1 - (2 - 2 * p) ** 3 / 2;
const go = (t, a, d, e = inOut) => e(clamp((t - a) / d));
const mix3 = (a, b, p) => a.map((v, i) => mix(v, b[i], p));

// ---- 界面画面
const index = await (await fetch('../.work/screens/index.json')).json(), clips = {};
await Promise.all(Object.keys(index.clips).map(async n => clips[n] = new Uint8Array(await (await fetch(`../.work/screens/${n}.bin`)).arrayBuffer())));
function paint(clip, f, out, k) { const N = 230 * 230, d = clips[clip], o = clamp(Math.floor(f + 1e-4), 0, index.clips[clip] - 1) * N; let lit = 0;
  for (let i = 0; i < N; i++) { const c = index.palette[d[o + i]]; img.data[i * 4] = c[0]; img.data[i * 4 + 1] = c[1]; img.data[i * 4 + 2] = c[2]; img.data[i * 4 + 3] = 255; lit += c[1]; }
  cc.putImageData(img, 0, 0); out.drawImage(cells, 0, 0, 230 * k, 230 * k); return lit / N; }
function screen(clip, sec) { if (!clip) { bc.fillStyle = '#000'; bc.fillRect(0, 0, 1840, 1840); glow.intensity = 0; } else glow.intensity = paint(clip, sec * 30, bc, 8) * 2.2; tex.needsUpdate = true; }

await Promise.all(['900', '800', '700'].map(w => document.fonts.load(`${w} 40px "Noto Sans SC"`, '字')));
P.button = P.cap; await Promise.all([load('base'), load('hood'), load('bezel'), load('button')]); delete P.button;
{ const m = P.cap.children.find(o => o.isMesh); m.geometry.computeBoundingBox(); const c = m.geometry.boundingBox; console.log('button', c.min.toArray().map(v => v.toFixed(1)).join(' '), '|', c.max.toArray().map(v => v.toFixed(1)).join(' ')); body.updateMatrixWorld(true); cap.attach(m); }
const main = await board('pcb1', P.board, h => h.rotation.set(Math.PI, 0, 0)); main.position.set(0, 13, 36);
const usb = await board('pcb_usb', P.usb, h => h.rotation.set(Math.PI / 2, 0, 0)); usb.position.set(0, 38, 8);

// 一面墙的小电脑，每台演一出
const WALL = ['rain', 'fly', 'planet', 'surf', 'parade', 'kaleido', 'fishing', 'cascade', 'garden', 'ufo', 'space', 'piano', 'fish', 'print', 'balloon'], wall = new THREE.Group(); wall.visible = false; scene.add(wall);
const cells15 = WALL.map((clip, i) => { const b = body.clone(true), c = document.createElement('canvas'); c.width = c.height = 920; const x = c.getContext('2d'); x.imageSmoothingEnabled = false; const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 8;
  b.traverse(o => { if (o.material === panel.material) o.material = new THREE.MeshBasicMaterial({map: t, toneMapped: false}); if (o.isLight) o.intensity = 0; }); for (const n of ['board', 'usb', 'bat']) b.getObjectByName(n).visible = false;
  const g = new THREE.Group(); g.add(b); g.position.set((i % 5 - 2) * 66, (1 - (i / 5 | 0)) * 84 - 34, 0); wall.add(g); return {g, x, t, clip}; });

// ---- 分镜 ----  每个镜头：t = 镜头内的秒数，T = 全片时间；返回这一帧的样子
const BEAT = .5, home = {cam: [0, 60, 252], at: [0, 35.5, 0]};
const SCR = [0, 43.6, 28.2];                                // 屏幕中心（世界坐标）
const EXPLODE = {cap: [0, -74, 0], bezel: [0, -50, 0], screen: [0, -26, 0], base: [0, 0, 0], board: [0, 8, 62], usb: [0, 34, 26], bat: [0, 40, 58], hood: [0, 78, 6]};
const card = (l1, l2, at2, x = 84) => (l, t) => { text(l, l1, x, 236, 48, 5, {t: t - .25}); text(l, l2, x + 4, 548, 26, 5, {t: t - at2, weight: 900, color: BLACK}); };
const montage = [['fly', 1, .55], ['planet', .5, -.3], ['surf', .5, .3], ['gum', 1, 0], ['giant', .5, -.2], ['fishing', .5, .35], ['ufo', .5, -.4], ['kaleido', .5, .15], ['piano', .5, -.25], ['balloon', .5, .3], ['cascade', .5, 0]];
const strikes = [0, 1, 2, 3, 4, 5, 6, 7].map(i => .5 + i * .5);
const film = [
  {name: 'open', from: 0, to: 6, bg: BLACK, f(t) {
    const p = go(t, 4.9, 1.1, x => x * x * x * (x * (6 * x - 15) + 10));
    const s = {clip: t < .4 ? null : t < 3.45 ? 'boot' : t < 4.9 ? 'look' : 'big_happy', at_: t < 3.45 ? t - .4 : t < 4.9 ? t - 3.45 + 1.13 : t - 4.7};
    return {clip: s.clip, sec: s.at_, cam: mix3([0, 46.3, 66.5], [0, 58, 290], p), at: mix3([0, 44.2, 28], [0, 36, 0], p), shadow: p > .5 ? .62 : 0,
      front: l => { if (t < 5.1) text(l, '嗨。', 1420, 740, 48, 5, {t: t - 4.15, gap: .16, weight: 700}); }, wipe: t > 5.35 ? {p: (t - 5.35) / .65, to: RED} : null}; }},
  {name: 'turn', from: 6, to: 11, bg: RED, f(t) {
    const p = go(t, 0, 1.6), q = go(t, .5, 1.3);
    return {clip: 'big_happy', sec: t + 1.3, turn: mix(0, -Math.PI * 2 - .4, p) + t * .012, hop: Math.sin(clamp(t / 1.6) * Math.PI) * 9, cam: mix3([0, 58, 290], home.cam, q), at: mix3([0, 36, 0], home.at, q), shift: -.17 * q,
      back: l => { text(l, '一台巴掌大的', 88, 300, 26, 5, {t: t - 1.5, weight: 900, color: BLACK}); text(l, '复古', 84, 440, 40, 5, {t: t - 2.25, weight: 900}); text(l, '小电脑', 84, 680, 40, 5, {t: t - 2.5, weight: 900}); }}; }},
  {name: 'press', from: 11, to: 13, bg: BLACK, f(t) {
    const down = clamp(1 - Math.abs(t - 1.08) / .14) , x = go(t, .25, .7, outCubic) - go(t, 1.35, .5, inCubic);
    return {clip: t < 1.05 ? 'mac_idle' : 'mac_listen', sec: t < 1.05 ? t : t - 1.05, turn: .3, cam: [-34 + t * 3, 40, 128], at: [-14, 26, 20], shift: -.13, press: down * .7, ink: RED,
      back: l => text(l, '按一下', 76, 330, 48, 5, {t: t - .1}),
      front: () => { const c = project(cap, [0, -1.7, -1]); hand(c.x + (1 - x) * 260, c.y + (1 - x) * 640 + 8 - down * 10, 16); }}; }},
  {name: 'talk', from: 13, to: 20, bg: BLACK, f(t) {
    const p = go(t, 3.3, 1), c = t < 2.4 ? ['mac_listen', t + .95] : t < 3.5 ? ['mac_think', t - 2.4] : ['mac_talk', t - 3.5];
    return {clip: c[0], sec: c[1], turn: mix(.34, .2, p) - t * .008, cam: mix3([0, 56, 252], [0, 50, 172], p), at: mix3(home.at, [0, 41, 0], p), shift: mix(.17, .165, p), ink: RED,
      back: l => { if (t < 3.5) { text(l, '“今天穿什么？”', 1090, 420, 20, 5, {t: t - .5, gap: .11, weight: 700}); } else text(l, '就能聊', 1170, 380, 44, 5, {t: t - 3.6, weight: 900, color: RED}); }}; }},
  {name: 'touch', from: 20, to: 25, bg: RED, f(t) {
    const x = go(t, .3, .7, outCubic) - go(t, 3.6, .7, inCubic), rub = t > 1.1 && t < 3.6 ? Math.sin((t - 1.1) * Math.PI * 2) : 0, cat = t >= 1.25;
    return {clip: cat ? 'big_pet' : 'big_idle', sec: cat ? t - 1.25 : t, turn: -.4 + rub * .02, tilt: rub * .018, cam: mix3(home.cam, [0, 59, 240], t / 5), at: home.at, shift: -.17,
      back: card('摸摸它', '它会变成猫', 1.75), front: () => { const c = project(panel, [rub * 8, 15.5, 0]); hand(c.x + (1 - x) * 200, c.y - (1 - x) * 520, 14, true); }}; }},
  {name: 'shake', from: 25, to: 29, bg: BLACK, f(t) {
    const a = go(t, .15, .5) * (1 - go(t, 1.9, .7)), w = Math.sin(t * Math.PI * 6), sway = go(t, 2.2, .5) * Math.sin((t - 2) * 3.4), diz = t > 1.5;
    return {clip: diz ? 'big_dizzy' : 'sneeze', sec: diz ? t - 1.5 : 1 + t * .3, turn: .38 + w * a * .22, tilt: w * a * .34 + sway * .09, hop: Math.abs(w) * a * 7, x: w * a * 13, ink: RED, cam: home.cam, at: home.at, shift: .17,
      back: l => { text(l, '别晃', 1140, 236, 48, 6, {t: t - .2, weight: 900, jig: a > .1 ? 1.6 * a : 0}); text(l, '头晕', 1146, 560, 30, 6, {t: t - 2, weight: 900, color: RED}); }}; }},
  {name: 'alone', from: 29, to: 30.5, bg: BLACK, f(t) { return {hide: true, back: l => text(l, '没人理它的时候', 960, 455, 26, 6, {t: t - .15, gap: .1, align: .5, weight: 800})}; }},
  ...(() => { let at = 30.5; return montage.map(([clip, len, turn], i) => { const from = at; at += len; return {name: clip, from, to: at, bg: i % 2 ? BLACK : RED, f(t) {
      const z = clip === 'gum' ? go(t, 0, .8, inCubic) : 0, e = 1 - outCubic(clamp(t / .22));
      return {clip, sec: t + .03, turn: turn + e * (i % 2 ? .5 : -.5), hop: e * 10, ink: i % 2 ? RED : BLACK, cam: [turn * 60, 56, mix(196, 176, clamp(t / len)) - z * 14], at: [0, 38, 0]}; }}; }); })(),
  {name: 'wall', from: 37, to: 39, bg: RED, f(t) { return {wall: t, hide: true, cam: [mix(-26, 26, t / 2), 14, mix(250, 560, go(t, 0, .8, outCubic))], at: [0, 0, 0], front: l => { if (t > .45) { l.x.fillStyle = BLACK; l.x.fillRect(560, 418, 800, 216); text(l, '它自己会玩', 960, 448, 28, 5, {t: t - .5, align: .5, weight: 900}); } }}; }},
  {name: 'sea', from: 39, to: 43.5, bg: BLACK, f(t) {
    const l = outCubic(clamp(t / 1.6));
    return {clip: 'sea', sec: t, turn: .32 + Math.sin(t * 1.1) * .05, tilt: Math.sin(t * 1.9) * .06 * l, hop: l * 7 + Math.sin(t * 2.4) * 1.8, shadow: 0, cam: [0, 56, 236], at: [0, 33, 0], shift: .16, sea: l,
      back: b => { text(b, '充电', 1120, 130, 40, 7, {t: t - .5, weight: 900}); text(b, '是一片海', 1126, 455, 26, 6, {t: t - 1.5, weight: 900, color: RED}); }}; }},
  {name: 'muyu', from: 43.5, to: 48, bg: RED, f(t) {
    const n = strikes.filter(s => t >= s).length, age = n ? t - strikes[n - 1] : 9, hit = Math.exp(-age * 14);
    return {clip: 'muyu', sec: t, turn: -.3, squash: hit * .07, shake: hit * 9 * (n > 7 ? 2 : 1), cam: mix3([0, 58, 236], [0, 54, 196], t / 4.5), at: [0, 37, 0], shift: -.14,
      back: l => { text(l, '功德', 90, 236, 44, 6, {t: t - .1, weight: 900}); }, front: l => { strikes.forEach((s, i) => { const a = t - s; if (a >= 0 && a < (i > 6 ? 9 : Math.min(1.1, strikes[7] - s))) { const last = i > 6; text(l, last ? '108' : '+1', last ? 90 : 150 + (i * 197) % 430, last ? 560 : 800 - Math.round(outCubic(clamp(a / 1.1)) * 26) * 10, last ? 44 : 26, 6, {t: a + .06, gap: .03, weight: 900, color: BLACK}); } }); }}; }},
  {name: 'explode', from: 48, to: 54.5, bg: BLACK, f(t) {
    const e = go(t, .25, 1.5, x => 1 - (1 - x) ** 4) - go(t, 5.7, .55, inCubic), o = clamp(t / 6.5);
    return {clip: 'big_idle', sec: clamp(t * .3, 0, 1.9), explode: e, turn: mix(.62, .95, o), cam: mix3([0, 66, 262], [0, 104, 440], e), at: mix3([0, 35, 0], [0, 50, 0], e), shift: mix(.17, .15, e), ink: RED,
      back: l => { ['电路', '外壳', '固件'].forEach((s, i) => text(l, s, 1330, 170 + i * 180, 30, 5, {t: t - 1.5 - i * .5, weight: 900})); text(l, '都给你', 1326, 740, 34, 5, {t: t - 3.5, weight: 900, color: RED}); }}; }},
  {name: 'end', from: 54.5, to: 60, bg: RED, f(t) {
    const off = t > 4.4, p = go(t, 0, .5, outBack);
    return {clip: t < 3 ? 'big_wink' : off ? (t < 4.95 ? 'boot' : null) : 'big_happy', sec: t < 3 ? t * .95 + .25 : off ? (4.95 - t) * 1.7 : t - 2.4, turn: mix(.95 - Math.PI * 2, -.36, go(t, 0, 1.1, outCubic)), squash: Math.exp(-t * 9) * .1, cam: [0, 60, 262], at: home.at, shift: -.19,
      back: l => { text(l, 'DESK AI', 84, 300, 44, 5, {t: t - .9, gap: .07, weight: 900}); text(l, '已经开源', 88, 560, 32, 4, {t: t - 1.75, weight: 800, color: BLACK}); if (t > 2.1) text(l, 'github.com/NingZiXi/mac-desk-ai-bk7258', 92, 756, 38, 1, {weight: 700, color: BLACK}); },
      front: l => { if (t > 2.1) { text(l, '画面为 3D 渲染，屏幕内容由固件的画图代码生成。部分第三方库除外。', 92, 946, 28, 1, {t: 9, weight: 700, color: BLACK}); text(l, '本项目与 Apple 没有关系。', 92, 988, 28, 1, {t: 9, weight: 700, color: BLACK}); } }, wipe: t > 4.9 ? {p: (t - 4.9) / .5, to: BLACK, over: true, inv: true} : null}; }},
];
const DUR = 60; window.DUR = DUR; window.cues = {strikes, montage};

function project(o, v) { o.updateWorldMatrix(true, false); const p = new THREE.Vector3(...v).applyMatrix4(o.matrixWorld).project(camera); return {x: (p.x + 1) / 2 * W, y: (1 - p.y) / 2 * H}; }
function wipe(w) { const c = rgb(w.to), d = lo.x.createImageData(lw, lh), R = Math.hypot(lw, lh) / 2, r = clamp(w.p) * 1.35; for (let y = 0; y < lh; y++) for (let x = 0; x < lw; x++) { let k = Math.hypot(x - lw / 2, y - lh / 2) / R; if (w.inv) k = 1 - k; if (k + BAYER[y % 8][x % 8] * .3 < r) { const i = (y * lw + x) * 4; d.data[i] = c[0]; d.data[i + 1] = c[1]; d.data[i + 2] = c[2]; d.data[i + 3] = 255; } } lo.x.putImageData(d, 0, 0); lo.t.needsUpdate = true; }
function sea(level, t) { const d = lo.x.createImageData(lw, lh), A = rgb(INK), D = [141, 135, 120]; for (let x = 0; x < lw; x++) { const s = Math.round(mix(lh + 8, lh * .655, level) + (Math.sin(x * .045 + t * 2.2) * 3.2 + Math.sin(x * .021 - t * 1.5) * 4 + Math.sin(x * .11 + t * 3.1) * 1.1) * (1 + (1 - level) * 1.5));
  for (let y = Math.max(0, s); y < lh; y++) { const i = (y * lw + x) * 4, z = y - s, on = z < 2, lit = on || BAYER[(y + (t * 6 | 0)) % 8][x % 8] < .16 + z / lh * .7, c = on ? A : lit ? D : [11, 10, 9]; d.data[i] = c[0]; d.data[i + 1] = c[1]; d.data[i + 2] = c[2]; d.data[i + 3] = lit ? 255 : 150; } } lo.x.putImageData(d, 0, 0); lo.t.needsUpdate = true; }

window.seek = T => { const sh = film.find(s => T >= s.from && T < s.to) || film[film.length - 1]; draw(sh, T - sh.from, T); };
function draw(sh, t, T) {
  const s = {turn: 0, tilt: 0, hop: 0, x: 0, shift: 0, shadow: .62, squash: 0, explode: 0, press: 0, shake: 0, cam: home.cam, at: home.at, ...sh.f(t)};
  screen(s.clip, s.sec || 0); mac.visible = !s.hide; wall.visible = s.wall !== undefined;
  mac.position.set(s.x, s.hop, 0); mac.rotation.set(0, s.turn, s.tilt, 'ZYX'); mac.scale.set(1 + s.squash * .5, 1 - s.squash, 1 + s.squash * .5);
  for (const n in P) P[n].position.set(...EXPLODE[n].map(v => v * s.explode)); cap.position.y = -4.7 + s.press; s.place?.();
  if (wall.visible) cells15.forEach((c, i) => { paint(c.clip, (s.wall * 30 + i * 3) % index.clips[c.clip], c.x, 4); c.t.needsUpdate = true; const b = (T * 2 + (i % 2) * .5) % 1; c.g.rotation.y = Math.sin(i * 1.7) * .22; c.g.children[0].position.y = Math.sin(b * Math.PI) * 5; });
  camera.position.set(...s.cam); camera.lookAt(...s.at); camera.setViewOffset(W, H, W * s.shift + Math.round(Math.sin(T * 91) * s.shake), Math.round(Math.cos(T * 77) * s.shake), W, H); camera.updateMatrixWorld();
  dither.uniforms.ink.value.set(s.ink || BLACK); dither.uniforms.k.value = s.shadow;
  back.x.fillStyle = sh.bg; back.x.fillRect(0, 0, W, H); front.x.clearRect(0, 0, W, H); s.back?.(back, t); s.front?.(front, t); back.t.needsUpdate = front.t.needsUpdate = true;
  if (s.wipe) wipe(s.wipe); if (s.sea !== undefined) sea(s.sea, T);
  const shade = s.shadow > 0 && !s.hide;
  if (shade) { scene.add(floor); mac.traverse(o => { if (o.material) o.material.colorWrite = false; }); renderer.setRenderTarget(low); renderer.setClearColor(0, 0); renderer.clear(); renderer.render(scene, camera); renderer.setRenderTarget(null); mac.traverse(o => { if (o.material) o.material.colorWrite = true; }); scene.remove(floor); }
  renderer.clear(); renderer.render(back.s, quadCam); if (s.wipe && !s.wipe.over) renderer.render(lo.s, quadCam); if (shade) renderer.render(quadScene, quadCam);
  if (!s.hide || s.wall !== undefined) { renderer.clearDepth(); renderer.render(scene, camera); }
  if (s.sea !== undefined) renderer.render(lo.s, quadCam); renderer.render(front.s, quadCam); if (s.wipe?.over) renderer.render(lo.s, quadCam);
}
const live = new URLSearchParams(location.search).has('play'); if (live) { const t0 = performance.now(); (function tick() { seek((performance.now() - t0) / 1000 % DUR); requestAnimationFrame(tick); })(); }
// 海报（posters.js）用同一套场景
window.K = {THREE, W, H, INK, RED, BLACK, P, main, usb, body, mac, text, hand, project, paint, draw, camera, clips, index, panel, cap};
if (!Q.has('poster')) window.ready = true;
