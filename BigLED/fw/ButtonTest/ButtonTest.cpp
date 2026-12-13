#include "ButtonTest.h"
#include "DialogOptions.h"

#include <QMessageBox>
#include <QSyntaxHighlighter>

#define GPIO_N 6
#define I2C_DEF_ADDR1 0x54
#define I2C_DEF_ADDR2 0x56

static GPIOStateSender* local_gpio_sender;
static bool local_gpio_sender_in_thread;
static UARTWorker* local_uart_worker;

class CustomScriptSyntax : public QSyntaxHighlighter {
    QTextCharFormat c_comment, c_data, c_error;

public:
    CustomScriptSyntax(QTextDocument* parent) : QSyntaxHighlighter(parent)
    {
        c_error.setBackground(Qt::red);        
        c_comment.setForeground(Qt::green);
    }
    void highlightBlock(const QString&);
};


ButtonTest::ButtonTest(QWidget *parent)
    : QMainWindow(parent)
{
    ui.setupUi(this);
    pult_emul = new PultEmul;

    connect(ui.ARep1Edit, &QLineEdit::textChanged, this, [this](QString) {update_page_arep();});
    connect(ui.ARep2Edit, &QLineEdit::textChanged, this, [this](QString) {update_page_arep(); });
    connect(ui.ButtonIndexCB, &QComboBox::currentIndexChanged, this, [this](int) {update_page_buttons();});
    connect(ui.BtnOptPress, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState) {update_page_buttons(); });
    connect(ui.BtnOptRelease, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState) {update_page_buttons(); });
    connect(ui.ARSelector, &QComboBox::currentIndexChanged, this, [this](int) {update_page_buttons(); });

    new CustomScriptSyntax(ui.CustomI2CScript->document());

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
                encoded_btn_setup(btn_idx, bits);
                QString m = "//    Button #";
                if (btn_idx == 15) m += "[ALL]"; else
                if (btn_idx) m += QString::asprintf("%d", btn_idx);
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
                        message(QString::asprintf("//    Button #%d - ", btn_idx) + m[action], ML_Comment);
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
    auto mode = ML_Info;
    QString suff;
    if (ack_cnt < sent_data.size() + recv_data.size())
    {
        mode = ML_Error;
        if (!ack_cnt) suff = " [NACK]";
        else suff = QString::asprintf(" [ACK: %d &lt; %d]", ack_cnt, sent_data.size() + recv_data.size());
    }
    if (sent_data.size() == 1) // No data to send
    {
        if (recv_data.isEmpty()) // Empty I2C trransaction ?
        {
            message(QString::asprintf("<b>I2C:</b> [%02X] ?", sent_data[0]) + suff, mode);
            return -2;
        }
        // Recieve only transaction
        auto d = QString::fromLatin1(recv_data.toHex(' '));
        message(QString::asprintf("<b>I2C:</b> [%02X] &lt; ", sent_data[0]) + d + suff, mode);
        return i2c_decode_recieve_part(recv_data);
    }
    if (recv_data.isEmpty())
    {
        // Send only
        QString dump = QString::fromLatin1(sent_data.mid(1).toHex(' '));
        message(QString::asprintf("<b>I2C:</b> [%02X] &gt; ", sent_data[0]) + dump + suff, mode);
        i2c_decode_send_part(sent_data);
        return -2;
    }
    // Send + Recieve
    QString dump = QString::fromLatin1(sent_data.mid(1).toHex(' '));
    message(QString::asprintf("<b>I2C:</b> [%02X] &gt; ", sent_data[0]) + dump + " &lt; " + QString::fromLatin1(recv_data.toHex(' ')) + suff, mode);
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
    char buffer[1024] = {};
    if (recv_data_len > 1024)
    {
        message(QString::asprintf("I2C: Request to read %d bytes (max 1K allowed)", recv_data_len), ML_Error);
        return -3;
    }
    // CH347I2C_SetIgnoreNack(0,1);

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

void ButtonTest::i2c_read_all()
{
    int min_len = ui.BtnStateIncluded->checkState() != Qt::Unchecked ? 2 : 0;
    min_len += 4;
    int result = i2c_exchange(i2c_addr(true), min_len);
    for(int try_cnt=0; try_cnt < 100; ++try_cnt)
    {
        if (result <= 0) return;
        result = i2c_exchange(i2c_addr(true), result);
    }
    QMessageBox::critical(NULL, "Error", "Unable to obtain complete data after 100 read attempts");
}

void ButtonTest::on_ReadButton_clicked()
{
    int rd_len = ui.BytesToRead->value();
    if (rd_len == 0) i2c_read_all();
    else i2c_exchange(i2c_addr(true), rd_len);
}


