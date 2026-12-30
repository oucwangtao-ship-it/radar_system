#include "dashboard.h"
#include <QLabel>
#include <QPainter>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace radar::cfg {
void Selector::paintEvent(QPaintEvent* event) {
    QComboBox::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(width() - 14, height() / 2);
    p.setPen(QPen(QColor("#92b6d1"), 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(-4, -2, 0, 2);
    p.drawLine(0, 2, 4, -2);
}

// 五个状态图标按两倍分辨率绘制，缩放时保留细线。
QWidget* metricIcon(int index) {
    QPixmap image(72, 72);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#153449"));
    p.drawRoundedRect(0, 0, 36, 36, 7, 7);
    p.translate(18, 18);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#55d6ee"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (index) {
    case 0: {
        const QPoint pulse[] = {{-11,0},{-6,0},{-3,-8},{2,8},{5,0},{11,0}};
        p.drawPolyline(pulse, 6);
        break;
    }
    case 1:
        p.drawEllipse(QPoint(), 9, 9);
        p.drawEllipse(QPoint(), 4, 4);
        for (int i = 0; i < 4; ++i) { p.drawLine(0, 7, 0, 11); p.rotate(90); }
        break;
    case 2:
        for (int i = -2; i <= 2; ++i) {
            const int h = i == 0 ? 9 : (i == 1 || i == -1) ? 5 : 2;
            p.drawLine(4 * i, -h, 4 * i, h);
        }
        break;
    case 3:
        for (int i = 0; i < 4; ++i) {
            p.drawLine(3, 3, 8, 8);
            p.drawLine(8, 8, 8, 3);
            p.drawLine(8, 8, 3, 8);
            p.rotate(90);
        }
        break;
    case 4: {
        const QPoint shield[] = {{0,-10},{8,-7},{8,1},{6,6},{0,10},{-6,6},{-8,1},{-8,-7}};
        p.drawPolygon(shield, 8);
        p.drawLine(0,-4,0,1);
        p.drawPoint(0,4);
        break;
    }
    }
    p.end();
    auto label = new QLabel;
    label->setPixmap(image);
    return label;
}

SweepLogo::SweepLogo() {
    setFixedSize(52, 52);
    timer_.setInterval(50);
    connect(&timer_, &QTimer::timeout, this, [this] {
        angle_ = (angle_ + 3) % 360;
        update();
    });
}
void SweepLogo::setMotion(bool enabled) {
    motion_ = enabled;
    if (enabled && isVisible()) timer_.start();
    else timer_.stop();
}
void SweepLogo::hideEvent(QHideEvent*) { timer_.stop(); }
void SweepLogo::showEvent(QShowEvent*) { setMotion(motion_); }

void SweepLogo::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(26, 26);
    p.setPen(QPen(QColor("#26758b"), 1));
    p.setBrush(QColor("#0e2839"));
    p.drawEllipse(QPoint(), 22, 22);
    p.setBrush(Qt::NoBrush);
    for (int r : {8, 15}) p.drawEllipse(QPoint(), r, r);
    for (int i = 0; i < 4; ++i) {
        p.drawLine(0, 3, 0, 25);
        p.rotate(90);
    }
    p.rotate(angle_);
    QConicalGradient sweep(0, 0, 0);
    sweep.setColorAt(0, QColor(49, 223, 248, 185));
    sweep.setColorAt(0.32, Qt::transparent);
    sweep.setColorAt(1, Qt::transparent);
    p.setPen(Qt::NoPen);
    p.setBrush(sweep);
    p.drawEllipse(QPoint(), 22, 22);
    p.setPen(QPen(QColor("#64f4ff"), 1.6));
    p.drawLine(0, 0, 22, 0);
    p.drawArc(QRect(-22,-22,44,44), 0, 16 * 62);
    p.setBrush(QColor("#c3fcff"));
    p.drawEllipse(QPoint(), 2, 2);
}

QVBoxLayout* panel(QBoxLayout* parent, int stretch) {
    auto frame = new QFrame;
    frame->setObjectName("panel");
    auto layout = new QVBoxLayout(frame);
    layout->setContentsMargins(15, 10, 15, 10);
    layout->setSpacing(8);
    parent->addWidget(frame, stretch);
    return layout;
}

QLabel* heading(const QString& name) {
    auto label = new QLabel(name);
    label->setObjectName("heading");
    return label;
}

