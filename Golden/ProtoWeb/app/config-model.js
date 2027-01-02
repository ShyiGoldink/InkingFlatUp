/*
 * Golden / ProtoWeb · app/config-model.js
 * 职责：InkingConfig 配置视图的纯数据模型：编辑期 UI state 构造、state ↔ 文档视图 / 生成 spec 的转换、
 *       颜色/主题/Tag 等按 id 查询、生成错误路径 → DOM 路径映射、输出目录字段校验、JSON 序列化。
 * 边界：不碰 DOM；不读写文件；不持有全局 state（一律以参数传入）；依赖 core 的 Gen / Project 与 util。
 */
(function (root) {
  'use strict';

  var Gen = root.InkingConfigGenerator;
  var Project = root.CXXCSSProject;
  var Util = root.GoldenUtil;
  var BACKGROUND_KEY = '__background';

  function parseDesignSize(raw) {
    var text = String(raw == null ? '' : raw).trim();
    if (!/^\d+$/.test(text)) {
      return null;
    }
    var value = parseInt(text, 10);
    if (!Number.isInteger(value) || value < 1 || value > 16384) {
      return null;
    }
    return value;
  }

  function parseZoomLevel(raw) {
    var text = String(raw == null ? '' : raw).trim();
    if (!/^(?:\d+(?:\.\d*)?|\.\d+)$/.test(text)) {
      return null;
    }
    var value = Number(text);
    if (!Number.isFinite(value) || value < 0.25 || value > 4.0) {
      return null;
    }
    return value;
  }

  function formatZoomInput(value) {
    return String(value);
  }

  function cssRgba(hex) {
    var h = Gen.normalizeColor(hex) || 'FFFFFFFF';
    var a = parseInt(h.slice(0, 2), 16);
    var r = parseInt(h.slice(2, 4), 16);
    var g = parseInt(h.slice(4, 6), 16);
    var b = parseInt(h.slice(6, 8), 16);
    return 'rgba(' + r + ', ' + g + ', ' + b + ', ' + (a / 255).toFixed(3) + ')';
  }

  function makeDefaultState() {
    var colorKeys = Gen.DEFAULT_SPEC.colorKeys.map(function (name) {
      return { id: Util.uid('ck'), name: name };
    });
    var presetColors = Gen.DEFAULT_SPEC.themes[0].colors;
    var themeColors = {};
    themeColors[BACKGROUND_KEY] = presetColors[0];
    colorKeys.forEach(function (key, index) {
      themeColors[key.id] = presetColors[index + 1];
    });
    var theme = {
      id: Util.uid('th'),
      name: Gen.DEFAULT_SPEC.themes[0].name,
      colors: themeColors
    };
    return {
      generateDirectory: Project.DEFAULT_DIRECTORY,
      generateSourceDirectory: Project.DEFAULT_SOURCE_DIRECTORY,
      projectAssetPath: Gen.DEFAULT_SPEC.projectAssetPath,
      assetPath: Gen.DEFAULT_SPEC.assetPath,
      startupScene: Gen.DEFAULT_SPEC.startupScene,
      assetEncryption: Gen.DEFAULT_SPEC.assetEncryption,
      colorKeys: colorKeys,
      tags: [],
      zoomLevels: (Gen.DEFAULT_SPEC.zoomLevels || []).map(function (value) {
        return { id: Util.uid('zl'), value: value };
      }),
      themes: [theme],
      activeThemeId: theme.id,
      initialThemeId: theme.id,
      options: {
        borderless: Gen.DEFAULT_SPEC.borderless,
        transparent: Gen.DEFAULT_SPEC.transparent,
        roundedCorners: Gen.DEFAULT_SPEC.roundedCorners,
        backdrop: Gen.DEFAULT_SPEC.backdrop,
        isFullScreen: Gen.DEFAULT_SPEC.isFullScreen,
        alwaysOnTop: Gen.DEFAULT_SPEC.alwaysOnTop,
        designWidth: Gen.DEFAULT_SPEC.designWidth,
        designHeight: Gen.DEFAULT_SPEC.designHeight
      }
    };
  }

  function buildStateFromView(view) {
    Util.resetIds();
    var colorKeys = view.colorKeys.slice(1).map(function (name) {
      return { id: Util.uid('ck'), name: name };
    });
    var themes = view.themes.map(function (theme) {
      var colors = {};
      colors[BACKGROUND_KEY] = Gen.normalizeColor(theme.colors.Background) || 'FFFFFFFF';
      colorKeys.forEach(function (key) {
        colors[key.id] = Gen.normalizeColor(theme.colors[key.name]) || 'FFFFFFFF';
      });
      return {
        id: Util.uid('th'),
        name: theme.name,
        colors: colors
      };
    });
    var initialTheme = themes[0];
    for (var i = 0; i < themes.length; i++) {
      if (themes[i].name === view.currentTheme) {
        initialTheme = themes[i];
        break;
      }
    }
    return {
      generateDirectory: view.generateDirectory,
      generateSourceDirectory: view.sourceDirectory || Project.DEFAULT_SOURCE_DIRECTORY,
      projectAssetPath: view.projectAssetPath,
      assetPath: view.assetPath,
      startupScene: view.startupScene,
      assetEncryption: view.assetEncryption,
      colorKeys: colorKeys,
      tags: (Array.isArray(view.tags) ? view.tags : []).map(function (name) {
        return { id: Util.uid('tg'), name: name };
      }),
      zoomLevels: (Array.isArray(view.zoomLevels) ? view.zoomLevels : []).map(function (value) {
        return { id: Util.uid('zl'), value: value };
      }),
      themes: themes,
      activeThemeId: initialTheme.id,
      initialThemeId: initialTheme.id,
      options: {
        borderless: !!view.window.borderless,
        transparent: !!view.window.transparent,
        roundedCorners: !!view.window.roundedCorners,
        backdrop: view.window.backdrop,
        isFullScreen: !!view.window.fullscreen,
        alwaysOnTop: !!view.window.alwaysOnTop,
        designWidth: view.design.width,
        designHeight: view.design.height
      }
    };
  }

  function buildProjectConfigView(state) {
    return {
      generateDirectory: state.generateDirectory,
      sourceDirectory: state.generateSourceDirectory
    };
  }

  function buildProjectView(state) {
    var fullKeys = ['Background'].concat(state.colorKeys.map(function (key) { return key.name; }));
    var initialTheme = getThemeById(state, state.initialThemeId) || state.themes[0];
    return {
      colorKeys: fullKeys,
      tags: state.tags.map(function (tag) { return tag.name; }),
      themes: state.themes.map(function (theme) {
        var colors = {};
        colors.Background = Gen.normalizeColor(theme.colors[BACKGROUND_KEY]) || 'FFFFFFFF';
        state.colorKeys.forEach(function (key) {
          colors[key.name] = Gen.normalizeColor(theme.colors[key.id]) || 'FFFFFFFF';
        });
        return { name: theme.name, colors: colors };
      }),
      currentTheme: initialTheme ? initialTheme.name : '',
      design: {
        width: state.options.designWidth,
        height: state.options.designHeight
      },
      startupScene: state.startupScene,
      window: {
        borderless: !!state.options.borderless,
        transparent: !!state.options.transparent,
        roundedCorners: !!state.options.roundedCorners,
        backdrop: Gen.normalizeColor(state.options.backdrop) || 'FF000000',
        fullscreen: !!state.options.isFullScreen,
        alwaysOnTop: !!state.options.alwaysOnTop
      },
      zoomLevels: state.zoomLevels.map(function (level) { return level.value; }),
      projectAssetPath: state.projectAssetPath,
      assetPath: state.assetPath,
      assetEncryption: state.assetEncryption
    };
  }

  function serializeProjectConfigDocument(state, comment) {
    return Project.stringifyDocument(Project.projectViewToDocument(buildProjectConfigView(state), comment));
  }

  function serializeInkingConfigDocument(state, comment) {
    return Project.stringifyDocument(Project.inkingViewToDocument(buildProjectView(state), comment));
  }

  function getColorKeyById(state, id) {
    return state.colorKeys.find(function (k) { return k.id === id; });
  }

  function getThemeById(state, id) {
    return state.themes.find(function (t) { return t.id === id; });
  }

  function getTagById(state, id) {
    return state.tags.find(function (tag) { return tag.id === id; });
  }

  function getZoomLevelById(state, id) {
    return state.zoomLevels.find(function (level) { return level.id === id; });
  }

  function getActiveTheme(state) {
    var theme = getThemeById(state, state.activeThemeId);
    if (!theme) {
      theme = state.themes[0];
      state.activeThemeId = theme.id;
    }
    return theme;
  }

  function getColorByPath(state, path) {
    if (path === 'backdrop') {
      return state.options.backdrop;
    }
    var parts = path.split(':');
    if (parts[0] !== 'color') {
      return null;
    }
    var theme = getThemeById(state, parts[1]);
    if (!theme) {
      return null;
    }
    return theme.colors[parts[2]];
  }

  function setColorByPath(state, path, value) {
    if (path === 'backdrop') {
      state.options.backdrop = value;
      return;
    }
    var parts = path.split(':');
    if (parts[0] !== 'color') {
      return;
    }
    var theme = getThemeById(state, parts[1]);
    if (!theme) {
      return;
    }
    theme.colors[parts[2]] = value;
  }

  function toSpec(state) {
    var keyIds = [BACKGROUND_KEY].concat(state.colorKeys.map(function (k) { return k.id; }));
    return {
      colorKeys: state.colorKeys.map(function (k) { return k.name; }),
      tags: state.tags.map(function (tag) { return tag.name; }),
      themes: state.themes.map(function (t) {
        return {
          name: t.name,
          colors: keyIds.map(function (id) {
            return Gen.normalizeColor(t.colors[id]) || 'FFFFFFFF';
          })
        };
      }),
      currentThemeIndex: Math.max(0, state.themes.findIndex(function (t) {
        return t.id === state.initialThemeId;
      })),
      borderless: !!state.options.borderless,
      transparent: !!state.options.transparent,
      roundedCorners: !!state.options.roundedCorners,
      backdrop: state.options.backdrop,
      isFullScreen: !!state.options.isFullScreen,
      alwaysOnTop: !!state.options.alwaysOnTop,
      designWidth: state.options.designWidth,
      designHeight: state.options.designHeight,
      startupScene: state.startupScene,
      zoomLevels: state.zoomLevels.map(function (level) { return level.value; }),
      projectAssetPath: state.projectAssetPath,
      assetPath: state.assetPath,
      assetEncryption: state.assetEncryption
    };
  }

  function mapErrorPath(state, path) {
    var m;
    m = /^colorKeys\[(\d+)\]$/.exec(path);
    if (m) {
      var key = state.colorKeys[parseInt(m[1], 10)];
      return key ? 'colorKey:' + key.id : null;
    }
    m = /^tags\[(\d+)\]$/.exec(path);
    if (m) {
      var tag = state.tags[parseInt(m[1], 10)];
      return tag ? 'tag:' + tag.id : null;
    }
    m = /^zoomLevels\[(\d+)\]$/.exec(path);
    if (m) {
      var zoomLevel = state.zoomLevels[parseInt(m[1], 10)];
      return zoomLevel ? 'zoomLevel:' + zoomLevel.id : null;
    }
    m = /^themes\[(\d+)\]\.name$/.exec(path);
    if (m) {
      var theme = state.themes[parseInt(m[1], 10)];
      return theme ? 'theme:' + theme.id : null;
    }
    m = /^themes\[(\d+)\]\.colors\[(\d+)\]$/.exec(path);
    if (m) {
      var themeForColor = state.themes[parseInt(m[1], 10)];
      var colorIndex = parseInt(m[2], 10);
      if (!themeForColor) {
        return null;
      }
      var keyId = colorIndex === 0
        ? BACKGROUND_KEY
        : (state.colorKeys[colorIndex - 1] ? state.colorKeys[colorIndex - 1].id : null);
      return keyId ? 'color:' + themeForColor.id + ':' + keyId : null;
    }
    if (path === 'backdrop' || path === 'designWidth' || path === 'designHeight' ||
        path === 'startupScene' || path === 'projectAssetPath' || path === 'assetPath' ||
        path === 'assetEncryption') {
      return path;
    }
    if (path === 'generateDirectory') {
      return 'generate.directory';
    }
    if (path === 'generateSourceDirectory') {
      return 'generate.sourceDirectory';
    }
    return null;
  }

  function describeDomPath(state, path) {
    if (path === 'backdrop') {
      return 'backdrop';
    }
    if (path === 'designWidth' || path === 'designHeight') {
      return '设计尺寸';
    }
    if (path === 'generate.directory') {
      return '生成目录';
    }
    if (path === 'startupScene') {
      return '默认场景';
    }
    if (path === 'projectAssetPath') {
      return 'ProjectAssetPath';
    }
    if (path === 'assetPath') {
      return 'AssetPath';
    }
    if (path === 'assetEncryption') {
      return '加密方式';
    }
    if (path.indexOf('colorKey:') === 0) {
      var keyId = path.slice('colorKey:'.length);
      var keyIndex = state.colorKeys.findIndex(function (k) { return k.id === keyId; });
      return keyIndex >= 0 ? '颜色键 #' + (keyIndex + 1) : '颜色键';
    }
    if (path.indexOf('tag:') === 0) {
      var tagPathId = path.slice('tag:'.length);
      var tagPathIndex = state.tags.findIndex(function (tag) { return tag.id === tagPathId; });
      return tagPathIndex >= 0 ? 'Tag #' + (tagPathIndex + 1) : 'Tag';
    }
    if (path.indexOf('theme:') === 0) {
      var themeId = path.slice('theme:'.length);
      var themeIndex = state.themes.findIndex(function (t) { return t.id === themeId; });
      return themeIndex >= 0 ? '主题 #' + (themeIndex + 1) : '主题';
    }
    if (path.indexOf('color:') === 0) {
      var parts = path.split(':');
      var colorKeyId = parts[2];
      var keyLabel = '颜色';
      if (colorKeyId === BACKGROUND_KEY) {
        keyLabel = 'Background';
      } else {
        var key = getColorKeyById(state, colorKeyId);
        if (key) {
          keyLabel = key.name || '（未命名）';
        }
      }
      return '主题配色 · ' + keyLabel;
    }
    return '';
  }

  function generateDirectoryError(state) {
    if (!state) {
      return null;
    }
    var raw = state.generateDirectory;
    if (typeof raw !== 'string' || raw.trim() === '') {
      return '输出目录不能为空';
    }
    if (/[\u0000-\u001f]/.test(raw)) {
      return '输出目录不能包含控制字符或换行';
    }
    return null;
  }

  function generateSourceDirectoryError(state) {
    if (!state) {
      return null;
    }
    var raw = state.generateSourceDirectory;
    if (typeof raw !== 'string' || raw.trim() === '') {
      return '源文件输出目录不能为空';
    }
    if (/[\u0000-\u001f]/.test(raw)) {
      return '源文件输出目录不能包含控制字符或换行';
    }
    return null;
  }

  root.GoldenConfigModel = {
    BACKGROUND_KEY: BACKGROUND_KEY,
    parseDesignSize: parseDesignSize,
    parseZoomLevel: parseZoomLevel,
    formatZoomInput: formatZoomInput,
    cssRgba: cssRgba,
    makeDefaultState: makeDefaultState,
    buildStateFromView: buildStateFromView,
    buildProjectConfigView: buildProjectConfigView,
    buildProjectView: buildProjectView,
    serializeProjectConfigDocument: serializeProjectConfigDocument,
    serializeInkingConfigDocument: serializeInkingConfigDocument,
    getColorKeyById: getColorKeyById,
    getThemeById: getThemeById,
    getTagById: getTagById,
    getZoomLevelById: getZoomLevelById,
    getActiveTheme: getActiveTheme,
    getColorByPath: getColorByPath,
    setColorByPath: setColorByPath,
    toSpec: toSpec,
    mapErrorPath: mapErrorPath,
    describeDomPath: describeDomPath,
    generateDirectoryError: generateDirectoryError,
    generateSourceDirectoryError: generateSourceDirectoryError
  };
})(window);
