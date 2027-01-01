#pragma once

//协助子树完成变换的相似仿射

#include <dataStruct/InkingTransform.h>

#include <cmath>

//相似仿射的内容
struct InkingAffine {
    float a = 1.0f;
    float b = 0.0f;
    float tx = 0.0f;
    float ty = 0.0f;

    constexpr bool IsIdentity() const noexcept {
        return a == 1.0f && b == 0.0f && tx == 0.0f && ty == 0.0f;
    }
};

//返回两个仿射是否是同一种仿射
inline bool InkingSameAffine(const InkingAffine& x, const InkingAffine& y) noexcept {
    return x.a == y.a && x.b == y.b && x.tx == y.tx && x.ty == y.ty;
}
//把一个点过一遍仿射。
inline InkingVec2 InkingApplyAffine(const InkingAffine& m, float x, float y) noexcept {
    return InkingVec2{m.a * x - m.b * y + m.tx, m.a * y + m.b * x + m.ty};
}
//复合两段仿射，先inner后outer
inline InkingAffine InkingComposeAffine(const InkingAffine& outer, const InkingAffine& inner) noexcept {
    InkingAffine out;
    out.a = outer.a * inner.a - outer.b * inner.b;
    out.b = outer.a * inner.b + outer.b * inner.a;
    out.tx = outer.a * inner.tx - outer.b * inner.ty + outer.tx;
    out.ty = outer.a * inner.ty + outer.b * inner.tx + outer.ty;
    return out;
}
//将绕点(cx,cy)旋转写成一个仿射
inline InkingAffine InkingAffineFromTransform(const InkingTransformSpec& transform, float cx,
                                  float cy) noexcept {
    const float radians = transform.rotate * inking_detail::kTransformDegToRad;
    const float cosA = std::cos(radians);
    const float sinA = std::sin(radians);
    const float scale = transform.scale;

    InkingAffine m;
    m.a = scale * cosA;
    m.b = scale * sinA;
    // 把"绕中心"折进平移项：T(cx,cy) ∘ R·S ∘ T(-cx,-cy) 再叠上 translate。
    m.tx = cx + transform.translateX - (m.a * cx - m.b * cy);
    m.ty = cy + transform.translateY - (m.a * cy + m.b * cx);
    return m;
}
//仿射的逆变换
inline InkingAffine InkingInvertAffine(const InkingAffine& m) noexcept {
    const float det = m.a * m.a + m.b * m.b;
    if (det <= 0.0f) {
        return InkingAffine{};
    }
    InkingAffine out;
    out.a = m.a / det;
    out.b = -m.b / det;
    out.tx = -(out.a * m.tx - out.b * m.ty);
    out.ty = -(out.a * m.ty + out.b * m.tx);
    return out;
}

