#include "UserSetupDialog.hpp"
#include "ui/IconButton.hpp"
#include "ui/MESWidgets.hpp"
#include "ui/PixmapWidget.hpp"
#include "utils/LucideIcons.hpp"
#include "utils/ProfileSettings.hpp"
#include "utils/ProfileSingleApp.hpp"
#include "consts.hpp"
#include "utils/utils.hpp"
#include <QLineEdit>

class UserSetupDialogContent : public DialogContent {
public:
  UserSetupDialogContent() {
    setWindowTitle("Setup user");
    auto s = ProfileSettings::get();
    setAllowClosing(s->contains(STK_BASEPATH));

    auto* layout = new QVBoxLayout(this);
    layout->setAlignment(Qt::AlignTop);
    layout->setContentsMargins(12, 12, 12, 12);

    auto* profilePic = new PixmapWidget(this);
    profilePic->setPixmap(QPixmap(s->value(STK_PFP, ":/defaultuserprofile.png").toString()));
    profilePic->setStyleSheet(QString("border-radius: 50px"));
    profilePic->setFixedSize({100,100});

    auto* pfpChangeButton = new IconButton(LucideIcons::pen);
    connect(pfpChangeButton, &Button::clicked, this, [this, s, profilePic](){
      if (askForProfilePictureChange()) {
        profilePic->setPixmap(QPixmap(s->value(STK_PFP, ":/defaultuserprofile.png").toString()));
      }
    });

    layout->addWidget(profilePic, 0, Qt::AlignHCenter);
    layout->addWidget(pfpChangeButton, 0, Qt::AlignHCenter);

    auto* nameEdit = new QLineEdit(s->value(STK_DISPLAYNAME, ProfileSingleApp::instance()->profileName()).toString(), this);
    nameEdit->setFont(QFont("Quicksand", 12, QFont::Bold));
    nameEdit->setAlignment(Qt::AlignCenter);
    connect(nameEdit, &QLineEdit::textEdited, this, [s](const QString& text) {
      s->setValue(STK_DISPLAYNAME, text);
    });
    layout->addWidget(nameEdit);

    auto* basePathLabel = new QLabel("Base game's path (Required)", this);
    basePathLabel->setFont(QFont("Quicksand", 10, QFont::Bold));
    layout->addWidget(basePathLabel);

    auto* basePathText = new QLabel(s->value(STK_BASEPATH).toString(), this);
    basePathText->setWordWrap(true);
    layout->addWidget(basePathText);

    auto* changeButton = new Button("Change", LucideIcons::folder, this);
    layout->addWidget(changeButton, 0, Qt::AlignHCenter);
    connect(changeButton, &QPushButton::clicked, this, [this, basePathText,s]() {
      askForBasePathChange();
      basePathText->setText(s->value(STK_BASEPATH).toString());
      setAllowClosing(s->contains(STK_BASEPATH));
    });
  }
};

QFuture<void> showUserSetupDialogIfNeeded(bool force) {
  auto s = ProfileSettings::get();

  if (!force) {
    if (s->contains(STK_BASEPATH)) {
      QPromise<void> promise;
      promise.start();
      promise.finish();
      return promise.future();
    }
  }

  return Dialog::showContentDialog(
      nullptr, new UserSetupDialogContent(),
      Dialog::Options{.size = {451, 600}});
}

