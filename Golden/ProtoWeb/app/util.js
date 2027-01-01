/*
 * Golden / ProtoWeb · app/util.js
 * 职责：无 DOM、无文件系统的通用小工具（转义、临时 id、去重命名、路径文件夹名、资源展示格式化）。
 * 边界：不读写 app 状态；其它 app 模块通过 window.GoldenUtil 调用。
 */
(function (root) {
  'use strict';

  // 临时 id 计数器：仅用于 DOM 路径与编辑期映射，不写进 JSON。
  // 打开项目构建配置视图状态时由 ConfigModel 调 resetIds() 归零，资源库键接着递增。
  var nextId = 1;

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

  function resetIds() {
    nextId = 1;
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

  function folderNameOfDirectory(dir) {
    var parts = String(dir == null ? '' : dir).trim().replace(/\\/g, '/').split('/').filter(function (part) {
      return part && part !== '.' && part !== '..';
    });
    return parts.length > 0 ? parts[parts.length - 1] : '';
  }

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

  root.GoldenUtil = {
    esc: esc,
    resetIds: resetIds,
    uid: uid,
    uniqueName: uniqueName,
    folderNameOfDirectory: folderNameOfDirectory,
    formatAssetSize: formatAssetSize,
    isImageAssetName: isImageAssetName
  };
})(window);