void ButtonTest::on_SendButton_clicked()
{
    if (ui.CmdSelectorTabs->currentIndex() != 6)
    {
        QString err_msg;
        auto d = get_data_to_send(err_msg);
        if (d.isEmpty()) QMessageBox::critical(NULL, "Error", err_msg);
        else i2c_exchange(i2c_addr(false) + d, 0);
    }
    else
    {
        for(auto [d, rd_len]: process_custom_cmd()) i2c_exchange(d, rd_len);
    }
}

// Get data to send to I2C interface
// Return data byte(s) or empty array if contents of tab is invalid
QByteArray ButtonTest::get_data_to_send(QString& err_msg, int tab_index)
{
    bool ok;
    if (tab_index == -1) tab_index = ui.CmdSelectorTabs->currentIndex();
    switch (tab_index)
    {
        case 0: return QByteArray(1, 0);
        case 1: return QByteArray(1, 1);
        case 2: return QByteArray(1, 2);
        case 3: 
            {
                QByteArray data(1, 3); 
                int d = ui.ARep1Edit->text().toInt(&ok);
                if (!ok)
                {
                    err_msg = "ARep1 value is not a valid integer";
                    return {};
                }
                if (uint8_t(d) != d)
                {
                    err_msg = "ARep1 value out of bounds: 0-255 expected";
                    return {};
                }
                data.push_back(d);
                if (!ui.ARep2Edit->text().isEmpty())
                {
                    d = ui.ARep2Edit->text().toInt(&ok);
                    if (!ok) 
                    {
                        err_msg = "ARep2 value is not a valid integer";
                        return {};
                    }
                    if (uint8_t(d) != d)
                    {
                        err_msg = "ARep2 value out of bounds: 0-255 expected";
                        return {};
                    }
                    data.push_back(d);
                }
                return data;
            }
        case 4: return QByteArray(1, 4);
        case 5: 
            {
                int idx = ui.ButtonIndexCB->currentIndex()+1;
                if (idx == 14) idx = 15;
                idx <<= 4;
                if (ui.BtnOptPress->checkState() != Qt::Unchecked) idx |= 1;
                if (ui.BtnOptRelease->checkState() != Qt::Unchecked) idx |= 2;
                idx |= ui.ARSelector->currentIndex() << 2;
                return QByteArray(1, idx);
            }
        default: return {};
    }
}

enum class ScriptTokenType {
    Hex,
    Space,
    R,
    Length,
    Comment,
    Invalid
};

struct ScriptToken {
    ScriptTokenType type;
    int value;
    int start;
    int end;
    QString error;
};

static QString get_script_error(const QList<ScriptToken>& script)
{
    QString acc;
    for (auto& item : script)
    {
        if (!item.error.isEmpty())
        {
            if (!acc.isEmpty()) acc += '\n';
            acc += item.error;
        }
    }
    return acc;
}

static std::pair<QByteArray, int> get_script_data(const QList<ScriptToken>& script)
{
    QByteArray acc;
    int len=0;
    for (const auto& item : script)
    {
        if (item.type == ScriptTokenType::Hex) acc.push_back(item.value); else
        if (item.type == ScriptTokenType::Length) len = item.value;
    }
    return {acc, len};
}

