#include "../../toolchain/psprism/runtime/include/rengoku_runtime/cheats.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleOptionFrame>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWindow>

#include <QRegularExpression>

class DiscPath final : public QLineEdit {
public:
  using QLineEdit::QLineEdit;

protected:
  void paintEvent(QPaintEvent *event) override {
    if (hasFocus() || text().isEmpty()) {
      QLineEdit::paintEvent(event);
      return;
    }
    QStyleOptionFrame frame;
    initStyleOption(&frame);
    QPainter painter(this);
    style()->drawPrimitive(QStyle::PE_PanelLineEdit, &frame, &painter, this);
    auto area = rect().adjusted(13, 0, -13, 0);
    painter.setPen(palette().color(QPalette::Text));
    painter.drawText(
        area, Qt::AlignVCenter | Qt::AlignLeft,
        fontMetrics().elidedText(text(), Qt::ElideLeft, area.width()));
  }
};

class Switch final : public QCheckBox {
public:
  Switch(const QString &label, bool on) : QCheckBox(label) {
    setChecked(on);
    setFixedHeight(36);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  }
  bool hitButton(const QPoint &pos) const override {
    return rect().contains(pos);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (hasFocus()) {
      p.setPen(QPen(QColor("#ffb89f"), 2));
      p.drawLine(0, height() - 2, width(), height() - 2);
    }
    p.setPen(hasFocus() || underMouse() ? QColor("#ffffff")
                                        : QColor("#dadbd3"));
    p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, text());
    p.setPen(QPen(hasFocus() ? QColor("#fff1d7")
                             : QColor(isChecked() ? "#ff795c" : "#626962"),
                  1));
    p.setBrush(QColor(isChecked() ? "#bf3924" : "#191d1d"));
    p.drawRoundedRect(QRectF(width() - 40, 8, 39, 20), 10, 10);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(isChecked() ? "#fff4df" : "#a1a9a4"));
    p.drawEllipse(QPointF(width() - (isChecked() ? 11 : 30), 18), 6, 6);
  }
};

static QString executableName(const QString &name) {
#ifdef Q_OS_WIN
  return name + ".exe";
#else
  return name;
#endif
}

#include "recomplauncher.hpp"
#include "navigation.hpp"

static QSettings launcherSettings() {
  if (!managedData().isEmpty())
    return QSettings(managedData() + "/launcher.ini", QSettings::IniFormat);
  return QSettings("Rengoku", "Rengoku Launcher");
}

class Launcher final : public QWidget {
  QPixmap art_{":/tools/sentinel.png"};
  QPoint dragOffset_;
  bool dragging_ = false;
  QPushButton *closeButton_{}, *minimizeButton_{};
  QPainterPath shell_;

  // Follow the helmet, cut back under the jaw, and taper the shoulder plates.
  static QPainterPath silhouette() {
    QPainterPath s;
    s.moveTo(8, 155);
    s.cubicTo(36, 24, 133, 10, 253, 13);
    s.cubicTo(438, 8, 459, 65, 508, 168);
    s.cubicTo(537, 221, 557, 120, 626, 65);
    s.cubicTo(727, -15, 858, -1, 987, 11);
    s.cubicTo(914, 36, 934, 93, 995, 144);
    s.cubicTo(951, 132, 926, 112, 907, 87);
    s.cubicTo(914, 171, 982, 179, 997, 302);
    s.cubicTo(966, 248, 945, 233, 921, 224);
    s.cubicTo(968, 303, 941, 335, 994, 389);
    s.cubicTo(936, 363, 878, 393, 820, 459);
    s.cubicTo(903, 406, 955, 394, 993, 425);
    s.cubicTo(873, 414, 826, 550, 689, 599);
    s.cubicTo(760, 548, 788, 515, 806, 477);
    s.cubicTo(666, 621, 555, 548, 451, 632);
    s.cubicTo(460, 617, 471, 605, 496, 589);
    s.cubicTo(370, 641, 242, 584, 107, 634);
    s.cubicTo(122, 614, 144, 606, 164, 600);
    s.cubicTo(94, 606, 43, 581, 9, 502);
    s.cubicTo(28, 521, 42, 530, 57, 532);
    s.cubicTo(10, 468, 61, 430, 4, 337);
    s.cubicTo(25, 348, 38, 360, 49, 378);
    s.cubicTo(50, 312, -12, 259, 40, 137);
    s.cubicTo(27, 141, 19, 147, 8, 155);
    s.closeSubpath();
    // Open slots between the ribs show the desktop through the shell.
    for (int i = 0; i < 3; ++i) {
      const int x = 38 + i * 11;
      s.moveTo(x, 166);
      s.cubicTo(x - 17, 218, x - 13, 261, x + 5, 299);
      s.cubicTo(x - 7, 247, x - 6, 216, x, 166);
      s.closeSubpath();
    }
    s.moveTo(731, 422);
    s.cubicTo(791, 317, 866, 303, 934, 352);
    s.cubicTo(856, 320, 792, 362, 731, 422);
    s.closeSubpath();
    return s;
  }

  void resizeEvent(QResizeEvent *e) override {
    QWidget::resizeEvent(e);
    const auto sx = width() / 1000., sy = height() / 640.;
    shell_ = QTransform::fromScale(sx, sy).map(silhouette());
    QRegion mask;
    for (const auto &polygon : shell_.toSubpathPolygons())
      mask ^= QRegion(polygon.toPolygon());
    setMask(mask);

    minimizeButton_->move(qRound(861 * sx) - 40, qRound(57 * sy) - 17);
    closeButton_->move(qRound(861 * sx), qRound(57 * sy) - 17);
  }

  void mousePressEvent(QMouseEvent *e) override {
    if (e->button() != Qt::LeftButton)
      return QWidget::mousePressEvent(e);
    dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
    dragging_ = !windowHandle()->startSystemMove();
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (dragging_ && (e->buttons() & Qt::LeftButton))
      move(e->globalPosition().toPoint() - dragOffset_);
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    dragging_ = false;
    QWidget::mouseReleaseEvent(e);
  }

  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipPath(shell_);
    p.fillRect(rect(), QColor("#070909"));
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawPixmap(rect(), art_);
    QLinearGradient shade(0, 0, width(), 0);
    shade.setColorAt(0, QColor(6, 9, 9, 241));
    shade.setColorAt(.43, QColor(6, 9, 9, 216));
    shade.setColorAt(.61, QColor(6, 9, 9, 0));
    p.fillRect(rect(), shade);
    QLinearGradient metal(0, 0, 0, height());
    metal.setColorAt(0, QColor("#d3caba"));
    metal.setColorAt(.22, QColor("#424c49"));
    metal.setColorAt(.43, QColor("#939a8e"));
    metal.setColorAt(.72, QColor("#313735"));
    metal.setColorAt(1, QColor("#ad9c84"));
    p.strokePath(shell_, QPen(QColor(0, 0, 0, 160), 13));
    p.strokePath(shell_, QPen(metal, 6));
    p.strokePath(shell_, QPen(QColor("#161a19"), 4));
    p.strokePath(shell_, QPen(metal, 2));
  }

