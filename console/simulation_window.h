#pragma once
#include "simulation_graphs.h"
#include <QBoxLayout>
#include <QComboBox>
#include <QGridLayout>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>

namespace radar::cfg {
class SimulationWindow : public QWidget {
  public:
    explicit SimulationWindow(QString path = {});

  private:
    Simulation model;
    QTimer pulse, retry, dismiss;
    QElapsedTimer measurement;
    void restartPulse();
    QStackedWidget *stack = new QStackedWidget;
    QLabel *clockLabel, *link, *updated, *toast;
    QPushButton *fileButton;
    std::array<QPushButton *, 8> nav;
    struct Session {
        QComboBox *scene;
        QPushButton *toggle, *pause;
        QLabel *id, *caption;
        std::array<QLabel *, 5> metric, icon;
        Traffic *traffic;
    };
    Session session[2];
    std::array<QPushButton *, 5> scenarios;
    std::array<QLabel *, 4> chain;
    QListWidget *timeline;
    QTableWidget *params, *recent, *logs;
    QLabel *overviewDiff, *logCount, *logDetail;
    QComboBox *level[2], *source, *unit;
    QLineEdit *search;
    QPushButton *readAll, *csv;
    QVector<Entry> visible;
    struct Editor {
        QLabel *dirty, *diff, *hint, *note, *foot;
        QPushButton *save, *reset, *sync, *send;
        Preview *preview;
        QTableWidget *table;
    };
    Editor groups[3];
    std::array<QLineEdit *, 9> inputs;
    std::array<QLabel *, 9> tips;
    std::array<QPushButton *, 9> undo;
    Spectrum *spectrum;
    QLabel *freqValue, *freqUnit, *freqFocus, *freqStatus, *freqDetail;
    QListWidget *files;
    QLabel *historyCount, *fileDiff, *fileHint, *fileError;
    QLineEdit *snapshotName;
    QTableWidget *compare;
    QPushButton *apply;
    QWidget *top;
    QWidget *bar;
    QGridLayout *overview;
    QGridLayout *sessions;
    QPoint drag;
    bool moving = false;
    QWidget *dashboard(bool detail);
    QWidget *editor(int g);
    QWidget *frequency();
    QWidget *logPage();
    QWidget *filePage();
    void go(int page);
    void changed();
    void updateClock();
    void updateSession();
    void updateParams();
    void updateLogs();
    void updateDetail();
    void updateFiles();
    void updateFrequency();
    void updateHistory(int index);
    void showHelp();
    void closeEvent(QCloseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override { moving = false; }
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
};
} // namespace radar::cfg
