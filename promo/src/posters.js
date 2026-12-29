// 平台封面和详情图。用宣传片（film.js）的同一套场景和字，画幅由网址 ?w=&h= 决定；每张图是下面 posters 里的一项。
import './film.js';
const {THREE, W, H, INK, RED, BLACK, P, main, usb, text, hand, project, paint, index, panel, mac} = window.K, DEG = Math.PI / 180;

const plain = (l, str, x, y, size, color = INK, {w = 700, align = 'left', lh = 1.5} = {}) => { l.x.fillStyle = color; l.x.font = `${w} ${size}px "Noto Sans SC"`; l.x.textAlign = align; l.x.textBaseline = 'top'; str.split('\n').forEach((s, i) => l.x.fillText(s, x, y + i * size * lh)); };
const box = (l, x, y, w, h, c) => { l.x.fillStyle = c; l.x.fillRect(x, y, w, h); };
const show = names => { for (const n in P) P[n].visible = !names || names.includes(n); };
// 引线：从零件中心拉到标签
function tag(l, group, str, x, y, {sub = '', side = 1, dx = 0, dy = 0, color = INK, size = 40} = {}) {
  mac.updateMatrixWorld(true); const b = new THREE.Box3().setFromObject(group), c = b.getCenter(new THREE.Vector3()).project(window.K.cam()), px = (c.x + 1) / 2 * W + dx, py = (1 - c.y) / 2 * H + dy;
  const q = l.x; q.strokeStyle = RED; q.lineWidth = 5; q.beginPath(); q.moveTo(px, py); q.lineTo(px, y + size * .7); q.lineTo(x - side * 18, y + size * .7); q.stroke(); box(l, px - 9, py - 9, 18, 18, RED);
  plain(l, str, x, y, size, color, {w: 800, align: side > 0 ? 'left' : 'right'}); if (sub) plain(l, sub, x, y + size * 1.45, size * .68, INK, {w: 500, align: side > 0 ? 'left' : 'right'});
}
const cv = document.createElement('canvas'); cv.width = cv.height = 230; const cx = cv.getContext('2d');
const face = (l, clip, f, x, y, k) => { paint(clip, Math.min(f, index.clips[clip] - 1), cx, 1); l.x.imageSmoothingEnabled = false; l.x.drawImage(cv, x, y, 230 * k, 230 * k); };
const foot = (l, c, s = '机身为 3D 渲染，屏幕内容由固件的画图代码生成') => plain(l, s, 60, H - 62, 24, c, {w: 500});

// 把零件放到地面上：x、z 是地面位置（毫米），rx 是翻转角度
function put(g, x, z, rx = 0, ry = 0) { g.rotation.set(rx * DEG, 0, ry * DEG); g.position.set(0, 0, 0); mac.updateMatrixWorld(true); const b = new THREE.Box3().setFromObject(g), c = b.getCenter(new THREE.Vector3()); g.position.set(x - c.x, -(z - c.z), -b.min.y); }

// 详情页最上面的横幅：左边名字和一句话（中间一段是红字），右边机身从色块里探出来
const banner = (a, hot, z, sub) => ({w: 2520, h: 800, bg: '#f4f0e6', f: () => ({clip: 'big_wink', sec: .85, turn: -.34, cam: [0, 58, 226], at: [0, 33, 0], shift: -.25,
    back: l => { const q = l.x; q.fillStyle = '#e2dccd'; for (let y = 30; y < H; y += 40) for (let x = 30; x < W; x += 40) q.fillRect(x, y, 4, 4);
      q.fillStyle = RED; q.beginPath(); q.roundRect(1390, 150, 1010, 540, 44); q.fill();
      [['big_pet', 40, 1478, 330, -.13], ['sea', 90, 2275, 300, .12]].forEach(([c, n, x, y, a]) => { q.save(); q.translate(x, y); q.rotate(a); q.fillStyle = BLACK; q.beginPath(); q.roundRect(-150, -150, 300, 300, 30); q.fill(); paint(c, n, cx, 1); q.imageSmoothingEnabled = true; q.drawImage(cv, -128, -128, 256, 256); q.restore(); });
      text(l, 'DESK AI', 164, 98, 46, 6, {weight: 900, color: BLACK}); box(l, 172, 446, 110, 12, RED);
      let x = 170; for (const [t, c] of [[a, BLACK], [hot, '#e8503f'], [z, BLACK]]) { plain(l, t, x, 496, 62, c, {w: 900}); x += q.measureText(t).width; }
      plain(l, sub, 172, 612, 40, '#6d675b', {w: 500}); },
    front: l => { const q = l.x; q.fillStyle = '#fff'; q.beginPath(); q.rect(0, 0, W, H); q.roundRect(0, 0, W, H, 48); q.fill('evenodd'); }})});

