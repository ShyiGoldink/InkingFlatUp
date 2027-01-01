#include <render/InkingDraw.h>

#include <render/InkingBatch.h>
#include <render/InkingMesh.h>

#include <algorithm>
#include <cmath>

namespace inking_detail {

SDL_Renderer*& currentRendererSlot() {
    static SDL_Renderer* renderer = nullptr;
    return renderer;
}

InkingAffine& currentAncestorAffineSlot() {
    static InkingAffine affine;
    return affine;
}

namespace {

constexpr float kFeatherPixels = 1.0f;

void StoreAndAppend(VertexCacheSlot* slot, const InkingShapeSpec& scaled, int width,
                    int height, float mag, const InkingTransformSpec& transform,
                    const std::vector<SDL_Vertex>& vertices,
                    const std::vector<int>& indices, float pixelX,
                    float pixelY, std::uint32_t color) {
    if (slot != nullptr) {
        slot->vertices = vertices;
        slot->indices = indices;
        slot->shape = scaled;
        slot->width = width;
        slot->height = height;
        slot->magnification = mag;
        slot->transform = transform;
        slot->color = color;
        slot->valid = true;
    }
    AppendLocalGeometry(vertices.data(), vertices.size(), indices.data(),
                        indices.size(), pixelX, pixelY, /*reused=*/false);
}

std::vector<OutlinePoint>& outerContourScratch() {
    static std::vector<OutlinePoint> points;
    return points;
}

std::vector<OutlinePoint>& innerContourScratch() {
    static std::vector<OutlinePoint> points;
    return points;
}

std::vector<SDL_Vertex>& vertexScratch() {
    static std::vector<SDL_Vertex> vertices;
    return vertices;
}

std::vector<int>& indexScratch() {
    static std::vector<int> indices;
    return indices;
}

SDL_FColor VertexColor(std::uint32_t color, float alpha) {
    return SDL_FColor{static_cast<float>(InkingColorRed(color)) / 255.0f,
                      static_cast<float>(InkingColorGreen(color)) / 255.0f,
                      static_cast<float>(InkingColorBlue(color)) / 255.0f, alpha};
}

SDL_Vertex MakeVertex(float x, float y, const SDL_FColor& color) {
    SDL_Vertex vertex;
    vertex.position = SDL_FPoint{x, y};
    vertex.color = color;
    vertex.tex_coord = SDL_FPoint{0.0f, 0.0f};
    return vertex;
}

// 生成形状的本地设备像素顶点与索引，含边缘羽化与变换。
bool BuildShapeMesh(const InkingShapeSpec& scaled, float w, float h, float mag,
                    std::uint32_t color, const InkingTransformSpec& transform,
                    const InkingImageFitSpec* uv, std::vector<SDL_Vertex>& vertices,
                    std::vector<int>& indices) {
    const float shorter = w < h ? w : h;
    const float feather = std::min(kFeatherPixels, shorter * 0.25f);
    // 羽化带对称跨在边界上，保证像素对齐的直边不变成半透明。
    const float half = feather * 0.5f;

    InkingTransformSpec deviceTransform = transform;
    deviceTransform.translateX *= mag;
    deviceTransform.translateY *= mag;
    const float centerX = w * 0.5f;
    const float centerY = h * 0.5f;
    const auto transformPoint = [&](float x, float y) {
        return InkingApplyTransform(deviceTransform, x, y, centerX, centerY);
    };

    const auto makeVertex = [&](float rawX, float rawY, const SDL_FColor& c) {
        const InkingVec2 point = transformPoint(rawX, rawY);
        SDL_Vertex vertex = MakeVertex(point.x, point.y, c);
        if (uv != nullptr) {
            uv->UvAt(rawX, rawY, vertex.tex_coord.x, vertex.tex_coord.y);
        }
        return vertex;
    };

    vertices.clear();
    indices.clear();

    if (scaled.kind == InkingShapeKind::Ring) {
        const float outerRadius = shorter * 0.5f;
        const float thickness = std::min(scaled.thickness, outerRadius);
        if (thickness <= 0.0f || outerRadius <= 0.0f) {
            return false;
        }
        const float innerRadius = outerRadius - thickness;
        const float midRadius = outerRadius - thickness * 0.5f;
        const float solidAlpha =
            static_cast<float>(InkingColorAlpha(color)) / 255.0f;

        struct RingSample {
            float radius = 0.0f;
            float alpha = 0.0f;
        };
        RingSample rings[4];
        int ringCount = 0;
        rings[ringCount++] = RingSample{outerRadius + half, 0.0f};
        if (outerRadius - half >= innerRadius + half) {
            rings[ringCount++] = RingSample{outerRadius - half, solidAlpha};
            rings[ringCount++] = RingSample{innerRadius + half, solidAlpha};
        } else {
            const float peak = std::clamp(0.5f + thickness * 0.5f, 0.0f, 1.0f);
            rings[ringCount++] = RingSample{midRadius, peak * solidAlpha};
        }
        rings[ringCount++] = RingSample{
            std::max(0.0f, innerRadius - half),
            innerRadius <= 0.0f ? solidAlpha : 0.0f};

        const int ringSteps = StepsForLength(2.0f * kPi * outerRadius,
                                             kMinCircleSteps, kMaxCircleSteps);

        for (int ring = 0; ring < ringCount; ++ring) {
            const SDL_FColor ringColor = VertexColor(color, rings[ring].alpha);
            for (int i = 0; i < ringSteps; ++i) {
                const float angle = 2.0f * kPi * static_cast<float>(i)
                                  / static_cast<float>(ringSteps);
                vertices.push_back(makeVertex(
                    centerX + std::cos(angle) * rings[ring].radius,
                    centerY + std::sin(angle) * rings[ring].radius, ringColor));
            }
        }

        for (int ring = 0; ring + 1 < ringCount; ++ring) {
            for (int i = 0; i < ringSteps; ++i) {
                const int next = (i + 1) % ringSteps;
                const int outerA = ring * ringSteps + i;
                const int outerB = ring * ringSteps + next;
                const int innerA = (ring + 1) * ringSteps + i;
                const int innerB = (ring + 1) * ringSteps + next;
                indices.push_back(outerA);
                indices.push_back(outerB);
                indices.push_back(innerB);
                indices.push_back(outerA);
                indices.push_back(innerB);
                indices.push_back(innerA);
            }
        }
        return true;
    }

    if (scaled.kind == InkingShapeKind::Arc) {
        const float outerRadius = shorter * 0.5f;
        const float thickness = std::min(
            scaled.thickness > 0.0f ? scaled.thickness : 0.0f, outerRadius);
        const float sweep = inking_detail::ShapeArcSweepRadians(scaled);
        if (thickness <= 0.0f || outerRadius <= 0.0f || sweep <= 0.0f) {
            return false;
        }
        const float innerRadius = outerRadius - thickness;
        const float midRadius = outerRadius - thickness * 0.5f;
        const float direction = inking_detail::ShapeArcDirection(scaled);
        const float start = scaled.startAngle * inking_detail::shapeDegToRad;
        const float solidAlpha = static_cast<float>(InkingColorAlpha(color)) / 255.0f;

        struct ArcRing {
            float radius = 0.0f;
            float alpha = 0.0f;
        };
        ArcRing rings[4];
        int ringCount = 0;
        rings[ringCount++] = ArcRing{outerRadius + half, 0.0f};
        if (outerRadius - half >= innerRadius + half) {
            rings[ringCount++] = ArcRing{outerRadius - half, solidAlpha};
            rings[ringCount++] = ArcRing{innerRadius + half, solidAlpha};
        } else {
            const float peak = std::clamp(0.5f + thickness * 0.5f, 0.0f, 1.0f);
            rings[ringCount++] = ArcRing{midRadius, peak * solidAlpha};
        }
        rings[ringCount++] = ArcRing{std::max(0.0f, innerRadius - half),
                                     innerRadius <= 0.0f ? solidAlpha : 0.0f};

        float angularFeather = midRadius > 0.0f ? half / midRadius : 0.0f;
        angularFeather = std::min(angularFeather, sweep * 0.25f);

        const int arcSteps =
            StepsForLength(midRadius * sweep, kMinArcSteps, kMaxArcSteps);
        const int columnCount = arcSteps + 3;
        const float solidSweep = sweep - 2.0f * angularFeather;
        const float end = start + direction * sweep;
        const auto columnAngle = [&](int column) {
            if (column == 0) {
                return start - direction * angularFeather;
            }
            if (column == 1) {
                return start + direction * angularFeather;
            }
            if (column >= columnCount - 2) {
                return column == columnCount - 2
                           ? end - direction * angularFeather
                           : end + direction * angularFeather;
            }
            const float t = static_cast<float>(column - 1)
                          / static_cast<float>(arcSteps);
            return start + direction * (angularFeather + solidSweep * t);
        };
        const auto columnAlpha = [&](int column) {
            return (column == 0 || column == columnCount - 1) ? 0.0f : 1.0f;
        };

        for (int ring = 0; ring < ringCount; ++ring) {
            for (int column = 0; column < columnCount; ++column) {
                const float angle = columnAngle(column);
                const float alpha = rings[ring].alpha * columnAlpha(column);
                vertices.push_back(makeVertex(
                    centerX + std::cos(angle) * rings[ring].radius,
                    centerY + std::sin(angle) * rings[ring].radius,
                    VertexColor(color, alpha)));
            }
        }

        for (int ring = 0; ring + 1 < ringCount; ++ring) {
            for (int column = 0; column + 1 < columnCount; ++column) {
                const int a = ring * columnCount + column;
                const int b = a + 1;
                const int c = (ring + 1) * columnCount + column;
                const int d = c + 1;
                indices.push_back(a);
                indices.push_back(b);
                indices.push_back(d);
                indices.push_back(a);
                indices.push_back(d);
                indices.push_back(c);
            }
        }
        return true;
    }

    const int steps = ContourSteps(scaled, w, h);

    std::vector<OutlinePoint>& outer = outerContourScratch();
    outer.clear();
    AppendContour(outer, scaled, w, h, steps, half);

    std::vector<OutlinePoint>& inner = innerContourScratch();
    inner.clear();
    AppendContour(inner, scaled, w, h, steps, -half);

    const std::size_t count = outer.size();
    if (count < 3 || inner.size() != count) {
        return false;
    }

    const bool earClipInside = (scaled.kind == InkingShapeKind::PolygonPath);
    const SDL_FColor edgeColor = VertexColor(color, 0.0f);
    const SDL_FColor solidColor = VertexColor(
        color, static_cast<float>(InkingColorAlpha(color)) / 255.0f);

    vertices.reserve(2 * count + 1);
    indices.reserve(9 * count);

    for (std::size_t i = 0; i < count; ++i) {
        vertices.push_back(makeVertex(outer[i].x, outer[i].y, edgeColor));
    }
    for (std::size_t i = 0; i < count; ++i) {
        vertices.push_back(makeVertex(inner[i].x, inner[i].y, solidColor));
    }
    if (!earClipInside) {
        vertices.push_back(makeVertex(centerX, centerY, solidColor));
    }

    const int centerIndex = static_cast<int>(2 * count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t next = (i + 1) % count;
        const int outerA = static_cast<int>(i);
        const int outerB = static_cast<int>(next);
        const int innerA = static_cast<int>(count + i);
        const int innerB = static_cast<int>(count + next);

        indices.push_back(outerA);
        indices.push_back(outerB);
        indices.push_back(innerB);
        indices.push_back(outerA);
        indices.push_back(innerB);
        indices.push_back(innerA);

        if (earClipInside) {
            continue;
        }

        indices.push_back(centerIndex);
        indices.push_back(innerA);
        indices.push_back(innerB);
    }

    if (earClipInside) {
        AppendEarClipIndices(inner, indices, static_cast<int>(count));
    }
    return true;
}

}  // namespace

void fillShape(SDL_Renderer* renderer, const InkingShapeSpec& shape, int width,
               int height, float magnification, float pixelX, float pixelY,
               const InkingTransformSpec& transform, std::uint32_t color) {
    if (renderer == nullptr || width <= 0 || height <= 0) {
        return;
    }

    const float mag = magnification > 0.0f ? magnification : 1.0f;
    const float w = static_cast<float>(width) * mag;
    const float h = static_cast<float>(height) * mag;
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }

