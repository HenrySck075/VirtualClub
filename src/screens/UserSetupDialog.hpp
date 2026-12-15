#pragma once

#include <QFuture>

QFuture<void> showUserSetupDialogIfNeeded(bool force = false);
