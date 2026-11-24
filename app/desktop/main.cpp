#include "app/desktop/library_page.hpp"
#include "app/desktop/device_page.hpp"
#include "app/desktop/audio_import_page.hpp"
#include "app/desktop/tone_editor_page.hpp"
#include "app/desktop/compare_page.hpp"
#include "services/session/diagnostic_log.hpp"

#include <QApplication>
#include <QAccessible>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <array>
#include <iostream>

namespace {

struct PageInfo {
    const char* title;
    const char* function;
    const char* subtitle;
    const char* status;
};

constexpr std::array<PageInfo, 5> pages{{
    {"almost the same sound", "tone match", "find the sound you almost remember.",
     "Reference matching will be available after the audio and control path is verified."},
    {"please don't normalize me", "tone editor", "make it louder. make it worse. make it yours.",
     "Local preset editing is being connected. Ampero parameter IDs are not yet verified."},
    {"nothing sounds right", "optimize / compare", "one more try.",
     "Automated search needs repeatable hardware rendering or an offline renderer."},
    {"i left the amp on", "device", "connected. probably.",
     "Ampero One V1.2 was reported by the user. Current connection is not checked here; device writes are disabled."},
    {"our sound is still here", "library", "a place for everything we didn't want to lose.",
     "Local SQLite library browsing and editing is being connected."},
}};

QWidget* make_page(const PageInfo& info) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(40, 38, 40, 32);
    layout->setSpacing(14);
    auto* heading = new QLabel(QString::fromUtf8(info.title));
    heading->setObjectName("pageHeading");
    heading->setWordWrap(true);
    auto* function = new QLabel(QString::fromUtf8(info.function));
    function->setObjectName("pageFunction");
    auto* subtitle = new QLabel(QString::fromUtf8(info.subtitle));
    subtitle->setObjectName("subtitle");
    subtitle->setWordWrap(true);
    auto* rule = new QFrame;
    rule->setFrameShape(QFrame::HLine);
    rule->setObjectName("rule");
    auto* status = new QLabel(QString::fromUtf8(info.status));
    status->setObjectName("status");
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(heading);
    layout->addWidget(function);
    layout->addWidget(subtitle);
    layout->addSpacing(16);
    layout->addWidget(rule);
    layout->addSpacing(12);
    layout->addWidget(status);
    layout->addStretch();
    return page;
}

