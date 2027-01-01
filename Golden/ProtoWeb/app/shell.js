/*
 * Golden / ProtoWeb · app/shell.js
 * 职责：应用外壳渲染与状态：侧栏项目树、项目标题/保存状态、输出路径与目录绑定状态、欢迎页、项目错误页。
 * 边界：只读 app 状态并调用 app.syncActionState / app.assetPreview.reset；不读写文件、不执行保存或生成。
 */
(function (root) {
  'use strict';

  var Project = root.CXXCSSProject;
  var Util = root.GoldenUtil;
  var Preview = root.GoldenPreview;

  function create(app) {
    var esc = Util.esc;

    function currentOutputDirectoryValue() {
      if (!app.state) {
        return '';
      }
      var raw = app.viewMode === 'asset' ? app.state.generateSourceDirectory : app.state.generateDirectory;
      return raw == null ? '' : String(raw).trim();
    }

    function outputDisplayPath() {
      var fileName = app.getActiveTarget().fileName;
      if (!app.state) {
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
      if (!app.state) {
        return '';
      }
      return Util.folderNameOfDirectory(currentOutputDirectoryValue());
    }

    function currentOutputHandle() {
      if (!app.project) {
        return null;
      }
      return app.viewMode === 'asset' ? app.project.assetOutputHandle : app.project.outputHandle;
    }

    function outputBindingState() {
      if (!app.project) {
        return { text: '未打开项目', cls: '' };
      }
      if (app.project.error) {
        return { text: '配置有误', cls: 'is-readonly' };
      }
      if (!app.project.writable) {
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
      if (!app.project) {
        return '等待打开项目';
      }
      if (app.project.error) {
        return '配置有误';
      }
      if (!app.project.writable) {
        return '只读 · 生成时下载';
      }
      var handle = currentOutputHandle();
      return handle ? '已绑定 ' + handle.name : '输出目录未绑定（生成时选择）';
    }

    function clearOutputBindingIfMismatch() {
      if (!app.project || !app.state) {
        return;
      }
      var expected = Util.folderNameOfDirectory(app.state.generateDirectory);
      if (app.project.outputHandle && expected && app.project.outputHandle.name !== expected) {
        app.project.outputHandle = null;
        syncOutputBindingUI();
        updateProjectStatus();
      }
    }

    function clearAssetOutputBindingIfMismatch() {
      if (!app.project || !app.state) {
        return;
      }
      var expected = Util.folderNameOfDirectory(app.state.generateSourceDirectory);
      if (app.project.assetOutputHandle && expected && app.project.assetOutputHandle.name !== expected) {
        app.project.assetOutputHandle = null;
        syncOutputBindingUI();
        updateProjectStatus();
      }
    }

    function fileHasConfigError(fileLabel) {
      if (!app.project || !app.project.error) {
        return false;
      }
      if (app.project.errorFile === 'both') {
        return true;
      }
      if (app.project.errorFile &&
          (app.project.errorFile === fileLabel ||
           app.project.errorFile.indexOf(fileLabel) !== -1 ||
           fileLabel.indexOf(app.project.errorFile) !== -1)) {
        return true;
      }
      return app.project.error.some(function (err) {
        return err.path && (err.path === fileLabel || err.path.indexOf(fileLabel) !== -1);
      });
    }

    function renderProjectTree() {
      var projectTreeEl = app.refs.projectTreeEl;
      if (!app.project) {
        projectTreeEl.innerHTML = '<div class="tree-empty">打开一个包含 <code>config.json</code>、<code>InkingConfig.json</code> 与 <code>AssetLibrary.json</code> 的 CXXCSS 文件夹即成为一个项目。</div>';
        return;
      }
      var folderSvg = '<svg class="folder-icon" viewBox="0 0 16 16" fill="none" aria-hidden="true">' +
        '<path d="M2 4.6A1.6 1.6 0 0 1 3.6 3h3L8 4.5h4.4A1.6 1.6 0 0 1 14 6.1v5.3A1.6 1.6 0 0 1 12.4 13H3.6A1.6 1.6 0 0 1 2 11.4z" stroke="currentColor" stroke-width="1.3"/>' +
        '</svg>';
      var html = '<div class="tree-root">' + folderSvg + '<span>' + esc(app.project.name) + '/</span></div>';
      var projectConfigError = fileHasConfigError(app.project.configName);
      var targetConfigError = fileHasConfigError(app.project.targetName);
      var assetName = app.project.assetName || Project.ASSET_LIBRARY_FILE_NAME;
      var assetLibraryError = fileHasConfigError(assetName);
      html += '<div class="tree-item tree-config' + (projectConfigError ? ' is-error' : '') + '">' +
        '<span class="file-badge" aria-hidden="true">JSON</span>' +
        '<span class="tree-meta">' +
          '<span class="tree-name">' + esc(app.project.configName) + '</span>' +
          '<span class="tree-sub">' + (projectConfigError ? '配置文件有误' : 'Golden 项目配置 · 生成目录') + '</span>' +
        '</span>' +
        '<span class="tree-tag">' + (projectConfigError ? '有误' : '项目') + '</span>' +
        '</div>';
      html += '<div class="tree-item tree-config tree-clickable' + (targetConfigError ? ' is-error' : (app.viewMode === 'config' ? ' is-active' : '')) + '" data-tree-view="config" role="button" tabindex="0">' +
        '<span class="file-badge" aria-hidden="true">JSON</span>' +
        '<span class="tree-meta">' +
          '<span class="tree-name">' + esc(app.project.targetName) + '</span>' +
          '<span class="tree-sub">' + (targetConfigError ? '配置文件有误' : 'InkingConfig 配置 · 点击编辑') + '</span>' +
        '</span>' +
        '<span class="tree-tag">' + (targetConfigError ? '有误' : (app.viewMode === 'config' ? '活动' : '编辑')) + '</span>' +
        '</div>';
      html += '<div class="tree-item tree-config tree-clickable' + (assetLibraryError ? ' is-error' : (app.viewMode === 'asset' ? ' is-active' : '')) + '" data-tree-view="asset" role="button" tabindex="0">' +
        '<span class="file-badge" aria-hidden="true">JSON</span>' +
        '<span class="tree-meta">' +
          '<span class="tree-name">' + esc(assetName) + '</span>' +
          '<span class="tree-sub">' + (assetLibraryError ? '配置文件有误' : '资源库 · 唯一真相源') + '</span>' +
        '</span>' +
        '<span class="tree-tag">' + (assetLibraryError ? '有误' : (app.viewMode === 'asset' ? '活动' : '资源')) + '</span>' +
        '</div>';
      if (app.project.components && app.project.components.length > 0) {
        app.project.components.forEach(function (folder) {
          if (folder.name === Project.DEFAULT_ASSET_FOLDER) {
            var assetCount = app.assetState && Array.isArray(app.assetState.assets) ? app.assetState.assets.length : 0;
            html += '<div class="tree-item tree-folder tree-clickable' + (app.viewMode === 'asset' ? ' is-active' : '') + '" data-tree-view="asset" role="button" tabindex="0">' + folderSvg +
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

    function syncProjectChrome() {
      if (app.project) {
        app.refs.projectNameEl.textContent = app.project.name;
        app.refs.projectNameEl.title = app.project.kind === 'fallback' ? app.project.name + '（只读载入）' : app.project.name;
        app.refs.sidebarOpenLabelEl.textContent = '切换 CXXCSS 文件夹';
      } else {
        app.refs.projectNameEl.textContent = '未打开项目';
        app.refs.projectNameEl.title = '';
        app.refs.sidebarOpenLabelEl.textContent = '打开 CXXCSS 文件夹';
      }
    }

    function updateProjectStatus() {
      var refs = app.refs;
      if (!app.project) {
        refs.projectStatusEl.className = 'sidebar-status';
        refs.projectStatusTextEl.textContent = '选择 CXXCSS 文件夹开始';
        refs.projectStatusTextEl.title = '';
        if (refs.sidebarOutputStateEl) {
          refs.sidebarOutputStateEl.textContent = '等待打开项目';
        }
        return;
      }
      if (app.project.error) {
        var failedName = app.project.errorFile && app.project.errorFile !== 'both'
          ? app.project.errorFile : '项目配置';
        refs.projectStatusEl.className = 'sidebar-status is-error';
        refs.projectStatusTextEl.textContent = failedName + ' 读取失败';
        refs.projectStatusTextEl.title = failedName + ' 读取失败';
        if (refs.sidebarOutputStateEl) {
          refs.sidebarOutputStateEl.textContent = '配置有误';
        }
        return;
      }
      var text;
      var cls;
      if (!app.project.writable) {
        text = '只读模式 · 修改需导出配置';
        cls = 'is-readonly';
      } else if (app.project.saving) {
        text = '正在保存配置…';
        cls = 'is-dirty';
      } else if (app.project.lastError) {
        text = '保存失败：' + app.project.lastError;
        cls = 'is-error';
      } else if (app.project.dirty && app.hasBlockingErrors) {
        text = '有错误 · 暂未保存';
        cls = 'is-error';
      } else if (app.project.dirty) {
        text = '有未保存修改';
        cls = 'is-dirty';
      } else {
        text = '已保存到项目文件';
        cls = 'is-ok';
      }
      refs.projectStatusEl.className = 'sidebar-status' + (cls ? ' ' + cls : '');
      refs.projectStatusTextEl.textContent = text;
      refs.projectStatusTextEl.title = text;
      if (refs.sidebarOutputStateEl) {
        refs.sidebarOutputStateEl.textContent = sidebarOutputStateText();
      }
    }

    function syncOutputPathDisplays() {
      var refs = app.refs;
      var path = app.state ? outputDisplayPath() : app.getActiveTarget().fileName;
      refs.previewPathEl.textContent = path;
      document.querySelectorAll('[data-output-path]').forEach(function (el) {
        el.textContent = path;
        if (el.classList.contains('output-path-result-value')) {
          el.title = path;
        }
      });
      if (app.state) {
        document.title = 'Golden · ProtoWeb — ' + app.getActiveTarget().fileName + ' 生成器';
      } else if (app.project && app.project.error) {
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
      var canBind = !!(app.project && app.project.writable && root.GoldenFS.hasDirectoryPicker());
      app.refs.editorRoot.querySelectorAll('[data-action="bind-output"]').forEach(function (btn) {
        btn.disabled = !canBind;
        btn.textContent = currentOutputHandle() ? '重新绑定' : '绑定输出目录';
        btn.title = canBind ? '选择输出目录并授权写入' : '当前为只读载入，浏览器无法写回输出目录';
      });
      if (app.refs.sidebarOutputStateEl) {
        app.refs.sidebarOutputStateEl.textContent = sidebarOutputStateText();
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

    function setPreviewPlaceholder(codeText, statusText, statusClass, statsText) {
      var refs = app.refs;
      refs.errorBanner.hidden = true;
      refs.errorBanner.textContent = '';
      refs.codePreview.innerHTML = Preview.highlightCpp(codeText);
      refs.codeWrap.classList.add('is-stale');
      refs.previewStatus.className = statusClass;
      refs.previewStatus.textContent = statusText;
      refs.codeStats.textContent = statsText;
    }

    function renderWelcomeView() {
      app.state = null;
      app.assetState = null;
      app.viewMode = 'config';
      app.assetPreview.reset();
      if (app.assetView && app.assetView.resetAtlasImport) {
        app.assetView.resetAtlasImport();
      }
      renderProjectTree();
      syncProjectChrome();
      app.refs.editorRoot.innerHTML = renderWelcomeCardHTML();
      setPreviewPlaceholder(
        '// 打开 CXXCSS 文件夹后，这里会实时显示生成的 InkingConfig.h',
        '未打开项目',
        'preview-status',
        '等待打开项目'
      );
      app.syncActionState(false);
    }

    function renderProjectErrorView() {
      app.viewMode = 'config';
      app.assetState = null;
      app.assetPreview.reset();
      if (app.assetView && app.assetView.resetAtlasImport) {
        app.assetView.resetAtlasImport();
      }
      renderProjectTree();
      syncProjectChrome();
      var errors = app.project && app.project.error ? app.project.error : [];
      var items = errors.map(function (err) {
        var prefix = err.path ? '<strong>' + esc(err.path) + '</strong>：' : '';
        return '<li>' + prefix + esc(err.message) + '</li>';
      }).join('');
      var buttons = '';
      if (app.project && app.project.kind === 'fallback') {
        buttons += '<button type="button" class="btn btn-primary" data-action="open-project-fallback">重新选择文件夹</button>';
        buttons += '<button type="button" class="btn btn-ghost" data-action="open-project">用目录模式打开</button>';
      } else {
        buttons += '<button type="button" class="btn btn-primary" data-action="reload-project">重新读取</button>';
        if (app.project && app.project.writable) {
          buttons += '<button type="button" class="btn btn-ghost" data-action="overwrite-default-config">用默认配置覆盖</button>';
        }
        buttons += '<button type="button" class="btn btn-ghost" data-action="open-project">换一个文件夹</button>';
      }
      var errorTitle = app.project && app.project.errorFile && app.project.errorFile !== 'both'
        ? app.project.errorFile + ' 无法读取'
        : '配置文件无法读取';
      app.refs.editorRoot.innerHTML = '<section class="card project-error-card">' +
        '<div class="eyebrow">PROJECT ERROR</div>' +
        '<h2>' + esc(errorTitle) + '</h2>' +
        '<p class="hint">修正配置文件后重新读取。当前不会自动写回或覆盖你的文件。</p>' +
        '<div class="error-list"><ul>' + items + '</ul></div>' +
        '<div class="welcome-actions">' + buttons + '</div>' +
        '</section>';
      setPreviewPlaceholder(
        '// 配置文件有错误，修正并重新读取后生成预览',
        '配置有误',
        'preview-status is-error',
        '未生成'
      );
      app.syncActionState(false);
    }

    return {
      outputDisplayPath: outputDisplayPath,
      expectedOutputFolderName: expectedOutputFolderName,
      currentOutputHandle: currentOutputHandle,
      outputBindingState: outputBindingState,
      sidebarOutputStateText: sidebarOutputStateText,
      clearOutputBindingIfMismatch: clearOutputBindingIfMismatch,
      clearAssetOutputBindingIfMismatch: clearAssetOutputBindingIfMismatch,
      renderProjectTree: renderProjectTree,
      syncProjectChrome: syncProjectChrome,
      updateProjectStatus: updateProjectStatus,
      syncOutputPathDisplays: syncOutputPathDisplays,
      syncOutputBindingUI: syncOutputBindingUI,
      renderWelcomeView: renderWelcomeView,
      renderProjectErrorView: renderProjectErrorView
    };
  }

  root.GoldenShell = { create: create };
})(window);
