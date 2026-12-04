#pragma once

#include "ui_PultEmul.h"

#include <QDialog>

class PultEmul : public QDialog {
    Q_OBJECT;

    Ui::PultEmul ui;
    uint32_t highlighted = 0;
    uint32_t tracked = 0;
    int qenc_value = 0;

    QLabel* buttons[12];

    void highlight(int index, bool turn_on);
    void pulse(int index);

public:
    PultEmul();

    void track_button(int index, bool turn_on); // index of -1 turn on/off ALL buttons
    void push_button(int index);
    void release_button(int index);
    void arep_push_button(int index);
    void qenc_do(int value);
};