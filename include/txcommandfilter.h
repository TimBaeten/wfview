#ifndef TXCOMMANDFILTER_H
#define TXCOMMANDFILTER_H

#include <QByteArray>
#include <QList>

// Server-side enforcement for "Normal with no TX" (serverUserNoTx) accounts.
//
// The rig servers forward raw radio commands from remote clients. For accounts that must
// not transmit, these helpers remove commands that key the transmitter (PTT/MOX, tuner
// start, CW keyer send, voice memory playback) before the data reaches the radio. They also
// remove power off, so a no-TX account cannot switch the radio off for everyone else.
// Power on is allowed: it transmits nothing and takes the radio away from no one.
//
// The filters are deliberately conservative: anything that is not a complete, well formed
// command is dropped too, so a TX command cannot be smuggled through by splitting it
// across packets. wfview clients always send complete commands.
namespace txCommandFilter {

// Icom CI-V: data is a sequence of FE FE <to> <from> <cmd> [sub] [data...] FD frames.
inline bool isIcomTxFrame(const QByteArray& f)
{
    // f includes the FE FE preamble and the FD terminator. The radio accepts any number
    // of extra FE bytes in the preamble (power on is sent that way), so skip them all and
    // index from the address bytes; otherwise extra FEs would hide the command byte.
    int p = 0;
    while (p < f.size() && quint8(f[p]) == 0xFE) {
        p++;
    }
    if (p < 2 || f.size() - p < 4) { // to, from, cmd, FD
        return false;
    }
    const quint8 cmd = quint8(f[p + 2]);
    const int payloadEnd = f.size() - 1; // index of FD
    // at(5) is the first byte after the command, as in a frame with a two-byte preamble.
    auto at = [&](int i) -> int { const int j = p + i - 2; return j < payloadEnd ? int(quint8(f[j])) : -1; };

    switch (cmd) {
    case 0x1C:
        // 1C 00 <01|02...> sets PTT on (1C 00 FD is a read, 1C 00 00 is RX).
        if (at(5) == 0x00 && at(6) > 0x00) {
            return true;
        }
        // 1C 01 02 starts the antenna tuner, which transmits.
        if (at(5) == 0x01 && at(6) == 0x02) {
            return true;
        }
        return false;
    case 0x17:
        // Send CW message: any frame with characters to send.
        return at(5) >= 0;
    case 0x28:
        // 28 00 <nn>: transmit voice memory nn (00 cancels).
        return at(5) == 0x00 && at(6) > 0x00;
    case 0x18:
        // 18 00 powers the radio off (18 01, power on, is allowed).
        return at(5) == 0x00;
    default:
        return false;
    }
}

inline QByteArray stripIcomTxCommands(const QByteArray& data, int* removed = nullptr)
{
    QByteArray out;
    out.reserve(data.size());
    int dropped = 0;
    int i = 0;
    while (i < data.size()) {
        const int start = data.indexOf(QByteArray("\xFE\xFE", 2), i);
        if (start < 0) {
            break; // trailing bytes outside a frame are not commands; drop them
        }
        const int end = data.indexOf(char(0xFD), start + 2);
        if (end < 0) {
            dropped++; // incomplete frame: drop rather than let it be completed later
            break;
        }
        const QByteArray frame = data.mid(start, end - start + 1);
        if (isIcomTxFrame(frame)) {
            dropped++;
        } else {
            out.append(frame);
        }
        i = end + 1;
    }
    if (removed != nullptr) {
        *removed = dropped;
    }
    return out;
}

// Kenwood / Yaesu ASCII CAT: commands are two letters, optional parameters, then ';'.
inline bool isCatTxCommand(const QByteArray& cmd, bool kenwood)
{
    if (cmd.size() < 2) {
        return false;
    }
    const QByteArray name = cmd.left(2).toUpper();
    const QByteArray params = cmd.mid(2);

    if (name == "TX") {
        // Kenwood: TX, TX0, TX1, TX2 all transmit (RX returns to receive).
        // Yaesu: TX; reads, TX0 is receive, TX1/TX2 transmit.
        return kenwood ? true : (!params.isEmpty() && params != "0");
    }
    if (name == "MX") {
        // Yaesu MOX on.
        return !params.isEmpty() && params != "0";
    }
    if (name == "KY") {
        // CW keyer send (KY; with no parameters is a status read).
        return !params.isEmpty();
    }
    if (name == "AC") {
        // Antenna tuner. Kenwood AC P1P2P3: P3=1 starts tuning. Yaesu AC P1P2P3: 002 starts tuning.
        if (params.size() < 3) {
            return false;
        }
        return kenwood ? params.at(2) == '1' : params.at(2) == '2';
    }
    if (name == "PS") {
        // PS0 powers the radio off. PS1 (on) and PS; (status read) are allowed.
        return params == "0";
    }
    if (name == "PB") {
        // Voice memory playback. Parameters that are all '0' stop playback.
        for (char c : params) {
            if (c != '0') {
                return true;
            }
        }
        return false;
    }
    return false;
}

// cmd is a single command without the trailing ';'.
inline bool isCatTxCommandText(const QByteArray& cmd, bool kenwood)
{
    return isCatTxCommand(cmd.trimmed(), kenwood);
}

// data may hold several ';'-terminated commands. Returns only the allowed ones.
inline QByteArray stripCatTxCommands(const QByteArray& data, bool kenwood, int* removed = nullptr)
{
    QByteArray out;
    int dropped = 0;
    int start = 0;
    while (start < data.size()) {
        const int end = data.indexOf(';', start);
        if (end < 0) {
            dropped++; // unterminated command
            break;
        }
        const QByteArray cmd = data.mid(start, end - start);
        if (isCatTxCommandText(cmd, kenwood)) {
            dropped++;
        } else {
            out.append(cmd);
            out.append(';');
        }
        start = end + 1;
    }
    if (removed != nullptr) {
        *removed = dropped;
    }
    return out;
}

} // namespace txCommandFilter

#endif // TXCOMMANDFILTER_H