static QList<ScriptToken> compile_script(QString line)
{
    static QRegularExpression expression("([0-9a-fA-F]+)|(//.*$)|(\\s+)|(.)");
    QList<ScriptToken> result;
    QRegularExpressionMatchIterator i = expression.globalMatch(line);
    while (i.hasNext())
    {
        QRegularExpressionMatch match = i.next();
        ScriptToken tok;

        auto std_part = [&](bool accept_r) -> bool {
            if (!match.captured(3).isNull())
            {
                tok.type = ScriptTokenType::Space;
                tok.start = match.capturedStart(3);
                tok.end = match.capturedEnd(3);
                result.push_back(tok);
                return false;
            }
            if (!match.captured(2).isNull())
            {
                tok.type = ScriptTokenType::Comment;
                tok.start = match.capturedStart(2);
                tok.end = match.capturedEnd(2);
                result.push_back(tok);
                return false;
            }
            QString s = match.captured(4);
            tok.start = match.capturedStart(4);
            tok.end = match.capturedEnd(4);
            if (accept_r && (s == "R" || s == "r"))
            {
                tok.type = ScriptTokenType::R;
                result.push_back(tok);
                return true;
            }
            if (!result.isEmpty() && result.back().type == ScriptTokenType::Invalid)
            {
                auto& b = result.back();
                b.end = tok.end;
                b.error += s;
            }
            else
            {
                tok.type = ScriptTokenType::Invalid;
                tok.error = "Unexpected symbol: " + s;
                result.push_back(tok);
            }
            return false;
        };

        QString s = match.captured(1);
        if (!s.isNull()) 
        {
            tok.type = ScriptTokenType::Hex;
            tok.start = match.capturedStart(1);
            tok.end = match.capturedEnd(1);
            tok.value = s.toInt(NULL, 16);
            if (s.size() != 2) tok.error = "HEX data should take 2 symbols, but got " + s;
            result.push_back(tok);
        }
        else if (std_part(true))
        {
            bool has_len = false;
            while (i.hasNext())
            {
                match = i.next();
                QString s = match.captured(1);
                if (s.isNull()) std_part(false); else
                {
                    bool ok;
                    tok.type = ScriptTokenType::Length;
                    tok.start = match.capturedStart(1);
                    tok.end = match.capturedEnd(1);
                    tok.value = s.toInt(&ok);
                    if (has_len)
                    {
                        tok.error = "Only one integer expected after 'R'";
                    }
                    else
                    {
                        has_len = true;
                        if (!ok)
                        {
                            tok.error = "Integer expected after 'R', but found " + s;
                        }
                    }
                    result.push_back(tok);
                }
            }
            if (!has_len)
            {
                for (auto& item : result)
                {
                    if (item.type == ScriptTokenType::R)
                    {
                        item.error = "Length expected after 'R'";
                        break;
                    }
                }
            }
        }
    }
    return result;
}

QList<std::pair<QByteArray, int>> ButtonTest::process_custom_cmd() // Process text from 'Custom' tab
{
    QList<std::pair<QByteArray, int>> result;
    QString txt = ui.CustomI2CScript->toPlainText();    
    for (auto line : txt.split('\n', Qt::SkipEmptyParts))
    {
        auto script = compile_script(line);
        auto err_msg = get_script_error(script);
        if (!err_msg.isEmpty())
        {
            QMessageBox::critical(NULL, "Error", err_msg);
            return {};
        }
        auto sdata = get_script_data(script);
        if (!sdata.first.isEmpty() || sdata.second) result.push_back(sdata);
    }
    return result;
}

void ButtonTest::update_page_arep()
{
    QString msg;
    QByteArray data = get_data_to_send(msg, 3);
    if (msg.isEmpty())
    {
        ui.AutoRepeatLabel->setText("<html><head/><body><p>Command: <b>03 &lt;A1&gt; [&lt;A2&gt;] - " + data.toHex(' ') + "</b></p></body></html>");
    }
    else
    {
        ui.AutoRepeatLabel->setText("<html><head/><body><p><span style=\"font-weight:700;color:#ff0000;\">ERROR: " + msg + "</span></p></body></html>");
    }

}

void ButtonTest::update_page_buttons()
{
    QString msg;
    QByteArray data = get_data_to_send(msg, 5);
    if (msg.isEmpty())
    {
        ui.ButtonSetupLabel->setText("<html><head/><body><p>Command: (<span style=\"font-weight:700;\">IIII MMM): " + data.toHex(' ') + "</span></p></body></html>");
    }
    else
    {
        ui.ButtonSetupLabel->setText("<html><head/><body><p><span style=\"font-weight:700;color:#ff0000;\">ERROR: " + msg + "</span></p></body></html>");
    }
}

void CustomScriptSyntax::highlightBlock(const QString& data)
{
    auto script = compile_script(data);
    for (auto& item : script)
    {
        QTextCharFormat* cc = &c_data;
        if (!item.error.isEmpty()) cc = &c_error; else
        if (item.type == ScriptTokenType::Comment) cc = &c_comment;
        setFormat(item.start, item.end-item.start, *cc);
    }
}

void ButtonTest::decoded_qenc(int value)
{
    if (pult_emul->isVisible()) pult_emul->qenc_do(value);
}

void ButtonTest::decoded_button(int index, int action)
{
    if (pult_emul->isVisible())
    {
        switch(action)
        {
            case 0: pult_emul->release_button(index); break;
            case 1: pult_emul->push_button(index); break;
            default: pult_emul->arep_push_button(index); break;
        }
    }
}

void ButtonTest::encoded_btn_setup(int btn_index, int mask)
{
    if (btn_index == 15) btn_index = -1; else --btn_index;
    pult_emul->track_button(btn_index, mask & 2);
}


void ButtonTest::run_emulation()
{
//    ULONG s=6;
//    CH347Uart_Write(0,     // Specify the device number
//        (void*)"Test!\n",    // Points to a buffer large enough to hold the read data
//        &s); // Refers to the length unit. The input is the length to be read and the return is the actual length to be read
    i2c_read_all();
}
