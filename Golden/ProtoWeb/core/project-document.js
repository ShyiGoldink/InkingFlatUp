(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }
  root.CXXCSSProject = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  var PROJECT_FILE_NAME = 'config.json';
  var INKING_CONFIG_FILE_NAME = 'InkingConfig.json';
  var ASSET_LIBRARY_FILE_NAME = 'AssetLibrary.json';
  var PROJECT_SCHEMA = 'cxxcss-project';
  var INKING_CONFIG_SCHEMA = 'cxxcss-inking-config';
  var ASSET_LIBRARY_SCHEMA = 'cxxcss-asset-library';
  var VERSION = 1;
  var DEFAULT_DIRECTORY = '../include';
  var DEFAULT_SOURCE_DIRECTORY = '../src/asset';
  var MAX_ASSET_ID = 4294967295;
  // 图集坐标直接落到 C++ InkingAssetEntry 的 int atlasX/Y/W/H，上限取 32 位有符号整数
  var ATLAS_INT_MAX = 2147483647;
  var ATLAS_COORD_KEYS = ['atlasX', 'atlasY', 'atlasW', 'atlasH'];
  var ASSET_ENTRY_KEYS = ['assetId', 'name', 'remarks', 'atlasAssetId', 'atlasX', 'atlasY', 'atlasW', 'atlasH'];
  var DEFAULT_PROJECT_ASSET_PATH = 'Asset';
  var DEFAULT_STARTUP_SCENE = 'MainScene';
  var DEFAULT_ASSET_FOLDER = 'Asset';
  var DEFAULT_COMPONENT_FOLDERS = ['Button', 'Panel', 'Label', 'Image', 'Text', 'Theme', 'Atlas'];
  // Golden 默认提供的两个资源：锁定在资源库中，不可改动编号/名称/备注，也不可移除
  var DEFAULT_ICON_ASSET_ID = 1;
  var DEFAULT_ICON_ASSET_NAME = 'Icon/inking-logo.png';
  var DEFAULT_ICON_REMARKS = '示例图标（Golden 默认提供）';
  var DEFAULT_FONT_ASSET_ID = 2;
  var DEFAULT_FONT_ASSET_NAME = 'Font/LXGWWenKaiLite-Regular.ttf';
  var DEFAULT_FONT_REMARKS = '项目默认字体（LXGW WenKai Lite）';
  var DEFAULT_ASSETS = [
    { assetId: DEFAULT_ICON_ASSET_ID, name: DEFAULT_ICON_ASSET_NAME, remarks: DEFAULT_ICON_REMARKS },
    { assetId: DEFAULT_FONT_ASSET_ID, name: DEFAULT_FONT_ASSET_NAME, remarks: DEFAULT_FONT_REMARKS }
  ];
  var DEFAULT_PROJECT_COMMENTS = [
    'Golden 项目配置：只描述项目本身（生成到哪里），不包含 InkingConfig 的主题 / 颜色 / 设计 / 窗口。',
    'CXXCSS 文件夹即项目：config.json（本文件）+ InkingConfig.json（InkingConfig 配置）+ 若干组件文件夹。',
    'generate.directory：生成物输出目录，相对 CXXCSS 文件夹解释，默认 ../include。'
  ];
  var DEFAULT_INKING_COMMENTS = [
    'InkingConfig 配置：由 Golden 读取后生成同级的 InkingConfig.h。',
    '与 Golden 项目配置 config.json 分离：这里只管颜色键、主题、初始主题、设计尺寸、默认场景、窗口选项。',
    'startupScene 是默认场景名（InkingWindow::Show/Open 未显式传场景时渲染它），默认 MainScene。',
    '颜色值为 8 位十六进制 AARRGGBB；colorKeys 按 ColorKey 枚举顺序列出，Background 固定第一位，Count 哨兵不写。',
    'tags 只列追加在原生 Tag（Window / Scene / Component / Field / Void）之后的项；原生五项固定不可改。',
    'themes[].colors 必须与 colorKeys 一一对应；currentTheme 必须是 themes 中某一项的 name。'
  ];
  var DEFAULT_ASSET_LIBRARY_COMMENTS = [
    '资源库配置：由 Golden 读取并生成 src/asset/InkingAssetLibrary.cpp，是本项目资源的唯一真相源。',
    'assets[].assetId：不重复的资源编号（正整数；0 保留为无效）。',
    'assets[].name：相对资源根（Asset/）的路径，子文件夹以 / 分隔，如 Icon/inking-logo.png。',
    'assets[].remarks：资源备注，可为空字符串。',
    'assets[].atlasAssetId：0 或不写表示独立资源（图集大图也是独立资源）；非 0 表示图集子图，指向图集页条目的 assetId，并配 atlasX/atlasY/atlasW/atlasH（TexturePacker frame 的 x/y/w/h）；不能指向自己或另一个子图。',
    '编号 1（Icon/inking-logo.png）与编号 2（Font/LXGWWenKaiLite-Regular.ttf）是 Golden 默认资源，不可改动或移除。'
  ];

  function createDefaultAssets() {
    return DEFAULT_ASSETS.map(function (item) {
      return { assetId: item.assetId, name: item.name, remarks: item.remarks };
    });
  }

  // 是否属于默认资源（按编号或名称任一命中；用于 UI 锁定与保险判断）
  function isDefaultAssetEntry(entry) {
    if (!entry || typeof entry !== 'object') {
      return false;
    }
    var name = typeof entry.name === 'string' ? normalizeAssetName(entry.name) : null;
    return DEFAULT_ASSETS.some(function (item) {
      return entry.assetId === item.assetId || name === item.name;
    });
  }

  // 是否图集子图（atlasAssetId 非 0）
  function isAtlasSpriteEntry(entry) {
    return !!entry && typeof entry === 'object' &&
      typeof entry.atlasAssetId === 'number' && entry.atlasAssetId !== 0;
  }

  function hasOwn(obj, key) {
    return Object.prototype.hasOwnProperty.call(obj, key);
  }

  // 单条目内的图集字段校验；返回规范化后的 atlasAssetId（0 = 独立资源/图集页）
  // 需要跨条目的"指向存在 / 不能嵌套"由 validateAtlasReferences 另行检查
  function validateEntryAtlasFields(item, base, errors) {
    var atlasId = 0;
    if (hasOwn(item, 'atlasAssetId')) {
      var rawId = item.atlasAssetId;
      if (typeof rawId !== 'number' || !Number.isInteger(rawId) ||
          rawId < 0 || rawId > MAX_ASSET_ID) {
        errors.push({
          path: base + '.atlasAssetId',
          message: 'atlasAssetId 必须是 0–' + MAX_ASSET_ID + ' 的整数（0 表示独立资源/图集页）'
        });
        return 0;
      }
      atlasId = rawId;
    }
    if (atlasId === 0) {
      ATLAS_COORD_KEYS.forEach(function (key) {
        if (hasOwn(item, key) && item[key] !== 0) {
          errors.push({
            path: base + '.' + key,
            message: '独立资源（atlasAssetId 为 0 或未写）不能填写 ' + key + '；图集坐标只用于图集子图'
          });
        }
      });
      return 0;
    }
    ['atlasX', 'atlasY'].forEach(function (key) {
      if (!hasOwn(item, key)) {
        errors.push({ path: base + '.' + key, message: '图集子图缺少 ' + key + '（frame 的 x/y）' });
      } else if (typeof item[key] !== 'number' || !Number.isInteger(item[key]) ||
                 item[key] < 0 || item[key] > ATLAS_INT_MAX) {
        errors.push({ path: base + '.' + key, message: key + ' 必须是 0–' + ATLAS_INT_MAX + ' 的整数' });
      }
    });
    ['atlasW', 'atlasH'].forEach(function (key) {
      if (!hasOwn(item, key)) {
        errors.push({ path: base + '.' + key, message: '图集子图缺少 ' + key + '（frame 的 w/h）' });
      } else if (typeof item[key] !== 'number' || !Number.isInteger(item[key]) ||
                 item[key] < 1 || item[key] > ATLAS_INT_MAX) {
        errors.push({ path: base + '.' + key, message: key + ' 必须是 1–' + ATLAS_INT_MAX + ' 的整数' });
      }
    });
    if (hasOwn(item, 'assetId') && item.assetId === atlasId) {
      errors.push({ path: base + '.atlasAssetId', message: 'atlasAssetId 不能指向自己' });
    }
    return atlasId;
  }

  // 跨条目图集引用：目标必须存在且不能是另一个图集子图（禁止图集套图集）
  function validateAtlasReferences(assets, errors) {
    var byId = new Map();
    assets.forEach(function (item, index) {
      if (isPlainObject(item) && typeof item.assetId === 'number' &&
          Number.isInteger(item.assetId) && !byId.has(item.assetId)) {
        byId.set(item.assetId, index);
      }
    });
    assets.forEach(function (item, index) {
      if (!isPlainObject(item)) {
        return;
      }
      var atlasId = item.atlasAssetId;
      if (typeof atlasId !== 'number' || !Number.isInteger(atlasId) || atlasId <= 0) {
        return;
      }
      if (item.assetId === atlasId) {
        return; // 自指已由 validateEntryAtlasFields 报过
      }
      if (!byId.has(atlasId)) {
        errors.push({
          path: 'assets[' + index + '].atlasAssetId',
          message: 'atlasAssetId 指向的资源不存在：' + atlasId
        });
        return;
      }
      var targetIndex = byId.get(atlasId);
      var target = assets[targetIndex];
      if (typeof target.atlasAssetId === 'number' && target.atlasAssetId !== 0) {
        errors.push({
          path: 'assets[' + index + '].atlasAssetId',
          message: 'atlasAssetId 不能指向图集子图 assets[' + targetIndex + ']（图集子图不能再套图集）'
        });
      }
    });
  }

  function normalizeHex(value) {
    if (typeof value !== 'string') {
      return null;
    }
    var s = value.trim();
    s = s.replace(/^#/, '');
    s = s.replace(/^0x/i, '');
    s = s.replace(/u$/i, '');
    if (/^[0-9a-fA-F]{6}$/.test(s)) {
      s = 'FF' + s;
    }
    if (!/^[0-9a-fA-F]{8}$/.test(s)) {
      return null;
    }
    return s.toUpperCase();
  }

  function isPlainObject(value) {
    return value !== null && typeof value === 'object' && !Array.isArray(value);
  }

  function isCommentValue(value) {
    if (typeof value === 'string') {
      return true;
    }
    return Array.isArray(value) && value.every(function (item) {
      return typeof item === 'string';
    });
  }

  function isDesignNumber(value) {
    return typeof value === 'number' && Number.isInteger(value) && value >= 1 && value <= 16384;
  }

  function hasControlChars(value) {
    return /[\u0000-\u001f\u007f]/.test(value);
  }

  function isAbsoluteLocalPath(value) {
    return /^\//.test(value) ||
      /^[A-Za-z]:[\\/]/.test(value) ||
      /^\\\\/.test(value);
  }

  function isRelativeLocalPath(value) {
    return !/^[A-Za-z]:/.test(value) && !/^[\\/]/.test(value);
  }

  // 资源名称/子目录：相对资源根（Asset/）的路径，统一用 / 分隔
  function normalizeAssetName(value) {
    if (typeof value !== 'string') {
      return value;
    }
    return value.trim().replace(/\\/g, '/');
  }

  // 返回 null 表示合法；否则返回具体原因。name 与子文件夹路径共用
  function assetPathError(value) {
    if (typeof value !== 'string' || value.trim() === '') {
      return '路径不能为空';
    }
    if (hasControlChars(value)) {
      return '路径不能包含控制字符或换行';
    }
    var path = normalizeAssetName(value);
    if (/^\//.test(path)) {
      return '必须是相对路径（不能以 / 开头）';
    }
    if (/^[A-Za-z]:/.test(path)) {
      return '必须是相对路径（不能以盘符开头）';
    }
    if (/\/$/.test(path)) {
      return '不能以 / 结尾';
    }
    var parts = path.split('/');
    for (var i = 0; i < parts.length; i++) {
      if (parts[i] === '') {
        return '不能包含空的目录段（//）';
      }
      if (parts[i] === '.' || parts[i] === '..') {
        return '不能包含 . 或 .. 目录段';
      }
    }
    return null;
  }

  function unknownKeysError(obj, allowed, prefix, errors) {
    Object.keys(obj).forEach(function (key) {
      if (allowed.indexOf(key) === -1) {
        errors.push({
          path: prefix ? prefix + '.' + key : key,
          message: '不认识的字段（允许：' + allowed.join('、') + '）'
        });
      }
    });
  }

  function parseJsonText(text) {
    try {
      return { ok: true, doc: JSON.parse(text), error: null };
    } catch (err) {
      return { ok: false, doc: null, error: err && err.message ? err.message : String(err) };
    }
  }

  function validateProjectDocument(doc) {
    var errors = [];
    if (!isPlainObject(doc)) {
      return [{ path: PROJECT_FILE_NAME, message: '顶层必须是 JSON 对象' }];
    }

    var allowed = ['$comment', 'schema', 'version', 'generate'];
    Object.keys(doc).forEach(function (key) {
      if (allowed.indexOf(key) !== -1) {
        return;
      }
      if (['colorKeys', 'tags', 'themes', 'currentTheme', 'design', 'startupScene', 'window', 'zoomLevels',
        'projectAssetPath', 'assetPath', 'assetEncryption'].indexOf(key) !== -1) {
        errors.push({
          path: key,
          message: 'InkingConfig 的数据不放在 config.json；请放到 ' + INKING_CONFIG_FILE_NAME
        });
      } else {
        errors.push({
          path: key,
          message: '不认识的字段（允许：' + allowed.join('、') + '）'
        });
      }
    });

    if (Object.prototype.hasOwnProperty.call(doc, '$comment') && !isCommentValue(doc.$comment)) {
      errors.push({ path: '$comment', message: '$comment 必须是字符串，或字符串数组' });
    }
    if (Object.prototype.hasOwnProperty.call(doc, 'schema') && doc.schema !== PROJECT_SCHEMA) {
      errors.push({ path: 'schema', message: 'schema 必须是 "' + PROJECT_SCHEMA + '"' });
    }
    if (Object.prototype.hasOwnProperty.call(doc, 'version') &&
        (typeof doc.version !== 'number' || doc.version !== VERSION)) {
      errors.push({ path: 'version', message: 'version 必须是 ' + VERSION });
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'generate')) {
      if (!isPlainObject(doc.generate)) {
        errors.push({ path: 'generate', message: 'generate 必须是对象' });
      } else {
        unknownKeysError(doc.generate, ['directory', 'sourceDirectory'], 'generate', errors);
        ['directory', 'sourceDirectory'].forEach(function (key) {
          if (!Object.prototype.hasOwnProperty.call(doc.generate, key)) {
            return;
          }
          if (typeof doc.generate[key] !== 'string' || doc.generate[key].trim() === '') {
            errors.push({ path: 'generate.' + key, message: '输出目录必须是非空字符串' });
          } else if (/[\u0000-\u001f]/.test(doc.generate[key])) {
            errors.push({ path: 'generate.' + key, message: '输出目录不能包含控制字符或换行' });
          }
        });
      }
    }

    return errors;
  }

  function validateInkingConfigDocument(doc) {
    var errors = [];
    if (!isPlainObject(doc)) {
      return [{ path: INKING_CONFIG_FILE_NAME, message: '顶层必须是 JSON 对象' }];
    }

    unknownKeysError(doc, [
      '$comment', 'schema', 'version', 'colorKeys', 'tags',
      'themes', 'currentTheme', 'design', 'startupScene', 'window', 'zoomLevels',
      'projectAssetPath', 'assetPath', 'assetEncryption'
    ], '', errors);

    if (Object.prototype.hasOwnProperty.call(doc, '$comment') && !isCommentValue(doc.$comment)) {
      errors.push({ path: '$comment', message: '$comment 必须是字符串，或字符串数组' });
    }
    if (Object.prototype.hasOwnProperty.call(doc, 'schema') && doc.schema !== INKING_CONFIG_SCHEMA) {
      errors.push({ path: 'schema', message: 'schema 必须是 "' + INKING_CONFIG_SCHEMA + '"' });
    }
    if (Object.prototype.hasOwnProperty.call(doc, 'version') &&
        (typeof doc.version !== 'number' || doc.version !== VERSION)) {
      errors.push({ path: 'version', message: 'version 必须是 ' + VERSION });
    }

    var colorKeys = null;
    if (!Object.prototype.hasOwnProperty.call(doc, 'colorKeys')) {
      errors.push({ path: 'colorKeys', message: '缺少 colorKeys（按枚举顺序列出颜色键名）' });
    } else if (!Array.isArray(doc.colorKeys) || doc.colorKeys.length === 0) {
      errors.push({ path: 'colorKeys', message: 'colorKeys 必须是非空字符串数组' });
    } else if (!doc.colorKeys.every(function (name) { return typeof name === 'string'; })) {
      errors.push({ path: 'colorKeys', message: 'colorKeys 的每一项都必须是字符串' });
    } else {
      colorKeys = doc.colorKeys.slice();
      if (colorKeys[0] !== 'Background') {
        errors.push({ path: 'colorKeys[0]', message: 'colorKeys 第一位必须是 "Background"（固定为 0）' });
      }
      if (colorKeys.some(function (name) { return name.length === 0; })) {
        errors.push({ path: 'colorKeys', message: 'colorKeys 里不能有空名称' });
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'tags')) {
      if (!Array.isArray(doc.tags)) {
        errors.push({ path: 'tags', message: 'tags 必须是字符串数组（只列原生 Tag 之后的追加项）' });
      } else if (!doc.tags.every(function (name) { return typeof name === 'string'; })) {
        errors.push({ path: 'tags', message: 'tags 的每一项都必须是字符串' });
      } else {
        doc.tags.forEach(function (name, index) {
          if (name.length === 0) {
            errors.push({ path: 'tags[' + index + ']', message: 'Tag 名称不能为空' });
          }
        });
      }
    }

    var themeNames = [];
    if (!Object.prototype.hasOwnProperty.call(doc, 'themes')) {
      errors.push({ path: 'themes', message: '缺少 themes 数组（至少一个主题）' });
    } else if (!Array.isArray(doc.themes) || doc.themes.length === 0) {
      errors.push({ path: 'themes', message: 'themes 必须是非空数组' });
    } else {
      var colorKeySet = colorKeys ? new Set(colorKeys) : null;
      doc.themes.forEach(function (theme, index) {
        var base = 'themes[' + index + ']';
        if (!isPlainObject(theme)) {
          errors.push({ path: base, message: '主题必须是对象' });
          return;
        }
        unknownKeysError(theme, ['name', 'colors'], base, errors);
        if (typeof theme.name !== 'string') {
          errors.push({ path: base + '.name', message: '主题 name 必须是字符串' });
        } else {
          themeNames.push(theme.name);
        }
        if (!isPlainObject(theme.colors)) {
          errors.push({ path: base + '.colors', message: '主题 colors 必须是对象（颜色键 → AARRGGBB）' });
          return;
        }
        if (colorKeySet) {
          Object.keys(theme.colors).forEach(function (key) {
            if (!colorKeySet.has(key)) {
              errors.push({ path: base + '.colors.' + key, message: '颜色键「' + key + '」不在 colorKeys 中' });
            }
          });
          colorKeys.forEach(function (key) {
            if (!Object.prototype.hasOwnProperty.call(theme.colors, key)) {
              errors.push({ path: base + '.colors.' + key, message: '缺少颜色键「' + key + '」的值' });
            }
          });
        }
        Object.keys(theme.colors).forEach(function (key) {
          if (normalizeHex(theme.colors[key]) === null) {
            errors.push({
              path: base + '.colors.' + key,
              message: '颜色值必须是 8 位十六进制 AARRGGBB（也接受 6 位 RGB，自动补 FF 前缀）'
            });
          }
        });
      });
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'currentTheme')) {
      if (typeof doc.currentTheme !== 'string') {
        errors.push({ path: 'currentTheme', message: 'currentTheme 必须是字符串（主题 name）' });
      } else if (themeNames.length > 0 && themeNames.indexOf(doc.currentTheme) === -1) {
        errors.push({ path: 'currentTheme', message: 'currentTheme「' + doc.currentTheme + '」不在 themes 中' });
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'design')) {
      if (!isPlainObject(doc.design)) {
        errors.push({ path: 'design', message: 'design 必须是对象' });
      } else {
        unknownKeysError(doc.design, ['width', 'height'], 'design', errors);
        if (!isDesignNumber(doc.design.width)) {
          errors.push({ path: 'design.width', message: '设计宽度必须是 1–16384 的整数' });
        }
        if (!isDesignNumber(doc.design.height)) {
          errors.push({ path: 'design.height', message: '设计高度必须是 1–16384 的整数' });
        }
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'startupScene')) {
      if (typeof doc.startupScene !== 'string') {
        errors.push({ path: 'startupScene', message: 'startupScene 必须是字符串（默认场景名）' });
      } else if (doc.startupScene.trim() === '') {
        errors.push({ path: 'startupScene', message: 'startupScene 不能为空' });
      } else if (hasControlChars(doc.startupScene)) {
        errors.push({ path: 'startupScene', message: 'startupScene 不能包含控制字符或换行' });
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'window')) {
      if (!isPlainObject(doc.window)) {
        errors.push({ path: 'window', message: 'window 必须是对象' });
      } else {
        unknownKeysError(doc.window, [
          'borderless', 'transparent', 'roundedCorners', 'backdrop', 'fullscreen', 'alwaysOnTop'
        ], 'window', errors);
        ['borderless', 'transparent', 'roundedCorners', 'fullscreen', 'alwaysOnTop'].forEach(function (key) {
          if (Object.prototype.hasOwnProperty.call(doc.window, key) &&
              typeof doc.window[key] !== 'boolean') {
            errors.push({ path: 'window.' + key, message: key + ' 必须是布尔值' });
          }
        });
        if (Object.prototype.hasOwnProperty.call(doc.window, 'backdrop') &&
            normalizeHex(doc.window.backdrop) === null) {
          errors.push({
            path: 'window.backdrop',
            message: 'backdrop 必须是 8 位十六进制 AARRGGBB'
          });
        }
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'zoomLevels')) {
      if (!Array.isArray(doc.zoomLevels)) {
        errors.push({ path: 'zoomLevels', message: 'zoomLevels 必须是数字数组（范围 0.25–4.0）' });
      } else {
        doc.zoomLevels.forEach(function (value, index) {
          if (typeof value !== 'number' || !Number.isFinite(value) ||
              value < 0.25 || value > 4.0) {
            errors.push({
              path: 'zoomLevels[' + index + ']',
              message: '缩放档位需为 0.25–4.0 之间的数字'
            });
          }
        });
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'projectAssetPath')) {
      if (typeof doc.projectAssetPath !== 'string') {
        errors.push({ path: 'projectAssetPath', message: 'projectAssetPath 必须是字符串（默认 Asset，基于 CXXCSS；或本机绝对路径）' });
      } else if (hasControlChars(doc.projectAssetPath)) {
        errors.push({ path: 'projectAssetPath', message: 'projectAssetPath 不能包含控制字符或换行' });
      } else if (doc.projectAssetPath !== '' &&
        !isRelativeLocalPath(doc.projectAssetPath) &&
        !isAbsoluteLocalPath(doc.projectAssetPath)) {
        errors.push({ path: 'projectAssetPath', message: 'projectAssetPath 必须是空（默认 Asset）、相对项目的路径或本机绝对路径' });
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'assetPath')) {
      if (typeof doc.assetPath !== 'string') {
        errors.push({ path: 'assetPath', message: 'assetPath 必须是字符串（相对路径）' });
      } else if (doc.assetPath.trim() === '') {
        errors.push({ path: 'assetPath', message: 'assetPath 不能为空' });
      } else if (hasControlChars(doc.assetPath)) {
        errors.push({ path: 'assetPath', message: 'assetPath 不能包含控制字符或换行' });
      } else if (!isRelativeLocalPath(doc.assetPath)) {
        errors.push({ path: 'assetPath', message: 'assetPath 必须是相对路径（不能以 /、\\ 或盘符开头）' });
      }
    }

    if (Object.prototype.hasOwnProperty.call(doc, 'assetEncryption')) {
      if (doc.assetEncryption !== 'none') {
        errors.push({ path: 'assetEncryption', message: 'assetEncryption 目前只能选择 none' });
      }
    }

    return errors;
  }

  // 默认资源锁定校验：必须存在两个默认资源，且编号/名称/备注不能被改动
  function validateDefaultAssets(assets, errors) {
    DEFAULT_ASSETS.forEach(function (def) {
      var byId = -1;
      var byName = -1;
      assets.forEach(function (item, index) {
        if (!isPlainObject(item)) {
          return;
        }
        if (item.assetId === def.assetId) {
          byId = index;
        }
        if (typeof item.name === 'string' && normalizeAssetName(item.name) === def.name) {
          byName = index;
        }
      });
      if (byId === -1 && byName === -1) {
        errors.push({
          path: 'assets',
          message: '缺少默认资源 #' + def.assetId + '「' + def.name + '」（Golden 默认资源不可移除）'
        });
        return;
      }
      if (byId === -1) {
        errors.push({
          path: 'assets[' + byName + '].assetId',
          message: '默认资源「' + def.name + '」的编号必须是 ' + def.assetId + '，不能改动'
        });
        return;
      }
      if (typeof assets[byId].name === 'string' && normalizeAssetName(assets[byId].name) !== def.name) {
        errors.push({
          path: 'assets[' + byId + '].name',
          message: '编号 ' + def.assetId + ' 是默认资源「' + def.name + '」，名称不能改动'
        });
      }
      if (assets[byId].remarks !== def.remarks) {
        errors.push({
          path: 'assets[' + byId + '].remarks',
          message: '默认资源「' + def.name + '」的备注不可改动（应为「' + def.remarks + '」）'
        });
      }
      if (typeof assets[byId].atlasAssetId === 'number' && assets[byId].atlasAssetId !== 0) {
        errors.push({
          path: 'assets[' + byId + '].atlasAssetId',
          message: '默认资源「' + def.name + '」是独立资源，不能作为图集子图（atlasAssetId 必须为 0 或不写）'
        });
      }
      if (byName !== -1 && byName !== byId) {
        errors.push({
          path: 'assets[' + byName + '].assetId',
          message: '默认资源「' + def.name + '」的编号必须是 ' + def.assetId + '，不能改动'
        });
      }
    });
  }

  function validateAssetLibraryDocument(doc) {
    var errors = [];
    if (!isPlainObject(doc)) {
      return [{ path: ASSET_LIBRARY_FILE_NAME, message: '顶层必须是 JSON 对象' }];
    }

    unknownKeysError(doc, ['$comment', 'schema', 'version', 'assets'], '', errors);
    if (Object.prototype.hasOwnProperty.call(doc, '$comment') && !isCommentValue(doc.$comment)) {
      errors.push({ path: '$comment', message: '$comment 必须是字符串，或字符串数组' });
    }
    if (Object.prototype.hasOwnProperty.call(doc, 'schema') && doc.schema !== ASSET_LIBRARY_SCHEMA) {
      errors.push({ path: 'schema', message: 'schema 必须是 "' + ASSET_LIBRARY_SCHEMA + '"' });
    }
    if (Object.prototype.hasOwnProperty.call(doc, 'version') &&
        (typeof doc.version !== 'number' || doc.version !== VERSION)) {
      errors.push({ path: 'version', message: 'version 必须是 ' + VERSION });
    }
    if (Object.prototype.hasOwnProperty.call(doc, 'assets') && !Array.isArray(doc.assets)) {
      errors.push({ path: 'assets', message: 'assets 必须是数组' });
    }

    var assets = Array.isArray(doc.assets) ? doc.assets : [];
    var seenIds = new Map();
    var seenNames = new Map();
    assets.forEach(function (item, index) {
      var base = 'assets[' + index + ']';
      if (!isPlainObject(item)) {
        errors.push({ path: base, message: '资源项必须是对象' });
        return;
      }
      unknownKeysError(item, ASSET_ENTRY_KEYS, base, errors);

      if (!Object.prototype.hasOwnProperty.call(item, 'assetId')) {
        errors.push({ path: base + '.assetId', message: '缺少 assetId（不重复的正整数；0 保留为无效）' });
      } else if (typeof item.assetId !== 'number' || !Number.isInteger(item.assetId) ||
                 item.assetId < 1 || item.assetId > MAX_ASSET_ID) {
        errors.push({ path: base + '.assetId', message: 'assetId 必须是 1–' + MAX_ASSET_ID + ' 的整数（0 保留为无效）' });
      } else if (seenIds.has(item.assetId)) {
        errors.push({ path: base + '.assetId', message: 'assetId 重复：' + item.assetId + '（首次出现在 assets[' + seenIds.get(item.assetId) + ']）' });
      } else {
        seenIds.set(item.assetId, index);
      }

      if (!Object.prototype.hasOwnProperty.call(item, 'name')) {
        errors.push({ path: base + '.name', message: '缺少 name（相对 Asset/ 的文件名或子目录+文件名）' });
      } else {
        var nameError = assetPathError(item.name);
        if (nameError) {
          errors.push({ path: base + '.name', message: 'name ' + nameError });
        } else {
          var normalized = normalizeAssetName(item.name);
          if (seenNames.has(normalized)) {
            errors.push({ path: base + '.name', message: 'name 重复：「' + normalized + '」（首次出现在 assets[' + seenNames.get(normalized) + ']）' });
          } else {
            seenNames.set(normalized, index);
          }
        }
      }

      if (Object.prototype.hasOwnProperty.call(item, 'remarks')) {
        if (typeof item.remarks !== 'string') {
          errors.push({ path: base + '.remarks', message: 'remarks 必须是字符串（可为空）' });
        } else if (hasControlChars(item.remarks)) {
          errors.push({ path: base + '.remarks', message: 'remarks 不能包含控制字符或换行' });
        }
      }

      validateEntryAtlasFields(item, base, errors);
    });

    validateAtlasReferences(assets, errors);
    validateDefaultAssets(assets, errors);

    return errors;
  }

  function parseWithValidator(text, validator, fileLabel) {
    var parsed = parseJsonText(text);
    if (!parsed.ok) {
      return {
        ok: false,
        errors: [{ path: fileLabel, message: '不是合法 JSON：' + parsed.error }],
        doc: null
      };
    }
    var errors = validator(parsed.doc);
    if (errors.length > 0) {
      return { ok: false, errors: errors, doc: null };
    }
    return { ok: true, errors: [], doc: parsed.doc };
  }

  function parseProjectDocument(text) {
    return parseWithValidator(text, validateProjectDocument, PROJECT_FILE_NAME);
  }

  function parseInkingConfigDocument(text) {
    return parseWithValidator(text, validateInkingConfigDocument, INKING_CONFIG_FILE_NAME);
  }

  function parseAssetLibraryDocument(text) {
    return parseWithValidator(text, validateAssetLibraryDocument, ASSET_LIBRARY_FILE_NAME);
  }

  function projectDocumentToView(doc) {
    var directory = (
      isPlainObject(doc.generate) &&
      typeof doc.generate.directory === 'string' &&
      doc.generate.directory.trim() !== ''
    ) ? doc.generate.directory.trim() : DEFAULT_DIRECTORY;
    var sourceDirectory = (
      isPlainObject(doc.generate) &&
      typeof doc.generate.sourceDirectory === 'string' &&
      doc.generate.sourceDirectory.trim() !== ''
    ) ? doc.generate.sourceDirectory.trim() : DEFAULT_SOURCE_DIRECTORY;
    return {
      generateDirectory: directory,
      sourceDirectory: sourceDirectory,
      comment: doc.$comment
    };
  }

  function inkingDocumentToView(doc) {
    var colorKeys = doc.colorKeys.slice();
    var themes = doc.themes.map(function (theme) {
      var colors = {};
      colorKeys.forEach(function (name) {
        colors[name] = normalizeHex(theme.colors[name]);
      });
      return { name: theme.name, colors: colors };
    });
    var currentTheme = (
      typeof doc.currentTheme === 'string' && doc.currentTheme.length > 0
    ) ? doc.currentTheme : (themes[0] ? themes[0].name : '');
    var design = isPlainObject(doc.design)
      ? { width: doc.design.width, height: doc.design.height }
      : { width: 1080, height: 720 };
    var srcWindow = isPlainObject(doc.window) ? doc.window : {};

    return {
      colorKeys: colorKeys,
      tags: Array.isArray(doc.tags) ? doc.tags.slice() : [],
      themes: themes,
      currentTheme: currentTheme,
      design: design,
      startupScene: typeof doc.startupScene === 'string' && doc.startupScene.trim() !== ''
        ? doc.startupScene
        : DEFAULT_STARTUP_SCENE,
      window: {
        borderless: typeof srcWindow.borderless === 'boolean' ? srcWindow.borderless : false,
        transparent: typeof srcWindow.transparent === 'boolean' ? srcWindow.transparent : false,
        roundedCorners: typeof srcWindow.roundedCorners === 'boolean' ? srcWindow.roundedCorners : false,
        backdrop: normalizeHex(srcWindow.backdrop) || 'FF000000',
        fullscreen: typeof srcWindow.fullscreen === 'boolean' ? srcWindow.fullscreen : false,
        alwaysOnTop: typeof srcWindow.alwaysOnTop === 'boolean' ? srcWindow.alwaysOnTop : false
      },
      zoomLevels: Array.isArray(doc.zoomLevels) ? doc.zoomLevels.slice() : [],
      projectAssetPath: typeof doc.projectAssetPath === 'string' && doc.projectAssetPath.trim() !== ''
        ? doc.projectAssetPath
        : DEFAULT_PROJECT_ASSET_PATH,
      assetPath: typeof doc.assetPath === 'string' ? doc.assetPath : 'Asset',
      assetEncryption: typeof doc.assetEncryption === 'string' ? doc.assetEncryption : 'none',
      comment: doc.$comment
    };
  }

  function projectViewToDocument(view, comment) {
    var doc = {};
    if (comment !== undefined) {
      doc.$comment = Array.isArray(comment) ? comment.slice() : comment;
    }
    doc.schema = PROJECT_SCHEMA;
    doc.version = VERSION;
    doc.generate = {
      directory: view.generateDirectory,
      sourceDirectory: typeof view.sourceDirectory === 'string' && view.sourceDirectory.trim() !== ''
        ? view.sourceDirectory
        : DEFAULT_SOURCE_DIRECTORY
    };
    return doc;
  }

  function inkingViewToDocument(view, comment) {
    var doc = {};
    if (comment !== undefined) {
      doc.$comment = Array.isArray(comment) ? comment.slice() : comment;
    }
    doc.schema = INKING_CONFIG_SCHEMA;
    doc.version = VERSION;
    doc.colorKeys = view.colorKeys.slice();
    doc.tags = Array.isArray(view.tags) ? view.tags.slice() : [];
    doc.themes = view.themes.map(function (theme) {
      var colors = {};
      view.colorKeys.forEach(function (name) {
        colors[name] = normalizeHex(theme.colors[name]) || 'FFFFFFFF';
      });
      return { name: theme.name, colors: colors };
    });
    doc.currentTheme = view.currentTheme;
    doc.design = {
      width: view.design.width,
      height: view.design.height
    };
    doc.startupScene = typeof view.startupScene === 'string' && view.startupScene.trim() !== ''
      ? view.startupScene
      : DEFAULT_STARTUP_SCENE;
    doc.window = {
      borderless: !!view.window.borderless,
      transparent: !!view.window.transparent,
      roundedCorners: !!view.window.roundedCorners,
      backdrop: normalizeHex(view.window.backdrop) || 'FF000000',
      fullscreen: !!view.window.fullscreen,
      alwaysOnTop: !!view.window.alwaysOnTop
    };
    doc.zoomLevels = Array.isArray(view.zoomLevels) ? view.zoomLevels.slice() : [];
    doc.projectAssetPath = typeof view.projectAssetPath === 'string' && view.projectAssetPath.trim() !== ''
      ? view.projectAssetPath
      : DEFAULT_PROJECT_ASSET_PATH;
    doc.assetPath = typeof view.assetPath === 'string' ? view.assetPath : 'Asset';
    doc.assetEncryption = typeof view.assetEncryption === 'string' ? view.assetEncryption : 'none';
    return doc;
  }

  function createDefaultProjectDocument() {
    return projectViewToDocument({
      generateDirectory: DEFAULT_DIRECTORY,
      sourceDirectory: DEFAULT_SOURCE_DIRECTORY
    }, DEFAULT_PROJECT_COMMENTS);
  }

  function assetLibraryDocumentToView(doc) {
    var assets = (Array.isArray(doc.assets) ? doc.assets : []).map(function (item) {
      return {
        assetId: item.assetId,
        name: normalizeAssetName(item.name),
        remarks: typeof item.remarks === 'string' ? item.remarks : '',
        atlasAssetId: typeof item.atlasAssetId === 'number' && item.atlasAssetId !== 0
          ? item.atlasAssetId
          : 0,
        atlasX: typeof item.atlasX === 'number' ? item.atlasX : 0,
        atlasY: typeof item.atlasY === 'number' ? item.atlasY : 0,
        atlasW: typeof item.atlasW === 'number' ? item.atlasW : 0,
        atlasH: typeof item.atlasH === 'number' ? item.atlasH : 0
      };
    });
    return {
      assets: assets,
      comment: doc.$comment
    };
  }

  function assetLibraryViewToDocument(view, comment) {
    var doc = {};
    if (comment !== undefined) {
      doc.$comment = Array.isArray(comment) ? comment.slice() : comment;
    }
    doc.schema = ASSET_LIBRARY_SCHEMA;
    doc.version = VERSION;
    doc.assets = (Array.isArray(view.assets) ? view.assets : []).map(function (entry) {
      var item = {
        assetId: entry.assetId,
        name: normalizeAssetName(entry.name),
        remarks: typeof entry.remarks === 'string' ? entry.remarks : ''
      };
      // 独立资源保持原来的三字段写法；图集子图才写 atlas* 五项
      if (typeof entry.atlasAssetId === 'number' && entry.atlasAssetId !== 0) {
        item.atlasAssetId = entry.atlasAssetId;
        item.atlasX = entry.atlasX;
        item.atlasY = entry.atlasY;
        item.atlasW = entry.atlasW;
        item.atlasH = entry.atlasH;
      }
      return item;
    });
    return doc;
  }

  function createDefaultAssetLibraryDocument() {
    return assetLibraryViewToDocument({ assets: createDefaultAssets() }, DEFAULT_ASSET_LIBRARY_COMMENTS);
  }

  function createDefaultInkingConfigDocument(genSpec) {
    var fullKeys = ['Background'].concat(genSpec.colorKeys);
    var themes = genSpec.themes.map(function (theme) {
      var colors = {};
      fullKeys.forEach(function (name, index) {
        colors[name] = normalizeHex(theme.colors[index]) || 'FFFFFFFF';
      });
      return { name: theme.name, colors: colors };
    });
    var initialIndex = Math.max(0, Math.min(
      themes.length - 1,
      typeof genSpec.currentThemeIndex === 'number' ? genSpec.currentThemeIndex : 0
    ));
    var view = {
      colorKeys: fullKeys,
      tags: Array.isArray(genSpec.tags) ? genSpec.tags.slice() : [],
      themes: themes,
      currentTheme: themes[initialIndex] ? themes[initialIndex].name : '',
      design: {
        width: genSpec.designWidth || 1080,
        height: genSpec.designHeight || 720
      },
      startupScene: typeof genSpec.startupScene === 'string' && genSpec.startupScene.trim() !== ''
        ? genSpec.startupScene
        : DEFAULT_STARTUP_SCENE,
      window: {
        borderless: !!genSpec.borderless,
        transparent: !!genSpec.transparent,
        roundedCorners: !!genSpec.roundedCorners,
        backdrop: normalizeHex(genSpec.backdrop) || 'FF000000',
        fullscreen: !!genSpec.isFullScreen,
        alwaysOnTop: !!genSpec.alwaysOnTop
      },
      zoomLevels: Array.isArray(genSpec.zoomLevels) ? genSpec.zoomLevels.slice() : [],
      projectAssetPath: typeof genSpec.projectAssetPath === 'string' && genSpec.projectAssetPath.trim() !== ''
        ? genSpec.projectAssetPath
        : DEFAULT_PROJECT_ASSET_PATH,
      assetPath: typeof genSpec.assetPath === 'string' ? genSpec.assetPath : 'Asset',
      assetEncryption: typeof genSpec.assetEncryption === 'string' ? genSpec.assetEncryption : 'none'
    };
    return inkingViewToDocument(view, DEFAULT_INKING_COMMENTS);
  }

  function stringifyDocument(doc) {
    return JSON.stringify(doc, null, 2) + '\n';
  }

  return {
    PROJECT_FILE_NAME: PROJECT_FILE_NAME,
    INKING_CONFIG_FILE_NAME: INKING_CONFIG_FILE_NAME,
    ASSET_LIBRARY_FILE_NAME: ASSET_LIBRARY_FILE_NAME,
    PROJECT_SCHEMA: PROJECT_SCHEMA,
    INKING_CONFIG_SCHEMA: INKING_CONFIG_SCHEMA,
    ASSET_LIBRARY_SCHEMA: ASSET_LIBRARY_SCHEMA,
    VERSION: VERSION,
    DEFAULT_DIRECTORY: DEFAULT_DIRECTORY,
    DEFAULT_SOURCE_DIRECTORY: DEFAULT_SOURCE_DIRECTORY,
    MAX_ASSET_ID: MAX_ASSET_ID,
    ATLAS_INT_MAX: ATLAS_INT_MAX,
    ASSET_ENTRY_KEYS: ASSET_ENTRY_KEYS,
    DEFAULT_PROJECT_ASSET_PATH: DEFAULT_PROJECT_ASSET_PATH,
    DEFAULT_STARTUP_SCENE: DEFAULT_STARTUP_SCENE,
    DEFAULT_ASSET_FOLDER: DEFAULT_ASSET_FOLDER,
    DEFAULT_COMPONENT_FOLDERS: DEFAULT_COMPONENT_FOLDERS,
    DEFAULT_ICON_ASSET_ID: DEFAULT_ICON_ASSET_ID,
    DEFAULT_ICON_ASSET_NAME: DEFAULT_ICON_ASSET_NAME,
    DEFAULT_ICON_REMARKS: DEFAULT_ICON_REMARKS,
    DEFAULT_FONT_ASSET_ID: DEFAULT_FONT_ASSET_ID,
    DEFAULT_FONT_ASSET_NAME: DEFAULT_FONT_ASSET_NAME,
    DEFAULT_FONT_REMARKS: DEFAULT_FONT_REMARKS,
    DEFAULT_ASSETS: DEFAULT_ASSETS,
    DEFAULT_PROJECT_COMMENTS: DEFAULT_PROJECT_COMMENTS,
    DEFAULT_INKING_COMMENTS: DEFAULT_INKING_COMMENTS,
    DEFAULT_ASSET_LIBRARY_COMMENTS: DEFAULT_ASSET_LIBRARY_COMMENTS,
    createDefaultAssets: createDefaultAssets,
    isDefaultAssetEntry: isDefaultAssetEntry,
    isAtlasSpriteEntry: isAtlasSpriteEntry,
    normalizeHex: normalizeHex,
    normalizeAssetName: normalizeAssetName,
    assetPathError: assetPathError,
    validateProjectDocument: validateProjectDocument,
    validateInkingConfigDocument: validateInkingConfigDocument,
    validateAssetLibraryDocument: validateAssetLibraryDocument,
    parseProjectDocument: parseProjectDocument,
    parseInkingConfigDocument: parseInkingConfigDocument,
    parseAssetLibraryDocument: parseAssetLibraryDocument,
    projectDocumentToView: projectDocumentToView,
    inkingDocumentToView: inkingDocumentToView,
    assetLibraryDocumentToView: assetLibraryDocumentToView,
    projectViewToDocument: projectViewToDocument,
    inkingViewToDocument: inkingViewToDocument,
    assetLibraryViewToDocument: assetLibraryViewToDocument,
    createDefaultProjectDocument: createDefaultProjectDocument,
    createDefaultInkingConfigDocument: createDefaultInkingConfigDocument,
    createDefaultAssetLibraryDocument: createDefaultAssetLibraryDocument,
    stringifyDocument: stringifyDocument
  };
});
