/*
 * Golden / ProtoWeb · app/asset-render.js
 * 职责：资源库视图的卡片 HTML 生成（资源库列表卡、图集导入面板、资源库输出卡）。
 * 边界：只读 assetState / 图集导入状态 / 预览选中项 / project / state 生成字符串；不绑定事件、不修改状态。
 */
(function (root) {
  'use strict';

  var Project = root.CXXCSSProject;
  var Util = root.GoldenUtil;

  function create(app) {
    var esc = Util.esc;

    function renderAtlasImportSection(atlasImport) {
      var canImport = !!(app.project && app.project.writable);
      var pickDisabled = canImport ? '' : ' disabled title="只读模式无法导入图集（无法写入 Asset 文件夹）"';
      var state = atlasImport || null;
      var html = '<section class="atlas-import" data-atlas-import>' +
        '<div class="atlas-import-head">' +
          '<div class="atlas-import-intro">' +
            '<div class="eyebrow">ATLAS IMPORT · TEXTUREPACKER</div>' +
            '<h3>导入图集</h3>' +
            '<p class="hint">选择 TexturePacker 导出的 JSON 与图集大图：大图登记为普通资源，每个已选小图登记为子图条目（<code>atlasAssetId</code> 指向大图，<code>atlasX/Y/W/H</code> 取 frame 的 x/y/w/h）。导出设置里必须关闭 <strong>Rotate（旋转）</strong> 与 <strong>Trim（裁剪透明边）</strong>，否则 Golden 会拒绝导入。</p>' +
          '</div>' +
          '<div class="atlas-pick-actions">' +
            '<button type="button" class="btn-add" data-action="pick-atlas-json"' + pickDisabled + '>' +
              (state && state.jsonFileName ? '重选图集 JSON' : '选择图集 JSON') +
            '</button>' +
            '<button type="button" class="btn-add" data-action="pick-atlas-image"' + pickDisabled + '>' +
              (state && state.imageFileName ? '重选图集图片' : '选择图集图片') +
            '</button>' +
          '</div>' +
        '</div>';

      if (!state) {
        return html +
          '<div class="atlas-empty-hint">尚未选择文件。先选 JSON 与图片，这里会显示集切分预览、帧列表与子图名称编辑。</div>' +
          '</section>';
      }

      html += '<div class="atlas-file-status">' +
        '<span class="atlas-file-chip' + (state.jsonFileName ? ' is-set' : '') + '">JSON：' +
          (state.jsonFileName ? '<code>' + esc(state.jsonFileName) + '</code>' : '未选择') + '</span>' +
        '<span class="atlas-file-chip' + (state.imageFileName ? ' is-set' : '') + '">图片：' +
          (state.imageFileName ? '<code>' + esc(state.imageFileName) + '</code>' : '未选择') + '</span>' +
        '</div>';

      if (state.parseErrors && state.parseErrors.length > 0) {
        html += '<div class="atlas-error-box" data-atlas-errors><ul>' +
          state.parseErrors.map(function (err) {
            return '<li>' + esc(err.message) + '</li>';
          }).join('') + '</ul></div>';
        return html + '</section>';
      }

      if (!state.atlas) {
        var waiting = [];
        if (!state.jsonFileName) {
          waiting.push('选择 TexturePacker 导出的图集 JSON');
        }
        if (!state.imageFileName) {
          waiting.push('选择图集大图（PNG 等）');
        }
        return html + '<div class="atlas-empty-hint">' +
          (waiting.length > 0 ? '还需要：' + waiting.join('、') + '。' : '正在读取图集…') +
          '</div></section>';
      }

      var atlas = state.atlas;
      var stageWidth = atlas.width > 0 ? atlas.width : 1;
      var stageHeight = atlas.height > 0 ? atlas.height : 1;
      var boxes = state.entries.map(function (entry, index) {
        var left = (entry.x / stageWidth * 100).toFixed(4);
        var top = (entry.y / stageHeight * 100).toFixed(4);
        var width = (entry.w / stageWidth * 100).toFixed(4);
        var height = (entry.h / stageHeight * 100).toFixed(4);
        return '<button type="button" class="atlas-frame-box' + (entry.selected ? ' is-selected' : '') + '" ' +
          'data-action="toggle-atlas-frame" data-id="' + index + '" ' +
          'style="left:' + left + '%;top:' + top + '%;width:' + width + '%;height:' + height + '%" ' +
          'title="' + esc(entry.frameName + ' · (' + entry.x + ', ' + entry.y + ') ' + entry.w + '×' + entry.h) + '" ' +
          'aria-pressed="' + (entry.selected ? 'true' : 'false') + '">' +
          '<span class="atlas-frame-index">' + (index + 1) + '</span></button>';
      }).join('');

      var rows = state.entries.map(function (entry, index) {
        return '<div class="atlas-frame-row' + (entry.selected ? '' : ' is-unselected') + '" data-atlas-frame-row="' + index + '">' +
          '<input type="checkbox" class="atlas-frame-check" data-role="atlas-sprite-selected" data-id="' + index + '"' +
            (entry.selected ? ' checked' : '') + ' aria-label="导入子图 ' + esc(entry.frameName) + '">' +
          '<div class="atlas-frame-name-field">' +
            '<input class="text-input atlas-sprite-name-input" type="text" spellcheck="false" autocomplete="off" ' +
              'data-role="atlas-sprite-name" data-id="' + index + '" value="' + esc(entry.name) + '" ' +
              'aria-label="子图资源名称" title="原始帧名：' + esc(entry.frameName) + '">' +
            '<div class="field-error" data-atlas-error-for="' + index + '"></div>' +
          '</div>' +
          '<span class="atlas-frame-rect" title="frame x, y, w, h">(' + entry.x + ', ' + entry.y + ') ' + entry.w + '×' + entry.h + '</span>' +
          '<span class="atlas-frame-origin" title="TexturePacker 原始帧名">' + esc(entry.frameName) + '</span>' +
          '</div>';
      }).join('');

      html += '<div class="atlas-import-fields">' +
        '<label class="asset-import-field">' +
          '<span class="asset-import-label">图集子文件夹</span>' +
          '<input class="text-input" type="text" spellcheck="false" autocomplete="off" data-role="atlas-import-subfolder" ' +
            'value="' + esc(state.subfolder) + '" placeholder="Atlas（留空表示 Asset 根目录）" aria-label="图集子文件夹">' +
        '</label>' +
        '<label class="asset-import-field">' +
          '<span class="asset-import-label">备注（导入后可在列表逐条修改）</span>' +
          '<input class="text-input" type="text" spellcheck="false" autocomplete="off" data-role="atlas-import-remarks" ' +
            'value="' + esc(state.remarks) + '" placeholder="可选" aria-label="图集与子图备注">' +
        '</label>' +
        '</div>';

      html += '<div class="atlas-preview">' +
        '<div class="atlas-stage-wrap">' +
          '<div class="atlas-stage" data-atlas-stage>' +
            (state.imageUrl
              ? '<img class="atlas-stage-img" src="' + esc(state.imageUrl) + '" alt="图集预览：' + esc(state.imageFileName || '') + '">'
              : '<div class="atlas-stage-missing">尚未选择图集图片</div>') +
            boxes +
          '</div>' +
          '<div class="atlas-stage-meta">图集尺寸：' + esc(String(atlas.width)) + ' × ' + esc(String(atlas.height)) +
            ' · ' + state.entries.length + ' 帧 · 点击框选区域可切换是否导入</div>' +
        '</div>' +
        '<div class="atlas-frame-panel">' +
          '<div class="atlas-frame-list">' + rows + '</div>' +
        '</div>' +
        '</div>';

      html += '<div class="atlas-import-foot">' +
        '<span class="atlas-import-summary" data-atlas-summary></span>' +
        '<div class="atlas-import-actions">' +
          '<button type="button" class="btn-add" data-action="atlas-select-all">全选</button>' +
          '<button type="button" class="btn-add" data-action="atlas-select-none">全不选</button>' +
          '<button type="button" class="btn-add" data-action="cancel-atlas-import">取消</button>' +
          '<button type="button" class="btn-add atlas-confirm-btn" data-action="confirm-atlas-import">导入已选子图</button>' +
        '</div>' +
        '</div>';

      return html + '</section>';
    }

    function renderAssetLibraryCard(assetState, assetPreview, atlasImport) {
      var assets = assetState && Array.isArray(assetState.assets) ? assetState.assets : [];
      var canImport = !!(app.project && app.project.writable);
      var importDisabled = canImport ? '' : ' disabled title="只读模式无法导入资源（无法写入 Asset 文件夹）"';

      var entryByAssetId = new Map();
      var childCountByAtlas = new Map();
      assets.forEach(function (entry) {
        if (typeof entry.assetId === 'number' && !entryByAssetId.has(entry.assetId)) {
          entryByAssetId.set(entry.assetId, entry);
        }
        if (entry.atlasAssetId) {
          childCountByAtlas.set(entry.atlasAssetId, (childCountByAtlas.get(entry.atlasAssetId) || 0) + 1);
        }
      });

      var rows = assets.map(function (entry) {
        var selected = !!(assetPreview && assetPreview.key === entry.key);
        var locked = Project.isDefaultAssetEntry(entry);
        var isSprite = !!(entry.atlasAssetId && entry.atlasAssetId !== 0);
        var childCount = isSprite ? 0 : (childCountByAtlas.get(entry.assetId) || 0);
        var isAtlasPage = childCount > 0;
        var remarksAttrs = locked
          ? ' readonly title="默认资源不可改动"'
          : ' title="编辑资源备注"';
        var removeAttrs;
        if (locked) {
          removeAttrs = ' disabled title="默认资源不可移除"';
        } else if (isAtlasPage) {
          removeAttrs = ' title="移除图集（同时移除其下 ' + childCount + ' 个子图登记，不删除 Asset 里的文件）"';
        } else {
          removeAttrs = ' title="从资源库移除（不删除 Asset 里的文件）"';
        }
        var tags = '';
        if (locked) {
          tags += '<span class="asset-default-tag" title="Golden 默认资源：不可改动、不可移除">默认</span>';
        }
        if (isAtlasPage) {
          tags += '<span class="asset-atlas-tag" title="图集页：其下登记了 ' + childCount + ' 个子图">图集 · ' + childCount + '</span>';
        }
        var metaLine = '';
        if (isSprite) {
          var page = entryByAssetId.get(entry.atlasAssetId);
          var pageLabel = page
            ? '#' + page.assetId + ' ' + page.name
            : '#' + entry.atlasAssetId + '（缺失）';
          metaLine = '<span class="asset-atlas-meta" title="图集子图：从图集页裁剪">↳ 图集 ' +
            esc(pageLabel) + ' · (' + esc(String(entry.atlasX)) + ', ' + esc(String(entry.atlasY)) + ') ' +
            esc(String(entry.atlasW)) + '×' + esc(String(entry.atlasH)) + '</span>';
        }
        var rowClass = 'asset-row' +
          (selected ? ' is-selected' : '') +
          (locked ? ' is-locked' : '') +
          (isSprite ? ' is-atlas-sprite' : '') +
          (isAtlasPage ? ' is-atlas-page' : '');
        return '' +
          '<div class="' + rowClass + '" data-asset-row="' + esc(entry.key) + '" data-asset-id="' + esc(String(entry.assetId)) + '">' +
            '<span class="asset-id-cell">' +
              '<span class="asset-id" title="资源编号">#' + esc(String(entry.assetId)) + '</span>' +
              tags +
            '</span>' +
            '<span class="asset-name" title="' + esc(entry.name) + '">' +
              '<span class="asset-name-line"><code>' + esc(entry.name) + '</code></span>' +
              metaLine +
            '</span>' +
            '<input class="text-input asset-remarks-input" type="text" spellcheck="false" autocomplete="off" ' +
              'data-role="asset-remarks" data-id="' + esc(entry.key) + '" ' +
              'value="' + esc(entry.remarks) + '" placeholder="资源备注" aria-label="' + esc(entry.name) + ' 的备注"' + remarksAttrs + '>' +
            '<span class="asset-row-actions">' +
              '<button type="button" class="asset-view-btn" data-action="view-asset" data-id="' + esc(entry.key) + '" title="查看这个资源">查看</button>' +
              '<button type="button" class="asset-remove-btn" data-action="remove-asset" data-id="' + esc(entry.key) + '"' + removeAttrs + '>移除</button>' +
            '</span>' +
            '<div class="field-error asset-row-error" data-error-for="asset:' + esc(entry.key) + '"></div>' +
          '</div>';
      }).join('');
      var listHtml = rows || '<div class="asset-empty">还没有资源。选择「导入资源」把文件放进 <code>Asset/</code> 并登记编号，或用下方「导入图集」把 TexturePacker 图集切分成子图条目。</div>';

      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">ASSET LIBRARY</div>' +
              '<h2>资源库</h2>' +
              '<p class="hint"><code>AssetLibrary.json</code> 是本项目资源的唯一真相源：每项记录资源编号、资源名称（相对 <code>Asset/</code> 的路径）与备注，并据此生成 <code>src/asset/InkingAssetLibrary.cpp</code>。点「查看」可预览 <code>Asset/</code> 里对应的文件；图集子图条目存的是图集页编号与矩形，不单独占文件。</p>' +
            '</div>' +
          '</div>' +
          '<div class="asset-import-row">' +
            '<label class="asset-import-field">' +
              '<span class="asset-import-label">子文件夹（可选）</span>' +
              '<input class="text-input" type="text" spellcheck="false" autocomplete="off" data-role="asset-import-subfolder" placeholder="如 Icon；留空表示 Asset 根目录" aria-label="导入到的子文件夹">' +
            '</label>' +
            '<label class="asset-import-field">' +
              '<span class="asset-import-label">备注（可选）</span>' +
              '<input class="text-input" type="text" spellcheck="false" autocomplete="off" data-role="asset-import-remarks" placeholder="导入后可逐条修改（默认资源除外）" aria-label="本次导入的备注">' +
            '</label>' +
            '<button type="button" class="btn-add" data-action="import-asset"' + importDisabled + ' title="选择文件导入到 Asset/ 并自动分配不重复编号">导入资源</button>' +
          '</div>' +
          renderAtlasImportSection(atlasImport) +
          '<div class="asset-list">' + listHtml + '</div>' +
          '<section class="asset-preview-panel" data-asset-preview></section>' +
          '<div class="local-note">编号 1（示例图标）与编号 2（默认字体）是 Golden 默认资源，不可改动或移除；图集大图是普通资源（<code>atlasAssetId = 0</code>），子图条目的 <code>atlasAssetId</code> 指向大图、坐标取 frame 的 x/y/w/h 且不能指向另一个子图或自己。移除条目只改 <code>AssetLibrary.json</code>，不会删除 <code>Asset/</code> 里的文件；移除图集大图会一并移除其下子图登记。</div>' +
        '</section>';
    }

    function renderAssetOutputCard(state) {
      var shell = app.shell;
      var project = app.project;
      var bind = shell.outputBindingState();
      var canBind = !!(project && project.writable && typeof window.showDirectoryPicker === 'function');
      var bindDisabled = canBind ? '' : ' disabled title="当前为只读载入，浏览器无法写回输出目录"';
      var bindLabel = project && project.assetOutputHandle ? '重新绑定' : '绑定输出目录';
      var displayPath = shell.outputDisplayPath();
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

    function renderAssetEditor(state, assetState, assetPreview, atlasImport) {
      return [
        renderAssetLibraryCard(assetState, assetPreview, atlasImport),
        renderAssetOutputCard(state),
        '<div class="local-note">资源库写回 <code>AssetLibrary.json</code> · 生成物写入源文件输出目录或下载</div>'
      ].join('');
    }

    return {
      renderAtlasImportSection: renderAtlasImportSection,
      renderAssetLibraryCard: renderAssetLibraryCard,
      renderAssetOutputCard: renderAssetOutputCard,
      renderAssetEditor: renderAssetEditor
    };
  }

  root.GoldenAssetRender = { create: create };
})(window);
