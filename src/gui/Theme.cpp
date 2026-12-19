#include "gui/Theme.h"

namespace shareaudio::gui {

QString app_theme_stylesheet(bool dark_mode)
{
    if (dark_mode) {
        return QStringLiteral(R"(
            QMainWindow, QDialog, QMessageBox { background-color: #15191F; }
            QWidget#centralWidget { background-color: #15191F; }
            QWidget#homeTab, QWidget#serverTab, QWidget#clientTab { background-color: #15191F; }
            QScrollArea { background-color: #15191F; border: none; }
            QScrollArea > QWidget > QWidget { background-color: #15191F; }
            QScrollArea QWidget#extraScrollViewport { background-color: #15191F; }
            QScrollArea#extraScrollArea, QWidget#extraScrollViewport, QWidget#extraContent { background-color: #15191F; }
            QGroupBox { background-color: #20262E; color: #F0F3F5; border: 1px solid #3C4856; border-radius: 12px; margin-top: 14px; padding-top: 18px; padding-bottom: 8px; padding-left: 14px; padding-right: 14px; font-weight: bold; font-size: 13px; }
            QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 14px; padding: 0 6px; color: #27D5E3; background-color: #20262E; }
            QWidget#sessionPanel { background-color: #20262E; border: 1px solid #3C4856; border-radius: 8px; }
            QGroupBox#statusPanel { margin: 0; padding: 4px; border-radius: 8px; }
            QLabel#metricValue { color: #27D5E3; font-size: 18px; font-weight: bold; }
            QGroupBox:disabled { color: #718096; }
            QLabel, QCheckBox { color: #CFD7DF; font-size: 12px; }
            QLabel#homeCaption { color: #F0F3F5; font-size: 22px; font-weight: bold; }
            QLabel#pageTitle { color: #F0F3F5; font-size: 24px; font-weight: bold; }
        QLabel#stateValue { color: #00FF88; font-weight: bold; font-size: 13px; }
            QLabel#addressValue { color: #27D5E3; font-weight: bold; }
            QLabel#portValue, QLabel#clientsValue, QLabel#modeValue { color: #FFFFFF; font-weight: bold; }
            QLabel#errorValue { color: #FF5555; }
            QCheckBox:disabled { color: #718096; }
            QCheckBox#followSystemVolumeCheckbox, QCheckBox#muteLocalAudioCheckbox { color: #FFFFFF; padding: 4px 2px; }
            QWidget#footerBar { background-color: #15191F; border-top: 1px solid #394553; }
            QCheckBox#trayModeCheckbox { color: #FFFFFF; font-size: 14px; font-weight: bold; spacing: 10px; padding: 7px 10px; }
            QCheckBox#trayModeCheckbox:hover { color: #22AC4B; }
            QCheckBox#trayModeCheckbox:disabled { color: #718096; }
            QCheckBox#trayModeCheckbox::indicator { width: 18px; height: 18px; }
            QTabWidget::pane { border: 1px solid #3C4856; background-color: #15191F; border-radius: 12px; top: -1px; }
            QTabBar::tab { background-color: transparent; color: #CFD7DF; border: none; border-radius: 8px; padding: 9px 20px; margin-right: 4px; margin-bottom: 4px; font-weight: bold; font-size: 13px; }
            QTabBar::tab:hover { color: #F0F3F5; background-color: #20262E; }
            QTabBar::tab:selected { color: #FFFFFF; background-color: #252D36; border-bottom: 3px solid #27D5E3; }
            QTabBar::tab:!selected { background-color: transparent; }
            QLineEdit, QComboBox { background-color: #1B222A; color: #FFFFFF; border: 1px solid #3C4856; border-radius: 8px; padding: 6px 10px; font-size: 12px; selection-background-color: #1A73E8; selection-color: #FFFFFF; }
            QLineEdit:hover, QComboBox:hover { border-color: #3D5488; }
            QLineEdit:focus, QComboBox:focus { border: 1px solid #27D5E3; }
            QLineEdit:disabled, QComboBox:disabled { background-color: #20262E; color: #718096; border-color: #394553; }
            QComboBox { min-width: 140px; }
            QComboBox::drop-down { border: none; width: 26px; }
            QComboBox::down-arrow { image: url(:/icon/ui/chevron.svg); width: 14px; height: 14px; }
            QComboBox QAbstractItemView { background-color: #20262E; color: #F0F3F5; border: 1px solid #3C4856; border-radius: 8px; padding: 4px; selection-background-color: #1A73E8; selection-color: #FFFFFF; }
            QComboBox QAbstractItemView::item { min-height: 26px; border-radius: 6px; padding: 4px 8px; }
            QPushButton { background-color: #252D36; color: #DCE6F7; border: 1px solid #2E3F68; border-radius: 8px; padding: 8px 16px; font-weight: bold; font-size: 13px; }
            QPushButton:hover { background-color: #223154; border-color: #3D5488; }
            QPushButton:pressed { background-color: #16213C; }
            QPushButton:focus { outline: none; }
            QPushButton:disabled { background-color: #20262E; color: #61708C; border-color: #394553; }
            QPushButton#stopButton { background-color: #E53935; color: #FFFFFF; border: none; }
            QPushButton#stopButton:hover { background-color: #EF5350; }
            QPushButton#stopButton:pressed { background-color: #C62828; }
            QPushButton#startShareButton { background-color: #22AC4B; color: #FFFFFF; border: none; }
            QPushButton#startShareButton:hover { background-color: #2EC45A; }
            QPushButton#startShareButton:pressed { background-color: #198C3A; }
            QPushButton#shareServerButton { background-color: transparent; color: #27D5E3; border: 1px solid #27D5E3; }
            QPushButton#shareServerButton:hover { background-color: #27D5E3; color: #15191F; }
            QPushButton#shareServerButton:disabled { color: #61708C; border-color: #394553; }
            QPushButton#helpCardButton, QPushButton#helpFooterButton { background-color: transparent; color: #27D5E3; border: 1px solid #27D5E3; }
            QPushButton#helpCardButton:hover, QPushButton#helpFooterButton:hover { background-color: #27D5E3; color: #15191F; }
            QListWidget, QPlainTextEdit { background-color: #1B222A; color: #F0F3F5; border: 1px solid #3C4856; border-radius: 8px; padding: 6px; }
            QListWidget::item { padding: 6px 8px; border-radius: 6px; }
            QListWidget::item:hover { background-color: #20262E; }
            QListWidget::item:selected { background-color: #1A73E8; color: #FFFFFF; }
            QPlainTextEdit { color: #A0AEC0; font-family: Consolas, monospace; font-size: 11px; }
            QPlainTextEdit:focus { border: 1px solid #27D5E3; }
            QSlider::groove:horizontal { height: 6px; background: #394553; border-radius: 3px; }
            QSlider::sub-page:horizontal { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #27D5E3, stop:1 #27D5E3); border-radius: 3px; }
            QSlider::handle:horizontal { background: #FFFFFF; width: 16px; margin: -5px 0; border-radius: 8px; }
            QSlider::handle:horizontal:hover { background: #BFE7FF; }
            QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #3D5488; border-radius: 4px; background-color: #1B222A; }
            QCheckBox::indicator:hover { border-color: #27D5E3; }
            QCheckBox::indicator:checked { background-color: #27D5E3; border-color: #27D5E3; }
            QCheckBox::indicator:disabled { background-color: #20262E; border-color: #394553; }
            QMenu { background-color: #20262E; color: #DCE6F7; border: 1px solid #3C4856; border-radius: 8px; padding: 6px; }
            QMenu::item { padding: 6px 18px; border-radius: 6px; }
            QMenu::item:selected { background-color: #1A73E8; color: #FFFFFF; }
            QMenu::separator { height: 1px; background: #3C4856; margin: 4px 8px; }
            QToolTip { background-color: #20262E; color: #DCE6F7; border: 1px solid #3D5488; border-radius: 6px; padding: 6px 8px; }
            QScrollBar:vertical { background: transparent; width: 12px; margin: 2px; }
            QScrollBar::handle:vertical { background: #3C4856; border-radius: 5px; min-height: 28px; }
            QScrollBar::handle:vertical:hover { background: #3D5488; }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { width: 0; height: 0; }
            QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
            QScrollBar:horizontal { background: transparent; height: 12px; margin: 2px; }
            QScrollBar::handle:horizontal { background: #3C4856; border-radius: 5px; min-width: 28px; }
            QScrollBar::handle:horizontal:hover { background: #3D5488; }
            QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; height: 0; }
            QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
        )");
    }

    return QStringLiteral(R"(
        QMainWindow, QDialog, QMessageBox { background-color: #F3F6FB; }
        QWidget#centralWidget { background-color: #F3F6FB; }
        QWidget#homeTab, QWidget#serverTab, QWidget#clientTab { background-color: #F7FAFE; }
        QScrollArea { background-color: #F7FAFE; border: none; }
        QScrollArea > QWidget > QWidget { background-color: #F7FAFE; }
        QScrollArea QWidget#extraScrollViewport { background-color: #F7FAFE; }
        QScrollArea#extraScrollArea, QWidget#extraScrollViewport, QWidget#extraContent { background-color: #F7FAFE; }
        QGroupBox { background-color: #FFFFFF; color: #172033; border: 1px solid #C9D4E5; border-radius: 10px; margin-top: 12px; padding-top: 16px; padding-bottom: 6px; font-weight: bold; font-size: 13px; }
        QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 12px; padding: 0 4px; color: #006FC9; }
        QWidget#sessionPanel { background-color: #FFFFFF; border: 1px solid #C9D4E5; border-radius: 8px; }
        QGroupBox#statusPanel { margin: 0; padding: 4px; border-radius: 8px; }
        QLabel#metricValue { color: #006FC9; font-size: 18px; font-weight: bold; }
        QGroupBox:disabled { color: #98A4B7; }
        QLabel, QCheckBox { color: #43516A; font-size: 12px; }
        QLabel#homeCaption { color: #172033; font-size: 22px; font-weight: bold; }
        QLabel#pageTitle { color: #172033; font-size: 24px; font-weight: bold; }
        QLabel#stateValue { color: #008F55; font-weight: bold; font-size: 13px; }
        QLabel#addressValue { color: #006FC9; font-weight: bold; }
        QLabel#portValue, QLabel#clientsValue, QLabel#modeValue { color: #172033; font-weight: bold; }
        QLabel#errorValue { color: #C62828; }
        QCheckBox:disabled { color: #98A4B7; }
        QCheckBox#followSystemVolumeCheckbox, QCheckBox#muteLocalAudioCheckbox { color: #172033; padding: 4px 2px; }
        QWidget#footerBar { background-color: #F3F6FB; border-top: 1px solid #C9D4E5; }
        QCheckBox#trayModeCheckbox { color: #172033; font-size: 14px; font-weight: bold; spacing: 10px; padding: 7px 10px; }
        QCheckBox#trayModeCheckbox:hover { color: #008F55; }
        QCheckBox#trayModeCheckbox:disabled { color: #98A4B7; }
        QCheckBox#trayModeCheckbox::indicator { width: 18px; height: 18px; }
        QTabWidget::pane { border: 1px solid #C9D4E5; background-color: #F7FAFE; border-radius: 10px; top: -1px; }
        QTabBar::tab { background-color: transparent; color: #43516A; border: none; border-radius: 8px; padding: 9px 20px; margin-right: 4px; margin-bottom: 4px; font-weight: bold; font-size: 13px; }
        QTabBar::tab:hover { color: #172033; background-color: #E8EEF7; }
        QTabBar::tab:selected { color: #172033; background-color: #F7FAFE; }
        QLineEdit, QComboBox { background-color: #FFFFFF; color: #172033; border: 1px solid #C9D4E5; border-radius: 8px; padding: 6px 10px; font-size: 12px; selection-background-color: #CCE8FF; selection-color: #172033; }
        QLineEdit:hover, QComboBox:hover { border-color: #AEBBD0; }
        QLineEdit:focus, QComboBox:focus { border: 1px solid #006FC9; }
        QLineEdit:disabled, QComboBox:disabled { background-color: #EDF1F7; color: #98A4B7; border-color: #D7DEEA; }
        QComboBox { min-width: 140px; }
        QComboBox::drop-down { border: none; width: 26px; }
            QComboBox::down-arrow { image: url(:/icon/ui/chevron.svg); width: 14px; height: 14px; }
        QComboBox QAbstractItemView { background-color: #FFFFFF; color: #172033; border: 1px solid #C9D4E5; border-radius: 8px; padding: 4px; selection-background-color: #BFE7FF; selection-color: #172033; }
        QComboBox QAbstractItemView::item { min-height: 26px; border-radius: 6px; padding: 4px 8px; }
        QPushButton { background-color: #FFFFFF; color: #243149; border: 1px solid #C9D4E5; border-radius: 8px; padding: 8px 16px; font-weight: bold; font-size: 13px; }
        QPushButton:hover { background-color: #F0F4FA; border-color: #AEBBD0; }
        QPushButton:pressed { background-color: #E2EAF3; }
        QPushButton:focus { outline: none; }
        QPushButton:disabled { background-color: #EDF1F7; color: #98A4B7; border-color: #D7DEEA; }
        QPushButton#stopButton { background-color: #D93A33; color: #FFFFFF; border: none; }
        QPushButton#stopButton:hover { background-color: #E53935; }
        QPushButton#stopButton:pressed { background-color: #B71C1C; }
        QPushButton#startShareButton { background-color: #0FA968; color: #FFFFFF; border: none; }
        QPushButton#startShareButton:hover { background-color: #17BC77; }
        QPushButton#startShareButton:pressed { background-color: #0A8F58; }
        QPushButton#shareServerButton { background-color: transparent; color: #006FC9; border: 1px solid #006FC9; }
        QPushButton#shareServerButton:hover { background-color: #006FC9; color: #FFFFFF; }
        QPushButton#shareServerButton:disabled { color: #98A4B7; border-color: #C9D4E5; }
        QListWidget, QPlainTextEdit { background-color: #FFFFFF; color: #243149; border: 1px solid #C9D4E5; border-radius: 8px; padding: 6px; }
        QListWidget::item { padding: 6px 8px; border-radius: 6px; }
        QListWidget::item:hover { background-color: #F0F4FA; }
        QListWidget::item:selected { background-color: #1A73E8; color: #FFFFFF; }
        QPlainTextEdit { color: #52617A; font-family: Consolas, monospace; font-size: 11px; }
        QPlainTextEdit:focus { border: 1px solid #006FC9; }
        QSlider::groove:horizontal { height: 6px; background: #D7DEEA; border-radius: 3px; }
        QSlider::sub-page:horizontal { background: #0078D4; border-radius: 3px; }
        QSlider::handle:horizontal { background: #FFFFFF; border: 1px solid #AEBBD0; width: 16px; margin: -5px 0; border-radius: 8px; }
        QSlider::handle:horizontal:hover { border: 1px solid #0078D4; }
        QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #AEBBD0; border-radius: 4px; background-color: #FFFFFF; }
        QCheckBox::indicator:hover { border-color: #006FC9; }
        QCheckBox::indicator:checked { background-color: #006FC9; border-color: #006FC9; }
        QCheckBox::indicator:disabled { background-color: #EDF1F7; border-color: #C9D4E5; }
        QMenu { background-color: #FFFFFF; color: #243149; border: 1px solid #C9D4E5; border-radius: 8px; padding: 6px; }
        QMenu::item { padding: 6px 18px; border-radius: 6px; }
        QMenu::item:selected { background-color: #1A73E8; color: #FFFFFF; }
        QMenu::separator { height: 1px; background: #C9D4E5; margin: 4px 8px; }
        QToolTip { background-color: #172033; color: #F3F6FB; border: 1px solid #172033; border-radius: 6px; padding: 6px 8px; }
        QScrollBar:vertical { background: transparent; width: 12px; margin: 2px; }
        QScrollBar::handle:vertical { background: #C9D4E5; border-radius: 5px; min-height: 28px; }
        QScrollBar::handle:vertical:hover { background: #AEBBD0; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { width: 0; height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        QScrollBar:horizontal { background: transparent; height: 12px; margin: 2px; }
        QScrollBar::handle:horizontal { background: #C9D4E5; border-radius: 5px; min-width: 28px; }
        QScrollBar::handle:horizontal:hover { background: #AEBBD0; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; height: 0; }
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
    )");
}

} // namespace shareaudio::gui
