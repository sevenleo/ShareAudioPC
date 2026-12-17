#include "gui/MainWindow.h"
#include "gui/Theme.h"

#include "app/Config.h"
#include "app/StartupConfig.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QEvent>
#include <QIcon>
#include <QFormLayout>
#include <QGroupBox>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSlider>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#ifdef _WIN32
#include <dwmapi.h>
#include <windows.h>
#endif
#include <QVariant>
#include <QWidget>

#include <cmath>
#include <iomanip>
#include <sstream>

namespace shareaudio::gui {
namespace {

QString qstr(const std::string& value)
{
    return QString::fromUtf8(value.data(), static_cast<int>(value.size()));
}

std::string std_str(const QString& value)
{
    QByteArray bytes = value.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

QString detected_mode_label(AudioMode mode)
{
    switch (mode) {
    case AudioMode::Balanced:
        return "Balanced (PCM)";
    case AudioMode::Fast:
        return "Fast (PCM)";
    case AudioMode::Efficient:
        return "Efficient (Opus)";
    }
    return qstr(to_string(mode));
}

QString session_mode_label(SessionMode mode)
{
    switch (mode) {
    case SessionMode::Idle:
        return "Idle";
    case SessionMode::Sharing:
        return "Sharing";
    case SessionMode::Connecting:
        return "Connecting";
    case SessionMode::Listening:
        return "Listening";
    case SessionMode::SharingConnecting:
        return "Sharing + Connecting";
    case SessionMode::SharingListening:
        return "Sharing + Listening";
    }
    return "Idle";
}

QString device_label(const AudioDevice& device)
{
    QString label = qstr(device.name);
    if (device.is_default) {
        label += " (default)";
    }
    if (!device.id.empty()) {
        label += " [" + qstr(device.id) + "]";
    }
    return label;
}

AppConfig load_saved_app_config()
{
    auto loaded = load_config_file(default_config_path());
    if (loaded.ok()) {
        return loaded.value();
    }
    return AppConfig {};
}

void select_combo_data(QComboBox* combo, const QVariant& data)
{
    if (!data.isValid()) {
        return;
    }
    const int index = combo->findData(data);
    if (index >= 0) {
        combo->setCurrentIndex(index);
    }
}

void update_button_style(QPushButton* button, const QString& object_name, const QString& text)
{
    if (button->text() != text) {
        button->setText(text);
    }
    if (button->objectName() != object_name) {
        button->setObjectName(object_name);
        button->style()->unpolish(button);
        button->style()->polish(button);
        button->update();
    }
}

void update_visual_property(QWidget* widget, const char* property, const QVariant& value)
{
    if (widget == nullptr || widget->property(property) == value) {
        return;
    }

    widget->setProperty(property, value);
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , controller_(load_saved_app_config())
{
    build_ui();
    apply_theme();
    refresh_all();
    apply_startup_config();

    refresh_timer_ = new QTimer(this);
    connect(refresh_timer_, &QTimer::timeout, this, [this] {
        refresh_status();
    });
    refresh_timer_->start(300);
}

MainWindow::~MainWindow()
{
    save_config_file(default_config_path(), controller_.config_snapshot());
    controller_.stop();
}

void MainWindow::apply_theme()
{
    setStyleSheet(app_theme_stylesheet(dark_mode_));
    const auto home_captions = findChildren<QLabel*>("homeCaption");
    if (!home_captions.isEmpty()) {
        int title_width = 0;
        for (auto* caption : home_captions) {
            title_width = qMax(title_width, caption->sizeHint().width());
        }
        for (auto* caption : home_captions) {
            caption->setFixedWidth(title_width);
        }
    }
    if (theme_button_) {
        theme_button_->setText(dark_mode_ ? "Light Theme" : "Dark Theme");
    }
    update_native_title_bar();
}

void MainWindow::update_native_title_bar()
{
#ifdef _WIN32
    const BOOL enabled = dark_mode_ ? TRUE : FALSE;
    constexpr DWORD immersive_dark_mode_attribute = 20;
    DwmSetWindowAttribute(
        reinterpret_cast<HWND>(winId()),
        immersive_dark_mode_attribute,
        &enabled,
        sizeof(enabled));
#endif
}

bool MainWindow::should_start_hidden() const
{
    return start_hidden_ && tray_available_;
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!force_exit_ && tray_mode_ && tray_available_) {
        save_config_file(default_config_path(), controller_.config_snapshot());
        hide_to_tray();
        event->ignore();
        return;
    }

    save_config_file(default_config_path(), controller_.config_snapshot());
    controller_.stop();
    event->accept();
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);

    if (event->type() != QEvent::WindowStateChange) {
        return;
    }

    update_tray_actions();
    if (tray_mode_ && tray_available_ && isMinimized()) {
        QTimer::singleShot(0, this, [this] {
            if (tray_mode_ && tray_available_ && isMinimized()) {
                hide_to_tray();
            }
        });
    }
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    update_native_title_bar();
    update_tray_actions();
}

void MainWindow::hideEvent(QHideEvent* event)
{
    QMainWindow::hideEvent(event);
    update_tray_actions();
}

void MainWindow::build_ui()
{
    setWindowTitle("ShareAudioPC");
    setWindowIcon(QIcon(":/icon/logo.png"));
    setMinimumSize(1000, 640);
    resize(1100, 760);

    auto* central = new QWidget(this);
    central->setObjectName("centralWidget");
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // Global Top Status Indicator (Simple - Line 1)
    status_panel_ = new QGroupBox("Connection Status", central);
    status_panel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* status_layout = new QHBoxLayout(status_panel_);
    status_layout->setContentsMargins(12, 8, 12, 8);

    state_label_ = new QLabel("Ready", status_panel_);
    state_label_->setObjectName("stateValue");

    ip_info_label_ = new QLabel("-", status_panel_);
    ip_info_label_->setObjectName("addressValue");

    port_label_ = new QLabel(QString::number(Defaults::tcp_port), status_panel_);
    port_label_->setObjectName("portValue");

    receiver_summary_label_ = new QLabel("-", status_panel_);
    receiver_summary_label_->setObjectName("addressValue");

    error_label_ = new QLabel("-", status_panel_);
    error_label_->setObjectName("errorValue");
    error_label_->setWordWrap(true);

    auto add_status_field = [status_layout, this](const QString& caption, QLabel* value) {
        auto* caption_label = new QLabel(caption, status_panel_);
        caption_label->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        value->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        status_layout->addWidget(caption_label);
        status_layout->addWidget(value);
        status_layout->addSpacing(20);
    };
    add_status_field("State:", state_label_);
    add_status_field("Local IP:", ip_info_label_);
    add_status_field("Port:", port_label_);
    add_status_field("Receiver:", receiver_summary_label_);

    auto* message_caption = new QLabel("Msg:", status_panel_);
    message_caption->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    error_label_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    status_layout->addWidget(message_caption);
    status_layout->addWidget(error_label_);
    status_layout->addStretch(1);

    root->addWidget(status_panel_);

    // --- Primary tab container: Home / Server / Client / Extra ---
    tabs_ = new QTabWidget(central);
    tabs_->setObjectName("mainTabs");
    root->addWidget(tabs_, 1);

    // --- Tab 0: Home — only the two grouped session toggles ---
    auto* home_tab = new QWidget(tabs_);
    home_tab->setObjectName("homeTab");
    auto* home_layout = new QVBoxLayout(home_tab);
    home_layout->setContentsMargins(16, 16, 16, 16);
    home_layout->setSpacing(14);
    home_layout->addStretch(1);

    auto* server_title_label = new QLabel("Transmit Audio:", home_tab);
    server_title_label->setObjectName("homeCaption");

    start_share_button_ = new QPushButton("Start", home_tab);
    start_share_button_->setObjectName("startShareButton");
    start_share_button_->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    start_share_button_->setIconSize(QSize(16, 16));
    start_share_button_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(start_share_button_, &QPushButton::clicked, this, [this] {
        const auto status = controller_.status_snapshot();
        if (status.sharing_active) {
            stop_sharing();
        } else {
            start_sharing();
        }
    });

    auto* client_title_label = new QLabel("Receive Audio:", home_tab);
    client_title_label->setObjectName("homeCaption");

    connect_button_ = new QPushButton("Connect", home_tab);
    connect_button_->setObjectName("startShareButton");
    connect_button_->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    connect_button_->setIconSize(QSize(16, 16));
    connect_button_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(connect_button_, &QPushButton::clicked, this, [this] {
        const auto status = controller_.status_snapshot();
        if (status.receiver_listening || status.receiver_connecting) {
            stop_listening();
        } else {
            start_listening();
        }
    });

    connect_button_->setText("Disconnect");
    const int action_width = 2 * qMax(start_share_button_->sizeHint().width(), connect_button_->sizeHint().width());
    connect_button_->setText("Connect");
    start_share_button_->setFixedWidth(action_width);
    connect_button_->setFixedWidth(action_width);

    auto* home_server_row = new QHBoxLayout();
    home_server_row->addWidget(server_title_label);
    home_server_row->addWidget(start_share_button_);
    home_server_row->addStretch(1);
    home_layout->addLayout(home_server_row);

    auto* home_client_row = new QHBoxLayout();
    home_client_row->addWidget(client_title_label);
    home_client_row->addWidget(connect_button_);
    home_client_row->addStretch(1);
    home_layout->addLayout(home_client_row);

    home_layout->addStretch(1);
    tabs_->addTab(home_tab, "Home");

    // --- Tab 1: Server configuration ---
    auto* server_tab = new QWidget(tabs_);
    server_tab->setObjectName("serverTab");
    auto* server_tab_layout = new QVBoxLayout(server_tab);
    server_tab_layout->setContentsMargins(16, 16, 16, 16);
    server_tab_layout->setSpacing(12);

    mode_combo_ = new QComboBox(server_tab);
    mode_combo_->addItem("Balanced (Recommended)", QVariant::fromValue(static_cast<int>(AudioMode::Balanced)));
    mode_combo_->addItem("Fast (Low Latency)", QVariant::fromValue(static_cast<int>(AudioMode::Fast)));
    mode_combo_->addItem("Efficient (Low Data)", QVariant::fromValue(static_cast<int>(AudioMode::Efficient)));

    capture_combo_ = new QComboBox(server_tab);

    clients_label_ = new QLabel("0", server_tab);
    clients_label_->setObjectName("clientsValue");

    volume_gain_label_ = new QLabel("Current system volume: -", server_tab);
    volume_slider_ = new QSlider(Qt::Horizontal, server_tab);
    volume_slider_->setRange(0, 100);
    volume_slider_->setEnabled(false);

    share_form_ = new QFormLayout();
    share_form_->setSpacing(6);
    share_form_->addRow("AudioMode:", mode_combo_);
    share_form_->addRow("Audio Device:", capture_combo_);
    share_form_->addRow("Clients:", clients_label_);
    share_form_->addRow("Volume:", volume_gain_label_);
    share_form_->addRow("", volume_slider_);
    server_tab_layout->addLayout(share_form_);

#ifdef _WIN32
    follow_system_volume_checkbox_ = new QCheckBox("Follow system volume", server_tab);
    follow_system_volume_checkbox_->setObjectName("followSystemVolumeCheckbox");
    follow_system_volume_checkbox_->setToolTip(
        "Scale transmitted audio using the selected Windows output device master volume.");
    connect(follow_system_volume_checkbox_, &QCheckBox::toggled, this, [this](bool checked) {
        auto result = controller_.set_volume_mode(checked ? VolumeMode::System : VolumeMode::Full);
        if (!result.ok()) {
            const QSignalBlocker blocker(follow_system_volume_checkbox_);
            follow_system_volume_checkbox_->setChecked(!checked);
            return;
        }
        if (checked && mute_local_audio_checkbox_) {
            const QSignalBlocker blocker(mute_local_audio_checkbox_);
            mute_local_audio_checkbox_->setChecked(false);
        }
        save_config_file(default_config_path(), controller_.config_snapshot());
    });
    server_tab_layout->addWidget(follow_system_volume_checkbox_);

    mute_local_audio_checkbox_ = new QCheckBox("Mute local audio", server_tab);
    mute_local_audio_checkbox_->setObjectName("muteLocalAudioCheckbox");
    mute_local_audio_checkbox_->setToolTip(
        "Mute the selected Windows output device while continuing to stream audio to remote clients.");
    connect(mute_local_audio_checkbox_, &QCheckBox::toggled, this, [this](bool checked) {
        const auto result = controller_.set_local_audio_muted(checked);
        if (!result.ok()) {
            const QSignalBlocker blocker(mute_local_audio_checkbox_);
            mute_local_audio_checkbox_->setChecked(!checked);
            show_error(qstr(result.error().message));
            return;
        }
        if (checked && follow_system_volume_checkbox_) {
            const QSignalBlocker blocker(follow_system_volume_checkbox_);
            follow_system_volume_checkbox_->setChecked(false);
        }
        save_config_file(default_config_path(), controller_.config_snapshot());
    });
    server_tab_layout->addWidget(mute_local_audio_checkbox_);
#endif
    server_tab_layout->addStretch(1);
    tabs_->addTab(server_tab, "Server");

    // --- Tab 2: Client configuration ---
    auto* client_tab = new QWidget(tabs_);
    client_tab->setObjectName("clientTab");
    auto* client_tab_layout = new QVBoxLayout(client_tab);
    client_tab_layout->setContentsMargins(16, 16, 16, 16);
    client_tab_layout->setSpacing(12);

    client_tab_layout->addWidget(new QLabel("Transmitter IP:", client_tab));
    host_input_ = new QLineEdit(client_tab);
    host_input_->setPlaceholderText("Transmitter IP (e.g. 192.168.1.50)");
    host_input_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    client_tab_layout->addWidget(host_input_);

    playback_combo_ = new QComboBox(client_tab);

    listen_mode_label_ = new QLabel("-", client_tab);
    listen_mode_label_->setObjectName("modeValue");

    listen_form_ = new QFormLayout();
    listen_form_->setSpacing(6);
    listen_form_->addRow("Audio Speaker:", playback_combo_);
    listen_form_->addRow("Stream Mode:", listen_mode_label_);
    client_tab_layout->addLayout(listen_form_);
    client_tab_layout->addStretch(1);
    tabs_->addTab(client_tab, "Client");

    // --- Tab 3: Extra settings — one scrollable page, three card groups ---
    auto* extra_scroll = new QScrollArea(tabs_);
    extra_scroll->setObjectName("extraScrollArea");
    extra_scroll->viewport()->setObjectName("extraScrollViewport");
    extra_scroll->setWidgetResizable(true);
    auto* extra_content = new QWidget(extra_scroll);
    extra_content->setObjectName("extraContent");
    auto* extra_layout = new QVBoxLayout(extra_content);
    extra_layout->setContentsMargins(16, 16, 16, 16);
    extra_layout->setSpacing(16);

    // General group
    auto* general_box = new QGroupBox("General", extra_content);
    auto* general_layout = new QVBoxLayout(general_box);
    general_layout->setSpacing(12);
    general_layout->setContentsMargins(14, 18, 14, 14);

    // App info card
    auto* info_form = new QFormLayout();
    info_form->setSpacing(8);
    info_form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    info_form->addRow("Application:", new QLabel("ShareAudioPC", general_box));
    info_form->addRow("Version:", new QLabel(SHAREAUDIO_VERSION, general_box));
    info_form->addRow("Default port:", new QLabel(QString::number(Defaults::tcp_port), general_box));
    general_layout->addLayout(info_form);

    // Network card
    general_layout->addWidget(new QLabel("Your Local IP Addresses:", general_box));
    local_ips_list_ = new QListWidget(general_box);
    local_ips_list_->setMinimumHeight(100);
    local_ips_list_->setMaximumHeight(120);
    general_layout->addWidget(local_ips_list_);

    auto* ip_buttons = new QHBoxLayout();
    ip_buttons->setSpacing(8);
    auto* refresh_ips_button = new QPushButton("Refresh IPs", general_box);
    auto* copy_ip_button = new QPushButton("Copy Selected IP", general_box);
    connect(refresh_ips_button, &QPushButton::clicked, this, [this] { refresh_ips(); });
    connect(copy_ip_button, &QPushButton::clicked, this, [this] { copy_selected_ip(); });
    ip_buttons->addWidget(refresh_ips_button);
    ip_buttons->addWidget(copy_ip_button);
    ip_buttons->addStretch(1);
    general_layout->addLayout(ip_buttons);

    auto* refresh_devices_button = new QPushButton("Refresh Devices List", general_box);
    connect(refresh_devices_button, &QPushButton::clicked, this, [this] { refresh_devices(); });
    general_layout->addWidget(refresh_devices_button);

    // Statistics card
    general_layout->addWidget(new QLabel("Session Statistics:", general_box));
    auto* stats_row = new QHBoxLayout();
    stats_row->setSpacing(24);
    bytes_sent_label_ = new QLabel("0", general_box);
    packets_label_ = new QLabel("0", general_box);
    dropped_label_ = new QLabel("0", general_box);
    bytes_received_label_ = new QLabel("0", general_box);
    bytes_played_label_ = new QLabel("0", general_box);
    buffer_label_ = new QLabel("0", general_box);
    underruns_label_ = new QLabel("0", general_box);

    auto* stat_form_l = new QFormLayout();
    stat_form_l->setSpacing(6);
    stat_form_l->addRow("Bytes Sent:", bytes_sent_label_);
    stat_form_l->addRow("Packets Produced:", packets_label_);
    stat_form_l->addRow("Packets Dropped:", dropped_label_);
    stats_row->addLayout(stat_form_l);

    auto* stat_form_r = new QFormLayout();
    stat_form_r->setSpacing(6);
    stat_form_r->addRow("Bytes Received:", bytes_received_label_);
    stat_form_r->addRow("Bytes Played:", bytes_played_label_);
    stat_form_r->addRow("Jitter Buffer Bytes:", buffer_label_);
    stat_form_r->addRow("Playback Underruns:", underruns_label_);
    stats_row->addLayout(stat_form_r);
    stats_row->addStretch(1);
    general_layout->addLayout(stats_row);

    // Log & Diagnostics card
    general_layout->addWidget(new QLabel("System Event Log:", general_box));
    log_view_ = new QPlainTextEdit(general_box);
    log_view_->setReadOnly(true);
    log_view_->setMinimumHeight(140);
    general_layout->addWidget(log_view_);

    auto* diag_buttons = new QHBoxLayout();
    diag_buttons->setSpacing(8);
    auto* copy_diag_button = new QPushButton("Copy Diagnostics", general_box);
    auto* help_button = new QPushButton("Help Guide", general_box);
    help_button->setObjectName("helpCardButton");
    connect(copy_diag_button, &QPushButton::clicked, this, [this] { copy_diagnostics(); });
    connect(help_button, &QPushButton::clicked, this, [this] { show_help(); });
    diag_buttons->addWidget(copy_diag_button);
    diag_buttons->addWidget(help_button);
    diag_buttons->addStretch(1);
    general_layout->addLayout(diag_buttons);

    extra_layout->addWidget(general_box);

    // Client group
    auto* client_box = new QGroupBox("Client", extra_content);
    auto* client_box_layout = new QVBoxLayout(client_box);
    client_box_layout->setSpacing(12);
    client_box_layout->setContentsMargins(14, 18, 14, 14);

    client_box_layout->addWidget(new QLabel("Recent Hosts (Double-click to set):", client_box));
    recent_devices_list_ = new QListWidget(client_box);
    recent_devices_list_->setMinimumHeight(100);
    recent_devices_list_->setMaximumHeight(140);
    connect(recent_devices_list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (item) { host_input_->setText(item->text()); }
    });
    client_box_layout->addWidget(recent_devices_list_);

