#include "ModIconPicker.hpp"

#include <QApplication>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QDebug>
#include <QIcon>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMetaObject>
#include <QPixmap>
#include <QPromise>
#include <QPushButton>
#include <QSettings>
#include <QSize>
#include <QVBoxLayout>
#include <memory>

#include "MESWidgets.hpp"
#include "MainWindow.hpp"
#include "consts.hpp"

namespace {

struct IconChoiceState {
  std::optional<std::size_t> selectedIndex;
  bool disableFuturePrompts = false;
};

QString iconLabel(const ModsIndex::IconCandidate& candidate) {
  switch (candidate.source) {
    case ModsIndex::IconSource::WindowIcon:
      return candidate.fromBaseGame
                 ? QObject::tr("Ren'Py window icon (base game)")
                 : QObject::tr("Ren'Py window icon (mod)");
    case ModsIndex::IconSource::MenuLogo:
      return candidate.fromBaseGame
                 ? QObject::tr("Main menu logo (base game)")
                 : QObject::tr("Main menu logo (mod)");
    case ModsIndex::IconSource::WindowsExecutable:
      return QObject::tr("Windows executable icon");
  }
  return QObject::tr("Icon");
}

class ModIconPickerContent final : public DialogContent {
  Q_OBJECT;
public:
  ModIconPickerContent(const std::vector<ModsIndex::IconCandidate>& candidates,
                       std::size_t defaultIndex,
                       const std::shared_ptr<IconChoiceState>& state)
      : m_defaultIndex(defaultIndex), m_state(state) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(10);

    auto* prompt = new QLabel(tr("Choose an icon for this mod:"), this);
    prompt->setWordWrap(true);
    layout->addWidget(prompt);

    auto* choices = new QListWidget(this);
    choices->setIconSize(QSize(64, 64));
    choices->setSelectionMode(QAbstractItemView::SingleSelection);
    choices->setMinimumHeight(190);
    for (std::size_t i = 0; i < candidates.size(); ++i) {
      QPixmap preview;
      preview.loadFromData(candidates[i].imageData);
      auto* item = new QListWidgetItem(QIcon(preview), iconLabel(candidates[i]));
      item->setSizeHint(QSize(100, 72));
      choices->addItem(item);
      if (i == defaultIndex)
        choices->setCurrentItem(item);
    }
    layout->addWidget(choices);

    auto* dontShowAgain = new QCheckBox(tr("Don't show this dialog again"), this);
    connect(dontShowAgain, &QCheckBox::toggled, this,
            [state](bool checked) {
              state->disableFuturePrompts = checked;
            });
    layout->addWidget(dontShowAgain);

    auto* buttons = new QHBoxLayout();
    auto* useAutomatic = new Button(tr("Use automatic"), this);
    auto* useSelected = new Button(tr("Use selected icon"), this);
    buttons->addWidget(useAutomatic);
    buttons->addWidget(useSelected);
    layout->addLayout(buttons);

    connect(useAutomatic, &QPushButton::clicked, this, [this]() {
      m_state->selectedIndex = m_defaultIndex;
      closeDialog();
    });
    connect(useSelected, &QPushButton::clicked, this, [this, choices]() {
      const int row = choices->currentRow();
      if (row < 0)
        return;
      m_state->selectedIndex = static_cast<std::size_t>(row);
      closeDialog();
    });


    // Make the dialog size a bit bigger than the implicit size made from this layout 
    setFixedSize(sizeHint().width() + 40, sizeHint().height() + 20);
  }

private:
  std::size_t m_defaultIndex;
  std::shared_ptr<IconChoiceState> m_state;
};

}

ModsIndex::IconResolver ModIconPicker::makeResolver() {
  return [](const std::vector<ModsIndex::IconCandidate>& candidates,
             std::size_t defaultIndex) {
    auto promise = std::make_shared<QPromise<std::optional<std::size_t>>>();
    promise->start();
    auto future = promise->future();
    auto completeWithDefault = [promise, defaultIndex]() {
      promise->addResult(defaultIndex);
      promise->finish();
    };

    if (!qApp) {
      completeWithDefault();
      return future;
    }

    const bool queued = QMetaObject::invokeMethod(
        qApp,
        [candidates, defaultIndex, promise]() {
          auto* dialogParent = getMainWindow();
          if (!dialogParent) {
            promise->addResult(defaultIndex);
            promise->finish();
            return;
          }

          auto state = std::make_shared<IconChoiceState>();
          auto* content =
              new ModIconPickerContent(candidates, defaultIndex, state);
          Dialog::Options options;
          options.title = QObject::tr("Select mod icon");
          auto dialogFuture =
              Dialog::showContentDialog(dialogParent, content, options);
          dialogFuture.then(qApp, [state, promise]() {
            if (state->disableFuturePrompts) {
              QSettings settings;
              settings.setValue(GSTK_DISABLE_MOD_ICON_DIALOG, true);
            }
            promise->addResult(state->selectedIndex);
            promise->finish();
          });
        },
        Qt::QueuedConnection);

    if (!queued) {
      qWarning("ModIconPicker: failed to queue icon picker on the GUI thread");
      completeWithDefault();
    }
    return future;
  };
}

#include "ModIconPicker.moc"
