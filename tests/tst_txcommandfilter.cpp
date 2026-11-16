#include <QtTest>

#include "txcommandfilter.h"

using namespace txCommandFilter;

class TxCommandFilterTest : public QObject
{
    Q_OBJECT

private slots:
    void icomBlocksPttOn();
    void icomAllowsPttReadAndOff();
    void icomBlocksTunerStartOnly();
    void icomBlocksCwSend();
    void icomBlocksVoiceMemoryTx();
    void icomBlocksPower();
    void icomSeesCommandBehindExtraPreamble();
    void icomPassesOrdinaryCommands();
    void icomStripsOnlyTxFramesFromStream();
    void icomDropsIncompleteAndStrayBytes();
    void kenwoodBlocksTransmit();
    void yaesuBlocksTransmit();
    void catAllowsReadsAndReceive();
    void catStripsOnlyTxCommandsFromStream();
    void catDropsUnterminatedCommand();
};

namespace
{
// Builds FE FE <radio> <controller> <body...> FD. 0x98 is the IC-7610 default address.
QByteArray civ(std::initializer_list<int> body)
{
    QByteArray f("\xFE\xFE\x98\xE0", 4);
    for (int b : body) {
        f.append(char(b));
    }
    f.append(char(0xFD));
    return f;
}
}

void TxCommandFilterTest::icomBlocksPttOn()
{
    QVERIFY(isIcomTxFrame(civ({0x1C, 0x00, 0x01})));
    QVERIFY(isIcomTxFrame(civ({0x1C, 0x00, 0x02})));
}

void TxCommandFilterTest::icomAllowsPttReadAndOff()
{
    QVERIFY(!isIcomTxFrame(civ({0x1C, 0x00})));       // read TX state
    QVERIFY(!isIcomTxFrame(civ({0x1C, 0x00, 0x00}))); // back to RX
}

void TxCommandFilterTest::icomBlocksTunerStartOnly()
{
    QVERIFY(isIcomTxFrame(civ({0x1C, 0x01, 0x02})));  // start tuning
    QVERIFY(!isIcomTxFrame(civ({0x1C, 0x01, 0x01}))); // tuner on, no TX
    QVERIFY(!isIcomTxFrame(civ({0x1C, 0x01, 0x00}))); // tuner off
    QVERIFY(!isIcomTxFrame(civ({0x1C, 0x01})));       // read
}

void TxCommandFilterTest::icomBlocksCwSend()
{
    QVERIFY(isIcomTxFrame(civ({0x17, 'C', 'Q'})));
    QVERIFY(isIcomTxFrame(civ({0x17, 0xFF}))); // stop sending is harmless but still dropped
}

void TxCommandFilterTest::icomBlocksVoiceMemoryTx()
{
    QVERIFY(isIcomTxFrame(civ({0x28, 0x00, 0x01})));
    QVERIFY(!isIcomTxFrame(civ({0x28, 0x00, 0x00}))); // cancel playback
}

void TxCommandFilterTest::icomBlocksPower()
{
    QVERIFY(isIcomTxFrame(civ({0x18, 0x00})));  // power off
    QVERIFY(!isIcomTxFrame(civ({0x18, 0x01}))); // power on is allowed
}

void TxCommandFilterTest::icomSeesCommandBehindExtraPreamble()
{
    // Power on is sent with a long FE preamble; the same trick must not hide PTT.
    const QByteArray extra(8, char(0xFE));
    QVERIFY(isIcomTxFrame(extra + civ({0x18, 0x00})));
    QVERIFY(!isIcomTxFrame(extra + civ({0x18, 0x01})));
    QVERIFY(isIcomTxFrame(extra + civ({0x1C, 0x00, 0x01})));
    QVERIFY(!isIcomTxFrame(extra + civ({0x03})));

    const QByteArray freq = civ({0x03});
    int removed = -1;
    QCOMPARE(stripIcomTxCommands(freq + extra + civ({0x1C, 0x00, 0x01}), &removed), freq);
    QCOMPARE(removed, 1);
}

void TxCommandFilterTest::icomPassesOrdinaryCommands()
{
    QVERIFY(!isIcomTxFrame(civ({0x03})));                                // read frequency
    QVERIFY(!isIcomTxFrame(civ({0x05, 0x00, 0x00, 0x07, 0x14, 0x00}))); // set frequency
    QVERIFY(!isIcomTxFrame(civ({0x06, 0x01, 0x01})));                   // set mode
    QVERIFY(!isIcomTxFrame(civ({0x27, 0x10, 0x00, 0x01})));             // scope on
    QVERIFY(!isIcomTxFrame(civ({0x14, 0x0A, 0x01, 0x28})));             // RF power level
}

