#pragma once

/*
形状内容的核心
为简单多边形提供索引，为形状提供轮廓点
*/

#include <dataStruct/InkingShapeSpec.h>

#include <vector>

namespace inking_detail {

//轮廓上的一个点，设备像素、相对组件左上角。
struct OutlinePoint {
    float x = 0.0f;
    float y = 0.0f;
};

//π，为轮廓采样、环形网格、圆弧提供基础
inline constexpr float kPi = 3.14159265358979323846f;

//整圈的采样段数的下限
inline constexpr int kMinCircleSteps = 24;
//整圈的采样段数的上限
inline constexpr int kMaxCircleSteps = 512;
//圆角矩形每段 1/4 弧的采样段数下限
inline constexpr int kMinArcSteps = 4;
//圆角矩形每段 1/4 弧的采样段数上限
inline constexpr int kMaxArcSteps = 64;

//基于每段2设备像素采样，并夹取到上下限内
int StepsForLength(float pixels, int minSteps, int maxSteps);
//按形状的弧长估计段数作为轮廓采样密度
int ContourSteps(const InkingShapeSpec& scaled, float width, float height);
/*
基于(0,0)到(w,h)的矩形，生成一个形状的轮廓。
offset沿着法向偏移，正为向外生长，负则是向内收缩，单位为设备像素。
*/
void AppendContour(std::vector<OutlinePoint>& out, const InkingShapeSpec& shape,
                   float width, float height, int steps, float offset);
//返回两个形状定义是不是同一个
bool SameShape(const InkingShapeSpec& a, const InkingShapeSpec& b);
//将一个简单多边形三角化成三角面片
void AppendEarClipIndices(const std::vector<OutlinePoint>& ring,
                          std::vector<int>& indices, int base);

}  // namespace inking_detail
