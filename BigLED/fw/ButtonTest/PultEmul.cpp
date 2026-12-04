#include "PultEmul.h"
#include <QTimer>

PultEmul::PultEmul()
{
    ui.setupUi(this);
    buttons[0] = ui.JUp;
    buttons[1] = ui.JLeft;
    buttons[2] = ui.JRight;
    buttons[3] = ui.JDown;
    buttons[4] = ui.JHit;
    buttons[5] = ui.BUp;
    buttons[6] = ui.BLeft;
    buttons[7] = ui.BRight;
    buttons[8] = ui.BDown;
    buttons[9] = ui.BHit;
    buttons[10] = ui.B1;
    buttons[11] = ui.B2;

}
//                             012345
static const QString arrows = "▲◄►▼█●";
static constexpr int PressTime = 300;

static QString get_button_string(int index, bool pressed, bool highlighted)
{
    QString symbol;
    QString color;
    int f_size;

    if (index >= 10) symbol = arrows[5];
    else symbol = arrows[index%5];

    if (index < 5) color = highlighted ? "808080" : "000000"; else
    if (index < 9 || index == 10) color = highlighted ? "ffaa00" : "805500"; 
    else color = highlighted ? "0055ff" : "002b80";

    if (index < 5) f_size = 20; else
    if (index < 10) f_size = 36;
    else f_size = 48;

    if (pressed) f_size += 3;

    return QString("<html><head/><body><p><span style=\"font-size:%1pt; color:#%2\">%3</span></p></body></html>").arg(f_size).arg(color).arg(symbol);
}


void PultEmul::highlight(int index, bool turn_on)
{
    if (turn_on) highlighted |= 1<<index;
    else highlighted &= ~(1 << index);
    if (index < 12)
    {
        buttons[index]->setText(get_button_string(index, false, turn_on));
    }
    else
    {
        ui.QEncKnob->setStyleSheet(turn_on ? "background: rgb(128, 128, 128)" : "");
    }
}

void PultEmul::pulse(int index)
{
    if (index < 12)
    {
        bool is_highlighted = (highlighted >> index) & 1;
        buttons[index]->setText(get_button_string(index, true, is_highlighted));
        QTimer::singleShot(PressTime, [index, this](){
            bool is_highlighted = (highlighted >> index) & 1;
            buttons[index]->setText(get_button_string(index, false, is_highlighted));
        });
    }
    else
    {
        ui.QEncKnob->setNotchesVisible(true);
        QTimer::singleShot(PressTime, [this]() {
            ui.QEncKnob->setNotchesVisible(false);
        });
    }
}

static constexpr int encoder[13] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};

void PultEmul::track_button(int index, bool turn_on) // index of -1 turn on/off ALL buttons
{
    if (index == -1)
    {
        for(int i=0; i<13; ++i) track_button(i, turn_on);
    }
    else
    {
        index = encoder[index];
        uint32_t mask = 1 << index;
        if (turn_on) tracked |= mask; else
        {
            tracked &= ~mask;
            if (highlighted & mask) highlight(index, false);
        }
    }
}

void PultEmul::push_button(int index)
{
    index = encoder[index];
    uint32_t mask = 1 << index;
    if (tracked & mask) highlight(index, true);
    pulse(index);
}

void PultEmul::release_button(int index)
{
    index = encoder[index];
    uint32_t mask = 1 << index;
    if (tracked & mask) highlight(index, false);
}

void PultEmul::arep_push_button(int index)
{
    pulse(encoder[index]);
}

void PultEmul::qenc_do(int value)
{
    qenc_value += value;
    ui.QEncAbsValue->setText(QString::asprintf("%d", qenc_value));
    ui.QEncDelta->setValue(64+value);
    QTimer::singleShot(PressTime, [this]() {
        ui.QEncDelta->setValue(64);
    });
}


/*
JUp: <html><head/><body><p><span style="font-size:20pt; color:#000000">▲</span></p></body></html>
<html><head/><body><p><span style=" font-size:20pt; color:#808080;">▲</span></p></body></html>

JLeft: ◄

JRight: ►

JDown: ▼

JHit: █

BUp: <html><head/><body><p><span style=" font-size:36pt; color:#805500;">▲</span></p></body></html>
<html><head/><body><p><span style=" font-size:36pt; color:#ffaa00;">▲</span></p></body></html>

BHit: <html><head/><body><p><span style=" font-size:36pt; color:#002b80;">█</span></p></body></html>
<html><head/><body><p><span style=" font-size:36pt; color:#0055ff;">█</span></p></body></html>

B1:<html><head/><body><p><span style=" font-size:48pt; color:#002b80;">●</span></p></body></html>
<html><head/><body><p><span style=" font-size:48pt; color:#ffaa00;">●</span></p></body></html>

B2:<html><head/><body><p><span style=" font-size:48pt; color:#805500;">●</span></p></body></html>
<html><head/><body><p><span style=" font-size:48pt; color:#0055ff;">●</span></p></body></html>


QEncDelta
QEncKnob
QEncAbsValue

Stylesheet: "background: rgb(128, 128, 128)\n"
QEncKnob->setStyleSheet(QString::fromUtf8("background: rgb(128, 128, 128)\n"));
notchesVisible


*/