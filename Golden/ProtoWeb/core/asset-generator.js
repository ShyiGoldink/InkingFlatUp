(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }
  root.InkingAssetGenerator = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  var MAX_ASSET_ID = 4294967295;
  var ATLAS_INT_MAX = 2147483647;
  var ATLAS_COORD_KEYS = ['atlasX', 'atlasY', 'atlasW', 'atlasH'];
  // 与 project-document.js 的 DEFAULT_ASSETS 保持同步：Golden 默认资源锁定，不可改动或移除
  var DEFAULT_ASSETS = [
    { assetId: 1, name: 'Icon/inking-logo.png', remarks: '示例图标（Golden 默认提供）' },
    { assetId: 2, name: 'Font/LXGWWenKaiLite-Regular.ttf', remarks: '项目默认字体（LXGW WenKai Lite）' }
  ];
  var DEFAULT_SPEC = {
    assets: DEFAULT_ASSETS.map(function (item) {
      return { assetId: item.assetId, name: item.name, remarks: item.remarks };
    })
  };

  function createDefaultSpec() {
    return JSON.parse(JSON.stringify(DEFAULT_SPEC));
  }

  function hasControlChars(value) {
    return /[\u0000-\u001f\u007f]/.test(value);
  }

  function normalizeAssetName(value) {
    if (typeof value !== 'string') {
      return value;
    }
    return value.trim().replace(/\\/g, '/');
  }

  // 返回 null 表示合法；否则返回原因（不含字段名前缀）
  function assetPathError(value) {
    if (typeof value !== 'string' || value.trim() === '') {
      return '不能为空';
    }
    if (hasControlChars(value)) {
      return '不能包含控制字符或换行';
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

  function escapeCppString(value) {
    return String(value)
      .replace(/\\/g, '\\\\')
      .replace(/"/g, '\\"')
      .replace(/\n/g, '\\n')
      .replace(/\r/g, '\\r')
      .replace(/\t/g, '\\t');
  }

  function hasOwn(obj, key) {
    return Object.prototype.hasOwnProperty.call(obj, key);
  }

  // 单条目图集字段校验；返回规范化后的 atlasAssetId（0 = 独立资源/图集页）
  function validateEntryAtlasFields(entry, base, errors) {
    var atlasId = 0;
    if (hasOwn(entry, 'atlasAssetId')) {
      var rawId = entry.atlasAssetId;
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
        if (hasOwn(entry, key) && entry[key] !== 0) {
          errors.push({
            path: base + '.' + key,
            message: '独立资源（atlasAssetId 为 0 或未写）不能填写 ' + key + '；图集坐标只用于图集子图'
          });
        }
      });
      return 0;
    }
    ['atlasX', 'atlasY'].forEach(function (key) {
      if (!hasOwn(entry, key)) {
        errors.push({ path: base + '.' + key, message: '图集子图缺少 ' + key + '（frame 的 x/y）' });
      } else if (typeof entry[key] !== 'number' || !Number.isInteger(entry[key]) ||
                 entry[key] < 0 || entry[key] > ATLAS_INT_MAX) {
        errors.push({ path: base + '.' + key, message: key + ' 必须是 0–' + ATLAS_INT_MAX + ' 的整数' });
      }
    });
    ['atlasW', 'atlasH'].forEach(function (key) {
      if (!hasOwn(entry, key)) {
        errors.push({ path: base + '.' + key, message: '图集子图缺少 ' + key + '（frame 的 w/h）' });
      } else if (typeof entry[key] !== 'number' || !Number.isInteger(entry[key]) ||
                 entry[key] < 1 || entry[key] > ATLAS_INT_MAX) {
        errors.push({ path: base + '.' + key, message: key + ' 必须是 1–' + ATLAS_INT_MAX + ' 的整数' });
      }
    });
    if (hasOwn(entry, 'assetId') && entry.assetId === atlasId) {
      errors.push({ path: base + '.atlasAssetId', message: 'atlasAssetId 不能指向自己' });
    }
    return atlasId;
  }

  // 跨条目引用：目标必须存在，且目标本身必须是独立资源（禁止图集套图集）
  function validateAtlasReferences(assets, errors) {
    var byId = new Map();
    assets.forEach(function (entry, index) {
      if (entry && typeof entry === 'object' &&
          typeof entry.assetId === 'number' && Number.isInteger(entry.assetId) &&
          !byId.has(entry.assetId)) {
        byId.set(entry.assetId, index);
      }
    });
    assets.forEach(function (entry, index) {
      if (!entry || typeof entry !== 'object') {
        return;
      }
      var atlasId = entry.atlasAssetId;
      if (typeof atlasId !== 'number' || !Number.isInteger(atlasId) || atlasId <= 0) {
        return;
      }
      if (entry.assetId === atlasId) {
        return;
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

  // 默认资源锁定校验：必须存在两个默认资源，且编号/名称/备注不能被改动
  function validateDefaultAssets(assets, errors) {
    DEFAULT_ASSETS.forEach(function (def) {
      var byId = -1;
      var byName = -1;
      assets.forEach(function (entry, index) {
        if (!entry || typeof entry !== 'object') {
          return;
        }
        if (entry.assetId === def.assetId) {
          byId = index;
        }
        if (typeof entry.name === 'string' && normalizeAssetName(entry.name) === def.name) {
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

  function validateSpec(spec) {
    var errors = [];
    if (!spec || typeof spec !== 'object') {
      return [{ path: '', message: '资源库数据无效' }];
    }
    if (spec.assets !== undefined && !Array.isArray(spec.assets)) {
      return [{ path: 'assets', message: 'assets 必须是数组' }];
    }
    var assets = Array.isArray(spec.assets) ? spec.assets : [];
    var seenIds = new Map();
    var seenNames = new Map();

    assets.forEach(function (entry, index) {
      var base = 'assets[' + index + ']';
      if (!entry || typeof entry !== 'object') {
        errors.push({ path: base, message: '资源项必须是对象' });
        return;
      }

      if (typeof entry.assetId !== 'number' || !Number.isInteger(entry.assetId) ||
          entry.assetId < 1 || entry.assetId > MAX_ASSET_ID) {
        errors.push({
          path: base + '.assetId',
          message: '资源编号必须是 1–' + MAX_ASSET_ID + ' 的整数（0 保留为无效）'
        });
      } else if (seenIds.has(entry.assetId)) {
        errors.push({
          path: base + '.assetId',
          message: '资源编号重复：' + entry.assetId + '（首次出现在 assets[' + seenIds.get(entry.assetId) + ']）'
        });
      } else {
        seenIds.set(entry.assetId, index);
      }

      var nameError = assetPathError(entry.name);
      if (nameError) {
        errors.push({ path: base + '.name', message: '资源名称' + nameError });
      } else {
        var normalized = normalizeAssetName(entry.name);
        if (seenNames.has(normalized)) {
          errors.push({
            path: base + '.name',
            message: '资源名称重复：「' + normalized + '」（首次出现在 assets[' + seenNames.get(normalized) + ']）'
          });
        } else {
          seenNames.set(normalized, index);
        }
      }

      if (typeof entry.remarks !== 'string') {
        errors.push({ path: base + '.remarks', message: '备注必须是字符串（可为空）' });
      } else if (hasControlChars(entry.remarks)) {
        errors.push({ path: base + '.remarks', message: '备注不能包含控制字符或换行' });
      }

      validateEntryAtlasFields(entry, base, errors);
    });

    validateAtlasReferences(assets, errors);
    validateDefaultAssets(assets, errors);

    return errors;
  }

  function generateCode(spec) {
    var assets = Array.isArray(spec.assets) ? spec.assets : [];
    var entryLines = assets.map(function (entry) {
      var line = '        {' + entry.assetId + ', "' + escapeCppString(normalizeAssetName(entry.name)) +
        '", "' + escapeCppString(entry.remarks) + '"';
      // 独立资源保持三字段写法；图集子图追加 {图集资源编号, X, Y, W, H}
      if (typeof entry.atlasAssetId === 'number' && entry.atlasAssetId !== 0) {
        line += ', ' + entry.atlasAssetId + ', ' + entry.atlasX + ', ' + entry.atlasY +
          ', ' + entry.atlasW + ', ' + entry.atlasH;
      }
      return line + '},';
    });

    var lines = [
      '//此为Golden生成，如果不想依赖Golden生成，请移步至src/asset/MyAssetLibrary.cpp',
      '#include <asset/InkingAssetManager.h>',
      '',
      '#include <vector>',
      '',
      'void InkingAssetManager::RegisterAllAssets() {',
      '    //每项 {资源编号, 资源名称, 资源备注[, 图集资源编号, 图集X, 图集Y, 图集W, 图集H]}',
      '    const std::vector<InkingAssetEntry> entries = {'
    ];
    if (entryLines.length > 0) {
      lines = lines.concat(entryLines);
    }
    lines = lines.concat([
      '    };',
      '    for (const InkingAssetEntry& entry : entries) {',
      '        RegisterAsset(entry);',
      '    }',
      '    RegisterMyAssets();',
      '}',
      ''
    ]);
    return lines.join('\n');
  }

  function build(spec) {
    var errors = validateSpec(spec);
    if (errors.length > 0) {
      return { ok: false, errors: errors, code: null };
    }
    return { ok: true, errors: [], code: generateCode(spec) };
  }

  return {
    MAX_ASSET_ID: MAX_ASSET_ID,
    ATLAS_INT_MAX: ATLAS_INT_MAX,
    DEFAULT_ASSETS: DEFAULT_ASSETS,
    DEFAULT_SPEC: DEFAULT_SPEC,
    createDefaultSpec: createDefaultSpec,
    normalizeAssetName: normalizeAssetName,
    assetPathError: assetPathError,
    escapeCppString: escapeCppString,
    validateSpec: validateSpec,
    generateCode: generateCode,
    build: build
  };
});
