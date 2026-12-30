#pragma once
namespace radar::cfg {
constexpr auto simulationStyle = R"qss(
QWidget { color:#dae7f5; background:transparent; font:14px "Microsoft YaHei"; }
#simulation, QDialog { background:#080e16; }
QMessageBox {background:#111c2a;color:#dae7f5;}
QMessageBox QPushButton {background:#1d2c3d;border:1px solid #364b63;border-radius:4px;min-width:78px;min-height:24px;color:#dae7f5;}
QMessageBox QPushButton:hover {background:#243a51;}
#bar {background:#101925;border-bottom:1px solid #29394b;}
#panel {background:#101923;border:1px solid #29394b;border-radius:5px;}
#head {background:#172332;border-bottom:1px solid #29394b;}
#strip,#footer {background:#111c29;border-top:1px solid #29394b;}
#toast {background:#172332;border:1px solid #476079;border-radius:4px;padding:12px 20px;}
QPushButton {border:1px solid transparent; padding:5px 7px;color:#88c5ff;font-size:13px;}
QPushButton:hover {color:white;background:#233649;}
QPushButton:pressed {background:#153652;}
QPushButton:focus {border:1px solid #34d5ff;}
QPushButton[role="nav"] {font-size:15px;color:#afc2d8;padding:0;border:none;}
QPushButton[role="nav"]:checked {font-weight:bold;color:#50dfff;background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #102234,stop:1 #103750);border-bottom:2px solid #34d5ff;}
QPushButton[role="nav"][compact="true"] {font-size:14px;}
QPushButton[role="scene"] {font-size:15px;text-align:left;padding:0 12px 24px;color:#dae7f5;border:0;border-bottom:1px solid #29394b;}
QPushButton[role="scene"]:checked {background:#13314a;border-left:3px solid #34d5ff;}
QPushButton#closeWindow:hover {background:#be3943;}
QComboBox,QLineEdit,QPushButton[role="control"],QPushButton[role="primary"] {
 min-height:31px;max-height:31px;border:1px solid #364b63;border-radius:4px;padding:0 11px;
 color:#d6e7f8;background:#1d2c3d;font-size:14px;}
QComboBox {background:#111d2b;padding:0 7px;font-size:13px;}
QComboBox::drop-down {border:none;width:22px;}
QComboBox QAbstractItemView {background:#172332;color:#dae7f5;selection-background-color:#23486c;outline:none;}
QLineEdit {background:#0b141f;font:15px Consolas;selection-background-color:#285990;}
QPushButton[role="control"]:hover,QComboBox:hover {border-color:#56aaff;background:#243a51;}
QPushButton[role="primary"] {background:#2566e7;color:white;font-weight:bold;border-color:#458aff;}
QPushButton[role="primary"]:hover {background:#337aff;}
QPushButton:disabled {color:#62778c;}
QPushButton[role="primary"]:disabled {background:#183b76;color:#8197b3;border-color:#274b82;}
QLineEdit:focus,QComboBox:focus {border:1px solid #34d5ff;}
QTableWidget,QListWidget {border:none;outline:none;background:#101923;alternate-background-color:#121d29;}
QTableWidget::item,QListWidget::item {border-bottom:1px solid #1f2c3a;padding-left:12px;}
QTableWidget::item:hover,QListWidget::item:hover {background:#192c40;}
QTableWidget::item:selected,QListWidget::item:selected {background:#13314a;color:#d6f4ff;}
QListWidget::item {padding:14px 10px;}
QListWidget::item:selected {border-left:3px solid #34d5ff;}
QHeaderView::section {background:#131e2b;color:#8da6bf;border:none;padding-left:14px;font-size:13px;}
QScrollBar:horizontal { height:9px; background:#0c1521; }
QScrollBar::handle:horizontal { background:#39536d; min-width:24px; border-radius:4px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background:transparent; }
QAbstractScrollArea::corner { background:#111c2a; }
QScrollBar:vertical {width:7px;background:#101923;margin:0;}
QScrollBar::handle:vertical {background:#30445d;min-height:20px;border-radius:3px;}
QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0;}
QToolTip {background:#172332;border:1px solid #40576b;color:#dae7f5;padding:5px;}
)qss";
}
