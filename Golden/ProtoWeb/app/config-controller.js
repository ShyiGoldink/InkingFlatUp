/*
 * Golden / ProtoWeb · app/config-controller.js
 * 职责：InkingConfig 配置视图的 Controller：渲染挂载、视图校验刷新（state → Gen.build → 预览/按钮状态）、
 *       局部 DOM 同步、结构操作（增删/排序/预设）、字段输入/失焦/变更事件处理。
 * 边界：不直接读写文件；只通过 app 编排层（saveState/markDirty/refreshDerived/syncActionState 等）驱动保存与外壳同步；
 *       不处理资源库与全局动作。
 */
(function (root) {
  'use strict';

  var Gen = root.InkingConfigGenerator;
  var Project = root.CXXCSSProject;
  var ConfigModel = root.GoldenConfigModel;
  var Util = root.GoldenUtil;

  function create(app, render, preview) {
    var esc = Util.esc;
    var BACKGROUND_KEY = ConfigModel.BACKGROUND_KEY;

    function refs() {
      return app.refs;
    }

    function saveState() {
      app.saveState();
    }

    function renderEditor() {
      var r = refs();
      var scrollTop = r.editorPane.scrollTop;
      r.editorRoot.innerHTML = render.renderConfigEditor(app.state);
      r.editorPane.scrollTop = scrollTop;
      app.syncProjectChrome();
      app.syncOutputPathDisplays();
      app.refreshDerived();
    }

    function refresh() {
      if (!app.state || !app.project || app.project.error) {
        return;
      }
      var state = app.state;
      var result = Gen.build(ConfigModel.toSpec(state));
      var errors = [];

      if (!result.ok) {
        result.errors.forEach(function (err) {
          errors.push({ domPath: ConfigModel.mapErrorPath(state, err.path), message: err.message });
        });
      }
      var dirError = ConfigModel.generateDirectoryError(state);
      if (dirError) {
        errors.push({ domPath: 'generate.directory', message: dirError });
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

      preview.applyFieldErrors(fieldErrors);
      preview.renderErrorBanner(errors);
      preview.renderPreview(errors.length === 0);
      app.syncActionState(errors.length === 0);

      if (app.project.writable && app.project.dirty && !app.hasBlockingErrors && !app.project.saving) {
        app.session.scheduleAutoSave();
      }
    }

    function syncColorKeyLabels() {
      var state = app.state;
      refs().editorRoot.querySelectorAll('[data-color-label]').forEach(function (el) {
        var key = ConfigModel.getColorKeyById(state, el.dataset.colorLabel);
        if (key) {
          el.textContent = key.name.trim() ? key.name : '（未命名）';
        }
      });
    }

    function syncInitialThemeDisplay() {
      var state = app.state;
      var index = Math.max(0, state.themes.findIndex(function (t) {
        return t.id === state.initialThemeId;
      }));
      refs().editorRoot.querySelectorAll('[data-initial-index]').forEach(function (el) {
        el.textContent = String(index);
      });
    }

    function syncThemeLabels(themeId) {
      var state = app.state;
      var theme = ConfigModel.getThemeById(state, themeId);
      if (!theme) {
        return;
      }
      var label = theme.name.trim() ? theme.name : '（未命名）';
      refs().editorRoot.querySelectorAll('[data-active-theme-label]').forEach(function (el) {
        if (el.dataset.activeThemeLabel === themeId) {
          el.textContent = label;
        }
      });
      refs().editorRoot.querySelectorAll('[data-theme-option]').forEach(function (el) {
        if (el.dataset.themeOption === themeId) {
          el.textContent = label;
        }
      });
    }

    function syncColorVisual(path, includeHexInput) {
      var state = app.state;
      var color = Gen.normalizeColor(ConfigModel.getColorByPath(state, path));
      if (!color) {
        return;
      }
      var editorRoot = refs().editorRoot;
      editorRoot.querySelectorAll('[data-color-swatch]').forEach(function (el) {
        if (el.dataset.path === path) {
          el.style.backgroundColor = ConfigModel.cssRgba(color);
        }
      });
      editorRoot.querySelectorAll('[data-role="color-picker"]').forEach(function (el) {
        if (el.dataset.path === path) {
          el.value = '#' + color.slice(2).toLowerCase();
        }
      });
      if (includeHexInput) {
        editorRoot.querySelectorAll('[data-role="hex-input"]').forEach(function (el) {
          if (el.dataset.path === path) {
            el.value = color;
          }
        });
      }
    }

    function syncActiveThemeUI() {
      var state = app.state;
      var active = ConfigModel.getActiveTheme(state);
      refs().editorRoot.querySelectorAll('[data-theme-row]').forEach(function (row) {
        var id = row.dataset.themeRow;
        var isActive = id === active.id;
        row.classList.toggle('is-active', isActive);
        var button = row.querySelector('[data-action="select-theme"]');
        if (button) {
          button.setAttribute('aria-pressed', isActive ? 'true' : 'false');
          var theme = ConfigModel.getThemeById(state, id);
          if (theme) {
            button.setAttribute('aria-label', '编辑主题 ' + theme.name + ' 的配色');
          }
        }
      });
      var host = document.getElementById('colorPanelHost');
      if (host) {
        host.innerHTML = render.renderColorPanel(state, active);
      }
      app.refreshDerived();
    }

    function selectTheme(id) {
      var state = app.state;
      if (state.activeThemeId === id || !ConfigModel.getThemeById(state, id)) {
        return;
      }
      app.draftErrors.clear();
      state.activeThemeId = id;
      saveState();
      syncActiveThemeUI();
    }

    function updateColorKeyName(id, value) {
      var key = ConfigModel.getColorKeyById(app.state, id);
      if (!key) {
        return;
      }
      key.name = value;
      saveState();
      syncColorKeyLabels();
      app.refreshDerived();
    }

    function updateThemeName(id, value) {
      var theme = ConfigModel.getThemeById(app.state, id);
      if (!theme) {
        return;
      }
      theme.name = value;
      saveState();
      syncThemeLabels(id);
      app.refreshDerived();
    }

    function updateTagName(id, value) {
      var tag = ConfigModel.getTagById(app.state, id);
      if (!tag) {
        return;
      }
      tag.name = value;
      saveState();
      app.refreshDerived();
    }

    function updateGenerateDirectory(value) {
      if (!app.state) {
        return;
      }
      app.state.generateDirectory = value;
      app.markDirty('config');
      app.shell.clearOutputBindingIfMismatch();
      app.syncOutputPathDisplays();
      app.syncOutputBindingUI();
      app.refreshDerived();
    }

    function updateGenerateSourceDirectory(value) {
      if (!app.state) {
        return;
      }
      app.state.generateSourceDirectory = value;
      app.markDirty('config');
      app.shell.clearAssetOutputBindingIfMismatch();
      app.syncOutputPathDisplays();
      app.syncOutputBindingUI();
      app.refreshDerived();
    }

    function focusPath(path, selectAll) {
      var target = null;
      refs().editorRoot.querySelectorAll('[data-path]').forEach(function (el) {
        if (el.dataset.path === path) {
          target = el;
        }
      });
      if (target) {
        target.focus();
        if (selectAll && typeof target.select === 'function') {
          target.select();
        }
      }
    }

    function focusAction(action, id) {
      var target = null;
      refs().editorRoot.querySelectorAll('button[data-action]').forEach(function (button) {
        if (button.dataset.action === action && button.dataset.id === id) {
          target = button;
        }
      });
      if (target && !target.disabled) {
        target.focus();
      }
    }

    function handleAction(action, id, button) {
      var state = app.state;
      if (action === 'apply-size-preset' && button) {
        var presetWidth = ConfigModel.parseDesignSize(button.dataset.width || '');
        var presetHeight = ConfigModel.parseDesignSize(button.dataset.height || '');
        if (presetWidth === null || presetHeight === null) {
          return;
        }
        state.options.designWidth = presetWidth;
        state.options.designHeight = presetHeight;
        app.draftErrors.delete('designWidth');
        app.draftErrors.delete('designHeight');
        saveState();
        renderEditor();
        return;
      }

      if (action === 'swap-size') {
        var oldWidth = state.options.designWidth;
        state.options.designWidth = state.options.designHeight;
        state.options.designHeight = oldWidth;
        app.draftErrors.delete('designWidth');
        app.draftErrors.delete('designHeight');
        saveState();
        renderEditor();
        return;
      }

      if (action === 'add-zoom-level') {
        var newZoomLevel = { id: Util.uid('zl'), value: 1 };
        state.zoomLevels.push(newZoomLevel);
        app.draftErrors.clear();
        saveState();
        renderEditor();
        focusPath('zoomLevel:' + newZoomLevel.id, true);
        return;
      }

      if (action === 'remove-zoom-level') {
        var zoomIndex = state.zoomLevels.findIndex(function (level) { return level.id === id; });
        if (zoomIndex < 0) {
          return;
        }
        state.zoomLevels.splice(zoomIndex, 1);
        app.draftErrors.clear();
        saveState();
        renderEditor();
        return;
      }

      if (action === 'add-color-key') {
        var usedKeyNames = new Set(['Background', 'Count']);
        state.colorKeys.forEach(function (k) { usedKeyNames.add(k.name); });
        var newKey = { id: Util.uid('ck'), name: Util.uniqueName('NewColor', usedKeyNames) };
        state.colorKeys.push(newKey);
        state.themes.forEach(function (theme) {
          theme.colors[newKey.id] = 'FFFFFFFF';
        });
        app.draftErrors.clear();
        saveState();
        renderEditor();
        focusPath('colorKey:' + newKey.id, true);
        return;
      }

      if (action === 'remove-color-key') {
        var keyIndex = state.colorKeys.findIndex(function (k) { return k.id === id; });
        if (keyIndex < 0) {
          return;
        }
        state.colorKeys.splice(keyIndex, 1);
        state.themes.forEach(function (theme) {
          delete theme.colors[id];
        });
        app.draftErrors.clear();
        saveState();
        renderEditor();
        return;
      }

      if (action === 'move-key-up' || action === 'move-key-down') {
        var moveIndex = state.colorKeys.findIndex(function (k) { return k.id === id; });
        if (moveIndex < 0) {
          return;
        }
        var keyTarget = moveIndex + (action === 'move-key-up' ? -1 : 1);
        if (keyTarget < 0 || keyTarget >= state.colorKeys.length) {
          return;
        }
        var swappedKey = state.colorKeys[moveIndex];
        state.colorKeys[moveIndex] = state.colorKeys[keyTarget];
        state.colorKeys[keyTarget] = swappedKey;
        app.draftErrors.clear();
        saveState();
        renderEditor();
        focusAction(action, id);
        return;
      }

      if (action === 'select-theme') {
        selectTheme(id);
        return;
      }

      if (action === 'add-theme') {
        var usedThemeNames = new Set(['Count']);
        state.themes.forEach(function (t) { usedThemeNames.add(t.name); });
        var newTheme = { id: Util.uid('th'), name: Util.uniqueName('NewTheme', usedThemeNames), colors: {} };
        newTheme.colors[BACKGROUND_KEY] = 'FFFFFFFF';
        state.colorKeys.forEach(function (k) {
          newTheme.colors[k.id] = 'FFFFFFFF';
        });
        state.themes.push(newTheme);
        state.activeThemeId = newTheme.id;
        app.draftErrors.clear();
        saveState();
        renderEditor();
        focusPath('theme:' + newTheme.id, true);
        return;
      }

      if (action === 'add-tag') {
        var usedTagNames = new Set(Gen.NATIVE_TAGS);
        state.tags.forEach(function (tag) { usedTagNames.add(tag.name); });
        var newTag = { id: Util.uid('tg'), name: Util.uniqueName('NewTag', usedTagNames) };
        state.tags.push(newTag);
        app.draftErrors.clear();
        saveState();
        renderEditor();
        focusPath('tag:' + newTag.id, true);
        return;
      }

      if (action === 'remove-tag') {
        var tagIndex = state.tags.findIndex(function (tag) { return tag.id === id; });
        if (tagIndex < 0) {
          return;
        }
        state.tags.splice(tagIndex, 1);
        app.draftErrors.clear();
        saveState();
        renderEditor();
        return;
      }

      if (action === 'move-tag-up' || action === 'move-tag-down') {
        var moveTagIndex = state.tags.findIndex(function (tag) { return tag.id === id; });
        if (moveTagIndex < 0) {
          return;
        }
        var tagTarget = moveTagIndex + (action === 'move-tag-up' ? -1 : 1);
        if (tagTarget < 0 || tagTarget >= state.tags.length) {
          return;
        }
        var swappedTag = state.tags[moveTagIndex];
        state.tags[moveTagIndex] = state.tags[tagTarget];
        state.tags[tagTarget] = swappedTag;
        app.draftErrors.clear();
        saveState();
        renderEditor();
        focusAction(action, id);
        return;
      }

      if (action === 'remove-theme') {
        if (state.themes.length <= 1) {
          return;
        }
        var themeIndex = state.themes.findIndex(function (t) { return t.id === id; });
        if (themeIndex < 0) {
          return;
        }
        state.themes.splice(themeIndex, 1);
        if (state.activeThemeId === id) {
          state.activeThemeId = state.themes[Math.min(themeIndex, state.themes.length - 1)].id;
        }
        if (state.initialThemeId === id) {
          state.initialThemeId = state.themes[0].id;
        }
        app.draftErrors.clear();
        saveState();
        renderEditor();
        return;
      }

      if (action === 'move-theme-up' || action === 'move-theme-down') {
        var reorderIndex = state.themes.findIndex(function (t) { return t.id === id; });
        if (reorderIndex < 0) {
          return;
        }
        var themeTarget = reorderIndex + (action === 'move-theme-up' ? -1 : 1);
        if (themeTarget < 0 || themeTarget >= state.themes.length) {
          return;
        }
        var swappedTheme = state.themes[reorderIndex];
        state.themes[reorderIndex] = state.themes[themeTarget];
        state.themes[themeTarget] = swappedTheme;
        app.draftErrors.clear();
        saveState();
        renderEditor();
        focusAction(action, id);
        return;
      }
    }

    function handleHexInput(el) {
      var path = el.dataset.path;
      var normalized = Gen.normalizeColor(el.value);
      if (normalized) {
        app.draftErrors.delete(path);
        ConfigModel.setColorByPath(app.state, path, normalized);
        syncColorVisual(path, false);
        saveState();
        app.refreshDerived();
      } else {
        app.draftErrors.set(path, '色值需为 8 位十六进制 AARRGGBB（也接受 6 位 RGB，将自动补 FF 前缀）');
        app.refreshDerived();
      }
    }

    function handlePickerInput(el) {
      var path = el.dataset.path;
      var rgb = el.value;
      if (!/^#[0-9a-fA-F]{6}$/.test(rgb)) {
        return;
      }
      var current = Gen.normalizeColor(ConfigModel.getColorByPath(app.state, path)) || 'FFFFFFFF';
      var hex = (current.slice(0, 2) + rgb.slice(1)).toUpperCase();
      app.draftErrors.delete(path);
      ConfigModel.setColorByPath(app.state, path, hex);
      syncColorVisual(path, true);
      saveState();
      app.refreshDerived();
    }

    function handleDesignSizeInput(el) {
      var option = el.dataset.option;
      if (option !== 'designWidth' && option !== 'designHeight') {
        return;
      }
      var parsed = ConfigModel.parseDesignSize(el.value);
      if (parsed !== null) {
        app.draftErrors.delete(option);
        app.state.options[option] = parsed;
        saveState();
        app.refreshDerived();
      } else {
        app.draftErrors.set(option, (option === 'designWidth' ? '设计宽度' : '设计高度') + '需为 1–16384 的整数');
        app.refreshDerived();
      }
    }

    function handleStartupSceneInput(el) {
      if (app.state.startupScene === el.value) {
        return;
      }
      app.state.startupScene = el.value;
      saveState();
      app.refreshDerived();
    }

    function handleAssetTextInput(el) {
      var field = el.dataset.role === 'project-asset-path' ? 'projectAssetPath' : 'assetPath';
      if (app.state[field] === el.value) {
        return;
      }
      app.state[field] = el.value;
      saveState();
      app.refreshDerived();
    }

    function handleZoomLevelInput(el) {
      var level = ConfigModel.getZoomLevelById(app.state, el.dataset.id);
      if (!level) {
        return;
      }
      var path = 'zoomLevel:' + level.id;
      var parsed = ConfigModel.parseZoomLevel(el.value);
      if (parsed === null) {
        app.draftErrors.set(path, '缩放档位需为 0.25–4.0 之间的数字');
        app.refreshDerived();
        return;
      }
      app.draftErrors.delete(path);
      if (level.value !== parsed) {
        level.value = parsed;
        saveState();
      }
      app.refreshDerived();
    }

    function handleInput(el) {
      var role = el.dataset && el.dataset.role;
      if (!role) {
        return false;
      }
      if (role === 'color-key-name') {
        updateColorKeyName(el.dataset.id, el.value);
      } else if (role === 'tag-name') {
        updateTagName(el.dataset.id, el.value);
      } else if (role === 'theme-name') {
        updateThemeName(el.dataset.id, el.value);
      } else if (role === 'hex-input') {
        handleHexInput(el);
      } else if (role === 'color-picker') {
        handlePickerInput(el);
      } else if (role === 'design-size') {
        handleDesignSizeInput(el);
      } else if (role === 'zoom-level') {
        handleZoomLevelInput(el);
      } else if (role === 'startup-scene') {
        handleStartupSceneInput(el);
      } else if (role === 'project-asset-path' || role === 'asset-path') {
        handleAssetTextInput(el);
      } else if (role === 'generate-directory') {
        updateGenerateDirectory(el.value);
      } else if (role === 'generate-source-directory') {
        updateGenerateSourceDirectory(el.value);
      } else {
        return false;
      }
      return true;
    }

    function handleChange(el) {
      var role = el.dataset && el.dataset.role;
      if (!role) {
        return false;
      }
      var state = app.state;
      if (role === 'option-radio') {
        var option = el.dataset.option;
        if (option in state.options) {
          state.options[option] = el.value === 'true';
          saveState();
          app.refreshDerived();
        }
        return true;
      }
      if (role === 'asset-encryption') {
        if (state.assetEncryption !== el.value) {
          state.assetEncryption = el.value;
          saveState();
          app.refreshDerived();
        }
        return true;
      }
      if (role === 'initial-theme') {
        if (ConfigModel.getThemeById(state, el.value)) {
          state.initialThemeId = el.value;
          saveState();
          syncInitialThemeDisplay();
          app.refreshDerived();
        }
        return true;
      }
      if (role === 'color-picker') {
        handlePickerInput(el);
        return true;
      }
      return false;
    }

    function handleFocusOut(el) {
      var role = el.dataset && el.dataset.role;
      if (!role) {
        return;
      }
      var state = app.state;

      if (role === 'generate-directory') {
        var trimmedDir = el.value.trim();
        if (trimmedDir !== el.value) {
          el.value = trimmedDir;
          updateGenerateDirectory(trimmedDir);
        }
        return;
      }

      if (role === 'generate-source-directory') {
        var trimmedSourceDir = el.value.trim();
        if (trimmedSourceDir !== el.value) {
          el.value = trimmedSourceDir;
          updateGenerateSourceDirectory(trimmedSourceDir);
        }
        return;
      }

      if (role === 'startup-scene') {
        var trimmedScene = el.value.trim();
        if (trimmedScene !== el.value) {
          el.value = trimmedScene;
        }
        if (state.startupScene !== trimmedScene) {
          state.startupScene = trimmedScene;
          saveState();
          app.refreshDerived();
        }
        return;
      }

      if (role === 'project-asset-path' || role === 'asset-path') {
        var assetField = role === 'project-asset-path' ? 'projectAssetPath' : 'assetPath';
        var trimmedAssetPath = el.value.trim();
        if (role === 'project-asset-path' && trimmedAssetPath === '') {
          trimmedAssetPath = Project.DEFAULT_PROJECT_ASSET_PATH;
        }
        if (trimmedAssetPath !== el.value) {
          el.value = trimmedAssetPath;
        }
        if (state[assetField] !== trimmedAssetPath) {
          state[assetField] = trimmedAssetPath;
          saveState();
          app.refreshDerived();
        }
        return;
      }

      if (role === 'design-size') {
        var option = el.dataset.option;
        if (option !== 'designWidth' && option !== 'designHeight') {
          return;
        }
        var parsedSize = ConfigModel.parseDesignSize(el.value);
        if (parsedSize === null) {
          app.draftErrors.delete(option);
          el.value = String(state.options[option]);
          app.refreshDerived();
        } else {
          app.draftErrors.delete(option);
          if (el.value !== String(parsedSize)) {
            el.value = String(parsedSize);
          }
          if (state.options[option] !== parsedSize) {
            state.options[option] = parsedSize;
            saveState();
            app.refreshDerived();
          }
        }
        return;
      }

      if (role === 'zoom-level') {
        var zoomId = el.dataset.id;
        var levelForBlur = ConfigModel.getZoomLevelById(state, zoomId);
        if (!levelForBlur) {
          return;
        }
        var zoomPath = 'zoomLevel:' + zoomId;
        var parsedZoom = ConfigModel.parseZoomLevel(el.value);
        app.draftErrors.delete(zoomPath);
        if (parsedZoom === null) {
          el.value = ConfigModel.formatZoomInput(levelForBlur.value);
          app.refreshDerived();
          return;
        }
        var formattedZoom = ConfigModel.formatZoomInput(parsedZoom);
        if (el.value !== formattedZoom) {
          el.value = formattedZoom;
        }
        if (levelForBlur.value !== parsedZoom) {
          levelForBlur.value = parsedZoom;
          saveState();
        }
        app.refreshDerived();
        return;
      }

      if (role === 'hex-input') {
        var path = el.dataset.path;
        var canonical = Gen.normalizeColor(ConfigModel.getColorByPath(state, path)) || 'FFFFFFFF';
        if (app.draftErrors.has(path)) {
          app.draftErrors.delete(path);
          el.value = canonical;
          app.refreshDerived();
          return;
        }
        var typed = Gen.normalizeColor(el.value);
        if (typed) {
          if (el.value !== typed) {
            el.value = typed;
          }
          if (ConfigModel.getColorByPath(state, path) !== typed) {
            ConfigModel.setColorByPath(state, path, typed);
            syncColorVisual(path, false);
            saveState();
            app.refreshDerived();
          }
        }
        return;
      }

      if (role === 'color-key-name') {
        var trimmedKeyName = el.value.trim();
        if (trimmedKeyName !== el.value) {
          var key = ConfigModel.getColorKeyById(state, el.dataset.id);
          if (key) {
            key.name = trimmedKeyName;
            el.value = trimmedKeyName;
            saveState();
            syncColorKeyLabels();
            app.refreshDerived();
          }
        }
        return;
      }

      if (role === 'tag-name') {
        var trimmedTagName = el.value.trim();
        if (trimmedTagName !== el.value) {
          var tagForTrim = ConfigModel.getTagById(state, el.dataset.id);
          if (tagForTrim) {
            tagForTrim.name = trimmedTagName;
            el.value = trimmedTagName;
            saveState();
            app.refreshDerived();
          }
        }
        return;
      }

      if (role === 'theme-name') {
        var trimmedThemeName = el.value.trim();
        if (trimmedThemeName !== el.value) {
          var theme = ConfigModel.getThemeById(state, el.dataset.id);
          if (theme) {
            theme.name = trimmedThemeName;
            el.value = trimmedThemeName;
            saveState();
            syncThemeLabels(theme.id);
            app.refreshDerived();
          }
        }
      }
    }

    function handleFocusIn(el) {
      if (!el.dataset || el.dataset.role !== 'theme-name') {
        return;
      }
      var id = el.dataset.id;
      if (app.state.activeThemeId !== id && ConfigModel.getThemeById(app.state, id)) {
        app.draftErrors.clear();
        app.state.activeThemeId = id;
        saveState();
        syncActiveThemeUI();
      }
    }

    return {
      renderEditor: renderEditor,
      refresh: refresh,
      selectTheme: selectTheme,
      handleAction: handleAction,
      handleInput: handleInput,
      handleChange: handleChange,
      handleFocusOut: handleFocusOut,
      handleFocusIn: handleFocusIn,
      updateGenerateDirectory: updateGenerateDirectory,
      updateGenerateSourceDirectory: updateGenerateSourceDirectory
    };
  }

  root.GoldenConfigView = { create: create };
})(window);