    client_box_layout->addWidget(new QLabel("Available Output/Playback Speakers:", client_box));
    playback_devices_list_ = new QListWidget(client_box);
    playback_devices_list_->setMinimumHeight(100);
    playback_devices_list_->setMaximumHeight(140);
    client_box_layout->addWidget(playback_devices_list_);
    extra_layout->addWidget(client_box);

    // Server group
    auto* server_box = new QGroupBox("Server", extra_content);
    auto* server_box_layout = new QVBoxLayout(server_box);
    server_box_layout->setSpacing(12);
    server_box_layout->setContentsMargins(14, 18, 14, 14);

    server_box_layout->addWidget(new QLabel("Available Input/Capture Sources:", server_box));
    capture_devices_list_ = new QListWidget(server_box);
    capture_devices_list_->setMinimumHeight(100);
    capture_devices_list_->setMaximumHeight(140);
    server_box_layout->addWidget(capture_devices_list_);
    extra_layout->addWidget(server_box);

    extra_layout->addStretch(1);
    extra_scroll->setWidget(extra_content);
    tabs_->addTab(extra_scroll, "Extra");

    auto* footer_widget = new QWidget(central);
    footer_widget->setObjectName("footerBar");
    footer_widget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* footer_layout = new QHBoxLayout(footer_widget);
    footer_layout->setContentsMargins(8, 4, 8, 0);
    footer_layout->setSpacing(10);
    tray_mode_checkbox_ = new QCheckBox("Minimize to tray", footer_widget);
    tray_mode_checkbox_->setObjectName("trayModeCheckbox");
    tray_mode_checkbox_->setToolTip("Hide the window in the system tray when minimized or closed.");
    connect(tray_mode_checkbox_, &QCheckBox::toggled, this, [this](bool checked) {
        set_tray_mode(checked);
    });
    footer_layout->addWidget(tray_mode_checkbox_);
    footer_layout->addStretch(1);
    footer_layout->addWidget(new QLabel(QStringLiteral("ShareAudioPC v") + SHAREAUDIO_VERSION, footer_widget));