    InkingShapeSpec scaled = shape;
    scaled.radius = shape.radius * mag;
    scaled.thickness = shape.thickness * mag;

    if ((scaled.kind == InkingShapeKind::Ring || scaled.kind == InkingShapeKind::Line)
        && scaled.thickness <= 0.0f) {
        return;
    }

    auto matches = [&](const VertexCacheSlot& slot) {
        return slot.valid && slot.width == width && slot.height == height
            && slot.magnification == mag && SameShape(slot.shape, scaled)
            && InkingSameTransform(slot.transform, transform)
            && slot.color == color;
    };
    VertexCacheSlot* slot = CurrentNode();
    if (slot != nullptr && matches(*slot)) {
        AppendLocalGeometry(slot->vertices.data(), slot->vertices.size(),
                            slot->indices.data(), slot->indices.size(), pixelX,
                            pixelY, /*reused=*/true);
        return;
    }

    std::vector<SDL_Vertex>& vertices = vertexScratch();
    std::vector<int>& indices = indexScratch();
    if (!BuildShapeMesh(scaled, w, h, mag, color, transform, nullptr, vertices,
                        indices)) {
        return;
    }
    StoreAndAppend(slot, scaled, width, height, mag, transform, vertices,
                   indices, pixelX, pixelY, color);
}

