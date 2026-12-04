#pragma once
#include <Windows.h>
#include "CH347DLL_EN.H"

#include <QtWidgets/QMainWindow>
#include <QThread>

#include "ui_ButtonTest.h"

#include "common_types.h"

#include "PultEmul.h"

class GPIOStateSender : public QObject {
    Q_OBJECT
public:

signals:
    void send_gpio_value(bool);
};

class UARTWorker : public QObject {
    Q_OBJECT
public:

    void run();
signals:
    void send_uart_data(QByteArray);
    void send_uart_error();
};

enum MessageLevel {
    ML_Info,
    ML_Error,
    ML_Comment
};

class ButtonTest : public QMainWindow
{
    Q_OBJECT

    PultEmul* pult_emul;

    OptionsDef options;
    QByteArray uart_buffer;
    QThread* uart_thread = NULL;

    bool ch347_initialized = false;
    bool first_init = true;
    bool interrupt_value = false;
    bool starting_interrupt_value = false;

    void dump_info(mDeviceInforS&);

    void enable_ui(bool);
    void run_emulation();

    void closeEvent(QCloseEvent* event);
    void close_ch347_imp();

    // Decode sended part of I2C communication.
    // Print it to Actions pane
    // Parameter - data to decode (index 0 - I2C address)
    void i2c_decode_send_part(QByteArray);

    // The same for recieved part (index 0 - first byte of data, there is no I2C address
    // Return size of queue of button press info to recieve (low byte). Return -1 if data ends with NOPs
    int i2c_decode_recieve_part(QByteArray);

    // Wrap for i2c_decode_* funcs
    // Get both in & out data arrays, print combined line in Action Pane and decode them through i2c_decode_send_part & i2c_decode_recieve_part
    // Return return value from i2c_decode_recieve_part or -2 if i2c_decode_recieve_part not called
    int i2c_decode(QByteArray sent_data, QByteArray recv_data, int ack_cnt);

    QByteArray i2c_addr(bool is_read_req);

    // Run I2C exchage.
    // Dump to Actions pane and return value from i2c_decode/i2c_decode_recieve_part call (or -3 if error in i2c_exchange)
    int i2c_exchange(QByteArray sent_data, int recv_data_len);

    // Read data while available
    void i2c_read_all();

    // Get data to send to I2C interface
    // Return data byte(s) or empty array if contents of tab is invalid
    QByteArray get_data_to_send(QString& err_msg, int tab_index=-1);
    QList<std::pair<QByteArray, int>> process_custom_cmd(); // Process text from 'Custom' tab

    // Callbacks for decoder of input I2C packet
    void decoded_qenc(int);
    void decoded_button(int index, int action);
    void decoded_data_len(int) {}
    void encoded_btn_setup(int btn_index, int mask);

    void update_page_arep();
    void update_page_buttons();

public:
    ButtonTest(QWidget *parent = nullptr);
    ~ButtonTest();

    void open_ch347();
    void close_ch347();

    void message(QString msg, MessageLevel level = ML_Info);

public slots:

    void on_actionOptions_triggered();
    void on_actionFull_Test_triggered();
    void on_actionReload_triggered() {close_ch347(); open_ch347();}
    void on_SendButton_clicked();
    void on_ReadButton_clicked();
    void set_gpio_value(bool);
    void incoming_uart_msg(QByteArray);

private:
    Ui::ButtonTestClass ui;
};

