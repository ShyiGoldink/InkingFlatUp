/*
 * Golden / ProtoWeb · app/config-render.js
 * 职责：InkingConfig 配置视图的卡片 HTML 生成（输出、颜色键、主题、设计尺寸、缩放档位、窗口选项、资源与加密、Tag）。
 * 边界：只读 state / project 生成字符串；不做事件绑定与状态修改（唯一例外：renderThemesCard 在初始主题 id 失效时回填 state）。
 */
(function (root) {
  'use strict';

  var Gen = root.InkingConfigGenerator;
  var ConfigModel = root.GoldenConfigModel;
  var Util = root.GoldenUtil;

  function create(app) {
    var esc = Util.esc;
    var BACKGROUND_KEY = ConfigModel.BACKGROUND_KEY;
    var cssRgba = ConfigModel.cssRgba;

    function themeDotStyle(state, theme) {
      var bgHex = Gen.normalizeColor(theme.colors[BACKGROUND_KEY]) || 'FFFFFFFF';
      var accentHex = null;
      var accentKey = state.colorKeys.find(function (k) {
        return k.name === 'Accent' || k.name === 'AccentHover';
      });
      if (accentKey) {
        accentHex = Gen.normalizeColor(theme.colors[accentKey.id]) || null;
      }
      if (!accentHex) {
        var differingKey = state.colorKeys.find(function (k) {
          var normalized = Gen.normalizeColor(theme.colors[k.id]);
          return normalized && normalized !== bgHex;
        });
        if (differingKey) {
          accentHex = Gen.normalizeColor(theme.colors[differingKey.id]) || null;
        }
      }
      if (!accentHex) {
        accentHex = bgHex;
      }
      return 'linear-gradient(135deg, ' + cssRgba(bgHex) + ' 0%, ' + cssRgba(bgHex) +
        ' 47%, ' + cssRgba(accentHex) + ' 53%, ' + cssRgba(accentHex) + ' 100%)';
    }

    function renderColorPanel(state, activeTheme) {
      var keys = [{ id: BACKGROUND_KEY, name: 'Background', fixed: true }].concat(
        state.colorKeys.map(function (k) {
          return { id: k.id, name: k.name, fixed: false };
        })
      );
      var rows = keys.map(function (key) {
        var path = 'color:' + activeTheme.id + ':' + key.id;
        var hex = Gen.normalizeColor(activeTheme.colors[key.id]) || 'FFFFFFFF';
        var label = key.fixed ? 'Background' : (key.name.trim() ? key.name : '（未命名）');
        return '' +
          '<div class="color-row">' +
            '<div class="color-meta">' +
              '<span class="color-key-name" data-color-label="' + esc(key.id) + '">' + esc(label) + '</span>' +
              (key.fixed ? '<span class="fixed-mini" title="固定起点">0</span>' : '') +
            '</div>' +
            '<div class="color-controls">' +
              '<label class="color-picker" title="选择 RGB 颜色（透明度请改右侧 AARRGGBB）">' +
                '<span class="swatch">' +
                  '<span class="swatch-fill" data-color-swatch data-path="' + esc(path) + '" style="background-color: ' + cssRgba(hex) + '"></span>' +
                '</span>' +
                '<input type="color" data-role="color-picker" data-path="' + esc(path) + '" value="#' + hex.slice(2).toLowerCase() + '" aria-label="' + esc(label) + ' 的 RGB 颜色">' +
              '</label>' +
              '<div class="hex-field">' +
                '<span class="hex-affix">0x</span>' +
                '<input type="text" class="hex-input" data-role="hex-input" data-path="' + esc(path) + '" value="' + esc(hex) + '" maxlength="10" spellcheck="false" autocomplete="off" aria-label="' + esc(label) + ' 的 AARRGGBB 色值">' +
                '<span class="hex-affix">u</span>' +
              '</div>' +
            '</div>' +
            '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
          '</div>';
      }).join('');

      return '' +
        '<div class="color-panel">' +
          '<div class="color-panel-head">' +
            '<div>' +
              '<div class="eyebrow">THEME COLORS</div>' +
              '<h3>配色 · <span data-active-theme-label="' + esc(activeTheme.id) + '">' + esc(activeTheme.name.trim() ? activeTheme.name : '（未命名）') + '</span></h3>' +
            '</div>' +
            '<span class="color-panel-note">0xAARRGGBBu · A 在前</span>' +
          '</div>' +
          '<div class="color-table">' + rows + '</div>' +
        '</div>';
    }

    function renderColorKeysCard(state) {
      var rows = state.colorKeys.map(function (key, index) {
        var path = 'colorKey:' + key.id;
        return '' +
          '<div class="name-row">' +
            '<span class="enum-index" title="枚举值 ' + (index + 1) + '">' + (index + 1) + '</span>' +
            '<div class="field grow">' +
              '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                'data-role="color-key-name" data-id="' + esc(key.id) + '" data-path="' + esc(path) + '" ' +
                'value="' + esc(key.name) + '" placeholder="颜色键名" aria-label="颜色键名称">' +
              '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
            '</div>' +
            '<div class="row-actions">' +
              '<button type="button" class="icon-btn" data-action="move-key-up" data-id="' + esc(key.id) + '" title="上移" aria-label="上移颜色键"' + (index === 0 ? ' disabled' : '') + '>↑</button>' +
              '<button type="button" class="icon-btn" data-action="move-key-down" data-id="' + esc(key.id) + '" title="下移" aria-label="下移颜色键"' + (index === state.colorKeys.length - 1 ? ' disabled' : '') + '>↓</button>' +
              '<button type="button" class="icon-btn danger" data-action="remove-color-key" data-id="' + esc(key.id) + '" title="删除" aria-label="删除颜色键">✕</button>' +
            '</div>' +
          '</div>';
      }).join('');

      var countValue = state.colorKeys.length + 1;
      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">ENUM · COLORKEY</div>' +
              '<h2>颜色键</h2>' +
              '<p class="hint"><code>Background</code> 固定为 0，<code>Count</code> 固定为末尾哨兵；中间的名字由你决定，重名、关键字和非法标识符会被拦截。</p>' +
            '</div>' +
            '<button type="button" class="btn-add" data-action="add-color-key">+ 添加颜色键</button>' +
          '</div>' +
          '<div class="fixed-row">' +
            '<span class="enum-index">0</span>' +
            '<code class="fixed-name">Background</code>' +
            '<span class="row-desc">主背景 / 弹层底</span>' +
            '<span class="lock-badge">固定</span>' +
          '</div>' +
          '<div class="name-list">' +
            (rows || '<div class="empty-hint">还没有自定义颜色键，当前只有 <code>Background</code> 与 <code>Count</code>。</div>') +
          '</div>' +
          '<div class="fixed-row sentinel">' +
            '<span class="enum-index">' + countValue + '</span>' +
            '<code class="fixed-name">Count</code>' +
            '<span class="row-desc">结尾哨兵 · 自动计算</span>' +
            '<span class="lock-badge">固定</span>' +
          '</div>' +
        '</section>';
    }

    function renderTagsCard(state) {
      var nativeCount = Gen.NATIVE_TAGS.length;
      var nativeRows = Gen.NATIVE_TAGS.map(function (name, index) {
        return '' +
          '<div class="fixed-row">' +
            '<span class="enum-index" title="原生 Tag · 枚举值 ' + index + '">' + index + '</span>' +
            '<code class="fixed-name">' + esc(name) + '</code>' +
            '<span class="row-desc">原生 Tag · 固定值 ' + index + '</span>' +
            '<span class="lock-badge">固定</span>' +
          '</div>';
      }).join('');

      var customRows = state.tags.map(function (tag, index) {
        var path = 'tag:' + tag.id;
        var enumValue = nativeCount + index;
        return '' +
          '<div class="name-row">' +
            '<span class="enum-index" title="追加 Tag · 枚举值 ' + enumValue + '">' + enumValue + '</span>' +
            '<div class="field grow">' +
              '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                'data-role="tag-name" data-id="' + esc(tag.id) + '" data-path="' + esc(path) + '" ' +
                'value="' + esc(tag.name) + '" placeholder="追加 Tag 名" aria-label="追加 Tag 名称">' +
              '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
            '</div>' +
            '<div class="row-actions">' +
              '<button type="button" class="icon-btn" data-action="move-tag-up" data-id="' + esc(tag.id) + '" title="上移" aria-label="上移追加 Tag"' + (index === 0 ? ' disabled' : '') + '>↑</button>' +
              '<button type="button" class="icon-btn" data-action="move-tag-down" data-id="' + esc(tag.id) + '" title="下移" aria-label="下移追加 Tag"' + (index === state.tags.length - 1 ? ' disabled' : '') + '>↓</button>' +
              '<button type="button" class="icon-btn danger" data-action="remove-tag" data-id="' + esc(tag.id) + '" title="删除追加 Tag" aria-label="删除追加 Tag">✕</button>' +
            '</div>' +
          '</div>';
      }).join('');

      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">ENUM · TAG</div>' +
              '<h2>Tag 类型</h2>' +
              '<p class="hint">原生五项固定为 0–4，不允许改名、删除或调序；只允许在 <code>Void</code> 之后追加新 Tag，重名、C++ 关键字与原生名会被拦截。</p>' +
            '</div>' +
            '<button type="button" class="btn-add" data-action="add-tag">+ 添加 Tag</button>' +
          '</div>' +
          '<div class="fixed-list">' + nativeRows + '</div>' +
          '<div class="name-list">' +
            (customRows || '<div class="empty-hint">还没有追加 Tag，当前只有原生五项（Window / Scene / Component / Field / Void）。</div>') +
          '</div>' +
        '</section>';
    }

    function renderThemesCard(state, activeTheme) {
      var themeRows = state.themes.map(function (theme, index) {
        var path = 'theme:' + theme.id;
        var isActive = theme.id === activeTheme.id;
        var onlyOne = state.themes.length <= 1;
        return '' +
          '<div class="theme-row' + (isActive ? ' is-active' : '') + '" data-theme-row="' + esc(theme.id) + '">' +
            '<span class="enum-index" title="枚举值 ' + index + '">' + index + '</span>' +
            '<button type="button" class="theme-select" data-action="select-theme" data-id="' + esc(theme.id) + '" ' +
              'title="编辑此主题的配色" aria-label="编辑主题 ' + esc(theme.name) + ' 的配色" aria-pressed="' + (isActive ? 'true' : 'false') + '">' +
              '<span class="theme-dot" style="background: ' + esc(themeDotStyle(state, theme)) + '"></span>' +
            '</button>' +
            '<div class="field grow">' +
              '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                'data-role="theme-name" data-id="' + esc(theme.id) + '" data-path="' + esc(path) + '" ' +
                'value="' + esc(theme.name) + '" placeholder="主题名" aria-label="主题名称">' +
              '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
            '</div>' +
            '<span class="count-badge" title="该主题包含的颜色数量">' + (state.colorKeys.length + 1) + ' 色</span>' +
            '<div class="row-actions">' +
              '<button type="button" class="icon-btn" data-action="move-theme-up" data-id="' + esc(theme.id) + '" title="上移" aria-label="上移主题"' + (index === 0 ? ' disabled' : '') + '>↑</button>' +
              '<button type="button" class="icon-btn" data-action="move-theme-down" data-id="' + esc(theme.id) + '" title="下移" aria-label="下移主题"' + (index === state.themes.length - 1 ? ' disabled' : '') + '>↓</button>' +
              '<button type="button" class="icon-btn danger" data-action="remove-theme" data-id="' + esc(theme.id) + '" title="' + (onlyOne ? '至少保留一个主题' : '删除主题') + '" aria-label="删除主题"' + (onlyOne ? ' disabled' : '') + '>✕</button>' +
            '</div>' +
          '</div>';
      }).join('');

      var currentIndex = state.themes.findIndex(function (t) {
        return t.id === state.initialThemeId;
      });
      if (currentIndex < 0) {
        currentIndex = 0;
        state.initialThemeId = state.themes[0].id;
      }
      var options = state.themes.map(function (theme) {
        return '<option value="' + esc(theme.id) + '"' +
          (theme.id === state.initialThemeId ? ' selected' : '') +
          ' data-theme-option="' + esc(theme.id) + '">' +
          esc(theme.name || '（未命名）') +
          '</option>';
      }).join('');

      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">ENUM · THEMEKEY</div>' +
              '<h2>主题</h2>' +
              '<p class="hint">主题顺序就是 <code>ThemeKey</code> 的顺序；点左侧色点切换正在编辑配色的主题。新增主题的所有颜色默认纯白 <code>0xFFFFFFFFu</code> 兜底。</p>' +
            '</div>' +
            '<button type="button" class="btn-add" data-action="add-theme">+ 添加主题</button>' +
          '</div>' +
          '<div class="name-list">' + themeRows + '</div>' +
          '<div class="initial-theme-row">' +
            '<div>' +
              '<div class="option-title"><code>_currentTheme</code><span class="opt-cn">启动时默认主题</span></div>' +
              '<div class="option-desc">生成 <code>inline static unsigned int _currentTheme = <span data-initial-index>' + currentIndex + '</span>;</code></div>' +
            '</div>' +
            '<select class="select" data-role="initial-theme" aria-label="启动时默认主题">' + options + '</select>' +
          '</div>' +
          '<div id="colorPanelHost">' + renderColorPanel(state, activeTheme) + '</div>' +
        '</section>';
    }

    function renderOutputCard(state) {
      var shell = app.shell;
      var project = app.project;
      var bind = shell.outputBindingState();
      var canBind = !!(project && project.writable && typeof window.showDirectoryPicker === 'function');
      var bindDisabled = canBind ? '' : ' disabled title="当前为只读载入，浏览器无法写回输出目录"';
      var bindLabel = project && project.outputHandle ? '重新绑定' : '绑定输出目录';
      var displayPath = shell.outputDisplayPath();
      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">PROJECT · OUTPUT</div>' +
              '<h2>项目输出</h2>' +
              '<p class="hint">写入 <code>config.json</code> 的 <code>generate.directory</code> 是生成物输出目录（相对 CXXCSS 文件夹）。当前输出：<code>' + esc(app.getActiveTarget().fileName) + '</code>。</p>' +
            '</div>' +
            '<div class="card-head-actions">' +
              '<button type="button" class="btn-add" data-action="reload-project" title="重新从文件夹读取 config.json 与组件目录">重新读取</button>' +
              '<button type="button" class="btn-add" data-action="reset-default-config" title="恢复为当前 InkingConfig.h 的默认内容">恢复默认内容</button>' +
            '</div>' +
          '</div>' +
          '<div class="output-path-row">' +
            '<label class="output-path-field">' +
              '<span class="output-path-label"><code>generate.directory</code><span>输出目录</span></span>' +
              '<input class="text-input output-path-input" type="text" spellcheck="false" autocomplete="off" ' +
                'data-role="generate-directory" data-path="generate.directory" ' +
                'value="' + esc(state.generateDirectory) + '" placeholder="../include" aria-label="生成物输出目录">' +
              '<span class="field-error" data-error-for="generate.directory"></span>' +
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

    function renderSizeCard(state) {
      var width = state.options.designWidth;
      var height = state.options.designHeight;
      var presets = [
        { w: 1080, h: 720 },
        { w: 1280, h: 720 },
        { w: 1920, h: 1080 },
        { w: 2560, h: 1440 }
      ];
      var presetButtons = presets.map(function (preset) {
        var current = width === preset.w && height === preset.h;
        return '<button type="button" class="preset-btn' + (current ? ' is-current' : '') + '" ' +
          'data-action="apply-size-preset" data-width="' + preset.w + '" data-height="' + preset.h + '" ' +
          'title="应用 ' + preset.w + ' × ' + preset.h + '">' + preset.w + ' × ' + preset.h + '</button>';
      }).join('');

      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">DESIGN CANVAS</div>' +
              '<h2>设计尺寸</h2>' +
              '<p class="hint">生成 <code>GetDesignWidth()</code> / <code>GetDesignHeight()</code>；取值为 1–16384 的整数，写入私有常量 <code>_designWidth</code> / <code>_designHeight</code>。</p>' +
            '</div>' +
          '</div>' +
          '<div class="size-grid">' +
            '<label class="size-field">' +
              '<span class="size-label"><code>GetDesignWidth()</code><span>设计宽度</span></span>' +
              '<span class="size-input-wrap">' +
                '<input class="size-input" type="number" min="1" max="16384" step="1" inputmode="numeric" ' +
                  'data-role="design-size" data-option="designWidth" data-path="designWidth" ' +
                  'value="' + esc(String(width)) + '" aria-label="设计宽度">' +
                '<span class="size-unit">px</span>' +
              '</span>' +
              '<span class="field-error" data-error-for="designWidth"></span>' +
            '</label>' +
            '<span class="size-times" aria-hidden="true">×</span>' +
            '<label class="size-field">' +
              '<span class="size-label"><code>GetDesignHeight()</code><span>设计高度</span></span>' +
              '<span class="size-input-wrap">' +
                '<input class="size-input" type="number" min="1" max="16384" step="1" inputmode="numeric" ' +
                  'data-role="design-size" data-option="designHeight" data-path="designHeight" ' +
                  'value="' + esc(String(height)) + '" aria-label="设计高度">' +
                '<span class="size-unit">px</span>' +
              '</span>' +
              '<span class="field-error" data-error-for="designHeight"></span>' +
            '</label>' +
          '</div>' +
          '<div class="preset-row">' +
            '<span class="preset-label">常用预设</span>' +
            presetButtons +
            '<button type="button" class="preset-btn swap" data-action="swap-size" title="交换宽度与高度">交换宽高</button>' +
          '</div>' +
        '</section>';
    }

    function renderZoomCard(state) {
      var rows = state.zoomLevels.map(function (level, index) {
        var path = 'zoomLevel:' + level.id;
        return '' +
          '<div class="name-row">' +
            '<span class="enum-index" title="缩放档位 ' + (index + 1) + '">' + (index + 1) + '</span>' +
            '<div class="field grow">' +
              '<input class="text-input" type="text" inputmode="decimal" spellcheck="false" autocomplete="off" ' +
                'data-role="zoom-level" data-id="' + esc(level.id) + '" data-path="' + esc(path) + '" ' +
                'value="' + esc(ConfigModel.formatZoomInput(level.value)) + '" placeholder="0.25 – 4.0" aria-label="缩放档位">' +
              '<div class="field-error" data-error-for="' + esc(path) + '"></div>' +
            '</div>' +
            '<div class="row-actions">' +
              '<button type="button" class="icon-btn danger" data-action="remove-zoom-level" data-id="' + esc(level.id) + '" title="删除缩放档位" aria-label="删除缩放档位">✕</button>' +
            '</div>' +
          '</div>';
      }).join('');

      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">WINDOW · ZOOM</div>' +
              '<h2>缩放档位</h2>' +
              '<p class="hint">自定义缩放候选档位，取值 <code>0.25–4.0</code>，数量不限；留空时生成 <code>_zoomLevels[1] = {0.0f}</code>、<code>_zoomLevelCount = 0</code>。生成时自动去重并升序排列。</p>' +
            '</div>' +
            '<button type="button" class="btn-add" data-action="add-zoom-level">+ 添加档位</button>' +
          '</div>' +
          '<div class="name-list">' +
            (rows || '<div class="empty-hint">还没有自定义缩放档位，生成默认占位值 0.0f，档位数量为 0。</div>') +
          '</div>' +
        '</section>';
    }

    function renderOptionsCard(state) {
      var backdropHex = Gen.normalizeColor(state.options.backdrop) || 'FF000000';

      function boolRow(option, cn, description) {
        var value = !!state.options[option];
        return '' +
          '<div class="option-row">' +
            '<div class="option-meta">' +
              '<div class="option-title"><code>' + option + '</code><span class="opt-cn">' + cn + '</span></div>' +
              '<div class="option-desc">' + description + '</div>' +
            '</div>' +
            '<div class="segmented" role="radiogroup" aria-label="' + option + '">' +
              '<label class="seg-option">' +
                '<input type="radio" name="opt-' + option + '" value="false" data-role="option-radio" data-option="' + option + '"' + (!value ? ' checked' : '') + '>' +
                '<span>false</span>' +
              '</label>' +
              '<label class="seg-option">' +
                '<input type="radio" name="opt-' + option + '" value="true" data-role="option-radio" data-option="' + option + '"' + (value ? ' checked' : '') + '>' +
                '<span>true</span>' +
              '</label>' +
            '</div>' +
          '</div>';
      }

      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">WINDOW &amp; RUNTIME</div>' +
              '<h2>窗口与运行选项</h2>' +
              '<p class="hint">布尔项用单选，<code>backdrop</code> 用颜色选择，<code>startupScene</code> 填默认场景名；都会写入 <code>InkingConfig</code> 的私有常量区。</p>' +
            '</div>' +
          '</div>' +
          '<div class="option-list">' +
            boolRow('borderless', '窗口是否有边框', '生成 <code>static constexpr bool borderless = ...;</code>') +
            boolRow('transparent', '窗口是否透明（没有最底层颜色）', '生成 <code>static constexpr bool transparent = ...;</code>') +
            boolRow('roundedCorners', '窗口是否要有圆角', '生成 <code>static constexpr bool roundedCorners = ...;</code>') +
            boolRow('isFullScreen', '是否启动即全屏', '生成 <code>static constexpr bool isFullScreen = ...;</code>') +
            boolRow('alwaysOnTop', '窗口是否总是置顶', '生成 <code>static constexpr bool alwaysOnTop = ...;</code>') +
            '<div class="option-row">' +
              '<div class="option-meta">' +
                '<div class="option-title"><code>startupScene</code><span class="opt-cn">默认场景名（Show/Open 未显式指定场景时渲染它）</span></div>' +
                '<div class="option-desc">生成 <code>StartupScene()</code> / <code>_startupScene</code>；默认 <code>MainScene</code>，不能为空，不能含控制字符或换行。</div>' +
              '</div>' +
              '<div class="asset-control">' +
                '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                  'data-role="startup-scene" data-path="startupScene" ' +
                  'value="' + esc(state.startupScene) + '" placeholder="MainScene" aria-label="默认场景名">' +
                '<div class="field-error" data-error-for="startupScene"></div>' +
              '</div>' +
            '</div>' +
            '<div class="option-row">' +
              '<div class="option-meta">' +
                '<div class="option-title"><code>backdrop</code><span class="opt-cn">letterbox 的留白颜色（默认纯黑不透明）</span></div>' +
                '<div class="option-desc">生成 <code>static constexpr unsigned int backdrop = 0xAARRGGBBu;</code></div>' +
              '</div>' +
              '<div class="backdrop-control">' +
                '<div class="color-controls">' +
                  '<label class="color-picker" title="选择 RGB 颜色（透明度请改右侧 AARRGGBB）">' +
                    '<span class="swatch">' +
                      '<span class="swatch-fill" data-color-swatch data-path="backdrop" style="background-color: ' + cssRgba(backdropHex) + '"></span>' +
                    '</span>' +
                    '<input type="color" data-role="color-picker" data-path="backdrop" value="#' + backdropHex.slice(2).toLowerCase() + '" aria-label="backdrop 的 RGB 颜色">' +
                  '</label>' +
                  '<div class="hex-field">' +
                    '<span class="hex-affix">0x</span>' +
                    '<input type="text" class="hex-input" data-role="hex-input" data-path="backdrop" value="' + esc(backdropHex) + '" maxlength="10" spellcheck="false" autocomplete="off" aria-label="backdrop 的 AARRGGBB 色值">' +
                    '<span class="hex-affix">u</span>' +
                  '</div>' +
                '</div>' +
                '<div class="field-error" data-error-for="backdrop"></div>' +
              '</div>' +
            '</div>' +
          '</div>' +
        '</section>';
    }

    function renderAssetCard(state) {
      var encryptionOptions = Gen.ENCRYPTION_METHODS.map(function (method) {
        return '<option value="' + esc(method.id) + '"' +
          (state.assetEncryption === method.id ? ' selected' : '') + '>' +
          esc(method.id) + '</option>';
      }).join('');

      return '' +
        '<section class="card">' +
          '<div class="card-head">' +
            '<div>' +
              '<div class="eyebrow">ASSET &amp; ENCRYPTION</div>' +
              '<h2>资源与加密</h2>' +
              '<p class="hint"><code>ProjectAssetPath</code> 是项目资源位置（默认 <code>CXXCSS/Asset</code>，可填相对项目的路径或本机绝对路径），仅供 Golden 后续使用、运行时项目不读取；<code>AssetPath</code> 是相对 exe 所在目录的运行期资源目录；加密方式只能从支持的枚举中选择，目前只有 <code>none</code>。</p>' +
            '</div>' +
          '</div>' +
          '<div class="option-list">' +
            '<div class="option-row">' +
              '<div class="option-meta">' +
                '<div class="option-title"><code>projectAssetPath</code><span class="opt-cn">项目资源位置（默认 CXXCSS 下的 Asset 文件夹）</span></div>' +
                '<div class="option-desc">生成 <code>ProjectAssetPath()</code> / <code>_projectAssetPath</code>；用户显式指定的本机资源位置，Golden 后续会用到，运行时项目不读取。可填相对 CXXCSS 的路径或本机绝对路径。</div>' +
              '</div>' +
              '<div class="asset-control">' +
                '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                  'data-role="project-asset-path" data-path="projectAssetPath" ' +
                  'value="' + esc(state.projectAssetPath) + '" placeholder="Asset（默认 CXXCSS 下的 Asset，或 /path/to/assets、D:\\assets）" aria-label="项目资源位置">' +
                '<div class="field-error" data-error-for="projectAssetPath"></div>' +
              '</div>' +
            '</div>' +
            '<div class="option-row">' +
              '<div class="option-meta">' +
                '<div class="option-title"><code>assetPath</code><span class="opt-cn">运行期资源目录（相对 exe 目录，默认 Asset）</span></div>' +
                '<div class="option-desc">生成 <code>AssetPath()</code> / <code>_assetPath</code>；项目实际运行时使用。</div>' +
              '</div>' +
              '<div class="asset-control">' +
                '<input class="text-input" type="text" spellcheck="false" autocomplete="off" ' +
                  'data-role="asset-path" data-path="assetPath" ' +
                  'value="' + esc(state.assetPath) + '" placeholder="Asset" aria-label="运行期资源相对路径">' +
                '<div class="field-error" data-error-for="assetPath"></div>' +
              '</div>' +
            '</div>' +
            '<div class="option-row">' +
              '<div class="option-meta">' +
                '<div class="option-title"><code>assetEncryption</code><span class="opt-cn">资源加密方式（目前仅 none）</span></div>' +
                '<div class="option-desc">生成 <code>AssetEncryption()</code> / <code>_assetEncryption</code>；只能从支持的加密方式中选择。</div>' +
              '</div>' +
              '<div class="asset-control">' +
                '<select class="select" data-role="asset-encryption" data-path="assetEncryption" aria-label="资源加密方式">' + encryptionOptions + '</select>' +
                '<div class="field-error" data-error-for="assetEncryption"></div>' +
              '</div>' +
            '</div>' +
          '</div>' +
        '</section>';
    }

    function renderConfigEditor(state) {
      var activeTheme = ConfigModel.getActiveTheme(state);
      return [
        renderOutputCard(state),
        renderColorKeysCard(state),
        renderThemesCard(state, activeTheme),
        renderSizeCard(state),
        renderZoomCard(state),
        renderOptionsCard(state),
        renderAssetCard(state),
        renderTagsCard(state),
        '<div class="local-note">项目配置写回 <code>config.json</code> · InkingConfig 写回 <code>InkingConfig.json</code> · 生成物写入输出目录或下载</div>'
      ].join('');
    }

    return {
      renderColorPanel: renderColorPanel,
      renderColorKeysCard: renderColorKeysCard,
      renderTagsCard: renderTagsCard,
      renderThemesCard: renderThemesCard,
      renderOutputCard: renderOutputCard,
      renderSizeCard: renderSizeCard,
      renderZoomCard: renderZoomCard,
      renderOptionsCard: renderOptionsCard,
      renderAssetCard: renderAssetCard,
      renderConfigEditor: renderConfigEditor
    };
  }

  root.GoldenConfigRender = { create: create };
})(window);
