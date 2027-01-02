/*
 * Golden / ProtoWeb · tests/core-probes.js
 * 纯 Node 探针：验证 core/ 三个纯模块（不依赖 DOM / jsdom）。
 * 运行：cd Golden/ProtoWeb && node tests/core-probes.js
 */
'use strict';

const fs = require('fs');
const path = require('path');
const assert = require('assert');

const webRoot = path.resolve(__dirname, '..');
const repoRoot = path.resolve(webRoot, '..', '..');
const P = require(path.join(webRoot, 'core/project-document.js'));
const G = require(path.join(webRoot, 'core/config-generator.js'));
const A = require(path.join(webRoot, 'core/asset-generator.js'));
const Atlas = require(path.join(webRoot, 'core/atlas-parser.js'));

// 1. 三份样例文档解析 + 视图
const cxx = path.join(repoRoot, 'CXXCSS');
const projectParsed = P.parseProjectDocument(fs.readFileSync(path.join(cxx, 'config.json'), 'utf8'));
assert.ok(projectParsed.ok, 'config.json parse failed: ' + JSON.stringify(projectParsed.errors));
const targetParsed = P.parseInkingConfigDocument(fs.readFileSync(path.join(cxx, 'InkingConfig.json'), 'utf8'));
assert.ok(targetParsed.ok, 'InkingConfig.json parse failed: ' + JSON.stringify(targetParsed.errors));
const assetParsed = P.parseAssetLibraryDocument(fs.readFileSync(path.join(cxx, 'AssetLibrary.json'), 'utf8'));
assert.ok(assetParsed.ok, 'AssetLibrary.json parse failed: ' + JSON.stringify(assetParsed.errors));

// 2. InkingConfig.h 生成（与契约一致）
const tv = P.inkingDocumentToView(targetParsed.doc);
const spec = {
  colorKeys: tv.colorKeys.slice(1),
  tags: tv.tags,
  themes: tv.themes.map(t => ({ name: t.name, colors: tv.colorKeys.map(k => t.colors[k]) })),
  currentThemeIndex: Math.max(0, tv.themes.findIndex(t => t.name === tv.currentTheme)),
  borderless: tv.window.borderless,
  transparent: tv.window.transparent,
  roundedCorners: tv.window.roundedCorners,
  backdrop: tv.window.backdrop,
  isFullScreen: tv.window.fullscreen,
  alwaysOnTop: tv.window.alwaysOnTop,
  designWidth: tv.design.width,
  designHeight: tv.design.height,
  startupScene: tv.startupScene,
  zoomLevels: tv.zoomLevels,
  projectAssetPath: tv.projectAssetPath,
  assetPath: tv.assetPath,
  assetEncryption: tv.assetEncryption
};
const g = G.build(spec);
assert.ok(g.ok, 'config generator failed: ' + JSON.stringify(g.errors));
assert.ok(g.code.includes('class InkingConfig'), 'config generated lacks InkingConfig');
assert.ok(g.code.includes('_designWidth = ' + tv.design.width + ';'), 'design width mismatch');
assert.ok(g.code.includes('_startupScene = "' + tv.startupScene + '";'), 'startup scene mismatch');
assert.ok(g.code.includes('StartupScene()'), 'startup scene getter missing');
assert.ok(!G.build({ ...spec, startupScene: '' }).ok, 'empty startupScene should fail');
assert.ok(!G.build({ ...spec, startupScene: '   ' }).ok, 'whitespace startupScene should fail');

// 3. AssetLibrary.json 视角 → 生成 cpp，与仓库样例生成物逐字一致
const av = P.assetLibraryDocumentToView(assetParsed.doc);
const a = A.build({ assets: av.assets });
assert.ok(a.ok, 'asset generator failed: ' + JSON.stringify(a.errors));
const expectedCpp = fs.readFileSync(path.join(repoRoot, 'src/asset/InkingAssetLibrary.cpp'), 'utf8');
assert.strictEqual(a.code, expectedCpp, 'generated cpp differs from src/asset/InkingAssetLibrary.cpp');

// 4. 文档往返：三种默认文档与视图转换
const defProject = P.createDefaultProjectDocument();
assert.ok(P.parseProjectDocument(P.stringifyDocument(defProject)).ok, 'default project roundtrip');
const defInking = P.createDefaultInkingConfigDocument(G.DEFAULT_SPEC);
assert.ok(P.parseInkingConfigDocument(P.stringifyDocument(defInking)).ok, 'default inking roundtrip');
const defAssets = P.createDefaultAssetLibraryDocument();
assert.ok(P.parseAssetLibraryDocument(P.stringifyDocument(defAssets)).ok, 'default asset roundtrip');

