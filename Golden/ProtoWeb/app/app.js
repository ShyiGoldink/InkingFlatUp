/*
 * Golden / ProtoWeb · app/app.js
 * 职责：应用组装根与编排层：创建各模块、持有跨视图共享状态（state/assetState/project/viewMode/校验结果）、
 *       视图切换、生成项登记（TARGETS）、动作按钮状态、保存/生成/导出动作、输出目录绑定、DOM 事件绑定与启动。
 * 边界：不实现表单卡片（config 与 asset 的 render/controller）、不实现文件读写细节（fs/session）、不实现预览高亮（preview）。
 * 依赖顺序：core/* → app/util.js → app/dom.js → app/fs.js → app/config-model.js → app/asset-model.js
 *          → app/preview.js → app/config-render.js → app/asset-render.js → app/asset-preview.js
 *          → app/config-controller.js → app/asset-controller.js → app/shell.js → app/session.js → app/app.js
 */
(function (root) {
  'use strict';

  var Gen = root.InkingConfigGenerator;
  var AssetGen = root.InkingAssetGenerator;
  var Project = root.CXXCSSProject;
  var FS = root.GoldenFS;
  var Dom = root.GoldenDom;
  var Preview = root.GoldenPreview;
  var ConfigModel = root.GoldenConfigModel;
  var AssetModel = root.GoldenAssetModel;
  var AssetPreview = root.GoldenAssetPreview;
  var ConfigView = root.GoldenConfigView;
  var AssetView = root.GoldenAssetView;
  var Shell = root.GoldenShell;
  var Session = root.GoldenSession;

  // 生成项登记：InkingConfig.h 与 InkingAssetLibrary.cpp
  var TARGETS = [
    {
      id: 'inking-config',
      fileName: 'InkingConfig.h',
      summary: '主题配色 · 窗口选项 · 设计尺寸'
    },
    {
      id: 'asset-library',
      fileName: 'InkingAssetLibrary.cpp',
      summary: '资源编号 · 资源名称 · 资源备注'
    }
  ];

  var refs = Dom.getRefs(document);
  var app = {
    refs: refs,
    toast: Dom.createToast(refs.toastEl),
    // 当前项目的 InkingConfig UI 状态；无项目/配置错误时为 null
    state: null,
    // 资源库 UI 状态：{ assets: [{ key, assetId, name, remarks }] }
    assetState: null,
    // 当前项目会话；无项目时为 null
    project: null,
    // 当前编辑视图：'config' 编辑 InkingConfig.json；'asset' 编辑 AssetLibrary.json
    viewMode: 'config',
    // 配置视图输入草稿错误（path -> message），跨视图共享但不互相覆盖
    draftErrors: new Map(),
    lastValidCode: '',
    currentErrors: [],
    hasBlockingErrors: true
  };

  app.preview = Preview.create(app);
  app.assetPreview = AssetPreview.create(app);
  app.shell = Shell.create(app);
  var configRender = root.GoldenConfigRender.create(app);
  var assetRender = root.GoldenAssetRender.create(app);
  app.configView = ConfigView.create(app, configRender, app.preview);
  app.assetView = AssetView.create(app, assetRender, app.assetPreview, app.preview);
  app.session = Session.create(app);

  app.syncProjectChrome = function () {
    app.shell.syncProjectChrome();
  };
  app.syncOutputPathDisplays = function () {
    app.shell.syncOutputPathDisplays();
  };
  app.syncOutputBindingUI = function () {
    app.shell.syncOutputBindingUI();
  };
  app.renderProjectTree = function () {
    app.shell.renderProjectTree();
  };

  function getActiveTarget() {
    return app.viewMode === 'asset' ? TARGETS[1] : TARGETS[0];
  }
  app.getActiveTarget = getActiveTarget;

  function markDirty(kind) {
    if (!app.project || app.project.error) {
      return;
    }
    if (kind === 'config' || kind === 'both') {
      app.project.configDirty = true;
    }
    if (kind === 'target' || kind === 'both') {
      app.project.targetDirty = true;
    }
    if (kind === 'assets' || kind === 'both') {
      app.project.assetsDirty = true;
    }
    app.project.dirty = app.project.configDirty || app.project.targetDirty || app.project.assetsDirty;
    app.project.lastError = null;
    app.session.scheduleAutoSave();
    app.shell.updateProjectStatus();
  }
  app.markDirty = markDirty;

  // InkingConfig 表单修改走这里；项目配置（生成目录）走 markDirty('config')
  app.saveState = function () {
    markDirty('target');
  };

  app.renderEditor = function () {
    if (app.viewMode === 'asset') {
      app.assetView.renderEditor();
    } else {
      app.configView.renderEditor();
    }
  };

  app.refreshDerived = function () {
    if (!app.state || !app.project || app.project.error) {
      return;
    }
    if (app.viewMode === 'asset') {
      app.assetView.refresh();
      return;
    }
    app.configView.refresh();
  };

  // 另一个视图是否存在阻塞错误：保存前必须两边都有效，避免把一个视图的错误配置写出去
  app.otherViewBlockingError = function () {
    if (!app.project || app.project.error) {
      return false;
    }
    var dirError = ConfigModel.generateDirectoryError(app.state);
    var sourceDirError = ConfigModel.generateSourceDirectoryError(app.state);
    if (app.viewMode === 'asset') {
      if (!app.state) {
        return false;
      }
      return !Gen.build(ConfigModel.toSpec(app.state)).ok || !!dirError || !!sourceDirError;
    }
    var assetResult = AssetGen.build(AssetModel.buildAssetView(app.assetState));
    return !assetResult.ok || !!sourceDirError || !!dirError;
  };

  function syncActionState(isValid) {
    var target = getActiveTarget();
    var loaded = !!app.project && !app.project.error;
    var valid = loaded && !!isValid;
    var project = app.project;

    refs.openProjectBtn.disabled = false;
    refs.sidebarOpenBtn.disabled = false;
    refs.downloadBtn.disabled = !valid;
    refs.copyBtn.disabled = !valid;
    refs.generateBtn.disabled = !valid;
    if (refs.generateLabelEl) {
      refs.generateLabelEl.textContent = '生成 ' + target.fileName;
    }

    if (!project) {
      refs.saveConfigBtn.disabled = true;
      refs.saveConfigLabelEl.textContent = '保存配置';
      refs.saveConfigBtn.title = '先打开 CXXCSS 文件夹';
    } else if (project.error) {
      refs.saveConfigBtn.disabled = true;
      refs.saveConfigLabelEl.textContent = project.writable ? '保存配置' : '导出配置';
      refs.saveConfigBtn.title = 'config.json 读取失败，修正后重新读取';
    } else if (!project.writable) {
      refs.saveConfigLabelEl.textContent = '导出配置';
      refs.saveConfigBtn.disabled = !valid;
      refs.saveConfigBtn.title = valid
        ? '下载当前 config.json（只读模式无法写回文件夹）'
        : '请先修正配置错误';
    } else {
      refs.saveConfigLabelEl.textContent = project.saving ? '保存中…' : '保存配置';
      refs.saveConfigBtn.disabled = !valid || project.saving;
      refs.saveConfigBtn.title = valid
        ? '保存 config.json 与 InkingConfig.json（Ctrl/⌘ + S）'
        : '请先修正配置错误';
    }

    if (!valid) {
      refs.generateBtn.title = '请先打开 CXXCSS 项目并修正配置错误';
    } else if (project.writable && typeof window.showDirectoryPicker === 'function') {
      refs.generateBtn.title = '生成并写入 ' + app.shell.outputDisplayPath();
    } else {
      refs.generateBtn.title = '生成 ' + target.fileName + ' 并下载';
    }
    refs.downloadBtn.title = valid ? '仅下载 ' + target.fileName + '（不写回项目）' : '请先修正配置错误';
    refs.copyBtn.title = valid ? '复制生成的代码' : '请先修正配置错误';

    app.syncOutputPathDisplays();
    app.syncOutputBindingUI();
    app.shell.updateProjectStatus();
  }
  app.syncActionState = syncActionState;

  function setViewMode(mode) {
    if (!app.project || app.project.error) {
      return;
    }
    if (mode !== 'asset' && mode !== 'config') {
      return;
    }
    if (app.viewMode === mode) {
      return;
    }
    app.assetPreview.reset();
    app.viewMode = mode;
    app.draftErrors.clear();
    app.currentErrors = [];
    app.lastValidCode = '';
    app.hasBlockingErrors = true;
    app.shell.renderProjectTree();
    app.renderEditor();
  }

  async function bindOutputDirectory() {
    if (!app.project || !app.project.writable) {
      app.toast('只读载入无法绑定输出目录；生成时会下载文件');
      return false;
    }
    if (!FS.hasDirectoryPicker()) {
      app.toast('当前浏览器不支持写入目录，生成时会下载文件');
      return false;
    }
    if (app.hasBlockingErrors || app.otherViewBlockingError()) {
      app.toast('请先修正配置错误再绑定输出目录');
      return false;
    }
    var isAsset = app.viewMode === 'asset';
    var dirConfigKey = isAsset ? 'generate.sourceDirectory' : 'generate.directory';
    var dirValue = isAsset ? app.state.generateSourceDirectory : app.state.generateDirectory;
    try {
      var selected = await window.showDirectoryPicker({ id: 'cxxcss-output', mode: 'readwrite' });
      var expected = app.shell.expectedOutputFolderName();
      if (expected && selected.name !== expected) {
        if (!window.confirm('config.json 的 ' + dirConfigKey + ' 是「' + dirValue +
            '」（目录名「' + expected + '」），\n但你选择了「' + selected.name + '」。仍要绑定这个目录吗？')) {
          return false;
        }
      }
      if (isAsset) {
        app.project.assetOutputHandle = selected;
      } else {
        app.project.outputHandle = selected;
      }
      app.syncOutputBindingUI();
      app.shell.updateProjectStatus();
      app.toast('已绑定输出目录：' + selected.name);
      return true;
    } catch (err) {
      if (err && err.name === 'AbortError') {
        return false;
      }
      app.toast('绑定输出目录失败：' + (err && err.message ? err.message : err));
      return false;
    }
  }

  async function generateOutput() {
    if (!app.project || app.project.error) {
      app.toast('请先打开有效的 CXXCSS 项目');
      return;
    }
    if (app.hasBlockingErrors || app.otherViewBlockingError()) {
      app.toast('请先修正配置错误');
      return;
    }
    var target = getActiveTarget();
    if (!app.project.writable) {
      downloadCode();
      return;
    }
    if (!FS.hasDirectoryPicker()) {
      downloadCode();
      return;
    }
    if (!app.shell.currentOutputHandle()) {
      // 目录选择器必须在用户手势的同步调用链里打开，不能先 await 文件写入
      var bound = await bindOutputDirectory();
      if (!bound) {
        return;
      }
    }
    if (app.project.dirty || app.project.saving) {
      var saved = await app.session.saveConfigNow(false);
      if (!saved) {
        return;
      }
    }
    var handle = app.shell.currentOutputHandle();
    try {
      await FS.writeTextToHandle(handle, target.fileName, app.lastValidCode);
      app.toast('已生成 ' + app.shell.outputDisplayPath());
    } catch (err) {
      var message = err && err.message ? err.message : String(err);
      if (err && (err.name === 'NotAllowedError' || err.name === 'SecurityError' || err.name === 'NotFoundError')) {
        if (app.viewMode === 'asset') {
          app.project.assetOutputHandle = null;
        } else {
          app.project.outputHandle = null;
        }
        app.syncOutputBindingUI();
        app.shell.updateProjectStatus();
      }
      app.toast('写入 ' + target.fileName + ' 失败：' + message + '；可重新绑定目录或使用“下载”');
    }
  }

  function fallbackCopy(text) {
    var ok = Dom.fallbackCopyToClipboard(text);
    app.toast(ok ? '已复制代码' : '复制失败，请手动选中代码');
  }

  function copyCode() {
    if (!app.project || app.project.error || app.hasBlockingErrors || !app.lastValidCode) {
      app.toast('请先修正配置错误');
      return;
    }
    var text = app.lastValidCode;
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(text).then(function () {
        app.toast('已复制代码');
      }, function () {
        fallbackCopy(text);
      });
    } else {
      fallbackCopy(text);
    }
  }

  function downloadCode() {
    if (!app.project || app.project.error || app.hasBlockingErrors || !app.lastValidCode) {
      app.toast('请先修正配置错误');
      return;
    }
    var target = getActiveTarget();
    Dom.triggerDownload(app.lastValidCode, target.fileName, 'text/plain;charset=utf-8');
    app.toast('已下载 ' + target.fileName);
  }

  /* ---------- Editor event delegation ---------- */

  function onEditorInput(event) {
    var el = event.target;
    if (!el || !el.dataset) {
      return;
    }
    if (app.assetView.handleInput(el)) {
      return;
    }
    app.configView.handleInput(el);
  }

  function onEditorChange(event) {
    var el = event.target;
    if (!el || !el.dataset) {
      return;
    }
    if (app.assetView.handleChange(el)) {
      return;
    }
    app.configView.handleChange(el);
  }

  function onEditorFocusOut(event) {
    var el = event.target;
    if (!el || !el.dataset) {
      return;
    }
    app.configView.handleFocusOut(el);
  }

  function onEditorFocusIn(event) {
    var el = event.target;
    if (!el || !el.dataset) {
      return;
    }
    app.configView.handleFocusIn(el);
  }

  function onEditorClick(event) {
    var target = event.target;
    if (!target || !target.closest) {
      return;
    }
    var actionButton = target.closest('button[data-action]');
    if (actionButton) {
      var actionName = actionButton.dataset.action;
      if (actionName === 'open-project') {
        app.session.openProjectWithPicker();
        return;
      }
      if (actionName === 'open-project-fallback') {
        refs.fallbackInput.click();
        return;
      }
      if (actionName === 'reload-project') {
        app.session.reloadProjectFromDisk();
        return;
      }
      if (actionName === 'overwrite-default-config') {
        app.session.overwriteConfigWithDefault();
        return;
      }
      if (actionName === 'reset-default-config') {
        app.session.resetDefaultConfig();
        return;
      }
      if (actionName === 'bind-output') {
        bindOutputDirectory();
        return;
      }
      if (app.assetView.handleAction(actionName, actionButton)) {
        return;
      }
      app.configView.handleAction(actionName, actionButton.dataset.id || '', actionButton);
      return;
    }
    var themeRow = target.closest('[data-theme-row]');
    if (themeRow && !target.closest('input, button, select, label')) {
      app.configView.selectTheme(themeRow.dataset.themeRow);
    }
  }

  function bindEvents() {
    refs.editorRoot.addEventListener('input', onEditorInput);
    refs.editorRoot.addEventListener('change', onEditorChange);
    refs.editorRoot.addEventListener('focusout', onEditorFocusOut);
    refs.editorRoot.addEventListener('focusin', onEditorFocusIn);
    refs.editorRoot.addEventListener('click', onEditorClick);

    refs.projectTreeEl.addEventListener('click', function (event) {
      var item = event.target && event.target.closest ? event.target.closest('[data-tree-view]') : null;
      if (item) {
        setViewMode(item.dataset.treeView);
      }
    });
    refs.projectTreeEl.addEventListener('keydown', function (event) {
      if (event.key !== 'Enter' && event.key !== ' ') {
        return;
      }
      var item = event.target && event.target.closest ? event.target.closest('[data-tree-view]') : null;
      if (item) {
        event.preventDefault();
        setViewMode(item.dataset.treeView);
      }
    });

    if (refs.assetImportInput) {
      refs.assetImportInput.addEventListener('change', function (event) {
        app.assetView.handleAssetImportFiles(event.target.files);
      });
    }
    if (refs.atlasJsonInput) {
      refs.atlasJsonInput.addEventListener('change', function (event) {
        var files = event.target.files;
        app.assetView.handleAtlasJsonFile(files && files[0] ? files[0] : null);
      });
    }
    if (refs.atlasImageInput) {
      refs.atlasImageInput.addEventListener('change', function (event) {
        var files = event.target.files;
        app.assetView.handleAtlasImageFile(files && files[0] ? files[0] : null);
      });
    }

    refs.copyBtn.addEventListener('click', copyCode);
    refs.downloadBtn.addEventListener('click', downloadCode);
    refs.openProjectBtn.addEventListener('click', app.session.openProjectWithPicker);
    refs.sidebarOpenBtn.addEventListener('click', app.session.openProjectWithPicker);
    refs.saveConfigBtn.addEventListener('click', app.session.handleSaveClick);
    refs.generateBtn.addEventListener('click', generateOutput);
    refs.fallbackInput.addEventListener('change', function (event) {
      app.session.openProjectFromFallbackFiles(event.target.files);
    });

    document.addEventListener('keydown', function (event) {
      if ((event.ctrlKey || event.metaKey) && !event.shiftKey && !event.altKey &&
          event.key.toLowerCase() === 's') {
        event.preventDefault();
        app.session.handleSaveClick();
      }
    });

    window.addEventListener('beforeunload', function (event) {
      if (app.project && app.project.dirty) {
        event.preventDefault();
        event.returnValue = '';
      }
    });
  }

  function init() {
    bindEvents();
    app.shell.renderWelcomeView();
  }

  init();
})(window);
