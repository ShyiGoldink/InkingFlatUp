(function () {
  'use strict';

  var Gen = window.InkingConfigGenerator;
  var AssetGen = window.InkingAssetGenerator;
  var Project = window.CXXCSSProject;
  var BACKGROUND_KEY = '__background';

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
  // 当前编辑视图：'config' 编辑 InkingConfig.json；'asset' 编辑 AssetLibrary.json
  var viewMode = 'config';

  var editorPane = document.getElementById('editorPane');
  var editorRoot = document.getElementById('editorRoot');
  var projectTreeEl = document.getElementById('projectTree');
  var projectNameEl = document.getElementById('projectName');
  var projectStatusEl = document.getElementById('projectStatus');
  var projectStatusTextEl = document.getElementById('projectStatusText');
  var sidebarOpenBtn = document.getElementById('sidebarOpenBtn');
  var sidebarOpenLabelEl = document.getElementById('sidebarOpenLabel');
  var sidebarOutputStateEl = document.getElementById('sidebarOutputState');
  var previewPathEl = document.getElementById('previewPath');
  var codePreview = document.getElementById('codePreview');
  var codeWrap = document.getElementById('codeWrap');
  var previewStatus = document.getElementById('previewStatus');
  var codeStats = document.getElementById('codeStats');
  var errorBanner = document.getElementById('errorBanner');
  var downloadBtn = document.getElementById('downloadBtn');
  var copyBtn = document.getElementById('copyBtn');
  var openProjectBtn = document.getElementById('openProjectBtn');
  var saveConfigBtn = document.getElementById('saveConfigBtn');
  var saveConfigLabelEl = document.getElementById('saveConfigLabel');
  var generateBtn = document.getElementById('generateBtn');
  var generateLabelEl = document.getElementById('generateLabel');
  var fallbackInput = document.getElementById('projectFallbackInput');
  var assetImportInput = document.getElementById('assetImportInput');
  var toastEl = document.getElementById('toast');

  var state = null;
  var assetState = null;
  var project = null;
  var pendingAssetImport = null;
  var assetPreview = null;
  var assetPreviewUrl = null;
  var assetPreviewToken = 0;
  var nextId = 1;
  var lastValidCode = '';
  var currentErrors = [];
  var hasBlockingErrors = true;
  var draftErrors = new Map();
  var toastTimer = null;
  var saveTimer = null;

  /* ---------- Small utilities ---------- */

  function esc(value) {
    return String(value).replace(/[&<>"']/g, function (ch) {
      return {
        '&': '&amp;',
        '<': '&lt;',
        '>': '&gt;',
        '"': '&quot;',
        "'": '&#39;'
      }[ch];
    });
  }

  function uid(prefix) {
    return prefix + '_' + (nextId++);
  }

  function uniqueName(base, used) {
    if (!used.has(base)) {
      return base;
    }
    var i = 2;
    while (used.has(base + i)) {
      i++;
    }
    return base + i;
  }

  function cssRgba(hex) {
    var h = Gen.normalizeColor(hex) || 'FFFFFFFF';
    var a = parseInt(h.slice(0, 2), 16);
    var r = parseInt(h.slice(2, 4), 16);
    var g = parseInt(h.slice(4, 6), 16);
    var b = parseInt(h.slice(6, 8), 16);
    return 'rgba(' + r + ', ' + g + ', ' + b + ', ' + (a / 255).toFixed(3) + ')';
  }

  function toast(message) {
    toastEl.textContent = message;
    toastEl.classList.add('is-visible');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(function () {
      toastEl.classList.remove('is-visible');
    }, 2200);
  }

  function getActiveTarget() {
    return viewMode === 'asset' ? TARGETS[1] : TARGETS[0];
  }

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

  /* ---------- State construction / persistence ---------- */

  function makeDefaultState() {
    var colorKeys = Gen.DEFAULT_SPEC.colorKeys.map(function (name) {
      return { id: uid('ck'), name: name };
    });
    var presetColors = Gen.DEFAULT_SPEC.themes[0].colors;
    var themeColors = {};
    themeColors[BACKGROUND_KEY] = presetColors[0];
    colorKeys.forEach(function (key, index) {
      themeColors[key.id] = presetColors[index + 1];
    });
    var theme = {
      id: uid('th'),
      name: Gen.DEFAULT_SPEC.themes[0].name,
      colors: themeColors
    };
    return {
      generateDirectory: Project.DEFAULT_DIRECTORY,
      generateSourceDirectory: Project.DEFAULT_SOURCE_DIRECTORY,
      projectAssetPath: Gen.DEFAULT_SPEC.projectAssetPath,
      assetPath: Gen.DEFAULT_SPEC.assetPath,
      assetEncryption: Gen.DEFAULT_SPEC.assetEncryption,
      colorKeys: colorKeys,
      tags: [],
      zoomLevels: (Gen.DEFAULT_SPEC.zoomLevels || []).map(function (value) {
        return { id: uid('zl'), value: value };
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
    nextId = 1;
    var colorKeys = view.colorKeys.slice(1).map(function (name) {
      return { id: uid('ck'), name: name };
    });
    var themes = view.themes.map(function (theme) {
      var colors = {};
      colors[BACKGROUND_KEY] = Gen.normalizeColor(theme.colors.Background) || 'FFFFFFFF';
      colorKeys.forEach(function (key) {
        colors[key.id] = Gen.normalizeColor(theme.colors[key.name]) || 'FFFFFFFF';
      });
      return {
        id: uid('th'),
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
      assetEncryption: view.assetEncryption,
      colorKeys: colorKeys,
      tags: (Array.isArray(view.tags) ? view.tags : []).map(function (name) {
        return { id: uid('tg'), name: name };
      }),
      zoomLevels: (Array.isArray(view.zoomLevels) ? view.zoomLevels : []).map(function (value) {
        return { id: uid('zl'), value: value };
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

  function buildProjectConfigView() {
    return {
      generateDirectory: state.generateDirectory,
      sourceDirectory: state.generateSourceDirectory
    };
  }

  function makeDefaultAssetState() {
    return { assets: [] };
  }

  function buildAssetStateFromView(view) {
    var list = view && Array.isArray(view.assets) ? view.assets : [];
    return {
      assets: list.map(function (entry) {
        return {
          key: uid('as'),
          assetId: entry.assetId,
          name: entry.name,
          remarks: entry.remarks
        };
      })
    };
  }

  function buildAssetView() {
    var assets = assetState && Array.isArray(assetState.assets) ? assetState.assets : [];
    return {
      assets: assets.map(function (entry) {
        return {
          assetId: entry.assetId,
          name: entry.name,
          remarks: entry.remarks
        };
      })
    };
  }

  function serializeAssetLibraryDocument() {
    var comment = project ? project.assetComment : undefined;
    return Project.stringifyDocument(Project.assetLibraryViewToDocument(buildAssetView(), comment));
  }

  function buildProjectView() {
    var fullKeys = ['Background'].concat(state.colorKeys.map(function (key) { return key.name; }));
    var initialTheme = getThemeById(state.initialThemeId) || state.themes[0];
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

  function serializeProjectConfigDocument() {
    var comment = project ? project.configComment : undefined;
    return Project.stringifyDocument(Project.projectViewToDocument(buildProjectConfigView(), comment));
  }

  function serializeInkingConfigDocument() {
    var comment = project ? project.targetComment : undefined;
    return Project.stringifyDocument(Project.inkingViewToDocument(buildProjectView(), comment));
  }

  function markDirty(kind) {
    if (!project || project.error) {
      return;
    }
    if (kind === 'config' || kind === 'both') {
      project.configDirty = true;
    }
    if (kind === 'target' || kind === 'both') {
      project.targetDirty = true;
    }
    if (kind === 'assets' || kind === 'both') {
      project.assetsDirty = true;
    }
    project.dirty = project.configDirty || project.targetDirty || project.assetsDirty;
    project.lastError = null;
    scheduleAutoSave();
    updateProjectStatus();
  }

  // InkingConfig 表单修改走这里；项目配置（生成目录）走 markDirty('config')
  function saveState() {
    markDirty('target');
  }

  /* ---------- State lookups / spec ---------- */

  function getColorKeyById(id) {
    return state.colorKeys.find(function (k) { return k.id === id; });
  }

  function getThemeById(id) {
    return state.themes.find(function (t) { return t.id === id; });
  }

  function getTagById(id) {
    return state.tags.find(function (tag) { return tag.id === id; });
  }

  function getZoomLevelById(id) {
    return state.zoomLevels.find(function (level) { return level.id === id; });
  }

  function getActiveTheme() {
    var theme = getThemeById(state.activeThemeId);
    if (!theme) {
      theme = state.themes[0];
      state.activeThemeId = theme.id;
    }
    return theme;
  }

  function getColorByPath(path) {
    if (path === 'backdrop') {
      return state.options.backdrop;
    }
    var parts = path.split(':');
    if (parts[0] !== 'color') {
      return null;
    }
    var theme = getThemeById(parts[1]);
    if (!theme) {
      return null;
    }
    return theme.colors[parts[2]];
  }

  function setColorByPath(path, value) {
    if (path === 'backdrop') {
      state.options.backdrop = value;
      return;
    }
    var parts = path.split(':');
    if (parts[0] !== 'color') {
      return;
    }
    var theme = getThemeById(parts[1]);
    if (!theme) {
      return;
    }
    theme.colors[parts[2]] = value;
  }

  function toSpec() {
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
      zoomLevels: state.zoomLevels.map(function (level) { return level.value; }),
      projectAssetPath: state.projectAssetPath,
      assetPath: state.assetPath,
      assetEncryption: state.assetEncryption
    };
  }

  function mapErrorPath(path) {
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
        path === 'projectAssetPath' || path === 'assetPath' || path === 'assetEncryption') {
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

  function describeDomPath(path) {
    if (path === 'backdrop') {
      return 'backdrop';
    }
    if (path === 'designWidth' || path === 'designHeight') {
      return '设计尺寸';
    }
    if (path === 'generate.directory') {
      return '生成目录';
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
        var key = getColorKeyById(colorKeyId);
        if (key) {
          keyLabel = key.name || '（未命名）';
        }
      }
      return '主题配色 · ' + keyLabel;
    }
    return '';
  }

  /* ---------- Markup builders ---------- */

  function themeDotStyle(theme) {
    var bgHex = Gen.normalizeColor(theme.colors[BACKGROUND_KEY]) || 'FFFFFFFF';
    var accentHex = null;
    var accentKey = state.colorKeys.find(function (k) {
      return k.name === 'Accent' || k.name === 'AccentHover';
    });
    if (accentKey) {
      accentHex = Gen.normalizeColor(theme.colors[accentKey.id]) || null;
    }
    if (!accentHex) {
      var differingKey = state.colorKeys.find(function (k) {
        var normalized = Gen.normalizeColor(theme.colors[k.id]);
        return normalized && normalized !== bgHex;
      });
      if (differingKey) {
        accentHex = Gen.normalizeColor(theme.colors[differingKey.id]) || null;
      }
    }
    if (!accentHex) {
      accentHex = bgHex;
    }
    return 'linear-gradient(135deg, ' + cssRgba(bgHex) + ' 0%, ' + cssRgba(bgHex) +
      ' 47%, ' + cssRgba(accentHex) + ' 53%, ' + cssRgba(accentHex) + ' 100%)';
  }

  function renderColorPanel(activeTheme) {
    var keys = [{ id: BACKGROUND_KEY, name: 'Background', fixed: true }].concat(
      state.colorKeys.map(function (k) {
        return { id: k.id, name: k.name, fixed: false };
      })
    );
    var rows = keys.map(function (key) {
      var path = 'color:' + activeTheme.id + ':' + key.id;
      var hex = Gen.normalizeColor(activeTheme.colors[key.id]) || 'FFFFFFFF';
      var label = key.fixed ? 'Background' : (key.name.trim() ? key.name : '（未命名）');
      return '' +
        '<div class="color-row">' +
          '<div class="color-meta">' +
            '<span class="color-key-name" data-color-label="' + esc(key.id) + '">' + esc(label) + '</span>' +
            (key.fixed ? '<span class="fixed-mini" title="固定起点">0</span>' : '') +
          '</div>' +
          '<div class="color-controls">' +
            '<label class="color-picker" title="选择 RGB 颜色（透明度请改右侧 AARRGGBB）">' +
              '<span class="swatch">' +
                '<span class="swatch-fill" data-color-swatch data-path="' + esc(path) + '" style="background-color: ' + cssRgba(hex) + '"></span>' +
              '</span>' +
              '<input type="color" data-role="color-picker" data-path="' + esc(path) + '" value="#' + hex.slice(2).toLowerCase() + '" aria-label="' + esc(label) + ' 的 RGB 颜色">' +
            '</label>' +
            '<div class="hex-field">' +
              '<span class="hex-affix">0x</span>' +
              '<input type="text" class="hex-input" data-role="hex-input" data-path="' + esc(path) + '" value="' + esc(hex) + '" maxlength="10" spellcheck="false" autocomplete="off" aria-label="' + esc(label) + ' 的 AARRGGBB 色值">' +
              '<span class="hex-affix">u</span>' +
            '</div>' +
          '</div>' +
          '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
        '</div>';
    }).join('');

    return '' +
      '<div class="color-panel">' +
        '<div class="color-panel-head">' +
          '<div>' +
            '<div class="eyebrow">THEME COLORS</div>' +
            '<h3>配色 · <span data-active-theme-label="' + esc(activeTheme.id) + '">' + esc(activeTheme.name.trim() ? activeTheme.name : '（未命名）') + '</span></h3>' +
          '</div>' +
          '<span class="color-panel-note">0xAARRGGBBu · A 在前</span>' +
        '</div>' +
        '<div class="color-table">' + rows + '</div>' +
      '</div>';
  }

  function renderColorKeysCard() {
    var rows = state.colorKeys.map(function (key, index) {
      var path = 'colorKey:' + key.id;
      return '' +
        '<div class="name-row">' +
          '<span class="enum-index" title="枚举值 ' + (index + 1) + '">' + (index + 1) + '</span>' +
          '<div class="field grow">' +
            '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
              'data-role="color-key-name" data-id="' + esc(key.id) + '" data-path="' + esc(path) + '" ' +
              'value="' + esc(key.name) + '" placeholder="颜色键名" aria-label="颜色键名称">' +
            '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
          '</div>' +
          '<div class="row-actions">' +
            '<button type="button" class="icon-btn" data-action="move-key-up" data-id="' + esc(key.id) + '" title="上移" aria-label="上移颜色键"' + (index === 0 ? ' disabled' : '') + '>↑</button>' +
            '<button type="button" class="icon-btn" data-action="move-key-down" data-id="' + esc(key.id) + '" title="下移" aria-label="下移颜色键"' + (index === state.colorKeys.length - 1 ? ' disabled' : '') + '>↓</button>' +
            '<button type="button" class="icon-btn danger" data-action="remove-color-key" data-id="' + esc(key.id) + '" title="删除" aria-label="删除颜色键">✕</button>' +
          '</div>' +
        '</div>';
    }).join('');

    var countValue = state.colorKeys.length + 1;
    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">ENUM · COLORKEY</div>' +
            '<h2>颜色键</h2>' +
            '<p class="hint"><code>Background</code> 固定为 0，<code>Count</code> 固定为末尾哨兵；中间的名字由你决定，重名、关键字和非法标识符会被拦截。</p>' +
          '</div>' +
          '<button type="button" class="btn-add" data-action="add-color-key">+ 添加颜色键</button>' +
        '</div>' +
        '<div class="fixed-row">' +
          '<span class="enum-index">0</span>' +
          '<code class="fixed-name">Background</code>' +
          '<span class="row-desc">主背景 / 弹层底</span>' +
          '<span class="lock-badge">固定</span>' +
        '</div>' +
        '<div class="name-list">' +
          (rows || '<div class="empty-hint">还没有自定义颜色键，当前只有 <code>Background</code> 与 <code>Count</code>。</div>') +
        '</div>' +
        '<div class="fixed-row sentinel">' +
          '<span class="enum-index">' + countValue + '</span>' +
          '<code class="fixed-name">Count</code>' +
          '<span class="row-desc">结尾哨兵 · 自动计算</span>' +
          '<span class="lock-badge">固定</span>' +
        '</div>' +
      '</section>';
  }

  function renderTagsCard() {
    var nativeCount = Gen.NATIVE_TAGS.length;
    var nativeRows = Gen.NATIVE_TAGS.map(function (name, index) {
      return '' +
        '<div class="fixed-row">' +
          '<span class="enum-index" title="原生 Tag · 枚举值 ' + index + '">' + index + '</span>' +
          '<code class="fixed-name">' + esc(name) + '</code>' +
          '<span class="row-desc">原生 Tag · 固定值 ' + index + '</span>' +
          '<span class="lock-badge">固定</span>' +
        '</div>';
    }).join('');

    var customRows = state.tags.map(function (tag, index) {
      var path = 'tag:' + tag.id;
      var enumValue = nativeCount + index;
      return '' +
        '<div class="name-row">' +
          '<span class="enum-index" title="追加 Tag · 枚举值 ' + enumValue + '">' + enumValue + '</span>' +
          '<div class="field grow">' +
            '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
              'data-role="tag-name" data-id="' + esc(tag.id) + '" data-path="' + esc(path) + '" ' +
              'value="' + esc(tag.name) + '" placeholder="追加 Tag 名" aria-label="追加 Tag 名称">' +
            '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
          '</div>' +
          '<div class="row-actions">' +
            '<button type="button" class="icon-btn" data-action="move-tag-up" data-id="' + esc(tag.id) + '" title="上移" aria-label="上移追加 Tag"' + (index === 0 ? ' disabled' : '') + '>↑</button>' +
            '<button type="button" class="icon-btn" data-action="move-tag-down" data-id="' + esc(tag.id) + '" title="下移" aria-label="下移追加 Tag"' + (index === state.tags.length - 1 ? ' disabled' : '') + '>↓</button>' +
            '<button type="button" class="icon-btn danger" data-action="remove-tag" data-id="' + esc(tag.id) + '" title="删除追加 Tag" aria-label="删除追加 Tag">✕</button>' +
          '</div>' +
        '</div>';
    }).join('');

    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">ENUM · TAG</div>' +
            '<h2>Tag 类型</h2>' +
            '<p class="hint">原生五项固定为 0–4，不允许改名、删除或调序；只允许在 <code>Void</code> 之后追加新 Tag，重名、C++ 关键字与原生名会被拦截。</p>' +
          '</div>' +
          '<button type="button" class="btn-add" data-action="add-tag">+ 添加 Tag</button>' +
        '</div>' +
        '<div class="fixed-list">' + nativeRows + '</div>' +
        '<div class="name-list">' +
          (customRows || '<div class="empty-hint">还没有追加 Tag，当前只有原生五项（Window / Scene / Component / Field / Void）。</div>') +
        '</div>' +
      '</section>';
  }

  function renderThemesCard(activeTheme) {
    var themeRows = state.themes.map(function (theme, index) {
      var path = 'theme:' + theme.id;
      var isActive = theme.id === activeTheme.id;
      var onlyOne = state.themes.length <= 1;
      return '' +
        '<div class="theme-row' + (isActive ? ' is-active' : '') + '" data-theme-row="' + esc(theme.id) + '">' +
          '<span class="enum-index" title="枚举值 ' + index + '">' + index + '</span>' +
          '<button type="button" class="theme-select" data-action="select-theme" data-id="' + esc(theme.id) + '" ' +
            'title="编辑此主题的配色" aria-label="编辑主题 ' + esc(theme.name) + ' 的配色" aria-pressed="' + (isActive ? 'true' : 'false') + '">' +
            '<span class="theme-dot" style="background: ' + esc(themeDotStyle(theme)) + '"></span>' +
          '</button>' +
          '<div class="field grow">' +
            '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
              'data-role="theme-name" data-id="' + esc(theme.id) + '" data-path="' + esc(path) + '" ' +
              'value="' + esc(theme.name) + '" placeholder="主题名" aria-label="主题名称">' +
            '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
          '</div>' +
          '<span class="count-badge" title="该主题包含的颜色数量">' + (state.colorKeys.length + 1) + ' 色</span>' +
          '<div class="row-actions">' +
            '<button type="button" class="icon-btn" data-action="move-theme-up" data-id="' + esc(theme.id) + '" title="上移" aria-label="上移主题"' + (index === 0 ? ' disabled' : '') + '>↑</button>' +
            '<button type="button" class="icon-btn" data-action="move-theme-down" data-id="' + esc(theme.id) + '" title="下移" aria-label="下移主题"' + (index === state.themes.length - 1 ? ' disabled' : '') + '>↓</button>' +
            '<button type="button" class="icon-btn danger" data-action="remove-theme" data-id="' + esc(theme.id) + '" title="' + (onlyOne ? '至少保留一个主题' : '删除主题') + '" aria-label="删除主题"' + (onlyOne ? ' disabled' : '') + '>✕</button>' +
          '</div>' +
        '</div>';
    }).join('');

    var currentIndex = state.themes.findIndex(function (t) {
      return t.id === state.initialThemeId;
    });
    if (currentIndex < 0) {
      currentIndex = 0;
      state.initialThemeId = state.themes[0].id;
    }
    var options = state.themes.map(function (theme) {
      return '<option value="' + esc(theme.id) + '"' +
        (theme.id === state.initialThemeId ? ' selected' : '') +
        ' data-theme-option="' + esc(theme.id) + '">' +
        esc(theme.name || '（未命名）') +
        '</option>';
    }).join('');

    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">ENUM · THEMEKEY</div>' +
            '<h2>主题</h2>' +
            '<p class="hint">主题顺序就是 <code>ThemeKey</code> 的顺序；点左侧色点切换正在编辑配色的主题。新增主题的所有颜色默认纯白 <code>0xFFFFFFFFu</code> 兜底。</p>' +
          '</div>' +
          '<button type="button" class="btn-add" data-action="add-theme">+ 添加主题</button>' +
        '</div>' +
        '<div class="name-list">' + themeRows + '</div>' +
        '<div class="initial-theme-row">' +
          '<div>' +
            '<div class="option-title"><code>_currentTheme</code><span class="opt-cn">启动时默认主题</span></div>' +
            '<div class="option-desc">生成 <code>inline static unsigned int _currentTheme = <span data-initial-index>' + currentIndex + '</span>;</code></div>' +
          '</div>' +
          '<select class="select" data-role="initial-theme" aria-label="启动时默认主题">' + options + '</select>' +
        '</div>' +
        '<div id="colorPanelHost">' + renderColorPanel(activeTheme) + '</div>' +
      '</section>';
  }

  function currentOutputDirectoryValue() {
    if (!state) {
      return '';
    }
    var raw = viewMode === 'asset' ? state.generateSourceDirectory : state.generateDirectory;
    return raw == null ? '' : String(raw).trim();
  }

  function outputDisplayPath() {
    var fileName = getActiveTarget().fileName;
    if (!state) {
      return fileName;
    }
    var dir = currentOutputDirectoryValue();
    if (!dir) {
      return fileName;
    }
    var sep = dir.indexOf('\\') !== -1 && dir.indexOf('/') === -1 ? '\\' : '/';
    if (dir === '.') {
      return '.' + sep + fileName;
    }
    return dir.replace(/[\\/]+$/, '') + sep + fileName;
  }

  function expectedOutputFolderName() {
    if (!state) {
      return '';
    }
    return folderNameOfDirectory(currentOutputDirectoryValue());
  }

  function currentOutputHandle() {
    if (!project) {
      return null;
    }
    return viewMode === 'asset' ? project.assetOutputHandle : project.outputHandle;
  }

  function outputBindingState() {
    if (!project) {
      return { text: '未打开项目', cls: '' };
    }
    if (project.error) {
      return { text: '配置有误', cls: 'is-readonly' };
    }
    if (!project.writable) {
      return { text: '只读载入 · 生成时会下载文件', cls: 'is-readonly' };
    }
    var handle = currentOutputHandle();
    if (handle) {
      return { text: '已绑定输出目录：' + handle.name, cls: 'is-bound' };
    }
    return {
      text: '尚未绑定输出目录（CXXCSS 之外的目录写入前需要授权）',
      cls: ''
    };
  }

  function sidebarOutputStateText() {
    if (!project) {
      return '等待打开项目';
    }
    if (project.error) {
      return '配置有误';
    }
    if (!project.writable) {
      return '只读 · 生成时下载';
    }
    var handle = currentOutputHandle();
    return handle ? '已绑定 ' + handle.name : '输出目录未绑定（生成时选择）';
  }

  function renderOutputCard() {
    var bind = outputBindingState();
    var canBind = !!(project && project.writable && typeof window.showDirectoryPicker === 'function');
    var bindDisabled = canBind ? '' : ' disabled title="当前为只读载入，浏览器无法写回输出目录"';
    var bindLabel = project && project.outputHandle ? '重新绑定' : '绑定输出目录';
    var displayPath = outputDisplayPath();
    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">PROJECT · OUTPUT</div>' +
            '<h2>项目输出</h2>' +
            '<p class="hint">写入 <code>config.json</code> 的 <code>generate.directory</code> 是生成物输出目录（相对 CXXCSS 文件夹）。当前输出：<code>' + esc(getActiveTarget().fileName) + '</code>。</p>' +
          '</div>' +
          '<div class="card-head-actions">' +
            '<button type="button" class="btn-add" data-action="reload-project" title="重新从文件夹读取 config.json 与组件目录">重新读取</button>' +
            '<button type="button" class="btn-add" data-action="reset-default-config" title="恢复为当前 InkingConfig.h 的默认内容">恢复默认内容</button>' +
          '</div>' +
        '</div>' +
        '<div class="output-path-row">' +
          '<label class="output-path-field">' +
            '<span class="output-path-label"><code>generate.directory</code><span>输出目录</span></span>' +
            '<input class="text-input output-path-input" type="text" spellcheck="false" autocomplete="off" ' +
              'data-role="generate-directory" data-path="generate.directory" ' +
              'value="' + esc(state.generateDirectory) + '" placeholder="../include" aria-label="生成物输出目录">' +
            '<span class="field-error" data-error-for="generate.directory"></span>' +
          '</label>' +
          '<div class="output-path-result">' +
            '<span class="output-path-label"><span>完整输出路径</span></span>' +
            '<span class="output-path-result-value" data-output-path title="' + esc(displayPath) + '">' + esc(displayPath) + '</span>' +
          '</div>' +
        '</div>' +
        '<div class="output-bind-row">' +
          '<span class="output-bind-status' + (bind.cls ? ' ' + bind.cls : '') + '" id="outputBindStatus">' + esc(bind.text) + '</span>' +
          '<div class="output-bind-actions">' +
            '<button type="button" class="btn-add" data-action="bind-output"' + bindDisabled + '>' + bindLabel + '</button>' +
          '</div>' +
        '</div>' +
      '</section>';
  }

  function renderSizeCard() {
    var width = state.options.designWidth;
    var height = state.options.designHeight;
    var presets = [
      { w: 1080, h: 720 },
      { w: 1280, h: 720 },
      { w: 1920, h: 1080 },
      { w: 2560, h: 1440 }
    ];
    var presetButtons = presets.map(function (preset) {
      var current = width === preset.w && height === preset.h;
      return '<button type="button" class="preset-btn' + (current ? ' is-current' : '') + '" ' +
        'data-action="apply-size-preset" data-width="' + preset.w + '" data-height="' + preset.h + '" ' +
        'title="应用 ' + preset.w + ' × ' + preset.h + '">' + preset.w + ' × ' + preset.h + '</button>';
    }).join('');

    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">DESIGN CANVAS</div>' +
            '<h2>设计尺寸</h2>' +
            '<p class="hint">生成 <code>GetDesignWidth()</code> / <code>GetDesignHeight()</code>；取值为 1–16384 的整数，写入私有常量 <code>_designWidth</code> / <code>_designHeight</code>。</p>' +
          '</div>' +
        '</div>' +
        '<div class="size-grid">' +
          '<label class="size-field">' +
            '<span class="size-label"><code>GetDesignWidth()</code><span>设计宽度</span></span>' +
            '<span class="size-input-wrap">' +
              '<input class="size-input" type="number" min="1" max="16384" step="1" inputmode="numeric" ' +
                'data-role="design-size" data-option="designWidth" data-path="designWidth" ' +
                'value="' + esc(String(width)) + '" aria-label="设计宽度">' +
              '<span class="size-unit">px</span>' +
            '</span>' +
            '<span class="field-error" data-error-for="designWidth"></span>' +
          '</label>' +
          '<span class="size-times" aria-hidden="true">×</span>' +
          '<label class="size-field">' +
            '<span class="size-label"><code>GetDesignHeight()</code><span>设计高度</span></span>' +
            '<span class="size-input-wrap">' +
              '<input class="size-input" type="number" min="1" max="16384" step="1" inputmode="numeric" ' +
                'data-role="design-size" data-option="designHeight" data-path="designHeight" ' +
                'value="' + esc(String(height)) + '" aria-label="设计高度">' +
              '<span class="size-unit">px</span>' +
            '</span>' +
            '<span class="field-error" data-error-for="designHeight"></span>' +
          '</label>' +
        '</div>' +
        '<div class="preset-row">' +
          '<span class="preset-label">常用预设</span>' +
          presetButtons +
          '<button type="button" class="preset-btn swap" data-action="swap-size" title="交换宽度与高度">交换宽高</button>' +
        '</div>' +
      '</section>';
  }

  function renderZoomCard() {
    var rows = state.zoomLevels.map(function (level, index) {
      var path = 'zoomLevel:' + level.id;
      return '' +
        '<div class="name-row">' +
          '<span class="enum-index" title="缩放档位 ' + (index + 1) + '">' + (index + 1) + '</span>' +
          '<div class="field grow">' +
            '<input class="text-input" type="text" inputmode="decimal" spellcheck="false" autocomplete="off" ' +
              'data-role="zoom-level" data-id="' + esc(level.id) + '" data-path="' + esc(path) + '" ' +
              'value="' + esc(formatZoomInput(level.value)) + '" placeholder="0.25 – 4.0" aria-label="缩放档位">' +
            '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
          '</div>' +
          '<div class="row-actions">' +
            '<button type="button" class="icon-btn danger" data-action="remove-zoom-level" data-id="' + esc(level.id) + '" title="删除缩放档位" aria-label="删除缩放档位">✕</button>' +
          '</div>' +
        '</div>';
    }).join('');

    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">WINDOW · ZOOM</div>' +
            '<h2>缩放档位</h2>' +
            '<p class="hint">自定义缩放候选档位，取值 <code>0.25–4.0</code>，数量不限；留空时生成 <code>_zoomLevels[1] = {0.0f}</code>、<code>_zoomLevelCount = 0</code>。生成时自动去重并升序排列。</p>' +
          '</div>' +
          '<button type="button" class="btn-add" data-action="add-zoom-level">+ 添加档位</button>' +
        '</div>' +
        '<div class="name-list">' +
          (rows || '<div class="empty-hint">还没有自定义缩放档位，生成默认占位值 0.0f，档位数量为 0。</div>') +
        '</div>' +
      '</section>';
  }

  function renderOptionsCard() {
    var backdropHex = Gen.normalizeColor(state.options.backdrop) || 'FF000000';

    function boolRow(option, cn, description) {
      var value = !!state.options[option];
      return '' +
        '<div class="option-row">' +
          '<div class="option-meta">' +
            '<div class="option-title"><code>' + option + '</code><span class="opt-cn">' + cn + '</span></div>' +
            '<div class="option-desc">' + description + '</div>' +
          '</div>' +
          '<div class="segmented" role="radiogroup" aria-label="' + option + '">' +
            '<label class="seg-option">' +
              '<input type="radio" name="opt-' + option + '" value="false" data-role="option-radio" data-option="' + option + '"' + (!value ? ' checked' : '') + '>' +
              '<span>false</span>' +
            '</label>' +
            '<label class="seg-option">' +
              '<input type="radio" name="opt-' + option + '" value="true" data-role="option-radio" data-option="' + option + '"' + (value ? ' checked' : '') + '>' +
              '<span>true</span>' +
            '</label>' +
          '</div>' +
        '</div>';
    }

    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">WINDOW &amp; RUNTIME</div>' +
            '<h2>窗口与运行选项</h2>' +
            '<p class="hint">布尔项用单选，<code>backdrop</code> 用颜色选择；都会写入 <code>InkingConfig</code> 的私有常量区。</p>' +
          '</div>' +
        '</div>' +
        '<div class="option-list">' +
          boolRow('borderless', '窗口是否有边框', '生成 <code>static constexpr bool borderless = ...;</code>') +
          boolRow('transparent', '窗口是否透明（没有最底层颜色）', '生成 <code>static constexpr bool transparent = ...;</code>') +
          boolRow('roundedCorners', '窗口是否要有圆角', '生成 <code>static constexpr bool roundedCorners = ...;</code>') +
          boolRow('isFullScreen', '是否启动即全屏', '生成 <code>static constexpr bool isFullScreen = ...;</code>') +
          boolRow('alwaysOnTop', '窗口是否总是置顶', '生成 <code>static constexpr bool alwaysOnTop = ...;</code>') +
          '<div class="option-row">' +
            '<div class="option-meta">' +
              '<div class="option-title"><code>backdrop</code><span class="opt-cn">letterbox 的留白颜色（默认纯黑不透明）</span></div>' +
              '<div class="option-desc">生成 <code>static constexpr unsigned int backdrop = 0xAARRGGBBu;</code></div>' +
            '</div>' +
            '<div class="backdrop-control">' +
              '<div class="color-controls">' +
                '<label class="color-picker" title="选择 RGB 颜色（透明度请改右侧 AARRGGBB）">' +
                  '<span class="swatch">' +
                    '<span class="swatch-fill" data-color-swatch data-path="backdrop" style="background-color: ' + cssRgba(backdropHex) + '"></span>' +
                  '</span>' +
                  '<input type="color" data-role="color-picker" data-path="backdrop" value="#' + backdropHex.slice(2).toLowerCase() + '" aria-label="backdrop 的 RGB 颜色">' +
                '</label>' +
                '<div class="hex-field">' +
                  '<span class="hex-affix">0x</span>' +
                  '<input type="text" class="hex-input" data-role="hex-input" data-path="backdrop" value="' + esc(backdropHex) + '" maxlength="10" spellcheck="false" autocomplete="off" aria-label="backdrop 的 AARRGGBB 色值">' +
                  '<span class="hex-affix">u</span>' +
                '</div>' +
              '</div>' +
              '<div class="field-error" data-error-for="backdrop"></div>' +
            '</div>' +
          '</div>' +
        '</div>' +
      '</section>';
  }

  function renderAssetCard() {
    var encryptionOptions = Gen.ENCRYPTION_METHODS.map(function (method) {
      return '<option value="' + esc(method.id) + '"' +
        (state.assetEncryption === method.id ? ' selected' : '') + '>' +
        esc(method.id) + '</option>';
    }).join('');

    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">ASSET &amp; ENCRYPTION</div>' +
            '<h2>资源与加密</h2>' +
            '<p class="hint"><code>ProjectAssetPath</code> 是项目资源位置（默认 <code>CXXCSS/Asset</code>，可填相对项目的路径或本机绝对路径），仅供 Golden 后续使用、运行时项目不读取；<code>AssetPath</code> 是相对 exe 所在目录的运行期资源目录；加密方式只能从支持的枚举中选择，目前只有 <code>none</code>。</p>' +
          '</div>' +
        '</div>' +
        '<div class="option-list">' +
          '<div class="option-row">' +
            '<div class="option-meta">' +
              '<div class="option-title"><code>projectAssetPath</code><span class="opt-cn">项目资源位置（默认 CXXCSS 下的 Asset 文件夹）</span></div>' +
              '<div class="option-desc">生成 <code>ProjectAssetPath()</code> / <code>_projectAssetPath</code>；用户显式指定的本机资源位置，Golden 后续会用到，运行时项目不读取。可填相对 CXXCSS 的路径或本机绝对路径。</div>' +
            '</div>' +
            '<div class="asset-control">' +
              '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                'data-role="project-asset-path" data-path="projectAssetPath" ' +
                'value="' + esc(state.projectAssetPath) + '" placeholder="Asset（默认 CXXCSS 下的 Asset，或 /path/to/assets、D:\\assets）" aria-label="项目资源位置">' +
              '<div class="field-error" data-error-for="projectAssetPath"></div>' +
            '</div>' +
          '</div>' +
          '<div class="option-row">' +
            '<div class="option-meta">' +
              '<div class="option-title"><code>assetPath</code><span class="opt-cn">运行期资源目录（相对 exe 目录，默认 Asset）</span></div>' +
              '<div class="option-desc">生成 <code>AssetPath()</code> / <code>_assetPath</code>；项目实际运行时使用。</div>' +
            '</div>' +
            '<div class="asset-control">' +
              '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                'data-role="asset-path" data-path="assetPath" ' +
                'value="' + esc(state.assetPath) + '" placeholder="Asset" aria-label="运行期资源相对路径">' +
              '<div class="field-error" data-error-for="assetPath"></div>' +
            '</div>' +
          '</div>' +
          '<div class="option-row">' +
            '<div class="option-meta">' +
              '<div class="option-title"><code>assetEncryption</code><span class="opt-cn">资源加密方式（目前仅 none）</span></div>' +
              '<div class="option-desc">生成 <code>AssetEncryption()</code> / <code>_assetEncryption</code>；只能从支持的加密方式中选择。</div>' +
            '</div>' +
            '<div class="asset-control">' +
              '<select class="select" data-role="asset-encryption" data-path="assetEncryption" aria-label="资源加密方式">' + encryptionOptions + '</select>' +
              '<div class="field-error" data-error-for="assetEncryption"></div>' +
            '</div>' +
          '</div>' +
        '</div>' +
      '</section>';
  }

  function renderAssetLibraryCard() {
    var assets = assetState && Array.isArray(assetState.assets) ? assetState.assets : [];
    var canImport = !!(project && project.writable);
    var importDisabled = canImport ? '' : ' disabled title="只读模式无法导入资源（无法写入 Asset 文件夹）"';
    var rows = assets.map(function (entry) {
      var selected = !!(assetPreview && assetPreview.key === entry.key);
      return '' +
        '<div class="asset-row' + (selected ? ' is-selected' : '') + '" data-asset-row="' + esc(entry.key) + '">' +
          '<span class="asset-id" title="资源编号">#' + esc(String(entry.assetId)) + '</span>' +
          '<span class="asset-name" title="' + esc(entry.name) + '"><code>' + esc(entry.name) + '</code></span>' +
          '<input class="text-input asset-remarks-input" type="text" spellcheck="false" autocomplete="off" ' +
            'data-role="asset-remarks" data-id="' + esc(entry.key) + '" ' +
            'value="' + esc(entry.remarks) + '" placeholder="资源备注" aria-label="' + esc(entry.name) + ' 的备注">' +
          '<span class="asset-row-actions">' +
            '<button type="button" class="asset-view-btn" data-action="view-asset" data-id="' + esc(entry.key) + '" title="查看这个资源">查看</button>' +
            '<button type="button" class="asset-remove-btn" data-action="remove-asset" data-id="' + esc(entry.key) + '" title="从资源库移除（不删除 Asset 里的文件）">移除</button>' +
          '</span>' +
          '<div class="field-error asset-row-error" data-error-for="asset:' + esc(entry.key) + '"></div>' +
        '</div>';
    }).join('');
    var listHtml = rows || '<div class="asset-empty">还没有资源。选择「导入资源」把文件放进 <code>Asset/</code> 并登记编号。</div>';

    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">ASSET LIBRARY</div>' +
            '<h2>资源库</h2>' +
            '<p class="hint"><code>AssetLibrary.json</code> 是本项目资源的唯一真相源：每项记录资源编号、资源名称（相对 <code>Asset/</code> 的路径）与备注，并据此生成 <code>src/asset/InkingAssetLibrary.cpp</code>。点「查看」可预览 <code>Asset/</code> 里对应的文件。</p>' +
          '</div>' +
        '</div>' +
        '<div class="asset-import-row">' +
          '<label class="asset-import-field">' +
            '<span class="asset-import-label">子文件夹（可选）</span>' +
            '<input class="text-input" type="text" spellcheck="false" autocomplete="off" data-role="asset-import-subfolder" placeholder="如 Icon；留空表示 Asset 根目录" aria-label="导入到的子文件夹">' +
          '</label>' +
          '<label class="asset-import-field">' +
            '<span class="asset-import-label">备注（可选）</span>' +
            '<input class="text-input" type="text" spellcheck="false" autocomplete="off" data-role="asset-import-remarks" placeholder="导入后可逐条修改" aria-label="本次导入的备注">' +
          '</label>' +
          '<button type="button" class="btn-add" data-action="import-asset"' + importDisabled + ' title="选择文件导入到 Asset/ 并自动分配不重复编号">导入资源</button>' +
        '</div>' +
        '<div class="asset-list">' + listHtml + '</div>' +
        '<section class="asset-preview-panel" data-asset-preview></section>' +
        '<div class="local-note">名称 = 子文件夹 + 文件名；编号自动分配且不重复；移除条目只改 <code>AssetLibrary.json</code>，不会删除 <code>Asset/</code> 里的文件。</div>' +
      '</section>';
  }

  function renderAssetOutputCard() {
    var bind = outputBindingState();
    var canBind = !!(project && project.writable && typeof window.showDirectoryPicker === 'function');
    var bindDisabled = canBind ? '' : ' disabled title="当前为只读载入，浏览器无法写回输出目录"';
    var bindLabel = project && project.assetOutputHandle ? '重新绑定' : '绑定输出目录';
    var displayPath = outputDisplayPath();
    return '' +
      '<section class="card">' +
        '<div class="card-head">' +
          '<div>' +
            '<div class="eyebrow">PROJECT · ASSET OUTPUT</div>' +
            '<h2>资源库输出</h2>' +
            '<p class="hint">写入 <code>config.json</code> 的 <code>generate.sourceDirectory</code> 是 C++ 源文件输出目录（相对 CXXCSS 文件夹）。当前输出：<code>InkingAssetLibrary.cpp</code>。</p>' +
          '</div>' +
          '<div class="card-head-actions">' +
            '<button type="button" class="btn-add" data-action="reload-project" title="重新从文件夹读取配置文件">重新读取</button>' +
          '</div>' +
        '</div>' +
        '<div class="output-path-row">' +
          '<label class="output-path-field">' +
            '<span class="output-path-label"><code>generate.sourceDirectory</code><span>源文件输出目录</span></span>' +
            '<input class="text-input output-path-input" type="text" spellcheck="false" autocomplete="off" ' +
              'data-role="generate-source-directory" data-path="generate.sourceDirectory" ' +
              'value="' + esc(state.generateSourceDirectory) + '" placeholder="../src/asset" aria-label="源文件输出目录">' +
            '<span class="field-error" data-error-for="generate.sourceDirectory"></span>' +
          '</label>' +
          '<div class="output-path-result">' +
            '<span class="output-path-label"><span>完整输出路径</span></span>' +
            '<span class="output-path-result-value" data-output-path title="' + esc(displayPath) + '">' + esc(displayPath) + '</span>' +
          '</div>' +
        '</div>' +
        '<div class="output-bind-row">' +
          '<span class="output-bind-status' + (bind.cls ? ' ' + bind.cls : '') + '" id="outputBindStatus">' + esc(bind.text) + '</span>' +
          '<div class="output-bind-actions">' +
            '<button type="button" class="btn-add" data-action="bind-output"' + bindDisabled + '>' + bindLabel + '</button>' +
          '</div>' +
        '</div>' +
      '</section>';
  }

  function renderEditor() {
    var scrollTop = editorPane.scrollTop;
    if (viewMode === 'asset') {
      editorRoot.innerHTML = [
        renderAssetLibraryCard(),
        renderAssetOutputCard(),
        '<div class="local-note">资源库写回 <code>AssetLibrary.json</code> · 生成物写入源文件输出目录或下载</div>'
      ].join('');
      editorPane.scrollTop = scrollTop;
      syncAssetPreviewPanel();
      syncProjectChrome();
      syncOutputPathDisplays();
      refreshDerived();
      return;
    }
    var activeTheme = getActiveTheme();
    editorRoot.innerHTML = [
      renderOutputCard(),
      renderColorKeysCard(),
      renderThemesCard(activeTheme),
      renderSizeCard(),
      renderZoomCard(),
      renderOptionsCard(),
      renderAssetCard(),
      renderTagsCard(),
      '<div class="local-note">项目配置写回 <code>config.json</code> · InkingConfig 写回 <code>InkingConfig.json</code> · 生成物写入输出目录或下载</div>'
    ].join('');
    editorPane.scrollTop = scrollTop;
    syncProjectChrome();
    syncOutputPathDisplays();
    refreshDerived();
  }

  /* ---------- C++ syntax highlighting ---------- */

  var HL_KEYWORDS = new Set([
    'pragma', 'once', 'static_assert', 'enum', 'class', 'struct', 'public',
    'private', 'const', 'constexpr', 'static', 'inline', 'unsigned', 'int',
    'bool', 'noexcept', 'return', 'if', 'false', 'true', 'sizeof'
  ]);
  var HL_TOKEN_RE = /(\/\/[^\n]*)|("(?:[^"\\]|\\.)*")|(0x[0-9A-Fa-f]+u?)|(#[A-Za-z]+)|([A-Za-z_][A-Za-z0-9_]*)|(\d+)/g;

  function highlightLine(line) {
    var out = '';
    var last = 0;
    var match;
    HL_TOKEN_RE.lastIndex = 0;
    while ((match = HL_TOKEN_RE.exec(line))) {
      out += esc(line.slice(last, match.index));
      var token = match[0];
      if (match[1]) {
        out += '<span class="tok-comment">' + esc(token) + '</span>';
      } else if (match[2]) {
        out += '<span class="tok-string">' + esc(token) + '</span>';
      } else if (match[3]) {
        out += '<span class="tok-number">' + esc(token) + '</span>';
      } else if (match[4]) {
        out += '<span class="tok-keyword">' + esc(token) + '</span>';
      } else if (match[5]) {
        if (HL_KEYWORDS.has(token)) {
          out += '<span class="tok-keyword">' + esc(token) + '</span>';
        } else if (/^[A-Z]/.test(token)) {
          out += '<span class="tok-type">' + esc(token) + '</span>';
        } else {
          out += esc(token);
        }
      } else {
        out += esc(token);
      }
      last = HL_TOKEN_RE.lastIndex;
    }
    out += esc(line.slice(last));
    return out;
  }

  function highlightCpp(code) {
    var lines = code.replace(/\n$/, '').split('\n');
    return lines.map(function (line) {
      return '<span class="code-line">' + highlightLine(line) + '</span>';
    }).join('');
  }

  /* ---------- Validation / preview ---------- */

  function applyFieldErrors(fieldErrors) {
    editorRoot.querySelectorAll('.is-invalid').forEach(function (el) {
      el.classList.remove('is-invalid');
    });
    editorRoot.querySelectorAll('.field-error').forEach(function (el) {
      el.textContent = '';
    });
    fieldErrors.forEach(function (message, path) {
      editorRoot.querySelectorAll('[data-path]').forEach(function (el) {
        if (el.dataset.path === path) {
          el.classList.add('is-invalid');
        }
      });
      editorRoot.querySelectorAll('[data-error-for]').forEach(function (el) {
        if (el.dataset.errorFor === path) {
          el.textContent = message;
        }
      });
    });
  }

  function renderErrorBanner(errors) {
    errorBanner.textContent = '';
    if (errors.length === 0) {
      errorBanner.hidden = true;
      return;
    }
    errorBanner.hidden = false;
    var title = document.createElement('div');
    title.className = 'error-banner-title';
    title.textContent = '有 ' + errors.length + ' 处需要修正后才能复制或下载：';
    errorBanner.appendChild(title);

    var list = document.createElement('ul');
    errors.slice(0, 6).forEach(function (err) {
      var li = document.createElement('li');
      var label = err.domPath ? describeDomPath(err.domPath) : '';
      li.textContent = (label ? label + '：' : '') + err.message;
      list.appendChild(li);
    });
    if (errors.length > 6) {
      var more = document.createElement('li');
      more.textContent = '……还有 ' + (errors.length - 6) + ' 处';
      list.appendChild(more);
    }
    errorBanner.appendChild(list);
  }

  function renderPreview(isValid) {
    var code = lastValidCode;
    if (!code) {
      codePreview.innerHTML = highlightCpp('// 修正左侧配置错误后将在此生成代码');
      codeWrap.classList.add('is-stale');
    } else {
      codePreview.innerHTML = highlightCpp(code);
      codeWrap.classList.toggle('is-stale', !isValid);
    }

    if (isValid) {
      previewStatus.className = 'preview-status is-ok';
      previewStatus.textContent = '已同步';
    } else {
      previewStatus.className = 'preview-status is-error';
      previewStatus.textContent = currentErrors.length + ' 处错误';
    }

    if (code) {
      var lineCount = code.replace(/\n$/, '').split('\n').length;
      var byteCount = new TextEncoder().encode(code).length;
      codeStats.textContent = (isValid ? '' : '上次有效 · ') + lineCount + ' 行 · ' + byteCount + ' 字节';
    } else {
      codeStats.textContent = '等待有效配置';
    }
  }

  function generateDirectoryError() {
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

  function generateSourceDirectoryError() {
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

  function mapAssetErrorPath(path) {
    var match = /^assets\[(\d+)\]/.exec(path);
    if (match) {
      var entry = assetState && assetState.assets[parseInt(match[1], 10)];
      return entry ? 'asset:' + entry.key : null;
    }
    if (path === 'assets') {
      return 'assets';
    }
    return null;
  }

  // 另一个视图是否存在阻塞错误：保存前必须两边都有效，避免把一个视图的错误配置写出去
  function otherViewBlockingError() {
    if (!project || project.error) {
      return false;
    }
    if (viewMode === 'asset') {
      if (!state) {
        return false;
      }
      return !Gen.build(toSpec()).ok || !!generateDirectoryError() || !!generateSourceDirectoryError();
    }
    var assetResult = AssetGen.build({
      assets: assetState && Array.isArray(assetState.assets) ? assetState.assets : []
    });
    return !assetResult.ok || !!generateSourceDirectoryError() || !!generateDirectoryError();
  }

  function refreshAssetView() {
    if (!assetState) {
      assetState = makeDefaultAssetState();
    }
    var result = AssetGen.build(buildAssetView());
    var errors = [];
    if (!result.ok) {
      result.errors.forEach(function (err) {
        errors.push({ domPath: mapAssetErrorPath(err.path), message: err.message });
      });
    }
    var sourceDirError = generateSourceDirectoryError();
    if (sourceDirError) {
      errors.push({ domPath: 'generate.sourceDirectory', message: sourceDirError });
    }
    draftErrors.forEach(function (message, domPath) {
      if (!errors.some(function (e) { return e.domPath === domPath; })) {
        errors.push({ domPath: domPath, message: message });
      }
    });

    if (result.ok && errors.length === 0) {
      lastValidCode = result.code;
    }

    currentErrors = errors;
    hasBlockingErrors = errors.length > 0;

    var fieldErrors = new Map();
    errors.forEach(function (err) {
      if (err.domPath && !fieldErrors.has(err.domPath)) {
        fieldErrors.set(err.domPath, err.message);
      }
    });

    applyFieldErrors(fieldErrors);
    renderErrorBanner(errors);
    renderPreview(errors.length === 0);
    syncActionState(errors.length === 0);

    if (project.writable && project.dirty && !hasBlockingErrors && !project.saving) {
      scheduleAutoSave();
    }
  }

  function syncActionState(isValid) {
    var target = getActiveTarget();
    var loaded = !!project && !project.error;
    var valid = loaded && !!isValid;

    openProjectBtn.disabled = false;
    sidebarOpenBtn.disabled = false;
    downloadBtn.disabled = !valid;
    copyBtn.disabled = !valid;
    generateBtn.disabled = !valid;
    if (generateLabelEl) {
      generateLabelEl.textContent = '生成 ' + target.fileName;
    }

    if (!project) {
      saveConfigBtn.disabled = true;
      saveConfigLabelEl.textContent = '保存配置';
      saveConfigBtn.title = '先打开 CXXCSS 文件夹';
    } else if (project.error) {
      saveConfigBtn.disabled = true;
      saveConfigLabelEl.textContent = project.writable ? '保存配置' : '导出配置';
      saveConfigBtn.title = 'config.json 读取失败，修正后重新读取';
    } else if (!project.writable) {
      saveConfigLabelEl.textContent = '导出配置';
      saveConfigBtn.disabled = !valid;
      saveConfigBtn.title = valid
        ? '下载当前 config.json（只读模式无法写回文件夹）'
        : '请先修正配置错误';
    } else {
      saveConfigLabelEl.textContent = project.saving ? '保存中…' : '保存配置';
      saveConfigBtn.disabled = !valid || project.saving;
      saveConfigBtn.title = valid
        ? '保存 config.json 与 InkingConfig.json（Ctrl/⌘ + S）'
        : '请先修正配置错误';
    }

    if (!valid) {
      generateBtn.title = '请先打开 CXXCSS 项目并修正配置错误';
    } else if (project.writable && typeof window.showDirectoryPicker === 'function') {
      generateBtn.title = '生成并写入 ' + outputDisplayPath();
    } else {
      generateBtn.title = '生成 ' + target.fileName + ' 并下载';
    }
    downloadBtn.title = valid ? '仅下载 ' + target.fileName + '（不写回项目）' : '请先修正配置错误';
    copyBtn.title = valid ? '复制生成的代码' : '请先修正配置错误';

    syncOutputPathDisplays();
    syncOutputBindingUI();
    updateProjectStatus();
  }

  function refreshDerived() {
    if (!state || !project || project.error) {
      return;
    }
    if (viewMode === 'asset') {
      refreshAssetView();
      return;
    }
    var spec = toSpec();
    var result = Gen.build(spec);
    var errors = [];

    if (!result.ok) {
      result.errors.forEach(function (err) {
        errors.push({ domPath: mapErrorPath(err.path), message: err.message });
      });
    }
    var dirError = generateDirectoryError();
    if (dirError) {
      errors.push({ domPath: 'generate.directory', message: dirError });
    }
    draftErrors.forEach(function (message, domPath) {
      if (!errors.some(function (e) { return e.domPath === domPath; })) {
        errors.push({ domPath: domPath, message: message });
      }
    });

    if (result.ok && errors.length === 0) {
      lastValidCode = result.code;
    }

    currentErrors = errors;
    hasBlockingErrors = errors.length > 0;

    var fieldErrors = new Map();
    errors.forEach(function (err) {
      if (err.domPath && !fieldErrors.has(err.domPath)) {
        fieldErrors.set(err.domPath, err.message);
      }
    });

    applyFieldErrors(fieldErrors);
    renderErrorBanner(errors);
    renderPreview(errors.length === 0);
    syncActionState(errors.length === 0);

    if (project.writable && project.dirty && !hasBlockingErrors && !project.saving) {
      scheduleAutoSave();
    }
  }

  /* ---------- Targeted DOM sync ---------- */

  function syncColorKeyLabels() {
    editorRoot.querySelectorAll('[data-color-label]').forEach(function (el) {
      var key = getColorKeyById(el.dataset.colorLabel);
      if (key) {
        el.textContent = key.name.trim() ? key.name : '（未命名）';
      }
    });
  }

  function syncInitialThemeDisplay() {
    var index = Math.max(0, state.themes.findIndex(function (t) {
      return t.id === state.initialThemeId;
    }));
    editorRoot.querySelectorAll('[data-initial-index]').forEach(function (el) {
      el.textContent = String(index);
    });
  }

  function syncThemeLabels(themeId) {
    var theme = getThemeById(themeId);
    if (!theme) {
      return;
    }
    var label = theme.name.trim() ? theme.name : '（未命名）';
    editorRoot.querySelectorAll('[data-active-theme-label]').forEach(function (el) {
      if (el.dataset.activeThemeLabel === themeId) {
        el.textContent = label;
      }
    });
    editorRoot.querySelectorAll('[data-theme-option]').forEach(function (el) {
      if (el.dataset.themeOption === themeId) {
        el.textContent = label;
      }
    });
  }

  function syncColorVisual(path, includeHexInput) {
    var color = Gen.normalizeColor(getColorByPath(path));
    if (!color) {
      return;
    }
    editorRoot.querySelectorAll('[data-color-swatch]').forEach(function (el) {
      if (el.dataset.path === path) {
        el.style.backgroundColor = cssRgba(color);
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
    var active = getActiveTheme();
    editorRoot.querySelectorAll('[data-theme-row]').forEach(function (row) {
      var id = row.dataset.themeRow;
      var isActive = id === active.id;
      row.classList.toggle('is-active', isActive);
      var button = row.querySelector('[data-action="select-theme"]');
      if (button) {
        button.setAttribute('aria-pressed', isActive ? 'true' : 'false');
        var theme = getThemeById(id);
        if (theme) {
          button.setAttribute('aria-label', '编辑主题 ' + theme.name + ' 的配色');
        }
      }
    });
    var host = document.getElementById('colorPanelHost');
    if (host) {
      host.innerHTML = renderColorPanel(active);
    }
    refreshDerived();
  }

  function selectTheme(id) {
    if (state.activeThemeId === id || !getThemeById(id)) {
      return;
    }
    draftErrors.clear();
    state.activeThemeId = id;
    saveState();
    syncActiveThemeUI();
  }

  function updateColorKeyName(id, value) {
    var key = getColorKeyById(id);
    if (!key) {
      return;
    }
    key.name = value;
    saveState();
    syncColorKeyLabels();
    refreshDerived();
  }

  function updateThemeName(id, value) {
    var theme = getThemeById(id);
    if (!theme) {
      return;
    }
    theme.name = value;
    saveState();
    syncThemeLabels(id);
    refreshDerived();
  }

  function updateTagName(id, value) {
    var tag = getTagById(id);
    if (!tag) {
      return;
    }
    tag.name = value;
    saveState();
    refreshDerived();
  }

  function folderNameOfDirectory(dir) {
    var parts = String(dir == null ? '' : dir).trim().replace(/\\/g, '/').split('/').filter(function (part) {
      return part && part !== '.' && part !== '..';
    });
    return parts.length > 0 ? parts[parts.length - 1] : '';
  }

  function clearOutputBindingIfMismatch() {
    if (!project || !state) {
      return;
    }
    var expected = folderNameOfDirectory(state.generateDirectory);
    if (project.outputHandle && expected && project.outputHandle.name !== expected) {
      project.outputHandle = null;
      syncOutputBindingUI();
      updateProjectStatus();
    }
  }

  function clearAssetOutputBindingIfMismatch() {
    if (!project || !state) {
      return;
    }
    var expected = folderNameOfDirectory(state.generateSourceDirectory);
    if (project.assetOutputHandle && expected && project.assetOutputHandle.name !== expected) {
      project.assetOutputHandle = null;
      syncOutputBindingUI();
      updateProjectStatus();
    }
  }

  function updateGenerateDirectory(value) {
    if (!state) {
      return;
    }
    state.generateDirectory = value;
    markDirty('config');
    clearOutputBindingIfMismatch();
    syncOutputPathDisplays();
    syncOutputBindingUI();
    refreshDerived();
  }

  function updateGenerateSourceDirectory(value) {
    if (!state) {
      return;
    }
    state.generateSourceDirectory = value;
    markDirty('config');
    clearAssetOutputBindingIfMismatch();
    syncOutputPathDisplays();
    syncOutputBindingUI();
    refreshDerived();
  }

  function focusPath(path, selectAll) {
    var target = null;
    editorRoot.querySelectorAll('[data-path]').forEach(function (el) {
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
    editorRoot.querySelectorAll('button[data-action]').forEach(function (button) {
      if (button.dataset.action === action && button.dataset.id === id) {
        target = button;
      }
    });
    if (target && !target.disabled) {
      target.focus();
    }
  }

  /* ---------- Structural actions ---------- */

  function handleAction(action, id, button) {
    if (action === 'apply-size-preset' && button) {
      var presetWidth = parseDesignSize(button.dataset.width || '');
      var presetHeight = parseDesignSize(button.dataset.height || '');
      if (presetWidth === null || presetHeight === null) {
        return;
      }
      state.options.designWidth = presetWidth;
      state.options.designHeight = presetHeight;
      draftErrors.delete('designWidth');
      draftErrors.delete('designHeight');
      saveState();
      renderEditor();
      return;
    }

    if (action === 'swap-size') {
      var oldWidth = state.options.designWidth;
      state.options.designWidth = state.options.designHeight;
      state.options.designHeight = oldWidth;
      draftErrors.delete('designWidth');
      draftErrors.delete('designHeight');
      saveState();
      renderEditor();
      return;
    }

    if (action === 'add-zoom-level') {
      var newZoomLevel = { id: uid('zl'), value: 1 };
      state.zoomLevels.push(newZoomLevel);
      draftErrors.clear();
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
      draftErrors.clear();
      saveState();
      renderEditor();
      return;
    }

    if (action === 'add-color-key') {
      var usedKeyNames = new Set(['Background', 'Count']);
      state.colorKeys.forEach(function (k) { usedKeyNames.add(k.name); });
      var newKey = { id: uid('ck'), name: uniqueName('NewColor', usedKeyNames) };
      state.colorKeys.push(newKey);
      state.themes.forEach(function (theme) {
        theme.colors[newKey.id] = 'FFFFFFFF';
      });
      draftErrors.clear();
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
      draftErrors.clear();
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
      draftErrors.clear();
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
      var newTheme = { id: uid('th'), name: uniqueName('NewTheme', usedThemeNames), colors: {} };
      newTheme.colors[BACKGROUND_KEY] = 'FFFFFFFF';
      state.colorKeys.forEach(function (k) {
        newTheme.colors[k.id] = 'FFFFFFFF';
      });
      state.themes.push(newTheme);
      state.activeThemeId = newTheme.id;
      draftErrors.clear();
      saveState();
      renderEditor();
      focusPath('theme:' + newTheme.id, true);
      return;
    }

    if (action === 'add-tag') {
      var usedTagNames = new Set(Gen.NATIVE_TAGS);
      state.tags.forEach(function (tag) { usedTagNames.add(tag.name); });
      var newTag = { id: uid('tg'), name: uniqueName('NewTag', usedTagNames) };
      state.tags.push(newTag);
      draftErrors.clear();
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
      draftErrors.clear();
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
      draftErrors.clear();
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
      draftErrors.clear();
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
      draftErrors.clear();
      saveState();
      renderEditor();
      focusAction(action, id);
      return;
    }
  }

  /* ---------- Asset library actions ---------- */

  function getAssetEntryByKey(key) {
    if (!assetState) {
      return null;
    }
    for (var i = 0; i < assetState.assets.length; i++) {
      if (assetState.assets[i].key === key) {
        return assetState.assets[i];
      }
    }
    return null;
  }

  function nextAssetId() {
    var max = 0;
    if (assetState) {
      assetState.assets.forEach(function (entry) {
        if (entry.assetId > max) {
          max = entry.assetId;
        }
      });
    }
    return max + 1;
  }

  function hasAssetName(name) {
    if (!assetState) {
      return false;
    }
    var normalized = Project.normalizeAssetName(name);
    return assetState.assets.some(function (entry) {
      return Project.normalizeAssetName(entry.name) === normalized;
    });
  }

  function updateAssetRemarks(el) {
    var entry = getAssetEntryByKey(el.dataset.id);
    if (!entry) {
      return;
    }
    if (entry.remarks === el.value) {
      return;
    }
    entry.remarks = el.value;
    markDirty('assets');
    refreshDerived();
  }

  async function ensureDirectoryPath(rootHandle, segments) {
    var cur = rootHandle;
    for (var i = 0; i < segments.length; i++) {
      cur = await cur.getDirectoryHandle(segments[i], { create: true });
    }
    return cur;
  }

  async function writeFileToHandle(dirHandle, fileName, blob) {
    var fileHandle = await dirHandle.getFileHandle(fileName, { create: true });
    var writable = await fileHandle.createWritable();
    try {
      await writable.write(blob);
      await writable.close();
    } catch (err) {
      try {
        await writable.abort();
      } catch (abortErr) {
        /* ignore */
      }
      throw err;
    }
  }

  function startAssetImport() {
    if (!project || project.error) {
      return;
    }
    if (!project.writable || project.kind !== 'fs') {
      toast('只读模式无法导入资源');
      return;
    }
    if (!assetImportInput) {
      return;
    }
    var subfolderInput = editorRoot.querySelector('[data-role="asset-import-subfolder"]');
    var remarksInput = editorRoot.querySelector('[data-role="asset-import-remarks"]');
    var subfolder = subfolderInput ? subfolderInput.value.trim() : '';
    var remarks = remarksInput ? remarksInput.value : '';
    if (subfolder !== '') {
      var folderError = Project.assetPathError(subfolder);
      if (folderError) {
        toast('子文件夹不合法：' + folderError);
        if (subfolderInput) {
          subfolderInput.focus();
        }
        return;
      }
    }
    if (/[\u0000-\u001f\u007f]/.test(remarks)) {
      toast('备注不能包含控制字符或换行');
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
    if (!project || !project.handle || !project.writable) {
      toast('当前无法写入 Asset 文件夹');
      return;
    }
    if (!assetState) {
      assetState = makeDefaultAssetState();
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
        var assetRoot = await ensureDirectoryPath(
          project.handle,
          [Project.DEFAULT_ASSET_FOLDER].concat(subfolder ? subfolder.split('/') : [])
        );
        await writeFileToHandle(assetRoot, file.name, file);
      } catch (err) {
        failed.push(file.name + '（写入失败：' + (err && err.message ? err.message : err) + '）');
        continue;
      }
      assetState.assets.push({
        key: uid('as'),
        assetId: id,
        name: name,
        remarks: pending.remarks
      });
      imported++;
    }

    if (imported > 0) {
      markDirty('assets');
      renderProjectTree();
      renderEditor();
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
    toast(parts.length > 0 ? parts.join('；') : '没有导入任何资源');
  }

  /* ---------- Asset preview ---------- */

  function formatAssetSize(bytes) {
    if (typeof bytes !== 'number' || !Number.isFinite(bytes) || bytes < 0) {
      return '';
    }
    if (bytes < 1024) {
      return bytes + ' B';
    }
    if (bytes < 1024 * 1024) {
      return (bytes / 1024).toFixed(1) + ' KB';
    }
    return (bytes / (1024 * 1024)).toFixed(2) + ' MB';
  }

  function isImageAssetName(name) {
    return /\.(png|jpe?g|gif|webp|bmp|svg|ico|avif)$/i.test(String(name));
  }

  function releaseAssetPreviewUrl() {
    if (assetPreviewUrl) {
      try {
        URL.revokeObjectURL(assetPreviewUrl);
      } catch (err) {
        /* ignore */
      }
      assetPreviewUrl = null;
    }
  }

  function resetAssetPreview() {
    assetPreviewToken++;
    releaseAssetPreviewUrl();
    assetPreview = null;
  }

  function closeAssetPreview() {
    resetAssetPreview();
    syncAssetPreviewPanel();
  }

  async function readAssetFile(name) {
    if (!project) {
      return null;
    }
    if (project.kind === 'fallback') {
      var fallbackFile = project.fallbackAssetFiles && project.fallbackAssetFiles.get(name);
      return fallbackFile || null;
    }
    if (!project.handle) {
      return null;
    }
    var parts = String(name).split('/');
    var dir = await project.handle.getDirectoryHandle(Project.DEFAULT_ASSET_FOLDER);
    for (var i = 0; i < parts.length - 1; i++) {
      dir = await dir.getDirectoryHandle(parts[i]);
    }
    var fileHandle = await dir.getFileHandle(parts[parts.length - 1]);
    return await fileHandle.getFile();
  }

  function assetPreviewInnerHTML() {
    var preview = assetPreview;
    if (!preview) {
      return '';
    }
    var head = '<div class="asset-preview-head">' +
      '<span class="asset-preview-title">资源预览</span>' +
      '<span class="asset-id">#' + esc(String(preview.assetId)) + '</span>' +
      '<code class="asset-preview-name">' + esc(preview.name) + '</code>' +
      '<button type="button" class="asset-remove-btn" data-action="close-asset-preview" title="关闭预览">关闭</button>' +
      '</div>';
    if (preview.status === 'loading') {
      return head + '<div class="asset-preview-body"><div class="asset-preview-hint">正在读取资源…</div></div>';
    }
    if (preview.status === 'error') {
      return head + '<div class="asset-preview-body"><div class="asset-preview-hint is-error">' + esc(preview.error) + '</div></div>';
    }
    var meta = '<div class="asset-preview-meta">' +
      (preview.size != null ? '<span>文件大小：' + esc(formatAssetSize(preview.size)) + '</span>' : '') +
      (preview.mime ? '<span>类型：' + esc(preview.mime) + '</span>' : '') +
      (preview.isImage ? '<span data-asset-preview-dims></span>' : '') +
      '</div>';
    if (preview.isImage) {
      if (!preview.url) {
        return head + '<div class="asset-preview-body"><div class="asset-preview-hint is-error">浏览器未能生成预览地址</div></div>';
      }
      return head + '<div class="asset-preview-body">' +
        '<img class="asset-preview-img" src="' + esc(preview.url) + '" alt="' + esc(preview.name) + '" data-asset-preview-img>' +
        '<div class="asset-preview-meta-wrap">' + meta + '</div>' +
        '</div>';
    }
    return head + '<div class="asset-preview-body">' +
      '<div class="asset-preview-filemark" aria-hidden="true">FILE</div>' +
      '<div class="asset-preview-meta-wrap">' + meta +
      '<div class="asset-preview-hint">非图片资源，无法内嵌预览；可下载后查看。</div>' +
      (preview.url
        ? '<a class="asset-preview-link" href="' + esc(preview.url) + '" download="' + esc(preview.name.split('/').pop()) + '">下载该资源文件</a>'
        : '') +
      '</div></div>';
  }

  function syncAssetPreviewPanel() {
    var host = editorRoot.querySelector('[data-asset-preview]');
    if (!host) {
      return;
    }
    host.innerHTML = assetPreviewInnerHTML();
    editorRoot.querySelectorAll('[data-asset-row]').forEach(function (row) {
      row.classList.toggle('is-selected', !!(assetPreview && row.dataset.assetRow === assetPreview.key));
    });
    var img = host.querySelector('[data-asset-preview-img]');
    if (img) {
      img.addEventListener('load', function () {
        if (!assetPreview) {
          return;
        }
        var dims = host.querySelector('[data-asset-preview-dims]');
        if (dims) {
          dims.textContent = '像素尺寸：' + img.naturalWidth + ' × ' + img.naturalHeight;
        }
      });
    }
  }

  async function viewAssetEntry(key) {
    var entry = getAssetEntryByKey(key);
    if (!entry) {
      return;
    }
    var token = ++assetPreviewToken;
    releaseAssetPreviewUrl();
    var name = entry.name;
    var image = isImageAssetName(name);
    assetPreview = {
      key: key,
      assetId: entry.assetId,
      name: name,
      status: 'loading',
      isImage: image
    };
    syncAssetPreviewPanel();

    var file = null;
    var errorMessage = '';
    try {
      file = await readAssetFile(name);
      if (!file) {
        errorMessage = '找不到资源文件：Asset/' + name;
      }
    } catch (err) {
      errorMessage = err && err.name === 'NotFoundError'
        ? '找不到资源文件：Asset/' + name
        : '读取资源失败：' + (err && err.message ? err.message : err);
    }
    if (token !== assetPreviewToken) {
      return;
    }
    if (errorMessage) {
      assetPreview = {
        key: key,
        assetId: entry.assetId,
        name: name,
        status: 'error',
        isImage: image,
        error: errorMessage
      };
      syncAssetPreviewPanel();
      return;
    }
    var url = '';
    try {
      url = URL.createObjectURL(file);
    } catch (err) {
      url = '';
    }
    assetPreviewUrl = url;
    assetPreview = {
      key: key,
      assetId: entry.assetId,
      name: name,
      status: 'ready',
      isImage: image,
      url: url,
      size: file.size,
      mime: file.type || ''
    };
    syncAssetPreviewPanel();
  }

  function removeAssetEntry(key) {
    var entry = getAssetEntryByKey(key);
    if (!entry) {
      return;
    }
    if (!window.confirm('从资源库移除「' + entry.name + '」？\n只会从 AssetLibrary.json 移除登记，不会删除 Asset/ 里的文件。')) {
      return;
    }
    assetState.assets = assetState.assets.filter(function (item) {
      return item.key !== key;
    });
    if (assetPreview && assetPreview.key === key) {
      resetAssetPreview();
    }
    markDirty('assets');
    renderProjectTree();
    renderEditor();
  }

  /* ---------- Editor event delegation ---------- */

  function handleHexInput(el) {
    var path = el.dataset.path;
    var normalized = Gen.normalizeColor(el.value);
    if (normalized) {
      draftErrors.delete(path);
      setColorByPath(path, normalized);
      syncColorVisual(path, false);
      saveState();
      refreshDerived();
    } else {
      draftErrors.set(path, '色值需为 8 位十六进制 AARRGGBB（也接受 6 位 RGB，将自动补 FF 前缀）');
      refreshDerived();
    }
  }

  function handlePickerInput(el) {
    var path = el.dataset.path;
    var rgb = el.value;
    if (!/^#[0-9a-fA-F]{6}$/.test(rgb)) {
      return;
    }
    var current = Gen.normalizeColor(getColorByPath(path)) || 'FFFFFFFF';
    var hex = (current.slice(0, 2) + rgb.slice(1)).toUpperCase();
    draftErrors.delete(path);
    setColorByPath(path, hex);
    syncColorVisual(path, true);
    saveState();
    refreshDerived();
  }

  function handleDesignSizeInput(el) {
    var option = el.dataset.option;
    if (option !== 'designWidth' && option !== 'designHeight') {
      return;
    }
    var parsed = parseDesignSize(el.value);
    if (parsed !== null) {
      draftErrors.delete(option);
      state.options[option] = parsed;
      saveState();
      refreshDerived();
    } else {
      draftErrors.set(option, (option === 'designWidth' ? '设计宽度' : '设计高度') + '需为 1–16384 的整数');
      refreshDerived();
    }
  }

  function handleAssetTextInput(el) {
    var field = el.dataset.role === 'project-asset-path' ? 'projectAssetPath' : 'assetPath';
    if (state[field] === el.value) {
      return;
    }
    state[field] = el.value;
    saveState();
    refreshDerived();
  }

  function handleZoomLevelInput(el) {
    var level = getZoomLevelById(el.dataset.id);
    if (!level) {
      return;
    }
    var path = 'zoomLevel:' + level.id;
    var parsed = parseZoomLevel(el.value);
    if (parsed === null) {
      draftErrors.set(path, '缩放档位需为 0.25–4.0 之间的数字');
      refreshDerived();
      return;
    }
    draftErrors.delete(path);
    if (level.value !== parsed) {
      level.value = parsed;
      saveState();
    }
    refreshDerived();
  }

  function onEditorInput(event) {
    var el = event.target;
    if (!el || !el.dataset) {
      return;
    }
    var role = el.dataset.role;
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
    } else if (role === 'project-asset-path' || role === 'asset-path') {
      handleAssetTextInput(el);
    } else if (role === 'asset-remarks') {
      updateAssetRemarks(el);
    } else if (role === 'generate-directory') {
      updateGenerateDirectory(el.value);
    } else if (role === 'generate-source-directory') {
      updateGenerateSourceDirectory(el.value);
    }
  }

  function onEditorChange(event) {
    var el = event.target;
    if (!el || !el.dataset) {
      return;
    }
    if (el.dataset.role === 'option-radio') {
      var option = el.dataset.option;
      if (option in state.options) {
        state.options[option] = el.value === 'true';
        saveState();
        refreshDerived();
      }
    } else if (el.dataset.role === 'asset-encryption') {
      if (state.assetEncryption !== el.value) {
        state.assetEncryption = el.value;
        saveState();
        refreshDerived();
      }
    } else if (el.dataset.role === 'initial-theme') {
      if (getThemeById(el.value)) {
        state.initialThemeId = el.value;
        saveState();
        syncInitialThemeDisplay();
        refreshDerived();
      }
    } else if (el.dataset.role === 'color-picker') {
      handlePickerInput(el);
    }
  }

  function onEditorFocusOut(event) {
    var el = event.target;
    if (!el || !el.dataset) {
      return;
    }
    var role = el.dataset.role;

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
        refreshDerived();
      }
      return;
    }

    if (role === 'design-size') {
      var option = el.dataset.option;
      if (option !== 'designWidth' && option !== 'designHeight') {
        return;
      }
      var parsedSize = parseDesignSize(el.value);
      if (parsedSize === null) {
        draftErrors.delete(option);
        el.value = String(state.options[option]);
        refreshDerived();
      } else {
        draftErrors.delete(option);
        if (el.value !== String(parsedSize)) {
          el.value = String(parsedSize);
        }
        if (state.options[option] !== parsedSize) {
          state.options[option] = parsedSize;
          saveState();
          refreshDerived();
        }
      }
      return;
    }

    if (role === 'zoom-level') {
      var zoomId = el.dataset.id;
      var levelForBlur = getZoomLevelById(zoomId);
      if (!levelForBlur) {
        return;
      }
      var zoomPath = 'zoomLevel:' + zoomId;
      var parsedZoom = parseZoomLevel(el.value);
      draftErrors.delete(zoomPath);
      if (parsedZoom === null) {
        el.value = formatZoomInput(levelForBlur.value);
        refreshDerived();
        return;
      }
      var formattedZoom = formatZoomInput(parsedZoom);
      if (el.value !== formattedZoom) {
        el.value = formattedZoom;
      }
      if (levelForBlur.value !== parsedZoom) {
        levelForBlur.value = parsedZoom;
        saveState();
      }
      refreshDerived();
      return;
    }

    if (role === 'hex-input') {
      var path = el.dataset.path;
      var canonical = Gen.normalizeColor(getColorByPath(path)) || 'FFFFFFFF';
      if (draftErrors.has(path)) {
        draftErrors.delete(path);
        el.value = canonical;
        refreshDerived();
        return;
      }
      var typed = Gen.normalizeColor(el.value);
      if (typed) {
        if (el.value !== typed) {
          el.value = typed;
        }
        if (getColorByPath(path) !== typed) {
          setColorByPath(path, typed);
          syncColorVisual(path, false);
          saveState();
          refreshDerived();
        }
      }
      return;
    }

    if (role === 'color-key-name') {
      var trimmedKeyName = el.value.trim();
      if (trimmedKeyName !== el.value) {
        var key = getColorKeyById(el.dataset.id);
        if (key) {
          key.name = trimmedKeyName;
          el.value = trimmedKeyName;
          saveState();
          syncColorKeyLabels();
          refreshDerived();
        }
      }
      return;
    }

    if (role === 'tag-name') {
      var trimmedTagName = el.value.trim();
      if (trimmedTagName !== el.value) {
        var tagForTrim = getTagById(el.dataset.id);
        if (tagForTrim) {
          tagForTrim.name = trimmedTagName;
          el.value = trimmedTagName;
          saveState();
          refreshDerived();
        }
      }
      return;
    }

    if (role === 'theme-name') {
      var trimmedThemeName = el.value.trim();
      if (trimmedThemeName !== el.value) {
        var theme = getThemeById(el.dataset.id);
        if (theme) {
          theme.name = trimmedThemeName;
          el.value = trimmedThemeName;
          saveState();
          syncThemeLabels(theme.id);
          refreshDerived();
        }
      }
    }
  }

  function onEditorFocusIn(event) {
    var el = event.target;
    if (!el || !el.dataset || el.dataset.role !== 'theme-name') {
      return;
    }
    var id = el.dataset.id;
    if (state.activeThemeId !== id && getThemeById(id)) {
      draftErrors.clear();
      state.activeThemeId = id;
      saveState();
      syncActiveThemeUI();
    }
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
        openProjectWithPicker();
        return;
      }
      if (actionName === 'open-project-fallback') {
        fallbackInput.click();
        return;
      }
      if (actionName === 'reload-project') {
        reloadProjectFromDisk();
        return;
      }
      if (actionName === 'overwrite-default-config') {
        overwriteConfigWithDefault();
        return;
      }
      if (actionName === 'reset-default-config') {
        resetDefaultConfig();
        return;
      }
      if (actionName === 'bind-output') {
        bindOutputDirectory();
        return;
      }
      if (actionName === 'import-asset') {
        startAssetImport();
        return;
      }
      if (actionName === 'remove-asset') {
        removeAssetEntry(actionButton.dataset.id || '');
        return;
      }
      if (actionName === 'view-asset') {
        viewAssetEntry(actionButton.dataset.id || '');
        return;
      }
      if (actionName === 'close-asset-preview') {
        closeAssetPreview();
        return;
      }
      handleAction(actionName, actionButton.dataset.id || '', actionButton);
      return;
    }
    var themeRow = target.closest('[data-theme-row]');
    if (themeRow && !target.closest('input, button, select, label')) {
      selectTheme(themeRow.dataset.themeRow);
    }
  }

  /* ---------- CXXCSS project: folder I/O ---------- */

  function hasDirectoryPicker() {
    return typeof window.showDirectoryPicker === 'function';
  }

  async function readTextFromHandle(dirHandle, fileName) {
    var fileHandle = await dirHandle.getFileHandle(fileName);
    var file = await fileHandle.getFile();
    return await file.text();
  }

  async function writeTextToHandle(dirHandle, fileName, text) {
    var fileHandle = await dirHandle.getFileHandle(fileName, { create: true });
    var writable = await fileHandle.createWritable();
    try {
      await writable.write(text);
      await writable.close();
    } catch (err) {
      try {
        await writable.abort();
      } catch (abortErr) {
        /* ignore */
      }
      throw err;
    }
  }

  function sortComponents(folders) {
    var order = Project.DEFAULT_COMPONENT_FOLDERS;
    folders.sort(function (a, b) {
      var ai = order.indexOf(a.name);
      var bi = order.indexOf(b.name);
      if (ai !== -1 || bi !== -1) {
        if (ai === -1) return 1;
        if (bi === -1) return -1;
        return ai - bi;
      }
      return a.name.localeCompare(b.name);
    });
    return folders;
  }

  async function listComponentFolders(dirHandle) {
    var folders = [];
    if (!dirHandle || typeof dirHandle.entries !== 'function') {
      return folders;
    }
    for await (var entry of dirHandle.entries()) {
      var name = entry[0];
      var handle = entry[1];
      if (!handle || handle.kind !== 'directory') {
        continue;
      }
      var fileCount = 0;
      try {
        if (typeof handle.entries === 'function') {
          for await (var child of handle.entries()) {
            if (child[1] && child[1].kind === 'file' && child[0] !== '.gitkeep') {
              fileCount++;
            }
          }
        }
      } catch (err) {
        /* 子目录不可读时按空目录显示 */
      }
      folders.push({ name: name, fileCount: fileCount });
    }
    return sortComponents(folders);
  }

  async function resolveExistingFile(dirHandle, candidates) {
    for (var i = 0; i < candidates.length; i++) {
      var relative = candidates[i];
      try {
        var parts = relative.split('/');
        var cur = dirHandle;
        for (var j = 0; j < parts.length - 1; j++) {
          cur = await cur.getDirectoryHandle(parts[j]);
        }
        var fileName = parts[parts.length - 1];
        var text = await readTextFromHandle(cur, fileName);
        return { dirHandle: cur, fileName: fileName, path: relative, text: text };
      } catch (err) {
        if (err && err.name && err.name !== 'NotFoundError') {
          throw err;
        }
      }
    }
    return null;
  }

  function prefixErrors(fileLabel, errors) {
    return errors.map(function (err) {
      return {
        path: err.path ? fileLabel + ' · ' + err.path : fileLabel,
        message: err.message
      };
    });
  }

  async function readProjectDirectory(dirHandle, writable) {
    var components = await listComponentFolders(dirHandle);
    var projectFile = await resolveExistingFile(dirHandle, ['config.json', 'Config/config.json']);
    if (!projectFile) {
      return {
        missingProject: true,
        configName: 'config.json',
        configFileName: 'config.json',
        configDirHandle: dirHandle,
        components: components
      };
    }

    var base = {
      configName: projectFile.path,
      configFileName: projectFile.fileName,
      configDirHandle: projectFile.dirHandle,
      components: components
    };

    var projectParsed = Project.parseProjectDocument(projectFile.text);
    if (!projectParsed.ok) {
      return Object.assign({}, base, {
        ok: false,
        errorFile: projectFile.path,
        error: prefixErrors(projectFile.path, projectParsed.errors)
      });
    }
    var projectView = Project.projectDocumentToView(projectParsed.doc);

    var targetFile = await resolveExistingFile(dirHandle, ['InkingConfig.json', 'Config/InkingConfig.json']);
    if (!targetFile) {
      return Object.assign({}, base, {
        ok: false,
        missingTarget: true,
        errorFile: Project.INKING_CONFIG_FILE_NAME,
        targetName: Project.INKING_CONFIG_FILE_NAME,
        targetFileName: Project.INKING_CONFIG_FILE_NAME,
        targetDirHandle: dirHandle,
        projectView: projectView,
        error: [{
          path: Project.INKING_CONFIG_FILE_NAME,
          message: '缺少 InkingConfig.json（InkingConfig 的配置数据）'
        }]
      });
    }

    var targetBase = {
      targetName: targetFile.path,
      targetFileName: targetFile.fileName,
      targetDirHandle: targetFile.dirHandle
    };
    var targetParsed = Project.parseInkingConfigDocument(targetFile.text);
    if (!targetParsed.ok) {
      return Object.assign({}, base, targetBase, {
        ok: false,
        errorFile: targetFile.path,
        error: prefixErrors(targetFile.path, targetParsed.errors)
      });
    }

    // AssetLibrary.json：可选文件；缺失时按空资源库处理（首次导入或保存时创建）
    var assetFile = await resolveExistingFile(dirHandle, ['AssetLibrary.json', 'Config/AssetLibrary.json']);
    var assetBase = {
      assetName: assetFile ? assetFile.path : Project.ASSET_LIBRARY_FILE_NAME,
      assetFileName: assetFile ? assetFile.fileName : Project.ASSET_LIBRARY_FILE_NAME,
      assetDirHandle: assetFile ? assetFile.dirHandle : dirHandle
    };
    var assetView = null;
    if (assetFile) {
      var assetParsed = Project.parseAssetLibraryDocument(assetFile.text);
      if (!assetParsed.ok) {
        return Object.assign({}, base, targetBase, assetBase, {
          ok: false,
          errorFile: assetFile.path,
          error: prefixErrors(assetFile.path, assetParsed.errors)
        });
      }
      assetView = Project.assetLibraryDocumentToView(assetParsed.doc);
    }

    return Object.assign({}, base, targetBase, assetBase, {
      ok: true,
      projectView: projectView,
      targetView: Project.inkingDocumentToView(targetParsed.doc),
      assetView: assetView
    });
  }

  function createProjectSession(base) {
    return {
      kind: base.kind || 'fs',
      handle: base.handle || null,
      configDirHandle: base.configDirHandle || base.handle || null,
      configFileName: base.configFileName || 'config.json',
      configName: base.configName || 'config.json',
      targetDirHandle: base.targetDirHandle || base.configDirHandle || base.handle || null,
      targetFileName: base.targetFileName || Project.INKING_CONFIG_FILE_NAME,
      targetName: base.targetName || Project.INKING_CONFIG_FILE_NAME,
      assetDirHandle: base.assetDirHandle || base.configDirHandle || base.handle || null,
      assetFileName: base.assetFileName || Project.ASSET_LIBRARY_FILE_NAME,
      assetName: base.assetName || Project.ASSET_LIBRARY_FILE_NAME,
      name: base.name || 'CXXCSS',
      writable: !!base.writable,
      components: base.components || [],
      configComment: base.configComment,
      targetComment: base.targetComment,
      assetComment: base.assetComment,
      outputHandle: base.outputHandle || null,
      assetOutputHandle: base.assetOutputHandle || null,
      fallbackAssetFiles: base.fallbackAssetFiles || null,
      dirty: false,
      configDirty: false,
      targetDirty: false,
      assetsDirty: false,
      saving: false,
      savePromise: null,
      lastError: null,
      error: base.error || null,
      errorFile: base.errorFile || null
    };
  }

  function finishOpenProject(dirHandle, writable, result, outputHandle, nameOverride, assetOutputHandle) {
    if (saveTimer) {
      clearTimeout(saveTimer);
      saveTimer = null;
    }
    draftErrors.clear();
    currentErrors = [];
    lastValidCode = '';
    hasBlockingErrors = true;
    resetAssetPreview();
    viewMode = 'config';

    var base = {
      kind: 'fs',
      handle: dirHandle,
      configDirHandle: result.configDirHandle || dirHandle,
      configFileName: result.configFileName || 'config.json',
      configName: result.configName || 'config.json',
      targetDirHandle: result.targetDirHandle || result.configDirHandle || dirHandle,
      targetFileName: result.targetFileName || Project.INKING_CONFIG_FILE_NAME,
      targetName: result.targetName || Project.INKING_CONFIG_FILE_NAME,
      assetDirHandle: result.assetDirHandle || result.configDirHandle || dirHandle,
      assetFileName: result.assetFileName || Project.ASSET_LIBRARY_FILE_NAME,
      assetName: result.assetName || Project.ASSET_LIBRARY_FILE_NAME,
      name: nameOverride || (dirHandle && dirHandle.name) || 'CXXCSS',
      writable: writable,
      components: result.components || [],
      outputHandle: outputHandle || null,
      assetOutputHandle: assetOutputHandle || null,
      errorFile: result.errorFile || null
    };

    if (!result.ok) {
      base.error = result.error || [{ path: base.configName, message: '项目配置读取失败' }];
      project = createProjectSession(base);
      state = null;
      assetState = null;
      renderProjectErrorView();
      return;
    }

    var combinedView = Object.assign({}, result.targetView, {
      generateDirectory: result.projectView.generateDirectory,
      sourceDirectory: result.projectView.sourceDirectory
    });
    state = buildStateFromView(combinedView);
    assetState = buildAssetStateFromView(result.assetView || makeDefaultAssetState());
    base.configComment = result.projectView.comment;
    base.targetComment = result.targetView.comment;
    base.assetComment = result.assetView ? result.assetView.comment : undefined;
    project = createProjectSession(base);
    renderProjectTree();
    syncProjectChrome();
    renderEditor();
  }

  async function openProjectFromHandle(dirHandle, writable) {
    if (project && project.dirty) {
      if (!window.confirm('当前项目有未保存的修改。切换项目将丢失这些修改，继续？')) {
        return;
      }
    }
    if (project && project.saving && project.savePromise) {
      try {
        await project.savePromise;
      } catch (err) {
        /* ignore */
      }
    }

    var result;
    try {
      result = await readProjectDirectory(dirHandle, writable);
    } catch (err) {
      toast('读取项目失败：' + (err && err.message ? err.message : err));
      return;
    }

    if (result.missingProject) {
      if (!window.confirm('这个文件夹里没有 config.json。要把它初始化为新的 CXXCSS 项目吗？\n将写入默认 config.json、InkingConfig.json、AssetLibrary.json，并创建 Asset/ 与空的组件文件夹。')) {
        return;
      }
      try {
        await writeTextToHandle(
          dirHandle,
          Project.PROJECT_FILE_NAME,
          Project.stringifyDocument(Project.createDefaultProjectDocument())
        );
        await writeTextToHandle(
          dirHandle,
          Project.INKING_CONFIG_FILE_NAME,
          Project.stringifyDocument(Project.createDefaultInkingConfigDocument(Gen.DEFAULT_SPEC))
        );
        await writeTextToHandle(
          dirHandle,
          Project.ASSET_LIBRARY_FILE_NAME,
          Project.stringifyDocument(Project.createDefaultAssetLibraryDocument())
        );
        if (writable) {
          for (const folder of [Project.DEFAULT_ASSET_FOLDER, ...Project.DEFAULT_COMPONENT_FOLDERS]) {
            await dirHandle.getDirectoryHandle(folder, { create: true });
          }
        }
        result = await readProjectDirectory(dirHandle, writable);
      } catch (err) {
        toast('初始化项目失败：' + (err && err.message ? err.message : err));
        return;
      }
      if (result.missingProject) {
        toast('初始化后仍找不到 config.json');
        return;
      }
    }

    if (result.missingTarget) {
      if (!window.confirm('文件夹里没有 InkingConfig.json（InkingConfig 的配置数据）。\n要创建一份默认 InkingConfig 配置吗？')) {
        return;
      }
      try {
        await writeTextToHandle(
          dirHandle,
          Project.INKING_CONFIG_FILE_NAME,
          Project.stringifyDocument(Project.createDefaultInkingConfigDocument(Gen.DEFAULT_SPEC))
        );
        result = await readProjectDirectory(dirHandle, writable);
      } catch (err) {
        toast('创建 InkingConfig.json 失败：' + (err && err.message ? err.message : err));
        return;
      }
      if (result.missingTarget) {
        toast('创建后仍找不到 InkingConfig.json');
        return;
      }
    }

    finishOpenProject(dirHandle, writable, result, null);
    if (project && !project.error) {
      toast('已打开项目：' + project.name);
    }
  }

  async function openProjectWithPicker() {
    if (!hasDirectoryPicker()) {
      fallbackInput.click();
      return;
    }
    try {
      var dirHandle = await window.showDirectoryPicker({ id: 'cxxcss-project', mode: 'readwrite' });
      await openProjectFromHandle(dirHandle, true);
    } catch (err) {
      if (err && err.name === 'AbortError') {
        return;
      }
      toast('无法打开目录选择器：' + (err && err.message ? err.message : err) + '；可尝试只读载入');
    }
  }

  async function openProjectFromFallbackFiles(fileList) {
    if (!fileList || fileList.length === 0) {
      return;
    }
    if (project && project.dirty &&
        !window.confirm('当前项目有未保存的修改。切换项目将丢失这些修改，继续？')) {
      fallbackInput.value = '';
      return;
    }

    var files = Array.prototype.slice.call(fileList);
    var rootName = '';
    var entries = files.map(function (file) {
      var rel = file.webkitRelativePath || file.name;
      var parts = rel.split('/');
      if (!rootName && parts.length > 1) {
        rootName = parts[0];
      }
      return { file: file, parts: parts, rel: rel };
    });
    if (!rootName) {
      rootName = 'CXXCSS';
    }

    var projectEntry = null;
    var projectName = Project.PROJECT_FILE_NAME;
    var targetEntry = null;
    var targetName = Project.INKING_CONFIG_FILE_NAME;
    var assetEntry = null;
    var assetName = Project.ASSET_LIBRARY_FILE_NAME;
    entries.forEach(function (item) {
      if (!projectEntry) {
        if (item.parts.length === 2 && item.parts[1] === Project.PROJECT_FILE_NAME) {
          projectEntry = item;
          projectName = Project.PROJECT_FILE_NAME;
        } else if (item.parts.length === 3 && item.parts[1] === 'Config' &&
                   item.parts[2] === Project.PROJECT_FILE_NAME) {
          projectEntry = item;
          projectName = 'Config/' + Project.PROJECT_FILE_NAME;
        }
      }
      if (!targetEntry) {
        if (item.parts.length === 2 && item.parts[1] === Project.INKING_CONFIG_FILE_NAME) {
          targetEntry = item;
          targetName = Project.INKING_CONFIG_FILE_NAME;
        } else if (item.parts.length === 3 && item.parts[1] === 'Config' &&
                   item.parts[2] === Project.INKING_CONFIG_FILE_NAME) {
          targetEntry = item;
          targetName = 'Config/' + Project.INKING_CONFIG_FILE_NAME;
        }
      }
      if (!assetEntry) {
        if (item.parts.length === 2 && item.parts[1] === Project.ASSET_LIBRARY_FILE_NAME) {
          assetEntry = item;
          assetName = Project.ASSET_LIBRARY_FILE_NAME;
        } else if (item.parts.length === 3 && item.parts[1] === 'Config' &&
                   item.parts[2] === Project.ASSET_LIBRARY_FILE_NAME) {
          assetEntry = item;
          assetName = 'Config/' + Project.ASSET_LIBRARY_FILE_NAME;
        }
      }
    });

    if (!projectEntry) {
      toast('所选文件夹里没有 config.json');
      fallbackInput.value = '';
      return;
    }
    if (!targetEntry) {
      toast('所选文件夹里没有 InkingConfig.json');
      fallbackInput.value = '';
      return;
    }

    var projectText;
    var targetText;
    var assetText = null;
    try {
      projectText = await projectEntry.file.text();
      targetText = await targetEntry.file.text();
      if (assetEntry) {
        assetText = await assetEntry.file.text();
      }
    } catch (err) {
      toast('读取配置文件失败：' + (err && err.message ? err.message : err));
      fallbackInput.value = '';
      return;
    }

    var folderMap = new Map();
    entries.forEach(function (item) {
      if (item.parts.length < 3) {
        return;
      }
      var folderName = item.parts[1];
      if (!folderMap.has(folderName)) {
        folderMap.set(folderName, 0);
      }
      if (item.parts[item.parts.length - 1] !== '.gitkeep') {
        folderMap.set(folderName, folderMap.get(folderName) + 1);
      }
    });
    var components = [];
    folderMap.forEach(function (count, name) {
      components.push({ name: name, fileCount: count });
    });
    sortComponents(components);

    // 只读模式没有目录句柄：保留 Asset/ 下的文件对象，供资源「查看」使用
    var fallbackAssetFiles = new Map();
    entries.forEach(function (item) {
      if (item.parts.length >= 3 &&
          item.parts[1] === Project.DEFAULT_ASSET_FOLDER &&
          item.parts[item.parts.length - 1] !== '.gitkeep') {
        fallbackAssetFiles.set(item.parts.slice(2).join('/'), item.file);
      }
    });

    var projectParsed = Project.parseProjectDocument(projectText);
    var targetParsed = Project.parseInkingConfigDocument(targetText);
    var assetParsed = assetText !== null ? Project.parseAssetLibraryDocument(assetText) : null;
    var errors = [];
    if (!projectParsed.ok) {
      errors = errors.concat(prefixErrors(projectName, projectParsed.errors));
    }
    if (!targetParsed.ok) {
      errors = errors.concat(prefixErrors(targetName, targetParsed.errors));
    }
    if (assetParsed && !assetParsed.ok) {
      errors = errors.concat(prefixErrors(assetName, assetParsed.errors));
    }

    if (saveTimer) {
      clearTimeout(saveTimer);
      saveTimer = null;
    }
    draftErrors.clear();
    currentErrors = [];
    lastValidCode = '';
    hasBlockingErrors = true;
    resetAssetPreview();
    viewMode = 'config';

    var base = {
      kind: 'fallback',
      handle: null,
      configDirHandle: null,
      configFileName: Project.PROJECT_FILE_NAME,
      configName: projectName,
      targetDirHandle: null,
      targetFileName: Project.INKING_CONFIG_FILE_NAME,
      targetName: targetName,
      assetDirHandle: null,
      assetFileName: Project.ASSET_LIBRARY_FILE_NAME,
      assetName: assetName,
      name: rootName,
      writable: false,
      components: components,
      outputHandle: null,
      fallbackAssetFiles: fallbackAssetFiles
    };

    if (errors.length > 0) {
      base.error = errors;
      base.errorFile = !projectParsed.ok
        ? projectName
        : (!targetParsed.ok ? targetName : assetName);
      project = createProjectSession(base);
      state = null;
      assetState = null;
      fallbackInput.value = '';
      renderProjectErrorView();
      return;
    }

    var projectView = Project.projectDocumentToView(projectParsed.doc);
    var targetView = Project.inkingDocumentToView(targetParsed.doc);
    var assetView = assetParsed ? Project.assetLibraryDocumentToView(assetParsed.doc) : null;
    var combinedView = Object.assign({}, targetView, {
      generateDirectory: projectView.generateDirectory,
      sourceDirectory: projectView.sourceDirectory
    });
    state = buildStateFromView(combinedView);
    assetState = buildAssetStateFromView(assetView || { assets: [] });
    base.configComment = projectView.comment;
    base.targetComment = targetView.comment;
    base.assetComment = assetView ? assetView.comment : undefined;
    project = createProjectSession(base);
    fallbackInput.value = '';
    renderProjectTree();
    syncProjectChrome();
    renderEditor();
    toast('已只读载入项目：' + rootName);
  }

  async function reloadProjectFromDisk() {
    if (!project) {
      openProjectWithPicker();
      return;
    }
    if (project.kind === 'fallback') {
      fallbackInput.click();
      return;
    }
    if (!project.handle) {
      return;
    }
    if (project.dirty && !window.confirm('重新读取会丢弃未保存的修改，继续？')) {
      return;
    }
    var result;
    try {
      result = await readProjectDirectory(project.handle, project.writable);
    } catch (err) {
      toast('重新读取失败：' + (err && err.message ? err.message : err));
      return;
    }
    if (!result.ok) {
      if (saveTimer) {
        clearTimeout(saveTimer);
        saveTimer = null;
      }
      draftErrors.clear();
      currentErrors = [];
      lastValidCode = '';
      hasBlockingErrors = true;
      project = createProjectSession({
        kind: 'fs',
        handle: project.handle,
        configDirHandle: result.configDirHandle || project.handle,
        configFileName: result.configFileName || Project.PROJECT_FILE_NAME,
        configName: result.configName || Project.PROJECT_FILE_NAME,
        targetDirHandle: result.targetDirHandle || result.configDirHandle || project.handle,
        targetFileName: result.targetFileName || Project.INKING_CONFIG_FILE_NAME,
        targetName: result.targetName || Project.INKING_CONFIG_FILE_NAME,
        name: project.name,
        writable: project.writable,
        components: result.components || [],
        outputHandle: project.outputHandle,
        errorFile: result.errorFile || (result.missingTarget ? Project.INKING_CONFIG_FILE_NAME : null),
        error: result.error || [{ path: Project.INKING_CONFIG_FILE_NAME, message: '文件夹里没有 InkingConfig.json' }]
      });
      state = null;
      renderProjectErrorView();
      return;
    }
    var preservedOutput = project.outputHandle;
    var preservedAssetOutput = project.assetOutputHandle;
    var projectName = project.name;
    finishOpenProject(project.handle, project.writable, result, preservedOutput, projectName, preservedAssetOutput);
    if (project && !project.error) {
      toast('已重新读取 config.json、InkingConfig.json 与 AssetLibrary.json');
    }
  }

  async function overwriteConfigWithDefault() {
    if (!project || !project.writable) {
      return;
    }
    if (!window.confirm('用默认配置覆盖 config.json、InkingConfig.json 与 AssetLibrary.json？\nAssetLibrary.json 会变为空资源库（Asset/ 里的文件不会被删除）。此操作不可撤销。')) {
      return;
    }
    var configDir = project.configDirHandle || project.handle;
    var configFile = project.configFileName || Project.PROJECT_FILE_NAME;
    var targetDir = project.targetDirHandle || configDir;
    var targetFile = project.targetFileName || Project.INKING_CONFIG_FILE_NAME;
    var assetDir = project.assetDirHandle || configDir;
    var assetFile = project.assetFileName || Project.ASSET_LIBRARY_FILE_NAME;
    var rootHandle = project.handle;
    var writable = project.writable;
    var name = project.name;
    var outputHandle = project.outputHandle;
    var assetOutputHandle = project.assetOutputHandle;
    try {
      await writeTextToHandle(
        configDir,
        configFile,
        Project.stringifyDocument(Project.createDefaultProjectDocument())
      );
      await writeTextToHandle(
        targetDir,
        targetFile,
        Project.stringifyDocument(Project.createDefaultInkingConfigDocument(Gen.DEFAULT_SPEC))
      );
      await writeTextToHandle(
        assetDir,
        assetFile,
        Project.stringifyDocument(Project.createDefaultAssetLibraryDocument())
      );
      if (rootHandle) {
        for (const folder of [Project.DEFAULT_ASSET_FOLDER, ...Project.DEFAULT_COMPONENT_FOLDERS]) {
          try {
            await rootHandle.getDirectoryHandle(folder, { create: true });
          } catch (err) {
            /* ignore */
          }
        }
      }
    } catch (err) {
      toast('覆盖配置失败：' + (err && err.message ? err.message : err));
      return;
    }
    var result;
    try {
      result = await readProjectDirectory(rootHandle, writable);
    } catch (err) {
      toast('覆盖后重新读取失败：' + (err && err.message ? err.message : err));
      return;
    }
    finishOpenProject(rootHandle, writable, result, outputHandle, name, assetOutputHandle);
    if (project && !project.error) {
      toast('已用默认配置覆盖并重新加载');
    }
  }

  function resetDefaultConfig() {
    if (!project || project.error) {
      return;
    }
    if (!window.confirm('恢复为当前 InkingConfig.h 的默认内容？生成目录、主题、窗口、设计尺寸与缩放档位都会重置，当前编辑将丢失。')) {
      return;
    }
    state = makeDefaultState();
    draftErrors.clear();
    currentErrors = [];
    lastValidCode = '';
    hasBlockingErrors = false;
    clearOutputBindingIfMismatch();
    markDirty('both');
    renderEditor();
    toast('已恢复默认内容（尚未保存到项目文件）');
  }

  function fileHasConfigError(fileLabel) {
    if (!project || !project.error) {
      return false;
    }
    if (project.errorFile === 'both') {
      return true;
    }
    if (project.errorFile &&
        (project.errorFile === fileLabel ||
         project.errorFile.indexOf(fileLabel) !== -1 ||
         fileLabel.indexOf(project.errorFile) !== -1)) {
      return true;
    }
    return project.error.some(function (err) {
      return err.path && (err.path === fileLabel || err.path.indexOf(fileLabel) !== -1);
    });
  }

  function renderProjectTree() {
    if (!project) {
      projectTreeEl.innerHTML = '<div class="tree-empty">打开一个包含 <code>config.json</code>、<code>InkingConfig.json</code> 与 <code>AssetLibrary.json</code> 的 CXXCSS 文件夹即成为一个项目。</div>';
      return;
    }
    var folderSvg = '<svg class="folder-icon" viewBox="0 0 16 16" fill="none" aria-hidden="true">' +
      '<path d="M2 4.6A1.6 1.6 0 0 1 3.6 3h3L8 4.5h4.4A1.6 1.6 0 0 1 14 6.1v5.3A1.6 1.6 0 0 1 12.4 13H3.6A1.6 1.6 0 0 1 2 11.4z" stroke="currentColor" stroke-width="1.3"/>' +
      '</svg>';
    var html = '<div class="tree-root">' + folderSvg + '<span>' + esc(project.name) + '/</span></div>';
    var projectConfigError = fileHasConfigError(project.configName);
    var targetConfigError = fileHasConfigError(project.targetName);
    var assetName = project.assetName || Project.ASSET_LIBRARY_FILE_NAME;
    var assetLibraryError = fileHasConfigError(assetName);
    html += '<div class="tree-item tree-config' + (projectConfigError ? ' is-error' : '') + '">' +
      '<span class="file-badge" aria-hidden="true">JSON</span>' +
      '<span class="tree-meta">' +
        '<span class="tree-name">' + esc(project.configName) + '</span>' +
        '<span class="tree-sub">' + (projectConfigError ? '配置文件有误' : 'Golden 项目配置 · 生成目录') + '</span>' +
      '</span>' +
      '<span class="tree-tag">' + (projectConfigError ? '有误' : '项目') + '</span>' +
      '</div>';
    html += '<div class="tree-item tree-config tree-clickable' + (targetConfigError ? ' is-error' : (viewMode === 'config' ? ' is-active' : '')) + '" data-tree-view="config" role="button" tabindex="0">' +
      '<span class="file-badge" aria-hidden="true">JSON</span>' +
      '<span class="tree-meta">' +
        '<span class="tree-name">' + esc(project.targetName) + '</span>' +
        '<span class="tree-sub">' + (targetConfigError ? '配置文件有误' : 'InkingConfig 配置 · 点击编辑') + '</span>' +
      '</span>' +
      '<span class="tree-tag">' + (targetConfigError ? '有误' : (viewMode === 'config' ? '活动' : '编辑')) + '</span>' +
      '</div>';
    html += '<div class="tree-item tree-config tree-clickable' + (assetLibraryError ? ' is-error' : (viewMode === 'asset' ? ' is-active' : '')) + '" data-tree-view="asset" role="button" tabindex="0">' +
      '<span class="file-badge" aria-hidden="true">JSON</span>' +
      '<span class="tree-meta">' +
        '<span class="tree-name">' + esc(assetName) + '</span>' +
        '<span class="tree-sub">' + (assetLibraryError ? '配置文件有误' : '资源库 · 唯一真相源') + '</span>' +
      '</span>' +
      '<span class="tree-tag">' + (assetLibraryError ? '有误' : (viewMode === 'asset' ? '活动' : '资源')) + '</span>' +
      '</div>';
    if (project.components && project.components.length > 0) {
      project.components.forEach(function (folder) {
        if (folder.name === Project.DEFAULT_ASSET_FOLDER) {
          var assetCount = assetState && Array.isArray(assetState.assets) ? assetState.assets.length : 0;
          html += '<div class="tree-item tree-folder tree-clickable' + (viewMode === 'asset' ? ' is-active' : '') + '" data-tree-view="asset" role="button" tabindex="0">' + folderSvg +
            '<span class="tree-meta">' +
              '<span class="tree-name">' + esc(folder.name) + '/</span>' +
              '<span class="tree-sub">资源目录 · 点击管理</span>' +
            '</span>' +
            '<span class="tree-tag">' + (assetCount > 0 ? assetCount + ' 项' : (folder.fileCount > 0 ? folder.fileCount + ' 项' : '空')) + '</span>' +
            '</div>';
          return;
        }
        html += '<div class="tree-item tree-folder">' + folderSvg +
          '<span class="tree-meta">' +
            '<span class="tree-name">' + esc(folder.name) + '/</span>' +
            '<span class="tree-sub">组件目录</span>' +
          '</span>' +
          '<span class="tree-tag">' + (folder.fileCount > 0 ? folder.fileCount + ' 项' : '空') + '</span>' +
          '</div>';
      });
    } else {
      html += '<div class="tree-empty">还没有组件文件夹；可在 CXXCSS 里新建 <code>Button/</code> 等目录，页面会自动读出来。</div>';
    }
    projectTreeEl.innerHTML = html;
  }

  function setViewMode(mode) {
    if (!project || project.error) {
      return;
    }
    if (mode !== 'asset' && mode !== 'config') {
      return;
    }
    if (viewMode === mode) {
      return;
    }
    resetAssetPreview();
    viewMode = mode;
    draftErrors.clear();
    currentErrors = [];
    lastValidCode = '';
    hasBlockingErrors = true;
    renderProjectTree();
    renderEditor();
  }

  function syncProjectChrome() {
    if (project) {
      projectNameEl.textContent = project.name;
      projectNameEl.title = project.kind === 'fallback' ? project.name + '（只读载入）' : project.name;
      sidebarOpenLabelEl.textContent = '切换 CXXCSS 文件夹';
    } else {
      projectNameEl.textContent = '未打开项目';
      projectNameEl.title = '';
      sidebarOpenLabelEl.textContent = '打开 CXXCSS 文件夹';
    }
  }

  function updateProjectStatus() {
    if (!project) {
      projectStatusEl.className = 'sidebar-status';
      projectStatusTextEl.textContent = '选择 CXXCSS 文件夹开始';
      projectStatusTextEl.title = '';
      if (sidebarOutputStateEl) {
        sidebarOutputStateEl.textContent = '等待打开项目';
      }
      return;
    }
    if (project.error) {
      var failedName = project.errorFile && project.errorFile !== 'both'
        ? project.errorFile : '项目配置';
      projectStatusEl.className = 'sidebar-status is-error';
      projectStatusTextEl.textContent = failedName + ' 读取失败';
      projectStatusTextEl.title = failedName + ' 读取失败';
      if (sidebarOutputStateEl) {
        sidebarOutputStateEl.textContent = '配置有误';
      }
      return;
    }
    var text;
    var cls;
    if (!project.writable) {
      text = '只读模式 · 修改需导出配置';
      cls = 'is-readonly';
    } else if (project.saving) {
      text = '正在保存配置…';
      cls = 'is-dirty';
    } else if (project.lastError) {
      text = '保存失败：' + project.lastError;
      cls = 'is-error';
    } else if (project.dirty && hasBlockingErrors) {
      text = '有错误 · 暂未保存';
      cls = 'is-error';
    } else if (project.dirty) {
      text = '有未保存修改';
      cls = 'is-dirty';
    } else {
      text = '已保存到项目文件';
      cls = 'is-ok';
    }
    projectStatusEl.className = 'sidebar-status' + (cls ? ' ' + cls : '');
    projectStatusTextEl.textContent = text;
    projectStatusTextEl.title = text;
    if (sidebarOutputStateEl) {
      sidebarOutputStateEl.textContent = sidebarOutputStateText();
    }
  }

  function syncOutputPathDisplays() {
    var path = state ? outputDisplayPath() : getActiveTarget().fileName;
    previewPathEl.textContent = path;
    document.querySelectorAll('[data-output-path]').forEach(function (el) {
      el.textContent = path;
      if (el.classList.contains('output-path-result-value')) {
        el.title = path;
      }
    });
    if (state) {
      document.title = 'Golden · ProtoWeb — ' + getActiveTarget().fileName + ' 生成器';
    } else if (project && project.error) {
      document.title = 'Golden · ProtoWeb — 配置文件有误';
    } else {
      document.title = 'Golden · ProtoWeb — CXXCSS 项目生成器';
    }
  }

  function syncOutputBindingUI() {
    var bind = outputBindingState();
    var statusEl = document.getElementById('outputBindStatus');
    if (statusEl) {
      statusEl.className = 'output-bind-status' + (bind.cls ? ' ' + bind.cls : '');
      statusEl.textContent = bind.text;
    }
    var canBind = !!(project && project.writable && hasDirectoryPicker());
    editorRoot.querySelectorAll('[data-action="bind-output"]').forEach(function (btn) {
      btn.disabled = !canBind;
      btn.textContent = currentOutputHandle() ? '重新绑定' : '绑定输出目录';
      btn.title = canBind ? '选择输出目录并授权写入' : '当前为只读载入，浏览器无法写回输出目录';
    });
    if (sidebarOutputStateEl) {
      sidebarOutputStateEl.textContent = sidebarOutputStateText();
    }
  }

  function renderWelcomeCardHTML() {
    return '' +
      '<section class="card welcome-card">' +
        '<div class="welcome-mark" aria-hidden="true">CXXCSS</div>' +
        '<h2>打开一个 CXXCSS 文件夹</h2>' +
        '<p>一个 CXXCSS 文件夹就是一个项目：第一层是 <code>config.json</code>（Golden 项目配置）、<code>InkingConfig.json</code>（InkingConfig 配置）、<code>AssetLibrary.json</code>（资源库）和若干组件文件夹。读取后在这里编辑并生成同级的 <code>InkingConfig.h</code>，或点击 <code>Asset/</code> 管理资源并生成 <code>src/asset/InkingAssetLibrary.cpp</code>。</p>' +
        '<div class="structure-preview"><pre>CXXCSS/\n' +
        '├─ config.json         Golden 项目配置（生成目录）\n' +
        '├─ InkingConfig.json   InkingConfig 配置（主题 / 设计 / 窗口）\n' +
        '├─ AssetLibrary.json   资源库（唯一真相源）\n' +
        '├─ Asset/              项目资源目录（Icon/…）\n' +
        '├─ Button/             组件目录（目前为空）\n' +
        '├─ Panel/              ...\n' +
        '├─ Label/\n' +
        '├─ Image/\n' +
        '├─ Text/\n' +
        '├─ Theme/\n' +
        '└─ Atlas/</pre></div>' +
        '<div class="welcome-actions">' +
          '<button type="button" class="btn btn-primary" data-action="open-project">打开 CXXCSS 文件夹</button>' +
          '<button type="button" class="btn btn-ghost" data-action="open-project-fallback">只读载入（兼容模式）</button>' +
        '</div>' +
        '<p class="welcome-note">写回 config.json / InkingConfig.json 与输出目录需要 Chrome / Edge 的文件夹写权限；其他浏览器可只读载入并下载。</p>' +
      '</section>';
  }

  function renderWelcomeView() {
    state = null;
    assetState = null;
    viewMode = 'config';
    resetAssetPreview();
    renderProjectTree();
    syncProjectChrome();
    editorRoot.innerHTML = renderWelcomeCardHTML();
    errorBanner.hidden = true;
    errorBanner.textContent = '';
    codePreview.innerHTML = highlightCpp('// 打开 CXXCSS 文件夹后，这里会实时显示生成的 InkingConfig.h');
    codeWrap.classList.add('is-stale');
    previewStatus.className = 'preview-status';
    previewStatus.textContent = '未打开项目';
    codeStats.textContent = '等待打开项目';
    syncActionState(false);
  }

  function renderProjectErrorView() {
    viewMode = 'config';
    assetState = null;
    resetAssetPreview();
    renderProjectTree();
    syncProjectChrome();
    var errors = project && project.error ? project.error : [];
    var items = errors.map(function (err) {
      var prefix = err.path ? '<strong>' + esc(err.path) + '</strong>：' : '';
      return '<li>' + prefix + esc(err.message) + '</li>';
    }).join('');
    var buttons = '';
    if (project && project.kind === 'fallback') {
      buttons += '<button type="button" class="btn btn-primary" data-action="open-project-fallback">重新选择文件夹</button>';
      buttons += '<button type="button" class="btn btn-ghost" data-action="open-project">用目录模式打开</button>';
    } else {
      buttons += '<button type="button" class="btn btn-primary" data-action="reload-project">重新读取</button>';
      if (project && project.writable) {
        buttons += '<button type="button" class="btn btn-ghost" data-action="overwrite-default-config">用默认配置覆盖</button>';
      }
      buttons += '<button type="button" class="btn btn-ghost" data-action="open-project">换一个文件夹</button>';
    }
    var errorTitle = project && project.errorFile && project.errorFile !== 'both'
      ? project.errorFile + ' 无法读取'
      : '配置文件无法读取';
    editorRoot.innerHTML = '<section class="card project-error-card">' +
      '<div class="eyebrow">PROJECT ERROR</div>' +
      '<h2>' + esc(errorTitle) + '</h2>' +
      '<p class="hint">修正配置文件后重新读取。当前不会自动写回或覆盖你的文件。</p>' +
      '<div class="error-list"><ul>' + items + '</ul></div>' +
      '<div class="welcome-actions">' + buttons + '</div>' +
      '</section>';
    errorBanner.hidden = true;
    errorBanner.textContent = '';
    codePreview.innerHTML = highlightCpp('// 配置文件有错误，修正并重新读取后生成预览');
    codeWrap.classList.add('is-stale');
    previewStatus.className = 'preview-status is-error';
    previewStatus.textContent = '配置有误';
    codeStats.textContent = '未生成';
    syncActionState(false);
  }

  /* ---------- Saving / generating ---------- */

  function scheduleAutoSave() {
    if (saveTimer) {
      clearTimeout(saveTimer);
      saveTimer = null;
    }
    if (!project || !project.writable || project.error ||
        !project.dirty || hasBlockingErrors || project.saving) {
      return;
    }
    saveTimer = setTimeout(function () {
      saveTimer = null;
      saveConfigNow(true);
    }, 500);
  }

  async function saveConfigNow(fromAuto) {
    if (saveTimer) {
      clearTimeout(saveTimer);
      saveTimer = null;
    }
    if (!project || project.error) {
      return false;
    }
    if (hasBlockingErrors) {
      updateProjectStatus();
      if (!fromAuto) {
        toast('配置有错误，请先修正再保存');
      }
      return false;
    }
    if (otherViewBlockingError()) {
      updateProjectStatus();
      if (!fromAuto) {
        toast('另一个视图仍有配置错误，请先切回去修正再保存');
      }
      return false;
    }
    if (!project.writable) {
      if (!fromAuto) {
        downloadConfigJson();
      }
      return false;
    }
    if (project.saving && project.savePromise) {
      var inFlightOk = false;
      try {
        inFlightOk = await project.savePromise;
      } catch (err) {
        inFlightOk = false;
      }
      if (!project) {
        return false;
      }
      if (!project.dirty) {
        return !!inFlightOk && !project.lastError;
      }
      return saveConfigNow(fromAuto);
    }

    var writeConfig = project.configDirty || (!fromAuto && !project.targetDirty && !project.assetsDirty);
    var writeTarget = project.targetDirty || (!fromAuto && !project.configDirty && !project.assetsDirty);
    var writeAssets = project.assetsDirty || (!fromAuto && !project.configDirty && !project.targetDirty);
    if (!writeConfig && !writeTarget && !writeAssets) {
      return true;
    }
    var configSnapshot = null;
    var targetSnapshot = null;
    var assetsSnapshot = null;
    try {
      if (writeConfig) {
        configSnapshot = serializeProjectConfigDocument();
      }
      if (writeTarget) {
        targetSnapshot = serializeInkingConfigDocument();
      }
      if (writeAssets) {
        assetsSnapshot = serializeAssetLibraryDocument();
      }
    } catch (err) {
      project.lastError = err && err.message ? err.message : String(err);
      updateProjectStatus();
      toast('保存失败：' + project.lastError);
      return false;
    }

    var active = project;
    if (writeConfig) {
      active.configDirty = false;
    }
    if (writeTarget) {
      active.targetDirty = false;
    }
    if (writeAssets) {
      active.assetsDirty = false;
    }
    active.dirty = active.configDirty || active.targetDirty || active.assetsDirty;
    active.saving = true;
    active.lastError = null;
    syncActionState(!hasBlockingErrors);

    var promise = (async function () {
      var ok = true;
      var writeErrors = [];
      if (writeConfig) {
        try {
          await writeTextToHandle(
            active.configDirHandle || active.handle,
            active.configFileName || Project.PROJECT_FILE_NAME,
            configSnapshot
          );
        } catch (err) {
          ok = false;
          active.configDirty = true;
          writeErrors.push((active.configName || 'config.json') + '：' +
            (err && err.message ? err.message : String(err)));
        }
      }
      if (writeTarget) {
        try {
          await writeTextToHandle(
            active.targetDirHandle || active.configDirHandle || active.handle,
            active.targetFileName || Project.INKING_CONFIG_FILE_NAME,
            targetSnapshot
          );
        } catch (err) {
          ok = false;
          active.targetDirty = true;
          writeErrors.push((active.targetName || 'InkingConfig.json') + '：' +
            (err && err.message ? err.message : String(err)));
        }
      }
      if (writeAssets) {
        try {
          await writeTextToHandle(
            active.assetDirHandle || active.configDirHandle || active.handle,
            active.assetFileName || Project.ASSET_LIBRARY_FILE_NAME,
            assetsSnapshot
          );
        } catch (err) {
          ok = false;
          active.assetsDirty = true;
          writeErrors.push((active.assetName || 'AssetLibrary.json') + '：' +
            (err && err.message ? err.message : String(err)));
        }
      }
      active.saving = false;
      active.dirty = active.configDirty || active.targetDirty || active.assetsDirty;
      if (ok) {
        active.lastError = null;
      } else {
        active.lastError = writeErrors.join('；');
        toast('写入配置失败：' + active.lastError);
      }
      active.savePromise = null;
      if (project === active) {
        syncActionState(!hasBlockingErrors);
        if (active.dirty && ok && !hasBlockingErrors) {
          scheduleAutoSave();
        }
      }
      return ok;
    })();

    active.savePromise = promise;
    return await promise;
  }

  async function handleSaveClick() {
    if (!project) {
      toast('先打开 CXXCSS 文件夹');
      return;
    }
    if (project.error) {
      toast('配置文件有错误，修正后重新读取');
      return;
    }
    if (hasBlockingErrors) {
      toast('配置有错误，请先修正');
      return;
    }
    if (!project.writable) {
      downloadConfigJson();
      return;
    }
    var ok = await saveConfigNow(false);
    if (ok) {
      toast('已保存到项目文件');
    }
  }

  function triggerDownload(text, fileName, mime) {
    var blob = new Blob([text], { type: mime || 'text/plain;charset=utf-8' });
    var url = URL.createObjectURL(blob);
    var link = document.createElement('a');
    link.href = url;
    link.download = fileName;
    document.body.appendChild(link);
    link.click();
    link.remove();
    setTimeout(function () {
      URL.revokeObjectURL(url);
    }, 1500);
  }

  function downloadConfigJson() {
    if (!project || project.error || hasBlockingErrors || otherViewBlockingError()) {
      toast('配置有错误，无法导出');
      return;
    }
    triggerDownload(
      serializeProjectConfigDocument(),
      Project.PROJECT_FILE_NAME,
      'application/json;charset=utf-8'
    );
    triggerDownload(
      serializeInkingConfigDocument(),
      Project.INKING_CONFIG_FILE_NAME,
      'application/json;charset=utf-8'
    );
    triggerDownload(
      serializeAssetLibraryDocument(),
      Project.ASSET_LIBRARY_FILE_NAME,
      'application/json;charset=utf-8'
    );
    toast('已导出 config.json、InkingConfig.json 与 AssetLibrary.json');
  }

  async function bindOutputDirectory() {
    if (!project || !project.writable) {
      toast('只读载入无法绑定输出目录；生成时会下载文件');
      return false;
    }
    if (!hasDirectoryPicker()) {
      toast('当前浏览器不支持写入目录，生成时会下载文件');
      return false;
    }
    if (hasBlockingErrors || otherViewBlockingError()) {
      toast('请先修正配置错误再绑定输出目录');
      return false;
    }
    var isAsset = viewMode === 'asset';
    var dirConfigKey = isAsset ? 'generate.sourceDirectory' : 'generate.directory';
    var dirValue = isAsset ? state.generateSourceDirectory : state.generateDirectory;
    try {
      var selected = await window.showDirectoryPicker({ id: 'cxxcss-output', mode: 'readwrite' });
      var expected = expectedOutputFolderName();
      if (expected && selected.name !== expected) {
        if (!window.confirm('config.json 的 ' + dirConfigKey + ' 是「' + dirValue +
            '」（目录名「' + expected + '」），\n但你选择了「' + selected.name + '」。仍要绑定这个目录吗？')) {
          return false;
        }
      }
      if (isAsset) {
        project.assetOutputHandle = selected;
      } else {
        project.outputHandle = selected;
      }
      syncOutputBindingUI();
      updateProjectStatus();
      toast('已绑定输出目录：' + selected.name);
      return true;
    } catch (err) {
      if (err && err.name === 'AbortError') {
        return false;
      }
      toast('绑定输出目录失败：' + (err && err.message ? err.message : err));
      return false;
    }
  }

  async function generateOutput() {
    if (!project || project.error) {
      toast('请先打开有效的 CXXCSS 项目');
      return;
    }
    if (hasBlockingErrors || otherViewBlockingError()) {
      toast('请先修正配置错误');
      return;
    }
    var target = getActiveTarget();
    if (!project.writable) {
      downloadCode();
      return;
    }
    if (!hasDirectoryPicker()) {
      downloadCode();
      return;
    }
    if (!currentOutputHandle()) {
      // 目录选择器必须在用户手势的同步调用链里打开，不能先 await 文件写入
      var bound = await bindOutputDirectory();
      if (!bound) {
        return;
      }
    }
    if (project.dirty || project.saving) {
      var saved = await saveConfigNow(false);
      if (!saved) {
        return;
      }
    }
    var handle = currentOutputHandle();
    try {
      await writeTextToHandle(handle, target.fileName, lastValidCode);
      toast('已生成 ' + outputDisplayPath());
    } catch (err) {
      var message = err && err.message ? err.message : String(err);
      if (err && (err.name === 'NotAllowedError' || err.name === 'SecurityError' || err.name === 'NotFoundError')) {
        if (viewMode === 'asset') {
          project.assetOutputHandle = null;
        } else {
          project.outputHandle = null;
        }
        syncOutputBindingUI();
        updateProjectStatus();
      }
      toast('写入 ' + target.fileName + ' 失败：' + message + '；可重新绑定目录或使用“下载”');
    }
  }

  /* ---------- Export actions ---------- */

  function fallbackCopy(text) {
    var area = document.createElement('textarea');
    area.value = text;
    area.setAttribute('readonly', '');
    area.style.position = 'fixed';
    area.style.top = '-9999px';
    area.style.left = '-9999px';
    area.style.opacity = '0';
    document.body.appendChild(area);
    area.select();
    var ok = false;
    try {
      ok = document.execCommand('copy');
    } catch (err) {
      ok = false;
    }
    area.remove();
    toast(ok ? '已复制代码' : '复制失败，请手动选中代码');
  }

  function copyCode() {
    if (!project || project.error || hasBlockingErrors || !lastValidCode) {
      toast('请先修正配置错误');
      return;
    }
    var text = lastValidCode;
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(text).then(function () {
        toast('已复制代码');
      }, function () {
        fallbackCopy(text);
      });
    } else {
      fallbackCopy(text);
    }
  }

  function downloadCode() {
    if (!project || project.error || hasBlockingErrors || !lastValidCode) {
      toast('请先修正配置错误');
      return;
    }
    var target = getActiveTarget();
    triggerDownload(lastValidCode, target.fileName, 'text/plain;charset=utf-8');
    toast('已下载 ' + target.fileName);
  }

  /* ---------- Wiring ---------- */

  function bindEvents() {
    editorRoot.addEventListener('input', onEditorInput);
    editorRoot.addEventListener('change', onEditorChange);
    editorRoot.addEventListener('focusout', onEditorFocusOut);
    editorRoot.addEventListener('focusin', onEditorFocusIn);
    editorRoot.addEventListener('click', onEditorClick);

    projectTreeEl.addEventListener('click', function (event) {
      var item = event.target && event.target.closest ? event.target.closest('[data-tree-view]') : null;
      if (item) {
        setViewMode(item.dataset.treeView);
      }
    });
    projectTreeEl.addEventListener('keydown', function (event) {
      if (event.key !== 'Enter' && event.key !== ' ') {
        return;
      }
      var item = event.target && event.target.closest ? event.target.closest('[data-tree-view]') : null;
      if (item) {
        event.preventDefault();
        setViewMode(item.dataset.treeView);
      }
    });

    if (assetImportInput) {
      assetImportInput.addEventListener('change', function (event) {
        handleAssetImportFiles(event.target.files);
      });
    }

    copyBtn.addEventListener('click', copyCode);
    downloadBtn.addEventListener('click', downloadCode);
    openProjectBtn.addEventListener('click', openProjectWithPicker);
    sidebarOpenBtn.addEventListener('click', openProjectWithPicker);
    saveConfigBtn.addEventListener('click', handleSaveClick);
    generateBtn.addEventListener('click', generateOutput);
    fallbackInput.addEventListener('change', function (event) {
      openProjectFromFallbackFiles(event.target.files);
    });

    document.addEventListener('keydown', function (event) {
      if ((event.ctrlKey || event.metaKey) && !event.shiftKey && !event.altKey &&
          event.key.toLowerCase() === 's') {
        event.preventDefault();
        handleSaveClick();
      }
    });

    window.addEventListener('beforeunload', function (event) {
      if (project && project.dirty) {
        event.preventDefault();
        event.returnValue = '';
      }
    });
  }

  function init() {
    bindEvents();
    renderWelcomeView();
  }

  init();
})();
