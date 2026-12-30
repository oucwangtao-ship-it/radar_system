// ---------------------------------------------------------------------------
// PPI 几何单测：TC-UI-001「PPI 静态刻度与极坐标方位」的纯函数依据
// 0°/90°/180°/270° 必须落在正北/正东/正南/正西，且 50% 量程落在半半径上。
// ---------------------------------------------------------------------------
#include "model/ppi_math.h"

#include <QPointF>

#include <cmath>
#include <cstdio>

using radar::display::angleLag;
using radar::display::polarToScreen;
using radar::display::wrap360;

namespace {

int g_pass = 0;
int g_fail = 0;

bool near(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

void check(bool ok, const char* name) {
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
        std::printf("  [FAIL] %s\n", name);
    }
}

}  // namespace

int main() {
    const QPointF center(200.0, 200.0);
    const double  radius = 100.0;
    const double  maxRange = 10000.0;

    // 0° 正北：y 减小、x 不变；5000 m / 10000 m 量程 = 半半径
    {
        const QPointF p = polarToScreen(5000.0, 0.0, center, radius, maxRange);
        check(near(p.x(), center.x()) && near(p.y(), center.y() - radius * 0.5),
              "0° 落在正北（半径 50%）");
    }
    // 90° 正东：x 增大、y 不变
    {
        const QPointF p = polarToScreen(5000.0, 90.0, center, radius, maxRange);
        check(near(p.x(), center.x() + radius * 0.5) && near(p.y(), center.y()), "90° 落在正东");
    }
    // 180° 正南
    {
        const QPointF p = polarToScreen(5000.0, 180.0, center, radius, maxRange);
        check(near(p.x(), center.x()) && near(p.y(), center.y() + radius * 0.5), "180° 落在正南");
    }
    // 270° 正西
    {
        const QPointF p = polarToScreen(5000.0, 270.0, center, radius, maxRange);
        check(near(p.x(), center.x() - radius * 0.5) && near(p.y(), center.y()), "270° 落在正西");
    }
    // 25% 量程 -> 半径的 1/4
    {
        const QPointF p = polarToScreen(2500.0, 0.0, center, radius, maxRange);
        check(near(p.y(), center.y() - radius * 0.25), "25% 量程落在 1/4 半径");
    }
    // 超量程必须裁剪到圆盘边缘，不能画到圆外
    {
        const QPointF p = polarToScreen(99999.0, 45.0, center, radius, maxRange);
        const double d = std::hypot(p.x() - center.x(), p.y() - center.y());
        check(near(d, radius, 1e-6), "超量程裁剪到圆盘边缘");
    }
    // 45° 在东北象限
    {
        const QPointF p = polarToScreen(5000.0, 45.0, center, radius, maxRange);
        check(p.x() > center.x() && p.y() < center.y(), "45° 落在东北象限");
    }

    // 余晖角差：扫描线刚扫过为 0，反向为 180
    check(near(angleLag(0.0, 0.0), 0.0), "angleLag 同角为 0");
    check(near(angleLag(10.0, 350.0), 20.0), "angleLag 跨 0° 回绕正确");
    check(near(angleLag(350.0, 10.0), 340.0), "angleLag 反向为 340");

    // 角度归一化
    check(near(wrap360(370.0), 10.0), "wrap360 正向回绕");
    check(near(wrap360(-10.0), 350.0), "wrap360 负向回绕");

    // 非法量程不应崩：直接返回圆心
    {
        const QPointF p = polarToScreen(1000.0, 30.0, center, radius, 0.0);
        check(near(p.x(), center.x()) && near(p.y(), center.y()), "量程为 0 时退化到圆心");
    }

    std::printf("PPI 几何单测：通过 %d 项，失败 %d 项\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
