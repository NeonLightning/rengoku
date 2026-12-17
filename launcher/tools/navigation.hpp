#pragma once

#define SDL_MAIN_HANDLED
#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QSlider>
#include <QTimer>
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>

// Translate controller actions to Qt events inside this process only.
class LauncherNavigation final : public QObject {
  struct Pad {
    SDL_GameController *handle;
    int direction = 0;
    int axis = 0;
    qint64 repeatAt = 0;
    unsigned buttons = 0;
    bool armed = false;
  };
  std::map<SDL_JoystickID, Pad> pads;
  QElapsedTimer clock;
  QTimer timer;
  QPointer<QWidget> lastWindow;
  bool initialized = false;

  void discover() {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
      const auto id = SDL_JoystickGetDeviceInstanceID(i);
      if (id < 0 || pads.contains(id) || !SDL_IsGameController(i))
        continue;
      if (auto *handle = SDL_GameControllerOpen(i))
        pads.emplace(id, Pad{handle});
    }
  }

  static int direction(Pad &p) {
    auto pressed = [&](auto button) {
      return SDL_GameControllerGetButton(p.handle, button);
    };
    if (pressed(SDL_CONTROLLER_BUTTON_DPAD_UP))
      return Qt::Key_Up;
    if (pressed(SDL_CONTROLLER_BUTTON_DPAD_DOWN))
      return Qt::Key_Down;
    if (pressed(SDL_CONTROLLER_BUTTON_DPAD_LEFT))
      return Qt::Key_Left;
    if (pressed(SDL_CONTROLLER_BUTTON_DPAD_RIGHT))
      return Qt::Key_Right;
    int x = SDL_GameControllerGetAxis(p.handle, SDL_CONTROLLER_AXIS_LEFTX);
    int y = SDL_GameControllerGetAxis(p.handle, SDL_CONTROLLER_AXIS_LEFTY);
    if (std::max(std::abs(x), std::abs(y)) < 10500)
      p.axis = 0;
    else if (std::max(std::abs(x), std::abs(y)) >= 18500) {
      if (std::abs(x) > std::abs(y) + 3000)
        p.axis = x < 0 ? Qt::Key_Left : Qt::Key_Right;
      else if (std::abs(y) > std::abs(x) + 3000)
        p.axis = y < 0 ? Qt::Key_Up : Qt::Key_Down;
    }
    return p.axis;
  }

  void poll() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_CONTROLLERDEVICEADDED)
        discover();
    }
    auto *window = QApplication::activePopupWidget();
    if (!window)
      window = QApplication::activeModalWidget();
    if (!window)
      window = QApplication::activeWindow();
    const bool active =
        window && !window->isMinimized() &&
        QGuiApplication::applicationState() == Qt::ApplicationActive;
    const bool changed = lastWindow != window;
    lastWindow = window;
    int key = 0;
    for (auto it = pads.begin(); it != pads.end();) {
      Pad &p = it->second;
      if (!SDL_GameControllerGetAttached(p.handle)) {
        SDL_GameControllerClose(p.handle);
        it = pads.erase(it);
        continue;
      }
      ++it;
      constexpr std::array bindings{
          std::pair{SDL_CONTROLLER_BUTTON_B, Qt::Key_Escape},
          std::pair{SDL_CONTROLLER_BUTTON_A, Qt::Key_Return},
          std::pair{SDL_CONTROLLER_BUTTON_LEFTSHOULDER, Qt::Key_Backtab},
          std::pair{SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, Qt::Key_Tab}};
      unsigned buttons = 0;
      for (size_t i = 0; i < bindings.size(); ++i)
        if (SDL_GameControllerGetButton(p.handle, bindings[i].first))
          buttons |= 1u << i;
      const int dir = direction(p);
      if (!active || changed)
        p.armed = false;
      if (!p.armed) {
        p.armed = active && !buttons && !dir;
      } else {
        for (size_t i = 0; i < bindings.size() && !key; ++i)
          if (buttons & ~p.buttons & (1u << i))
            key = bindings[i].second;
        if (!key && dir && !buttons &&
            (dir != p.direction || clock.elapsed() >= p.repeatAt)) {
          key = dir;
          p.repeatAt = clock.elapsed() + (dir == p.direction ? 145 : 440);
        }
      }
      p.buttons = buttons;
      p.direction = dir;
    }
    if (!key || !active)
      return;
    QWidget *target = window->focusWidget();
    if (!target)
      target = window;
    for (auto type : {QEvent::KeyPress, QEvent::KeyRelease})
      QCoreApplication::postEvent(target,
                                  new QKeyEvent(type, key, Qt::NoModifier));
  }

  bool eventFilter(QObject *object, QEvent *event) override {
    if (event->type() != QEvent::KeyPress || QApplication::activePopupWidget())
      return false;
    auto *focus = qobject_cast<QWidget *>(object);
    if (!focus || focus != QApplication::focusWidget())
      return false;
    auto *key = static_cast<QKeyEvent *>(event);
    if (key->modifiers() &
        (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
      return false;
    const int k = key->key();
    const bool enter = k == Qt::Key_Return || k == Qt::Key_Enter;
    auto *button = qobject_cast<QAbstractButton *>(focus);
    auto *combo = qobject_cast<QComboBox *>(focus);
    if (enter && (button || combo)) {
      if (!key->isAutoRepeat()) {
        if (button)
          button->click();
        else
          combo->showPopup();
      }
      return true;
    }
    const bool vertical = k == Qt::Key_Down || k == Qt::Key_Up;
    const bool horizontal = k == Qt::Key_Left || k == Qt::Key_Right;
    if (!vertical && !horizontal)
      return false;
    bool forward = k == Qt::Key_Down || k == Qt::Key_Right;
    if (horizontal && combo) {
      combo->setCurrentIndex(qBound(
          0, combo->currentIndex() + (forward ? 1 : -1), combo->count() - 1));
      return true;
    }
    if (horizontal &&
        (qobject_cast<QSlider *>(focus) || qobject_cast<QLineEdit *>(focus)))
      return false;
    if (auto *list = qobject_cast<QListWidget *>(focus)) {
      if (vertical && (forward ? list->currentRow() + 1 < list->count()
                               : list->currentRow() > 0))
        return false;
    } else if (!button && !combo && !qobject_cast<QSlider *>(focus) &&
               !qobject_cast<QLineEdit *>(focus))
      return false;
    // Follow the explicit visual tab order, skipping hidden pages and disabled
    // actions.
    auto *next = focus;
    do {
      next = forward ? next->nextInFocusChain() : next->previousInFocusChain();
      if (next->isVisible() && next->isEnabled() &&
          next->window() == focus->window() &&
          (next->focusPolicy() & Qt::TabFocus)) {
        next->setFocus(forward ? Qt::TabFocusReason : Qt::BacktabFocusReason);
        break;
      }
    } while (next != focus);
    return true;
  }

public:
  explicit LauncherNavigation(QWidget *launcher) : QObject(launcher) {
    qApp->installEventFilter(this);
    SDL_SetMainReady();
    // Qt owns the native window. SDL has no focused SDL window of its own.
    // Gate every action on Qt's active application and window above.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    initialized = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
    if (!initialized) {
      qWarning("Controller initialization failed: %s", SDL_GetError());
      return;
    }
    discover();
    clock.start();
    connect(&timer, &QTimer::timeout, this, [this] { poll(); });
    timer.start(16);
  }

  ~LauncherNavigation() override {
    timer.stop();
    for (auto &entry : pads)
      SDL_GameControllerClose(entry.second.handle);
    if (initialized)
      SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  }
};