public:
  explicit Launcher(QWidget *parent = nullptr)
      : QWidget(parent), process_(new QProcess(this)) {
    setWindowTitle("Rengoku Launcher");
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint |
                   Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(1000, 640);
    auto settings = launcherSettings();
    setStyleSheet(R"(
   QDialog,QDialog QWidget {background:#161a1a;}
   QWidget {color:#e7e6dd;font-size:15px;}
   QLabel#caption {color:#bcbeb5;font-size:11px;font-weight:600;letter-spacing:2px;}
   QLabel#title {font-family:"DejaVu Serif";font-size:61px;letter-spacing:5px;color:#f0ebdc;}
   QLabel#sub {font-size:12px;letter-spacing:4px;font-weight:bold;color:#ea8369;}
   QLineEdit,QComboBox,QPushButton {border:1px solid #505653;background:rgba(21,26,26,220);border-radius:4px;padding:0 12px;min-height:39px;}
   QLineEdit {font-size:14px;selection-background-color:#943321;}
   QComboBox:hover,QLineEdit:hover,QPushButton:hover {background:#272d2b;border-color:#979c93;}
   QComboBox:focus,QLineEdit:focus,QPushButton:focus {border:2px solid #ffb89f;background:#492820;}
   QComboBox QAbstractItemView {background:#141817;color:#f6f4ec;selection-background-color:#853220;}
   QPushButton {font-weight:600;}
   QPushButton#action {min-height:48px;letter-spacing:2px;}
   QPushButton#action[primary="true"]:enabled {background:#c7432a;color:white;border-color:#f16c50;}
   QPushButton#action[primary="true"]:hover {background:#e45132;}
   QPushButton#action:focus {border:2px solid #ffe4ce;}
   QPushButton:disabled {color:#787d79;border-color:#383f3d;background:#161a1a;}
   QPushButton:pressed {background:#573028;}
   QPushButton#log {border:none;color:#c6c9bf;background:transparent;font-size:13px;padding:0;min-height:26px;}
   QPushButton#log:hover,QPushButton#log:focus {color:#ff9376;text-decoration:underline;}
   QLabel#status {font-size:13px;color:#c4c9c0;}
   QFrame#rule {background:#404541;}
  )");
    auto windowControl = [this](QString symbol, QString action) {
      auto *button = new QPushButton(symbol, this);
      button->setAccessibleName(action);
      button->setToolTip(action);
      button->setFixedSize(34, 34);
      button->setCursor(Qt::PointingHandCursor);
      button->setStyleSheet(
          "QPushButton{background:#0c1111;color:#f2e9dc;border:1px solid "
          "#87887b;border-radius:17px;padding:0;min-height:0;font-size:21px;} "
          "QPushButton:hover,QPushButton:focus{background:#a93623;border-color:"
          "#ffb89f;}");
      return button;
    };
    minimizeButton_ = windowControl("−", "Minimize");
    closeButton_ = windowControl("×", "Close");
    connect(minimizeButton_, &QPushButton::clicked, this,
            &QWidget::showMinimized);
    connect(closeButton_, &QPushButton::clicked, this, &QWidget::close);
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(79, 24, 20, 24);
    auto *panel = new QWidget;
    panel->setFixedWidth(410);
    outer->addWidget(panel);
    outer->addStretch();
    auto *stack = new QStackedWidget(panel);
    auto *shell = new QVBoxLayout(panel);
    shell->setContentsMargins(0, 0, 0, 0);
    shell->addWidget(stack);
    auto *home = new QWidget;
    stack->addWidget(home);
    auto *layout = new QVBoxLayout(home);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto label = [](QString text, QString name) {
      auto *l = new QLabel(text);
      l->setObjectName(name);
      return l;
    };
    auto rule = [layout] {
      auto *line = new QFrame;
      line->setObjectName("rule");
      line->setFixedHeight(1);
      layout->addWidget(line);
    };
    layout->addStretch();
    auto *title = label("RENGOKU", "title");
    layout->addWidget(title);
    auto *sub = label("THE TOWER OF PURGATORY", "sub");
    sub->setIndent(4);
    layout->addWidget(sub);
    layout->addSpacing(34);
    layout->addWidget(label("PSP DISC IMAGE  /  ISO OR CSO", "caption"));
    layout->addSpacing(9);
    auto *isoRow = new QHBoxLayout;
    isoRow->setSpacing(8);
    const auto retained = gameRoot() + (managedData().isEmpty() ? "/disc.iso" : "/game/disc.iso");
    iso_ = new DiscPath(QFileInfo(retained).isFile()
                            ? retained : settings.value("iso", "").toString());
    iso_->setPlaceholderText("Select your ISO or CSO");
    iso_->setAccessibleName("PSP disc image");
    iso_->setCursorPosition(iso_->text().size());
    iso_->setToolTip(iso_->text());
    connect(iso_, &QLineEdit::textChanged, iso_, &QWidget::setToolTip);
    auto *browse = new QPushButton("Browse…");
    isoRow->addWidget(iso_, 1);
    isoRow->addWidget(browse);
    layout->addLayout(isoRow);
    layout->addSpacing(21);
    auto *navigation = new QHBoxLayout;
    navigation->setSpacing(12);
    auto *saves = new QPushButton("Save States…");
    auto *openSettings = new QPushButton("Settings");
    navigation->addWidget(saves, 1);
    navigation->addWidget(openSettings, 1);
    layout->addLayout(navigation);
    connect(saves, &QPushButton::clicked, this, [this] { browseStates(); });
    layout->addSpacing(24);
    rule();
    layout->addSpacing(24);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(12);
    build_ = new QPushButton("BUILD");
    run_ = new QPushButton("▶  RUN");
    for (auto *b : {build_, run_}) {
      b->setObjectName("action");
      buttons->addWidget(b, 1);
    }
    layout->addLayout(buttons);
    layout->addSpacing(9);
    auto *foot = new QHBoxLayout;
    status_ = label("", "status");
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *openLog = new QPushButton("Build log  ↗");
    openLog->setObjectName("log");
    foot->addWidget(status_, 1);
    foot->addWidget(openLog);
    layout->addLayout(foot);
    layout->addSpacing(14);
    layout->addWidget(label("Arrows / D-pad    ·    Enter / A select    ·    Esc / B back",
                            "status"));
    layout->addStretch();
    auto settingsPage = [stack, label](const QString &title) {
      auto *page = new QWidget;
      stack->addWidget(page);
      auto *column = new QVBoxLayout(page);
      column->setContentsMargins(0, 0, 0, 0);
      column->setSpacing(10);
      column->addStretch();
      auto *heading = label(title, "title");
      heading->setStyleSheet("font-size:36px;");
      column->addWidget(heading);
      column->addSpacing(8);
      return column;
    };
    auto *menu = settingsPage("SETTINGS");
    auto *preferences = settingsPage("GRAPHICS");
    auto *gameOptions = settingsPage("GAME OPTIONS");
    auto *cheatsPage = settingsPage("CHEATS");
    auto *cheatsButton = new QPushButton("Cheats");
    auto *graphicsButton = new QPushButton("Graphics");
    auto *gameButton = new QPushButton("Game Options");
    menu->addWidget(graphicsButton);
    menu->addWidget(
        label("Resolution, scaling, filters and fullscreen", "status"));
    menu->addSpacing(10);
    menu->addWidget(gameButton);
    menu->addWidget(
        label("Audio, intro logos, tutorial and save states", "status"));
    menu->addSpacing(10);
    menu->addWidget(cheatsButton);
    menu->addWidget(label("Health, elixir, weapons and one-hit options", "status"));
    menu->addSpacing(18);
    for (const auto &choice : rengoku::cheats::choices) {
      const auto key = QStringLiteral("cheats/") + choice.key;
      auto *sw = new Switch(choice.label, settings.value(key, false).toBool());
      cheats_.append(sw);
      cheatsPage->addWidget(sw);
      connect(sw, &QCheckBox::toggled, this, [key](bool on) {
        launcherSettings().setValue(key, on);
      });
    }
    cheatsPage->addWidget(label("Applies on every launch. In-game changes last<br>"
                                "for one session. Saves can keep changed stats.", "status"));
    auto *video = new QGridLayout;
    preferences->addLayout(video);
    video->addWidget(label("RENDER SCALE", "caption"), 0, 0);
    scale_ = new QComboBox;
    scale_->setAccessibleName("Render scale");
    scale_->setCursor(Qt::PointingHandCursor);
    for (int factor = 1; factor <= 4; ++factor) {
      scale_->addItem(QString("%1×   ·   %2 × %3")
                          .arg(factor)
                          .arg(480 * factor)
                          .arg(272 * factor),
                      QString::number(factor));
    }
    const int savedScale =
        scale_->findData(settings.value("scale", "2").toString());
    scale_->setCurrentIndex(savedScale < 0 ? 1 : savedScale);
    video->addWidget(scale_, 1, 0);
    video->addWidget(label("DISPLAY SCALING", "caption"), 0, 1);
    display_ = new QComboBox;
    display_->setAccessibleName("Display scaling");
    display_->addItem("Fit to window", "fit");
    display_->addItem("Integer scale", "integer");
    display_->addItem("Stretch to fill", "stretch");
    const int savedMode =
        display_->findData(settings.value("displayScale", "fit").toString());
    display_->setCurrentIndex(savedMode < 0 ? 0 : savedMode);
    video->addWidget(display_, 1, 1);
    video->addWidget(label("GRAPHICS FILTER", "caption"), 2, 0, 1, 2);
    filter_ = new QComboBox;
    filter_->setAccessibleName("Graphics filter");
    for (auto name : {"Original", "Bilinear", "Sharp Bilinear (scanlines)",
                      "Advanced AA", "LCD3x", "Sharp Bilinear", "Scale2x"})
      filter_->addItem(name, QString::number(filter_->count()));
    video->addWidget(filter_, 3, 0, 1, 2);
    auto *strength = new QHBoxLayout;
    strength->addWidget(label("SMOOTHING", "caption"));
    smooth_ = new QSlider(Qt::Horizontal);
    smooth_->setAccessibleName("Smoothing percentage");
    smooth_->setRange(0, 10);
    smooth_->setPageStep(1);
    smooth_->setStyleSheet(
        "QSlider::groove:horizontal{height:4px;background:#414546;} "
        "QSlider::sub-page:horizontal{background:#ff795c;} "
        "QSlider::handle:horizontal{width:14px;margin:-5px "
        "0;border-radius:7px;background:#ffd8bc;}"
        "QSlider:focus{background:#74392a;border-radius:4px;}");
    strength->addWidget(smooth_, 1);
    auto *percent = label("0%", "caption");
    percent->setFixedSize(56, 32);
    percent->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    strength->addWidget(percent);
    preferences->addLayout(strength);
    connect(smooth_, &QSlider::valueChanged, percent, [percent](int step) {
      percent->setText(QString::number(step * 10) + "%");
    });
    connect(filter_, &QComboBox::currentIndexChanged, this,
            [this] { saveDisplaySetting(filter_, "filter.txt"); });
    QFile smoothing(gameRoot() + "/smoothing-percent.txt");
    if (smoothing.open(QIODevice::ReadOnly))
      smooth_->setValue(smoothing.readLine(32).trimmed().toInt() / 10);
    connect(smooth_, &QSlider::valueChanged, this, [this](int value) {
      if (!smooth_->isSliderDown())
        writeDisplaySetting("smoothing-percent.txt",
                            QByteArray::number(value * 10));
    });
    connect(smooth_, &QSlider::sliderReleased, this, [this] {
      writeDisplaySetting("smoothing-percent.txt",
                          QByteArray::number(smooth_->value() * 10));
    });
    preferences->addSpacing(6);
    autoload_ = new Switch("Autoload latest save state",
                           settings.value("autoload", true).toBool());
    fullscreen_ =
        new Switch("Fullscreen", settings.value("fullscreen",
            qgetenv("RECOMPLAUNCHER_MODE") == "bigpicture").toBool());
    mute_ =
        new Switch("Mute game audio", settings.value("mute", false).toBool());
    skipLogos_ = new Switch("Skip intro logos", settings.value("skipLogos", true).toBool());
    skipTutorial_ = new Switch("Skip tutorial video",
                               !settings.value("playTutorial", false).toBool());
    for (auto *sw : {fullscreen_, mute_, skipLogos_, skipTutorial_, autoload_}) {
      (sw == fullscreen_ ? preferences : gameOptions)->addWidget(sw);
      connect(sw, &QCheckBox::toggled, this, [this] { persist(); });
    }
    syncDisplaySettings();
    connect(scale_, &QComboBox::currentIndexChanged, this,
            [this] { saveDisplaySetting(scale_, "render-scale.txt"); });
    connect(display_, &QComboBox::currentIndexChanged, this,
            [this] { saveDisplaySetting(display_, "display-scale.txt"); });
    connect(autoload_, &QCheckBox::toggled, this,
            [this] { refreshContinue(); });
    preferences->addSpacing(8);
    auto *keys =
        label("<b>Alt+Enter</b> &nbsp; Toggle fullscreen<br>"
              "<b>F11</b> &nbsp; Cycle display scaling and save<br>"
              "<b>F12</b> &nbsp; Cycle graphics filters and save<br>"
              "<b>F9</b> &nbsp; Lower resolution &nbsp; · &nbsp; <b>F10</b> "
              "&nbsp; Raise resolution<br>"
              "<b>Enter</b> &nbsp; Save the new resolution for future runs<br>"
              "<b>Esc</b> &nbsp; Cancel, or wait 10 seconds to revert.",
              "status");
    keys->setStyleSheet("QLabel {font-size:13px; color:#d0d1c8;}");
    preferences->addWidget(keys);
    preferences->addSpacing(4);
    gameOptions->addSpacing(12);
    gameOptions->addWidget(label("<b>F5</b> &nbsp; Create a quicksave<br>"
                                 "<b>F8</b> &nbsp; Load the current quicksave",
                                 "status"));
    gameOptions->addSpacing(12);

    auto linkPage = [this, stack](QPushButton *button, QWidget *parentPage,
                                  QVBoxLayout *column, QWidget *first) {
      auto *page = column->parentWidget();
      auto *back = new QPushButton("BACK");
      back->setObjectName("action");
      back->setProperty("primary", true);
      back->setCursor(Qt::PointingHandCursor);
      column->addWidget(back);
      column->addStretch();
      connect(button, &QPushButton::clicked, this, [stack, page, first] {
        stack->setCurrentWidget(page);
        first->setFocus();
      });
      connect(back, &QPushButton::clicked, this, [stack, parentPage, button] {
        stack->setCurrentWidget(parentPage);
        button->setFocus();
      });
      auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
      escape->setContext(Qt::WidgetWithChildrenShortcut);
      connect(escape, &QShortcut::activated, back, &QPushButton::click);
    };
    linkPage(openSettings, home, menu, graphicsButton);
    linkPage(graphicsButton, menu->parentWidget(), preferences, scale_);
    linkPage(gameButton, menu->parentWidget(), gameOptions, mute_);
    linkPage(cheatsButton, menu->parentWidget(), cheatsPage, cheats_.first());
    for (auto *b : {browse, saves, openSettings, graphicsButton, gameButton, cheatsButton,
                    build_, run_, openLog})
      b->setCursor(Qt::PointingHandCursor);
    // Keep keyboard and controller order aligned with the page layouts.
    QWidget *previous = iso_;
    auto order = [&](QWidget *next) {
      QWidget::setTabOrder(previous, next);
      previous = next;
    };
    for (QWidget *w : QList<QWidget *>{browse, saves, openSettings, build_, run_,
                                      openLog, graphicsButton, gameButton, cheatsButton,
                                      scale_, display_, filter_, smooth_, fullscreen_,
                                      mute_, skipLogos_, skipTutorial_, autoload_})
      order(w);
    for (auto *cheat : cheats_) order(cheat);
    const bool built = gameReady();
    run_->setEnabled(built);
    const auto missing = missingBuildTools();
    if (!missing.isEmpty()) {
      build_->setEnabled(false);
      build_->setToolTip("Windows build tools required: " + missing.join(", "));
    }
    run_->setProperty("primary", built);
    build_->setProperty("primary", !built);
    status_->setText(built               ? "Ready to run"
                     : missing.isEmpty() ? "Build once to enable Run"
                                         : "Windows build tools required");
    (built               ? static_cast<QWidget *>(run_)
     : missing.isEmpty() ? static_cast<QWidget *>(build_)
                         : static_cast<QWidget *>(iso_))
        ->setFocus();
    connect(browse, &QPushButton::clicked, this, [this] {
      const auto p = QFileDialog::getOpenFileName(
          this, "Select your Rengoku PSP ISO or CSO", iso_->text(),
          "PSP disc images (*.iso *.ISO *.cso *.CSO);;All files (*)", nullptr,
          QFileDialog::DontUseNativeDialog);
      if (!p.isEmpty())
        iso_->setText(p);
    });
    connect(build_, &QPushButton::clicked, this, [this] { begin(); });
    connect(run_, &QPushButton::clicked, this, [this] {
      persist();
      refreshContinue();
      launchGame(autoload_->isChecked() ? latestState_ : QString());
    });
    auto *refresh = new QTimer(this);
    connect(refresh, &QTimer::timeout, this, [this] {
      syncDisplaySettings();
      refreshContinue();
    });
    refresh->start(1500);
    refreshContinue();
    connect(openLog, &QPushButton::clicked, this, [this] { openBuildLog(); });
    process_->setProcessChannelMode(QProcess::MergedChannels);
    connect(process_, &QProcess::readyReadStandardOutput, this, [this] {
      const auto bytes = process_->readAllStandardOutput();
      if (buildLog_.isOpen()) {
        buildLog_.write(bytes);
        buildLog_.flush();
      }
      if (stage_ == -1 || stage_ == 3) {
        for (const auto &line : bytes.split('\n'))
          if (line.startsWith("wrong-input game "))
            inputError_ = QString::fromUtf8(line.mid(17)).trimmed();
      }
      if (stage_ == 3) {
        for (const auto &line : bytes.split('\n'))
          if (line.startsWith("progress "))
            status_->setText(QString::fromUtf8(line).section(' ', 2).trimmed());
      }
      static const QRegularExpression progress(R"(\[(\d+)/(\d+)\])");
      auto match = progress.match(QString::fromLocal8Bit(bytes));
      if (stage_ == 2 && match.hasMatch())
        status_->setText("Building game  ·  " + match.captured(1) + " / " +
                         match.captured(2));
    });
    connect(process_, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus) { stepFinished(code); });
    connect(process_, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError) {
              if (process_->state() == QProcess::NotRunning) {
                build_->setEnabled(true);
                run_->setEnabled(gameReady());
                status_->setText("Build tool could not start.");
              }
            });
  }

private:
  QString bundleRoot() const {
    QDir root(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 8; ++i) {
      const auto game = root.filePath(".support/game");
      if (QFileInfo::exists(game + "/CMakeLists.txt") &&
          QFileInfo::exists(game + "/Makefile"))
        return QDir::cleanPath(root.absolutePath());
      if (!root.cdUp())
        break;
    }
    return QDir::cleanPath(QCoreApplication::applicationDirPath());
  }
  QString gameRoot() const {
    if (!managedData().isEmpty())
      return managedData();
    const QDir app(QCoreApplication::applicationDirPath());
    const auto bundled = QDir(bundleRoot()).filePath(".support/game");
    if (QFileInfo::exists(bundled + "/CMakeLists.txt") &&
        QFileInfo::exists(bundled + "/Makefile"))
      return QDir::cleanPath(bundled);
    const auto packagedSupport = app.filePath(".support/game");
    if (QFileInfo::exists(packagedSupport + "/CMakeLists.txt") &&
        QFileInfo::exists(packagedSupport + "/Makefile"))
      return QDir::cleanPath(packagedSupport);
    const auto packaged = app.filePath("game");
    if (QFileInfo::exists(packaged + "/CMakeLists.txt") &&
        QFileInfo::exists(packaged + "/Makefile"))
      return QDir::cleanPath(packaged);
    QDir root(app);
    for (int i = 0; i < 8; ++i) {
      if (QFileInfo::exists(root.filePath("CMakeLists.txt")) &&
          QFileInfo::exists(root.filePath("Makefile")))
        return QDir::cleanPath(root.absolutePath());
      if (!root.cdUp())
        break;
    }
    return QDir::cleanPath(app.filePath("../.."));
  }
  QString psprismExecutable() const {
    const QDir app(QCoreApplication::applicationDirPath());
    const auto packaged =
        QDir(bundleRoot())
            .filePath(".support/bin/" + executableName("psprism"));
    if (QFileInfo(packaged).isExecutable())
      return packaged;
    const auto bundled = app.filePath(executableName("psprism"));
    if (QFileInfo(bundled).isExecutable())
      return bundled;
    QDir root(gameRoot());
    for (int i = 0; i < 6; ++i) {
      const auto candidate = root.filePath("toolchain/psprism/build/bin/" +
                                           executableName("psprism"));
      if (QFileInfo(candidate).isExecutable())
        return candidate;
      if (!root.cdUp())
        break;
    }
    return {};
  }
  void openBuildLog() {
    const auto path = gameRoot() + "/logs/launcher-build.log";
    if (!QFileInfo::exists(path)) {
      QMessageBox::information(this, "Build log", "No build has been run yet.");
      return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
  }
  void syncDisplaySettings() {
    auto read = [this](QComboBox *box, const QString &name) {
      QFile file(gameRoot() + "/" + name);
      if (!file.open(QIODevice::ReadOnly))
        return;
      const int index =
          box->findData(QString::fromUtf8(file.readLine(32)).trimmed());
      if (index >= 0 && index != box->currentIndex()) {
        const QSignalBlocker guard(box);
        box->setCurrentIndex(index);
      }
    };
    read(scale_, "render-scale.txt");
    read(display_, "display-scale.txt");
    read(filter_, "filter.txt");
  }

  void saveDisplaySetting(QComboBox *box, const QString &name) {
    writeDisplaySetting(name, box->currentData().toString().toUtf8());
  }
  void writeDisplaySetting(const QString &name, QByteArray value) {
    QSaveFile file(gameRoot() + "/" + name);
    value += '\n';
    if (!file.open(QIODevice::WriteOnly) || file.write(value) != value.size() ||
        !file.commit()) {
      QMessageBox::warning(this, "Display settings", file.errorString());
      syncDisplaySettings();
      return;
    }
    persist();
  }

  void persist() {
    auto s = launcherSettings();
    if (managedData().isEmpty() && !iso_->text().endsWith(".cso", Qt::CaseInsensitive))
      s.setValue("iso", iso_->text());
    s.setValue("fullscreen", fullscreen_->isChecked());
    s.setValue("mute", mute_->isChecked());
    s.setValue("skipLogos", skipLogos_->isChecked());
    s.setValue("playTutorial", !skipTutorial_->isChecked());
    s.setValue("autoload", autoload_->isChecked());
    s.setValue("displayScale", display_->currentData().toString());
    s.setValue("scale", scale_->currentData().toString());
  }
  bool gameReady() const {
    if (!managedData().isEmpty())
      return managedGameComplete(gameRoot() + "/game") &&
             QFileInfo(gameRoot() + "/game/ready").isFile();
    return QFileInfo(gameExecutable()).isExecutable();
  }
  QString gameExecutable() const {
    if (!managedData().isEmpty())
      return gameRoot() + "/game/" + executableName("rengoku");
    return QDir(bundleRoot() + "/.support").filePath(executableName("rengoku"));
  }
  QString pspdecryptPath() const {
    const QDir app(QCoreApplication::applicationDirPath());
    const auto packaged =
        QDir(bundleRoot())
            .filePath(".support/bin/" + executableName("pspdecrypt"));
    if (QFileInfo(packaged).isExecutable())
      return packaged;
    const auto bundled = app.filePath(executableName("pspdecrypt"));
    if (QFileInfo(bundled).isExecutable())
      return bundled;
    QDir root(gameRoot());
    for (int i = 0; i < 6; ++i) {
      const auto candidate =
          root.filePath("toolchain/pspdecrypt/" + executableName("pspdecrypt"));
      if (QFileInfo(candidate).isExecutable())
        return candidate;
      if (!root.cdUp())
        break;
    }
    return {};
  }
  QString buildDirectory() const {
#ifdef Q_OS_WIN
    // Keep CMake's native cache separate from the MinGW cross-build cache.
    return windowsSdk().isEmpty() ? QStringLiteral("build/windows-native")
                                  : QStringLiteral("build/windows-bundled");
#else
    return QStringLiteral("build/linux");
#endif
  }

#ifdef Q_OS_WIN
  QString windowsSdk() const {
    const auto sdk = bundleRoot() + "/.support/sdk";
    for (const QString &file :
         {QStringLiteral("/bin/cmake.exe"), QStringLiteral("/bin/ninja.exe"),
          QStringLiteral("/bin/g++.exe"),
          QStringLiteral("/sdl2/lib/cmake/SDL2/sdl2-config.cmake"),
          QStringLiteral("/ffmpeg/include/libavcodec/avcodec.h")}) {
      if (!QFileInfo(sdk + file).isFile())
        return {};
    }
    return sdk;
  }
#endif

  QStringList missingBuildTools() const {
    QStringList missing;
#ifdef Q_OS_WIN
    if (psprismExecutable().isEmpty())
      missing << "psprism.exe";
    if (pspdecryptPath().isEmpty())
      missing << "pspdecrypt.exe";
    if (windowsSdk().isEmpty()) {
      for (const QString &tool :
           {QStringLiteral("cmake.exe"), QStringLiteral("ninja.exe"),
            QStringLiteral("g++.exe")}) {
        if (QStandardPaths::findExecutable(tool).isEmpty())
          missing << tool;
      }
      if (qEnvironmentVariableIsEmpty("FFMPEG_ROOT"))
        missing << "FFMPEG_ROOT";
    }
#endif
    return missing;
  }

  void begin() {
    const auto missing = missingBuildTools();
    if (!missing.isEmpty()) {
      QMessageBox::information(this, "Build tools required",
                               missing.join(", "));
      return;
    }
    isoPath_ = QFileInfo(iso_->text()).absoluteFilePath();
    if (!QFileInfo(isoPath_).isFile()) {
      QMessageBox::critical(this, "Disc image not found",
                            "Select a readable ISO or CSO first.");
      return;
    }
    inputError_.clear();
    buildLog_.close();
    QDir().mkpath(gameRoot() + "/logs");
    buildLog_.setFileName(gameRoot() + "/logs/launcher-build.log");
    if (!buildLog_.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      QMessageBox::critical(this, "Build log unavailable",
                            "Could not create logs/launcher-build.log.");
      return;
    }
    buildLog_.write("Rengoku build started\nDisc: " + isoPath_.toUtf8() +
                    "\nProject root: " + gameRoot().toUtf8() + "\n\n");
    if (!managedData().isEmpty()) {
      build_->setEnabled(false);
      run_->setEnabled(false);
      stage_ = 3;
      startStep(QCoreApplication::applicationFilePath(),
                {"--prepare", "--game=" + isoPath_}, "Preparing game…");
      return;
    }
    const auto psp = psprismExecutable();
    if (psp.isEmpty()) {
      buildLog_.flush();
      QMessageBox::critical(this, "Builder missing",
                            "The bundled PSPrism executable is missing.");
      return;
    }
    build_->setEnabled(false);
    run_->setEnabled(false);
    stage_ = -1;
    process_->setWorkingDirectory(gameRoot());
    auto env = QProcessEnvironment::systemEnvironment();
    const auto root = QDir(bundleRoot()).filePath(".support/toolchain/psprism");
    if (QFileInfo(root).isDir())
      env.insert("PSPRECOMP_TOOLCHAIN_ROOT", root);
    const auto decryptor = pspdecryptPath();
    if (!decryptor.isEmpty())
      env.insert("PSPRECOMP_PSPDECRYPT", decryptor);
#ifdef Q_OS_WIN
    const auto sdk = windowsSdk();
    if (!sdk.isEmpty())
      env.insert("PATH", QDir::toNativeSeparators(sdk + "/bin") + ";" +
                             env.value("PATH"));
#endif
    process_->setProcessEnvironment(env);
    startStep(QCoreApplication::applicationFilePath(),
              {"--import-disc", isoPath_, gameRoot() + "/disc.iso"},
              "Checking ISO or expanding CSO…");
  }
  QString cmakePath() const {
#ifdef Q_OS_WIN
    const auto sdk = windowsSdk();
    if (!sdk.isEmpty())
      return sdk + "/bin/cmake.exe";
#endif
    const auto bundled = bundleRoot() + "/.support/sdk/usr/bin/cmake";
    return QFileInfo(bundled).isExecutable() ? bundled
                                             : executableName("cmake");
  }
  void startStep(const QString &program, const QStringList &args,
                 const QString &message) {
    status_->setText(message);
    process_->setWorkingDirectory(gameRoot());
    process_->start(program, args);
  }
  void stepFinished(int code) {
    if (code != 0) {
      build_->setEnabled(true);
      run_->setEnabled(gameReady());
      status_->setText("Build failed; check the build log.");
      buildLog_.write(
          ("\nBuild failed at step " + QString::number(stage_) + ".\n")
              .toUtf8());
      buildLog_.flush();
      QMessageBox::critical(
          this, "Build failed",
          !inputError_.isEmpty() ? inputError_ : QString("Build failed. Open the build log for details:\n%1")
              .arg(buildLog_.fileName()));
      return;
    }
    if (stage_ == -1) {
      if (isoPath_.endsWith(".cso", Qt::CaseInsensitive))
        isoPath_ = gameRoot() + "/disc.iso";
      iso_->setText(isoPath_);
      persist();
      stage_ = 0;
      startStep(psprismExecutable(), {"hydrate", "--project", gameRoot(), "--input", isoPath_},
                "Preparing files from ISO…");
      return;
    }
    if (stage_ == 0) {
      stage_ = 1;
#ifdef Q_OS_WIN
      const auto sdk = windowsSdk();
#else
      const auto sdk = bundleRoot() + "/.support/sdk";
#endif
      auto args = configureArgs(gameRoot(), buildDirectory(),
                                bundleRoot() + "/.support", sdk);
      startStep(cmakePath(), args, "Configuring native build…");
      return;
    }
    if (stage_ == 1) {
      stage_ = 2;
      startStep(cmakePath(),
                {"--build", buildDirectory(), "--target", "rengoku", "-j12"},
                "Building game from ISO…");
      return;
    }
    build_->setEnabled(true);
    run_->setEnabled(gameReady());
    for (auto *b : {build_, run_}) {
      b->setProperty("primary", b == run_);
      b->style()->unpolish(b);
      b->style()->polish(b);
      b->update();
    }
    if (managedData().isEmpty())
      rememberDiscImage();
    else
      iso_->setText(gameRoot() + "/game/disc.iso");
    status_->setText("Build complete. Ready to run.");
  }
  QString inputError_;
  QString latestState_;

  QFileInfoList saves() const {
    QDir dir(gameRoot() + "/states");
    auto files = dir.entryInfoList({"*.rgs"}, QDir::Files | QDir::NoSymLinks);
    QDir history(dir.filePath("quicksaves"));
    files += history.entryInfoList({"previous.rgs", "older.rgs"},
                                   QDir::Files | QDir::NoSymLinks);
    std::stable_sort(files.begin(), files.end(),
                     [](const auto &a, const auto &b) {
                       return a.lastModified() > b.lastModified();
                     });
    return files;
  }

  static QString saveTitle(const QFileInfo &file) {
    if (file.dir().dirName() == "quicksaves")
      return file.fileName() == "previous.rgs" ? "Previous quicksave"
                                               : "Older quicksave";
    return file.fileName() == "slot1.rgs" ? "Quicksave"
                                          : file.completeBaseName();
  }

  void refreshContinue() {
    const auto files = saves();
    latestState_ =
        files.isEmpty() ? QString() : files.first().absoluteFilePath();
    const bool resume = autoload_->isChecked() && !files.isEmpty();
    run_->setText(resume ? "▶  CONTINUE" : "▶  RUN");
    run_->setToolTip(!resume ? "Start a new game"
                             : "Load " + saveTitle(files.first()) + " · " +
                                   files.first().lastModified().toString(
                                       "yyyy-MM-dd hh:mm:ss"));
  }

  void browseStates() {
    QDialog dialog(this);
    dialog.setWindowTitle("Save States");
    dialog.resize(610, 535);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(12);
    auto *help = new QLabel(
        "F5 saves  ·  F8 loads the latest quicksave  ·  Two backups are kept");
    layout->addWidget(help);
    auto *list = new QListWidget;
    list->setIconSize(QSize(160, 91));
    list->setStyleSheet(
        "QListWidget {border:1px solid #454b48;} QListWidget:focus {border:2px solid #ffb89f;} QListWidget::item "
        "{padding:8px;border-bottom:1px solid #373e3b;} "
        "QListWidget::item:selected {background:#643125;color:white;}");
    layout->addWidget(list);
    auto *actions = new QHBoxLayout;
    auto *fresh = new QPushButton("New Game");
    auto *name = new QPushButton;
    auto *remove = new QPushButton("Delete…");
    auto *load = new QPushButton("Load State");
    load->setObjectName("action");
    load->setProperty("primary", true);
    for (auto *button : {fresh, name, remove, load}) {
      button->setAutoDefault(false);
      actions->addWidget(button);
    }
    layout->addLayout(actions);
    const auto selected = [list] {
      return list->currentItem()
                 ? list->currentItem()->data(Qt::UserRole).toString()
                 : QString();
    };
    const auto rotating = [&] {
      QFileInfo file(selected());
      return file.fileName().compare("slot1.rgs", Qt::CaseInsensitive) == 0 ||
             file.dir().dirName() == "quicksaves";
    };
    const auto updateActions = [&] {
      name->setText(rotating() ? "Save a Copy…" : "Rename…");
      name->setEnabled(!selected().isEmpty());
      remove->setEnabled(!selected().isEmpty());
      load->setEnabled(!selected().isEmpty() && run_->isEnabled());
      fresh->setEnabled(run_->isEnabled());
    };
    connect(list, &QListWidget::currentRowChanged, &dialog, updateActions);
    const auto populate = [&](const QString &preferred) {
      list->clear();
      int row = 0;
      for (const auto &file : saves()) {
        const auto path = file.absoluteFilePath();
        const auto stamp =
            file.lastModified().toString("ddd, MMM d yyyy  ·  hh:mm:ss");
        QPixmap preview(path + ".bmp");
        if (preview.isNull()) {
          preview = QPixmap(160, 91);
          preview.fill(QColor("#242a29"));
          QPainter painter(&preview);
          painter.setPen(QColor("#aaaead"));
          painter.drawText(preview.rect(), Qt::AlignCenter, "No preview");
        }
        auto *item = new QListWidgetItem(QIcon(preview),
                                         saveTitle(file) + "\n" + stamp, list);
        item->setData(Qt::UserRole, path);
        item->setToolTip(file.fileName());
        item->setData(Qt::UserRole + 1, file.lastModified());
        if (path == preferred)
          row = list->count() - 1;
      }
      if (!list->count()) {
        auto *empty = new QListWidgetItem(
            "Press F5 during gameplay to create your first save state.", list);
        empty->setFlags(Qt::NoItemFlags);
      } else
        list->setCurrentRow(row);
      updateActions();
    };
    populate(latestState_);
    list->setFocus();
    connect(remove, &QPushButton::clicked, &dialog, [&] {
      const auto path = selected();
      if (path.isEmpty())
        return;
      const auto stamp =
          list->currentItem()->data(Qt::UserRole + 1).toDateTime();
      QMessageBox confirm(QMessageBox::Warning, "Delete save state",
                          QString("Permanently delete “%1” and its preview?")
                              .arg(saveTitle(QFileInfo(path))),
                          QMessageBox::Yes | QMessageBox::Cancel, &dialog);
      confirm.setTextFormat(Qt::PlainText);
      confirm.setDefaultButton(QMessageBox::Cancel);
      if (confirm.exec() != QMessageBox::Yes)
        return;
      if (QFileInfo(path).lastModified() != stamp) {
        QMessageBox::warning(
            &dialog, "Save States",
            "The selected save changed. Check the refreshed list.");
      } else if (!QFile::remove(path)) {
        QMessageBox::warning(&dialog, "Save States",
                             "Could not delete this save state.");
      } else if (QFile::exists(path + ".bmp") &&
                 !QFile::remove(path + ".bmp")) {
        QMessageBox::warning(
            &dialog, "Save States",
            "The save was deleted, but its preview could not be removed.");
      }
      refreshContinue();
      populate(latestState_);
      list->setFocus();
    });
    connect(name, &QPushButton::clicked, &dialog, [&] {
      const auto path = selected();
      const bool copy = rotating();
      bool ok = false;
      const auto title =
          QInputDialog::getText(
              &dialog, copy ? "Save a Copy" : "Rename Save State", "Save name",
              QLineEdit::Normal, saveTitle(QFileInfo(path)), &ok)
              .trimmed();
      if (!ok)
        return;
      static const QRegularExpression invalid(
          R"re([<>:"/\\|?*\x00-\x1f]|[.]$|^(slot1|con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|$))re",
          QRegularExpression::CaseInsensitiveOption);
      if (title.isEmpty() || title.size() > 80 || title.contains(invalid)) {
        QMessageBox::warning(&dialog, "Invalid name",
                             "Choose a valid filename of up to 80 characters. "
                             "The name slot1 is reserved.");
        return;
      }
      const auto dest = gameRoot() + "/states/" + title + ".rgs";
      if (dest == path)
        return;
      const auto preview = path + ".bmp";
      const bool hasImage = QFile::exists(preview);
      if (QFile::exists(dest) || QFile::exists(dest + ".bmp") ||
          (hasImage && !QFile::copy(preview, dest + ".bmp"))) {
        QMessageBox::warning(
            &dialog, "Save States",
            "Choose another name or check folder permissions.");
        return;
      }
      if (!(copy ? QFile::copy(path, dest) : QFile::rename(path, dest))) {
        if (hasImage)
          QFile::remove(dest + ".bmp");
        QMessageBox::warning(
            &dialog, "Save States",
            "Could not save the file. Check the name and folder permissions.");
        return;
      }
      if (!copy && hasImage)
        QFile::remove(preview);
      refreshContinue();
      populate(dest);
    });
    connect(fresh, &QPushButton::clicked, &dialog, [&] { dialog.done(2); });
    connect(load, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(list, &QListWidget::itemActivated, load, &QPushButton::click);
    const int result = dialog.exec();
    if (result == QDialog::Rejected)
      return;
    persist();
    launchGame(result == 2 ? QString() : selected());
  }

  void rememberDiscImage() {
    QSaveFile file(gameRoot() + "/disc-image.txt");
    const auto path = isoPath_.toUtf8() + '\n';
    if (!file.open(QIODevice::WriteOnly) || file.write(path) != path.size() ||
        !file.commit())
      qWarning("Cannot save the direct-launch ISO path: %s",
               qPrintable(file.errorString()));
  }

  void launchGame(const QString &state) {
    syncDisplaySettings();
    if (!state.isEmpty() && !QFileInfo(state).isFile()) {
      refreshContinue();
      QMessageBox::warning(
          this, "Save States",
          "This save is no longer available. Choose another save state.");
      return;
    }
    const bool managed = !managedData().isEmpty();
    isoPath_ = QFileInfo(iso_->text()).absoluteFilePath();
    if (!managed && isoPath_.endsWith(".cso", Qt::CaseInsensitive)) {
      QMessageBox::information(this, "Build required", "Choose Build to import the CSO before playing.");
      return;
    }
    if (!managed && !QFileInfo(isoPath_).isFile()) {
      QMessageBox::warning(this, "Disc image not found",
                           "Select your game ISO before running.");
      return;
    }
    QStringList args;
    if (managed)
      args << "--play";
    else
      args << "--disc-image" << isoPath_ << "--disc-root" << gameRoot() + "/disc";
    args << "--scale" << scale_->currentData().toString();
    args << "--display-scale" << display_->currentData().toString();
    args << (fullscreen_->isChecked() ? "--fullscreen" : "--windowed");
    args << (mute_->isChecked() ? "--mute" : "--audio");
    args << (skipLogos_->isChecked() ? "--skip-intro-logos" : "--show-intro-logos");
    args << (skipTutorial_->isChecked() ? "--skip-tutorial-fmv"
                                        : "--play-tutorial-fmv");
    for (int i = 0; i < cheats_.size(); ++i)
      if (cheats_[i]->isChecked())
        args << "--cheat" << rengoku::cheats::choices[i].key;
    if (!state.isEmpty())
      args << "--load-state" << state;
    const auto exe = gameExecutable();
    if (!QFileInfo(exe).isExecutable()) {
      QMessageBox::information(
          this, "Build required",
          "Build the game from your ISO or CSO before running it.");
      return;
    }
    if (managed) {
      // Keep this process alive until the game exits so backups run afterwards.
      hide();
      QCoreApplication::exit(managedLaunch(args));
      return;
    }
    if (!QProcess::startDetached(exe, args, gameRoot())) {
      QMessageBox::critical(this, "Launch failed",
                            "Could not start the native game executable.");
      return;
    }
    rememberDiscImage();
    close();
  }
  QLineEdit *iso_{};
  QCheckBox *fullscreen_{};
  QCheckBox *mute_{};
  QCheckBox *skipLogos_{};
  QCheckBox *skipTutorial_{};
  QComboBox *scale_{};
  QComboBox *display_{};
  QComboBox *filter_{};
  QSlider *smooth_{};
  QCheckBox *autoload_{};
  QList<QCheckBox *> cheats_;

  QLabel *status_{};
  QPushButton *build_{};
  QPushButton *run_{};
  QProcess *process_{};
  QFile buildLog_;
  QString isoPath_;
  int stage_{};
};
// Set plugin paths before QApplication loads a platform backend. The ELF
// RPATH resolves Qt itself, and child processes inherit the build environment.
static void configureBundle() {
#ifdef Q_OS_LINUX
  const auto root = QFileInfo("/proc/self/exe").canonicalPath().toUtf8();
  const auto toolchain = root + "/.support/toolchain/psprism";
  if (QFileInfo(QString::fromUtf8(toolchain)).isDir())
    qputenv("PSPRECOMP_TOOLCHAIN_ROOT", toolchain);
  const auto sdk = root + "/.support/sdk";
  if (!QFileInfo(QString::fromUtf8(sdk)).isDir())
    return;
  auto prepend = [](const char *key, QByteArray paths) {
    const auto old = qgetenv(key);
    if (!old.isEmpty())
      paths += ":" + old;
    qputenv(key, paths);
  };
  prepend("PATH", sdk + "/bin:" + sdk + "/usr/bin");
  prepend("LD_LIBRARY_PATH", sdk + "/usr/lib");
  qputenv("QT_PLUGIN_PATH", sdk + "/usr/lib/qt6/plugins");
  qputenv("QT_QPA_PLATFORM_PLUGIN_PATH",
          sdk + "/usr/lib/qt6/plugins/platforms");
  qputenv("PKG_CONFIG_PATH",
          sdk + "/usr/lib/pkgconfig:" + sdk + "/usr/share/pkgconfig");
  qputenv("PKG_CONFIG_SYSROOT_DIR", sdk);
  qputenv("CMAKE_PREFIX_PATH", sdk + "/usr");
  qputenv("CMAKE_INCLUDE_PATH", sdk + "/usr/include");
  qputenv("CMAKE_LIBRARY_PATH", sdk + "/usr/lib");
  qputenv("CXX", sdk + "/bin/g++");
#endif
}

int main(int argc, char **argv) {
  configureBundle();
#ifdef Q_OS_LINUX
  const auto cacheRoot = managedData();
  if (!cacheRoot.isEmpty() && QDir::isAbsolutePath(cacheRoot))
    qputenv("XDG_CACHE_HOME", (cacheRoot + "/cache").toUtf8());
#endif
  if (argc > 1 && QByteArray(argv[1]) == "--import-disc") {
    QCoreApplication app(argc, argv);
    if (argc != 4)
      return 2;
    QString source = app.arguments().at(2);
    const auto problem = disc::verifyAndImport(source, app.arguments().at(3));
    if (!problem.isEmpty()) {
      fprintf(stderr, "%s\n", qPrintable(problem));
      return 3;
    }
    return 0;
  }
  if (argc > 1 && (QByteArray(argv[1]) == "--prepare" ||
                   QByteArray(argv[1]) == "--play")) {
    QCoreApplication app(argc, argv);
    return managedLaunch(app.arguments().mid(1));
  }
  const auto data = managedData();
  if (!data.isEmpty() && (!QDir::isAbsolutePath(data) || !QDir().mkpath(data))) {
    fprintf(stderr, "Expected a writable absolute RECOMPLAUNCHER_DATA directory.\n");
    return 1;
  }
  QApplication app(argc, argv);
  app.setStyle("Fusion");
  QApplication::setOrganizationName("Rengoku");
  QApplication::setApplicationName("Rengoku Launcher");
  Launcher launcher;
  LauncherNavigation navigation(&launcher);
  launcher.show();
  return app.exec();
}