    theme_button_ = new QPushButton("Dark Theme", footer_widget);
    connect(theme_button_, &QPushButton::clicked, this, [this] {
        dark_mode_ = !dark_mode_;
        apply_theme();
    });
    footer_layout->addWidget(theme_button_);

    help_footer_button_ = new QPushButton("Help", footer_widget);
    help_footer_button_->setObjectName("helpFooterButton");
    connect(help_footer_button_, &QPushButton::clicked, this, [this] {
        show_help();
    });
    footer_layout->addWidget(help_footer_button_);
    root->addWidget(footer_widget);

    setCentralWidget(central);

    setup_tray();
}

void MainWindow::setup_tray()
{
    tray_available_ = QSystemTrayIcon::isSystemTrayAvailable();
    if (!tray_available_) {
        if (tray_mode_checkbox_) {
            tray_mode_checkbox_->setEnabled(false);
            tray_mode_checkbox_->setToolTip("System tray is not available.");
        }
        return;
    }

    tray_icon_ = new QSystemTrayIcon(QIcon(":/icon/logo.png"), this);
    tray_icon_->setToolTip("ShareAudioPC");

    tray_menu_ = new QMenu(this);
    toggle_window_action_ = tray_menu_->addAction("Show Window");
    connect(toggle_window_action_, &QAction::triggered, this, [this] {
        toggle_window_visibility();
    });

    tray_mode_action_ = tray_menu_->addAction("Minimize to tray");
    tray_mode_action_->setCheckable(true);
    connect(tray_mode_action_, &QAction::toggled, this, [this](bool checked) {
        set_tray_mode(checked);
    });

    tray_menu_->addSeparator();
    exit_action_ = tray_menu_->addAction("Exit");
    connect(exit_action_, &QAction::triggered, this, [this] {
        exit_from_tray();
    });

    tray_icon_->setContextMenu(tray_menu_);
    connect(tray_icon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            show_from_tray();
        }
    });

    tray_icon_->show();
    update_tray_actions();
}