void strokeShape(SDL_Renderer* renderer, const InkingShapeSpec& shape, int width,
                 int height, float magnification, float pixelX, float pixelY,
                 const InkingTransformSpec& transform, float strokeWidth,
                 std::uint32_t color) {
    if (renderer == nullptr || width <= 0 || height <= 0 || strokeWidth <= 0.0f) {
        return;
    }

    const float mag = magnification > 0.0f ? magnification : 1.0f;
    const float w = static_cast<float>(width) * mag;
    const float h = static_cast<float>(height) * mag;
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }

    if (shape.kind == InkingShapeKind::Ring || shape.kind == InkingShapeKind::Arc) {
        return;
    }

    InkingShapeSpec scaled = shape;
    scaled.radius = shape.radius * mag;
    scaled.thickness = shape.thickness * mag;
    if (scaled.kind == InkingShapeKind::Line && scaled.thickness <= 0.0f) {
        return;
    }

    const float stroke = strokeWidth * mag;
    const float shorter = w < h ? w : h;
    const float half = std::min(kFeatherPixels, shorter * 0.25f) * 0.5f;
    const float solidAlpha = static_cast<float>(InkingColorAlpha(color)) / 255.0f;
    const float outerOffset = stroke * 0.5f;

    struct StrokeRing {
        float offset = 0.0f;
        float alpha = 0.0f;
    };
    StrokeRing rings[4];
    int ringCount = 0;
    rings[ringCount++] = StrokeRing{outerOffset + half, 0.0f};
    if (stroke >= 2.0f * half) {
        rings[ringCount++] = StrokeRing{outerOffset - half, solidAlpha};
        rings[ringCount++] = StrokeRing{-outerOffset + half, solidAlpha};
    } else {
        const float peak = std::clamp(0.5f + stroke * 0.5f, 0.0f, 1.0f);
        rings[ringCount++] = StrokeRing{0.0f, peak * solidAlpha};
    }
    rings[ringCount++] = StrokeRing{-outerOffset - half, 0.0f};

    InkingTransformSpec deviceTransform = transform;
    deviceTransform.translateX *= mag;
    deviceTransform.translateY *= mag;
    const float centerX = w * 0.5f;
    const float centerY = h * 0.5f;
    const auto transformPoint = [&](float x, float y) {
        return InkingApplyTransform(deviceTransform, x, y, centerX, centerY);
    };

    const int steps = ContourSteps(scaled, w, h);
    std::vector<OutlinePoint>& contour = outerContourScratch();
    std::vector<SDL_Vertex>& vertices = vertexScratch();
    std::vector<int>& indices = indexScratch();
    vertices.clear();
    indices.clear();

    int pointCount = 0;
    for (int ring = 0; ring < ringCount; ++ring) {
        contour.clear();
        AppendContour(contour, scaled, w, h, steps, rings[ring].offset);
        if (contour.empty()) {
            return;
        }
        if (ring == 0) {
            pointCount = static_cast<int>(contour.size());
            if (pointCount < 3) {
                return;
            }
        } else if (static_cast<int>(contour.size()) != pointCount) {
            return;
        }
        const SDL_FColor ringColor = VertexColor(color, rings[ring].alpha);
        for (const OutlinePoint& point : contour) {
            const InkingVec2 placed = transformPoint(point.x, point.y);
            vertices.push_back(MakeVertex(placed.x, placed.y, ringColor));
        }
    }

    for (int ring = 0; ring + 1 < ringCount; ++ring) {
        for (int i = 0; i < pointCount; ++i) {
            const int next = (i + 1) % pointCount;
            const int a = ring * pointCount + i;
            const int b = ring * pointCount + next;
            const int c = (ring + 1) * pointCount + i;
            const int d = (ring + 1) * pointCount + next;
            indices.push_back(a);
            indices.push_back(b);
            indices.push_back(d);
            indices.push_back(a);
            indices.push_back(d);
            indices.push_back(c);
        }
    }

    AppendLocalGeometry(vertices.data(), vertices.size(), indices.data(),
                        indices.size(), pixelX, pixelY, /*reused=*/false);
}

