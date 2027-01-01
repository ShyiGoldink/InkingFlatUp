/*
 * Golden / ProtoWeb · app/fs.js
 * 职责：File System Access API 与文件句柄的薄封装：读写文本/二进制、沿路径取目录、列出组件文件夹、读文件候选项。
 * 边界：不认 CXXCSS schema（项目级解析在 session.js）；不改页面状态；出错时向上抛。
 */
(function (root) {
  'use strict';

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

  function sortComponents(folders, componentOrder) {
    var order = componentOrder || [];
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

  async function listComponentFolders(dirHandle, componentOrder) {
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
    return sortComponents(folders, componentOrder);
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

  root.GoldenFS = {
    hasDirectoryPicker: hasDirectoryPicker,
    readTextFromHandle: readTextFromHandle,
    writeTextToHandle: writeTextToHandle,
    ensureDirectoryPath: ensureDirectoryPath,
    writeFileToHandle: writeFileToHandle,
    sortComponents: sortComponents,
    listComponentFolders: listComponentFolders,
    resolveExistingFile: resolveExistingFile,
    prefixErrors: prefixErrors
  };
})(window);
