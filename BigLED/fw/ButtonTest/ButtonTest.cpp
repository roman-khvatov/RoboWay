#include "ButtonTest.h"
#include "DialogOptions.h"

#define GPIO_N 6
#define I2C_DEF_ADDR1 0x54
#define I2C_DEF_ADDR2 0x56

static GPIOStateSender* local_gpio_sender;
static bool local_gpio_sender_in_thread;
static UARTWorker* local_uart_worker;

ButtonTest::ButtonTest(QWidget *parent)
    : QMainWindow(parent)
{
    ui.setupUi(this);
    pult_emul = new PultEmul;

    enable_ui(false);
    open_ch347();
}

ButtonTest::~ButtonTest()
{}

void ButtonTest::closeEvent(QCloseEvent* event)
{
    if (ch347_initialized) close_ch347_imp();
    QMainWindow::closeEvent(event);
}

void ButtonTest::enable_ui(bool enable)
{
    ui.SendButton->setEnabled(enable);
    ui.ReadButton->setEnabled(enable);
    ui.actionFull_Test->setEnabled(enable);
    if (!enable) pult_emul->hide();
}

static void gpio_int_routine(unsigned char* buffer)
{
    bool value = (buffer[GPIO_N] >> 6) & 1;
    if (!local_gpio_sender_in_thread)
    {
        local_gpio_sender->moveToThread(QThread::currentThread());
        local_gpio_sender_in_thread = true;
    }
    emit local_gpio_sender->send_gpio_value(value);
}

void ButtonTest::open_ch347()
{
    if (ch347_initialized) return;
    mDeviceInforS info;

    if (CH347Uart_Open(0) == INVALID_HANDLE_VALUE)
    {
        message("UART Open falure - open canceled", ML_Error);
        CH347CloseDevice(0);
        return;
    }

    if (CH347OpenDevice(0) == INVALID_HANDLE_VALUE)
    {
        message("Can't open CH347", ML_Error);
        return;
    }

    message("CH347 opened");

    CH347GetDeviceInfor(0, &info);
    dump_info(info);
    CH347Uart_GetDeviceInfor(0, &info);
    message(QString("  UART Description: ") + info.FuncDescStr);

    if (!CH347I2C_Set(0, 2)) // 400 KHz
    {
        message("I2C Set (400KHz) falure - open canceled", ML_Error);
        CH347CloseDevice(0);
        return;
    }

    do {
        if (!CH347Uart_SetTimeout(0,        // Specify the device number
            500, // Specifies the timeout for USB to write data blocks, in milliseconds mS,0xFFFFFFFF specifies no timeout (default)
            500)) // Specifies the timeout for USB to read data blocks, in milliseconds mS,0xFFFFFFFF specifies no timeout (default)
        {
            message("Can't set UART timeouts", ML_Error);
            break;
        }

        // Set UART configuration
        if (!CH347Uart_Init(0,       // Specify the device number
            options.uart_baud,     // Baud rate
            8,     // Data bits (5,6,7,8,16)
            0,       // Check bit (0:None; 1:Odd; 2:Even; 3:Mark; 4:Space)
            0,     // Stop bits  0:1 Stop bit; 1:1.5 stop bit; 2:2 stop bit);
            10)) // Byte Timeout duration, in unit of 100uS
        {
            message("Can't config UART", ML_Error);
            break;
        }

        if (!CH347GPIO_Set(0,
            1 << GPIO_N,      // Data validity flag: The corresponding bits 0-7 correspond to GPIO0-7.
            0,   // Sets the I/O direction, with pin 0 corresponding to input and pin 1 corresponding to output. Gpio0-7 corresponds to bits 0-7.
            0xFF)) // Outputs data. If the I/O direction is output, then a pin outputs low level at a clear 0 and high level at a position 1
        {
            message("Can't set GPIO", ML_Error);
            break;
        }
        
        uint8_t dirs;
        uint8_t data;
        if (!CH347GPIO_Get(0, &dirs, &data))
        {
            message("Can't fetch GPIO status", ML_Error);
            break;
        }
        set_gpio_value((data >> GPIO_N) & 1);

        local_gpio_sender = new GPIOStateSender;
        local_gpio_sender_in_thread = false;
        connect(local_gpio_sender, SIGNAL(send_gpio_value(bool)), this, SLOT(set_gpio_value(bool)), Qt::QueuedConnection);
        local_gpio_sender->moveToThread(NULL);

        // Set GPIO interrupt service routine
        if (!CH347SetIntRoutine(0,                     // Specify the device number
            GPIO_N,                   // INT0 GPIO pin number greater than 7: Disable this interrupt source. 0-7 corresponds to gpio0-7
            2,               // INT0 type: 00:Falling edge trigger; 01:Rising edge trigger; 02:Double edge trigger; 03:reserve;
            100,                   // INT1 GPIO pin number. If it is greater than 7, this interrupt source is not enabled. 0-7 corresponds to gpio0-7
            0,               // INT1 type: 00:Falling edge trigger; 01:Rising edge trigger; 02:Double edge trigger; 03:reserve;
            gpio_int_routine)) // Specifies the interrupt service program. If NULL is specified, the interrupt service is canceled. Otherwise, the program is invoked when the interrupt is performed
        {
            message("Can't set GPIO interrupt routine", ML_Error);
            break;
        }

        ch347_initialized = true;
        enable_ui(true);

        uart_thread = QThread::create([]() {local_uart_worker->run();});
        local_uart_worker = new UARTWorker;
        connect(local_uart_worker, SIGNAL(send_uart_data(QByteArray)), this, SLOT(incoming_uart_msg(QByteArray)), Qt::QueuedConnection);
        connect(local_uart_worker, &UARTWorker::send_uart_error, this, [this]() {message("<b>UART:</b> ERROR", ML_Error);}, Qt::QueuedConnection);
        local_uart_worker->moveToThread(uart_thread);
        uart_thread->start();

        return;
    } while(0);
    CH347Uart_Close(0);
    CH347CloseDevice(0);
    message("CH347 open canceled");
}

