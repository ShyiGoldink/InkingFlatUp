(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }
  root.InkingAtlasParser = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  // TexturePacker 图集 JSON 解析（JSON Hash / JSON Array 都接受）。
  // 这里只做"能否安全导入"的纯数据判定：Rotate / Trim 帧直接拒绝，
  // frame 坐标必须是非负整数且落在图集尺寸内；不读图片、不碰 DOM。

  function isPlainObject(value) {
    return value !== null && typeof value === 'object' && !Array.isArray(value);
  }

  function isInt(value) {
    return typeof value === 'number' && Number.isInteger(value);
  }

  // TexturePacker 的开关字段：正常是布尔；字符串/数字也按"开着"处理（宁可报错也别画歪）
  function isFlagOn(value) {
    return value === true || value === 'true' || value === 1 || value === '1';
  }

  function quoteNames(names) {
    var shown = names.slice(0, 3).map(function (name) {
      return '「' + name + '」';
    }).join('、');
    if (names.length > 3) {
      shown += ' 等';
    }
    return shown;
  }

  function positiveSize(value) {
    return isInt(value) && value > 0 ? value : null;
  }

  // 从图片字节里探测尺寸：支持 PNG / GIF，其它格式返回 null（交由调用方用 meta.size 或图片加载结果补齐）
  function probeImageSize(bytes) {
    if (!bytes || typeof bytes.length !== 'number' || bytes.length < 10) {
      return null;
    }
    var isPng = bytes.length >= 24 &&
      bytes[0] === 0x89 && bytes[1] === 0x50 && bytes[2] === 0x4e && bytes[3] === 0x47 &&
      bytes[4] === 0x0d && bytes[5] === 0x0a && bytes[6] === 0x1a && bytes[7] === 0x0a &&
      bytes[12] === 0x49 && bytes[13] === 0x48 && bytes[14] === 0x44 && bytes[15] === 0x52;
    if (isPng) {
      var pngW = ((bytes[16] << 24) | (bytes[17] << 16) | (bytes[18] << 8) | bytes[19]) >>> 0;
      var pngH = ((bytes[20] << 24) | (bytes[21] << 16) | (bytes[22] << 8) | bytes[23]) >>> 0;
      return pngW > 0 && pngH > 0 ? { width: pngW, height: pngH } : null;
    }
    if (bytes[0] === 0x47 && bytes[1] === 0x49 && bytes[2] === 0x46) {
      var gifW = bytes[6] | (bytes[7] << 8);
      var gifH = bytes[8] | (bytes[9] << 8);
      return gifW > 0 && gifH > 0 ? { width: gifW, height: gifH } : null;
    }
    return null;
  }

  function parseTexturePacker(source, options) {
    options = options || {};
    var errors = [];
    var doc;
    if (typeof source === 'string') {
      try {
        doc = JSON.parse(source);
      } catch (err) {
        return {
          ok: false,
          errors: [{ path: 'JSON', message: '不是合法 JSON：' + (err && err.message ? err.message : String(err)) }],
          atlas: null
        };
      }
    } else {
      doc = source;
    }
    if (!isPlainObject(doc)) {
      return { ok: false, errors: [{ path: 'JSON', message: '顶层必须是 JSON 对象' }], atlas: null };
    }

    var meta = isPlainObject(doc.meta) ? doc.meta : {};
    var imageName = typeof meta.image === 'string' ? meta.image.trim() : '';
    var metaW = isPlainObject(meta.size) ? positiveSize(meta.size.w) : null;
    var metaH = isPlainObject(meta.size) ? positiveSize(meta.size.h) : null;
    var imageW = positiveSize(options.imageWidth);
    var imageH = positiveSize(options.imageHeight);

    if (imageW !== null && imageH !== null && metaW !== null && metaH !== null &&
        (imageW !== metaW || imageH !== metaH)) {
      errors.push({
        path: 'meta.size',
        code: 'size-mismatch',
        message: '图集 JSON 的 meta.size（' + metaW + '×' + metaH + '）与所选图片尺寸（' +
          imageW + '×' + imageH + '）不一致，可能选错了图片或 JSON'
      });
    }
    var boundW = imageW !== null && imageH !== null ? imageW : metaW;
    var boundH = imageW !== null && imageH !== null ? imageH : metaH;

    var rawFrames = [];
    if (Array.isArray(doc.frames)) {
      doc.frames.forEach(function (item, index) {
        var name = isPlainObject(item) && typeof item.filename === 'string' ? item.filename : '';
        rawFrames.push({ name: name, item: item, path: 'frames[' + index + ']' });
      });
    } else if (isPlainObject(doc.frames)) {
      Object.keys(doc.frames).forEach(function (key) {
        rawFrames.push({ name: key, item: doc.frames[key], path: 'frames["' + key + '"]' });
      });
    } else {
      errors.push({
        path: 'frames',
        message: '缺少 frames（需要 TexturePacker 导出的 JSON Hash 或 JSON Array）'
      });
    }

    var frames = [];
    var rotated = [];
    var trimmed = [];
    var seenNames = new Set();
    var maxX = 0;
    var maxY = 0;

    rawFrames.forEach(function (raw) {
      var name = raw.name;
      if (typeof name !== 'string' || name.trim() === '') {
        errors.push({ path: raw.path, message: '帧缺少非空的 filename/名称' });
        return;
      }
      if (seenNames.has(name)) {
        errors.push({ path: raw.path, message: '帧名称重复：「' + name + '」' });
        return;
      }
      seenNames.add(name);
      var item = raw.item;
      if (!isPlainObject(item)) {
        errors.push({ path: raw.path, message: '帧数据必须是对象' });
        return;
      }
      if (isFlagOn(item.rotated)) {
        rotated.push(name);
      }
      if (isFlagOn(item.trimmed)) {
        trimmed.push(name);
      }
      var rect = item.frame;
      if (!isPlainObject(rect)) {
        errors.push({ path: raw.path + '.frame', message: '缺少 frame（需要 {x, y, w, h}）' });
        return;
      }
      if (!isInt(rect.x) || !isInt(rect.y) || rect.x < 0 || rect.y < 0) {
        errors.push({ path: raw.path + '.frame', message: 'frame 的 x/y 必须是非负整数' });
        return;
      }
      if (!isInt(rect.w) || !isInt(rect.h) || rect.w <= 0 || rect.h <= 0) {
        errors.push({ path: raw.path + '.frame', message: 'frame 的 w/h 必须是正整数' });
        return;
      }
      if (boundW !== null && boundH !== null &&
          (rect.x + rect.w > boundW || rect.y + rect.h > boundH)) {
        errors.push({
          path: raw.path + '.frame',
          message: '矩形 (' + rect.x + ', ' + rect.y + ') ' + rect.w + '×' + rect.h +
            ' 超出图集尺寸 ' + boundW + '×' + boundH
        });
        return;
      }
      if (rect.x + rect.w > maxX) {
        maxX = rect.x + rect.w;
      }
      if (rect.y + rect.h > maxY) {
        maxY = rect.y + rect.h;
      }
      frames.push({ name: name, x: rect.x, y: rect.y, w: rect.w, h: rect.h });
    });

    if (rotated.length > 0) {
      errors.push({
        path: 'frames',
        code: 'rotated',
        message: '已拒绝导入：TexturePacker 的 Rotate（旋转）开着，' + rotated.length +
          ' 个帧带 "rotated": true（' + quoteNames(rotated) +
          '）。请在 TexturePacker 导出设置里关闭 Rotate（旋转）后重新导出；当前 UV 与位置不支持旋转帧'
      });
    }
    if (trimmed.length > 0) {
      errors.push({
        path: 'frames',
        code: 'trimmed',
        message: '已拒绝导入：TexturePacker 的 Trim（裁剪透明边）开着，' + trimmed.length +
          ' 个帧带 "trimmed": true（' + quoteNames(trimmed) +
          '）。请在 TexturePacker 导出设置里关闭 Trim（裁剪透明边）后重新导出；当前 UV 与位置不支持裁剪帧'
      });
    }
    if (rawFrames.length === 0) {
      errors.push({ path: 'frames', message: 'frames 为空：没有任何可导入的帧' });
    }

    if (errors.length > 0) {
      return { ok: false, errors: errors, atlas: null };
    }

    return {
      ok: true,
      errors: [],
      atlas: {
        imageName: imageName,
        width: boundW !== null && boundH !== null ? boundW : maxX,
        height: boundW !== null && boundH !== null ? boundH : maxY,
        frames: frames
      }
    };
  }

  return {
    isFlagOn: isFlagOn,
    probeImageSize: probeImageSize,
    parseTexturePacker: parseTexturePacker
  };
});
