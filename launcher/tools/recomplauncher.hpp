#pragma once
#include <QCryptographicHash>
#include <QDirIterator>
#include <QLockFile>
#include <QThread>
#include <cstdio>

static QStringList configureArgs(const QString &source, const QString &build,
                                 const QString &output, const QString &sdk) {
  QStringList args{"-S",
                   source,
                   "-B",
                   build,
                   "-G",
                   "Ninja",
                   "-DCMAKE_BUILD_TYPE=Release",
                   "-DRGL_DESKTOP_DIALOGS=OFF",
                   "-DRGL_GAME_OUTPUT_DIRECTORY=" + output};
#ifdef Q_OS_WIN

  if (!sdk.isEmpty()) {
    args << "-DCMAKE_MAKE_PROGRAM:FILEPATH=" + sdk + "/bin/ninja.exe"
         << "-DCMAKE_CXX_COMPILER:FILEPATH=" + sdk + "/bin/g++.exe"
         << "-DSDL2_DIR:PATH=" + sdk + "/sdl2/lib/cmake/SDL2"
         << "-DRGL_FFMPEG_ROOT:PATH=" + sdk + "/ffmpeg";
  }
#else

  if (!sdk.isEmpty() && QFileInfo(sdk).isDir()) {
    args << "-DCMAKE_MAKE_PROGRAM:FILEPATH=" + sdk + "/usr/bin/ninja"
         << "-DCMAKE_CXX_COMPILER:FILEPATH=" + sdk + "/bin/g++"
         << "-DPKG_CONFIG_EXECUTABLE:FILEPATH=" + sdk + "/usr/bin/pkg-config";
  }
#endif
  return args;
}

static QString managedData() {
  return QDir::fromNativeSeparators(qEnvironmentVariable("RECOMPLAUNCHER_DATA"));
}

static bool managedGameComplete(const QString &game) {
  return QFileInfo(game + "/" + executableName("rengoku")).isExecutable() &&
         QFileInfo(game + "/disc.iso").isFile() &&
         QFileInfo(game + "/guest_image.bin").isFile() &&
         QFileInfo(game + "/relocations.bin").isFile() &&
         QFileInfo(game + "/disc/UMD_DATA.BIN").isFile() &&
         QFileInfo(game + "/disc/PSP_GAME/USRDIR").isDir();
}

// Shared by Easy Setup and the GUI when the player skips Easy Setup.
static int managedLaunch(QStringList args) {
  const bool prepare = args.takeFirst() == "--prepare";
  const QString data = managedData();
  auto error = [](QString message, int code = 1) {
    fprintf(stderr, "%s\n", message.toUtf8().constData());
    return code;
  };
  auto progress = [](const char *line) {
    printf("progress %s\n", line);
    fflush(stdout);
  };
  if (data.isEmpty() || !QDir::isAbsolutePath(data))
    return error("Expected an absolute RECOMPLAUNCHER_DATA folder.");
  const QString support = QCoreApplication::applicationDirPath() + "/.support";
  const QString sdk = support + "/sdk", game = data + "/game",
                build = data + "/cache/native";
  const QString iso = game + "/disc.iso", stamp = game + "/ready",
                exe = game + "/" + executableName("rengoku");
  const QString logDir = data + "/logs";
  if (!QDir().mkpath(logDir) || !QDir().mkpath(data + "/states"))
    return error("Cannot create " + logDir);
  QLockFile lock(data + "/rengoku.lock");
  if (!lock.tryLock(0))
    return error("Another Rengoku session is using this folder.", 21);
  QProcess process;
  process.setWorkingDirectory(data);
  process.setProcessChannelMode(QProcess::MergedChannels);
  auto rotate = [&](const QString &name) {
    const QString path = logDir + "/" + name + ".log";
    if (QFile::exists(path)) {
      QFile::remove(path + ".2");
      QFile::rename(path + ".1", path + ".2");
      QFile::rename(path, path + ".1");
    }
    return path;
  };
  if (!prepare) {
    if (!managedGameComplete(game) || !QFileInfo(stamp).isFile())
      return error("Run Easy Setup before playing.", 20);
    if (qgetenv("RECOMPLAUNCHER_MODE") == "bigpicture" &&
        !args.contains("--windowed") && !args.contains("--fullscreen"))
      args.prepend("--fullscreen");
    args << "--disc-image" << iso << "--disc-root" << game + "/disc"
         << "--writable-root" << data + "/ms0";
    process.setStandardOutputFile(rotate("game"));
    process.start(exe, args);
    if (!process.waitForFinished(-1) ||
        process.exitStatus() != QProcess::NormalExit)
      return error("Game stopped. See " + logDir + "/game.log");
    return process.exitCode();
  }
  QString source = iso;
  if (args.size() == 1 && args.first().startsWith("--game="))
    source = QDir::fromNativeSeparators(args.first().mid(7));
  else if (!args.isEmpty())
    return error("Expected --game=PATH");
  const QString wrong =
      "wrong-input game Select the US Rengoku PSP ISO (ULUS10013).";
  progress("0.02 Checking the disc image");
  auto digest = [](const QString &path) {
    QFile input(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!input.open(QIODevice::ReadOnly) || !hash.addData(&input))
      return QByteArray();
    return hash.result().toHex();
  };
  if (!QFileInfo(source).isFile() ||
      !source.endsWith(".iso", Qt::CaseInsensitive))
    return error(wrong);
  QFile image(source);
  if (!image.open(QIODevice::ReadOnly) || !image.seek(16 * 2048 + 1) ||
      image.read(5) != "CD001")
    return error(wrong);
  image.close();
  const auto hash = digest(source);
  if (hash.isEmpty())
    return error(wrong);
  const QString prism = support + "/bin/" + executableName("psprism");
  const QStringList files = {"CMakeLists.txt", "Makefile", "project.toml",
                             "platform/linux/launch_options.hpp"};
  // Only rebuild when the disc, native target or build inputs change.
  QCryptographicHash fingerprint(QCryptographicHash::Sha256);
  fingerprint.addData("rgl-1:" + hash + digest(prism) +
                      digest(support + "/bin/" + executableName("pspdecrypt")));
  for (const auto &file : files)
    fingerprint.addData(digest(support + "/game/" + file));
  const auto toolchain = support + "/toolchain/psprism";
  QStringList sources;
  QDirIterator it(toolchain, QDir::Files | QDir::NoSymLinks,
                  QDirIterator::Subdirectories);
  while (it.hasNext())
    sources << it.next();
  sources.sort();
  for (const auto &file : sources) {
    fingerprint.addData(file.mid(toolchain.size()).toUtf8());
    fingerprint.addData(digest(file));
  }
  // Linux links these archives instead of compiling the runtime sources.
  for (const auto &lib : {"libRengokuRuntime.a", "librengoku_atrac.a"})
    fingerprint.addData(digest(support + "/prebuilt/" + lib));
  const auto identity = fingerprint.result().toHex();
  QFile ready(stamp);
  if (managedGameComplete(game) && ready.open(QIODevice::ReadOnly) &&
      ready.readAll() == identity && (source == iso || digest(iso) == hash)) {
    progress("1 Already built");
    return 0;
  }
  ready.close();
  if (!QDir().mkpath(game + "/platform/linux"))
    return error("Cannot create " + game);

  for (auto &dir : QDir(data).entryInfoList(
           {".game.hydrate-*"}, QDir::Dirs | QDir::Hidden | QDir::NoSymLinks))
    QDir(dir.absoluteFilePath()).removeRecursively();
  auto copy = [](QString from, QString to) {
    QFile input(from);
    QSaveFile out(to);
    if (!input.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly))
      return false;
    while (!input.atEnd()) {
      auto bytes = input.read(1024 * 1024);
      if (bytes.isEmpty() || out.write(bytes) != bytes.size())
        return false;
    }
    return out.commit();
  };
  // Invalidate before replacing even the first staged file.
  if (ready.exists() && !ready.remove())
    return error("Cannot clear previous build marker.");
  for (const auto &file : files)
    if (!copy(support + "/game/" + file, game + "/" + file))
      return error("Cannot stage " + file);
  QFile log(rotate("prepare"));
  if (!log.open(QIODevice::WriteOnly | QIODevice::Truncate))
    return error(log.errorString());
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("PSPRECOMP_TOOLCHAIN_ROOT", support + "/toolchain/psprism");
  env.insert("PSPRECOMP_PSPDECRYPT",
             support + "/bin/" + executableName("pspdecrypt"));
