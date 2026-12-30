#include "config_window.h"
#include "live_link.h"
#include "profile.h"
#include <QApplication>
#include <QCheckBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QFile>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QTimer>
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
        radar::cfg::Profile draft{{"112.123456789", "-34.50", "10"}, radar::cfg::NetworkSpec::defaults(), {"350.25", "10"}};
        const QString path = temp.filePath("离线配置.json");
        CHECK(draft.save(path).isEmpty());
        radar::cfg::Profile loaded;
        CHECK(loaded.load(path).isEmpty() && loaded.position == draft.position);
        CHECK(loaded.network == draft.network && loaded.zone == draft.zone);
        draft.network[3] = "0";
        CHECK(!draft.save(path).isEmpty() && loaded.load(path).isEmpty());
        QFile broken(path);
        CHECK(broken.open(QIODevice::ReadOnly));
        const auto valid = broken.readAll();
        broken.close();
        auto badProfile = [&](QByteArray bytes) {
            if (!broken.open(QIODevice::WriteOnly)) return false;
            broken.write(bytes);
            broken.close();
            return !loaded.load(path).isEmpty() && loaded.network[3] == "6280"
                && loaded.position[0] == "112.123456789" && loaded.zone[0] == "350.25";
        };
        CHECK(badProfile(QByteArray(valid).replace("6280", "0")));
        CHECK(badProfile(QByteArray(valid).replace("350.25", "361")));
        CHECK(badProfile(QByteArray(valid).replace("112.123456789", "-181")));
        CHECK(badProfile(QByteArray(valid).replace("cfg-v1", "cfg-v2")));
        CHECK(badProfile("{") && badProfile(QByteArray(65537, 'X')));
        loaded.zone = {"", ""};
        CHECK(loaded.save(path).isEmpty() && draft.load(path).isEmpty() && draft.zone[0].empty());

        radar::cfg::ConfigWindow window;
        // 保留系统字体渲染，测试时不弹出可见窗口。
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(1190, 870);
        window.show();
        app.processEvents();
        CHECK(window.grab().save(cwd + "/cfg-startup.png"));
        auto toggle = window.findChild<QPushButton*>("toggle");
        auto task = window.findChild<QComboBox*>("task");
        auto scenario = window.findChild<QComboBox*>("scenario");
        auto play = window.findChild<QPushButton*>("play");
        auto status = window.findChild<QLabel*>("status");
        auto feedback = window.findChild<QLabel*>("feedback");
        auto history = window.findChild<QTableWidget*>("history");
        CHECK(toggle && task && scenario && play && status && feedback && history);
        CHECK(!play->isEnabled());
        auto motion = window.findChild<QCheckBox*>("motion");
        CHECK(motion && motion->isChecked());
        motion->click();
        CHECK(!motion->isChecked());
        motion->click();
        auto apply = window.findChild<QPushButton*>("applyVirtual");
        auto readback = window.findChild<QPushButton*>("readVirtual");
        auto pause = window.findChild<QPushButton*>("pauseReports");
        auto timer = window.findChild<QTimer*>("reportTimer");
        CHECK(apply && readback && pause && timer && !timer->isActive());
        CHECK(!apply->isEnabled() && !readback->isEnabled());
        toggle->click();
        CHECK(apply->isEnabled() && timer->isActive());
        CHECK(play->isEnabled() && status->text().contains("待机"));
        task->setCurrentIndex(-1);
        play->click();
        CHECK(feedback->text().contains("选择") && status->text().contains("待机"));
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
        CHECK(table->item(0, 3)->text() == "112.123456");
        auto example = window.findChild<QPushButton*>("useExample");
        CHECK(example && example->isEnabled());
        example->click();
        CHECK(field(0)->text() == "112.123456" && table->item(0, 2)->text() == "—");
        CHECK(!QFile::exists("radar_cfg.position"));
        field(1)->setText("-34.5");
        field(2)->setText("10");
        save->click();
        field(0)->setText("181");
        save->click();
        CHECK(feedback->text().contains("经度"));
        CHECK(field(0)->property("invalid").toBool());
        load->click();
        CHECK(field(0)->text() == "112.123456" && !field(0)->property("invalid").toBool());
        field(0)->setText("112.123");
        compare->click();
        CHECK(table->item(0, 1)->text() == "112.123");
        CHECK(table->item(0, 2)->text() == "112.123456");
        CHECK(table->item(0, 3)->text() == "112.123456");
        app.processEvents();
        CHECK(window.grab().save(cwd + "/cfg-window-preview.png"));
        apply->click();
        CHECK(table->item(0, 3)->text() == "112.123" && table->item(0, 2)->text() == "112.123456");
        field(0)->setText("27");
        readback->click();
        CHECK(field(0)->text() == "112.123");
        example->click();
        CHECK(field(0)->text() == "112.123456");
        readback->click();
        CHECK(window.findChild<QScrollArea*>()->verticalScrollBar()->maximum() == 0);
        pages->setCurrentIndex(1);
        CHECK(field(3) && field(3)->text() == "6280");
        window.resize(1024, 700);
        app.processEvents();
        CHECK(window.findChild<QScrollArea*>()->horizontalScrollBar()->maximum() == 0);
        CHECK(window.grab().save(cwd + "/cfg-compact.png"));
        field(3)->setText("0");
        save->click();
        CHECK(feedback->text().contains("端口"));
        field(3)->setText("9000");
        save->click();
        reset->click();
        CHECK(field(3)->text() == "6280");
        load->click();
        CHECK(field(3)->text() == "9000");
        auto endpoint = window.findChild<QLabel*>("endpoint");
        CHECK(endpoint && !endpoint->text().contains("9000"));
        apply->click();
        CHECK(endpoint->text().contains("9000"));
        CHECK(table->item(3, 3)->text() == "9000");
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
        auto output = window.findChild<QPushButton*>("exportLog");
        auto clear = window.findChild<QPushButton*>("clearFilters");
        auto keyword = window.findChild<QLineEdit*>("keyword");
        CHECK(output && clear && keyword && output->isEnabled());
        output->click();
        const auto files = QDir::current().entryList({"radar_cfg-*.csv"}, QDir::Files);
        CHECK(files.size() == 1);
        QFile csv(files.front());
        CHECK(csv.open(QIODevice::ReadOnly));
        const auto bytes = csv.readAll();
        CHECK(bytes.startsWith("\xef\xbb\xbf") && bytes.count('\n') == 2 && bytes.contains("timeout"));
        keyword->setText("nonexistent");
        level->setCurrentIndex(0);
        CHECK(history->rowCount() == 0 && !output->isEnabled());
        clear->click();
        CHECK(keyword->text().isEmpty() && history->rowCount() > 1);
        scenario->setCurrentIndex(3);
        play->click();
        CHECK(status->text().contains("搜索") && feedback->text().contains("拒绝"));
        scenario->setCurrentIndex(1);
        play->click();
        CHECK(status->text().contains("跟踪") && feedback->text().contains("2500 ms"));
        task->setCurrentIndex(4);
        scenario->setCurrentIndex(0);
        play->click();
        CHECK(window.findChild<QLabel*>("metric3")->text() == "已撤收");
        task->setCurrentIndex(5);
        play->click();
        auto fault = window.findChild<QLabel*>("metric4");
        CHECK(fault && fault->text().contains("硬件异常"));
        scenario->setCurrentIndex(4);
        play->click();
        CHECK(!play->isEnabled() && fault->text() == "—");
        toggle->click();
        CHECK(status->text().contains("待机"));
        pause->click();
        CHECK(QMetaObject::invokeMethod(timer, "timeout"));
        pause->click();
        CHECK(apply->isEnabled() && timer->isActive() && feedback->text().contains("恢复"));
        pause->click();
        CHECK(!apply->isEnabled() && !play->isEnabled());
        for (int i = 0; i < 3; ++i) CHECK(QMetaObject::invokeMethod(timer, "timeout"));
        CHECK(!timer->isActive() && status->text() == "—" && feedback->text().contains("模拟断链"));
        CHECK(window.grab().save(cwd + "/cfg-offline-alert.png"));
        toggle->click();
        readback->click();
        CHECK(field(0)->text() == "112.123");
        toggle->click();
        CHECK(!play->isEnabled());
        window.close();
    }
    // 不绑定端口、不发包，只检查断开时的窗口状态。
    {
        radar::cfg::LiveLink link;
        radar::cfg::ConfigWindow window(&link);
        CHECK(!window.findChild<QPushButton*>("play")->isEnabled());
        CHECK(window.findChild<QPushButton*>("useExample")->isHidden());
        CHECK(!window.findChild<QPushButton*>("importProfile"));
        CHECK(window.findChild<QPushButton*>("applyVirtual")->isHidden());
        CHECK(window.findChild<QLabel*>("feedback")->text().contains("尚未绑定"));
        CHECK(window.findChild<QComboBox*>("task")->count() == 5);
    }
    const auto last = radar::cfg::ConsoleService::history({"app", "", 1});
    CHECK(!last.entries.empty() && last.entries.back().message == "shutdown exit=0");
    CHECK(QDir::setCurrent(cwd));
}