// 5. 默认资源锁定校验（缺一项 / 改备注均拒绝）
const withMissing = JSON.parse(JSON.stringify(defAssets));
withMissing.assets = withMissing.assets.slice(0, 1);
assert.ok(P.validateAssetLibraryDocument(withMissing).length > 0, 'missing default asset should error');
const withEditedRemarks = JSON.parse(JSON.stringify(defAssets));
withEditedRemarks.assets[1].remarks = 'changed';
assert.ok(P.validateAssetLibraryDocument(withEditedRemarks).length > 0, 'changed default remarks should error');

// 6. 图集解析：TexturePacker JSON Hash / Array、Rotate/Trim 拦截、越界、PNG 尺寸探测
const atlasHashText = JSON.stringify({
  frames: {
    'btn_ok.png': { frame: { x: 0, y: 0, w: 32, h: 16 }, rotated: false, trimmed: false },
    'btn_no.png': { frame: { x: 32, y: 0, w: 32, h: 16 }, rotated: false, trimmed: false }
  },
  meta: { app: 'https://www.codeandweb.com/texturepacker', image: 'ui_atlas.png', size: { w: 128, h: 64 } }
});
const parsedHash = Atlas.parseTexturePacker(atlasHashText);
assert.ok(parsedHash.ok, 'atlas hash parse failed: ' + JSON.stringify(parsedHash.errors));
assert.strictEqual(parsedHash.atlas.width, 128, 'atlas width from meta.size');
assert.strictEqual(parsedHash.atlas.height, 64, 'atlas height from meta.size');
assert.strictEqual(parsedHash.atlas.frames.length, 2, 'atlas frame count');
assert.deepStrictEqual(parsedHash.atlas.frames[1], { name: 'btn_no.png', x: 32, y: 0, w: 32, h: 16 }, 'frame rect');

const atlasArrayText = JSON.stringify({
  frames: [
    { filename: 'a.png', frame: { x: 0, y: 0, w: 8, h: 8 }, rotated: false, trimmed: false },
    { filename: 'b.png', frame: { x: 8, y: 0, w: 8, h: 8 }, rotated: false, trimmed: false }
  ],
  meta: { image: 'arr.png', size: { w: 16, h: 8 } }
});
const parsedArray = Atlas.parseTexturePacker(atlasArrayText);
assert.ok(parsedArray.ok, 'atlas array parse failed: ' + JSON.stringify(parsedArray.errors));
assert.strictEqual(parsedArray.atlas.frames[0].name, 'a.png', 'array frame name');

const rotatedText = JSON.stringify({
  frames: { 'r.png': { frame: { x: 0, y: 0, w: 8, h: 8 }, rotated: true, trimmed: false } },
  meta: { image: 'r.png', size: { w: 8, h: 8 } }
});
const parsedRotated = Atlas.parseTexturePacker(rotatedText);
assert.ok(!parsedRotated.ok, 'rotated frame should be rejected');
assert.ok(parsedRotated.errors.some(e => e.code === 'rotated'), 'rotated error code');
assert.ok(parsedRotated.errors.some(e => e.message.includes('Rotate（旋转）')), 'rotated instruction');
assert.ok(parsedRotated.errors.some(e => e.message.includes('rotated')), 'rotated flag mentioned');

const trimmedText = JSON.stringify({
  frames: { 't.png': { frame: { x: 0, y: 0, w: 8, h: 8 }, rotated: false, trimmed: true } },
  meta: { image: 't.png', size: { w: 8, h: 8 } }
});
const parsedTrimmed = Atlas.parseTexturePacker(trimmedText);
assert.ok(!parsedTrimmed.ok, 'trimmed frame should be rejected');
assert.ok(parsedTrimmed.errors.some(e => e.code === 'trimmed'), 'trimmed error code');
assert.ok(parsedTrimmed.errors.some(e => e.message.includes('Trim（裁剪透明边）')), 'trimmed instruction');

const outOfBounds = Atlas.parseTexturePacker(JSON.stringify({
  frames: { 'big.png': { frame: { x: 120, y: 0, w: 16, h: 16 }, rotated: false, trimmed: false } },
  meta: { image: 'x.png', size: { w: 128, h: 64 } }
}));
assert.ok(!outOfBounds.ok && outOfBounds.errors.some(e => e.message.includes('超出图集尺寸')), 'out of bounds rejected');

const mismatchedSize = Atlas.parseTexturePacker(atlasHashText, { imageWidth: 64, imageHeight: 64 });
assert.ok(!mismatchedSize.ok && mismatchedSize.errors.some(e => e.code === 'size-mismatch'), 'image/meta size mismatch rejected');

const pngHeader = Buffer.alloc(24);
Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]).copy(pngHeader, 0);
pngHeader.writeUInt32BE(13, 8);
pngHeader.write('IHDR', 12, 'ascii');
pngHeader.writeUInt32BE(256, 16);
pngHeader.writeUInt32BE(128, 20);
assert.deepStrictEqual(Atlas.probeImageSize(pngHeader), { width: 256, height: 128 }, 'png size probe');