void apply_style(QApplication& app, int text_scale) {
    QString style = R"(
        QWidget { background: #141416; color: #E3E0DD; font-family: "Segoe UI"; font-size: 14px; }
        QLabel { background: transparent; }
        QMainWindow, QSplitter { background: #141416; }
        #sidebar { background: #202023; border-right: 1px solid #4A484D; }
        #brand { color: #E3E0DD; font-family: Georgia; font-size: 23px; }
        #sidebarNote, #pageFunction { color: #AAB7C7; font-size: 12px; }
        #pageHeading { color: #E3E0DD; font-family: Georgia; font-size: 28px; }
        #subtitle { color: #A3A0A0; font-size: 14px; }
        #status { color: #E3E0DD; font-size: 14px; }
        #rule { color: #4A484D; }
        QListWidget { background: #202023; border: 0; outline: none; }
        QListWidget::item { padding: 11px 12px; border-bottom: 1px solid #4A484D; }
        QListWidget::item:selected { background: #28282C; color: #E3E0DD; border-left: 3px solid #AAB7C7; }
        QListWidget::item:hover { background: #28282C; }
        QListWidget:focus, QComboBox:focus { border: 1px solid #AAB7C7; }
        QListWidget::item:focus { border: 1px solid #AAB7C7; }
        QLineEdit, QPlainTextEdit { background: #202023; border: 1px solid #4A484D; padding: 8px; selection-background-color: #AAB7C7; selection-color: #141416; }
        QLineEdit:focus, QPlainTextEdit:focus { border: 1px solid #AAB7C7; }
        QPushButton { background: #202023; border: 1px solid #4A484D; padding: 9px 12px; min-height: 20px; }
        QPushButton:hover, QPushButton:focus { border-color: #AAB7C7; background: #28282C; }
        QPushButton:disabled { color: #929097; }
        QCheckBox { spacing: 8px; }
        QCheckBox:focus { color: #FFFFFF; }
        QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #AAB7C7; background: #202023; }
        QCheckBox::indicator:checked { background: #AAB7C7; }
    )";
    auto scaled = [text_scale](int pixels) {
        return QString::number((pixels * text_scale + 50) / 100) + "px";
    };
    for (const int pixels : {28, 23, 14, 12})
        style.replace("font-size: " + QString::number(pixels) + "px",
                      "font-size: " + scaled(pixels));
    app.setStyleSheet(style);
}

int audit_accessibility(QApplication& app, QMainWindow& window,
                        QListWidget& navigation, QStackedWidget& stack) {
    int issues = 0;
    int checked = 0;
    for (int page = 0; page < navigation.count(); ++page) {
        navigation.setCurrentRow(page);
        app.processEvents();
        for (auto* widget : window.findChildren<QWidget*>()) {
            if (!widget->isVisible() || !widget->isEnabled()) continue;
            const bool control = qobject_cast<QLineEdit*>(widget) ||
                                 qobject_cast<QPlainTextEdit*>(widget) ||
                                 qobject_cast<QComboBox*>(widget) ||
                                 qobject_cast<QListWidget*>(widget) ||
                                 qobject_cast<QCheckBox*>(widget) ||
                                 qobject_cast<QPushButton*>(widget);
            if (!control) continue;
            ++checked;
            auto* accessible = QAccessible::queryAccessibleInterface(widget);
            if (!accessible || accessible->text(QAccessible::Name).trimmed().isEmpty()) {
                std::cerr << "Page " << page + 1 << ": unnamed "
                          << widget->metaObject()->className() << "\n";
                ++issues;
            }
        }
    }
    navigation.setFocus();
    for (int page = 0; page < navigation.count(); ++page) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_1 + page, Qt::AltModifier);
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_1 + page, Qt::AltModifier);
        QCoreApplication::sendEvent(&navigation, &press);
        QCoreApplication::sendEvent(&navigation, &release);
        app.processEvents();
        if (navigation.currentRow() != page || stack.currentIndex() != page) {
            std::cerr << "Alt+" << page + 1 << " did not select page " << page + 1 << "\n";
            ++issues;
        }
    }
    int tab_steps = 0;
    for (int page = 0; page < navigation.count(); ++page) {
        navigation.setCurrentRow(page);
        navigation.setFocus();
        bool returned_to_navigation = false;
        for (int step = 0; step < 80; ++step) {
            auto* before = app.focusWidget();
            if (!before) {
                std::cerr << "Page " << page + 1 << ": no keyboard focus\n";
                ++issues;
                break;
            }
            QKeyEvent press(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_Tab, Qt::NoModifier);
            QCoreApplication::sendEvent(before, &press);
            QCoreApplication::sendEvent(before, &release);
            app.processEvents();
            auto* after = app.focusWidget();
            if (!after || after == before || !after->isVisible()) {
                std::cerr << "Page " << page + 1 << ": Tab focus did not advance visibly\n";
                ++issues;
                break;
            }
            ++tab_steps;
            if (after == &navigation) {
                returned_to_navigation = true;
                break;
            }
        }
        if (!returned_to_navigation) {
            std::cerr << "Page " << page + 1 << ": Tab did not return to navigation\n";
            ++issues;
        }
    }
    std::cout << "Accessibility audit: " << checked << " named visible controls across "
              << navigation.count() << " pages, " << tab_steps
              << " Tab transitions; " << issues << " issue(s).\n";
    return issues ? 1 : 0;
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("do we stay mute");
    QString library_path;
    QString screenshot_path;
    bool accessibility_audit = false;
    QString reference_path;
    QString di_path;
    QString candidate_path;
    int selected_page = 0;
    int window_width = 1100;
    int window_height = 720;
    int text_scale = 100;
    const auto arguments = app.arguments();
    for (int index = 1; index < arguments.size(); ++index) {
        if (arguments[index] == "--library" && index + 1 < arguments.size()) {
            library_path = arguments[++index];
        } else if (arguments[index] == "--screenshot" && index + 1 < arguments.size()) {
            screenshot_path = arguments[++index];
        } else if (arguments[index] == "--accessibility-audit") {
            accessibility_audit = true;
        } else if (arguments[index] == "--reference" && index + 1 < arguments.size()) {
            reference_path = arguments[++index];
        } else if (arguments[index] == "--di" && index + 1 < arguments.size()) {
            di_path = arguments[++index];
        } else if (arguments[index] == "--candidate" && index + 1 < arguments.size()) {
            candidate_path = arguments[++index];
        } else if (arguments[index] == "--page" && index + 1 < arguments.size()) {
            bool valid = false;
            selected_page = arguments[++index].toInt(&valid);
            if (!valid || selected_page < 0 || selected_page >= static_cast<int>(pages.size())) {
                std::cerr << "Page index must be 0..4.\n";
                return 2;
            }
        } else if (arguments[index] == "--size" && index + 1 < arguments.size()) {
            const auto parts = arguments[++index].split('x');
            bool width_valid = false, height_valid = false;
            if (parts.size() == 2) {
                window_width = parts[0].toInt(&width_valid);
                window_height = parts[1].toInt(&height_valid);
            }
            if (!width_valid || !height_valid || window_width < 680 || window_width > 3840 ||
                window_height < 480 || window_height > 2160) {
                std::cerr << "Window size must be WIDTHxHEIGHT, from 680x480 to 3840x2160.\n";
                return 2;
            }
        } else if (arguments[index] == "--text-scale" && index + 1 < arguments.size()) {
            bool valid = false;
            text_scale = arguments[++index].toInt(&valid);
            if (!valid || (text_scale != 100 && text_scale != 125 && text_scale != 150)) {
                std::cerr << "Text scale must be 100, 125, or 150.\n";
                return 2;
            }
        } else {
            std::cerr << "Usage: dwsm_desktop [--library <tones.sqlite>] "
                         "[--reference <ref.wav>] [--di <clean.wav>] "
                         "[--candidate <wet.wav>] "
                         "[--page 0..4] [--size WIDTHxHEIGHT] [--text-scale 100|125|150] "
                         "[--screenshot <image.png>] [--accessibility-audit]\n";
            return 2;
        }
    }
    if (library_path.isEmpty()) {
        const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(directory);
        library_path = directory + "/tones.sqlite";
    }
    dwsm::services::DiagnosticLog diagnostic_log(library_path + ".diagnostics.jsonl");
    diagnostic_log.append("app_started");
    apply_style(app, text_scale);
    QMainWindow window;
    window.setWindowTitle("do we stay mute — or raise our voice?");
    auto* splitter = new QSplitter(Qt::Horizontal);
    auto* sidebar = new QWidget;
    sidebar->setObjectName("sidebar");
    sidebar->setMinimumWidth(200);
    sidebar->setMaximumWidth(230);
    auto* side_layout = new QVBoxLayout(sidebar);
    side_layout->setContentsMargins(20, 24, 12, 18);
    side_layout->setSpacing(15);
    auto* brand = new QLabel("do we stay mute\nor raise our voice?");
    brand->setObjectName("brand");
    brand->setWordWrap(true);
    auto* note = new QLabel("a little tool for making noise.\nAlt+1-5: switch pages");
    note->setObjectName("sidebarNote");
    note->setWordWrap(true);
    auto* navigation = new QListWidget;
    navigation->setAccessibleName("Pages");
    navigation->setFocusPolicy(Qt::StrongFocus);
    navigation->setWordWrap(true);
    navigation->setSpacing(4);
    auto* stack = new QStackedWidget;
    for (std::size_t index = 0; index < pages.size(); ++index) {
        const auto& info = pages[index];
        const QString nav_title = index == 1 ? "please don't\nnormalize me" :
                                                QString::fromUtf8(info.title);
        auto* item = new QListWidgetItem(nav_title + "\n" +
                                         QString::fromUtf8(info.function), navigation);
        item->setSizeHint(QSize(0, (index == 1 ? 86 : 70) * text_scale / 100));
        item->setToolTip(QString("%1 (Alt+%2)")
                             .arg(QString::fromUtf8(info.function)).arg(index + 1));
        auto* page = index == 4 ? static_cast<QWidget*>(new LibraryPage(library_path))
                                    : index == 3 ? static_cast<QWidget*>(new DevicePage(&diagnostic_log))
                                    : index == 0 ? static_cast<QWidget*>(
                                                     new AudioImportPage(reference_path, di_path))
                                    : index == 1 ? static_cast<QWidget*>(
                                                     new ToneEditorPage(library_path))
                                    : index == 2 ? static_cast<QWidget*>(
                                                     new ComparePage(reference_path, candidate_path))
                                                 : make_page(info);
        auto* scroll = new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setWidget(page);
        stack->addWidget(scroll);
    }
    QObject::connect(navigation, &QListWidget::currentRowChanged,
                     stack, &QStackedWidget::setCurrentIndex);
    for (std::size_t index = 0; index < pages.size(); ++index) {
        auto* shortcut = new QShortcut(QKeySequence(QString("Alt+%1").arg(index + 1)),
                                      &window);
        QObject::connect(shortcut, &QShortcut::activated, &window,
                         [navigation, index] {
            navigation->setCurrentRow(static_cast<int>(index));
            navigation->setFocus(Qt::ShortcutFocusReason);
        });
    }
    navigation->setCurrentRow(selected_page);
    auto* view_menu = window.menuBar()->addMenu("&View");
    auto* size_menu = view_menu->addMenu("Text &size");
    auto* size_group = new QActionGroup(&window);
    size_group->setExclusive(true);
    for (const int percent : {100, 125, 150}) {
        auto* action = size_menu->addAction(QString::number(percent) + "%");
        action->setCheckable(true);
        action->setChecked(percent == text_scale);
        size_group->addAction(action);
        QObject::connect(action, &QAction::triggered, &window,
                         [&app, navigation, percent] {
            apply_style(app, percent);
            for (int index = 0; index < navigation->count(); ++index)
                navigation->item(index)->setSizeHint(
                    QSize(0, (index == 1 ? 86 : 70) * percent / 100));
        });
    }
    side_layout->addWidget(brand);
    side_layout->addWidget(note);
    side_layout->addSpacing(14);
    side_layout->addWidget(navigation, 1);
    splitter->addWidget(sidebar);
    splitter->addWidget(stack);
    splitter->setSizes({225, 875});
    splitter->setChildrenCollapsible(false);
    window.setCentralWidget(splitter);
    window.setMinimumSize(680, 480);
    window.resize(window_width, window_height);
    window.show();
    if (accessibility_audit) {
        QTimer::singleShot(0, &app, [&] { app.exit(audit_accessibility(app, window, *navigation, *stack)); });
    }
    if (!screenshot_path.isEmpty()) {
        QTimer::singleShot(700, &app, [&] {
            if (!window.grab().save(screenshot_path)) app.exit(1);
            else app.quit();
        });
    }
    const int result = app.exec();
    diagnostic_log.append("app_closed");
    return result;
}