void ButtonTest::dump_info(mDeviceInforS& info)
{
    message(QString("  Device path: %1").arg(info.DevicePath));

    static const char* usb_class[] = { "CH347_USB_CH341", "?", "CH347_USB_HID", "CH347_USB_VCP" };
    message(QString("  USB Class: %1").arg(usb_class[info.UsbClass]));

    static const char* func_type[] = { "CH347_FUNC_UART", "CH347_FUNC_SPI_I2C", "CH347_FUNC_JTAG_I2C" };
    message(QString("  Func type: %1").arg(func_type[info.FuncType]));

    message(QString("  Dev ID: %1").arg(info.DeviceID));

    static const char* mode[] = { "0 (UART0 / 1)", "1 (Uart1 + SPI + I2C)", "2 (HID Uart1 + SPI + I2C)", "3 (Uart1 + Jtag + IIC)", "CH347F(Uart * 2 + Jtag / SPI / IIC)" };
    message(QString("  Mode: %1").arg(mode[info.ChipMode]));

    static const char* interf_number[] = { "0:UART0; 2:UART1", "0:UART1; 2:SPI/IIC/GPIO", "0:UART0; 1:SPI/IIC/GPIO", "0:UART1; 2:JTAG" };
    message(QString("  USB Interface numbers: %1").arg(interf_number[info.CH347IfNum]));

    message(QString("  Description: ")+info.FuncDescStr);
}

void ButtonTest::close_ch347()
{
    if (!ch347_initialized) return;
    close_ch347_imp();
    message("CH347 closed");
    enable_ui(false);
}

void ButtonTest::close_ch347_imp()
{
    uart_thread->terminate();
    uart_thread = NULL;
    delete local_uart_worker;
    local_uart_worker = NULL;

    CH347AbortInter(0);
    CH347Uart_Close(0);
    CH347CloseDevice(0);

    delete local_gpio_sender;
    local_gpio_sender = NULL;

    ch347_initialized = false;
}

