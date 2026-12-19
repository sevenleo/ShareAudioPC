#include "gui/MainWindow.h"
#include "gui/Theme.h"

#include "app/Config.h"
#include "app/SingleInstance.h"
#include "app/StartupConfig.h"
#include "qrcodegen.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QEvent>
#include <QFileDialog>
#include <QImage>
#include <QInputDialog>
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
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSlider>
#include <QStringList>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#ifdef _WIN32
#include <dwmapi.h>
#include <windows.h>
#endif
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <vector>

namespace shareaudio::gui {
namespace {

QString qstr(const std::string& value)
{
    const auto text = QString::fromUtf8(value.data(), static_cast<int>(value.size()));
#ifdef _WIN32
    if (text.contains(QChar::ReplacementCharacter)) {
        return QString::fromLocal8Bit(value.data(), static_cast<int>(value.size()));
    }
#endif
    return text;
}

QIcon ui_icon(const char* name)
{
    return QIcon(QStringLiteral(":/icon/ui/") + QString::fromLatin1(name) + QStringLiteral(".svg"));
}

QImage qr_image(const QString& value)
{
    const QByteArray utf8 = value.toUtf8();
    const auto qr = qrcodegen::QrCode::encodeText(utf8.constData(), qrcodegen::QrCode::Ecc::MEDIUM);
    constexpr int quiet_zone = 4;
    constexpr int pixels_per_module = 8;
    const int image_modules = qr.getSize() + quiet_zone * 2;
    QImage image(image_modules * pixels_per_module, image_modules * pixels_per_module, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    for (int y = 0; y < qr.getSize(); ++y) {
        for (int x = 0; x < qr.getSize(); ++x) {
            if (qr.getModule(x, y)) {
                painter.drawRect((x + quiet_zone) * pixels_per_module, (y + quiet_zone) * pixels_per_module,
                    pixels_per_module, pixels_per_module);
            }
        }
    }
    return image;
}

QLabel* icon_label(const char* name, int size, QWidget* parent)
{
    auto* label = new QLabel(parent);
    label->setPixmap(ui_icon(name).pixmap(size, size));
    label->setFixedSize(size, size);
    return label;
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

std::filesystem::path filesystem_path(const QString& path)
{
#ifdef _WIN32
    return std::filesystem::path(path.toStdWString());
#else
    return std::filesystem::u8path(path.toUtf8().constData());
#endif
}

QString qstring_path(const std::filesystem::path& path)
{
#ifdef _WIN32
    return QString::fromStdWString(path.wstring());
#else
    return QString::fromUtf8(path.string().c_str());
#endif
}

bool validate_profile(const StartupConfig& config, QString& error)
{
    if (!config.has_properties) {
        error = "The selected file does not contain ShareAudio configuration properties.";
        return false;
    }
    if (config.has_invalid_values) {
        error = "The profile contains an invalid boolean value.";
        return false;
    }
    if (!config.theme.empty() && config.theme != "light" && config.theme != "dark") {
        error = "THEME must be light or dark.";
        return false;
    }
    if (!config.mode.empty() && !config.is_server() && !config.is_client() && !config.is_both()) {
        error = "MODE must be server, client, or both.";
        return false;
    }
    if (config.has_audio_mode() && !config.parsed_audio_mode()) {
        error = "AUDIO_MODE must be balanced, fast, or efficient.";
        return false;
    }
    if (config.has_volume_mode() && !config.parsed_volume_mode()) {
        error = "VOLUME_MODE must be full or system.";
        return false;
    }
    if (config.autostart && !config.has_mode()) {
        error = "Choose a startup mode before enabling automatic startup.";
        return false;
    }
    if (config.autostart && (config.is_client() || config.is_both()) && !config.has_server_ip()) {
        error = "SERVER_IP is required for automatic Client or Both startup.";
        return false;
    }
    return true;
}

bool write_profile_file(const QString& path, const StartupConfig& config, QString& error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        error = file.errorString();
        return false;
    }

    const QByteArray contents = QByteArray::fromStdString(serialize_startup_config(config));
    if (file.write(contents) != contents.size()) {
        error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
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
        if (instance_stop_requested()) {
            exit_from_tray();
            return;
        }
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
    status_panel_ = new QGroupBox(central);
    status_panel_->setObjectName("statusPanel");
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

    auto add_status_field = [status_layout, this](const char* icon, const QString& caption, QLabel* value) {
        status_layout->addWidget(icon_label(icon, 20, status_panel_));
        auto* caption_label = new QLabel(caption, status_panel_);
        caption_label->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        value->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        status_layout->addWidget(caption_label);
        status_layout->addWidget(value);
        status_layout->addSpacing(20);
    };
    add_status_field("network", "State:", state_label_);
    add_status_field("client", "Local IP:", ip_info_label_);
    add_status_field("server", "Port:", port_label_);
    add_status_field("link", "Receiver:", receiver_summary_label_);

    auto* message_caption = new QLabel("Msg:", status_panel_);
    message_caption->setObjectName("errorCaption");
    message_caption->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    error_label_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    status_layout->addStretch(1);

    root->addWidget(status_panel_);
    auto* error_row = new QHBoxLayout();
    error_row->addWidget(message_caption);
    error_row->addWidget(error_label_, 1);
    root->addLayout(error_row);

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

    auto* server_title_label = new QLabel("Server", home_tab);
    server_title_label->setObjectName("homeCaption");

    start_share_button_ = new QPushButton("Start", home_tab);
    start_share_button_->setObjectName("startShareButton");
    start_share_button_->setIcon(ui_icon("play-white"));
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

    auto* client_title_label = new QLabel("Client", home_tab);
    client_title_label->setObjectName("homeCaption");

    connect_button_ = new QPushButton("Connect", home_tab);
    connect_button_->setObjectName("startShareButton");
    connect_button_->setIcon(ui_icon("link-white"));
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
    start_share_button_->setMinimumWidth(action_width);
    connect_button_->setMinimumWidth(action_width);
    start_share_button_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect_button_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    start_share_button_->setMinimumHeight(48);
    connect_button_->setMinimumHeight(48);

    auto* home_server = new QGroupBox(home_tab);
    auto* home_server_layout = new QVBoxLayout(home_server);
    home_server_layout->setContentsMargins(24, 24, 24, 24);
    home_server_layout->addWidget(icon_label("server", 40, home_server));
    home_server_layout->addWidget(server_title_label);
    home_server_layout->addWidget(new QLabel("Share this computer's audio", home_server));
    home_server_state_ = new QLabel("Idle", home_server);
    home_server_layout->addWidget(home_server_state_);
    home_server_layout->addStretch();
    home_server_layout->addWidget(start_share_button_);
    auto* home_client = new QGroupBox(home_tab);
    auto* home_client_layout = new QVBoxLayout(home_client);
    home_client_layout->setContentsMargins(24, 24, 24, 24);
    home_client_layout->addWidget(icon_label("client", 40, home_client));
    home_client_layout->addWidget(client_title_label);
    home_client_layout->addWidget(new QLabel("Listen to another computer", home_client));
    home_client_state_ = new QLabel("Idle", home_client);
    home_client_layout->addWidget(home_client_state_);
    home_client_layout->addStretch();
    home_host_input_ = new QLineEdit(home_client);
    home_host_input_->setPlaceholderText("Transmitter IP");
    home_client_layout->addWidget(home_host_input_);
    home_client_layout->addWidget(connect_button_);
    auto* home_row = new QHBoxLayout();
    home_row->addWidget(home_server, 1);
    home_row->addWidget(home_client, 1);
    home_layout->addLayout(home_row);

    home_layout->addStretch(1);
    tabs_->addTab(home_tab, ui_icon("home"), "Home");

    // --- Tab 1: Server configuration ---
    auto* server_tab = new QWidget(tabs_);
    server_tab->setObjectName("serverTab");
    auto* server_tab_layout = new QVBoxLayout(server_tab);
    server_tab_layout->setContentsMargins(16, 16, 16, 16);
    server_tab_layout->setSpacing(12);
    auto* server_title = new QLabel("Server", server_tab);
    server_title->setObjectName("pageTitle");
    server_tab_layout->addWidget(icon_label("server", 36, server_tab), 0, Qt::AlignHCenter);
    server_tab_layout->addWidget(server_title, 0, Qt::AlignHCenter);
    auto* server_description = new QLabel("Share audio from this computer", server_tab);
    server_tab_layout->addWidget(server_description, 0, Qt::AlignHCenter);
    auto* server_panel = new QWidget(server_tab);
    server_panel->setObjectName("sessionPanel");
    server_panel->setMinimumWidth(560);
    server_panel->setMaximumWidth(620);
    auto* server_panel_layout = new QVBoxLayout(server_panel);

    mode_combo_ = new QComboBox(server_tab);
    mode_combo_->addItem("Balanced", QVariant::fromValue(static_cast<int>(AudioMode::Balanced)));
    mode_combo_->addItem("Fast (Recommended)", QVariant::fromValue(static_cast<int>(AudioMode::Fast)));
    mode_combo_->addItem("Efficient (Low Data)", QVariant::fromValue(static_cast<int>(AudioMode::Efficient)));
    connect(mode_combo_, &QComboBox::activated, this, [this](int) {
        const auto selected = static_cast<AudioMode>(mode_combo_->currentData().toInt());
        const auto result = controller_.set_audio_mode(selected);
        if (!result.ok()) {
            const QSignalBlocker blocker(mode_combo_);
            select_combo_data(mode_combo_, QVariant::fromValue(static_cast<int>(controller_.config_snapshot().transmitter.mode)));
            show_error(qstr(result.error().message));
        } else {
            save_config_file(default_config_path(), controller_.config_snapshot());
        }
        refresh_status();
    });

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
    server_panel_layout->addLayout(share_form_);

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
    server_panel_layout->addWidget(follow_system_volume_checkbox_);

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
    server_panel_layout->addWidget(mute_local_audio_checkbox_);
#endif
    server_tab_layout->addStretch(1);
    server_tab_layout->addWidget(server_panel, 0, Qt::AlignHCenter);
    server_action_button_ = new QPushButton("Start", server_tab);
    server_action_button_->setIcon(ui_icon("play-white"));
    server_action_button_->setMinimumSize(action_width, 48);
    connect(server_action_button_, &QPushButton::clicked, start_share_button_, &QPushButton::click);
    share_server_button_ = new QPushButton("Share", server_tab);
    share_server_button_->setObjectName("shareServerButton");
    share_server_button_->setIcon(ui_icon("share"));
    share_server_button_->setIconSize(QSize(16, 16));
    share_server_button_->setMinimumSize(128, 48);
    share_server_button_->setToolTip("Copy or show the address for this server");
    connect(share_server_button_, &QPushButton::clicked, this, [this] { share_server(); });
    auto* server_actions = new QHBoxLayout();
    server_actions->setSpacing(10);
    server_actions->addStretch();
    server_actions->addWidget(server_action_button_);
    server_actions->addWidget(share_server_button_);
    server_actions->addStretch();
    server_tab_layout->addLayout(server_actions);
    server_tab_layout->addStretch(1);
    tabs_->addTab(server_tab, ui_icon("server"), "Server");

    // --- Tab 2: Client configuration ---
    auto* client_tab = new QWidget(tabs_);
    client_tab->setObjectName("clientTab");
    auto* client_tab_layout = new QVBoxLayout(client_tab);
    client_tab_layout->setContentsMargins(16, 16, 16, 16);
    client_tab_layout->setSpacing(12);
    auto* client_title = new QLabel("Client", client_tab);
    client_title->setObjectName("pageTitle");
    client_tab_layout->addWidget(icon_label("client", 36, client_tab), 0, Qt::AlignHCenter);
    client_tab_layout->addWidget(client_title, 0, Qt::AlignHCenter);
    client_tab_layout->addWidget(new QLabel("Listen to audio from another computer", client_tab), 0, Qt::AlignHCenter);
    auto* client_panel = new QWidget(client_tab);
    client_panel->setObjectName("sessionPanel");
    client_panel->setMinimumWidth(560);
    client_panel->setMaximumWidth(620);
    auto* client_panel_layout = new QVBoxLayout(client_panel);
    client_panel_layout->addWidget(new QLabel("Transmitter IP:", client_tab));
    host_input_ = new QLineEdit(client_tab);
    host_input_->setPlaceholderText("Transmitter IP (e.g. 192.168.1.50)");
    host_input_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    client_panel_layout->addWidget(host_input_);
    connect(home_host_input_, &QLineEdit::textChanged, host_input_, &QLineEdit::setText);
    connect(host_input_, &QLineEdit::textChanged, home_host_input_, &QLineEdit::setText);
    recent_hosts_combo_ = new QComboBox(client_tab);
    recent_hosts_combo_->setPlaceholderText("Select a recent IP");
    client_panel_layout->addWidget(recent_hosts_combo_);
    connect(recent_hosts_combo_, &QComboBox::activated, this, [this](int index) {
        if (index >= 0) host_input_->setText(recent_hosts_combo_->itemText(index));
        recent_hosts_combo_->setCurrentIndex(-1);
    });

    playback_combo_ = new QComboBox(client_tab);

    listen_mode_label_ = new QLabel("-", client_tab);
    listen_mode_label_->setObjectName("modeValue");

    listen_form_ = new QFormLayout();
    listen_form_->setSpacing(6);
    listen_form_->addRow("Audio Speaker:", playback_combo_);
    listen_form_->addRow("Stream Mode:", listen_mode_label_);
    client_panel_layout->addLayout(listen_form_);
    client_tab_layout->addStretch(1);
    client_tab_layout->addWidget(client_panel, 0, Qt::AlignHCenter);
    client_action_button_ = new QPushButton("Connect", client_tab);
    client_action_button_->setIcon(ui_icon("link-white"));
    client_action_button_->setMinimumSize(action_width, 48);
    connect(client_action_button_, &QPushButton::clicked, connect_button_, &QPushButton::click);
    client_tab_layout->addWidget(client_action_button_, 0, Qt::AlignHCenter);
    client_tab_layout->addStretch(1);
    tabs_->addTab(client_tab, ui_icon("client"), "Client");

    // --- Tab 3: Extra settings — one scrollable page, three card groups ---
    auto* extra_scroll = new QScrollArea(tabs_);
    extra_scroll->setObjectName("extraScrollArea");
    extra_scroll->viewport()->setObjectName("extraScrollViewport");
    extra_scroll->setWidgetResizable(true);
    auto* extra_content = new QWidget(extra_scroll);
    extra_content->setObjectName("extraContent");
    auto* extra_layout = new QVBoxLayout(extra_content);
    extra_layout->setContentsMargins(10, 8, 10, 8);
    extra_layout->setSpacing(7);

    // General group
    auto* general_box = new QGroupBox("General", extra_content);
    auto* general_layout = new QVBoxLayout(general_box);
    general_layout->setSpacing(6);
    general_layout->setContentsMargins(10, 14, 10, 8);

    auto* info_row = new QHBoxLayout();
    info_row->addWidget(icon_label("settings", 24, general_box));
    info_row->addWidget(new QLabel(QStringLiteral("ShareAudioPC v") + SHAREAUDIO_VERSION, general_box));
    info_row->addSpacing(36);
    info_row->addWidget(new QLabel(QStringLiteral("Default port: ") + QString::number(Defaults::tcp_port), general_box));
    info_row->addStretch();
    general_layout->addLayout(info_row);

    auto* client_box = new QGroupBox("Network", extra_content);
    auto* client_box_layout = new QVBoxLayout(client_box);
    client_box_layout->setSpacing(5);
    client_box_layout->setContentsMargins(10, 14, 10, 8);
    auto* network_row = new QHBoxLayout();
    auto* ips_column = new QVBoxLayout();
    ips_column->addWidget(new QLabel("Local IP addresses", client_box));
    local_ips_combo_ = new QComboBox(client_box);
    connect(local_ips_combo_, &QComboBox::activated, this, [this](int) { local_ips_combo_->setCurrentIndex(0); });
    ips_column->addWidget(local_ips_combo_);
    network_row->addLayout(ips_column, 1);
    client_box_layout->addLayout(network_row);
    auto* ip_buttons = new QHBoxLayout();
    auto* refresh_ips_button = new QPushButton("Refresh IPs", client_box);
    auto* copy_ip_button = new QPushButton("Copy Selected IP", client_box);
    refresh_ips_button->setIcon(ui_icon("refresh"));
    copy_ip_button->setIcon(ui_icon("copy"));
    connect(refresh_ips_button, &QPushButton::clicked, this, [this] { refresh_ips(); });
    connect(copy_ip_button, &QPushButton::clicked, this, [this] { copy_selected_ip(); });
    ip_buttons->addWidget(refresh_ips_button);
    ip_buttons->addWidget(copy_ip_button);
    ip_buttons->addStretch();
    client_box_layout->addLayout(ip_buttons);
    auto* refresh_devices_button = new QPushButton("Refresh Devices List", extra_content);
    refresh_devices_button->setIcon(ui_icon("refresh"));
    connect(refresh_devices_button, &QPushButton::clicked, this, [this] { refresh_devices(); });

    auto* logs_tab = new QWidget(tabs_);
    auto* logs_layout = new QVBoxLayout(logs_tab);
    logs_layout->setContentsMargins(20, 20, 20, 20);
    logs_layout->setSpacing(16);
    auto* logs_title = new QLabel("Logs", logs_tab);
    logs_title->setObjectName("pageTitle");
    logs_layout->addWidget(logs_title);
    logs_layout->addWidget(new QLabel("Session Statistics:", logs_tab));
    auto* stats_panel = new QWidget(logs_tab);
    stats_panel->setObjectName("sessionPanel");
    auto* stats_row = new QHBoxLayout(stats_panel);
    stats_row->setSpacing(24);
    bytes_sent_label_ = new QLabel("0", general_box);
    packets_label_ = new QLabel("0", general_box);
    dropped_label_ = new QLabel("0", general_box);
    bytes_received_label_ = new QLabel("0", general_box);
    bytes_played_label_ = new QLabel("0", general_box);
    buffer_label_ = new QLabel("0", general_box);
    underruns_label_ = new QLabel("0", general_box);

    auto add_metric = [stats_row](const char* name, QLabel* value) {
        auto* column = new QVBoxLayout();
        auto* caption = new QLabel(QString::fromLatin1(name));
        caption->setWordWrap(true);
        column->addWidget(caption);
        value->setObjectName("metricValue");
        column->addWidget(value);
        stats_row->addLayout(column, 1);
    };
    add_metric("Bytes sent", bytes_sent_label_);
    add_metric("Packets produced", packets_label_);
    add_metric("Packets dropped", dropped_label_);
    add_metric("Bytes received", bytes_received_label_);
    add_metric("Bytes played", bytes_played_label_);
    add_metric("Jitter buffer", buffer_label_);
    add_metric("Playback underruns", underruns_label_);
    logs_layout->addWidget(stats_panel);

    // Log & Diagnostics card
    logs_layout->addWidget(new QLabel("System Event Log:", logs_tab));
    log_view_ = new QPlainTextEdit(general_box);
    log_view_->setReadOnly(true);
    log_view_->setMinimumHeight(140);
    logs_layout->addWidget(log_view_, 1);

    auto* diag_buttons = new QHBoxLayout();
    diag_buttons->setSpacing(8);
    auto* copy_diag_button = new QPushButton("Copy Diagnostics", general_box);
    copy_diag_button->setIcon(ui_icon("copy"));
    auto* help_button = new QPushButton("Help Guide", general_box);
    help_button->setIcon(ui_icon("help"));
    help_button->setObjectName("helpCardButton");
    connect(copy_diag_button, &QPushButton::clicked, this, [this] { copy_diagnostics(); });
    connect(help_button, &QPushButton::clicked, this, [this] { show_help(); });
    diag_buttons->addWidget(copy_diag_button);
    diag_buttons->addWidget(help_button);
    diag_buttons->addStretch(1);
    logs_layout->addLayout(diag_buttons);

    extra_layout->addWidget(general_box);

    extra_layout->addWidget(client_box);

    auto* server_box = new QGroupBox("Devices", extra_content);
    auto* server_box_layout = new QVBoxLayout(server_box);
    server_box_layout->setSpacing(5);
    server_box_layout->setContentsMargins(10, 14, 10, 8);
    auto* devices_row = new QHBoxLayout();
    auto* playback_column = new QVBoxLayout();
    playback_column->addWidget(new QLabel("Available Output/Playback Speakers:", server_box));
    playback_devices_combo_ = new QComboBox(server_box);
    connect(playback_devices_combo_, &QComboBox::activated, this, [this](int) { playback_devices_combo_->setCurrentIndex(playback_combo_->currentIndex()); });
    playback_column->addWidget(playback_devices_combo_);
    devices_row->addLayout(playback_column);
    auto* capture_column = new QVBoxLayout();
    capture_column->addWidget(new QLabel("Available Input/Capture Sources:", server_box));
    capture_devices_combo_ = new QComboBox(server_box);
    connect(capture_devices_combo_, &QComboBox::activated, this, [this](int) { capture_devices_combo_->setCurrentIndex(capture_combo_->currentIndex()); });
    capture_column->addWidget(capture_devices_combo_);
    devices_row->addLayout(capture_column);
    server_box_layout->addLayout(devices_row);
    server_box_layout->addWidget(refresh_devices_button, 0, Qt::AlignLeft);
    extra_layout->addWidget(server_box);

    extra_layout->addStretch(1);
    extra_scroll->setWidget(extra_content);
    tabs_->addTab(extra_scroll, ui_icon("settings"), "Settings");

    auto* profiles_tab = new QWidget(tabs_);
    profiles_tab->setObjectName("profilesTab");
    auto* profiles_layout = new QVBoxLayout(profiles_tab);
    profiles_layout->setContentsMargins(20, 20, 20, 20);
    profiles_layout->setSpacing(14);
    auto* profiles_title = new QLabel("Profiles", profiles_tab);
    profiles_title->setObjectName("pageTitle");
    profiles_layout->addWidget(profiles_title);

    auto* startup_box = new QGroupBox("Startup", profiles_tab);
    auto* startup_layout = new QFormLayout(startup_box);
    profile_autostart_checkbox_ = new QCheckBox("Start sessions automatically when the app opens", startup_box);
    profile_startup_mode_combo_ = new QComboBox(startup_box);
    profile_startup_mode_combo_->addItem("Server", "server");
    profile_startup_mode_combo_->addItem("Client", "client");
    profile_startup_mode_combo_->addItem("Both", "both");
    profile_startup_mode_combo_->addItem("Current sessions", "current");
    profile_start_in_tray_checkbox_ = new QCheckBox("Start minimized to the system tray", startup_box);
    startup_layout->addRow(profile_autostart_checkbox_);
    startup_layout->addRow("Startup mode:", profile_startup_mode_combo_);
    startup_layout->addRow(profile_start_in_tray_checkbox_);
    profiles_layout->addWidget(startup_box);

    auto* profile_actions = new QHBoxLayout();
    auto* save_profile_button = new QPushButton("Save Profile", profiles_tab);
    auto* import_profile_button = new QPushButton("Import Profile", profiles_tab);
    auto* export_profile_button = new QPushButton("Export Profile", profiles_tab);
    connect(save_profile_button, &QPushButton::clicked, this, [this] { save_profile(); });
    connect(import_profile_button, &QPushButton::clicked, this, [this] { import_profile(); });
    connect(export_profile_button, &QPushButton::clicked, this, [this] { export_profile(); });
    profile_actions->addWidget(save_profile_button);
    profile_actions->addWidget(import_profile_button);
    profile_actions->addWidget(export_profile_button);
    profile_actions->addStretch(1);
    profiles_layout->addLayout(profile_actions);
    profiles_layout->addWidget(new QLabel(
        "Save Profile updates shareaudio.cfg beside the app. Export Profile creates a separate copy.", profiles_tab));
    profiles_layout->addStretch(1);
    tabs_->addTab(profiles_tab, ui_icon("settings"), "Profiles");
    tabs_->addTab(logs_tab, ui_icon("logs"), "Logs");
    tabs_->setIconSize(QSize(20, 20));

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
    footer_layout->addWidget(new QLabel(QStringLiteral("ShareAudioPC v") + SHAREAUDIO_VERSION, footer_widget));
    footer_layout->addStretch(1);

    theme_button_ = new QPushButton("Dark Theme", footer_widget);
    theme_button_->setIcon(ui_icon("theme"));
    connect(theme_button_, &QPushButton::clicked, this, [this] {
        dark_mode_ = !dark_mode_;
        apply_theme();
    });
    footer_layout->addWidget(theme_button_);
    footer_layout->addWidget(tray_mode_checkbox_);

    auto* close_button = new QPushButton("Close", footer_widget);
    connect(close_button, &QPushButton::clicked, this, [this] {
        QMessageBox choice(this);
        choice.setWindowTitle("Close ShareAudioPC");
        choice.setIcon(QMessageBox::Question);
        choice.setText("Do you want to close ShareAudioPC or minimize it to the system tray?");
        choice.setInformativeText("Closing stops all active audio sessions.");
        auto* exit_button = choice.addButton("Close Application", QMessageBox::DestructiveRole);
        auto* tray_button = choice.addButton("Minimize to Tray", QMessageBox::ActionRole);
        tray_button->setEnabled(tray_available_);
        auto* cancel_button = choice.addButton(QMessageBox::Cancel);
        choice.setDefaultButton(cancel_button);
        choice.setEscapeButton(cancel_button);
        choice.exec();

        if (choice.clickedButton() == exit_button) {
            exit_from_tray();
        } else if (choice.clickedButton() == tray_button) {
            hide_to_tray();
        }
    });
    footer_layout->addWidget(close_button);

    help_footer_button_ = new QPushButton("Help", footer_widget);
    help_footer_button_->setIcon(ui_icon("help"));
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
    if (auto* caption = findChild<QLabel*>("errorCaption")) {
        caption->setVisible(has_error);
    }

    state_label_->setText(session_mode_label(status.mode));
    home_server_state_->setText(sharing ? "Sharing" : "Idle");
    home_client_state_->setText(status.receiver_connecting ? "Connecting" : (status.receiver_listening ? "Listening" : "Idle"));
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
        start_share_button_->setIcon(ui_icon("stop-white"));
    } else {
        update_button_style(start_share_button_, "startShareButton", "Start");
        start_share_button_->setIcon(ui_icon("play-white"));
    }

    // Client button toggle state and text
    if (listening) {
        update_button_style(connect_button_, "stopButton", "Disconnect");
        connect_button_->setIcon(ui_icon("stop-white"));
    } else {
        update_button_style(connect_button_, "startShareButton", "Connect");
        connect_button_->setIcon(ui_icon("link-white"));
    }

    update_button_style(server_action_button_, sharing ? "stopButton" : "startShareButton", sharing ? "Stop" : "Start");
    update_button_style(client_action_button_, listening ? "stopButton" : "startShareButton", listening ? "Disconnect" : "Connect");
    server_action_button_->setIcon(ui_icon(sharing ? "stop-white" : "play-white"));
    share_server_button_->setEnabled(sharing && local_ips_combo_->count() > 0);
    client_action_button_->setIcon(ui_icon(listening ? "stop-white" : "link-white"));

    start_share_button_->setEnabled(true);
    connect_button_->setEnabled(true);
    mode_combo_->setEnabled(true);
    capture_combo_->setEnabled(!sharing);
    if (follow_system_volume_checkbox_) {
        follow_system_volume_checkbox_->setEnabled(true);
    }
    if (mute_local_audio_checkbox_) {
        mute_local_audio_checkbox_->setEnabled(true);
    }
    playback_combo_->setEnabled(!listening);
    host_input_->setEnabled(!listening);
    home_host_input_->setEnabled(!listening);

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
    local_ips_combo_->clear();
    for (const auto& ip : controller_.list_local_ips()) {
        local_ips_combo_->addItem(qstr(ip));
    }
}

void MainWindow::refresh_devices()
{
    capture_combo_->clear();
    playback_combo_->clear();
    capture_devices_combo_->clear();
    playback_devices_combo_->clear();

    for (const auto& device : controller_.list_capture_devices()) {
        capture_combo_->addItem(device_label(device), qstr(device.id));
        capture_devices_combo_->addItem(device_label(device));
    }
    for (const auto& device : controller_.list_playback_devices()) {
        playback_combo_->addItem(device_label(device), qstr(device.id));
        playback_devices_combo_->addItem(device_label(device));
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

    const QSignalBlocker capture_blocker(capture_devices_combo_);
    const QSignalBlocker playback_blocker(playback_devices_combo_);
    capture_devices_combo_->clear();
    playback_devices_combo_->clear();
    for (int i = 0; i < capture_combo_->count(); ++i)
        capture_devices_combo_->addItem(capture_combo_->itemText(i), capture_combo_->itemData(i));
    for (int i = 0; i < playback_combo_->count(); ++i)
        playback_devices_combo_->addItem(playback_combo_->itemText(i), playback_combo_->itemData(i));
    select_combo_data(capture_devices_combo_, qstr(select_capture));
    select_combo_data(playback_devices_combo_, qstr(select_playback));
}

void MainWindow::refresh_recent_devices()
{
    const auto entries = controller_.recent_devices();
    if (recent_hosts_combo_->count() == static_cast<int>(entries.size())) {
        bool unchanged = true;
        for (int i = 0; i < recent_hosts_combo_->count(); ++i) {
            if (recent_hosts_combo_->itemText(i) != qstr(entries[static_cast<std::size_t>(i)])) {
                unchanged = false;
                break;
            }
        }
        if (unchanged) {
            return;
        }
    }

    recent_hosts_combo_->clear();
    for (const auto& entry : entries) {
        recent_hosts_combo_->addItem(qstr(entry));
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
    if (local_ips_combo_->currentIndex() >= 0) {
        QApplication::clipboard()->setText(local_ips_combo_->currentText());
    }
}

void MainWindow::share_server()
{
    const auto status = controller_.status_snapshot();
    if (!status.sharing_active) return;

    refresh_ips();
    QStringList ips;
    for (int i = 0; i < local_ips_combo_->count(); ++i) {
        ips.push_back(local_ips_combo_->itemText(i));
    }
    if (ips.isEmpty()) return;

    bool accepted = false;
    const QString ip = QInputDialog::getItem(this, "Share server", "Choose a local IP address:", ips,
        0, false, &accepted);
    if (!accepted || ip.isEmpty()) return;

    QUrl address;
    address.setScheme(QStringLiteral("http"));
    address.setHost(ip);
    address.setPort(static_cast<int>(status.port));
    address.setPath(QStringLiteral("/"));
    const QString url = address.toString(QUrl::FullyEncoded);

    QMessageBox choice(this);
    choice.setWindowTitle("Share server");
    choice.setIcon(QMessageBox::Information);
    choice.setText("Choose how to share this address:");
    choice.setInformativeText(url);
    auto* copy_button = choice.addButton("Copy URL", QMessageBox::AcceptRole);
    auto* qr_button = choice.addButton("Show QR Code", QMessageBox::ActionRole);
    choice.addButton(QMessageBox::Cancel);
    choice.exec();
    if (choice.clickedButton() == copy_button) {
        QApplication::clipboard()->setText(url);
        QMessageBox::information(this, "Share server", "Server URL copied to the clipboard.");
    } else if (choice.clickedButton() == qr_button) {
        try {
            QDialog dialog(this);
            dialog.setWindowTitle("Share with QR Code");
            auto* layout = new QVBoxLayout(&dialog);
            layout->addWidget(new QLabel("Scan this code to open the server in a browser.", &dialog));
            auto* code = new QLabel(&dialog);
            code->setAlignment(Qt::AlignCenter);
            code->setPixmap(QPixmap::fromImage(qr_image(url)));
            layout->addWidget(code);
            auto* url_label = new QLabel(url, &dialog);
            url_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
            url_label->setAlignment(Qt::AlignCenter);
            layout->addWidget(url_label);
            auto* buttons = new QHBoxLayout();
            auto* copy_url_button = new QPushButton("Copy URL", &dialog);
            auto* close_button = new QPushButton("Close", &dialog);
            buttons->addStretch();
            buttons->addWidget(copy_url_button);
            buttons->addWidget(close_button);
            layout->addLayout(buttons);
            connect(copy_url_button, &QPushButton::clicked, &dialog, [&dialog, url, url_label] {
                QApplication::clipboard()->setText(url);
                url_label->setText(url + "  (copied)");
            });
            connect(close_button, &QPushButton::clicked, &dialog, &QDialog::accept);
            dialog.exec();
        } catch (const std::exception& error) {
            show_error(QStringLiteral("Unable to create QR Code: ") + QString::fromUtf8(error.what()));
        }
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

void MainWindow::save_profile()
{
    write_profile(qstring_path(executable_directory() / "shareaudio.cfg"));
}

void MainWindow::export_profile()
{
    const QString path = QFileDialog::getSaveFileName(
        this,
        "Export Profile",
        QDir::homePath() + "/shareaudio-profile.cfg",
        "ShareAudio profiles (*.cfg)");
    if (!path.isEmpty()) {
        write_profile(path);
    }
}

void MainWindow::write_profile(const QString& path)
{
    StartupConfig config;
    config.has_properties = true;
    config.autostart = profile_autostart_checkbox_->isChecked();
    config.traymode = tray_mode_;
    config.startintray = profile_start_in_tray_checkbox_->isChecked();
    config.theme = dark_mode_ ? "dark" : "light";
    config.audio_mode = to_string(static_cast<AudioMode>(mode_combo_->currentData().toInt()));
    config.volume_mode = to_string(follow_system_volume_checkbox_
        ? (follow_system_volume_checkbox_->isChecked() ? VolumeMode::System : VolumeMode::Full)
        : controller_.config_snapshot().transmitter.volume_mode);
    config.mute_local_audio = mute_local_audio_checkbox_ && mute_local_audio_checkbox_->isChecked();
    config.device_id = std_str(capture_combo_->currentData().toString());
    config.playback_device_id = std_str(playback_combo_->currentData().toString());
    config.server_ip = std_str(host_input_->text().trimmed());

    const QString selected_mode = profile_startup_mode_combo_->currentData().toString();
    if (selected_mode == "current") {
        const auto status = controller_.status_snapshot();
        const bool sharing = status.sharing_active;
        const bool listening = status.receiver_connecting || status.receiver_listening;
        if (!sharing && !listening && config.autostart) {
            show_error("Start a session or choose Server, Client, or Both as the startup mode.");
            return;
        }
        config.mode = sharing && listening ? "both" : (listening ? "client" : "server");
    } else {
        config.mode = std_str(selected_mode);
    }

    QString error;
    if (!validate_profile(config, error)) {
        show_error(error);
        return;
    }
    if (!write_profile_file(path, config, error)) {
        show_error(QString("Unable to save profile: %1").arg(error));
        return;
    }
    QMessageBox::information(this, "Profile saved", QString("Saved profile to %1").arg(path));
}

void MainWindow::import_profile()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        "Import Profile",
        QDir::homePath(),
        "ShareAudio profiles (*.cfg);;All files (*)");
    if (path.isEmpty()) {
        return;
    }

    auto loaded = load_startup_config(filesystem_path(path));
    if (!loaded.ok()) {
        show_error(qstr(loaded.error().message));
        return;
    }
    const StartupConfig& config = loaded.value();
    QString error;
    if (!validate_profile(config, error)) {
        show_error(error);
        return;
    }

    const auto status = controller_.status_snapshot();
    const bool has_active_session = status.sharing_active || status.receiver_connecting || status.receiver_listening;
    if (has_active_session
        && QMessageBox::question(
            this,
            "Import Profile",
            "Importing a profile will stop active audio sessions. Continue?",
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    if (has_active_session) {
        stop_session();
    }

    dark_mode_ = config.is_dark_theme();
    apply_theme();
    set_tray_mode(config.traymode || config.startintray);
    start_hidden_ = config.startintray && tray_mode_ && tray_available_;
    profile_autostart_checkbox_->setChecked(config.autostart);
    profile_start_in_tray_checkbox_->setChecked(config.startintray);
    const int startup_mode = profile_startup_mode_combo_->findData(
        config.has_mode() ? QString::fromStdString(config.mode) : QStringLiteral("server"));
    profile_startup_mode_combo_->setCurrentIndex(startup_mode >= 0 ? startup_mode : 0);

    QStringList warnings;
    if (config.has_audio_mode()) {
        const auto mode = config.parsed_audio_mode();
        select_combo_data(mode_combo_, QVariant::fromValue(static_cast<int>(*mode)));
        const auto result = controller_.set_audio_mode(*mode);
        if (!result.ok()) {
            warnings.push_back(qstr(result.error().message));
        }
    }
    if (config.has_volume_mode()) {
        const auto mode = config.parsed_volume_mode();
        const auto result = controller_.set_volume_mode(*mode);
        if (!result.ok()) {
            warnings.push_back(qstr(result.error().message));
        }
        if (follow_system_volume_checkbox_) {
            const QSignalBlocker blocker(follow_system_volume_checkbox_);
            follow_system_volume_checkbox_->setChecked(*mode == VolumeMode::System);
        }
    }
    if (mute_local_audio_checkbox_) {
        const auto result = controller_.set_local_audio_muted(config.mute_local_audio);
        if (!result.ok()) {
            warnings.push_back(qstr(result.error().message));
        }
        const QSignalBlocker blocker(mute_local_audio_checkbox_);
        mute_local_audio_checkbox_->setChecked(config.mute_local_audio);
        if (config.mute_local_audio && follow_system_volume_checkbox_) {
            const QSignalBlocker follow_blocker(follow_system_volume_checkbox_);
            follow_system_volume_checkbox_->setChecked(false);
        }
    }

    bool missing_device = false;
    const auto select_device = [&missing_device](QComboBox* combo, QComboBox* mirror,
        const std::vector<AudioDevice>& devices, const std::string& id) {
        int index = id.empty() ? -1 : combo->findData(qstr(id));
        if (!id.empty() && index < 0) {
            missing_device = true;
        }
        if (index < 0) {
            const auto default_device = std::find_if(devices.begin(), devices.end(), [](const AudioDevice& device) {
                return device.is_default;
            });
            if (default_device != devices.end()) {
                index = combo->findData(qstr(default_device->id));
            } else if (!devices.empty()) {
                index = combo->findData(qstr(devices.front().id));
            }
        }
        combo->setCurrentIndex(index);
        mirror->setCurrentIndex(index);
    };
    select_device(capture_combo_, capture_devices_combo_, controller_.list_capture_devices(), config.device_id);
    select_device(playback_combo_, playback_devices_combo_, controller_.list_playback_devices(), config.playback_device_id);
    host_input_->setText(qstr(config.server_ip));
    refresh_status();

    if (missing_device) {
        warnings.push_back("A profile device is unavailable. The default device was selected instead.");
    }
    QMessageBox::information(this, "Profile imported", "The profile is active for this session. Save Profile updates shareaudio.cfg.");
    if (!warnings.isEmpty()) {
        show_error(warnings.join('\n'));
    }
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

    profile_autostart_checkbox_->setChecked(cfg.autostart);
    profile_start_in_tray_checkbox_->setChecked(cfg.startintray);
    const int startup_mode = profile_startup_mode_combo_->findData(
        cfg.has_mode() ? QString::fromStdString(cfg.mode) : QStringLiteral("server"));
    profile_startup_mode_combo_->setCurrentIndex(startup_mode >= 0 ? startup_mode : 0);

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
