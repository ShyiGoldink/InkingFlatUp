(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }
  root.InkingAssetGenerator = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  var MAX_ASSET_ID = 4294967295;
  var DEFAULT_SPEC = {
    assets: []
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
    });

    return errors;
  }

  function generateCode(spec) {
    var assets = Array.isArray(spec.assets) ? spec.assets : [];
    var entryLines = assets.map(function (entry) {
      return '        {' + entry.assetId + ', "' + escapeCppString(normalizeAssetName(entry.name)) +
        '", "' + escapeCppString(entry.remarks) + '"},';
    });

    var lines = [
      '//此为Golden生成，如果不想依赖Golden生成，请移步至src/asset/MyAssetLibrary.cpp',
      '#include <asset/InkingAssetManager.h>',
      '',
      '#include <vector>',
      '',
      'void InkingAssetManager::RegisterAllAssets() {',
      '    //每项 {资源编号, 资源名称, 资源备注}',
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
