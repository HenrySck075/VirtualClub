#include "About.hpp"

#include <QLabel>
#include <QVBoxLayout>

#include "../ui/GradientBackground.hpp"
#include "../ui/IconButton.hpp"
#include "../ui/Router.hpp"
#include "../utils/LucideIcons.hpp"

AboutScreen::AboutScreen(Router* router, QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  constexpr int margin = 24;
  layout->setContentsMargins(margin, margin, margin, margin);

  auto* content = new QWidget(this);
  setupGradientWidget(content);
  layout->addWidget(content);

  auto* contentLayout = new QVBoxLayout(content);
  constexpr int contentMargin = 16;
  contentLayout->setContentsMargins(contentMargin, contentMargin, contentMargin, contentMargin);
  contentLayout->setSpacing(8);
  contentLayout->setAlignment(Qt::AlignTop);

  auto* backButton = new IconButton(LucideIcons::arrow_left, content);
  backButton->setToolTip(tr("Back"));
  backButton->setAccessibleName(tr("Back"));
  contentLayout->addWidget(backButton, 0, Qt::AlignLeft);
  connect(backButton, &QPushButton::clicked, this, [router] {
    router->navigate("/home");
  });

  auto* nameLabel = new QLabel(tr("VirtualClub"), content);
  nameLabel->setFont(QFont("Quicksand", 20, QFont::Weight::Bold));
  contentLayout->addWidget(nameLabel);

  auto* descriptionLabel = new QLabel(tr("A Ren'Py mod manager."), content);
  contentLayout->addWidget(descriptionLabel);

  auto* versionLabel = new QLabel(tr("Version %1").arg(QStringLiteral(MVC_VERSION)), content);
  contentLayout->addWidget(versionLabel);
}
