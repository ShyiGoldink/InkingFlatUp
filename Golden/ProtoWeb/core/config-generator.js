(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }
  root.InkingConfigGenerator = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  var CPP_KEYWORDS = new Set([
    'alignas', 'alignof', 'and', 'and_eq', 'asm', 'atomic_cancel',
    'atomic_commit', 'atomic_noexcept', 'auto', 'bitand', 'bitor', 'bool',
    'break', 'case', 'catch', 'char', 'char16_t', 'char32_t', 'char8_t',
    'class', 'compl', 'concept', 'const', 'const_cast', 'consteval',
    'constexpr', 'constinit', 'continue', 'co_await', 'co_return',
    'co_yield', 'decltype', 'default', 'delete', 'do', 'double',
    'dynamic_cast', 'else', 'enum', 'explicit', 'export', 'extern', 'false',
    'float', 'for', 'friend', 'goto', 'if', 'inline', 'int', 'long',
    'mutable', 'namespace', 'new', 'noexcept', 'not', 'not_eq', 'nullptr',
    'operator', 'or', 'or_eq', 'private', 'protected', 'public', 'reflexpr',
    'register', 'reinterpret_cast', 'requires', 'return', 'short', 'signed',
    'sizeof', 'static', 'static_assert', 'static_cast', 'struct', 'switch',
    'synchronized', 'template', 'this', 'thread_local', 'throw', 'true',
    'try', 'typedef', 'typeid', 'typename', 'union', 'unsigned', 'using',
    'virtual', 'void', 'volatile', 'wchar_t', 'while', 'xor', 'xor_eq'
  ]);

  // Tag 枚举的原生五项：顺序与值固定，只允许在它们之后追加；生成器不接受改动原生项
  var NATIVE_TAGS = ['Window', 'Scene', 'Component', 'Field', 'Void'];

  // 资源加密方式：目前只支持 none；后续扩展时在此追加 id 与 C++ 枚举名
  var ENCRYPTION_METHODS = [
    { id: 'none', enumerator: 'None' }
  ];
  var DEFAULT_ASSET_PATH = 'Asset';
  var DEFAULT_STARTUP_SCENE = 'MainScene';
  // 项目资源位置默认指向 CXXCSS 下的 Asset 文件夹（相对项目解析；也允许用户显式填本机绝对路径）
  var DEFAULT_PROJECT_ASSET_PATH = 'Asset';

  var DEFAULT_SPEC = {
    colorKeys: [
      'SurfaceWhite',
      'SurfaceLow',
      'SurfaceHigh',
      'SurfaceLowest',
      'Border',
      'Accent',
      'AccentHover',
      'TextPrimary',
      'TextSecondary',
      'TextDisabled',
      'TextOnAccent'
    ],
    tags: [],
    themes: [
      {
        name: 'ModernBrightPurple',
        colors: [
          'FFFCFAF8', 'FFFFFFFF', 'FFF3F1EF', 'FFF8F6F4',
          'FFEBE9E6', 'FFD1CDC8', 'FF9380C2', 'FFA28FD0',
          'FF1C1C1C', 'FF585858', 'FF888888', 'FFFFFFFF'
        ]
      }
    ],
    currentThemeIndex: 0,
    borderless: false,
    transparent: false,
    roundedCorners: false,
    backdrop: 'FF000000',
    isFullScreen: false,
    alwaysOnTop: false,
    designWidth: 1080,
    designHeight: 720,
    startupScene: DEFAULT_STARTUP_SCENE,
    zoomLevels: [],
    projectAssetPath: DEFAULT_PROJECT_ASSET_PATH,
    assetPath: DEFAULT_ASSET_PATH,
    assetEncryption: 'none'
  };

  function createDefaultSpec() {
    return JSON.parse(JSON.stringify(DEFAULT_SPEC));
  }

  function normalizeColor(value) {
    if (typeof value !== 'string') {
      return null;
    }
    var s = value.trim();
    s = s.replace(/^#/, '');
    s = s.replace(/^0x/i, '');
    s = s.replace(/u$/i, '');
    if (/^[0-9a-fA-F]{6}$/.test(s)) {
      s = 'FF' + s;
    }
    if (!/^[0-9a-fA-F]{8}$/.test(s)) {
      return null;
    }
    return s.toUpperCase();
  }

  function isValidIdentifier(name) {
    return /^[A-Za-z_][A-Za-z0-9_]*$/.test(name);
  }

  function basicNameError(name) {
    if (typeof name !== 'string' || name.length === 0) {
      return '名称不能为空';
    }
    if (!isValidIdentifier(name)) {
      return '必须是合法的 C++ 标识符（以字母或下划线开头，只含字母、数字、下划线）';
    }
    if (CPP_KEYWORDS.has(name)) {
      return '不能使用 C++ 关键字「' + name + '」';
    }
    return null;
  }

  function duplicateSet(names) {
    var counts = new Map();
    names.forEach(function (name) {
      if (typeof name === 'string' && name.length > 0) {
        counts.set(name, (counts.get(name) || 0) + 1);
      }
    });
    return counts;
  }

  var ZOOM_MIN = 0.25;
  var ZOOM_MAX = 4.0;

  function isValidZoomLevel(value) {
    return typeof value === 'number' && Number.isFinite(value) &&
      value >= ZOOM_MIN && value <= ZOOM_MAX;
  }

  // 用户填写的档位允许任意顺序和重复；生成前统一去重并按升序排列
  function normalizeZoomLevels(levels) {
    var list = Array.isArray(levels) ? levels : [];
    var seen = new Set();
    var unique = [];
    list.forEach(function (value) {
      if (isValidZoomLevel(value) && !seen.has(value)) {
        seen.add(value);
        unique.push(value);
      }
    });
    unique.sort(function (a, b) { return a - b; });
    return unique;
  }

  function hasControlChars(value) {
    return /[\u0000-\u001f\u007f]/.test(value);
  }

  function isAbsoluteLocalPath(value) {
    return /^\//.test(value) ||
      /^[A-Za-z]:[\\/]/.test(value) ||
      /^\\\\/.test(value);
  }

  function isRelativeLocalPath(value) {
    return !/^[A-Za-z]:/.test(value) && !/^[\\/]/.test(value);
  }

  function encryptionMethodById(id) {
    for (var i = 0; i < ENCRYPTION_METHODS.length; i++) {
      if (ENCRYPTION_METHODS[i].id === id) {
        return ENCRYPTION_METHODS[i];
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

  function formatFloatLiteral(value) {
    var text = String(value);
    if (text.indexOf('.') === -1 && text.indexOf('e') === -1 && text.indexOf('E') === -1) {
      text += '.0';
    }
    return text + 'f';
  }

  function validateSpec(spec) {
    var errors = [];
    if (!spec || typeof spec !== 'object') {
      return [{ path: '', message: '配置数据无效' }];
    }

    var colorKeys = Array.isArray(spec.colorKeys) ? spec.colorKeys : [];
    var colorCounts = duplicateSet(colorKeys);
    colorKeys.forEach(function (name, index) {
      var message = basicNameError(name);
      if (!message && name === 'Background') {
        message = '「Background」固定为 0，不能用作其他颜色键名';
      } else if (!message && name === 'Count') {
        message = '「Count」是结尾哨兵，不能用作颜色键名';
      } else if (!message && colorCounts.get(name) > 1) {
        message = '名称重复：「' + name + '」';
      }
      if (message) {
        errors.push({ path: 'colorKeys[' + index + ']', message: message });
      }
    });

    if (spec.tags !== undefined && !Array.isArray(spec.tags)) {
      errors.push({ path: 'tags', message: 'tags 必须是字符串数组（只列原生五项之后的追加项）' });
    }
    var tags = Array.isArray(spec.tags) ? spec.tags : [];
    var tagCounts = duplicateSet(NATIVE_TAGS.concat(tags));
    tags.forEach(function (name, index) {
      var tagMessage = basicNameError(name);
      if (!tagMessage && NATIVE_TAGS.indexOf(name) !== -1) {
        tagMessage = '「' + name + '」是原生 Tag（固定为 ' + NATIVE_TAGS.join(' / ') + '），不能重复或覆盖';
      } else if (!tagMessage && tagCounts.get(name) > 1) {
        tagMessage = '名称重复：「' + name + '」';
      }
      if (tagMessage) {
        errors.push({ path: 'tags[' + index + ']', message: tagMessage });
      }
    });

    var themes = Array.isArray(spec.themes) ? spec.themes : [];
    if (themes.length === 0) {
      errors.push({ path: 'themes', message: '至少需要保留一个主题' });
    }

    var themeNames = themes.map(function (theme) {
      return theme && typeof theme.name === 'string' ? theme.name : '';
    });
    var themeCounts = duplicateSet(themeNames);
    var expectedColors = colorKeys.length + 1;

    themes.forEach(function (theme, themeIndex) {
      var themePath = 'themes[' + themeIndex + ']';
      if (!theme || typeof theme !== 'object') {
        errors.push({ path: themePath + '.name', message: '主题数据无效' });
        return;
      }

      var nameMessage = basicNameError(theme.name);
      if (!nameMessage && theme.name === 'Count') {
        nameMessage = '「Count」是结尾哨兵，不能用作主题名';
      } else if (!nameMessage && themeCounts.get(theme.name) > 1) {
        nameMessage = '名称重复：「' + theme.name + '」';
      }
      if (nameMessage) {
        errors.push({ path: themePath + '.name', message: nameMessage });
      }

      var colors = Array.isArray(theme.colors) ? theme.colors : null;
      if (!colors) {
        errors.push({ path: themePath + '.colors', message: '主题缺少颜色表' });
        return;
      }
      if (colors.length !== expectedColors) {
        errors.push({
          path: themePath + '.colors',
          message: '颜色数量应为 ' + expectedColors + '（Background + 颜色键），实际为 ' + colors.length
        });
      }
      colors.forEach(function (color, colorIndex) {
        if (normalizeColor(color) === null) {
          errors.push({
            path: themePath + '.colors[' + colorIndex + ']',
            message: '色值需为 AARRGGBB 格式的 8 位十六进制（当前值：' + String(color) + '）'
          });
        }
      });
    });

    if (typeof spec.currentThemeIndex !== 'number' ||
        !Number.isInteger(spec.currentThemeIndex) ||
        spec.currentThemeIndex < 0 ||
        spec.currentThemeIndex >= themes.length) {
      errors.push({ path: 'currentThemeIndex', message: '启动主题下标超出 ThemeKey 范围' });
    }

    if (normalizeColor(spec.backdrop) === null) {
      errors.push({ path: 'backdrop', message: 'backdrop 需为 AARRGGBB 格式的 8 位十六进制' });
    }

    ['borderless', 'transparent', 'roundedCorners', 'isFullScreen', 'alwaysOnTop'].forEach(function (key) {
      if (typeof spec[key] !== 'boolean') {
        errors.push({ path: key, message: key + ' 必须是布尔值' });
      }
    });

    if (spec.zoomLevels !== undefined) {
      if (!Array.isArray(spec.zoomLevels)) {
        errors.push({ path: 'zoomLevels', message: 'zoomLevels 必须是数字数组（范围 0.25–4.0）' });
      } else {
        spec.zoomLevels.forEach(function (value, index) {
          if (!isValidZoomLevel(value)) {
            errors.push({
              path: 'zoomLevels[' + index + ']',
              message: '缩放档位需为 0.25–4.0 之间的数字（当前值：' + String(value) + '）'
            });
          }
        });
      }
    }

    ['designWidth', 'designHeight'].forEach(function (key) {
      var value = spec[key];
      if (typeof value !== 'number' || !Number.isInteger(value) || value < 1 || value > 16384) {
        errors.push({ path: key, message: key + ' 必须是 1–16384 的整数' });
      }
    });

    if (spec.startupScene !== undefined) {
      if (typeof spec.startupScene !== 'string') {
        errors.push({ path: 'startupScene', message: 'startupScene 必须是字符串（默认场景名）' });
      } else if (spec.startupScene.trim() === '') {
        errors.push({ path: 'startupScene', message: 'startupScene 不能为空' });
      } else if (hasControlChars(spec.startupScene)) {
        errors.push({ path: 'startupScene', message: 'startupScene 不能包含控制字符或换行' });
      }
    }

    if (spec.projectAssetPath !== undefined) {
      if (typeof spec.projectAssetPath !== 'string') {
        errors.push({ path: 'projectAssetPath', message: 'projectAssetPath 必须是字符串（默认 Asset，基于 CXXCSS；或本机绝对路径）' });
      } else if (hasControlChars(spec.projectAssetPath)) {
        errors.push({ path: 'projectAssetPath', message: 'projectAssetPath 不能包含控制字符或换行' });
      } else if (spec.projectAssetPath !== '' &&
        !isRelativeLocalPath(spec.projectAssetPath) &&
        !isAbsoluteLocalPath(spec.projectAssetPath)) {
        errors.push({ path: 'projectAssetPath', message: 'projectAssetPath 必须是空（默认 Asset）、相对项目的路径或本机绝对路径' });
      }
    }

    if (spec.assetPath !== undefined) {
      if (typeof spec.assetPath !== 'string') {
        errors.push({ path: 'assetPath', message: 'assetPath 必须是字符串（相对路径）' });
      } else if (spec.assetPath.trim() === '') {
        errors.push({ path: 'assetPath', message: 'assetPath 不能为空' });
      } else if (hasControlChars(spec.assetPath)) {
        errors.push({ path: 'assetPath', message: 'assetPath 不能包含控制字符或换行' });
      } else if (!isRelativeLocalPath(spec.assetPath)) {
        errors.push({ path: 'assetPath', message: 'assetPath 必须是相对路径（不能以 /、\\ 或盘符开头）' });
      }
    }

    if (spec.assetEncryption !== undefined) {
      if (typeof spec.assetEncryption !== 'string' || !encryptionMethodById(spec.assetEncryption)) {
        errors.push({
          path: 'assetEncryption',
          message: 'assetEncryption 只能选择：' + ENCRYPTION_METHODS.map(function (m) { return m.id; }).join('、')
        });
      }
    }

    return errors;
  }

  function generateCode(spec) {
    var customTags = Array.isArray(spec.tags) ? spec.tags : [];
    var tagEnumLines = NATIVE_TAGS.concat(customTags).map(function (name, index) {
      if (index === 0) {
        return '    ' + name + ' = 0,';
      }
      return '    ' + name + ',';
    });

    var colorKeyNames = ['Background'].concat(spec.colorKeys, ['Count']);
    var colorEnumLines = colorKeyNames.map(function (name, index) {
      if (index === 0) {
        return '    Background = 0,';
      }
      return '    ' + name + ',';
    });

    var themeEnumLines = spec.themes.map(function (theme, index) {
      if (index === 0) {
        return '    ' + theme.name + ' = 0,';
      }
      return '    ' + theme.name + ',';
    });
    themeEnumLines.push('    Count,');

    var zoomLevels = normalizeZoomLevels(spec.zoomLevels);
    var zoomArrayLiteral = zoomLevels.length === 0
      ? '{0.0f}'
      : '{' + zoomLevels.map(formatFloatLiteral).join(', ') + '}';
    var zoomArraySize = Math.max(1, zoomLevels.length);

    var startupScene = typeof spec.startupScene === 'string' && spec.startupScene.trim() !== ''
      ? spec.startupScene
      : DEFAULT_STARTUP_SCENE;
    var projectAssetPath = typeof spec.projectAssetPath === 'string' && spec.projectAssetPath.trim() !== ''
      ? spec.projectAssetPath
      : DEFAULT_PROJECT_ASSET_PATH;
    var assetPath = typeof spec.assetPath === 'string' && spec.assetPath !== ''
      ? spec.assetPath
      : DEFAULT_ASSET_PATH;
    var encryption = encryptionMethodById(spec.assetEncryption) ||
      encryptionMethodById('none');
    var encryptionEnumLines = ENCRYPTION_METHODS.map(function (method, index) {
      if (index === 0) {
        return '    ' + method.enumerator + ' = 0,';
      }
      return '    ' + method.enumerator + ',';
    });
    encryptionEnumLines.push('    Count,');

    var themeBlocks = spec.themes.map(function (theme) {
      var colorLines = theme.colors.map(function (color) {
        return '                0x' + normalizeColor(color) + 'u,';
      });
      return [
        '        {',
        '            ThemeKey::' + theme.name + ',',
        '            {',
        colorLines.join('\n'),
        '            },',
        '        },'
      ].join('\n');
    });

    var lines = [
      '// InkingFlatUp',
      '#pragma once',
      '',
      'enum class Tag : unsigned int {',
      tagEnumLines.join('\n'),
      '};',
      '',
      'static_assert(sizeof(unsigned int) >= 4,',
      '              "InkingConfig 需要至少 32 位的 unsigned int 承载 AARRGGBB");',
      '',
      'enum class ColorKey : unsigned int {',
      colorEnumLines.join('\n'),
      '};',
      '',
      'enum class ThemeKey : unsigned int {',
      themeEnumLines.join('\n'),
      '};',
      '',
      'enum class EncryptionMethod : unsigned int {',
      encryptionEnumLines.join('\n'),
      '};',
      '',
      'struct InkingTheme {',
      '    ThemeKey name;',
      '    unsigned int colors[static_cast<unsigned int>(ColorKey::Count)];',
      '};',
      '',
      'class InkingConfig {',
      'public:',
      '    static unsigned int Color(ColorKey key) noexcept {',
      '        return _kThemes[_currentTheme].colors[static_cast<unsigned int>(key)];',
      '    }',
      '    static const InkingTheme& CurrentTheme() noexcept {',
      '        return _kThemes[_currentTheme];',
      '    }',
      '    static ThemeKey CurrentThemeKey() noexcept {',
      '        return _kThemes[_currentTheme].name;',
      '    }',
      '    static bool SwitchTheme(ThemeKey key) noexcept {',
      '        const unsigned int index = static_cast<unsigned int>(key);',
      '        if (index >= static_cast<unsigned int>(ThemeKey::Count)) {',
      '            return false;',
      '        }',
      '        _currentTheme = index;',
      '        return true;',
      '    }',
      '',
      '    static constexpr bool Borderless() noexcept { return _borderless; }',
      '    static constexpr bool Transparent() noexcept { return _transparent; }',
      '    static constexpr bool RoundedCorners() noexcept { return _roundedCorners; }',
      '    static unsigned int Background() noexcept { return Color(ColorKey::Background); }',
      '    static constexpr unsigned int Backdrop() noexcept { return _backdrop; }',
      '    static constexpr bool IsFullScreen() noexcept { return _isFullScreen; }',
      '    static constexpr bool AlwaysOnTop() noexcept { return _alwaysOnTop; }',
      '    static constexpr int GetDesignWidth() noexcept { return _designWidth; }',
      '    static constexpr int GetDesignHeight() noexcept { return _designHeight; }',
      '    static constexpr const char* StartupScene() noexcept { return _startupScene; }',
      '    static constexpr const float* ZoomLevels() noexcept { return _zoomLevels; }',
      '    static constexpr unsigned int ZoomLevelCount() noexcept { return _zoomLevelCount; }',
      '    static constexpr const char* ProjectAssetPath() noexcept { return _projectAssetPath; }',
      '    static constexpr const char* AssetPath() noexcept { return _assetPath; }',
      '    static constexpr EncryptionMethod AssetEncryption() noexcept { return _assetEncryption; }',
      '',
      'private:',
      '    static constexpr InkingTheme _kThemes[] = {',
      themeBlocks.join('\n'),
      '    };',
      '    static_assert(sizeof(_kThemes) / sizeof(_kThemes[0]) ==',
      '                      static_cast<unsigned int>(ThemeKey::Count),',
      '                  "kThemes 项数与 ThemeKey 不一致");',
      '',
      '    inline static unsigned int _currentTheme = ' + spec.currentThemeIndex + ';',
      '',
      '    static constexpr bool _borderless = ' + (spec.borderless ? 'true' : 'false') + ';',
      '    static constexpr bool _transparent = ' + (spec.transparent ? 'true' : 'false') + ';',
      '    static constexpr bool _roundedCorners = ' + (spec.roundedCorners ? 'true' : 'false') + ';',
      '    static constexpr unsigned int _backdrop = 0x' + normalizeColor(spec.backdrop) + 'u;',
      '    static constexpr bool _isFullScreen = ' + (spec.isFullScreen ? 'true' : 'false') + ';',
      '    static constexpr bool _alwaysOnTop = ' + (spec.alwaysOnTop ? 'true' : 'false') + ';',
      '    static constexpr int _designWidth = ' + spec.designWidth + ';',
      '    static constexpr int _designHeight = ' + spec.designHeight + ';',
      '    static constexpr const char* _startupScene = "' + escapeCppString(startupScene) + '";',
      '    static constexpr float _zoomLevels[' + zoomArraySize + '] = ' + zoomArrayLiteral + ';',
      '    static constexpr unsigned int _zoomLevelCount = ' + zoomLevels.length + ';',
      '    static constexpr const char* _projectAssetPath = "' + escapeCppString(projectAssetPath) + '";',
      '    static constexpr const char* _assetPath = "' + escapeCppString(assetPath) + '";',
      '    static constexpr EncryptionMethod _assetEncryption = EncryptionMethod::' + encryption.enumerator + ';',
      '};',
      ''
    ];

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
    NATIVE_TAGS: NATIVE_TAGS,
    ENCRYPTION_METHODS: ENCRYPTION_METHODS,
    DEFAULT_PROJECT_ASSET_PATH: DEFAULT_PROJECT_ASSET_PATH,
    DEFAULT_STARTUP_SCENE: DEFAULT_STARTUP_SCENE,
    DEFAULT_SPEC: DEFAULT_SPEC,
    createDefaultSpec: createDefaultSpec,
    normalizeColor: normalizeColor,
    normalizeZoomLevels: normalizeZoomLevels,
    validateSpec: validateSpec,
    generateCode: generateCode,
    build: build
  };
});
