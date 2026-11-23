#include <QApplication>
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <array>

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

void apply_style(QApplication& app) {
    app.setStyleSheet(R"(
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
        QListWidget::item:focus { border: 1px solid #AAB7C7; }
    )");
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("do we stay mute");
    apply_style(app);
    QMainWindow window;
    window.setWindowTitle("do we stay mute — or raise our voice?");
    auto* splitter = new QSplitter(Qt::Horizontal);
    auto* sidebar = new QWidget;
    sidebar->setObjectName("sidebar");
    auto* side_layout = new QVBoxLayout(sidebar);
    side_layout->setContentsMargins(20, 24, 12, 18);
    side_layout->setSpacing(15);
    auto* brand = new QLabel("do we stay mute\nor raise our voice?");
    brand->setObjectName("brand");
    auto* note = new QLabel("a little tool for making noise.");
    note->setObjectName("sidebarNote");
    auto* navigation = new QListWidget;
    navigation->setAccessibleName("Pages");
    navigation->setFocusPolicy(Qt::StrongFocus);
    navigation->setSpacing(4);
    auto* stack = new QStackedWidget;
    for (const auto& info : pages) {
        auto* item = new QListWidgetItem(QString::fromUtf8(info.title) + "\n" +
                                         QString::fromUtf8(info.function), navigation);
        item->setSizeHint(QSize(220, 62));
        item->setToolTip(QString::fromUtf8(info.function));
        stack->addWidget(make_page(info));
    }
    QObject::connect(navigation, &QListWidget::currentRowChanged,
                     stack, &QStackedWidget::setCurrentIndex);
    navigation->setCurrentRow(0);
    side_layout->addWidget(brand);
    side_layout->addWidget(note);
    side_layout->addSpacing(14);
    side_layout->addWidget(navigation, 1);
    splitter->addWidget(sidebar);
    splitter->addWidget(stack);
    splitter->setSizes({270, 810});
    splitter->setChildrenCollapsible(false);
    window.setCentralWidget(splitter);
    window.resize(1100, 720);
    window.show();
    const auto arguments = app.arguments();
    if (arguments.size() == 3 && arguments[1] == "--screenshot") {
        const auto path = arguments[2];
        QTimer::singleShot(150, &app, [&] {
            if (!window.grab().save(path)) app.exit(1);
            else app.quit();
        });
    }
    return app.exec();
}