void MainWindow::set_tray_mode(bool enabled)
{
    tray_mode_ = enabled && tray_available_;

    if (tray_mode_checkbox_ && tray_mode_checkbox_->isChecked() != tray_mode_) {
        const QSignalBlocker blocker(tray_mode_checkbox_);
        tray_mode_checkbox_->setChecked(tray_mode_);
    }
    if (tray_mode_action_ && tray_mode_action_->isChecked() != tray_mode_) {
        const QSignalBlocker blocker(tray_mode_action_);
        tray_mode_action_->setChecked(tray_mode_);
    }

    update_tray_actions();
}

void MainWindow::show_from_tray()
{
    showNormal();
    raise();
    activateWindow();
    update_tray_actions();
}

void MainWindow::hide_to_tray()
{
    if (!tray_available_) {
        return;
    }

    hide();
    update_tray_actions();
}

void MainWindow::toggle_window_visibility()
{
    if (isVisible() && !isMinimized()) {
        hide_to_tray();
    } else {
        show_from_tray();
    }
}

void MainWindow::exit_from_tray()
{
    force_exit_ = true;
    close();
    QApplication::quit();
}

void MainWindow::update_tray_actions()
{
    if (!tray_available_) {
        return;
    }

    if (toggle_window_action_) {
        toggle_window_action_->setText(isVisible() && !isMinimized() ? "Hide Window" : "Show Window");
    }
    if (tray_icon_) {
        const auto status = controller_.status_snapshot();
        tray_icon_->setToolTip(QStringLiteral("ShareAudioPC - ") + session_mode_label(status.mode));
    }
}

