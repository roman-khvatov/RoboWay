#pragma once

#include "ui_DialogOptions.h"

#include "common_types.h"

class DialogOptions : public QDialog {
    Q_OBJECT;

    Ui::DialogOptions ui;

    OptionsDef& options;

public:
    DialogOptions(OptionsDef&);

    // Run dialog, fill back all options and return 'true' if reinitialization reqired
    bool run();
};