bool confirmProfileImport(QWidget* parent) {
    QMessageBox dialog(QMessageBox::NoIcon, "导入配置",
        "将替换位置、网络和静默区的当前输入。已保存文件及模拟值不会改变。继续吗？",
        QMessageBox::NoButton, parent);
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto confirm = dialog.addButton("确认导入", QMessageBox::AcceptRole);
    auto cancel = dialog.addButton("取消", QMessageBox::RejectRole);
    confirm->setProperty("primary", true);
    dialog.setDefaultButton(cancel);
    dialog.setEscapeButton(cancel);
    dialog.exec();
    return dialog.clickedButton() == confirm;
}

QString dashboardStyle() {
    return QStringLiteral(R"(
        #configWindow, QScrollArea, #body { background:#090f18; border:0; }
        QWidget { color:#e0eaf6; font-size:14px; font-family:"Microsoft YaHei UI","Microsoft YaHei","Segoe UI",sans-serif; }
        QMessageBox, QDialog { background:#111c2a; color:#e0eaf6; }
        QMessageBox QLabel { background:transparent; color:#e0eaf6; }
        QMessageBox QPushButton { min-width:76px; min-height:32px; }
        QFrame#panel { background:#111c2a; border:1px solid #25394d; border-radius:7px; }
        QFrame#header { background:qlineargradient(x1:0,y1:0,x2:1,y2:0,
            stop:0 #102b3c, stop:0.52 #101d2e, stop:1 #101a27);
            border:1px solid #29455c; border-radius:7px; }
        #brand { font-size:22px; font-weight:700; color:#f3f9ff; }
        #subbrand { font-family:Consolas; font-size:11px; color:#71cfe4; }
        #heading { font-size:16px; font-weight:600; padding-left:9px;
            border:0; border-left:3px solid #32d4ef; color:#f1f7ff; }
        #muted, #count, #path, QCheckBox { color:#9ab0c8; font-size:13px; }
        #path { font-size:12px; }
        #badge { color:#59e3ff; background:#103344; border:1px solid #1c576a;
            padding:4px 10px; border-radius:4px; }
        #divider { background:#2a3c50; }
        QLineEdit, QComboBox, QPushButton { min-height:28px; padding:1px 9px;
            border:1px solid #344a62; border-radius:4px; background:#0a1421; }
        QLineEdit:hover, QComboBox:hover { border-color:#4c718a; }
        QLineEdit:focus, QComboBox:focus, QPushButton:focus { border-color:#43cde8; }
        QLineEdit[invalid="true"] { border:1px solid #ff7c83; background:#301e2a; }
        QComboBox QAbstractItemView { background:#132338; color:#d7eaff;
            selection-background-color:#214764; selection-color:white; outline:0; }
        QComboBox::drop-down { border:none; width:23px; }
        QComboBox::down-arrow { image:none; }
        QPushButton { background:#1c3045; padding:1px 14px; font-weight:500; }
        QPushButton:hover { background:#24415b; border-color:#5198bc; }
        QPushButton[primary="true"] { background:#196ae3; color:white; border-color:#3083f7; }
        QPushButton[primary="true"]:hover { background:#2682f9; }
        QPushButton:pressed, QPushButton[primary="true"]:pressed { background:#164795; }
        QPushButton:disabled, QComboBox:disabled { color:#778ca3; background:#162231; border-color:#26374c; }
        QTabWidget::pane { border:0; border-top:1px solid #2a3d51; }
        QTabBar::tab { padding:6px 19px 8px; color:#a6bbd2; border-bottom:2px solid transparent; }
        QTabBar::tab:hover { color:white; background:#1d3143; }
        QTabBar::tab:selected { color:#60e5ff; border-bottom:2px solid #2ad4ef; font-weight:600; }
        QTableWidget { background:#0f1926; alternate-background-color:#132233;
            border:1px solid #24384c; selection-background-color:#204561; selection-color:#effaff; }
        QTableWidget::item { padding:0 6px; }
        QHeaderView, QTableCornerButton::section { background:#1a2b3d; }
        QHeaderView::section { background:#1a2b3d; color:#a9bfd7; border:0; padding:6px; font-weight:600; }
        QScrollBar:horizontal { height:9px; background:#0c1521; }
        QScrollBar::handle:horizontal { background:#39536d; min-width:24px; border-radius:4px; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background:transparent; }
        QAbstractScrollArea::corner { background:#111c2a; }
        QScrollBar:vertical { width:9px; background:#0c1521; }
        QScrollBar::handle:vertical { background:#39536d; min-height:24px; border-radius:4px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background:transparent; }
        QToolTip { background:#14283b; color:#e8f7ff; border:1px solid #48718c; padding:4px; }
    )");
}
}