void TxCommandFilterTest::icomStripsOnlyTxFramesFromStream()
{
    const QByteArray freq = civ({0x03});
    const QByteArray mode = civ({0x06, 0x01, 0x01});
    const QByteArray ptt = civ({0x1C, 0x00, 0x01});

    int removed = -1;
    const QByteArray out = stripIcomTxCommands(freq + ptt + mode, &removed);
    QCOMPARE(out, freq + mode);
    QCOMPARE(removed, 1);
}

void TxCommandFilterTest::icomDropsIncompleteAndStrayBytes()
{
    const QByteArray freq = civ({0x03});
    QByteArray partialPtt("\xFE\xFE\x98\xE0\x1C\x00", 6);

    int removed = -1;
    QCOMPARE(stripIcomTxCommands(freq + partialPtt, &removed), freq);
    QCOMPARE(removed, 1);

    // Bytes before the first preamble and after the last terminator are not commands.
    QCOMPARE(stripIcomTxCommands(QByteArray("\x01\x02", 2) + freq + QByteArray("\x1C", 1)), freq);
    QCOMPARE(stripIcomTxCommands(QByteArray()), QByteArray());
}

void TxCommandFilterTest::kenwoodBlocksTransmit()
{
    QVERIFY(isCatTxCommand("TX", true));
    QVERIFY(isCatTxCommand("TX0", true));
    QVERIFY(isCatTxCommand("TX1", true));
    QVERIFY(isCatTxCommand("tx2", true));
    QVERIFY(isCatTxCommand("KY CQ CQ", true));
    QVERIFY(isCatTxCommand("AC111", true));
    QVERIFY(!isCatTxCommand("AC110", true));
    QVERIFY(isCatTxCommand("PB1", true));
    QVERIFY(!isCatTxCommand("PB0", true));
    QVERIFY(isCatTxCommand("PS0", true)); // power off
    QVERIFY(!isCatTxCommand("PS1", true)); // power on is allowed
    QVERIFY(!isCatTxCommand("PS", true)); // read
}

void TxCommandFilterTest::yaesuBlocksTransmit()
{
    QVERIFY(isCatTxCommand("TX1", false));
    QVERIFY(isCatTxCommand("TX2", false));
    QVERIFY(isCatTxCommand("MX1", false));
    QVERIFY(isCatTxCommand("KY1", false));
    QVERIFY(isCatTxCommand("AC002", false));
    QVERIFY(!isCatTxCommand("AC001", false));
    QVERIFY(isCatTxCommand("PB01", false));
    QVERIFY(!isCatTxCommand("PB00", false));
    QVERIFY(isCatTxCommand("PS0", false));
    QVERIFY(!isCatTxCommand("PS", false));
}

void TxCommandFilterTest::catAllowsReadsAndReceive()
{
    QVERIFY(!isCatTxCommand("TX", false));  // Yaesu read
    QVERIFY(!isCatTxCommand("TX0", false)); // Yaesu receive
    QVERIFY(!isCatTxCommand("MX", false));
    QVERIFY(!isCatTxCommand("MX0", false));
    QVERIFY(!isCatTxCommand("KY", true));
    QVERIFY(!isCatTxCommand("RX", true));
    QVERIFY(!isCatTxCommand("FA00014074000", true));
    QVERIFY(!isCatTxCommand("MD2", false));
    QVERIFY(!isCatTxCommand("", true));
}

void TxCommandFilterTest::catStripsOnlyTxCommandsFromStream()
{
    int removed = -1;
    QCOMPARE(stripCatTxCommands("FA00014074000;TX1;MD2;", true, &removed),
             QByteArray("FA00014074000;MD2;"));
    QCOMPARE(removed, 1);

    QCOMPARE(stripCatTxCommands("MX1;TX0;FA;", false, &removed), QByteArray("TX0;FA;"));
    QCOMPARE(removed, 1);
}

void TxCommandFilterTest::catDropsUnterminatedCommand()
{
    int removed = -1;
    QCOMPARE(stripCatTxCommands("FA;TX", true, &removed), QByteArray("FA;"));
    QCOMPARE(removed, 1);
}

int runTxCommandFilterTests(int argc, char **argv)
{
    TxCommandFilterTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_txcommandfilter.moc"
