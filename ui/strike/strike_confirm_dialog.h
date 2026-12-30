#pragma once

#include "strike_types.h"

#include <QDialog>
#include <vector>

namespace radar::ui {

struct ConfirmEntry {
    QString            unit_name;
    ThreatScoredTarget target;
};

// 二次确认模态弹窗：默认焦点强制落在“取消”，防误敲回车直接下发
class StrikeConfirmDialog : public QDialog {
    Q_OBJECT

public:
    explicit StrikeConfirmDialog(const std::vector<ConfirmEntry>& entries,
                                 QWidget* parent = nullptr);
};

}  // namespace radar::ui
