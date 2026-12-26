#include "config_window.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QPixmap>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " << #expr; return 1; } } while (false)

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const auto cwd = QDir::currentPath();
    QTemporaryDir temp(cwd + "/ui-test-XXXXXX");
    CHECK(temp.isValid() && QDir::setCurrent(temp.path()));
    {
        radar::cfg::ConfigWindow window;
        // 保留系统字体渲染，测试时不弹出可见窗口。
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        app.processEvents();
        auto toggle = window.findChild<QPushButton*>("toggle");
        auto task = window.findChild<QComboBox*>("task");
        auto scenario = window.findChild<QComboBox*>("scenario");
        auto play = window.findChild<QPushButton*>("play");
        auto status = window.findChild<QLabel*>("status");
        auto feedback = window.findChild<QLabel*>("feedback");
        auto history = window.findChild<QTableWidget*>("history");
        CHECK(toggle && task && scenario && play && status && feedback && history);
        CHECK(!play->isEnabled());
        toggle->click();
        CHECK(play->isEnabled() && status->text().contains("待机"));
        task->setCurrentIndex(1);
        play->click();
        CHECK(status->text().contains("搜索"));
        auto pages = window.findChild<QTabWidget*>("pages");
        auto save = window.findChild<QPushButton*>("save");
        auto load = window.findChild<QPushButton*>("load");
        auto reset = window.findChild<QPushButton*>("reset");
        auto compare = window.findChild<QPushButton*>("compare");
        auto table = window.findChild<QTableWidget*>("comparison");
        CHECK(pages && save && load && reset && compare && table);
        auto field = [&](int i) {
            return window.findChild<QLineEdit*>(QString("field%1_%2").arg(pages->currentIndex()).arg(i));
        };
        CHECK(field(0) && field(1) && field(2));
        field(0)->setText("112.123456");
        field(1)->setText("-34.5");
        field(2)->setText("10");
        save->click();
        field(0)->setText("181");
        save->click();
        CHECK(feedback->text().contains("经度"));
        load->click();
        CHECK(field(0)->text() == "112.123456");
        field(0)->setText("112.123");
        compare->click();
        CHECK(table->item(0, 1)->text() == "112.123");
        CHECK(table->item(0, 2)->text() == "112.123456");
        CHECK(table->item(0, 3)->text() == "112.123456");
        app.processEvents();
        CHECK(window.grab().save(cwd + "/cfg-window-preview.png"));
        pages->setCurrentIndex(1);
        CHECK(field(3) && field(3)->text() == "6280");
        field(3)->setText("0");
        save->click();
        CHECK(feedback->text().contains("端口"));
        field(3)->setText("9000");
        save->click();
        reset->click();
        CHECK(field(3)->text() == "6280");
        load->click();
        CHECK(field(3)->text() == "9000");
        pages->setCurrentIndex(2);
        field(0)->setText("350.25");
        field(1)->setText("10");
        save->click();
        reset->click();
        CHECK(field(0)->text().isEmpty());
        load->click();
        compare->click();
        CHECK(table->item(0, 2)->text() == "350.25" && table->item(1, 3)->text() == "10.00");
        pages->setCurrentIndex(3);
        CHECK(!save->isEnabled() && !compare->isEnabled() && feedback->text().contains("未定义"));
        pages->setCurrentIndex(0);
        CHECK(field(0)->text() == "112.123");
        task->setCurrentIndex(2);
        scenario->setCurrentIndex(2);
        play->click();
        CHECK(status->text().contains("搜索") && feedback->text().contains("4000 ms"));
        auto level = window.findChild<QComboBox*>("level");
        CHECK(level);
        level->setCurrentText("ERROR");
        CHECK(history->rowCount() == 1 && history->item(0, 3)->text().contains("timeout"));
        level->setCurrentIndex(0);
        scenario->setCurrentIndex(3);
        play->click();
        CHECK(status->text().contains("搜索") && feedback->text().contains("拒绝"));
        scenario->setCurrentIndex(1);
        play->click();
        CHECK(status->text().contains("跟踪") && feedback->text().contains("2500 ms"));
        task->setCurrentIndex(4);
        scenario->setCurrentIndex(0);
        play->click();
        CHECK(status->text().contains("已撤收"));
        task->setCurrentIndex(5);
        play->click();
        CHECK(status->text().contains("硬件异常"));
        scenario->setCurrentIndex(4);
        play->click();
        CHECK(!play->isEnabled() && !status->text().contains("硬件异常"));
        toggle->click();
        CHECK(status->text().contains("待机"));
        toggle->click();
        CHECK(!play->isEnabled());
        window.close();
    }
    const auto last = radar::cfg::ConsoleService::history({"app", "", 1});
    CHECK(!last.entries.empty() && last.entries.back().message == "shutdown exit=0");
    CHECK(QDir::setCurrent(cwd));
}
