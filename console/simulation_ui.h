#pragma once
#include "simulation_window.h"
#include <QGridLayout>
#include <QHeaderView>
#include <QScrollBar>
#include <QSignalBlocker>
namespace radar::cfg::ui {
inline const QString muted = "#8da6bf", cyan = "#34d5ff", green = "#39ddac", red = "#ff717d",
                     yellow = "#ffbd52", blue = "#56aaff", ink = "#dae7f5";
inline const QStringList icons{"layout-dashboard", "cable", "map-pin",     "network",
                               "scan-line",        "radio", "scroll-text", "folder-open"};
inline QString severity(const QString &s) { return s == "错误" ? red : s == "警告" ? yellow : blue; }
inline void labelStyle(QLabel *l, const QString &color, int size = 14, bool bold = false, bool mono = false) {
    l->setStyleSheet(QString("color:%1;font-size:%2px;font-weight:%3;%4")
                         .arg(color)
                         .arg(size)
                         .arg(bold ? "bold" : "normal", mono ? "font-family:Consolas;" : ""));
}
inline QLabel *label(QString s = "", QString color = muted, int size = 14, bool bold = false,
                     bool mono = false) {
    auto l = new QLabel(s);
    l->setTextFormat(Qt::PlainText);
    labelStyle(l, color, size, bold, mono);
    return l;
}
inline QLabel *image(QString icon, QString color = blue, int size = 18) {
    auto l = new QLabel;
    l->setPixmap(glyph(icon, color, size));
    return l;
}
inline QPushButton *button(QString title, QString icon = "", QString role = "link", QString id = "") {
    auto b = new QPushButton(title);
    b->setCursor(Qt::PointingHandCursor);
    b->setProperty("role", role);
    b->setObjectName(id);
    if (!icon.isEmpty()) {
        b->setIcon(glyph(icon, role == "primary" ? "white" : role == "link" ? "#88c5ff" : ink, 16));
        b->setIconSize({16, 16});
    }
    b->setAutoDefault(false);
    return b;
}
inline QComboBox *combo(QStringList items, QString id, int width) {
    auto c = new QComboBox;
    auto arrow = new QLabel(c);
    arrow->setPixmap(glyph("chevron-down", ink, 14));
    arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto row = new QHBoxLayout(c);
    row->setContentsMargins(0, 0, 6, 0);
    row->addStretch();
    row->addWidget(arrow);
    c->addItems(items);
    c->setObjectName(id);
    c->setFixedWidth(width);
    c->setCursor(Qt::PointingHandCursor);
    return c;
}
template <class T> T *makeLayout(QWidget *parent, int h = 0, int v = 0, int gap = 0) {
    auto l = new T(parent);
    l->setContentsMargins(h, v, h, v);
    l->setSpacing(gap);
    return l;
}
struct Panel : QFrame {
    QVBoxLayout *body = makeLayout<QVBoxLayout>(this);
    QWidget *head = new QWidget;
    QHBoxLayout *title = makeLayout<QHBoxLayout>(head, 15, 0, 10);
    explicit Panel(QString name) {
        setObjectName("panel");
        head->setObjectName("head");
        head->setFixedHeight(44);
        auto mark = new QWidget;
        mark->setFixedSize(3, 16);
        mark->setStyleSheet("background:#34d5ff");
        title->addWidget(mark);
        title->addWidget(label(name, "#f0f6ff", 16, true));
        body->addWidget(head);
    }
    QLabel *note(QString text, QString icon = "") {
        auto row = new QWidget;
        row->setObjectName("strip");
        auto l = makeLayout<QHBoxLayout>(row, 16, 8, 9);
        if (!icon.isEmpty())
            l->addWidget(image(icon));
        auto n = label(text, muted, 13);
        l->addWidget(n, 1);
        body->addWidget(row);
        return n;
    }
};
inline QGridLayout *grid(QWidget *w) { return makeLayout<QGridLayout>(w, 16, 12, 12); }
inline QTableWidget *table(QStringList headers, QString id, bool clickable = false) {
    auto t = new QTableWidget(0, headers.size());
    t->setObjectName(id);
    t->setHorizontalHeaderLabels(headers);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(clickable ? QAbstractItemView::SingleSelection : QAbstractItemView::NoSelection);
    t->setAlternatingRowColors(true);
    t->setShowGrid(false);
    t->verticalHeader()->hide();
    t->setWordWrap(false);
    t->verticalHeader()->setMinimumSectionSize(19);
    t->verticalHeader()->setDefaultSectionSize(46);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->horizontalHeader()->setHighlightSections(false);
    t->horizontalHeader()->setFixedHeight(33);
    t->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    t->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    if (clickable)
        t->setCursor(Qt::PointingHandCursor);
    return t;
}
inline void cell(QTableWidget *t, int r, int c, QString value, QString color = ink, bool mono = false,
                 QString icon = "") {
    auto item = t->item(r, c);
    if (!item) {
        item = new QTableWidgetItem;
        t->setItem(r, c, item);
    }
    item->setText(value);
    item->setToolTip(value.toHtmlEscaped());
    item->setForeground(QColor(color));
    QFont font(mono ? "Consolas" : "Microsoft YaHei");
    font.setPixelSize(t->width() < 680 ? 13 : 14);
    item->setFont(font);
    item->setIcon(icon.isEmpty() ? QIcon() : QIcon(glyph(icon, c == 0 ? blue : color, 16)));
}
inline QListWidget *list(QString id) {
    auto l = new QListWidget;
    l->setObjectName(id);
    l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    l->setTextElideMode(Qt::ElideMiddle);
    return l;
}
inline QString rich(QString s, QString color, int size = 14) {
    return QString("<span style='color:%1;font-size:%2px'>%3</span>")
        .arg(color)
        .arg(size)
        .arg(s.toHtmlEscaped());
}
inline QLabel *detail() {
    auto l = label("", muted);
    l->setTextFormat(Qt::RichText);
    l->setWordWrap(true);
    l->setAlignment(Qt::AlignTop);
    l->setMargin(18);
    l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    return l;
}
inline QString info(QStringList pairs) {
    QString s = "<table width='100%' cellspacing='0' cellpadding='0'>";
    for (int i = 0; i < pairs.size(); i += 2)
        s += "<tr><td height='44'>" + rich(pairs[i], muted, 13) + "</td><td align='right'>" +
             rich(pairs[i + 1], ink) + "</td></tr>";
    return s + "</table>";
}
} // namespace radar::cfg::ui
