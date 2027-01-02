/*
 * Golden / ProtoWeb · tests/ui-smoke.js
 * 浏览器层 jsdom 冒烟：打开样例 CXXCSS → 改设计宽度保存 → 生成头文件 → 切资源库 → 导入/备注/查看/移除资源 → 生成 cpp → 错误页覆盖默认。
 * 运行（需 jsdom；本机在 WorkBuddy 的 node 工作区）：
 *   NODE_PATH=/home/shyi/.workbuddy/binaries/node/workspace/node_modules node ProtoWeb/tests/ui-smoke.js
 */
'use strict';
const fs = require('fs');
const path = require('path');
const { JSDOM } = require('jsdom');

const webDir = path.resolve(__dirname, '..');
const repoRoot = path.resolve(webDir, '..', '..');

function assert(cond, msg) {
  if (!cond) throw new Error('ASSERT FAIL: ' + msg);
}
function sleep(ms) { return new Promise(r => setTimeout(r, ms)); }

class FakeFile {
  constructor(name, content, type) {
    this.name = name;
    this.content = Buffer.isBuffer(content) ? content.toString('utf8') : String(content);
    this.type = type || '';
  }
}
class FakeFileHandle {
  constructor(name, content) {
    this.kind = 'file';
    this.name = name;
    this._content = content;
  }
  async getFile() {
    const f = new FakeFile(this.name, this._content, this.name.endsWith('.png') ? 'image/png' : '');
    f.text = async () => f.content;
    f.arrayBuffer = async () => Buffer.from(f.content);
    return f;
  }
  async createWritable() {
    let data = '';
    const self = this;
    return {
      async write(chunk) {
        if (typeof chunk === 'string') data += chunk;
        else if (chunk && typeof chunk.arrayBuffer === 'function') {
          data += Buffer.from(await chunk.arrayBuffer()).toString('utf8');
        } else if (chunk && chunk.text) {
          data += await chunk.text();
        } else if (Buffer.isBuffer(chunk)) {
          data += chunk.toString('utf8');
        } else {
          data += String(chunk);
        }
      },
      async close() { self._content = data; },
      async abort() { throw new Error('abort'); }
    };
  }
}
class FakeDirHandle {
  constructor(name, files, dirs) {
    this.kind = 'directory';
    this.name = name;
    this._files = files || new Map(); // name -> content
    this._dirs = dirs || new Map();   // name -> FakeDirHandle
  }
  static fromTree(obj, name) {
    const files = new Map();
    const dirs = new Map();
    for (const [key, val] of Object.entries(obj || {})) {
      if (typeof val === 'string') files.set(key, new FakeFileHandle(key, val));
      else {
        if (!val || typeof val !== 'object') continue;
        dirs.set(key, FakeDirHandle.fromTree(val, key));
      }
    }
    return new FakeDirHandle(name || 'CXXCSS', files, dirs);
  }
  async *entries() {
    for (const [name, h] of this._files) yield [name, h];
    for (const [name, d] of this._dirs) yield [name, d];
  }
  async getDirectoryHandle(name, opts) {
    if (this._dirs.has(name)) return this._dirs.get(name);
    if (opts && opts.create) {
      const d = new FakeDirHandle(name);
      this._dirs.set(name, d);
      return d;
    }
    const e = new Error('dir not found: ' + name); e.name = 'NotFoundError'; throw e;
  }
  async getFileHandle(name, opts) {
    if (this._files.has(name)) return this._files.get(name);
    if (opts && opts.create) {
      const f = new FakeFileHandle(name, '');
      this._files.set(name, f);
      return f;
    }
    const e = new Error('file not found: ' + name); e.name = 'NotFoundError'; throw e;
  }
  // test-only helpers
  readFile(rel) {
    const parts = rel.split('/');
    let cur = this;
    for (let i = 0; i < parts.length - 1; i++) {
      cur = cur._dirs.get(parts[i]);
      if (!cur) return undefined;
    }
    const f = cur._files.get(parts[parts.length - 1]);
    return f ? f._content : undefined;
  }
  hasFile(rel) {
    return this.readFile(rel) !== undefined;
  }
}

