#include "DialogOptions.h"
#include <QMessageBox>

DialogOptions::DialogOptions(OptionsDef& opts) : options(opts)
{
    ui.setupUi(this);
    ui.I2CAddr->setCurrentText(opts.i2c_addr == 0 ? QString("Auto") : QString::asprintf("%02X", opts.i2c_addr));
    ui.UARTBaud->setText(QString::number(opts.uart_baud));
}

bool DialogOptions::run()
{
    if (exec() != QDialog::Accepted) return false;

    int i2c_value = 0;
    int baud = 0;
    bool ok = false;

    auto i2caddr = ui.I2CAddr->currentText().toLower();
    if (i2caddr == "auto") i2c_value = 0; else
    {
        i2c_value = i2caddr.toInt(&ok, 16);
        if (!ok || i2c_value != uint8_t(i2c_value) || (i2c_value & 1))
        {
            QMessageBox::critical(NULL, "Error", "Invalid I2C address (must be hex in range 0-FE and even)");
            return false;
        }
    }

    baud = ui.UARTBaud->text().toInt(&ok, 10);
    if (!ok)
    {
        QMessageBox::critical(NULL, "Error", "Invalid baud rate - not a number");
        return false;
    }

    options.i2c_addr = i2c_value;
    if (options.uart_baud == baud) return false;
    options.uart_baud = baud;
    return true;
}

