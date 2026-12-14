#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleOptionFrame>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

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

class Launcher final : public QWidget {
  Q_OBJECT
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
    QSettings settings("Rengoku", "Rengoku Launcher");
    setStyleSheet(R"(
   QDialog,QDialog QWidget {background:#161a1a;}
   QWidget {color:#e7e6dd;font-size:15px;}
   QLabel#caption {color:#bcbeb5;font-size:11px;font-weight:600;letter-spacing:2px;}
   QLabel#title {font-family:"DejaVu Serif";font-size:61px;letter-spacing:5px;color:#f0ebdc;}
   QLabel#sub {font-size:12px;letter-spacing:4px;font-weight:bold;color:#ea8369;}
   QLineEdit,QComboBox,QPushButton {border:1px solid #505653;background:rgba(21,26,26,220);border-radius:4px;padding:0 12px;min-height:39px;}
   QLineEdit {font-size:14px;selection-background-color:#943321;}
   QComboBox:hover,QLineEdit:hover,QPushButton:hover {background:#272d2b;border-color:#979c93;}
   QComboBox:focus,QLineEdit:focus,QPushButton:focus {border-color:#ff9278;}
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
    auto *layout = new QVBoxLayout(panel);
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
    layout->addWidget(label("PSP DISC IMAGE  /  ISO", "caption"));
    layout->addSpacing(9);
    auto *isoRow = new QHBoxLayout;
    isoRow->setSpacing(8);
    iso_ = new DiscPath(settings.value("iso", "").toString());
    iso_->setPlaceholderText("Select your game ISO");
    iso_->setAccessibleName("PSP disc image");
    iso_->setCursorPosition(iso_->text().size());
    iso_->setToolTip(iso_->text());
    connect(iso_, &QLineEdit::textChanged, iso_, &QWidget::setToolTip);
    auto *browse = new QPushButton("Browse…");
    isoRow->addWidget(iso_, 1);
    isoRow->addWidget(browse);
    layout->addLayout(isoRow);
    layout->addSpacing(21);
    auto *fields = new QHBoxLayout;
    fields->setSpacing(14);
    auto field = [&](QString name, QComboBox *box, int stretch) {
      auto *col = new QVBoxLayout;
      col->setSpacing(9);
      col->addWidget(label(name, "caption"));
      col->addWidget(box);
      box->setAccessibleName(name);
      box->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
      box->setCursor(Qt::PointingHandCursor);
      fields->addLayout(col, stretch);
    };
    state_ = new QComboBox;
    state_->addItem("New game");
    QDir stateDir(gameRoot() + "/states");
    for (const auto &f : stateDir.entryList({"*.rgs"}, QDir::Files, QDir::Name))
      state_->addItem(QFileInfo(f).completeBaseName());
    state_->setCurrentText(settings.value("state", "New game").toString());
    scale_ = new QComboBox;
    scale_->addItem("1×", "1");
    scale_->addItem("2×", "2");
    scale_->setCurrentIndex(settings.value("scale", "2").toString() == "1" ? 0
                                                                           : 1);
    field("CHECKPOINT", state_, 2);
    field("RENDER SCALE", scale_, 1);
    layout->addLayout(fields);
    layout->addSpacing(20);
    rule();
    layout->addSpacing(6);
    fullscreen_ =
        new Switch("Fullscreen", settings.value("fullscreen", false).toBool());
    mute_ =
        new Switch("Mute game audio", settings.value("mute", false).toBool());

    playMovie_ = new Switch("Play tutorial video",
                            settings.value("playTutorial", false).toBool());
    for (auto *sw : {fullscreen_, mute_, playMovie_})
      layout->addWidget(sw);
    layout->addSpacing(6);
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
    layout->addStretch();
    for (auto *b : {browse, build_, run_, openLog})
      b->setCursor(Qt::PointingHandCursor);
    const bool built = QFileInfo(gameExecutable()).isExecutable();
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
          this, "Select your Rengoku PSP ISO", iso_->text(),
          "PSP disc images (*.iso *.ISO);;All files (*)");
      if (!p.isEmpty())
        iso_->setText(p);
    });
    connect(build_, &QPushButton::clicked, this, [this] { begin(); });
    connect(run_, &QPushButton::clicked, this, [this] {
      persist();
      launchGame();
    });
    connect(openLog, &QPushButton::clicked, this, [this] { openBuildLog(); });
    process_->setProcessChannelMode(QProcess::MergedChannels);
    connect(process_, &QProcess::readyReadStandardOutput, this, [this] {
      const auto bytes = process_->readAllStandardOutput();
      if (buildLog_.isOpen()) {
        buildLog_.write(bytes);
        buildLog_.flush();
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
                run_->setEnabled(QFileInfo(gameExecutable()).isExecutable());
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
  void persist() {
    QSettings s("Rengoku", "Rengoku Launcher");
    s.setValue("iso", iso_->text());
    s.setValue("fullscreen", fullscreen_->isChecked());
    s.setValue("mute", mute_->isChecked());
    s.setValue("playTutorial", playMovie_->isChecked());
    s.setValue("scale", scale_->currentData().toString());
    s.setValue("state", state_->currentText());
  }
  QString gameExecutable() const {
    const auto adjacent =
        QDir(bundleRoot()).filePath(executableName("rengoku"));
    if (QFileInfo(adjacent).isExecutable())
      return adjacent;
    return gameRoot() + "/" + buildDirectory() + "/" +
           executableName("rengoku");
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
      QMessageBox::critical(this, "ISO not found",
                            "Select a readable game ISO first.");
      return;
    }
    persist();
    buildLog_.close();
    QDir().mkpath(gameRoot() + "/logs");
    buildLog_.setFileName(gameRoot() + "/logs/launcher-build.log");
    if (!buildLog_.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      QMessageBox::critical(this, "Build log unavailable",
                            "Could not create logs/launcher-build.log.");
      return;
    }
    buildLog_.write("Rengoku build started\nISO: " + isoPath_.toUtf8() +
                    "\nProject root: " + gameRoot().toUtf8() + "\n\n");
    const auto psp = psprismExecutable();
    if (psp.isEmpty()) {
      buildLog_.flush();
      QMessageBox::critical(this, "Builder missing",
                            "The bundled PSPrism executable is missing.");
      return;
    }
    build_->setEnabled(false);
    run_->setEnabled(false);
    stage_ = 0;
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
    startStep(psp, {"hydrate", "--project", gameRoot(), "--input", isoPath_},
              "Preparing files from ISO…");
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
      run_->setEnabled(QFileInfo(gameExecutable()).isExecutable());
      status_->setText("Build failed; check the build log.");
      buildLog_.write(
          ("\nBuild failed at step " + QString::number(stage_) + ".\n")
              .toUtf8());
      buildLog_.flush();
      QMessageBox::critical(
          this, "Build failed",
          QString("Build failed. Open the build log for details:\n%1")
              .arg(buildLog_.fileName()));
      return;
    }
    if (stage_ == 0) {
      stage_ = 1;
      QStringList args{"-S",
                       gameRoot(),
                       "-B",
                       buildDirectory(),
                       "-G",
                       "Ninja",
                       "-DCMAKE_BUILD_TYPE=Release",
                       "-DRGL_DESKTOP_DIALOGS=OFF",
                       "-DRGL_GAME_OUTPUT_DIRECTORY=" + bundleRoot()};
#ifdef Q_OS_WIN
      const auto sdk = windowsSdk();
      if (!sdk.isEmpty()) {
        args << "-DCMAKE_MAKE_PROGRAM:FILEPATH=" + sdk + "/bin/ninja.exe"
             << "-DCMAKE_CXX_COMPILER:FILEPATH=" + sdk + "/bin/g++.exe"
             << "-DSDL2_DIR:PATH=" + sdk + "/sdl2/lib/cmake/SDL2"
             << "-DRGL_FFMPEG_ROOT:PATH=" + sdk + "/ffmpeg";
      }
#else
      const auto sdk = bundleRoot() + "/.support/sdk";
      if (QFileInfo(sdk).isDir()) {
        args << "-DCMAKE_MAKE_PROGRAM:FILEPATH=" + sdk + "/usr/bin/ninja"
             << "-DCMAKE_CXX_COMPILER:FILEPATH=" + sdk + "/bin/g++"
             << "-DPKG_CONFIG_EXECUTABLE:FILEPATH=" + sdk +
                    "/usr/bin/pkg-config";
      }
#endif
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
    run_->setEnabled(QFileInfo(gameExecutable()).isExecutable());
    for (auto *b : {build_, run_}) {
      b->setProperty("primary", b == run_);
      b->style()->unpolish(b);
      b->style()->polish(b);
      b->update();
    }
    status_->setText("Build complete. Ready to run.");
  }
  void launchGame() {
    isoPath_ = QFileInfo(iso_->text()).absoluteFilePath();
    if (!QFileInfo(isoPath_).isFile()) {
      QMessageBox::warning(this, "ISO not found",
                           "Select your game ISO before running.");
      return;
    }
    QStringList args{"--disc-image", isoPath_,
                     "--disc-root",  gameRoot() + "/disc",
                     "--scale",      scale_->currentData().toString()};
    args << (fullscreen_->isChecked() ? "--fullscreen" : "--windowed");
    args << (mute_->isChecked() ? "--mute" : "--audio");
    args << (playMovie_->isChecked() ? "--play-tutorial-fmv"
                                     : "--skip-tutorial-fmv");
    if (state_->currentText() != "New game")
      args << "--load-state"
           << gameRoot() + "/states/" + state_->currentText() + ".rgs";
    qint64 pid = 0;
    const auto exe = gameExecutable();
    if (!QFileInfo(exe).isExecutable()) {
      QMessageBox::information(
          this, "Build required",
          "Build the game from your ISO before running it.");
      return;
    }
    if (!QProcess::startDetached(exe, args, gameRoot(), &pid)) {
      QMessageBox::critical(this, "Launch failed",
                            "Could not start the native game executable.");
      return;
    }
    status_->setText(QString("Rengoku started (process %1).").arg(pid));
  }
  QLineEdit *iso_{};
  QCheckBox *fullscreen_{};
  QCheckBox *mute_{};
  QCheckBox *playMovie_{};
  QComboBox *scale_{};
  QComboBox *state_{};
  QLabel *status_{};
  QPushButton *build_{};
  QPushButton *run_{};
  QProcess *process_{};
  QFile buildLog_;
  QString isoPath_;
  int stage_{};
};
#include "launcher.moc"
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
  QApplication app(argc, argv);
  app.setStyle("Fusion");
  QApplication::setOrganizationName("Rengoku");
  QApplication::setApplicationName("Rengoku Launcher");
  Launcher launcher;
  launcher.show();
  return app.exec();
}