const view = (clip, sec, turn, name) => ({w: 2000, h: 1500, bg: '#f4f0e6', f: () => ({clip, sec, turn, cam: [0, 60, 262], at: [0, 34, 0],
    back: l => { text(l, name, 80, 60, 22, 5, {weight: 900, color: BLACK}); }, front: l => foot(l, '#6d675b')})});

const posters = {
  // 立创开源平台封面 23:16
  'oshwhub/cover': {w: 2300, h: 1600, bg: RED, f: () => ({clip: 'big_happy', sec: 1.6, turn: -.42, cam: [0, 62, 262], at: [0, 36, 0], shift: -.25,
    back: l => { text(l, 'DESK AI', 116, 262, 43, 6, {weight: 900}); text(l, '巴掌大的', 120, 640, 38, 5, {weight: 900, color: BLACK}); text(l, 'AI 复古小电脑', 120, 868, 28, 5, {weight: 900, color: BLACK}); box(l, 120, 1190, 640, 108, BLACK); plain(l, 'BK7258 · 开源项目', 152, 1212, 56, INK, {w: 800}); plain(l, '电路 / 外壳 / 固件源码', 122, 1334, 48, BLACK, {w: 700}); }})},
  'oshwhub/00-banner': banner('巴掌大的复古小电脑，', '按一下', '就能聊', '立创 BK7258 模组 · 2 寸 AMOLED · 3D 打印外壳'),
  'makerworld/00-banner': banner('巴掌大的复古小电脑，', '四个件', '就能拼好', '约 50 × 52 × 69 mm · PLA · 电路和固件也开源'),
  'oshwhub/01-talk': {w: 1800, h: 1000, bg: BLACK, f: () => ({clip: 'mac_talk', sec: 2.9, turn: .26, ink: RED, cam: [0, 56, 226], at: [0, 36, 0], shift: .2, shadow: 0,
    back: l => { text(l, '按一下', 1010, 180, 40, 5, {weight: 900}); text(l, '就能聊', 1010, 420, 40, 5, {weight: 900, color: RED}); plain(l, '联网接入云端大模型，它听、它想、它说\n说的话逐字显示在屏幕上\n还能让它调音量、换皮肤、定番茄钟', 1016, 700, 34, INK, {w: 500, lh: 1.7}); }})},
  'oshwhub/02-touch': {w: 1800, h: 1000, bg: RED, f: () => ({clip: 'big_pet', sec: 1.2, turn: -.38, cam: [0, 60, 236], at: [0, 38, 0], shift: -.2,
    back: l => { text(l, '摸摸它', 84, 200, 44, 5, {weight: 900}); text(l, '它会变成猫', 88, 470, 26, 5, {weight: 900, color: BLACK}); plain(l, '屏幕不同位置反应不同，用力晃它会头晕\n待机时自己演小剧场，夜里自动调暗', 90, 700, 34, BLACK, {lh: 1.7}); },
    front: () => { const c = project(panel, [0, 15.5, 0]); hand(c.x, c.y, 13, true); }})},
  'oshwhub/03-screens': {w: 1800, h: 1500, bg: BLACK, f: () => ({hide: true, back: l => { text(l, '没人理它的时候', 80, 50, 28, 5, {weight: 900}); text(l, '它自己会玩', 80, 236, 28, 5, {weight: 900, color: RED});
    const c = [['big_idle', 20], ['big_wink', 30], ['big_dizzy', 40], ['fly', 20], ['planet', 20], ['mac_idle', 20], ['fishing', 20], ['ufo', 20], ['piano', 20], ['balloon', 20], ['giant', 20], ['kaleido', 20], ['muyu', 60], ['sea', 60], ['surf', 20]];
    c.forEach(([n, f], i) => { const x = 80 + i % 5 * 332, y = 470 + (i / 5 | 0) * 332; box(l, x - 3, y - 3, 318, 318, '#3a362f'); face(l, n, f, x, y, 312 / 230); }); }})},
  'oshwhub/04-sea': {w: 1800, h: 1000, bg: BLACK, f: () => ({clip: 'sea', sec: 2.4, turn: .32, tilt: .05, hop: 7, shadow: 0, cam: [0, 56, 226], at: [0, 33, 0], shift: .18, sea: 1,
    back: l => { text(l, '充电', 1060, 90, 40, 6, {weight: 900}); text(l, '是一片海', 1064, 374, 26, 6, {weight: 900, color: RED}); }, front: l => plain(l, '水位就是电量\n说话、倾斜、手指都能掀起浪', 1068, 712, 36, INK, {w: 700, lh: 1.6})})},
  'oshwhub/05-explode': {w: 1800, h: 1350, bg: BLACK, f: () => ({clip: 'big_idle', sec: .6, explode: 1.08, turn: .98, ink: RED, cam: [0, 116, 470], at: [0, 55, 0], shift: -.03,
    back: l => text(l, '拆开看看', 70, 50, 28, 5, {weight: 900}),
    front: l => { tag(l, P.hood, '上壳', 270, 500, {sub: '卡扣 + 2 颗螺丝', side: -1, dx: -60}); tag(l, P.bat, '电池', 400, 350, {sub: '1S 锂电池', side: -1, dx: -60}); tag(l, main, '主板', 1160, 170, {sub: '35 × 40 mm，4 层', dy: -60, dx: 30}); tag(l, P.base, '底座', 720, 1130, {sub: '所有零件都装在它上面', side: -1, dy: 60}); tag(l, P.screen, '2 寸 AMOLED', 1370, 400, {sub: '460 × 460，带触摸', dy: -40}); tag(l, P.bezel, '磁吸面框', 1470, 1150, {sub: '吸上去，压住屏幕', dy: 60}); foot(l, INK, '3D 渲染，电池为示意'); }})},
  'oshwhub/06-boards': {w: 1800, h: 1250, bg: RED, only: ['board', 'usb'], f: () => ({clip: null, shadow: 0, cam: [0, 40, 239], at: [0, 40, 0],
    place: () => { const b = main.clone(true); P.board.add(b); main.rotation.set(0, 0, 0); main.position.set(-50, 26, 51); b.rotation.set(0, 0, Math.PI); b.position.set(-3, 26, 51); usb.rotation.set(90 * DEG, 0, 0); usb.position.set(48, 26, 51); },
    back: l => { text(l, '两块板', 80, 20, 24, 5, {weight: 900, color: BLACK}); ['主板正面', '主板背面', 'USB 小板'].forEach((t, i) => plain(l, t, [277, 863, 1500][i], 750, 32, BLACK, {align: 'center'}));
      plain(l, '主板　35 × 40 mm，4 层', 80, 870, 46, INK, {w: 900}); plain(l, 'BK7258 模组 · Wi-Fi + 蓝牙 · 屏幕座\nTP4056 充电 · TLV62569 降压 · HT6872 功放 · MEMS 麦克风\nQMI8658A 六轴 · TTP223 触摸 · CH340N 自动下载', 80, 952, 32, BLACK, {lh: 1.7}); plain(l, 'USB 小板　25 × 22 mm，2 层', 1080, 870, 46, INK, {w: 900}); plain(l, 'USB-C · 电源开关\n过压保护 · 自恢复保险丝\nTVS · ESD', 1080, 952, 32, BLACK, {lh: 1.7}); }})},
  // MakerWorld 4:3。2026-12-20 起封面要和实物照片一致，这里的渲染图只能先当草稿和说明图
  'makerworld/cover-draft': {w: 2000, h: 1500, bg: RED, f: () => ({clip: 'big_happy', sec: 1.6, turn: -.42, cam: [0, 64, 268], at: [0, 35, 0], shift: -.21,
    back: l => { text(l, 'DESK', 96, 330, 52, 6, {weight: 900}); text(l, 'AI', 96, 680, 52, 6, {weight: 900}); plain(l, 'Retro mini computer\nwith an AI inside', 110, 1080, 58, BLACK, {w: 800, lh: 1.35}); }})},
  'makerworld/01-parts': {w: 2000, h: 1500, bg: BLACK, only: ['base', 'hood', 'bezel', 'cap'], f: () => ({clip: null, ink: RED, cam: [0, 270, 390], at: [14, 24, 0],
    place: () => { put(P.base, -66, 0, 0, -20); put(P.hood, 6, 0, 180, 20); put(P.bezel, 74, -14, 90, 0); put(P.cap, 124, 4, 90, 0); },
    back: l => { text(l, '四个打印件', 80, 60, 28, 5, {weight: 900}); plain(l, '4 printed parts', 86, 262, 44, RED, {w: 800}); },
    front: l => { [['底座', 'Base · 地板朝下', P.base], ['上壳', 'Hood · 顶朝下', P.hood], ['面框', 'Bezel · 正面朝下', P.bezel], ['按键', 'Button · 顶杆朝上', P.cap]].forEach(([a, b, g], i) => { mac.updateMatrixWorld(true); const B = new THREE.Box3().setFromObject(g), c = new THREE.Vector3((B.min.x + B.max.x) / 2, 0, B.max.z).project(window.K.camera), x = (c.x + 1) / 2 * W, y = (1 - c.y) / 2 * H + 26; plain(l, a, x, y, 46, INK, {w: 900, align: 'center'}); plain(l, b, x, y + 66, 28, INK, {w: 500, align: 'center'}); }); }})},
  'makerworld/02-assembly': {w: 2000, h: 1500, bg: BLACK, only: ['base', 'hood', 'bezel', 'cap', 'screen', 'bat', 'board', 'usb'], f: () => ({clip: 'big_idle', sec: .6, explode: 1.08, turn: .98, ink: RED, cam: [0, 116, 476], at: [0, 53, 0], shift: -.03,
    back: l => text(l, '装配顺序', 80, 60, 28, 5, {weight: 900}),
    front: l => { tag(l, usb, '1 USB 小板', 560, 1240, {sub: '2 颗 M2', side: -1}); tag(l, main, '2 主板', 1290, 210, {sub: '4 颗 M2×6', dx: 40, dy: -60}); tag(l, P.screen, '3 屏幕', 1540, 420, {sub: '先断电再插', dy: -70}); tag(l, P.bat, '4 电池', 480, 390, {sub: '装好主板再放', side: -1, dx: -60}); tag(l, P.hood, '5 上壳', 320, 600, {sub: '从上往下滑到底', side: -1, dx: -60}); tag(l, P.bezel, '6 磁吸面框', 1600, 1260, {sub: '每边 6 颗 Φ4×2 磁铁', dy: 70}); }})},
  'makerworld/03-back': {w: 2000, h: 1500, bg: RED, f: () => ({clip: null, turn: Math.PI - .5, cam: [0, 66, 262], at: [0, 34, 0], shift: -.2,
    back: l => { text(l, '背面', 96, 240, 46, 6, {weight: 900}); text(l, '也认真', 98, 560, 38, 6, {weight: 900, color: BLACK}); plain(l, '喇叭格栅、散热槽、铭牌\nUSB-C 和电源开关都在这里', 108, 960, 44, BLACK, {lh: 1.6}); }})},
  // “模型图片”用的多角度渲染，角上标明是渲染，不能当实拍图
  'makerworld/04-angle': view('big_pet', .52, -.6, '斜 45°'),
  'makerworld/05-front': view('big_wink', .85, 0, '正面'),
  'makerworld/06-side': view('big_idle', .6, -Math.PI / 2, '侧面'),
};
window.posters = Object.fromEntries(Object.entries(posters).map(([n, p]) => [n, [p.w, p.h]]));
window.K.cam = () => window.K.camera;
window.poster = name => { const p = posters[name]; show(p.only); window.K.draw({bg: p.bg, f: () => ({...p.f()})}, 0, 0); };
window.ready = true;
