/*
 * Golden / ProtoWeb · app/dom.js
 * 职责：页面固定元素的引用表、toast 提示、浏览器下载触发。
 * 边界：不持有业务状态；DOM id 约定集中在 getRefs()，页面改 id 时只改这里。
 */
(function (root) {
  'use strict';

  function getRefs(doc) {
    return {
      editorPane: doc.getElementById('editorPane'),
      editorRoot: doc.getElementById('editorRoot'),
      projectTreeEl: doc.getElementById('projectTree'),
      projectNameEl: doc.getElementById('projectName'),
      projectStatusEl: doc.getElementById('projectStatus'),
      projectStatusTextEl: doc.getElementById('projectStatusText'),
      sidebarOpenBtn: doc.getElementById('sidebarOpenBtn'),
      sidebarOpenLabelEl: doc.getElementById('sidebarOpenLabel'),
      sidebarOutputStateEl: doc.getElementById('sidebarOutputState'),
      previewPathEl: doc.getElementById('previewPath'),
      codePreview: doc.getElementById('codePreview'),
      codeWrap: doc.getElementById('codeWrap'),
      previewStatus: doc.getElementById('previewStatus'),
      codeStats: doc.getElementById('codeStats'),
      errorBanner: doc.getElementById('errorBanner'),
      downloadBtn: doc.getElementById('downloadBtn'),
      copyBtn: doc.getElementById('copyBtn'),
      openProjectBtn: doc.getElementById('openProjectBtn'),
      saveConfigBtn: doc.getElementById('saveConfigBtn'),
      saveConfigLabelEl: doc.getElementById('saveConfigLabel'),
      generateBtn: doc.getElementById('generateBtn'),
      generateLabelEl: doc.getElementById('generateLabel'),
      fallbackInput: doc.getElementById('projectFallbackInput'),
      assetImportInput: doc.getElementById('assetImportInput'),
      atlasJsonInput: doc.getElementById('atlasJsonInput'),
      atlasImageInput: doc.getElementById('atlasImageInput'),
      toastEl: doc.getElementById('toast')
    };
  }

  function createToast(toastEl) {
    var toastTimer = null;
    return function toast(message) {
      toastEl.textContent = message;
      toastEl.classList.add('is-visible');
      clearTimeout(toastTimer);
      toastTimer = setTimeout(function () {
        toastEl.classList.remove('is-visible');
      }, 2200);
    };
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

  function fallbackCopyToClipboard(text) {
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
    return ok;
  }

  root.GoldenDom = {
    getRefs: getRefs,
    createToast: createToast,
    triggerDownload: triggerDownload,
    fallbackCopyToClipboard: fallbackCopyToClipboard
  };
})(window);