void MainWindow::refresh_all()
{
    refresh_ips();
    refresh_devices();
    const auto config = controller_.config_snapshot();
    select_combo_data(mode_combo_, QVariant::fromValue(static_cast<int>(config.transmitter.mode)));
    if (follow_system_volume_checkbox_) {
        const QSignalBlocker blocker(follow_system_volume_checkbox_);
        follow_system_volume_checkbox_->setChecked(config.transmitter.volume_mode == VolumeMode::System);
    }
    if (!config.receiver.host.empty()) {
        host_input_->setText(qstr(config.receiver.host));
    }
    refresh_recent_devices();
    refresh_status();
}

void MainWindow::refresh_status()
{
    const auto status = controller_.status_snapshot();
    const bool sharing = status.sharing_active;
    const bool listening = status.receiver_listening || status.receiver_connecting;

    QString state_tone = "idle";
    if (sharing && listening) {
        state_tone = "combined";
    } else if (sharing) {
        state_tone = "sharing";
    } else if (status.receiver_connecting) {
        state_tone = "connecting";
    } else if (status.receiver_listening) {
        state_tone = "listening";
    } else if (!status.last_error.empty()) {
        state_tone = "error";
    }
    const bool has_error = !status.last_error.empty();

    update_visual_property(status_panel_, "stateTone", state_tone);
    update_visual_property(state_label_, "tone", state_tone);
    update_visual_property(error_label_, "hasError", has_error);
    error_label_->setVisible(has_error);

    state_label_->setText(session_mode_label(status.mode));
    port_label_->setText(QString::number(status.port));

    // Format IP info label depending on the mode initiated
    auto local_ip_summary = [this]() {
        QString ips_str;
        const auto ips = controller_.list_local_ips();
        if (!ips.empty()) {
            ips_str = qstr(ips.front());
            if (ips.size() > 1) {
                ips_str += QString(" (+%1 more)").arg(ips.size() - 1);
            }
        } else {
            ips_str = "No IP found";
        }
        return ips_str;
    };

    ip_info_label_->setText(local_ip_summary());
    if (listening) {
        const QString suffix = status.receiver_connecting ? " (Connecting)" : " (Listening)";
        receiver_summary_label_->setText(qstr(status.host) + suffix);
    } else {
        receiver_summary_label_->setText("-");
    }

    error_label_->setText(status.last_error.empty() ? "-" : qstr(status.last_error));
    clients_label_->setText(QString("%1 client%2 connected")
                                .arg(status.connected_clients)
                                .arg(status.connected_clients == 1 ? "" : "s"));
    bytes_sent_label_->setText(QString::number(status.bytes_sent));
    packets_label_->setText(QString::number(status.packets_produced));
    dropped_label_->setText(QString::number(status.dropped_packets));
    listen_mode_label_->setText(status.has_detected_mode ? detected_mode_label(status.detected_mode) : "-");
    bytes_received_label_->setText(QString::number(status.bytes_received));
    bytes_played_label_->setText(QString::number(status.bytes_played));
    buffer_label_->setText(QString::number(status.jitter_buffer_depth));
    underruns_label_->setText(QString::number(status.underruns));
    update_visual_property(listen_mode_label_, "active", status.has_detected_mode);
    if (volume_gain_label_ && volume_slider_) {
        const int gain_percent = qBound(0, static_cast<int>(std::round(status.system_volume_gain * 100.0)), 100);
        volume_gain_label_->setText(QString("Current system volume: %1%").arg(gain_percent));
        volume_slider_->setValue(gain_percent);
    }
    if (mute_local_audio_checkbox_) {
        const QSignalBlocker blocker(mute_local_audio_checkbox_);
        mute_local_audio_checkbox_->setChecked(status.mute_local_audio_requested);
    }

    // Server button toggle state and text
    if (sharing) {
        update_button_style(start_share_button_, "stopButton", "Stop");
        start_share_button_->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    } else {
        update_button_style(start_share_button_, "startShareButton", "Start");
        start_share_button_->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    }

    // Client button toggle state and text
    if (listening) {
        update_button_style(connect_button_, "stopButton", "Disconnect");
        connect_button_->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    } else {
        update_button_style(connect_button_, "startShareButton", "Connect");
        connect_button_->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    }

    start_share_button_->setEnabled(true);
    connect_button_->setEnabled(true);
    mode_combo_->setEnabled(!sharing);
    capture_combo_->setEnabled(!sharing);
    if (follow_system_volume_checkbox_) {
        follow_system_volume_checkbox_->setEnabled(true);
    }
    if (mute_local_audio_checkbox_) {
        mute_local_audio_checkbox_->setEnabled(true);
    }
    playback_combo_->setEnabled(!listening);
    host_input_->setEnabled(!listening);

    QString logs;
    for (const auto& event : status.log_events) {
        logs += qstr(event) + "\n";
    }
    if (log_view_->toPlainText() != logs) {
        log_view_->setPlainText(logs);
    }
    refresh_recent_devices();
    update_tray_actions();
}

