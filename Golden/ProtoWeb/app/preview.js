/*
 * Golden / ProtoWeb · app/preview.js
 * 职责：预览面板与校验反馈的 DOM 渲染：C++ 语法高亮、字段行内错误、顶部错误条、预览区代码/状态/统计。
 * 边界：只读 app.lastValidCode / app.currentErrors / app.state 来渲染；不改业务状态；不判断校验规则。
 */
(function (root) {
  'use strict';

  var Util = root.GoldenUtil;
  var ConfigModel = root.GoldenConfigModel;

  var HL_KEYWORDS = new Set([
    'pragma', 'once', 'static_assert', 'enum', 'class', 'struct', 'public',
    'private', 'const', 'constexpr', 'static', 'inline', 'unsigned', 'int',
    'bool', 'noexcept', 'return', 'if', 'false', 'true', 'sizeof'
  ]);
  var HL_TOKEN_RE = /(\/\/[^\n]*)|("(?:[^"\\]|\\.)*")|(0x[0-9A-Fa-f]+u?)|(#[A-Za-z]+)|([A-Za-z_][A-Za-z0-9_]*)|(\d+)/g;

  function highlightLine(line) {
    var out = '';
    var last = 0;
    var match;
    var esc = Util.esc;
    HL_TOKEN_RE.lastIndex = 0;
    while ((match = HL_TOKEN_RE.exec(line))) {
      out += esc(line.slice(last, match.index));
      var token = match[0];
      if (match[1]) {
        out += '<span class="tok-comment">' + esc(token) + '</span>';
      } else if (match[2]) {
        out += '<span class="tok-string">' + esc(token) + '</span>';
      } else if (match[3]) {
        out += '<span class="tok-number">' + esc(token) + '</span>';
      } else if (match[4]) {
        out += '<span class="tok-keyword">' + esc(token) + '</span>';
      } else if (match[5]) {
        if (HL_KEYWORDS.has(token)) {
          out += '<span class="tok-keyword">' + esc(token) + '</span>';
        } else if (/^[A-Z]/.test(token)) {
          out += '<span class="tok-type">' + esc(token) + '</span>';
        } else {
          out += esc(token);
        }
      } else {
        out += esc(token);
      }
      last = HL_TOKEN_RE.lastIndex;
    }
    out += esc(line.slice(last));
    return out;
  }

  function highlightCpp(code) {
    var lines = code.replace(/\n$/, '').split('\n');
    return lines.map(function (line) {
      return '<span class="code-line">' + highlightLine(line) + '</span>';
    }).join('');
  }

  function create(app) {
    var refs = app.refs;

    function applyFieldErrors(fieldErrors) {
      refs.editorRoot.querySelectorAll('.is-invalid').forEach(function (el) {
        el.classList.remove('is-invalid');
      });
      refs.editorRoot.querySelectorAll('.field-error').forEach(function (el) {
        el.textContent = '';
      });
      fieldErrors.forEach(function (message, path) {
        refs.editorRoot.querySelectorAll('[data-path]').forEach(function (el) {
          if (el.dataset.path === path) {
            el.classList.add('is-invalid');
          }
        });
        refs.editorRoot.querySelectorAll('[data-error-for]').forEach(function (el) {
          if (el.dataset.errorFor === path) {
            el.textContent = message;
          }
        });
      });
    }

    function renderErrorBanner(errors) {
      var errorBanner = refs.errorBanner;
      errorBanner.textContent = '';
      if (errors.length === 0) {
        errorBanner.hidden = true;
        return;
      }
      errorBanner.hidden = false;
      var title = document.createElement('div');
      title.className = 'error-banner-title';
      title.textContent = '有 ' + errors.length + ' 处需要修正后才能复制或下载：';
      errorBanner.appendChild(title);

      var list = document.createElement('ul');
      errors.slice(0, 6).forEach(function (err) {
        var li = document.createElement('li');
        var label = err.domPath ? ConfigModel.describeDomPath(app.state, err.domPath) : '';
        li.textContent = (label ? label + '：' : '') + err.message;
        list.appendChild(li);
      });
      if (errors.length > 6) {
        var more = document.createElement('li');
        more.textContent = '……还有 ' + (errors.length - 6) + ' 处';
        list.appendChild(more);
      }
      errorBanner.appendChild(list);
    }

    function renderPreview(isValid) {
      var code = app.lastValidCode;
      if (!code) {
        refs.codePreview.innerHTML = highlightCpp('// 修正左侧配置错误后将在此生成代码');
        refs.codeWrap.classList.add('is-stale');
      } else {
        refs.codePreview.innerHTML = highlightCpp(code);
        refs.codeWrap.classList.toggle('is-stale', !isValid);
      }

      if (isValid) {
        refs.previewStatus.className = 'preview-status is-ok';
        refs.previewStatus.textContent = '已同步';
      } else {
        refs.previewStatus.className = 'preview-status is-error';
        refs.previewStatus.textContent = app.currentErrors.length + ' 处错误';
      }

      if (code) {
        var lineCount = code.replace(/\n$/, '').split('\n').length;
        var byteCount = new TextEncoder().encode(code).length;
        refs.codeStats.textContent = (isValid ? '' : '上次有效 · ') + lineCount + ' 行 · ' + byteCount + ' 字节';
      } else {
        refs.codeStats.textContent = '等待有效配置';
      }
    }

    return {
      applyFieldErrors: applyFieldErrors,
      renderErrorBanner: renderErrorBanner,
      renderPreview: renderPreview
    };
  }

  root.GoldenPreview = {
    create: create,
    highlightLine: highlightLine,
    highlightCpp: highlightCpp
  };
})(window);
