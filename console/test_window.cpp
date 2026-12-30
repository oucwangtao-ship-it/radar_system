#include "config_window.h"
#include "simulation_window.h"
#include "live_link.h"
#include "profile.h"
#include "dashboard.h"
#include <QMessageBox>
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
        // 直接测试实际确认框，不依赖系统文件选择器。
        bool dialogOk = false;
        QTimer::singleShot(0, &window, [&] {
            auto box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box) return;
            dialogOk = !box->windowFlags().testFlag(Qt::WindowContextHelpButtonHint) &&
                box->defaultButton() && box->defaultButton()->text() == "取消" &&
                box->escapeButton() == box->defaultButton() &&
                box->palette().color(QPalette::Window).lightness() < 100 &&
                box->grab().save(cwd + "/cfg-import-confirm.png");
            box->reject();
        });
        CHECK(!radar::cfg::confirmProfileImport(&window) && dialogOk);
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
        CHECK(history->height() >= 120);
        auto scroll = history->verticalScrollBar();
        CHECK(scroll->maximum() > 0);
        scroll->setValue(1);
        const auto first = history->item(0, 0);
        CHECK(QMetaObject::invokeMethod(timer, "timeout"));
        CHECK(scroll->value() == 1 && first == history->item(0, 0));
        // 新日志插入后，首行和选中项仍对应原来的记录。
        auto clear = window.findChild<QPushButton*>("clearFilters");
        CHECK(clear);
        radar::cfg::ConsoleService writer;
        writer.logLive("selected-entry");
        writer.logLive("anchor-entry");
        writer.logLive("newest-entry");
        clear->click();
        history->setCurrentCell(2, 3);
        scroll->setValue(1);
        writer.logLive("inserted-entry");
        clear->click();
        CHECK(scroll->value() == 2 && history->item(2, 3)->text().contains("anchor-entry"));
        CHECK(history->currentRow() == 3 && history->currentColumn() == 3);
        CHECK(history->currentItem()->text().contains("selected-entry"));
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
    {
        radar::cfg::LiveLink link;
        CHECK(link.bindTarget("127.0.0.1:26389"));
        radar::cfg::ConfigWindow window(&link);
        CHECK(window.findChild<QLineEdit*>("field1_0")->text() == "127.0.0.1");
        CHECK(window.findChild<QLineEdit*>("field1_3")->text() == "26389");
        auto toggle = window.findChild<QPushButton*>("toggle");
        toggle->click();
        CHECK(!link.isBound());
        toggle->click();
        CHECK(link.isBound() && link.targetText() == "127.0.0.1:26389");
    }
    {
        radar::cfg::SimulationWindow ui(temp.filePath("window.json"));
        ui.setAttribute(Qt::WA_DontShowOnScreen);
        ui.show();
        auto runMode = ui.findChild<QComboBox*>("runMode");
        auto logTable = ui.findChild<QTableWidget*>("events");
        CHECK(runMode && runMode->currentIndex() == 0 && logTable);
        CHECK(logTable->findItems("[示例]", Qt::MatchContains).isEmpty());
        runMode->setCurrentIndex(1);
        CHECK(logTable->findItems("[示例]", Qt::MatchContains).size() == 5);
        app.processEvents();
        CHECK(ui.grab().save(cwd + "/cfg-demo.png"));
        runMode->setCurrentIndex(0);
        CHECK(logTable->findItems("[示例]", Qt::MatchContains).isEmpty());
        for (auto size : {QSize(1208, 850), QSize(860, 700)}) {
            ui.resize(size);
            for (int i = 0; i < 8; ++i) {
                auto button = ui.findChild<QPushButton*>("page" + QString::number(i));
                CHECK(button);
                button->click();
                app.processEvents();
                CHECK(ui.findChild<QStackedWidget*>()->currentIndex() == i);
                CHECK(ui.grab().save(cwd + QString("/make-%1-%2.png").arg(size.width()).arg(i)));
            }
        }
        auto lon = ui.findChild<QLineEdit*>("v0");
        auto save = ui.findChild<QPushButton*>("save0");
        CHECK(lon && save);
        lon->setText("181");
        CHECK(!save->isEnabled());
        lon->setText("120");
        CHECK(save->isEnabled());
        save->click();
        auto sync = ui.findChild<QPushButton*>("sync0");
        auto send = ui.findChild<QPushButton*>("send0");
        auto result = ui.findChild<QTableWidget*>("compare0");
        auto mode = ui.findChild<QComboBox*>("replyMode");
        CHECK(sync && send && result && mode);
        sync->click();
        CHECK(result->item(0, 4)->text() == "回读差异");
        send->click();
        CHECK(result->item(0, 4)->text() == "待回读");
        sync->click();
        CHECK(result->item(0, 4)->text() == "一致");
        mode->setCurrentIndex(2);
        sync->click();
        CHECK(result->item(0, 4)->text() == "失败" && result->item(0, 3)->text() == "120°");
        mode->setCurrentIndex(0);
        lon->setText("121");
        ui.findChild<QPushButton*>("readAll")->click();
        CHECK(lon->text() == "121");
        ui.findChild<QPushButton*>("page7")->click();
        ui.findChild<QListWidget*>("files")->setCurrentRow(1);
        CHECK(!ui.findChild<QPushButton*>("apply")->isEnabled());
        auto closeWith = [&](QString choice) {
            QTimer::singleShot(0, &ui, [choice] {
                auto box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!box) return;
                for (auto b : box->buttons()) {
                    if (b->text() == choice) {
                        b->click();
                        return;
                    }
                }
                box->reject();
            });
            return ui.close();
        };
        CHECK(!closeWith("取消") && lon->text() == "121");
        lon->setText("200");
        CHECK(!closeWith("保存并退出") && lon->isVisible());
        lon->setText("121");
        CHECK(closeWith("保存并退出"));
        radar::cfg::Simulation reloaded(temp.filePath("window.json"));
        CHECK(reloaded.saved[0] == "121");
        ui.show();
        lon->setText("122");
        CHECK(closeWith("放弃修改"));
        radar::cfg::Simulation discarded(temp.filePath("window.json"));
        CHECK(discarded.saved[0] == "121");
    }
    const auto last = radar::cfg::ConsoleService::history({"app", "", 1});
    CHECK(!last.entries.empty() && last.entries.back().message == "shutdown exit=0");
    CHECK(QDir::setCurrent(cwd));
}