void MainWindow::refresh_ips()
{
    local_ips_list_->clear();
    for (const auto& ip : controller_.list_local_ips()) {
        local_ips_list_->addItem(qstr(ip));
    }
}

void MainWindow::refresh_devices()
{
    capture_combo_->clear();
    playback_combo_->clear();
    capture_devices_list_->clear();
    playback_devices_list_->clear();

    for (const auto& device : controller_.list_capture_devices()) {
        capture_combo_->addItem(device_label(device), qstr(device.id));
        capture_devices_list_->addItem(device_label(device));
    }
    for (const auto& device : controller_.list_playback_devices()) {
        playback_combo_->addItem(device_label(device), qstr(device.id));
        playback_devices_list_->addItem(device_label(device));
    }

    const auto config = controller_.config_snapshot();

    // Find the default capture device
    std::string default_capture_id;
    for (const auto& device : controller_.list_capture_devices()) {
        if (device.is_default) {
            default_capture_id = device.id;
            break;
        }
    }

    // Find the default playback device
    std::string default_playback_id;
    for (const auto& device : controller_.list_playback_devices()) {
        if (device.is_default) {
            default_playback_id = device.id;
            break;
        }
    }

    // Use saved device from config if present, otherwise select the default device
    std::string select_capture = config.transmitter.capture_device_id.empty() ? default_capture_id : config.transmitter.capture_device_id;
    std::string select_playback = config.receiver.playback_device_id.empty() ? default_playback_id : config.receiver.playback_device_id;

    if (select_capture.empty() && !controller_.list_capture_devices().empty()) {
        select_capture = controller_.list_capture_devices().front().id;
    }
    if (select_playback.empty() && !controller_.list_playback_devices().empty()) {
        select_playback = controller_.list_playback_devices().front().id;
    }

    select_combo_data(capture_combo_, qstr(select_capture));
    select_combo_data(playback_combo_, qstr(select_playback));

    // Highlight the defaults/saved selections in the lists as well
    for (int i = 0; i < capture_combo_->count(); ++i) {
        if (capture_combo_->itemData(i).toString() == qstr(select_capture)) {
            capture_devices_list_->setCurrentRow(i);
            break;
        }
    }
    for (int i = 0; i < playback_combo_->count(); ++i) {
        if (playback_combo_->itemData(i).toString() == qstr(select_playback)) {
            playback_devices_list_->setCurrentRow(i);
            break;
        }
    }
}

