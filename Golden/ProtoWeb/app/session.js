/*
 * Golden / ProtoWeb · app/session.js
 * 职责：CXXCSS 项目会话生命周期与持久化：
 *       - 读取三份 JSON + 组件目录（目录句柄或只读 fallback 文件列表），校验后建立/替换 app.project / app.state / app.assetState；
 *       - 打开（目录选择器 / 只读兼容）、重新读取、默认初始化、用默认配置覆盖、恢复默认内容；
 *       - 按文件级脏标记序列化并写回（config.json / InkingConfig.json / AssetLibrary.json），自动保存防抖与只读导出。
 * 边界：不渲染配置/资源库表单（由 target Controller 负责）；不直接弹表单错误；输出目录绑定与生成写文件在 app.js。
 */
(function (root) {
  'use strict';

  var Gen = root.InkingConfigGenerator;
  var Project = root.CXXCSSProject;
  var FS = root.GoldenFS;
  var Dom = root.GoldenDom;
  var ConfigModel = root.GoldenConfigModel;
  var AssetModel = root.GoldenAssetModel;

  function create(app) {
    var refs = app.refs;
    var saveTimer = null;

    function readProjectDirectory(dirHandle, writable) {
      return (async function () {
        var components = await FS.listComponentFolders(dirHandle, Project.DEFAULT_COMPONENT_FOLDERS);
        var projectFile = await FS.resolveExistingFile(dirHandle, ['config.json', 'Config/config.json']);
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
            error: FS.prefixErrors(projectFile.path, projectParsed.errors)
          });
        }
        var projectView = Project.projectDocumentToView(projectParsed.doc);

        var targetFile = await FS.resolveExistingFile(dirHandle, ['InkingConfig.json', 'Config/InkingConfig.json']);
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
            error: FS.prefixErrors(targetFile.path, targetParsed.errors)
          });
        }

        // AssetLibrary.json：可选文件；缺失时按默认资源库（含两个默认资源）处理（首次保存/导入时创建）
        var assetFile = await FS.resolveExistingFile(dirHandle, ['AssetLibrary.json', 'Config/AssetLibrary.json']);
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
              error: FS.prefixErrors(assetFile.path, assetParsed.errors)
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
      })();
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
      app.draftErrors.clear();
      app.currentErrors = [];
      app.lastValidCode = '';
      app.hasBlockingErrors = true;
      app.assetPreview.reset();
      if (app.assetView && app.assetView.resetAtlasImport) {
        app.assetView.resetAtlasImport();
      }
      app.viewMode = 'config';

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
        app.project = createProjectSession(base);
        app.state = null;
        app.assetState = null;
        app.shell.renderProjectErrorView();
        return;
      }

      var combinedView = Object.assign({}, result.targetView, {
        generateDirectory: result.projectView.generateDirectory,
        sourceDirectory: result.projectView.sourceDirectory
      });
      app.state = ConfigModel.buildStateFromView(combinedView);
      app.assetState = AssetModel.buildAssetStateFromView(result.assetView || AssetModel.makeDefaultAssetView());
      base.configComment = result.projectView.comment;
      base.targetComment = result.targetView.comment;
      base.assetComment = result.assetView ? result.assetView.comment : undefined;
      app.project = createProjectSession(base);
      app.shell.renderProjectTree();
      app.shell.syncProjectChrome();
      app.renderEditor();
    }

    async function openProjectFromHandle(dirHandle, writable) {
      if (app.project && app.project.dirty) {
        if (!window.confirm('当前项目有未保存的修改。切换项目将丢失这些修改，继续？')) {
          return;
        }
      }
      if (app.project && app.project.saving && app.project.savePromise) {
        try {
          await app.project.savePromise;
        } catch (err) {
          /* ignore */
        }
      }

      var result;
      try {
        result = await readProjectDirectory(dirHandle, writable);
      } catch (err) {
        app.toast('读取项目失败：' + (err && err.message ? err.message : err));
        return;
      }

      if (result.missingProject) {
        if (!window.confirm('这个文件夹里没有 config.json。要把它初始化为新的 CXXCSS 项目吗？\n将写入默认 config.json、InkingConfig.json、AssetLibrary.json（含两个默认资源登记），并创建 Asset/ 与空的组件文件夹。')) {
          return;
        }
        try {
          await FS.writeTextToHandle(
            dirHandle,
            Project.PROJECT_FILE_NAME,
            Project.stringifyDocument(Project.createDefaultProjectDocument())
          );
          await FS.writeTextToHandle(
            dirHandle,
            Project.INKING_CONFIG_FILE_NAME,
            Project.stringifyDocument(Project.createDefaultInkingConfigDocument(Gen.DEFAULT_SPEC))
          );
          await FS.writeTextToHandle(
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
          app.toast('初始化项目失败：' + (err && err.message ? err.message : err));
          return;
        }
        if (result.missingProject) {
          app.toast('初始化后仍找不到 config.json');
          return;
        }
      }

      if (result.missingTarget) {
        if (!window.confirm('文件夹里没有 InkingConfig.json（InkingConfig 的配置数据）。\n要创建一份默认 InkingConfig 配置吗？')) {
          return;
        }
        try {
          await FS.writeTextToHandle(
            dirHandle,
            Project.INKING_CONFIG_FILE_NAME,
            Project.stringifyDocument(Project.createDefaultInkingConfigDocument(Gen.DEFAULT_SPEC))
          );
          result = await readProjectDirectory(dirHandle, writable);
        } catch (err) {
          app.toast('创建 InkingConfig.json 失败：' + (err && err.message ? err.message : err));
          return;
        }
        if (result.missingTarget) {
          app.toast('创建后仍找不到 InkingConfig.json');
          return;
        }
      }

      finishOpenProject(dirHandle, writable, result, null);
      if (app.project && !app.project.error) {
        app.toast('已打开项目：' + app.project.name);
      }
    }

    async function openProjectWithPicker() {
      if (!FS.hasDirectoryPicker()) {
        refs.fallbackInput.click();
        return;
      }
      try {
        var dirHandle = await window.showDirectoryPicker({ id: 'cxxcss-project', mode: 'readwrite' });
        await openProjectFromHandle(dirHandle, true);
      } catch (err) {
        if (err && err.name === 'AbortError') {
          return;
        }
        app.toast('无法打开目录选择器：' + (err && err.message ? err.message : err) + '；可尝试只读载入');
      }
    }

    async function openProjectFromFallbackFiles(fileList) {
      if (!fileList || fileList.length === 0) {
        return;
      }
      if (app.project && app.project.dirty &&
          !window.confirm('当前项目有未保存的修改。切换项目将丢失这些修改，继续？')) {
        refs.fallbackInput.value = '';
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
        app.toast('所选文件夹里没有 config.json');
        refs.fallbackInput.value = '';
        return;
      }
      if (!targetEntry) {
        app.toast('所选文件夹里没有 InkingConfig.json');
        refs.fallbackInput.value = '';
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
        app.toast('读取配置文件失败：' + (err && err.message ? err.message : err));
        refs.fallbackInput.value = '';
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
      FS.sortComponents(components, Project.DEFAULT_COMPONENT_FOLDERS);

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
        errors = errors.concat(FS.prefixErrors(projectName, projectParsed.errors));
      }
      if (!targetParsed.ok) {
        errors = errors.concat(FS.prefixErrors(targetName, targetParsed.errors));
      }
      if (assetParsed && !assetParsed.ok) {
        errors = errors.concat(FS.prefixErrors(assetName, assetParsed.errors));
      }

      if (saveTimer) {
        clearTimeout(saveTimer);
        saveTimer = null;
      }
      app.draftErrors.clear();
      app.currentErrors = [];
      app.lastValidCode = '';
      app.hasBlockingErrors = true;
      app.assetPreview.reset();
      if (app.assetView && app.assetView.resetAtlasImport) {
        app.assetView.resetAtlasImport();
      }
      app.viewMode = 'config';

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
        app.project = createProjectSession(base);
        app.state = null;
        app.assetState = null;
        refs.fallbackInput.value = '';
        app.shell.renderProjectErrorView();
        return;
      }

      var projectView = Project.projectDocumentToView(projectParsed.doc);
      var targetView = Project.inkingDocumentToView(targetParsed.doc);
      var assetView = assetParsed ? Project.assetLibraryDocumentToView(assetParsed.doc) : null;
      var combinedView = Object.assign({}, targetView, {
        generateDirectory: projectView.generateDirectory,
        sourceDirectory: projectView.sourceDirectory
      });
      app.state = ConfigModel.buildStateFromView(combinedView);
      app.assetState = AssetModel.buildAssetStateFromView(assetView || AssetModel.makeDefaultAssetView());
      base.configComment = projectView.comment;
      base.targetComment = targetView.comment;
      base.assetComment = assetView ? assetView.comment : undefined;
      app.project = createProjectSession(base);
      refs.fallbackInput.value = '';
      app.shell.renderProjectTree();
      app.shell.syncProjectChrome();
      app.renderEditor();
      app.toast('已只读载入项目：' + rootName);
    }

    async function reloadProjectFromDisk() {
      if (!app.project) {
        openProjectWithPicker();
        return;
      }
      if (app.project.kind === 'fallback') {
        refs.fallbackInput.click();
        return;
      }
      if (!app.project.handle) {
        return;
      }
      if (app.project.dirty && !window.confirm('重新读取会丢弃未保存的修改，继续？')) {
        return;
      }
      var result;
      try {
        result = await readProjectDirectory(app.project.handle, app.project.writable);
      } catch (err) {
        app.toast('重新读取失败：' + (err && err.message ? err.message : err));
        return;
      }
      if (!result.ok) {
        if (saveTimer) {
          clearTimeout(saveTimer);
          saveTimer = null;
        }
        app.draftErrors.clear();
        app.currentErrors = [];
        app.lastValidCode = '';
        app.hasBlockingErrors = true;
        app.project = createProjectSession({
          kind: 'fs',
          handle: app.project.handle,
          configDirHandle: result.configDirHandle || app.project.handle,
          configFileName: result.configFileName || Project.PROJECT_FILE_NAME,
          configName: result.configName || Project.PROJECT_FILE_NAME,
          targetDirHandle: result.targetDirHandle || result.configDirHandle || app.project.handle,
          targetFileName: result.targetFileName || Project.INKING_CONFIG_FILE_NAME,
          targetName: result.targetName || Project.INKING_CONFIG_FILE_NAME,
          name: app.project.name,
          writable: app.project.writable,
          components: result.components || [],
          outputHandle: app.project.outputHandle,
          errorFile: result.errorFile || (result.missingTarget ? Project.INKING_CONFIG_FILE_NAME : null),
          error: result.error || [{ path: Project.INKING_CONFIG_FILE_NAME, message: '文件夹里没有 InkingConfig.json' }]
        });
        app.state = null;
        app.shell.renderProjectErrorView();
        return;
      }
      var preservedOutput = app.project.outputHandle;
      var preservedAssetOutput = app.project.assetOutputHandle;
      var projectName = app.project.name;
      finishOpenProject(app.project.handle, app.project.writable, result, preservedOutput, projectName, preservedAssetOutput);
      if (app.project && !app.project.error) {
        app.toast('已重新读取 config.json、InkingConfig.json 与 AssetLibrary.json');
      }
    }

    async function overwriteConfigWithDefault() {
      if (!app.project || !app.project.writable) {
        return;
      }
      if (!window.confirm('用默认配置覆盖 config.json、InkingConfig.json 与 AssetLibrary.json？\nAssetLibrary.json 会重置为含两个默认资源的默认资源库（Asset/ 里的文件不会被删除）。此操作不可撤销。')) {
        return;
      }
      var configDir = app.project.configDirHandle || app.project.handle;
      var configFile = app.project.configFileName || Project.PROJECT_FILE_NAME;
      var targetDir = app.project.targetDirHandle || configDir;
      var targetFile = app.project.targetFileName || Project.INKING_CONFIG_FILE_NAME;
      var assetDir = app.project.assetDirHandle || configDir;
      var assetFile = app.project.assetFileName || Project.ASSET_LIBRARY_FILE_NAME;
      var rootHandle = app.project.handle;
      var writable = app.project.writable;
      var name = app.project.name;
      var outputHandle = app.project.outputHandle;
      var assetOutputHandle = app.project.assetOutputHandle;
      try {
        await FS.writeTextToHandle(
          configDir,
          configFile,
          Project.stringifyDocument(Project.createDefaultProjectDocument())
        );
        await FS.writeTextToHandle(
          targetDir,
          targetFile,
          Project.stringifyDocument(Project.createDefaultInkingConfigDocument(Gen.DEFAULT_SPEC))
        );
        await FS.writeTextToHandle(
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
        app.toast('覆盖配置失败：' + (err && err.message ? err.message : err));
        return;
      }
      var result;
      try {
        result = await readProjectDirectory(rootHandle, writable);
      } catch (err) {
        app.toast('覆盖后重新读取失败：' + (err && err.message ? err.message : err));
        return;
      }
      finishOpenProject(rootHandle, writable, result, outputHandle, name, assetOutputHandle);
      if (app.project && !app.project.error) {
        app.toast('已用默认配置覆盖并重新加载');
      }
    }

    function resetDefaultConfig() {
      if (!app.project || app.project.error) {
        return;
      }
      if (!window.confirm('恢复为当前 InkingConfig.h 的默认内容？生成目录、主题、窗口、设计尺寸与缩放档位都会重置，当前编辑将丢失。')) {
        return;
      }
      app.state = ConfigModel.makeDefaultState();
      app.draftErrors.clear();
      app.currentErrors = [];
      app.lastValidCode = '';
      app.hasBlockingErrors = false;
      app.shell.clearOutputBindingIfMismatch();
      app.markDirty('both');
      app.renderEditor();
      app.toast('已恢复默认内容（尚未保存到项目文件）');
    }

    function scheduleAutoSave() {
      if (saveTimer) {
        clearTimeout(saveTimer);
        saveTimer = null;
      }
      if (!app.project || !app.project.writable || app.project.error ||
          !app.project.dirty || app.hasBlockingErrors || app.project.saving) {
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
      if (!app.project || app.project.error) {
        return false;
      }
      if (app.hasBlockingErrors) {
        app.shell.updateProjectStatus();
        if (!fromAuto) {
          app.toast('配置有错误，请先修正再保存');
        }
        return false;
      }
      if (app.otherViewBlockingError()) {
        app.shell.updateProjectStatus();
        if (!fromAuto) {
          app.toast('另一个视图仍有配置错误，请先切回去修正再保存');
        }
        return false;
      }
      if (!app.project.writable) {
        if (!fromAuto) {
          downloadConfigJson();
        }
        return false;
      }
      if (app.project.saving && app.project.savePromise) {
        var inFlightOk = false;
        try {
          inFlightOk = await app.project.savePromise;
        } catch (err) {
          inFlightOk = false;
        }
        if (!app.project) {
          return false;
        }
        if (!app.project.dirty) {
          return !!inFlightOk && !app.project.lastError;
        }
        return saveConfigNow(fromAuto);
      }

      var writeConfig = app.project.configDirty || (!fromAuto && !app.project.targetDirty && !app.project.assetsDirty);
      var writeTarget = app.project.targetDirty || (!fromAuto && !app.project.configDirty && !app.project.assetsDirty);
      var writeAssets = app.project.assetsDirty || (!fromAuto && !app.project.configDirty && !app.project.targetDirty);
      if (!writeConfig && !writeTarget && !writeAssets) {
        return true;
      }
      var configSnapshot = null;
      var targetSnapshot = null;
      var assetsSnapshot = null;
      try {
        if (writeConfig) {
          configSnapshot = ConfigModel.serializeProjectConfigDocument(app.state, app.project.configComment);
        }
        if (writeTarget) {
          targetSnapshot = ConfigModel.serializeInkingConfigDocument(app.state, app.project.targetComment);
        }
        if (writeAssets) {
          assetsSnapshot = AssetModel.serializeAssetLibraryDocument(app.assetState, app.project.assetComment);
        }
      } catch (err) {
        app.project.lastError = err && err.message ? err.message : String(err);
        app.shell.updateProjectStatus();
        app.toast('保存失败：' + app.project.lastError);
        return false;
      }

      var active = app.project;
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
      app.syncActionState(!app.hasBlockingErrors);

      var promise = (async function () {
        var ok = true;
        var writeErrors = [];
        if (writeConfig) {
          try {
            await FS.writeTextToHandle(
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
            await FS.writeTextToHandle(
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
            await FS.writeTextToHandle(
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
          app.toast('写入配置失败：' + active.lastError);
        }
        active.savePromise = null;
        if (app.project === active) {
          app.syncActionState(!app.hasBlockingErrors);
          if (active.dirty && ok && !app.hasBlockingErrors) {
            scheduleAutoSave();
          }
        }
        return ok;
      })();

      active.savePromise = promise;
      return await promise;
    }

    async function handleSaveClick() {
      if (!app.project) {
        app.toast('先打开 CXXCSS 文件夹');
        return;
      }
      if (app.project.error) {
        app.toast('配置文件有错误，修正后重新读取');
        return;
      }
      if (app.hasBlockingErrors) {
        app.toast('配置有错误，请先修正');
        return;
      }
      if (!app.project.writable) {
        downloadConfigJson();
        return;
      }
      var ok = await saveConfigNow(false);
      if (ok) {
        app.toast('已保存到项目文件');
      }
    }

    function downloadConfigJson() {
      if (!app.project || app.project.error || app.hasBlockingErrors || app.otherViewBlockingError()) {
        app.toast('配置有错误，无法导出');
        return;
      }
      Dom.triggerDownload(
        ConfigModel.serializeProjectConfigDocument(app.state, app.project.configComment),
        Project.PROJECT_FILE_NAME,
        'application/json;charset=utf-8'
      );
      Dom.triggerDownload(
        ConfigModel.serializeInkingConfigDocument(app.state, app.project.targetComment),
        Project.INKING_CONFIG_FILE_NAME,
        'application/json;charset=utf-8'
      );
      Dom.triggerDownload(
        AssetModel.serializeAssetLibraryDocument(app.assetState, app.project.assetComment),
        Project.ASSET_LIBRARY_FILE_NAME,
        'application/json;charset=utf-8'
      );
      app.toast('已导出 config.json、InkingConfig.json 与 AssetLibrary.json');
    }

    return {
      readProjectDirectory: readProjectDirectory,
      createProjectSession: createProjectSession,
      finishOpenProject: finishOpenProject,
      openProjectFromHandle: openProjectFromHandle,
      openProjectWithPicker: openProjectWithPicker,
      openProjectFromFallbackFiles: openProjectFromFallbackFiles,
      reloadProjectFromDisk: reloadProjectFromDisk,
      overwriteConfigWithDefault: overwriteConfigWithDefault,
      resetDefaultConfig: resetDefaultConfig,
      scheduleAutoSave: scheduleAutoSave,
      saveConfigNow: saveConfigNow,
      handleSaveClick: handleSaveClick,
      downloadConfigJson: downloadConfigJson
    };
  }

  root.GoldenSession = { create: create };
})(window);