void ButtonTest::on_actionOptions_triggered()
{
    DialogOptions dlg(options);
    if (dlg.run()) on_actionReload_triggered();
}

void ButtonTest::on_actionFull_Test_triggered()
{
    pult_emul->show();
}

void ButtonTest::message(QString msg, MessageLevel level)
{
    switch (level)
    {
        case ML_Error: msg = "<span style = \"color:#aa0000;\">" + msg + "</span>"; break;
        case ML_Comment: msg = "<span style = \"color:#00aa00;\">" + msg + "</span>"; break;
    }
    ui.LogPane->append(msg);
}

void ButtonTest::set_gpio_value(bool value)
{
    if (first_init || value != interrupt_value)
    {
        if (first_init) starting_interrupt_value = value;
        const char* state = value == starting_interrupt_value ? "Active" : "Passive";
        if (!first_init)
        {
            message(QString("<b>INT:</b> %1 -> %2 [%3]").arg(interrupt_value).arg(value).arg(state));
        }
        first_init = false;
        interrupt_value = value;
        ui.IntLineLabel->setText(
            QString("<html><head/><body><p>INT Line Value: <b>%1 (%2)</b></p></body></html>")
                .arg(interrupt_value?"HIGH":"LOW").arg(state));
        if (value == starting_interrupt_value && pult_emul->isVisible()) run_emulation();
    }
}

void ButtonTest::incoming_uart_msg(QByteArray data)
{
    uart_buffer += data;
    bool full_line = uart_buffer.endsWith('\n');
    if (full_line) uart_buffer.chop(1);
    auto lines = uart_buffer.split('\n');
    if (!full_line)
    {
        uart_buffer = lines.back();
        lines.pop_back();
    }
    else
    {
        uart_buffer.clear();
    }
    for (auto line : lines)
    {
        message(QString("<b>UART:</b> ") + QString::fromLatin1(line).toHtmlEscaped());
    }
    if (!uart_buffer.isEmpty())
    {
        message(QString("<b>UART: [partial string] </b> ") + QString::fromLatin1(uart_buffer).toHtmlEscaped());
    }
}

void UARTWorker::run()
{
    for(;;)
    {
        char buffer[128];
        ULONG size = sizeof(buffer);
        if (CH347Uart_Read(0,     // Specify the device number
            buffer,    // Points to a buffer large enough to hold the read data
            &size)) // Refers to the length unit. The input is the length to be read and the return is the actual length to be read
        {
            if (size) emit send_uart_data(QByteArray(buffer, size));
        }
        else
        {
            emit send_uart_error();
        }
    }
}

// Decode sended part of I2C communication.
// Print it to Actions pane
// Parameter - data to decode (index 0 - I2C address)
void ButtonTest::i2c_decode_send_part(QByteArray data)
{
    if (data.size() <= 1) return;
    for (int idx = 1; idx < data.size();)
    {
        uint8_t cmd = data[idx++];
        switch (cmd)
        {
            case 0: message("//   NOP", ML_Comment); break;
            case 1: message("//   Turn on OLED I2C interface", ML_Comment); break;
            case 2: message("//   Turn off OLED I2C interface", ML_Comment); break;
            case 3: 
            {
                QString m = "//    Setup AR:";
                if (idx < data.size()) m += QString::asprintf(" AR1=%d", data[idx++]);
                if (idx < data.size()) m += QString::asprintf(" AR2=%d", data[idx++]);
                message(m, ML_Comment);
                break;
            }
            case 4: 
                message("//   Request to send current state of buttons", ML_Comment); 
                ui.BtnStateIncluded->setChecked(true);
                break;
            default:
            {
                int btn_idx = cmd >> 4;
                int bits = cmd & 15;
                QString m = "//    Button #";
                if (btn_idx == 15) {m += "[ALL]"; memset(&buttons_setup, bits, sizeof(buttons_setup)); } else
                if (btn_idx) {m += QString::asprintf("%d", btn_idx); buttons_setup[btn_idx-1] = bits;}
                else {message("//    Unknown command", ML_Error); break;}
                m += " -";
                if (!bits) m += " Disabled";
                if (bits & 1) m += " Press";
                if (bits & 2) m += " Release";
                switch(bits>>2)
                {
                    case 1: m += " Single Autorepeat"; break;
                    case 2: m += " Single Autorepeat and Autorepeat2"; break;
                    case 3: m += " Single Autorepeat and recurrent Autorepeat2"; break;
                }
                message(m, ML_Comment);
                break;
            }
        }
    }
}

