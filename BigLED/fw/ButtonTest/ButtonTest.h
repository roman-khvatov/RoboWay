#pragma once
#include <Windows.h>
#include "CH347DLL_EN.H"

#include <QtWidgets/QMainWindow>
#include "ui_ButtonTest.h"

#include "common_types.h"

#include "PultEmul.h"

class GPIOStateSender : public QObject {
    Q_OBJECT
public:

signals:
    void send_gpio_value(bool);
};


enum MessageLevel {
    ML_Info,
    ML_Error
};

class ButtonTest : public QMainWindow
{
    Q_OBJECT

    PultEmul* pult_emul;

    OptionsDef options;

    bool ch347_initialized = false;
    bool first_init = true;
    bool interrupt_value = false;
    bool starting_interrupt_value = false;

    void dump_info(mDeviceInforS&);

    void enable_ui(bool);
    void run_emulation();

    void closeEvent(QCloseEvent* event);

public:
    ButtonTest(QWidget *parent = nullptr);
    ~ButtonTest();

    void open_ch347();
    void close_ch347();

    void message(QString msg, MessageLevel level = ML_Info);

public slots:

    void on_actionOptions_triggered();
    void on_actionFull_Test_triggered();
    void set_gpio_value(bool);

private:
    Ui::ButtonTestClass ui;
};