void fillShapeTextured(SDL_Renderer* renderer, const InkingShapeSpec& shape, int width,
                       int height, float magnification, float pixelX,
                       float pixelY, const InkingTransformSpec& transform,
                       SDL_Texture* texture, const InkingImageFitSpec& fit,
                       std::uint32_t tintColor, bool edgeFeather) {
    if (renderer == nullptr || texture == nullptr || width <= 0 || height <= 0
        || !fit.Valid()) {
        return;
    }

    const float mag = magnification > 0.0f ? magnification : 1.0f;
    const float w = static_cast<float>(width) * mag;
    const float h = static_cast<float>(height) * mag;
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }

    InkingShapeSpec scaled = shape;
    scaled.radius = shape.radius * mag;
    scaled.thickness = shape.thickness * mag;
    if ((scaled.kind == InkingShapeKind::Ring || scaled.kind == InkingShapeKind::Line)
        && scaled.thickness <= 0.0f) {
        return;
    }

    const bool rectFastPath = scaled.kind == InkingShapeKind::Rect
        && fit.fit == InkingImageFit::Fill && !ImageBatchingEnabled();
    if (rectFastPath) {
        SDL_FRect destination{pixelX, pixelY, w, h};
        SDL_FRect source{};
        const SDL_FRect* sourceRect = nullptr;
        if (fit.HasSourceRect()) {
            const InkingShapeBounds& raw = fit.srcRect;
            source = SDL_FRect{raw.x, raw.y, raw.width, raw.height};
            sourceRect = &source;
        }
        SDL_SetTextureColorMod(texture, InkingColorRed(tintColor),
                               InkingColorGreen(tintColor),
                               InkingColorBlue(tintColor));
        SDL_SetTextureAlphaMod(texture, InkingColorAlpha(tintColor));
        NoteImmediateDraw();
        SDL_RenderTexture(renderer, texture, sourceRect, &destination);
        return;
    }

    if (!edgeFeather && scaled.kind == InkingShapeKind::Rect
        && fit.fit == InkingImageFit::Fill) {
        InkingTransformSpec deviceTransform = transform;
        deviceTransform.translateX *= mag;
        deviceTransform.translateY *= mag;
        const float centerX = w * 0.5f;
        const float centerY = h * 0.5f;
        const float solidAlpha =
            static_cast<float>(InkingColorAlpha(tintColor)) / 255.0f;
        SDL_Vertex verts[4];
        const float xs[4] = {0.0f, w, 0.0f, w};
        const float ys[4] = {0.0f, 0.0f, h, h};
        for (int i = 0; i < 4; ++i) {
            const InkingVec2 point = InkingApplyTransform(
                deviceTransform, xs[i], ys[i], centerX, centerY);
            verts[i].position = SDL_FPoint{point.x, point.y};
            verts[i].color = VertexColor(tintColor, solidAlpha);
            fit.UvAt(xs[i], ys[i], verts[i].tex_coord.x, verts[i].tex_coord.y);
        }
        const int indices[6] = {0, 1, 2, 0, 2, 3};
        AppendTexturedGeometry(texture, verts, 4, indices, 6, pixelX, pixelY);
        return;
    }

    std::vector<SDL_Vertex>& vertices = vertexScratch();
    std::vector<int>& indices = indexScratch();
    if (!BuildShapeMesh(scaled, w, h, mag, tintColor, transform, &fit, vertices,
                        indices)) {
        return;
    }

    const bool clipToImageArea = (fit.fit == InkingImageFit::Contain);
    if (!clipToImageArea) {
        AppendTexturedGeometry(texture, vertices.data(), vertices.size(),
                               indices.data(), indices.size(), pixelX, pixelY);
        return;
    }

    // contain 留白用形状 ∩ 图区域的裁剪实现，必须绕开批次直接提交。
    NoteImmediateDraw();
    ApplyAncestorAffineToVertices(vertices.data(), vertices.size(), pixelX,
                                  pixelY);
    const InkingShapeBounds area = fit.DrawnRect();
    SDL_Vertex corners[4];
    const float xs[4] = {area.x, area.x + area.width, area.x, area.x + area.width};
    const float ys[4] = {area.y, area.y, area.y + area.height, area.y + area.height};
    for (int i = 0; i < 4; ++i) {
        corners[i] = MakeVertex(xs[i], ys[i], SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
    }
    ApplyAncestorAffineToVertices(corners, 4, pixelX, pixelY);
    float minX = corners[0].position.x;
    float minY = corners[0].position.y;
    float maxX = minX;
    float maxY = minY;
    for (int i = 1; i < 4; ++i) {
        minX = std::min(minX, corners[i].position.x);
        minY = std::min(minY, corners[i].position.y);
        maxX = std::max(maxX, corners[i].position.x);
        maxY = std::max(maxY, corners[i].position.y);
    }
    SetClipRect(renderer, InkingShapeBounds{minX, minY, maxX - minX, maxY - minY});

    SDL_SetTextureColorMod(texture, 255, 255, 255);
    SDL_SetTextureAlphaMod(texture, 255);
    SDL_RenderGeometry(renderer, texture, vertices.data(),
                       static_cast<int>(vertices.size()), indices.data(),
                       static_cast<int>(indices.size()));

    ClearClipRect(renderer);
}