void MainWindow::refresh_recent_devices()
{
    const auto entries = controller_.recent_devices();
    if (recent_devices_list_->count() == static_cast<int>(entries.size())) {
        bool unchanged = true;
        for (int i = 0; i < recent_devices_list_->count(); ++i) {
            if (recent_devices_list_->item(i)->text() != qstr(entries[static_cast<std::size_t>(i)])) {
                unchanged = false;
                break;
            }
        }
        if (unchanged) {
            return;
        }
    }

    recent_devices_list_->clear();
    for (const auto& entry : entries) {
        recent_devices_list_->addItem(qstr(entry));
    }
}

void MainWindow::start_sharing()
{
    const auto selected = static_cast<AudioMode>(mode_combo_->currentData().toInt());
    const auto device_id = std_str(capture_combo_->currentData().toString());
    const VolumeMode volume_mode = follow_system_volume_checkbox_ != nullptr
        ? (follow_system_volume_checkbox_->isChecked() ? VolumeMode::System : VolumeMode::Full)
        : controller_.config_snapshot().transmitter.volume_mode;
    auto result = controller_.start_sharing(selected, device_id, volume_mode);
    if (!result.ok()) {
        show_error(qstr(result.error().message));
    } else {
        save_config_file(default_config_path(), controller_.config_snapshot());
    }
    refresh_status();
}

void MainWindow::start_listening()
{
    const QString host = host_input_->text().trimmed();
    if (host.isEmpty()) {
        show_error("Host/IP is required.");
        return;
    }
    const auto device_id = std_str(playback_combo_->currentData().toString());
    auto result = controller_.start_listening(std_str(host), device_id);
    if (!result.ok()) {
        show_error(qstr(result.error().message));
    } else {
        save_config_file(default_config_path(), controller_.config_snapshot());
    }
    refresh_status();
}

void MainWindow::stop_sharing()
{
    controller_.stop_sharing();
    save_config_file(default_config_path(), controller_.config_snapshot());
    refresh_status();
}

void MainWindow::stop_listening()
{
    controller_.stop_listening();
    save_config_file(default_config_path(), controller_.config_snapshot());
    refresh_status();
}

void MainWindow::stop_session()
{
    controller_.stop();
    save_config_file(default_config_path(), controller_.config_snapshot());
    refresh_status();
}

void MainWindow::copy_selected_ip()
{
    const auto* item = local_ips_list_->currentItem();
    if (item) {
        QApplication::clipboard()->setText(item->text());
    }
}

void MainWindow::copy_diagnostics()
{
    QApplication::clipboard()->setText(diagnostics_text());
}

void MainWindow::show_help()
{
    QMessageBox help_box(QMessageBox::Information, "ShareAudioPC Help", {}, QMessageBox::Ok, this);
    help_box.setStyleSheet(app_theme_stylesheet(dark_mode_));
    help_box.setTextFormat(Qt::RichText);
    help_box.setTextInteractionFlags(Qt::TextBrowserInteraction);
    help_box.setText(
        "For guides, updates, and support, visit "
        "<a href=\"https://github.com/sevenleo/ShareAudioPC/\">github.com/sevenleo/ShareAudioPC</a>.");
    for (auto* label : help_box.findChildren<QLabel*>()) {
        if (label->text().contains("github.com/sevenleo/ShareAudioPC")) {
            label->setOpenExternalLinks(true);
        }
    }
    help_box.exec();
}