// The same for recieved part (index 0 - first byte of data, there is no I2C address
int ButtonTest::i2c_decode_recieve_part(QByteArray data)
{
    int idx=0;
    int queue_data_size = 0;
    if (ui.BtnStateIncluded->checkState() != Qt::Unchecked)
    {
        ui.BtnStateIncluded->setChecked(false);
        if (data.size() < 2)
        {
            message("//   Not enough data to decode 'current buttons state'", ML_Error);
            return 0;
        }
        uint16_t btn_state = (data[0] << 8) | data[1];
        idx = 2;
        queue_data_size = btn_state >> 13;
        btn_state &= 0x1FFF;
        if (!btn_state) message("//    No pressed buttons", ML_Comment); else
        {
            QString btns;
            for (int i = 0; i < 13; ++i, btn_state >>= 1)
                if (btn_state&1) btns += QString::asprintf(",%d", i+1);
            btns.removeFirst();
            message("//    Pressed buttons - " + btns, ML_Comment);
        }
    }
    bool queue_size_noted = false;
    bool nop_seen_at_last = false;
    for (; idx < data.size(); ++idx)
    {
        uint8_t cmd = data[idx];
        nop_seen_at_last = false;
        switch (cmd)
        {
            case 0: message("//    NOP", ML_Comment); nop_seen_at_last = true; break;
            case 1: message("//    Overflow", ML_Comment); break;
            default:
            {
                if (cmd & 0x80)
                {
                    int delta = int8_t(cmd<<1) >> 1;
                    if (!delta) delta=64;
                    message(QString::asprintf("//    QEncoder => %d", delta));
                    decoded_qenc(delta);
                }
                else if (cmd & 0x40)
                {
                    queue_data_size += cmd & 0x3F;
                    message(QString::asprintf("//    Queue data size - %d bytes", queue_data_size), ML_Comment);
                    decoded_data_len(queue_data_size);
                    queue_size_noted = true;
                }
                else
                {
                    //2. Button event.It encoded in form 00AAAAEE.Where AAAA is a button index(1 - 13), EE - button event : 0 - Release, 1 - Press, 2 - Autorepeat, 3 - Autorepeat2.Button indexes 0, 14 and 15 used for other commands
                    int btn_idx = (cmd >>2) & 15;
                    int action = cmd & 3;
                    if (btn_idx == 0 || btn_idx >= 14) message("//    Unknown answer", ML_Error); else
                    {
                        static const char* m[] = {"Release", "Press", "Auto Repeat 1", "Auto Repeat 2"};
                        message(QString::asprintf("//    Button #%d - %s", btn_idx, m[action]), ML_Comment);
                        decoded_button(btn_idx-1, action);
                    }
                }
            }
        }
    }
    if (!queue_size_noted && queue_data_size)
    {
        message(QString::asprintf("//    Queue data size - %d bytes", queue_data_size), ML_Comment);
        decoded_data_len(queue_data_size);
    }
    return nop_seen_at_last ? -1 : queue_data_size;
}