#ifdef Q_OS_WIN
  const QString cmake = sdk + "/bin/cmake.exe";
  env.insert("PATH",
             QDir::toNativeSeparators(sdk + "/bin") + ";" + env.value("PATH"));
#else
  const QString cmake = QFileInfo(sdk + "/usr/bin/cmake").isExecutable()
                            ? sdk + "/usr/bin/cmake"
                            : "cmake";
#endif
  process.setProcessEnvironment(env);
  process.setWorkingDirectory(game);
  QByteArray tail;
  auto run = [&](QString program, QStringList params) {
    tail.clear();
    process.start(program, params);
    if (!process.waitForStarted()) {
      tail = process.errorString().toUtf8();
      return false;
    }
    while (process.state() != QProcess::NotRunning) {
      process.waitForReadyRead(1000);
      auto out = process.readAll();
      log.write(out);
      log.flush();
      tail = (tail + out).right(3000);
    }
    return process.exitStatus() == QProcess::NormalExit &&
           process.exitCode() == 0;
  };
  progress("0.08 Validating ULUS10013 and recompiling");
  if (!run(prism, {"hydrate", "--project", game, "--input", source})) {
    if (tail.contains("wrong game disc") || tail.contains("ISO 9660") ||
        tail.contains("input kind"))
      return error(wrong);
    return error(QString::fromUtf8(tail) + "\nDisc preparation failed. See " +
                 log.fileName());
  }
  if (source != iso && !copy(source, iso))
    return error("Cannot retain the disc in " + game);
  progress("0.30 Configuring the native build");
  // CMake caches absolute paths. Reconfigure after moving the library.
  QFile cache(build + "/CMakeCache.txt");
  if (cache.open(QIODevice::ReadOnly)) {
    auto old = cache.readAll();
    cache.close();
    if (!old.contains("CMAKE_HOME_DIRECTORY:INTERNAL=" + game.toUtf8()) &&
        !QDir(build).removeRecursively())
      return error("Cannot reset " + build);
  }
  auto config = configureArgs(game, build, game, sdk);
  config << "-DRGL_PREBUILT_RUNTIME_DIR=" + support + "/prebuilt";
  if (!run(cmake, config))
    return error(QString::fromUtf8(tail) + "\nConfiguration failed. See " +
                 log.fileName());
  progress("0.40 Compiling the game");
  if (!run(cmake, {"--build", build, "--target", "rengoku",
                   "-j" + QString::number(
                              qBound(1, QThread::idealThreadCount(), 12))}) ||
      !managedGameComplete(game))
    return error(QString::fromUtf8(tail) + "\nBuild failed. See " +
                 log.fileName());
  QSaveFile marker(stamp);
  if (!marker.open(QIODevice::WriteOnly) ||
      marker.write(identity) != identity.size() || !marker.commit())
    return error("Cannot record completed build.");
  progress("1 Ready to play");
  return 0;
}