void MainWindow::show_error(const QString& message)
{
    error_label_->setText(message);
    QMessageBox::warning(this, "ShareAudioPC", message);
}

QString MainWindow::diagnostics_text() const
{
    const auto status = controller_.status_snapshot();
    std::ostringstream out;
    out << "ShareAudioPC " << SHAREAUDIO_VERSION << "\n";
    out << "state=" << to_string(status.mode) << "\n";
    out << "sharing_active=" << (status.sharing_active ? "true" : "false") << "\n";
    out << "receiver_connecting=" << (status.receiver_connecting ? "true" : "false") << "\n";
    out << "receiver_listening=" << (status.receiver_listening ? "true" : "false") << "\n";
    out << "port=" << status.port << "\n";
    out << "selected_mode=" << to_string(status.selected_mode) << "\n";
    out << "volume_mode=" << to_string(status.volume_mode) << "\n";
    out << "system_volume_gain=" << std::fixed << std::setprecision(4) << status.system_volume_gain << "\n";
    out << "system_volume_tracking=" << to_string(status.system_volume_tracking) << "\n";
    out << "mute_local_audio_requested=" << (status.mute_local_audio_requested ? "true" : "false") << "\n";
    out << "local_audio_muted=" << (status.local_audio_muted ? "true" : "false") << "\n";
    out << "detected_mode=" << (status.has_detected_mode ? to_string(status.detected_mode) : "-") << "\n";
    out << "host=" << status.host << "\n";
    out << "connected_clients=" << status.connected_clients << "\n";
    out << "bytes_sent=" << status.bytes_sent << "\n";
    out << "bytes_received=" << status.bytes_received << "\n";
    out << "bytes_played=" << status.bytes_played << "\n";
    out << "dropped_packets=" << status.dropped_packets << "\n";
    out << "underruns=" << status.underruns << "\n";
    out << "last_error=" << status.last_error << "\n";
    out << "local_ips=";
    for (const auto& ip : controller_.list_local_ips()) {
        out << ip << " ";
    }
    out << "\nlogs:\n";
    for (const auto& event : status.log_events) {
        out << "- " << event << "\n";
    }
    return qstr(out.str());
}

void MainWindow::apply_startup_config()
{
    auto cfg_result = load_default_startup_config();
    if (!cfg_result.ok()) {
        return; // File doesn't exist or unreadable — silently skip
    }

    const auto& cfg = cfg_result.value();

    dark_mode_ = cfg.is_dark_theme();
    apply_theme();

    set_tray_mode(cfg.traymode || cfg.startintray);
    start_hidden_ = cfg.startintray && tray_mode_ && tray_available_;

    // Pre-fill GUI fields regardless of AUTOSTART
    if (cfg.has_audio_mode()) {
        auto parsed = cfg.parsed_audio_mode();
        if (parsed) {
            select_combo_data(mode_combo_, QVariant::fromValue(static_cast<int>(*parsed)));
        }
    }
    if (cfg.has_volume_mode()) {
        auto parsed = cfg.parsed_volume_mode();
        if (parsed) {
            (void)controller_.set_volume_mode(*parsed);
            if (follow_system_volume_checkbox_) {
                const QSignalBlocker blocker(follow_system_volume_checkbox_);
                follow_system_volume_checkbox_->setChecked(*parsed == VolumeMode::System);
            }
        }
    }
    if (mute_local_audio_checkbox_) {
        (void)controller_.set_local_audio_muted(cfg.mute_local_audio);
        const QSignalBlocker blocker(mute_local_audio_checkbox_);
        mute_local_audio_checkbox_->setChecked(cfg.mute_local_audio);
        if (cfg.mute_local_audio && follow_system_volume_checkbox_) {
            const QSignalBlocker follow_blocker(follow_system_volume_checkbox_);
            follow_system_volume_checkbox_->setChecked(false);
        }
    }
    if (cfg.has_device_id()) {
        select_combo_data(capture_combo_, qstr(cfg.device_id));
    }
    if (cfg.has_playback_device_id()) {
        select_combo_data(playback_combo_, qstr(cfg.playback_device_id));
    }
    if (cfg.has_server_ip()) {
        host_input_->setText(qstr(cfg.server_ip));
    }

    // Auto-start only if AUTOSTART=true
    if (!cfg.autostart) {
        return;
    }

    // Validate before auto-starting
    if (!cfg.has_mode()) {
        // MODE missing — skip autostart, open normally
        return;
    }

    if ((cfg.is_client() || cfg.is_both()) && !cfg.has_server_ip()) {
        // Client/both mode without SERVER_IP — skip autostart, open normally
        return;
    }

    // Defer auto-start until after the event loop starts so the window is fully visible
    if (cfg.is_server()) {
        QTimer::singleShot(200, this, [this] {
            start_sharing();
        });
    } else if (cfg.is_client()) {
        QTimer::singleShot(200, this, [this] {
            start_listening();
        });
    } else if (cfg.is_both()) {
        QTimer::singleShot(200, this, [this] {
            start_sharing();
            start_listening();
        });
    }
}

} // namespace shareaudio::gui
