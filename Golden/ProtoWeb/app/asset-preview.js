/*
 * Golden / ProtoWeb · app/asset-preview.js
 * 职责：资源库「查看资源」预览的状态与 DOM：读取 Asset/<name>（可写句柄或只读 fallback 文件表）、
 *       生成 object URL、图片/非图片预览面板、过期请求取消与 URL 回收。
 * 边界：不修改资源库条目；只读 app.project / app.refs / app.assetState（通过 AssetModel 查条目）。
 */
(function (root) {
  'use strict';

  var Project = root.CXXCSSProject;
  var Util = root.GoldenUtil;
  var AssetModel = root.GoldenAssetModel;

  function create(app) {
    var esc = Util.esc;
    var assetPreview = null;
    var assetPreviewUrl = null;
    var assetPreviewToken = 0;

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

    function reset() {
      assetPreviewToken++;
      releaseAssetPreviewUrl();
      assetPreview = null;
    }

    function current() {
      return assetPreview;
    }

    function syncPanel() {
      var host = app.refs.editorRoot.querySelector('[data-asset-preview]');
      if (!host) {
        return;
      }
      host.innerHTML = assetPreviewInnerHTML();
      app.refs.editorRoot.querySelectorAll('[data-asset-row]').forEach(function (row) {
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

    function close() {
      reset();
      syncPanel();
    }

    async function readAssetFile(name) {
      var project = app.project;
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

  function spritePreviewInnerHTML(preview) {
    var frame = preview.frame;
    var meta = '<div class="asset-preview-meta">' +
      '<span>图集：#' + esc(String(preview.atlasAssetId)) + ' <code>' + esc(preview.atlasName) + '</code></span>' +
      '<span>矩形：(' + esc(String(frame.x)) + ', ' + esc(String(frame.y)) + ') ' +
        esc(String(frame.w)) + '×' + esc(String(frame.h)) + '</span>' +
      (preview.size != null ? '<span>图集大小：' + esc(Util.formatAssetSize(preview.size)) + '</span>' : '') +
      (preview.mime ? '<span>类型：' + esc(preview.mime) + '</span>' : '') +
      '</div>';
    var cropHtml;
    if (!preview.url) {
      cropHtml = '<div class="asset-preview-hint is-error">浏览器未能生成预览地址</div>';
    } else {
      var scale = Math.min(1, 256 / frame.w, 256 / frame.h);
      var boxW = Math.max(1, Math.round(frame.w * scale));
      var boxH = Math.max(1, Math.round(frame.h * scale));
      cropHtml = '<div class="asset-sprite-crop" style="width:' + boxW + 'px;height:' + boxH + 'px">' +
        '<img class="asset-sprite-source" src="' + esc(preview.url) + '" alt="' + esc(preview.name) + '" ' +
          'style="left:' + (-frame.x * scale) + 'px;top:' + (-frame.y * scale) + 'px;transform:scale(' + scale + ')" ' +
          'data-asset-sprite-img draggable="false">' +
        '</div>';
    }
    return '<div class="asset-preview-body">' + cropHtml +
      '<div class="asset-preview-meta-wrap">' + meta +
      '<div class="asset-preview-hint">图集子图：绘制时按矩形 (x, y, w, h) 从图集页裁剪，不单独占文件。</div>' +
      '</div></div>';
  }

  function assetPreviewInnerHTML() {
    var preview = assetPreview;
    if (!preview) {
      return '';
    }
    var head = '<div class="asset-preview-head">' +
      '<span class="asset-preview-title">资源预览</span>' +
      (preview.isSprite ? '<span class="asset-preview-tag">图集子图</span>' : '') +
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
    if (preview.isSprite) {
      return head + spritePreviewInnerHTML(preview);
    }
    var meta = '<div class="asset-preview-meta">' +
      (preview.size != null ? '<span>文件大小：' + esc(Util.formatAssetSize(preview.size)) + '</span>' : '') +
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

    async function viewEntry(key) {
      var entry = AssetModel.getAssetEntryByKey(app.assetState, key);
      if (!entry) {
        return;
      }
      var token = ++assetPreviewToken;
      releaseAssetPreviewUrl();
      var name = entry.name;
      var isSprite = !!(entry.atlasAssetId && entry.atlasAssetId !== 0);
      var pageEntry = isSprite ? AssetModel.getAssetEntryById(app.assetState, entry.atlasAssetId) : null;
      var sourceName = isSprite ? (pageEntry ? pageEntry.name : '') : name;
      var spriteInfo = isSprite ? {
        isSprite: true,
        atlasAssetId: entry.atlasAssetId,
        atlasName: pageEntry ? pageEntry.name : '',
        frame: { x: entry.atlasX, y: entry.atlasY, w: entry.atlasW, h: entry.atlasH }
      } : { isSprite: false };
      var image = isSprite ? true : Util.isImageAssetName(name);
      assetPreview = Object.assign({
        key: key,
        assetId: entry.assetId,
        name: name,
        status: 'loading',
        isImage: image
      }, spriteInfo);
      syncPanel();

      if (isSprite && !pageEntry) {
        assetPreview = Object.assign({}, assetPreview, {
          status: 'error',
          error: '找不到图集页条目：#' + entry.atlasAssetId
        });
        syncPanel();
        return;
      }

      var file = null;
      var errorMessage = '';
      try {
        file = await readAssetFile(sourceName);
        if (!file) {
          errorMessage = '找不到资源文件：Asset/' + sourceName;
        }
      } catch (err) {
        errorMessage = err && err.name === 'NotFoundError'
          ? '找不到资源文件：Asset/' + sourceName
          : '读取资源失败：' + (err && err.message ? err.message : err);
      }
      if (token !== assetPreviewToken) {
        return;
      }
      if (errorMessage) {
        assetPreview = Object.assign({}, assetPreview, {
          status: 'error',
          error: errorMessage
        });
        syncPanel();
        return;
      }
      var url = '';
      try {
        url = URL.createObjectURL(file);
      } catch (err) {
        url = '';
      }
      assetPreviewUrl = url;
      assetPreview = Object.assign({}, assetPreview, {
        status: 'ready',
        url: url,
        size: file.size,
        mime: file.type || ''
      });
      syncPanel();
    }

    return {
      reset: reset,
      current: current,
      syncPanel: syncPanel,
      close: close,
      viewEntry: viewEntry
    };
  }

  root.GoldenAssetPreview = { create: create };
})(window);
