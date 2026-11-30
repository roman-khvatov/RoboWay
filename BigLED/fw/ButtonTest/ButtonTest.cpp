#include "ButtonTest.h"
#include "DialogOptions.h"

#define GPIO_N 6

static GPIOStateSender* local_gpio_sender = new GPIOStateSender;

ButtonTest::ButtonTest(QWidget *parent)
    : QMainWindow(parent)
{
    ui.setupUi(this);
    pult_emul = new PultEmul;
    connect(local_gpio_sender, SIGNAL(send_gpio_value(bool)), this, SLOT(set_gpio_value(bool)), Qt::QueuedConnection);

    enable_ui(false);
    open_ch347();
}

ButtonTest::~ButtonTest()
{}

void ButtonTest::closeEvent(QCloseEvent* event)
{
    if (ch347_initialized)
    {
        CH347AbortInter(0);
        CH347Uart_Close(0);
        CH347CloseDevice(0);
        ch347_initialized = false;
    }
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
    local_gpio_sender->send_gpio_value(value);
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
    CH347AbortInter(0);
    CH347Uart_Close(0);
    CH347CloseDevice(0);
    ch347_initialized = false;
    message("CH347 closed");
    enable_ui(false);
}

void ButtonTest::on_actionOptions_triggered()
{
    DialogOptions dlg(options);
    dlg.exec();
}

void ButtonTest::on_actionFull_Test_triggered()
{
    pult_emul->show();
}

void ButtonTest::message(QString msg, MessageLevel level)
{
    if (level == ML_Error) msg = "<span style = \"color:#aa0000;\">" + msg +"</span>";
    ui.LogPane->append(msg);
}

void ButtonTest::set_gpio_value(bool value)
{
    if (first_init || value != interrupt_value)
    {
        if (first_init) starting_interrupt_value = value;
    }
    const char* state = value == starting_interrupt_value ? "Active" : "Passive";
    if (!first_init)
    {
        message(QString("<b>INT:</b> %1 -> %2 [%3]").arg(interrupt_value).arg(value).arg(state));
    }
    first_init = false;
    interrupt_value = value;
    ui.IntLineLabel->setText(
        QString("<html><head/><body><p>INT Line Value: <span style=\"font - weight:700;\">%1 (%2)</span></p></body></html>")
            .arg(interrupt_value?"HIGH":"LOW").arg(state));
    if (value == starting_interrupt_value && pult_emul->isVisible()) run_emulation();
}

void ButtonTest::run_emulation()
{

}
