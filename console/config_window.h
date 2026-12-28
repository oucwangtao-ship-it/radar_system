#pragma once
#include "console_service.h"
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTabWidget;
class QVBoxLayout;

namespace radar::cfg {
class LiveLink;
class ConfigWindow : public QWidget {
public:
    explicit ConfigWindow(LiveLink* live = nullptr);
    ~ConfigWindow() override;

private:
    ConsoleService service_;
    LiveLink* live_ = nullptr;
    StatusExample sample_ = StatusExample::standby;
    QLabel *link_, *endpoint_, *status_, *feedback_, *count_;
    QComboBox *task_, *scenario_, *group_, *level_;
    QPushButton *toggle_, *play_;
    QLineEdit* keyword_;
    QTableWidget* history_;

    QTabWidget* tabs_;
    QTableWidget* comparison_;
    QLabel *hint_, *compareNote_;
    QPushButton *save_, *load_, *reset_, *compare_;
    std::array<std::vector<QLineEdit*>, 3> fields_;
    void buildParameters(QVBoxLayout* root);
    void updateTab();
    void fillFields();
    void clearComparison();
    enum class FormAction { load, reset, save, compare };
    void changeParameters(FormAction action);
    void showComparison();

    void buildSession(QVBoxLayout* root);
    void buildHistory(QVBoxLayout* root);
    void toggleLink();
    void play();
    void refreshStatus();
    void refreshHistory();
    void notify(QString message, bool error = false);
};

int runWindow(int argc, char** argv);
}