void drawTextureTransformed(SDL_Renderer* renderer, SDL_Texture* texture,
                            float offsetX, float offsetY, float drawWidth,
                            float drawHeight, int width, int height,
                            float magnification, float pixelX, float pixelY,
                            const InkingTransformSpec& transform,
                            const SDL_FRect* source) {
    if (renderer == nullptr || texture == nullptr) {
        return;
    }
    const float mag = magnification > 0.0f ? magnification : 1.0f;
    const float deviceW = static_cast<float>(width) * mag;
    const float deviceH = static_cast<float>(height) * mag;
    const float centerX = pixelX + deviceW * 0.5f;
    const float centerY = pixelY + deviceH * 0.5f;
    const float translateX = transform.translateX * mag;
    const float translateY = transform.translateY * mag;
    const float scale = transform.scale;

    const float localLeft = offsetX * mag - deviceW * 0.5f;
    const float localTop = offsetY * mag - deviceH * 0.5f;

    SDL_FRect destination;
    destination.w = drawWidth * scale;
    destination.h = drawHeight * scale;
    destination.x = centerX + localLeft * scale + translateX;
    destination.y = centerY + localTop * scale + translateY;

    // 祖先子树变换：相似仿射作用在已摆好的矩形上，尺寸乘缩放、角度加旋转、中心过仿射
    float angle = transform.rotate;
    float pivotX = -localLeft * scale;
    float pivotY = -localTop * scale;
    const InkingAffine ancestor = currentAncestorAffine();
    if (!ancestor.IsIdentity()) {
        const float factor =
            std::sqrt(ancestor.a * ancestor.a + ancestor.b * ancestor.b);
        const InkingVec2 moved = InkingApplyAffine(
            ancestor, destination.x + destination.w * 0.5f,
            destination.y + destination.h * 0.5f);
        destination.w *= factor;
        destination.h *= factor;
        destination.x = moved.x - destination.w * 0.5f;
        destination.y = moved.y - destination.h * 0.5f;
        angle += std::atan2(ancestor.b, ancestor.a) / kTransformDegToRad;
        pivotX *= factor;
        pivotY *= factor;
    }

    const SDL_FPoint pivot{pivotX, pivotY};
    SDL_RenderTextureRotated(renderer, texture, source, &destination, angle,
                             &pivot, SDL_FLIP_NONE);
}

}  // namespace inking_detail
