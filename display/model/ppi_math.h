#pragma once
// ---------------------------------------------------------------------------
// PPI 几何工具：极坐标 -> 屏幕坐标、角度归一化
// 约定与协议一致：方位角 0° 在正北、顺时针为正；屏幕 y 轴向下，故北向分量取负。
// 全部是纯函数，不依赖 Widgets，可直接单测（TC-UI-001 的依据）。
// ---------------------------------------------------------------------------
#include <QPointF>

#include <cmath>

namespace radar::display {

constexpr double kPi = 3.14159265358979323846;

inline double deg2rad(double deg) { return deg * kPi / 180.0; }

// 归一化到 [0, 360)
inline double wrap360(double deg) {
    double d = std::fmod(deg, 360.0);
    if (d < 0.0) d += 360.0;
    return d;
}

// 距离 + 方位 -> 屏幕点；超出量程按圆盘边缘裁剪，绝不让点跑到圆外
inline QPointF polarToScreen(double rangeM, double azDeg,
                             const QPointF& center, double radiusPx, double maxRangeM) {
    if (maxRangeM <= 0.0) return center;
    double r = radiusPx * (rangeM / maxRangeM);
    if (r < 0.0) r = 0.0;
    if (r > radiusPx) r = radiusPx;
    const double a = deg2rad(azDeg);
    return QPointF(center.x() + r * std::sin(a), center.y() - r * std::cos(a));
}

// 纯方位 -> 圆盘边缘上的点，画刻度与扫描线用
inline QPointF azRadiusToScreen(double azDeg, double radiusPx, const QPointF& center) {
    const double a = deg2rad(azDeg);
    return QPointF(center.x() + radiusPx * std::sin(a), center.y() - radiusPx * std::cos(a));
}

// 扫描线领先目标多少度（0~360），用于余晖亮度衰减
inline double angleLag(double sweepDeg, double azDeg) {
    double d = std::fmod(sweepDeg - azDeg, 360.0);
    if (d < 0.0) d += 360.0;
    return d;
}

}  // namespace radar::display