function buildSampleTree() {
  const cxx = path.join(repoRoot, 'CXXCSS');
  function walk(dir, relBase) {
    const out = {};
    for (const ent of fs.readdirSync(dir, { withFileTypes: true })) {
      if (ent.name === '.gitkeep') continue;
      const rel = relBase ? relBase + '/' + ent.name : ent.name;
      if (ent.isDirectory()) {
        out[ent.name] = walk(path.join(dir, ent.name), rel);
      } else {
        // avoid loading 14MB font; just placeholder content
        if (ent.name.endsWith('.ttf')) out[ent.name] = 'FAKEFONT';
        else if (ent.name.endsWith('.png')) out[ent.name] = 'FAKEPNG';
        else out[ent.name] = fs.readFileSync(path.join(dir, ent.name), 'utf8');
      }
    }
    return out;
  }
  const tree = walk(cxx, '');
  // ensure empty component folders exist
  for (const name of ['Button', 'Panel', 'Label', 'Image', 'Text', 'Theme', 'Atlas']) {
    if (!tree[name]) tree[name] = {};
  }
  return tree;
}

async function loadPage() {
  const html = fs.readFileSync(path.join(webDir, 'index.html'), 'utf8');
  const dom = new JSDOM(html, { url: 'http://localhost/ProtoWeb/index.html', runScripts: 'dangerously', pretendToBeVisual: true });
  const { window } = dom;
  // inject globals jsdom may miss
  window.TextEncoder = TextEncoder;
  window.confirm = () => true;
  if (!window.URL.createObjectURL) window.URL.createObjectURL = () => 'blob:mock';
  else window.URL.createObjectURL = () => 'blob:mock';
  window.URL.revokeObjectURL = () => {};
  const scriptSrcs = Array.from(window.document.querySelectorAll('script[src]')).map(s => s.getAttribute('src'));
  for (const src of scriptSrcs) {
    const code = fs.readFileSync(path.join(webDir, src), 'utf8');
    window.eval(code + '\n//# sourceURL=' + src);
  }
  return { dom, window, document: window.document, scriptSrcs };
}

function fireInput(window, el, value) {
  el.value = value;
  el.dispatchEvent(new window.Event('input', { bubbles: true }));
}
function fireChange(window, el) {
  el.dispatchEvent(new window.Event('change', { bubbles: true }));
}
function fakePngBytes(width, height) {
  const buf = Buffer.alloc(24);
  Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]).copy(buf, 0);
  buf.writeUInt32BE(13, 8);
  buf.write('IHDR', 12, 'ascii');
  buf.writeUInt32BE(width, 16);
  buf.writeUInt32BE(height, 20);
  return buf;
}
function fakeBufferFile(name, buffer, mime) {
  return {
    name: name,
    type: mime || 'application/octet-stream',
    size: buffer.length,
    async arrayBuffer() {
      return buffer.buffer.slice(buffer.byteOffset, buffer.byteOffset + buffer.byteLength);
    },
    slice(start, end) {
      const stop = end == null ? buffer.length : Math.min(end, buffer.length);
      const part = buffer.subarray(start, stop);
      return {
        async arrayBuffer() {
          return part.buffer.slice(part.byteOffset, part.byteOffset + part.byteLength);
        }
      };
    }
  };
}
function fakeTextFile(name, text) {
  const buffer = Buffer.from(text, 'utf8');
  return Object.assign(fakeBufferFile(name, buffer, 'application/json'), {
    async text() { return text; }
  });
}
function selectFile(window, input, file) {
  Object.defineProperty(input, 'files', { value: [file], configurable: true });
  input.dispatchEvent(new window.Event('change', { bubbles: true }));
}
async function waitFor(fn, msg, timeout = 2000) {
  const start = Date.now();
  while (Date.now() - start < timeout) {
    if (fn()) return;
    await sleep(20);
  }
  throw new Error('TIMEOUT: ' + msg);
}