// Wrap for i2c_decode_* funcs
// Get both in & out data arrays, print combined line in Action Pane and decode them through i2c_decode_send_part & i2c_decode_recieve_part
// Return return value from i2c_decode_recieve_part or -2 if i2c_decode_recieve_part not called
int ButtonTest::i2c_decode(QByteArray sent_data, QByteArray recv_data, int ack_cnt)
{
    if (sent_data.isEmpty()) {message("Empty I2C transaftion ???", ML_Error); return -2;}
    if (sent_data.size() == 1) // No data to send
    {
        if (recv_data.isEmpty()) // Empty I2C trransaction ?
        {
            message(QString::asprintf("<b>I2C:</b> [%02X] ?", sent_data[0]), ML_Info);
            return -2;
        }
        // Recieve only transaction
        message(QString::asprintf("<b>I2C:</b> [%02X] < %s", sent_data[0], QString::fromLatin1(recv_data.toHex(' '))), ML_Info);
        return i2c_decode_recieve_part(recv_data);
    }
    auto mode = ML_Info;
    QString suff;
    if (ack_cnt < sent_data.size())
    {
        mode = ML_Error;
        suff = QString::asprintf(" [ACK: %d < %d]", ack_cnt, sent_data.size());
    }
    if (recv_data.isEmpty())
    {
        // Send only
        QString dump = QString::fromLatin1(sent_data.mid(1).toHex(' '));
        message(QString::asprintf("<b>I2C:</b> [%02X] > %s%s", sent_data[0], dump, suff), mode);
        i2c_decode_send_part(sent_data);
        return -2;
    }
    // Send + Recieve
    QString dump = QString::fromLatin1(sent_data.mid(1).toHex(' '));
    message(QString::asprintf("<b>I2C:</b> [%02X] > %s < %s%s", sent_data[0], dump, QString::fromLatin1(recv_data.toHex(' ')), suff), mode);
    message("//    Send:", ML_Info);
    i2c_decode_send_part(sent_data);
    message("//    Recieve:", ML_Info);
    return i2c_decode_recieve_part(recv_data);
}

QByteArray ButtonTest::i2c_addr(bool is_read_req)
{
    uint8_t addr = options.i2c_addr;
    if (!addr) addr = starting_interrupt_value ? I2C_DEF_ADDR1 : I2C_DEF_ADDR2; 
    if (is_read_req) addr |= 1;
    return QByteArray(1, addr);
}

int ButtonTest::i2c_exchange(QByteArray sent_data, int recv_data_len)
{
    char buffer[1024];
    if (recv_data_len > 1024)
    {
        message(QString::asprintf("I2C: Request to read %d bytes (max 1K allowed)", recv_data_len), ML_Error);
        return -3;
    }
    ULONG ack_cnt=0;
    if (!CH347StreamI2C_RetACK(0,       // Specify the device number
        sent_data.size(), // The number of bytes of data to write
        sent_data.data(), // Points to a buffer to place data ready to be written out, the first byte is usually the I2C device address and read/write direction bit
        recv_data_len,  // Number of bytes of data to be read
        buffer,  // Points to a buffer to place data ready to be read in
        &ack_cnt))  // Refers to the ACK value returned by read/write
    {
        message("<b>I2C:</b> Exchange fail", ML_Error);
        return -3;
    }
    return i2c_decode(sent_data, QByteArray(buffer, recv_data_len), ack_cnt);
}

void ButtonTest::on_ReadButton_clicked()
{
    int rd_len = ui.BytesToRead->value();
    if (rd_len == 0)
    {
        int min_len = ui.BtnStateIncluded->checkState() != Qt::Unchecked ? 2 : 0;
        min_len += 4;
        auto result = i2c_exchange(i2c_addr(true), min_len);
        if (result > 0) i2c_exchange(i2c_addr(true), result);
    }
    else
    {
        i2c_exchange(i2c_addr(true), rd_len);
    }
}


void ButtonTest::on_SendButton_clicked()
{
    QByteArray data = i2c_addr(false);
    int recv_len = fill_data_to_send(data);
    i2c_exchange(data, recv_len);
}

// Fill data to send to I2C interface to 'data' (data will be prefilled by I2C address)
// Return count of additional data to recieve
int ButtonTest::fill_data_to_send(QByteArray& data)
{
    return 0;
}

void ButtonTest::run_emulation()
{
    ULONG s=6;
    CH347Uart_Write(0,     // Specify the device number
        (void*)"Test!\n",    // Points to a buffer large enough to hold the read data
        &s); // Refers to the length unit. The input is the length to be read and the return is the actual length to be read

}
