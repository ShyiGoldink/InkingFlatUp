/*
 * Golden / ProtoWeb · app/asset-model.js
 * 职责：资源库视图的纯数据模型：UI assetState ↔ 文档视图（assets 数组）转换、默认资源视图、错误路径映射、序列化。
 * 边界：不碰 DOM；不读写文件；不持有全局状态；依赖 core 的 Project / AssetGen 与 util。
 */
(function (root) {
  'use strict';

  var Project = root.CXXCSSProject;
  var Util = root.GoldenUtil;

  function makeDefaultAssetView() {
    return { assets: Project.createDefaultAssets() };
  }

  function buildAssetStateFromView(view) {
    var list = view && Array.isArray(view.assets) ? view.assets : [];
    return {
      assets: list.map(function (entry) {
        return {
          key: Util.uid('as'),
          assetId: entry.assetId,
          name: entry.name,
          remarks: entry.remarks,
          atlasAssetId: typeof entry.atlasAssetId === 'number' ? entry.atlasAssetId : 0,
          atlasX: typeof entry.atlasX === 'number' ? entry.atlasX : 0,
          atlasY: typeof entry.atlasY === 'number' ? entry.atlasY : 0,
          atlasW: typeof entry.atlasW === 'number' ? entry.atlasW : 0,
          atlasH: typeof entry.atlasH === 'number' ? entry.atlasH : 0
        };
      })
    };
  }

  function makeDefaultAssetState() {
    return buildAssetStateFromView(makeDefaultAssetView());
  }

  function buildAssetView(assetState) {
    var assets = assetState && Array.isArray(assetState.assets) ? assetState.assets : [];
    return {
      assets: assets.map(function (entry) {
        return {
          assetId: entry.assetId,
          name: entry.name,
          remarks: entry.remarks,
          atlasAssetId: typeof entry.atlasAssetId === 'number' ? entry.atlasAssetId : 0,
          atlasX: typeof entry.atlasX === 'number' ? entry.atlasX : 0,
          atlasY: typeof entry.atlasY === 'number' ? entry.atlasY : 0,
          atlasW: typeof entry.atlasW === 'number' ? entry.atlasW : 0,
          atlasH: typeof entry.atlasH === 'number' ? entry.atlasH : 0
        };
      })
    };
  }

  function serializeAssetLibraryDocument(assetState, comment) {
    return Project.stringifyDocument(Project.assetLibraryViewToDocument(buildAssetView(assetState), comment));
  }

  function mapAssetErrorPath(assetState, path) {
    var match = /^assets\[(\d+)\]/.exec(path);
    if (match) {
      var entry = assetState && assetState.assets[parseInt(match[1], 10)];
      return entry ? 'asset:' + entry.key : null;
    }
    if (path === 'assets') {
      return 'assets';
    }
    return null;
  }

  function getAssetEntryByKey(assetState, key) {
    if (!assetState) {
      return null;
    }
    for (var i = 0; i < assetState.assets.length; i++) {
      if (assetState.assets[i].key === key) {
        return assetState.assets[i];
      }
    }
    return null;
  }

  function getAssetEntryById(assetState, assetId) {
    if (!assetState) {
      return null;
    }
    for (var i = 0; i < assetState.assets.length; i++) {
      if (assetState.assets[i].assetId === assetId) {
        return assetState.assets[i];
      }
    }
    return null;
  }

  // 某图集页下的全部子图条目（按 assets 数组顺序）
  function getAtlasChildren(assetState, atlasAssetId) {
    if (!assetState || !atlasAssetId) {
      return [];
    }
    return assetState.assets.filter(function (entry) {
      return entry.atlasAssetId === atlasAssetId;
    });
  }

  root.GoldenAssetModel = {
    makeDefaultAssetView: makeDefaultAssetView,
    buildAssetStateFromView: buildAssetStateFromView,
    makeDefaultAssetState: makeDefaultAssetState,
    buildAssetView: buildAssetView,
    serializeAssetLibraryDocument: serializeAssetLibraryDocument,
    mapAssetErrorPath: mapAssetErrorPath,
    getAssetEntryByKey: getAssetEntryByKey,
    getAssetEntryById: getAssetEntryById,
    getAtlasChildren: getAtlasChildren
  };
})(window);