// 7. 图集条目：文档校验、生成器校验、8 字段生成、自指/嵌套/悬空引用拦截
const atlasDoc = {
  schema: 'cxxcss-asset-library',
  version: 1,
  assets: [
    { assetId: 1, name: 'Icon/inking-logo.png', remarks: '示例图标（Golden 默认提供）' },
    { assetId: 2, name: 'Font/LXGWWenKaiLite-Regular.ttf', remarks: '项目默认字体（LXGW WenKai Lite）' },
    { assetId: 3, name: 'Atlas/ui_atlas.png', remarks: 'ui' },
    { assetId: 4, name: 'btn_ok.png', remarks: 'ui', atlasAssetId: 3, atlasX: 0, atlasY: 0, atlasW: 32, atlasH: 16 },
    { assetId: 5, name: 'btn_no.png', remarks: 'ui', atlasAssetId: 3, atlasX: 32, atlasY: 0, atlasW: 32, atlasH: 16 }
  ]
};
assert.deepStrictEqual(P.validateAssetLibraryDocument(atlasDoc), [], 'valid atlas doc should pass');
const atlasGen = A.build({ assets: atlasDoc.assets });
assert.ok(atlasGen.ok, 'atlas build failed: ' + JSON.stringify(atlasGen.errors));
assert.ok(atlasGen.code.includes('{4, "btn_ok.png", "ui", 3, 0, 0, 32, 16},'), 'sprite line 8 fields');
assert.ok(atlasGen.code.includes('{3, "Atlas/ui_atlas.png", "ui"},'), 'atlas page stays 3 fields');

const atlasView = P.assetLibraryDocumentToView(atlasDoc);
const atlasDocRound = P.assetLibraryViewToDocument(atlasView);
assert.deepStrictEqual(atlasDocRound.assets[3], atlasDoc.assets[3], 'sprite roundtrip keeps atlas fields');
assert.ok(!('atlasAssetId' in atlasDocRound.assets[0]), 'normal entry roundtrip stays 3 fields');

function cloneAssets() { return JSON.parse(JSON.stringify(atlasDoc.assets)); }
const selfRef = cloneAssets();
selfRef[3].atlasAssetId = 4;
assert.ok(P.validateAssetLibraryDocument({ assets: selfRef }).some(e => e.message.includes('不能指向自己')), 'doc self reference rejected');
assert.ok(A.validateSpec({ assets: selfRef }).some(e => e.message.includes('不能指向自己')), 'gen self reference rejected');

const nestedRef = cloneAssets();
nestedRef.push({ assetId: 6, name: 'nested.png', remarks: '', atlasAssetId: 4, atlasX: 0, atlasY: 0, atlasW: 8, atlasH: 8 });
assert.ok(P.validateAssetLibraryDocument({ assets: nestedRef }).some(e => e.message.includes('不能指向图集子图')), 'doc nested atlas rejected');
assert.ok(A.validateSpec({ assets: nestedRef }).some(e => e.message.includes('不能指向图集子图')), 'gen nested atlas rejected');

const missingRef = cloneAssets();
missingRef[4].atlasAssetId = 99;
assert.ok(P.validateAssetLibraryDocument({ assets: missingRef }).some(e => e.message.includes('不存在')), 'doc missing atlas target rejected');
assert.ok(A.validateSpec({ assets: missingRef }).some(e => e.message.includes('不存在')), 'gen missing atlas target rejected');

const badCoords = cloneAssets();
badCoords[3].atlasW = 0;
assert.ok(P.validateAssetLibraryDocument({ assets: badCoords }).some(e => e.path.endsWith('.atlasW')), 'doc zero atlasW rejected');
assert.ok(A.validateSpec({ assets: badCoords }).some(e => e.path.endsWith('.atlasW')), 'gen zero atlasW rejected');

const strayCoords = cloneAssets();
strayCoords[2].atlasX = 5;
assert.ok(P.validateAssetLibraryDocument({ assets: strayCoords }).some(e => e.path.endsWith('.atlasX')), 'doc normal entry with atlasX rejected');
assert.ok(A.validateSpec({ assets: strayCoords }).some(e => e.path.endsWith('.atlasX')), 'gen normal entry with atlasX rejected');

const defaultSprite = cloneAssets();
defaultSprite[0] = { assetId: 1, name: 'Icon/inking-logo.png', remarks: '示例图标（Golden 默认提供）', atlasAssetId: 3, atlasX: 0, atlasY: 0, atlasW: 8, atlasH: 8 };
assert.ok(P.validateAssetLibraryDocument({ assets: defaultSprite }).some(e => e.message.includes('默认资源')), 'doc default asset as sprite rejected');
assert.ok(A.validateSpec({ assets: defaultSprite }).some(e => e.message.includes('默认资源')), 'gen default asset as sprite rejected');

console.log('core-probes OK: config lines=' + g.code.split('\n').length + ', asset cpp matches repo, atlas parser & atlas entries OK');
