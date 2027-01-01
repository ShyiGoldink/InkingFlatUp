#include <render/InkingMesh.h>

#include <algorithm>
#include <cmath>

namespace inking_detail {

namespace {

void AppendArc(std::vector<OutlinePoint>& out, float cx, float cy, float rx,
               float ry, float startAngle, float endAngle, int steps,
               bool includeEnd) {
    const float safeSteps = static_cast<float>(steps > 0 ? steps : 1);
    const int count = includeEnd ? steps + 1 : steps;
    for (int i = 0; i < count; ++i) {
        const float t = startAngle
                      + (endAngle - startAngle)
                            * (static_cast<float>(i) / safeSteps);
        out.push_back(OutlinePoint{cx + std::cos(t) * rx,
                                   cy + std::sin(t) * ry});
    }
}

void AppendBox(std::vector<OutlinePoint>& out, float cx, float cy, float halfW,
               float halfH) {
    out.push_back(OutlinePoint{cx - halfW, cy - halfH});
    out.push_back(OutlinePoint{cx + halfW, cy - halfH});
    out.push_back(OutlinePoint{cx + halfW, cy + halfH});
    out.push_back(OutlinePoint{cx - halfW, cy + halfH});
}

std::vector<int>& earClipScratch() {
    static std::vector<int> work;
    return work;
}

float CrossOf(const OutlinePoint& a, const OutlinePoint& b,
              const OutlinePoint& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool PointInTriangle(const OutlinePoint& p, const OutlinePoint& a,
                     const OutlinePoint& b, const OutlinePoint& c) {
    const float d1 = CrossOf(a, b, p);
    const float d2 = CrossOf(b, c, p);
    const float d3 = CrossOf(c, a, p);
    const bool hasNegative = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
    const bool hasPositive = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
    return !(hasNegative && hasPositive);
}

}  // namespace

int StepsForLength(float pixels, int minSteps, int maxSteps) {
    const int raw = static_cast<int>(std::ceil(pixels / 2.0f));
    return std::clamp(raw, minSteps, maxSteps);
}

bool SameShape(const InkingShapeSpec& a, const InkingShapeSpec& b) {
    if (a.kind != b.kind || a.radius != b.radius
        || a.thickness != b.thickness || a.cap != b.cap
        || a.sides != b.sides || a.rotation != b.rotation
        || a.chamfer != b.chamfer || a.points != b.points
        || a.innerRatio != b.innerRatio || a.exponent != b.exponent
        || a.startAngle != b.startAngle || a.sweepAngle != b.sweepAngle
        || a.pathPointCount != b.pathPointCount) {
        return false;
    }
    for (int i = 0; i < a.pathPointCount * 2; ++i) {
        if (a.pathPoints[i] != b.pathPoints[i]) {
            return false;
        }
    }
    return true;
}

int ContourSteps(const InkingShapeSpec& scaled, float w, float h) {
    const float shorter = w < h ? w : h;
    switch (scaled.kind) {
        case InkingShapeKind::RoundedRect: {
            const float r = std::clamp(scaled.radius, 0.0f, shorter * 0.5f);
            return StepsForLength(r * (kPi * 0.5f), kMinArcSteps, kMaxArcSteps);
        }
        case InkingShapeKind::Circle:
            return StepsForLength(kPi * shorter, kMinCircleSteps,
                                  kMaxCircleSteps);
        case InkingShapeKind::Ellipse:
            return StepsForLength(kPi * (w + h) * 0.5f, kMinCircleSteps,
                                  kMaxCircleSteps);
        case InkingShapeKind::Capsule: {
            const float r = shorter * 0.5f;
            return StepsForLength(kPi * r, kMinArcSteps, kMaxCircleSteps);
        }
        case InkingShapeKind::Line: {
            const float r = scaled.thickness * 0.5f;
            return StepsForLength(kPi * r, kMinArcSteps, kMaxCircleSteps);
        }
        case InkingShapeKind::Superellipse:
            return StepsForLength(w + h, kMinCircleSteps, kMaxCircleSteps);
        case InkingShapeKind::Polygon:
            return kMinCircleSteps;
        case InkingShapeKind::ChamferRect:
        case InkingShapeKind::Star:
        case InkingShapeKind::Arc:
        case InkingShapeKind::PolygonPath:
        case InkingShapeKind::Rect:
        default:
            return kMinCircleSteps;
    }
}

void AppendContour(std::vector<OutlinePoint>& out, const InkingShapeSpec& shape,
                   float w, float h, int steps, float offset) {
    const float shorter = w < h ? w : h;
    const float halfW = w * 0.5f;
    const float halfH = h * 0.5f;

    switch (shape.kind) {
        case InkingShapeKind::RoundedRect: {
            const float base = std::clamp(shape.radius, 0.0f, shorter * 0.5f);
            const float corner = std::max(base, -offset);
            const float r = std::max(0.0f, base + offset);

            AppendArc(out, corner, corner, r, r, kPi, 1.5f * kPi, steps, true);
            AppendArc(out, w - corner, corner, r, r, 1.5f * kPi, 2.0f * kPi,
                      steps, true);
            AppendArc(out, w - corner, h - corner, r, r, 0.0f, 0.5f * kPi,
                      steps, true);
            AppendArc(out, corner, h - corner, r, r, 0.5f * kPi, kPi, steps,
                      true);
            break;
        }

        case InkingShapeKind::Circle: {
            const float radius = std::max(0.0f, shorter * 0.5f + offset);
            AppendArc(out, halfW, halfH, radius, radius, 0.0f, 2.0f * kPi,
                      steps, false);
            break;
        }

        case InkingShapeKind::Ellipse: {
            AppendArc(out, halfW, halfH, std::max(0.0f, halfW + offset),
                      std::max(0.0f, halfH + offset), 0.0f, 2.0f * kPi, steps,
                      false);
            break;
        }

        case InkingShapeKind::Capsule: {
            const float base = shorter * 0.5f;
            const float r = std::max(0.0f, base + offset);
            if (w >= h) {
                AppendArc(out, w - base, halfH, r, r, 1.5f * kPi, 2.5f * kPi,
                          steps, true);
                AppendArc(out, base, halfH, r, r, 0.5f * kPi, 1.5f * kPi, steps,
                          true);
            } else {
                AppendArc(out, halfW, h - base, r, r, 0.0f, kPi, steps, true);
                AppendArc(out, halfW, base, r, r, kPi, 2.0f * kPi, steps, true);
            }
            break;
        }

        case InkingShapeKind::Line: {
            const float half = shape.thickness * 0.5f;
            if (shape.cap == InkingLineCap::Round) {
                const float r = std::max(0.0f, half + offset);
                AppendArc(out, w, halfH, r, r, 1.5f * kPi, 2.5f * kPi, steps,
                          true);
                AppendArc(out, 0.0f, halfH, r, r, 0.5f * kPi, 1.5f * kPi, steps,
                          true);
                break;
            }
            const float extra = shape.cap == InkingLineCap::Square ? half : 0.0f;
            AppendBox(out, halfW, halfH, halfW + extra + offset,
                      std::max(0.0f, half + offset));
            break;
        }

        case InkingShapeKind::Polygon: {
            const float base = shorter * 0.5f;
            const int sides = inking_detail::ShapePolygonSides(shape);
            const float apothemScale =
                std::cos(kPi / static_cast<float>(sides));
            const float r = std::max(0.0f, base + offset / apothemScale);

            const float angleStep = 2.0f * kPi / static_cast<float>(sides);
            const float start = shape.rotation * inking_detail::shapeDegToRad;
            for (int i = 0; i < sides; ++i) {
                const float angle = start + angleStep * static_cast<float>(i);
                out.push_back(OutlinePoint{halfW + std::cos(angle) * r,
                                           halfH + std::sin(angle) * r});
            }
            break;
        }

        case InkingShapeKind::ChamferRect: {
            const float halfWidth = w * 0.5f - offset;
            const float halfHeight = h * 0.5f - offset;
            const float chamfer = std::clamp(
                inking_detail::ShapeChamferAmount(shape.chamfer, w, h), 0.0f,
                std::max(0.0f, std::min(halfWidth, halfHeight)));

            out.push_back(OutlinePoint{halfW - halfWidth + chamfer,
                                       halfH - halfHeight});
            out.push_back(OutlinePoint{halfW + halfWidth - chamfer,
                                       halfH - halfHeight});
            out.push_back(OutlinePoint{halfW + halfWidth,
                                       halfH - halfHeight + chamfer});
            out.push_back(OutlinePoint{halfW + halfWidth,
                                       halfH + halfHeight - chamfer});
            out.push_back(OutlinePoint{halfW + halfWidth - chamfer,
                                       halfH + halfHeight});
            out.push_back(OutlinePoint{halfW - halfWidth + chamfer,
                                       halfH + halfHeight});
            out.push_back(OutlinePoint{halfW - halfWidth,
                                       halfH + halfHeight - chamfer});
            out.push_back(OutlinePoint{halfW - halfWidth,
                                       halfH - halfHeight + chamfer});
            break;
        }

        case InkingShapeKind::Star: {
            const int points = inking_detail::ShapeStarPoints(shape);
            const int count = points * 2;
            const float outer = std::max(0.0f, shorter * 0.5f + offset);
            const float inner = std::max(
                0.0f, shorter * 0.5f
                          * std::clamp(shape.innerRatio, 0.0f, 1.0f) + offset);
            const float step = 2.0f * kPi / static_cast<float>(count);
            const float start = shape.rotation * inking_detail::shapeDegToRad;
            for (int i = 0; i < count; ++i) {
                const float radius = (i % 2) == 0 ? outer : inner;
                const float angle = start + step * static_cast<float>(i);
                out.push_back(OutlinePoint{halfW + std::cos(angle) * radius,
                                           halfH + std::sin(angle) * radius});
            }
            break;
        }

        case InkingShapeKind::Superellipse: {
            const float a = std::max(0.0f, halfW + offset);
            const float b = std::max(0.0f, halfH + offset);
            const float n = inking_detail::ShapeSuperellipseExponent(shape);
            const float power = 2.0f / n;
            const float safeSteps = static_cast<float>(steps > 0 ? steps : 1);
            for (int i = 0; i < steps; ++i) {
                const float t =
                    2.0f * kPi * static_cast<float>(i) / safeSteps;
                const float ct = std::cos(t);
                const float st = std::sin(t);
                const float px = std::copysign(std::pow(std::fabs(ct), power), ct);
                const float py = std::copysign(std::pow(std::fabs(st), power), st);
                out.push_back(OutlinePoint{halfW + px * a, halfH + py * b});
            }
            break;
        }

        case InkingShapeKind::Ring:
        case InkingShapeKind::Arc:
            break;

        case InkingShapeKind::PolygonPath: {
            const int count = shape.pathPointCount;
            if (count < 3 || shape.pathPoints == nullptr) {
                break;
            }

            float twiceArea = 0.0f;
            for (int i = 0; i < count; ++i) {
                const int next = (i + 1) % count;
                twiceArea += shape.pathPoints[i * 2]
                                 * shape.pathPoints[next * 2 + 1]
                           - shape.pathPoints[next * 2]
                                 * shape.pathPoints[i * 2 + 1];
            }
            const float orientation = twiceArea >= 0.0f ? 1.0f : -1.0f;

            const auto edgeNormal = [&](int i) {
                const int j = (i + 1) % count;
                const float dx = shape.pathPoints[j * 2]
                               - shape.pathPoints[i * 2];
                const float dy = shape.pathPoints[j * 2 + 1]
                               - shape.pathPoints[i * 2 + 1];
                const float length = std::sqrt(dx * dx + dy * dy);
                if (length <= 0.0f) {
                    return ShapePoint{0.0f, 0.0f};
                }
                return ShapePoint{orientation * dy / length,
                                  orientation * (-dx) / length};
            };

            // 顶点沿角平分线偏移，尖角处限制 miter 长度。
            const float miterLimit = std::fabs(offset) * 2.0f;
            for (int i = 0; i < count; ++i) {
                const ShapePoint n1 = edgeNormal((i + count - 1) % count);
                const ShapePoint n2 = edgeNormal(i);
                const float bx = n1.x + n2.x;
                const float by = n1.y + n2.y;
                const float blend = std::sqrt(bx * bx + by * by);
                float moveX = 0.0f;
                float moveY = 0.0f;
                if (blend > 1e-4f) {
                    const float miter = std::clamp(2.0f * offset / blend,
                                                   -miterLimit, miterLimit);
                    moveX = bx / blend * miter;
                    moveY = by / blend * miter;
                }
                out.push_back(OutlinePoint{shape.pathPoints[i * 2] + moveX,
                                           shape.pathPoints[i * 2 + 1] + moveY});
            }
            break;
        }

        case InkingShapeKind::Rect:
        default: {
            AppendBox(out, halfW, halfH, halfW + offset, halfH + offset);
            break;
        }
    }
}

void AppendEarClipIndices(const std::vector<OutlinePoint>& ring,
                          std::vector<int>& indices, int base) {
    const int count = static_cast<int>(ring.size());
    if (count < 3) {
        return;
    }

    float twiceArea = 0.0f;
    for (int i = 0; i < count; ++i) {
        const int next = (i + 1) % count;
        twiceArea += ring[i].x * ring[next].y - ring[next].x * ring[i].y;
    }
    const bool positiveArea = twiceArea > 0.0f;

    std::vector<int>& work = earClipScratch();
    work.resize(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        work[static_cast<std::size_t>(i)] = i;
    }

    // 找不到耳朵时提前收手，避免退化多边形死循环。
    int guard = 0;
    while (work.size() > 2 && guard <= count * count) {
        const int size = static_cast<int>(work.size());
        bool clipped = false;
        for (int i = 0; i < size; ++i) {
            const int prev = work[static_cast<std::size_t>((i + size - 1) % size)];
            const int current = work[static_cast<std::size_t>(i)];
            const int next = work[static_cast<std::size_t>((i + 1) % size)];

            const float cross = CrossOf(ring[static_cast<std::size_t>(prev)],
                                        ring[static_cast<std::size_t>(current)],
                                        ring[static_cast<std::size_t>(next)]);
            const bool convex = positiveArea ? (cross > 0.0f) : (cross < 0.0f);
            if (!convex) {
                continue;
            }

            bool swallowsVertex = false;
            for (int j = 0; j < size; ++j) {
                const int index = work[static_cast<std::size_t>(j)];
                if (index == prev || index == current || index == next) {
                    continue;
                }
                if (PointInTriangle(ring[static_cast<std::size_t>(index)],
                                    ring[static_cast<std::size_t>(prev)],
                                    ring[static_cast<std::size_t>(current)],
                                    ring[static_cast<std::size_t>(next)])) {
                    swallowsVertex = true;
                    break;
                }
            }
            if (swallowsVertex) {
                continue;
            }

            indices.push_back(base + prev);
            indices.push_back(base + current);
            indices.push_back(base + next);
            work.erase(work.begin() + i);
            clipped = true;
            break;
        }
        ++guard;
        if (!clipped) {
            break;
        }
    }
}

}  // namespace inking_detail
