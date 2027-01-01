/*
 * Golden / ProtoWeb · app/asset-controller.js
 * 职责：资源库视图的 Controller：渲染挂载、视图校验刷新（assetState → AssetGen.build → 预览/按钮状态）、
 *       资源导入（复制文件到 Asset/ + 登记编号）、图集导入（TexturePacker JSON + 大图 → 图集页条目 + 子图条目）、
 *       备注编辑、移除登记（图集页级联移除子图）、查看/关闭预览。
 * 边界：不直接写 JSON（经 markDirty → session 自动保存）；不处理 InkingConfig 表单与全局动作。
 */
(function (root) {
  'use strict';

  var AssetGen = root.InkingAssetGenerator;
  var Atlas = root.InkingAtlasParser;
  var Project = root.CXXCSSProject;
  var FS = root.GoldenFS;
  var Util = root.GoldenUtil;
  var ConfigModel = root.GoldenConfigModel;
  var AssetModel = root.GoldenAssetModel;

  function create(app, render, assetPreview, uiPreview) {
    var pendingAssetImport = null;
    // 图集导入面板状态：选中的 JSON / 图片、解析结果、每个子图的名称与勾选
    var atlasImport = null;
    var atlasImportBusy = false;

    function refs() {
      return app.refs;
    }

    function getAssetEntryByKey(key) {
      return AssetModel.getAssetEntryByKey(app.assetState, key);
    }

    /* ---------- 图集导入状态 ---------- */

    function makeAtlasImportState() {
      return {
        projectRef: app.project,
        jsonFileName: '',
        jsonText: '',
        imageFile: null,
        imageFileName: '',
        imageUrl: '',
        imageDims: null,
        atlas: null,
        parseErrors: [],
        entries: [],
        subfolder: 'Atlas',
        remarks: ''
      };
    }

    function releaseAtlasImageUrl(state) {
      if (state && state.imageUrl) {
        try {
          URL.revokeObjectURL(state.imageUrl);
        } catch (err) {
          /* ignore */
        }
        state.imageUrl = '';
      }
    }

    function resetAtlasImport() {
      if (atlasImport) {
        releaseAtlasImageUrl(atlasImport);
        atlasImport = null;
      }
      atlasImportBusy = false;
    }

    function currentAtlasImport() {
      if (!atlasImport) {
        return null;
      }
      if (atlasImport.projectRef !== app.project) {
        releaseAtlasImageUrl(atlasImport);
        atlasImport = null;
      }
      return atlasImport;
    }

    // 子图名称唯一化：冲突时在扩展名前追加 _2、_3…
    function uniqueSpriteName(base, used) {
      if (!used.has(base)) {
        return base;
      }
      var match = /^(.*?)(\.[^.\/]+)?$/.exec(base);
      var stem = match && match[1] !== undefined ? match[1] : base;
      var ext = match && match[2] ? match[2] : '';
      var i = 2;
      while (used.has(stem + '_' + i + ext)) {
        i++;
      }
      return stem + '_' + i + ext;
    }

    async function probeImageFileDims(file) {
      try {
        if (file && typeof file.slice === 'function') {
          var buffer = await file.slice(0, 24).arrayBuffer();
          var size = Atlas.probeImageSize(new Uint8Array(buffer));
          if (size) {
            return size;
          }
        }
      } catch (err) {
        /* ignore */
      }
      return null;
    }

    function reparseAtlasImport(state) {
      if (!state.jsonText) {
        state.atlas = null;
        state.parseErrors = [];
        state.entries = [];
        return;
      }
      var options = {};
      if (state.imageDims) {
        options.imageWidth = state.imageDims.width;
        options.imageHeight = state.imageDims.height;
      }
      var result = Atlas.parseTexturePacker(state.jsonText, options);
      state.parseErrors = result.errors;
      state.atlas = result.ok ? result.atlas : null;
      if (!state.atlas) {
        state.entries = [];
        return;
      }
      var previous = state.entries || [];
      var sameLayout = previous.length === state.atlas.frames.length &&
        previous.every(function (entry, index) {
          var frame = state.atlas.frames[index];
          return frame && entry.frameName === frame.name &&
            entry.x === frame.x && entry.y === frame.y &&
            entry.w === frame.w && entry.h === frame.h;
        });
      if (sameLayout) {
        state.entries = previous;
        return;
      }
      var used = new Set();
      (app.assetState && app.assetState.assets ? app.assetState.assets : []).forEach(function (entry) {
        used.add(Project.normalizeAssetName(entry.name));
      });
      state.entries = state.atlas.frames.map(function (frame) {
        var name = uniqueSpriteName(frame.name, used);
        used.add(name);
        return {
          frameName: frame.name,
          name: name,
          selected: true,
          x: frame.x,
          y: frame.y,
          w: frame.w,
          h: frame.h
        };
      });
    }

    function atlasImportNameParts(state) {
      var rawSubfolder = String(state.subfolder || '').trim();
      var subfolder = rawSubfolder ? Project.normalizeAssetName(rawSubfolder) : '';
      var imageName = state.imageFile
        ? state.imageFile.name
        : (state.imageFileName || '');
      var atlasName = subfolder ? subfolder + '/' + imageName : imageName;
      return { subfolder: subfolder, imageName: imageName, atlasName: atlasName };
    }

    function validateAtlasImport(state) {
      var errorsByIndex = new Map();
      var globalErrors = [];
      var selectedCount = 0;
      if (!state || !state.atlas) {
        return { errorsByIndex: errorsByIndex, globalErrors: globalErrors, selectedCount: 0, canImport: false };
      }
      if (!app.project || app.project.error) {
        return { errorsByIndex: errorsByIndex, globalErrors: ['请先打开有效项目'], selectedCount: 0, canImport: false };
      }
      if (!app.project.writable) {
        globalErrors.push('只读模式无法导入图集（需要写入 Asset 文件夹）');
      }
      var parts = atlasImportNameParts(state);
      if (parts.subfolder !== '') {
        var folderError = Project.assetPathError(parts.subfolder);
        if (folderError) {
          globalErrors.push('图集子文件夹不合法：' + folderError);
        }
      }
      if (/[\u0000-\u001f\u007f]/.test(state.remarks || '')) {
        globalErrors.push('备注不能包含控制字符或换行');
      }
      if (!parts.imageName) {
        globalErrors.push('还没有选择图集图片');
      } else {
        var atlasNameError = Project.assetPathError(parts.atlasName);
        if (atlasNameError) {
          globalErrors.push('图集图片名称不合法：' + atlasNameError);
        }
      }
      var usedNames = new Set();
      var assets = app.assetState && app.assetState.assets ? app.assetState.assets : [];
      var maxId = 0;
      assets.forEach(function (entry) {
        usedNames.add(Project.normalizeAssetName(entry.name));
        if (typeof entry.assetId === 'number' && entry.assetId > maxId) {
          maxId = entry.assetId;
        }
      });
      if (parts.imageName) {
        var normalizedAtlasName = Project.normalizeAssetName(parts.atlasName);
        if (usedNames.has(normalizedAtlasName)) {
          globalErrors.push('图集资源名称已存在：' + parts.atlasName + '（请换子文件夹或重命名图片文件）');
        } else if (!Project.assetPathError(parts.atlasName)) {
          usedNames.add(normalizedAtlasName);
        }
      }
      if (state.entries.length === 0) {
        globalErrors.push('没有可导入的子图');
      }
      state.entries.forEach(function (entry, index) {
        if (!entry.selected) {
          return;
        }
        selectedCount++;
        var trimmed = String(entry.name || '').trim();
        var nameError = Project.assetPathError(trimmed);
        if (nameError) {
          errorsByIndex.set(index, '子图名称' + nameError);
          return;
        }
        var normalized = Project.normalizeAssetName(trimmed);
        if (usedNames.has(normalized)) {
          errorsByIndex.set(index, '子图名称与已有资源或其他子图重复：' + normalized);
          return;
        }
        usedNames.add(normalized);
      });
      if (selectedCount === 0) {
        globalErrors.push('至少选择一个要导入的子图');
      } else if (!globalErrors.length && errorsByIndex.size === 0) {
        if (maxId + 1 + selectedCount > Project.MAX_ASSET_ID) {
          globalErrors.push('资源编号空间不足，无法为图集与子图分配新编号');
        }
      }
      var canImport = globalErrors.length === 0 && errorsByIndex.size === 0 &&
        selectedCount > 0 && !atlasImportBusy;
      return {
        errorsByIndex: errorsByIndex,
        globalErrors: globalErrors,
        selectedCount: selectedCount,
        canImport: canImport
      };
    }

    function syncAtlasImportUI() {
      var state = currentAtlasImport();
      if (!state || !state.atlas) {
        return;
      }
      var editorRoot = refs().editorRoot;
      var section = editorRoot.querySelector('[data-atlas-import]');
      if (!section) {
        return;
      }
      var validation = validateAtlasImport(state);

      state.entries.forEach(function (entry, index) {
        var row = section.querySelector('[data-atlas-frame-row="' + index + '"]');
        if (row) {
          row.classList.toggle('is-unselected', !entry.selected);
        }
        var box = section.querySelector('.atlas-frame-box[data-id="' + index + '"]');
        if (box) {
          box.classList.toggle('is-selected', !!entry.selected);
          box.setAttribute('aria-pressed', entry.selected ? 'true' : 'false');
        }
        var checkbox = section.querySelector('[data-role="atlas-sprite-selected"][data-id="' + index + '"]');
        if (checkbox) {
          checkbox.checked = !!entry.selected;
        }
        var nameInput = section.querySelector('[data-role="atlas-sprite-name"][data-id="' + index + '"]');
        var errorEl = section.querySelector('[data-atlas-error-for="' + index + '"]');
        var message = validation.errorsByIndex.get(index) || '';
        if (nameInput) {
          nameInput.classList.toggle('is-invalid', !!message);
        }
        if (errorEl) {
          errorEl.textContent = message;
        }
      });

      var summary = section.querySelector('[data-atlas-summary]');
      if (summary) {
        if (validation.globalErrors.length > 0) {
          summary.textContent = validation.globalErrors[0];
          summary.classList.add('is-error');
        } else if (validation.errorsByIndex.size > 0) {
          summary.textContent = '有 ' + validation.errorsByIndex.size + ' 个子图名称需要修正';
          summary.classList.add('is-error');
        } else {
          var parts = atlasImportNameParts(state);
          summary.textContent = '准备导入 1 个图集页（' + parts.atlasName + '）+ ' +
            validation.selectedCount + ' 个子图';
          summary.classList.remove('is-error');
        }
      }
      var confirmBtn = section.querySelector('[data-action="confirm-atlas-import"]');
      if (confirmBtn) {
        confirmBtn.disabled = !validation.canImport;
        confirmBtn.textContent = validation.selectedCount > 0
          ? '导入 ' + validation.selectedCount + ' 个子图'
          : '导入已选子图';
      }
    }

    /* ---------- 渲染与校验刷新 ---------- */

    function renderEditor() {
      var r = refs();
      var scrollTop = r.editorPane.scrollTop;
      var atlasState = currentAtlasImport();
      r.editorRoot.innerHTML = render.renderAssetEditor(
        app.state, app.assetState, assetPreview.current(), atlasState
      );
      r.editorPane.scrollTop = scrollTop;
      assetPreview.syncPanel();
      app.syncProjectChrome();
      app.syncOutputPathDisplays();
      app.refreshDerived();
    }

    function refresh() {
      if (!app.state || !app.project || app.project.error) {
        return;
      }
      if (!app.assetState) {
        app.assetState = AssetModel.makeDefaultAssetState();
      }
      var result = AssetGen.build(AssetModel.buildAssetView(app.assetState));
      var errors = [];
      if (!result.ok) {
        result.errors.forEach(function (err) {
          errors.push({
            domPath: AssetModel.mapAssetErrorPath(app.assetState, err.path),
            message: err.message
          });
        });
      }
      var sourceDirError = ConfigModel.generateSourceDirectoryError(app.state);
      if (sourceDirError) {
        errors.push({ domPath: 'generate.sourceDirectory', message: sourceDirError });
      }
      app.draftErrors.forEach(function (message, domPath) {
        if (!errors.some(function (e) { return e.domPath === domPath; })) {
          errors.push({ domPath: domPath, message: message });
        }
      });

      if (result.ok && errors.length === 0) {
        app.lastValidCode = result.code;
      }

      app.currentErrors = errors;
      app.hasBlockingErrors = errors.length > 0;

      var fieldErrors = new Map();
      errors.forEach(function (err) {
        if (err.domPath && !fieldErrors.has(err.domPath)) {
          fieldErrors.set(err.domPath, err.message);
        }
      });

      uiPreview.applyFieldErrors(fieldErrors);
      uiPreview.renderErrorBanner(errors);
      uiPreview.renderPreview(errors.length === 0);
      app.syncActionState(errors.length === 0);
      // applyFieldErrors 会清空所有 .field-error / .is-invalid，这里把图集面板的名称校验重新画回去
      if (currentAtlasImport()) {
        syncAtlasImportUI();
      }

      if (app.project.writable && app.project.dirty && !app.hasBlockingErrors && !app.project.saving) {
        app.session.scheduleAutoSave();
      }
    }

    /* ---------- 图集导入文件/动作 ---------- */

    async function handleAtlasJsonFile(file) {
      if (!file || !app.project || app.project.error) {
        return;
      }
      if (!atlasImport) {
        atlasImport = makeAtlasImportState();
      }
      var state = currentAtlasImport();
      state.jsonFileName = file.name || 'atlas.json';
      state.jsonText = '';
      state.parseErrors = [];
      state.entries = [];
      state.atlas = null;
      try {
        state.jsonText = await file.text();
      } catch (err) {
        state.parseErrors = [{
          path: 'JSON',
          message: '读取图集 JSON 失败：' + (err && err.message ? err.message : err)
        }];
        app.renderEditor();
        return;
      }
      reparseAtlasImport(state);
      app.renderEditor();
      if (state.atlas) {
        app.toast('已读取图集 JSON：' + state.entries.length + ' 个子图');
      } else if (state.parseErrors.length > 0) {
        app.toast(state.parseErrors[0].message);
      }
      if (refs().atlasJsonInput) {
        refs().atlasJsonInput.value = '';
      }
    }

    async function handleAtlasImageFile(file) {
      if (!file || !app.project || app.project.error) {
        return;
      }
      if (!atlasImport) {
        atlasImport = makeAtlasImportState();
      }
      var state = currentAtlasImport();
      releaseAtlasImageUrl(state);
      state.imageFile = file;
      state.imageFileName = file.name || 'atlas.png';
      try {
        state.imageUrl = URL.createObjectURL(file);
      } catch (err) {
        state.imageUrl = '';
      }
      state.imageDims = await probeImageFileDims(file);
      reparseAtlasImport(state);
      app.renderEditor();
      if (state.atlas) {
        app.toast('已读取图集图片：' + state.atlas.width + '×' + state.atlas.height);
      } else if (state.parseErrors.length > 0) {
        app.toast(state.parseErrors[0].message);
      }
      if (refs().atlasImageInput) {
        refs().atlasImageInput.value = '';
      }
    }

    function pickAtlasFile(input) {
      if (!app.project || app.project.error) {
        return;
      }
      if (!app.project.writable) {
        app.toast('只读模式无法导入图集');
        return;
      }
      if (!input) {
        return;
      }
      input.value = '';
      input.click();
    }

    async function confirmAtlasImport() {
      var state = currentAtlasImport();
      if (!state || atlasImportBusy) {
        return;
      }
      if (!app.project || !app.project.writable || !app.project.handle) {
        app.toast('当前无法写入 Asset 文件夹');
        return;
      }
      var validation = validateAtlasImport(state);
      if (!validation.canImport) {
        var firstError = validation.globalErrors[0] ||
          (validation.errorsByIndex.size > 0 ? Array.from(validation.errorsByIndex.values())[0] : '请先修正图集导入错误');
        app.toast(firstError);
        syncAtlasImportUI();
        return;
      }
      atlasImportBusy = true;
      syncAtlasImportUI();
      var parts = atlasImportNameParts(state);
      var imageFile = state.imageFile;
      var remarks = state.remarks || '';
      var selectedEntries = [];
      state.entries.forEach(function (entry) {
        if (!entry.selected) {
          return;
        }
        selectedEntries.push({
          name: Project.normalizeAssetName(String(entry.name).trim()),
          x: entry.x,
          y: entry.y,
          w: entry.w,
          h: entry.h
        });
      });
      var atlasAssetId = nextAssetId();
      try {
        var assetRoot = await FS.ensureDirectoryPath(
          app.project.handle,
          [Project.DEFAULT_ASSET_FOLDER].concat(parts.subfolder ? parts.subfolder.split('/') : [])
        );
        await FS.writeFileToHandle(assetRoot, parts.imageName, imageFile);
      } catch (err) {
        atlasImportBusy = false;
        app.toast('写入图集图片失败：' + (err && err.message ? err.message : err));
        syncAtlasImportUI();
        return;
      }

      var assets = app.assetState.assets;
      assets.push({
        key: Util.uid('as'),
        assetId: atlasAssetId,
        name: parts.atlasName,
        remarks: remarks,
        atlasAssetId: 0,
        atlasX: 0,
        atlasY: 0,
        atlasW: 0,
        atlasH: 0
      });
      var nextSpriteId = atlasAssetId;
      selectedEntries.forEach(function (item) {
        nextSpriteId += 1;
        assets.push({
          key: Util.uid('as'),
          assetId: nextSpriteId,
          name: item.name,
          remarks: remarks,
          atlasAssetId: atlasAssetId,
          atlasX: item.x,
          atlasY: item.y,
          atlasW: item.w,
          atlasH: item.h
        });
      });

      atlasImportBusy = false;
      resetAtlasImport();
      app.markDirty('assets');
      app.shell.renderProjectTree();
      app.renderEditor();
      app.toast('已导入图集「' + parts.atlasName + '」：1 个图集页 + ' + selectedEntries.length + ' 个子图');
    }

    function selectAllAtlasFrames(selected) {
      var state = currentAtlasImport();
      if (!state || !state.atlas) {
        return;
      }
      state.entries.forEach(function (entry) {
        entry.selected = selected;
      });
      syncAtlasImportUI();
    }

    /* ---------- 资源导入 / 备注 / 移除 ---------- */

    function nextAssetId() {
      var max = 0;
      if (app.assetState) {
        app.assetState.assets.forEach(function (entry) {
          if (entry.assetId > max) {
            max = entry.assetId;
          }
        });
      }
      return max + 1;
    }

    function hasAssetName(name) {
      if (!app.assetState) {
        return false;
      }
      var normalized = Project.normalizeAssetName(name);
      return app.assetState.assets.some(function (entry) {
        return Project.normalizeAssetName(entry.name) === normalized;
      });
    }

    function updateAssetRemarks(el) {
      var entry = getAssetEntryByKey(el.dataset.id);
      if (!entry) {
        return;
      }
      if (Project.isDefaultAssetEntry(entry)) {
        el.value = entry.remarks;
        app.toast('默认资源不可改动');
        return;
      }
      if (entry.remarks === el.value) {
        return;
      }
      entry.remarks = el.value;
      app.markDirty('assets');
      app.refreshDerived();
    }

    function startAssetImport() {
      if (!app.project || app.project.error) {
        return;
      }
      if (!app.project.writable || app.project.kind !== 'fs') {
        app.toast('只读模式无法导入资源');
        return;
      }
      var assetImportInput = refs().assetImportInput;
      if (!assetImportInput) {
        return;
      }
      var subfolderInput = refs().editorRoot.querySelector('[data-role="asset-import-subfolder"]');
      var remarksInput = refs().editorRoot.querySelector('[data-role="asset-import-remarks"]');
      var subfolder = subfolderInput ? subfolderInput.value.trim() : '';
      var remarks = remarksInput ? remarksInput.value : '';
      if (subfolder !== '') {
        var folderError = Project.assetPathError(subfolder);
        if (folderError) {
          app.toast('子文件夹不合法：' + folderError);
          if (subfolderInput) {
            subfolderInput.focus();
          }
          return;
        }
      }
      if (/[\u0000-\u001f\u007f]/.test(remarks)) {
        app.toast('备注不能包含控制字符或换行');
        if (remarksInput) {
          remarksInput.focus();
        }
        return;
      }
      pendingAssetImport = { subfolder: subfolder, remarks: remarks };
      assetImportInput.value = '';
      assetImportInput.click();
    }

    async function handleAssetImportFiles(fileList) {
      var pending = pendingAssetImport || { subfolder: '', remarks: '' };
      pendingAssetImport = null;
      if (!fileList || fileList.length === 0) {
        return;
      }
      if (!app.project || !app.project.handle || !app.project.writable) {
        app.toast('当前无法写入 Asset 文件夹');
        return;
      }
      if (!app.assetState) {
        app.assetState = AssetModel.makeDefaultAssetState();
      }

      var subfolder = pending.subfolder
        ? Project.normalizeAssetName(pending.subfolder).replace(/^\/+|\/+$/g, '')
        : '';
      var files = Array.prototype.slice.call(fileList);
      var imported = 0;
      var skipped = [];
      var failed = [];

      for (var i = 0; i < files.length; i++) {
        var file = files[i];
        var name = subfolder ? subfolder + '/' + file.name : file.name;
        var nameError = Project.assetPathError(name);
        if (nameError) {
          failed.push(file.name + '（' + nameError + '）');
          continue;
        }
        if (hasAssetName(name)) {
          skipped.push(name + '（同名已登记）');
          continue;
        }
        var id = nextAssetId();
        if (id > Project.MAX_ASSET_ID) {
          failed.push(file.name + '（编号已用尽）');
          continue;
        }
        try {
          var assetRoot = await FS.ensureDirectoryPath(
            app.project.handle,
            [Project.DEFAULT_ASSET_FOLDER].concat(subfolder ? subfolder.split('/') : [])
          );
          await FS.writeFileToHandle(assetRoot, file.name, file);
        } catch (err) {
          failed.push(file.name + '（写入失败：' + (err && err.message ? err.message : err) + '）');
          continue;
        }
        app.assetState.assets.push({
          key: Util.uid('as'),
          assetId: id,
          name: name,
          remarks: pending.remarks,
          atlasAssetId: 0,
          atlasX: 0,
          atlasY: 0,
          atlasW: 0,
          atlasH: 0
        });
        imported++;
      }

      if (imported > 0) {
        app.markDirty('assets');
        app.shell.renderProjectTree();
        app.renderEditor();
      }
      var parts = [];
      if (imported > 0) {
        parts.push('已导入 ' + imported + ' 个资源');
      }
      if (skipped.length > 0) {
        parts.push('跳过 ' + skipped.length + ' 个：' + skipped.join('、'));
      }
      if (failed.length > 0) {
        parts.push('失败 ' + failed.length + ' 个：' + failed.join('、'));
      }
      app.toast(parts.length > 0 ? parts.join('；') : '没有导入任何资源');
    }

    function removeAssetEntry(key) {
      var entry = getAssetEntryByKey(key);
      if (!entry) {
        return;
      }
      if (Project.isDefaultAssetEntry(entry)) {
        app.toast('默认资源不可移除');
        return;
      }
      var children = AssetModel.getAtlasChildren(app.assetState, entry.assetId);
      var message = children.length > 0
        ? '从资源库移除图集「' + entry.name + '」？\n其下 ' + children.length +
          ' 个子图条目会一并移除登记（不会删除 Asset/ 里的文件）。'
        : '从资源库移除「' + entry.name + '」？\n只会从 AssetLibrary.json 移除登记，不会删除 Asset/ 里的文件。';
      if (!window.confirm(message)) {
        return;
      }
      var removeKeys = new Set([key]);
      children.forEach(function (child) {
        removeKeys.add(child.key);
      });
      app.assetState.assets = app.assetState.assets.filter(function (item) {
        return !removeKeys.has(item.key);
      });
      if (assetPreview.current() && removeKeys.has(assetPreview.current().key)) {
        assetPreview.reset();
      }
      app.markDirty('assets');
      app.shell.renderProjectTree();
      app.renderEditor();
    }

    function handleInput(el) {
      var role = el.dataset && el.dataset.role;
      if (!role) {
        return false;
      }
      if (role === 'asset-remarks') {
        updateAssetRemarks(el);
        return true;
      }
      var state = currentAtlasImport();
      if (!state) {
        return false;
      }
      if (role === 'atlas-sprite-name') {
        var entry = state.entries[parseInt(el.dataset.id, 10)];
        if (entry) {
          entry.name = el.value;
          syncAtlasImportUI();
        }
        return true;
      }
      if (role === 'atlas-import-subfolder') {
        state.subfolder = el.value;
        syncAtlasImportUI();
        return true;
      }
      if (role === 'atlas-import-remarks') {
        state.remarks = el.value;
        syncAtlasImportUI();
        return true;
      }
      return false;
    }

    function handleChange(el) {
      var role = el.dataset && el.dataset.role;
      if (role !== 'atlas-sprite-selected') {
        return false;
      }
      var state = currentAtlasImport();
      var entry = state && state.entries[parseInt(el.dataset.id, 10)];
      if (entry) {
        entry.selected = !!el.checked;
        syncAtlasImportUI();
      }
      return true;
    }

    function handleAction(action, button) {
      if (action === 'import-asset') {
        startAssetImport();
        return true;
      }
      if (action === 'remove-asset') {
        removeAssetEntry(button.dataset.id || '');
        return true;
      }
      if (action === 'view-asset') {
        assetPreview.viewEntry(button.dataset.id || '');
        return true;
      }
      if (action === 'close-asset-preview') {
        assetPreview.close();
        return true;
      }
      if (action === 'pick-atlas-json') {
        pickAtlasFile(refs().atlasJsonInput);
        return true;
      }
      if (action === 'pick-atlas-image') {
        pickAtlasFile(refs().atlasImageInput);
        return true;
      }
      if (action === 'toggle-atlas-frame') {
        var state = currentAtlasImport();
        var index = parseInt(button.dataset.id, 10);
        var entry = state && state.entries[index];
        if (entry) {
          entry.selected = !entry.selected;
          syncAtlasImportUI();
        }
        return true;
      }
      if (action === 'atlas-select-all') {
        selectAllAtlasFrames(true);
        return true;
      }
      if (action === 'atlas-select-none') {
        selectAllAtlasFrames(false);
        return true;
      }
      if (action === 'cancel-atlas-import') {
        resetAtlasImport();
        app.renderEditor();
        return true;
      }
      if (action === 'confirm-atlas-import') {
        confirmAtlasImport();
        return true;
      }
      return false;
    }

    return {
      renderEditor: renderEditor,
      refresh: refresh,
      handleInput: handleInput,
      handleChange: handleChange,
      handleAction: handleAction,
      handleAssetImportFiles: handleAssetImportFiles,
      handleAtlasJsonFile: handleAtlasJsonFile,
      handleAtlasImageFile: handleAtlasImageFile,
      startAssetImport: startAssetImport,
      removeAssetEntry: removeAssetEntry,
      resetAtlasImport: resetAtlasImport
    };
  }

  root.GoldenAssetView = { create: create };
})(window);
