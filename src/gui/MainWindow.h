#pragma once

#include "app/SessionController.h"

#include <QMainWindow>

class QCloseEvent;
class QAction;
class QCheckBox;
class QComboBox;
class QEvent;
class QFormLayout;
class QGroupBox;
class QHideEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QShowEvent;
class QSlider;
class QSystemTrayIcon;
class QTabWidget;
class QTimer;

namespace shareaudio::gui {

class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] bool should_start_hidden() const;

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void build_ui();
    void apply_theme();
    void update_native_title_bar();
    void setup_tray();
    void set_tray_mode(bool enabled);
    void show_from_tray();
    void hide_to_tray();
    void toggle_window_visibility();
    void exit_from_tray();
    void update_tray_actions();
    void refresh_all();
    void refresh_status();
    void refresh_ips();
    void refresh_devices();
    void refresh_recent_devices();
    void start_sharing();
    void start_listening();
    void stop_sharing();
    void stop_listening();
    void stop_session();
    void copy_selected_ip();
    void share_server();
    void copy_diagnostics();
    void show_help();
    void show_error(const QString& message);
    void apply_startup_config();
    void save_profile();
    void import_profile();
    void export_profile();
    void write_profile(const QString& path);
    QString diagnostics_text() const;

    SessionController controller_;
    QTimer* refresh_timer_ {};

    QLabel* state_label_ {};
    QLabel* port_label_ {};
    QLabel* error_label_ {};
    QLabel* ip_info_label_ {};
    QLabel* receiver_summary_label_ {};
    QLabel* clients_label_ {};
    QLabel* bytes_sent_label_ {};
    QLabel* packets_label_ {};
    QLabel* dropped_label_ {};
    QLabel* listen_mode_label_ {};
    QLabel* bytes_received_label_ {};
    QLabel* bytes_played_label_ {};
    QLabel* buffer_label_ {};
    QLabel* underruns_label_ {};
    QLabel* volume_gain_label_ {};
    QLabel* home_server_state_ {};
    QLabel* home_client_state_ {};

    QComboBox* mode_combo_ {};
    QComboBox* capture_combo_ {};
    QComboBox* playback_combo_ {};
    QPushButton* theme_button_ {};
    QLineEdit* host_input_ {};
    QLineEdit* home_host_input_ {};
    QComboBox* local_ips_combo_ {};
    QComboBox* capture_devices_combo_ {};
    QComboBox* playback_devices_combo_ {};
    QComboBox* recent_hosts_combo_ {};
    QPlainTextEdit* log_view_ {};
    QGroupBox* status_panel_ {};
    QCheckBox* tray_mode_checkbox_ {};
    QCheckBox* follow_system_volume_checkbox_ {};
    QCheckBox* mute_local_audio_checkbox_ {};
    QCheckBox* profile_autostart_checkbox_ {};
    QCheckBox* profile_start_in_tray_checkbox_ {};
    QComboBox* profile_startup_mode_combo_ {};

    QPushButton* start_share_button_ {};
    QPushButton* connect_button_ {};
    QPushButton* server_action_button_ {};
    QPushButton* share_server_button_ {};
    QPushButton* client_action_button_ {};
    QPushButton* help_footer_button_ {};
    QSlider* volume_slider_ {};
    QTabWidget* tabs_ {};
    QFormLayout* share_form_ {};
    QFormLayout* listen_form_ {};
    QSystemTrayIcon* tray_icon_ {};
    QMenu* tray_menu_ {};
    QAction* toggle_window_action_ {};
    QAction* tray_mode_action_ {};
    QAction* exit_action_ {};
    bool tray_available_ { false };
    bool dark_mode_ { false };
    bool tray_mode_ { false };
    bool start_hidden_ { false };
    bool force_exit_ { false };
};

} // namespace shareaudio::gui