(async () => {
  const { window, document, scriptSrcs } = await loadPage();
  console.log('scripts loaded:', scriptSrcs.join(', '));

  // 1. welcome view
  assert(document.querySelector('.welcome-card'), 'welcome card rendered');
  assert(document.querySelector('.brand-mark img, img.brand-mark'), 'brand logo img');
  assert(document.querySelector('.welcome-card [data-action="open-project"]'), 'welcome open button');

  // 2. open sample project
  const tree = buildSampleTree();
  const root = FakeDirHandle.fromTree(tree, 'CXXCSS');
  const outputDirs = { include: new FakeDirHandle('include'), asset: new FakeDirHandle('asset') };
  window.showDirectoryPicker = async (opts) => {
    if (opts && opts.id === 'cxxcss-output') {
      return document.getElementById('previewPath').textContent.includes('InkingAssetLibrary')
        ? outputDirs.asset : outputDirs.include;
    }
    return root;
  };
  document.getElementById('openProjectBtn').click();
  await waitFor(() => document.getElementById('projectName').textContent === 'CXXCSS', 'project opened');
  assert(document.querySelector('[data-tree-view="config"]'), 'tree has config view');
  await waitFor(() => document.querySelector('#codePreview').textContent.includes('class InkingConfig'), 'config preview generated');

  // 3. edit design width & save
  const widthInput = document.querySelector('[data-role="design-size"][data-option="designWidth"]');
  assert(widthInput, 'design width input');
  fireInput(window, widthInput, '1280');
  await waitFor(() => document.querySelector('#codePreview').textContent.includes('_designWidth = 1280;'), 'preview reflects width');
  const sceneInput = document.querySelector('[data-role="startup-scene"]');
  assert(sceneInput, 'startup scene input');
  fireInput(window, sceneInput, 'BootScene');
  await waitFor(() => document.querySelector('#codePreview').textContent.includes('_startupScene = "BootScene";'), 'preview reflects startup scene');
  document.getElementById('saveConfigBtn').click();
  await waitFor(() => JSON.parse(root.readFile('InkingConfig.json')).design.width === 1280, 'InkingConfig.json saved');
  await waitFor(() => JSON.parse(root.readFile('InkingConfig.json')).startupScene === 'BootScene', 'startup scene saved');
  const cfgAfter = JSON.parse(root.readFile('config.json'));
  assert(cfgAfter.generate.directory === '../include', 'config.json untouched');
  const configTextAfter = root.readFile('config.json');
  assert(configTextAfter.includes('$comment'), 'config comment kept');
  const assetTextBeforeView = root.readFile('AssetLibrary.json');

  // invalid width blocks
  fireInput(window, widthInput, '0');
  await waitFor(() => !document.getElementById('errorBanner').hidden, 'error banner shown');
  assert(document.getElementById('generateBtn').disabled, 'generate disabled on error');
  fireInput(window, widthInput, '1280');
  await waitFor(() => document.getElementById('errorBanner').hidden, 'error cleared');
  assert(!document.getElementById('generateBtn').disabled, 'generate re-enabled');

  // 3.5 generate header file into bound output directory
  document.getElementById('generateBtn').click();
  await waitFor(() => outputDirs.include.hasFile('InkingConfig.h'), 'generated InkingConfig.h');
  assert(outputDirs.include.readFile('InkingConfig.h').includes('class InkingConfig'), 'generated header content');

  // 4. asset view
  document.querySelector('[data-tree-view="asset"]').click();
  await waitFor(() => document.getElementById('previewPath').textContent.includes('InkingAssetLibrary.cpp'), 'asset view active');
  await waitFor(() => document.querySelector('#codePreview').textContent.includes('RegisterAsset'), 'asset preview generated');
  const rows = Array.from(document.querySelectorAll('[data-asset-row]'));
  assert(rows.length === 2, 'two default assets, got ' + rows.length);
  assert(rows.every(r => r.classList.contains('is-locked')), 'default rows locked');
  assert(rows.every(r => r.querySelector('[data-role="asset-remarks"]').readOnly), 'default remarks readonly');
  assert(rows.every(r => r.querySelector('[data-action="remove-asset"]').disabled), 'default remove disabled');

  // 5. import asset
  const subInput = document.querySelector('[data-role="asset-import-subfolder"]');
  const remInput = document.querySelector('[data-role="asset-import-remarks"]');
  subInput.value = 'Sprites';
  remInput.value = '测试资源';
  const importInput = document.getElementById('assetImportInput');
  importInput.click = () => {};
  document.querySelector('[data-action="import-asset"]').click();
  const fakeUpload = new window.File(['hello asset'], 'hero.txt', { type: 'text/plain' });
  Object.defineProperty(importInput, 'files', { value: [fakeUpload], configurable: true });
  importInput.dispatchEvent(new window.Event('change', { bubbles: true }));
  await waitFor(() => Array.from(document.querySelectorAll('.asset-name')).some(e => e.textContent.includes('Sprites/hero.txt')), 'imported asset row');
  assert(root.hasFile('Asset/Sprites/hero.txt'), 'asset file copied');
  await waitFor(() => JSON.parse(root.readFile('AssetLibrary.json')).assets.some(a => a.assetId === 3 && a.name === 'Sprites/hero.txt'), 'AssetLibrary.json saved imported');
  assert(root.readFile('AssetLibrary.json').includes('$comment'), 'asset comment kept');

  // 6. edit remarks of non-default
  const thirdRow = Array.from(document.querySelectorAll('[data-asset-row]')).find(r => r.textContent.includes('Sprites/hero.txt'));
  assert(thirdRow, 'third row exists');
  const rt = thirdRow.querySelector('[data-role="asset-remarks"]');
  fireInput(window, rt, '改后备注');
  await waitFor(() => JSON.parse(root.readFile('AssetLibrary.json')).assets.find(a => a.assetId === 3).remarks === '改后备注', 'remarks saved');
  assert(JSON.parse(root.readFile('AssetLibrary.json')).assets[0].remarks === '示例图标（Golden 默认提供）', 'default remarks intact');
  // config.json untouched by asset edits
  assert(JSON.parse(root.readFile('config.json')).generate.directory === '../include', 'config still clean');

  // 7. view asset preview (text)
  Array.from(document.querySelectorAll('[data-action="view-asset"]'))[2].click();
  await waitFor(() => { const p = document.querySelector('[data-asset-preview]'); return p && p.textContent.includes('非图片资源'); }, 'asset preview ready');
  const panel = document.querySelector('[data-asset-preview]');
  assert(panel.textContent.includes('下载该资源文件'), 'text asset download link');
  document.querySelector('[data-action="close-asset-preview"]').click();
  assert(!document.querySelector('[data-asset-preview]').textContent.includes('Sprites/hero.txt'), 'preview closed');

  // 8. remove third asset
  thirdRow.querySelector('[data-action="remove-asset"]').click();
  await waitFor(() => Array.from(document.querySelectorAll('[data-asset-row]')).length === 2, 'asset removed from list');
  assert(root.hasFile('Asset/Sprites/hero.txt'), 'file not deleted on remove');
  await waitFor(() => JSON.parse(root.readFile('AssetLibrary.json')).assets.length === 2, 'removal saved');

  // 8.2 atlas import: reject rotated / trimmed TexturePacker frames
  const atlasJsonInput = document.getElementById('atlasJsonInput');
  const atlasImageInput = document.getElementById('atlasImageInput');
  assert(atlasJsonInput && atlasImageInput, 'atlas file inputs exist');
  const metaSize = { image: 'ui_atlas.png', size: { w: 128, h: 64 } };

  selectFile(window, atlasJsonInput, fakeTextFile('atlas.json', JSON.stringify({
    frames: { 'r.png': { frame: { x: 0, y: 0, w: 8, h: 8 }, rotated: true, trimmed: false } },
    meta: metaSize
  })));
  await waitFor(() => {
    const box = document.querySelector('[data-atlas-errors]');
    return box && box.textContent.includes('Rotate（旋转）');
  }, 'rotated atlas rejected with Rotate hint');

  selectFile(window, atlasJsonInput, fakeTextFile('atlas.json', JSON.stringify({
    frames: { 't.png': { frame: { x: 0, y: 0, w: 8, h: 8 }, rotated: false, trimmed: true } },
    meta: metaSize
  })));
  await waitFor(() => {
    const box = document.querySelector('[data-atlas-errors]');
    return box && box.textContent.includes('Trim（裁剪透明边）');
  }, 'trimmed atlas rejected with Trim hint');

  // 8.3 valid atlas JSON + image -> preview overlay, rename validation, toggle selection, import
  const validAtlas = {
    frames: {
      'btn_ok.png': { frame: { x: 0, y: 0, w: 32, h: 16 }, rotated: false, trimmed: false },
      'btn_no.png': { frame: { x: 32, y: 0, w: 32, h: 16 }, rotated: false, trimmed: false }
    },
    meta: metaSize
  };
  selectFile(window, atlasJsonInput, fakeTextFile('atlas.json', JSON.stringify(validAtlas)));
  await waitFor(() => document.querySelectorAll('.atlas-frame-box').length === 2, 'atlas frames overlay rendered');
  const atlasImageFile = fakeBufferFile('ui_atlas.png', fakePngBytes(128, 64), 'image/png');
  selectFile(window, atlasImageInput, atlasImageFile);
  await waitFor(() => document.querySelector('[data-atlas-stage] img'), 'atlas image stage rendered');

  const confirmAtlasBtn = () => document.querySelector('[data-action="confirm-atlas-import"]');
  const firstNameInput = document.querySelector('[data-role="atlas-sprite-name"][data-id="0"]');
  assert(firstNameInput && firstNameInput.value === 'btn_ok.png', 'sprite name defaults to frame name');
  fireInput(window, firstNameInput, 'Icon/inking-logo.png');
  await waitFor(() => confirmAtlasBtn().disabled &&
    document.querySelector('[data-atlas-error-for="0"]').textContent.includes('重复'), 'duplicate sprite name blocks import');
  fireInput(window, firstNameInput, 'btn_ok.png');
  await waitFor(() => !confirmAtlasBtn().disabled, 'sprite name conflict cleared');

  const secondBox = document.querySelector('.atlas-frame-box[data-id="1"]');
  secondBox.click();
  assert(document.querySelector('[data-role="atlas-sprite-selected"][data-id="1"]').checked === false, 'overlay click deselects frame');
  assert(confirmAtlasBtn().textContent.includes('1 个子图'), 'selection count updates');
  secondBox.click();
  assert(document.querySelector('[data-role="atlas-sprite-selected"][data-id="1"]').checked === true, 'overlay click reselects frame');

  confirmAtlasBtn().click();
  await waitFor(() => {
    const text = root.readFile('AssetLibrary.json');
    return text && JSON.parse(text).assets.some(a => a.name === 'Atlas/ui_atlas.png');
  }, 'atlas entries saved to AssetLibrary.json');
  assert(root.hasFile('Asset/Atlas/ui_atlas.png'), 'atlas image copied into Asset/Atlas');
  const savedAtlasAssets = JSON.parse(root.readFile('AssetLibrary.json')).assets;
  const atlasPage = savedAtlasAssets.find(a => a.name === 'Atlas/ui_atlas.png');
  assert(atlasPage && atlasPage.assetId === 3 && !('atlasAssetId' in atlasPage), 'atlas page entry is normal asset id 3');
  const spriteA = savedAtlasAssets.find(a => a.name === 'btn_ok.png');
  assert(spriteA && spriteA.assetId === 4 && spriteA.atlasAssetId === 3 &&
    spriteA.atlasX === 0 && spriteA.atlasY === 0 && spriteA.atlasW === 32 && spriteA.atlasH === 16, 'sprite A fields saved');
  const spriteB = savedAtlasAssets.find(a => a.name === 'btn_no.png');
  assert(spriteB && spriteB.assetId === 5 && spriteB.atlasAssetId === 3 &&
    spriteB.atlasX === 32 && spriteB.atlasY === 0 && spriteB.atlasW === 32 && spriteB.atlasH === 16, 'sprite B fields saved');

  const atlasPageRow = document.querySelector('[data-asset-id="3"]');
  assert(atlasPageRow && atlasPageRow.classList.contains('is-atlas-page'), 'atlas page row styled');
  assert(atlasPageRow.querySelector('.asset-atlas-tag').textContent.includes('2'), 'atlas page shows child count');
  const spriteRow = document.querySelector('[data-asset-id="4"]');
  assert(spriteRow && spriteRow.classList.contains('is-atlas-sprite'), 'sprite row styled');
  assert(spriteRow.textContent.includes('btn_ok.png') && spriteRow.textContent.includes('32×16'), 'sprite row shows frame rect');

  // 8.4 sprite preview shows crop and atlas rect
  spriteRow.querySelector('[data-action="view-asset"]').click();
  await waitFor(() => {
    const panel = document.querySelector('[data-asset-preview]');
    return panel && panel.querySelector('.asset-sprite-crop');
  }, 'sprite preview rendered');
  const spritePreview = document.querySelector('[data-asset-preview]');
  assert(spritePreview.textContent.includes('图集子图'), 'sprite preview tag');
  assert(spritePreview.textContent.includes('矩形：(0, 0) 32×16'), 'sprite preview rect info');
  assert(spritePreview.querySelector('.asset-sprite-crop'), 'sprite crop box exists');
  document.querySelector('[data-action="close-asset-preview"]').click();
  assert(!document.querySelector('[data-asset-preview]').textContent.includes('图集子图'), 'sprite preview closed');

  // 8.5 generate asset cpp into bound output directory (now includes atlas entries)
  document.getElementById('generateBtn').click();
  await waitFor(() => outputDirs.asset.hasFile('InkingAssetLibrary.cpp'), 'generated InkingAssetLibrary.cpp');
  const generatedCpp = outputDirs.asset.readFile('InkingAssetLibrary.cpp');
  assert(generatedCpp.includes('RegisterAsset'), 'generated cpp content');
  assert(generatedCpp.includes('{3, "Atlas/ui_atlas.png", ""},'), 'generated cpp has atlas page entry');
  assert(generatedCpp.includes('{4, "btn_ok.png", "", 3, 0, 0, 32, 16},'), 'generated cpp has 8-field sprite entry');

  // 8.6 removing atlas page cascades to its sprites
  document.querySelector('[data-asset-id="3"] [data-action="remove-asset"]').click();
  await waitFor(() => document.querySelectorAll('[data-asset-row]').length === 2, 'atlas page and sprites removed from list');
  await waitFor(() => JSON.parse(root.readFile('AssetLibrary.json')).assets.length === 2, 'cascade removal saved');
  assert(root.hasFile('Asset/Atlas/ui_atlas.png'), 'atlas image file kept after removal');

  // 9. back to config
  document.querySelector('[data-tree-view="config"]').click();
  await waitFor(() => document.getElementById('previewPath').textContent === '../include/InkingConfig.h', 'back to config path');
  await waitFor(() => document.querySelector('#codePreview').textContent.includes('class InkingConfig'), 'config preview back');

  // 10. error project
  const badRoot = FakeDirHandle.fromTree({
    'config.json': '{ bad json',
    'InkingConfig.json': '{}',
    'AssetLibrary.json': root.readFile('AssetLibrary.json')
  }, 'BadCSS');
  window.showDirectoryPicker = async () => badRoot;
  document.getElementById('openProjectBtn').click();
  await waitFor(() => document.querySelector('.project-error-card'), 'error card');
  assert(document.querySelector('.project-error-card').textContent.includes('config.json'), 'error mentions file');
  assert(document.getElementById('generateBtn').disabled, 'generate disabled in error view');
  // overwrite defaults
  document.querySelector('[data-action="overwrite-default-config"]').click();
  await waitFor(() => document.getElementById('projectName').textContent === 'BadCSS' && document.querySelector('#codePreview').textContent.includes('class InkingConfig'), 'overwritten default project opened');
  assert(badRoot.hasFile('config.json') && JSON.parse(badRoot.readFile('config.json')).schema === 'cxxcss-project', 'default config written');
  assert(JSON.parse(badRoot.readFile('AssetLibrary.json')).assets.length === 2, 'default asset library written');
  assert(badRoot._dirs.has('Asset') && badRoot._dirs.has('Button'), 'default folders created');

  console.log('SMOKE OK');
  window.close();
})().catch(err => { console.error(err && err.stack || err); process.exit(1); });
