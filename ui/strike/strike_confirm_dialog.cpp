#include "strike_confirm_dialog.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace radar::ui {

StrikeConfirmDialog::StrikeConfirmDialog(const std::vector<ConfirmEntry>& entries,
                                         QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("打击指令二次确认"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setModal(true);
    setMinimumSize(620, 340);
    setObjectName(QStringLiteral("ConfirmDialog"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(14);

    // 顶部提示条（左侧暗红竖线强调高风险操作，无花哨装饰）
    auto* banner = new QFrame(this);
    banner->setObjectName(QStringLiteral("ConfirmBanner"));
    auto* bannerLay = new QVBoxLayout(banner);
    bannerLay->setContentsMargins(14, 10, 14, 10);
    bannerLay->setSpacing(4);

    auto* title = new QLabel(
        QStringLiteral("确认下发模拟打击指令（共 %1 批目标）").arg(entries.size()),
        banner);
    title->setObjectName(QStringLiteral("ConfirmTitle"));

    bannerLay->addWidget(title);
    root->addWidget(banner);

    // 待确认目标明细表
    auto* table = new QTableWidget(static_cast<int>(entries.size()), 6, this);
    table->setHorizontalHeaderLabels({
        QStringLiteral("打击单元"),
        QStringLiteral("目标批号"),
        QStringLiteral("类型"),
        QStringLiteral("当前距离"),
        QStringLiteral("方位角"),
        QStringLiteral("威胁总分"),
    });
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setFocusPolicy(Qt::NoFocus);
    table->setShowGrid(false);
    table->setAlternatingRowColors(true);
    table->horizontalHeader()->setStretchLastSection(false);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);

    for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
        const auto& e = entries[static_cast<std::size_t>(i)];
        table->setRowHeight(i, 32);

        auto makeItem = [](const QString& text, Qt::Alignment align = Qt::AlignVCenter | Qt::AlignLeft) {
            auto* item = new QTableWidgetItem(text);
            item->setTextAlignment(align);
            return item;
        };

        table->setItem(i, 0, makeItem(e.unit_name));
        table->setItem(i, 1, makeItem(QStringLiteral("#%1").arg(e.target.track_id),
                                      Qt::AlignVCenter | Qt::AlignCenter));
        table->setItem(i, 2, makeItem(targetTypeName(e.target.target_type)));
        table->setItem(i, 3, makeItem(QStringLiteral("%1 km").arg(e.target.range_m / 1000.0, 0, 'f', 2),
                                      Qt::AlignVCenter | Qt::AlignRight));
        table->setItem(i, 4, makeItem(QStringLiteral("%1°").arg(e.target.azimuth_deg, 5, 'f', 1),
                                      Qt::AlignVCenter | Qt::AlignRight));
        table->setItem(i, 5, makeItem(QStringLiteral("%1").arg(e.target.score_total, 0, 'f', 1),
                                      Qt::AlignVCenter | Qt::AlignCenter));
    }
    root->addWidget(table, 1);

    // 底部按钮：默认焦点锁在“取消”，两按钮尺寸完全一致
    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(10);
    btnRow->addStretch(1);

    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), this);
    cancelBtn->setObjectName(QStringLiteral("SecondaryButton"));
    cancelBtn->setFixedSize(112, 36);
    cancelBtn->setDefault(true);
    cancelBtn->setAutoDefault(true);

    auto* confirmBtn = new QPushButton(QStringLiteral("确认下发"), this);
    confirmBtn->setObjectName(QStringLiteral("DangerButton"));
    confirmBtn->setFixedSize(112, 36);
    confirmBtn->setDefault(false);
    confirmBtn->setAutoDefault(false);

    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(confirmBtn, &QPushButton::clicked, this, &QDialog::accept);

    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(confirmBtn);
    root->addLayout(btnRow);

    cancelBtn->setFocus();
}

}  // namespace radar::ui
